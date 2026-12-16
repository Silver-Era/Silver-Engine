//获取热重载桥声明
#include "../资产热重载.h"
//获取资产事件词汇
#include "Engine/EngineSystem/src/asset/资产事件.h"
//获取事件协议词汇
#include "Engine/EngineFoundation/src/event/Common/事件协议.h"
//获取骨架资产（重建校验）
#include "Engine/EngineSystem/src/world/skeleton/Skeleton_Asset/骨骼资产.h"
//获取关卡文本（重建校验）
#include "Engine/EngineSystem/src/world/data/scene/Level/关卡文本.h"
//获取场景清单（重建校验）
#include "Engine/EngineSystem/src/world/data/scene/Manifest/场景清单.h"
//获取日志系统
#include "Engine/EngineFoundation/src/log/日志系统运行包.h"
//获取路径字符串转换
#include "Engine/EngineFoundation/src/detail/methods/路径字符串转换.h"

//游戏引擎命名空间
namespace SilverEngine
{
	//文件内部辅助设施（不对外暴露）
	namespace
	{
		//读取单个标识字段
		bool id_read(const nlohmann::json& config, const char* field, Asset_Id& out)
		{
			//字段存在且为字符串
			if (!config.contains(field) || !config[field].is_string())
				return false;
			return asset_id_parse(config[field].get<std::string>(), out);
		}

		//读取标识数组字段
		void ids_read(const nlohmann::json& config, const char* field,
			std::vector<Asset_Id>& out)
		{
			//字段存在且为数组
			if (!config.contains(field) || !config[field].is_array())
				return;
			for (const auto& item : config[field])
			{
				//跳过非法项
				if (!item.is_string())
					continue;
				Asset_Id id{};
				if (!asset_id_parse(item.get<std::string>(), id))
					continue;
				//去重
				if (std::find(out.begin(), out.end(), id) == out.end())
					out.push_back(id);
			}
		}

		//路径键（统一分隔符并转小写，供根前缀匹配）
		std::string path_key_lower(const std::string& text)
		{
			std::string key = text;
			for (char& ch : key)
			{
				if (ch == '\\')
					ch = '/';
				if (ch >= 'A' && ch <= 'Z')
					ch = static_cast<char>(ch - 'A' + 'a');
			}
			return key;
		}
	}

	//构造函数
	Asset_Reload_Bridge::Asset_Reload_Bridge(Renderer& renderer, Asset_Library& library)
		: renderer(&renderer), library(&library)
	{
		//生成权限密钥
		this->acl_key = event_terminal.key().value();
	}

	//析构函数
	Asset_Reload_Bridge::~Asset_Reload_Bridge(void)
	{
		//释放记录持有的资源（桥须先于渲染器销毁）
		for (const auto& id : handles.asset_record_ids())
		{
			Asset_Record record;
			if (!handles.asset_record_get(id, record))
				continue;
			record_resources_release(record);
		}
		handles.asset_record_clear();
	}

	//事件终端接入
	bool Asset_Reload_Bridge::attach(void)
	{
		//已接入
		if (is_attached)
			return true;
		//渲染器缺失
		if (!renderer)
			return false;
		//若中转站接入入口尚未注册
		if (!event_terminal->check(Port_ID::Broker_Attacher))
		{
			logger.error("Asset_Reload_Bridge::事件中转站接入入口未注册");
			return false;
		}

		//注册接收入口
		event_terminal->bind(Port_ID::Evt_Receiver,
			[this](std::shared_ptr<Event> evt) { this->event_process(evt); }, acl_key);
		if (!event_terminal->check(Port_ID::Evt_Receiver))
		{
			logger.error("Asset_Reload_Bridge::事件接收入口注册失败");
			return false;
		}

		//接入中转站
		if (!event_terminal.attach(acl_key))
		{
			logger.error("Asset_Reload_Bridge::事件中转站接入失败");
			return false;
		}
		//取中转站身份密钥
		const std::optional<uint64_t> broker_key = event_terminal.broker();
		if (!broker_key.has_value())
		{
			logger.error("Asset_Reload_Bridge::中转站身份密钥未知");
			return false;
		}

		//订阅清单
		const std::vector<Event_Identity> needed_events{
			Event_Identity(asset_event::category, asset_event::changed),
			Event_Identity(asset_event::category, asset_event::batch_changed),
			Event_Identity(asset_event::category, asset_event::reload)
		};
		nlohmann::json subscribed_events = nlohmann::json::array();
		for (const auto& needed_event : needed_events)
		{
			nlohmann::json item = nlohmann::json::object();
			item[event_protocol::field_category] = needed_event.category;
			item[event_protocol::field_tag] = needed_event.tag;
			subscribed_events.push_back(item);
		}

		//订阅登记（定向中转站）
		Event_Path path{};
		path.receiver = broker_key;
		const std::shared_ptr<Event> attach_evt = event_terminal.build(path,
			Event_Identity(event_protocol::subscribed_events, event_protocol::add));
		if (!attach_evt)
		{
			logger.error("Asset_Reload_Bridge::订阅登记事件构造失败");
			return false;
		}
		attach_evt->config[event_protocol::field_subscribed_events] = subscribed_events;
		if (!event_terminal.send(attach_evt, acl_key))
		{
			logger.error("Asset_Reload_Bridge::订阅登记事件发送失败");
			return false;
		}

		is_attached = true;
		return true;
	}

	//停止处理事件
	void Asset_Reload_Bridge::detach(void)
	{
		is_attached = false;
	}

	//是否已接入
	bool Asset_Reload_Bridge::attached(void) const
	{
		return is_attached;
	}

	//登记记录
	bool Asset_Reload_Bridge::asset_record_register(const Asset_Id& id, Asset_Type type,
		const std::string& path, uint64_t handle,
		const std::vector<Material_Handle>& materials)
	{
		//组装记录
		Asset_Record record;
		record.type = type;
		record.path = path;
		record.handle = handle;
		record.materials = materials;
		record.valid = true;
		//写入（保留原代次）
		return handles.asset_record_set(id, record);
	}

	//读取记录
	bool Asset_Reload_Bridge::asset_record_get(const Asset_Id& id, Asset_Record& out) const
	{
		return handles.asset_record_get(id, out);
	}

	//取代次
	uint64_t Asset_Reload_Bridge::asset_generation_get(const Asset_Id& id) const
	{
		return handles.asset_generation_get(id);
	}

	//记录数量
	uint32_t Asset_Reload_Bridge::asset_record_count(void) const
	{
		return handles.asset_record_count();
	}

	//释放记录旧资源
	void Asset_Reload_Bridge::record_resources_release(Asset_Record& record)
	{
		//渲染器缺失时只清记录
		if (renderer)
		{
			switch (record.type)
			{
			case Asset_Type::Mesh:
				renderer->resource().mesh_unload(static_cast<Mesh_Handle>(record.handle));
				break;
			case Asset_Type::Texture:
				renderer->resource().texture_unload(record.handle);
				break;
			case Asset_Type::Material:
				for (Material_Handle handle : record.materials)
					renderer->resource().material_unload(handle);
				break;
			case Asset_Type::Animation:
				record.clip.reset();
				break;
			default:
				break;
			}
		}
		//清空记录资源字段
		record.handle = 0;
		record.materials.clear();
		record.clip.reset();
	}

	//重建单个资产
	bool Asset_Reload_Bridge::rebuild_internal(const Asset_Id& id, Asset_Record& record_out,
		std::string& message_out)
	{
		//清零输出
		record_out = Asset_Record{};
		message_out.clear();
		//渲染器缺失
		if (!renderer)
		{
			message_out = "渲染器缺失";
			return false;
		}
		//记录缺失
		Asset_Record record;
		if (!handles.asset_record_get(id, record))
		{
			message_out = "unregistered";
			return false;
		}
		//路径（记录未带路径时向资产库查询）
		std::string path = record.path;
		if (path.empty())
		{
			if (!library || !library->asset_path_get(id, path))
			{
				message_out = "路径未知";
				return false;
			}
		}

		//新记录（成功后替换）
		Asset_Record updated = record;
		updated.path = path;
		bool ok = false;
		//按类型重建（先建新资源，成功后再释放旧资源，保证失败不破坏旧资源）
		switch (record.type)
		{
		case Asset_Type::Mesh:
		{
			Mesh_Handle handle = 0;
			ok = renderer->resource().mesh_load_obj(handle, path);
			if (ok)
			{
				record_resources_release(record);
				updated.handle = handle;
				updated.materials.clear();
				updated.clip.reset();
			}
			break;
		}
		case Asset_Type::Texture:
		{
			uint64_t handle = 0;
			ok = renderer->resource().texture_load_file(handle, path);
			if (ok)
			{
				record_resources_release(record);
				updated.handle = handle;
				updated.materials.clear();
				updated.clip.reset();
			}
			break;
		}
		case Asset_Type::Material:
		{
			std::vector<Material_Handle> materials;
			ok = renderer->resource().material_load_mtl(materials, path) && !materials.empty();
			if (ok)
			{
				record_resources_release(record);
				updated.materials = materials;
				updated.handle = materials.front();
				updated.clip.reset();
			}
			break;
		}
		case Asset_Type::Animation:
		{
			std::shared_ptr<Animation_Clip> clip(new(std::nothrow) Animation_Clip());
			ok = clip != nullptr && animation_clip_load_file(path, *clip);
			if (ok)
			{
				record_resources_release(record);
				updated.clip = clip;
				updated.handle = 0;
				updated.materials.clear();
			}
			break;
		}
		case Asset_Type::Skeleton:
		{
			Skeleton_Asset asset;
			ok = Skeleton_Asset::load_file(path, asset);
			break;
		}
		case Asset_Type::Level:
		{
			Level_Data level;
			ok = level_text_read(path, level);
			break;
		}
		case Asset_Type::Manifest:
		{
			Scene_Manifest manifest;
			ok = scene_manifest_parse(path, manifest);
			break;
		}
		case Asset_Type::Config:
		{
			//配置文件只校验可读
			std::ifstream file(detail::string_to_path(path), std::ios::binary);
			ok = file.is_open();
			break;
		}
		}
		//重建失败（旧资源保持可用）
		if (!ok)
		{
			message_out = "重建失败";
			return false;
		}

		//代次递增并写回
		updated.generation = record.generation + 1;
		updated.valid = true;
		handles.asset_record_write(id, updated);
		record_out = updated;
		return true;
	}

	//发布重载结果
	void Asset_Reload_Bridge::result_publish(const Asset_Id& id, bool success,
		const std::string& message, uint64_t generation)
	{
		//未接入时不发布（public API 仍可用）
		if (!is_attached)
			return;
		//构造结果事件
		const std::shared_ptr<Event> evt = event_terminal.build(
			Event_Identity(asset_event::category, asset_event::reload_result));
		if (!evt)
			return;
		evt->config[asset_event::field_id] = asset_id_text(id);
		evt->config[asset_event::field_success] = success;
		evt->config[asset_event::field_message] = message;
		evt->config[asset_event::field_generation] = generation;
		event_terminal.send(evt, acl_key);
	}

	//重建单个资产
	bool Asset_Reload_Bridge::asset_rebuild(const Asset_Id& id, uint64_t& new_handle)
	{
		//重建
		Asset_Record record;
		std::string message;
		const bool ok = rebuild_internal(id, record, message);
		//写出句柄与结果
		new_handle = ok ? record.handle : 0;
		result_publish(id, ok, message, ok ? record.generation : handles.asset_generation_get(id));
		return ok;
	}

	//重建单个动画片段
	bool Asset_Reload_Bridge::asset_rebuild_clip(const Asset_Id& id,
		std::shared_ptr<Animation_Clip>& clip_out)
	{
		//重建
		Asset_Record record;
		std::string message;
		const bool ok = rebuild_internal(id, record, message);
		//写出片段与结果
		clip_out = ok ? record.clip : nullptr;
		result_publish(id, ok, message, ok ? record.generation : handles.asset_generation_get(id));
		return ok;
	}

	//按依赖顺序批量重建
	uint32_t Asset_Reload_Bridge::asset_rebuild_batch(const std::vector<Asset_Id>& ids)
	{
		//空集合
		if (ids.empty())
			return 0;
		//依赖顺序由资产库给出（未接入资产库时按入参顺序）
		std::vector<Asset_Id> order = library
			? library->asset_reload_order_build(ids) : ids;
		//补入库未登记但桥已登记的标识（桥可脱离资产库单独使用）
		for (const auto& id : ids)
		{
			if (std::find(order.begin(), order.end(), id) == order.end())
				order.push_back(id);
		}
		//先等在途帧结束，避免正被命令缓冲引用
		if (renderer)
			renderer->frame_wait_idle();
		//逐个重建
		uint32_t success = 0;
		for (const auto& id : order)
		{
			uint64_t handle = 0;
			if (asset_rebuild(id, handle))
				success += 1;
		}
		return success;
	}

	//帧间泵
	uint32_t Asset_Reload_Bridge::pump(void)
	{
		//队列为空
		if (queue.empty())
			return 0;
		//取出待处理集合并清空队列
		std::vector<Asset_Id> ids;
		ids.reserve(queue.size());
		for (const auto& id : queue)
			ids.push_back(id);
		queue.clear();
		//批量重建
		return asset_rebuild_batch(ids);
	}

	//待处理数量
	uint32_t Asset_Reload_Bridge::pending_count(void) const
	{
		return static_cast<uint32_t>(queue.size());
	}

	//从事件载荷收集待重建标识
	void Asset_Reload_Bridge::event_ids_collect(const std::shared_ptr<Event>& evt,
		std::vector<Asset_Id>& ids) const
	{
		const std::string& tag = evt->identity.tag;
		//单条变更
		if (tag == asset_event::changed)
		{
			Asset_Id id{};
			if (id_read(evt->config, asset_event::field_id, id))
				ids.push_back(id);
			return;
		}
		//批量变更
		if (tag == asset_event::batch_changed)
		{
			ids_read(evt->config, asset_event::field_ids, ids);
			return;
		}
		//重载请求：id / ids / root / all
		if (tag == asset_event::reload)
		{
			//全量
			if (evt->config.contains(asset_event::field_all) &&
				evt->config[asset_event::field_all].is_boolean() &&
				evt->config[asset_event::field_all].get<bool>())
			{
				ids = handles.asset_record_ids();
				return;
			}
			//标识数组
			ids_read(evt->config, asset_event::field_ids, ids);
			if (!ids.empty())
				return;
			//单个标识
			Asset_Id id{};
			if (id_read(evt->config, asset_event::field_id, id))
			{
				ids.push_back(id);
				return;
			}
			//按根前缀筛选
			if (evt->config.contains(asset_event::field_root) &&
				evt->config[asset_event::field_root].is_string())
			{
				std::string prefix = path_key_lower(
					evt->config[asset_event::field_root].get<std::string>());
				if (!prefix.empty() && prefix.back() != '/')
					prefix.push_back('/');
				for (const auto& record_id : handles.asset_record_ids())
				{
					Asset_Record record;
					if (!handles.asset_record_get(record_id, record))
						continue;
					if (path_key_lower(record.path).rfind(prefix, 0) == 0)
						ids.push_back(record_id);
				}
			}
		}
	}

	//事件接收入口
	void Asset_Reload_Bridge::event_process(std::shared_ptr<Event> evt)
	{
		//空事件 / 未接入 / 非本类别
		if (!evt || !is_attached)
			return;
		if (evt->identity.category != asset_event::category)
			return;
		//收集标识并入队（同帧去重）
		std::vector<Asset_Id> ids;
		event_ids_collect(evt, ids);
		for (const auto& id : ids)
			queue.insert(id);
	}
}

//获取模块局部命名空间使用
#include "../局部命名空间使用.h"
//获取事件协议词汇
#include "Engine/EngineFoundation/src/event/Common/事件协议.h"
//获取资产事件词汇
#include "../资产事件.h"
//获取资产元数据
#include "Engine/EngineFoundation/src/asset/资产元数据.h"
//获取日志系统
#include "Engine/EngineFoundation/src/log/日志系统运行包.h"

//游戏引擎命名空间
namespace SilverEngine
{
	//构造函数
	Asset_Library::Asset_Library()
	{
		//生成权限密钥
		this->acl_key = event_terminal.key().value();
	}

	//事件终端接入
	bool Asset_Library::attach(void)
	{
		//若中转站接入入口尚未注册
		if (!event_terminal->check(Port_ID::Broker_Attacher))
		{
			logger.error("Asset_Library::事件中转站接入入口未注册，接入中止");
			return false;
		}

		//注册本模块事件接收入口
		event_terminal->bind(Port_ID::Evt_Receiver,
			[this](shared_ptr<Event> evt) { this->event_process(evt); }, acl_key);
		if (!event_terminal->check(Port_ID::Evt_Receiver))
		{
			logger.error("Asset_Library::事件接收入口注册失败，接入中止");
			return false;
		}

		//待订阅事件标识清单
		const vector<Event_Identity> needed_events{
			Event_Identity(asset_event::category, asset_event::config),
			Event_Identity(asset_event::category, asset_event::config_unload),
			Event_Identity(asset_event::category, asset_event::scan),
			Event_Identity(asset_event::category, asset_event::query)
		};

		//接入中转站
		if (!event_terminal.attach(acl_key))
		{
			logger.error("Asset_Library::事件中转站接入失败");
			return false;
		}
		//取中转站身份密钥
		const optional<uint64_t> broker_key = event_terminal.broker();
		if (!broker_key.has_value())
		{
			logger.error("Asset_Library::中转站身份密钥未知，订阅登记中止");
			return false;
		}

		//构造订阅清单
		nlohmann::json subscribed_events = nlohmann::json::array();
		for (const auto& needed_event : needed_events)
		{
			nlohmann::json item = nlohmann::json::object();
			item[event_protocol::field_category] = needed_event.category;
			item[event_protocol::field_tag] = needed_event.tag;
			subscribed_events.push_back(item);
		}

		//构造订阅登记事件（定向中转站）
		Event_Path path{};
		path.receiver = broker_key;
		const shared_ptr<Event> attach_evt = event_terminal.build(path,
			Event_Identity(event_protocol::subscribed_events, event_protocol::add));
		if (!attach_evt)
		{
			logger.error("Asset_Library::订阅登记事件构造失败");
			return false;
		}
		attach_evt->config[event_protocol::field_subscribed_events] = subscribed_events;
		if (!event_terminal.send(attach_evt, acl_key))
		{
			logger.error("Asset_Library::订阅登记事件发送失败");
			return false;
		}
		return true;
	}

	//定向应答
	void Asset_Library::event_reply(const std::shared_ptr<Event>& request, const char* tag,
		const nlohmann::json& payload)
	{
		//请求为空或未指定发起者
		if (!request || !request->path.sender.has_value())
			return;
		//应答路径（定向回发起者）
		Event_Path path{};
		path.receiver = request->path.sender;
		//构造应答事件
		const shared_ptr<Event> response = event_terminal.build(path,
			Event_Identity(asset_event::category, tag));
		if (!response)
			return;
		response->config = payload;
		event_terminal.send(response, acl_key);
	}

	//事件接收入口
	void Asset_Library::event_process(std::shared_ptr<Event> request)
	{
		//空事件防御
		if (!request)
			return;
		//只处理本模块类别
		if (request->identity.category != asset_event::category)
			return;

		//配置投递
		if (request->identity.tag == asset_event::config)
		{
			//可选基准目录
			string base_dir;
			if (request->config.contains(asset_event::field_base) &&
				request->config[asset_event::field_base].is_string())
				base_dir = request->config[asset_event::field_base].get<string>();
			//应用配置
			if (!asset_config_apply(request->config, base_dir))
				logger.warn("Asset_Library::配置应用失败，保持原配置");
			return;
		}

		//配置卸载
		if (request->identity.tag == asset_event::config_unload)
		{
			//默认完整回退（导入选项 ＋ 配置登记的资产根）
			Asset_Config_Reset_Scope scope = Asset_Config_Reset_Scope::Import_And_Roots;
			//可选 scope 字段：import 仅回退导入选项
			if (request->config.contains(asset_event::field_scope) &&
				request->config[asset_event::field_scope].is_string())
			{
				const string scope_text = request->config[asset_event::field_scope].get<string>();
				if (scope_text == asset_event::scope_import)
					scope = Asset_Config_Reset_Scope::Import_Only;
				else if (scope_text != asset_event::scope_all)
					logger.warn("Asset_Library::未知配置回退层级，按完整回退处理: {}", scope_text);
			}
			asset_config_reset(scope);
			return;
		}

		//扫描请求
		if (request->identity.tag == asset_event::scan)
		{
			//扫描报告
			Asset_Scan_Report report;
			bool ok = false;
			//指定根则登记后扫描；未指定则扫描全部已登记根
			if (request->config.contains(asset_event::field_root) &&
				request->config[asset_event::field_root].is_string())
			{
				const string root = request->config[asset_event::field_root].get<string>();
				if (!root.empty())
				{
					asset_root_add(root);
					ok = scan(root, report);
				}
				else
					ok = scan_all(report);
			}
			else
				ok = scan_all(report);

			//组装应答载荷
			nlohmann::json payload;
			payload[asset_event::field_success] = ok;
			payload[asset_event::field_count] = report.assets;
			nlohmann::json errors = nlohmann::json::array();
			for (const auto& error : report.errors)
			{
				nlohmann::json item = nlohmann::json::object();
				item[asset_event::field_path] = error.path;
				item[asset_event::field_message] = error.message;
				errors.push_back(item);
			}
			payload[asset_event::field_errors] = errors;
			event_reply(request, asset_event::scan_result, payload);
			return;
		}

		//查询请求
		if (request->identity.tag == asset_event::query)
		{
			//查询结果
			Asset_Meta meta;
			bool found = false;
			//优先按标识查询
			if (request->config.contains(asset_event::field_id) &&
				request->config[asset_event::field_id].is_string())
			{
				Asset_Id id{};
				if (asset_id_parse(request->config[asset_event::field_id].get<string>(), id))
					found = asset_meta_get(id, meta);
			}
			//其次按相对路径查询
			else if (request->config.contains(asset_event::field_path) &&
				request->config[asset_event::field_path].is_string())
			{
				Asset_Id id{};
				if (asset_id_get(request->config[asset_event::field_path].get<string>(), id))
					found = asset_meta_get(id, meta);
			}

			//组装应答载荷
			nlohmann::json payload;
			payload[asset_event::field_success] = found;
			if (found)
			{
				payload[asset_event::field_id] = asset_id_text(meta.id);
				payload[asset_event::field_path] = meta.source;
				payload[asset_event::field_type] = asset_type_text(meta.type);
				nlohmann::json dependencies = nlohmann::json::array();
				for (const auto& dependency : meta.dependencies)
					dependencies.push_back(asset_id_text(dependency));
				payload[asset_event::field_dependencies] = dependencies;
				payload[asset_event::field_generation] = asset_generation_get(meta.id);
			}
			event_reply(request, asset_event::query_result, payload);
			return;
		}
	}

	//发布变更事件
	bool Asset_Library::asset_changed_publish(const std::vector<Asset_Id>& ids,
		const std::string& reason)
	{
		//空集合不发布
		if (ids.empty())
			return false;

		//载荷与事件标识
		nlohmann::json payload;
		shared_ptr<Event> evt;
		//单条变更
		if (ids.size() == 1)
		{
			//相对路径（未登记时为空）
			string relative;
			asset_path_get(ids[0], relative);
			payload[asset_event::field_id] = asset_id_text(ids[0]);
			payload[asset_event::field_path] = relative;
			payload[asset_event::field_reason] = reason;
			evt = event_terminal.build(Event_Identity(asset_event::category, asset_event::changed));
		}
		//批量变更
		else
		{
			nlohmann::json id_texts = nlohmann::json::array();
			nlohmann::json paths = nlohmann::json::array();
			for (const auto& id : ids)
			{
				string relative;
				asset_path_get(id, relative);
				id_texts.push_back(asset_id_text(id));
				paths.push_back(relative);
			}
			payload[asset_event::field_ids] = id_texts;
			payload[asset_event::field_paths] = paths;
			payload[asset_event::field_reason] = reason;
			evt = event_terminal.build(Event_Identity(asset_event::category,
				asset_event::batch_changed));
		}

		//事件构造失败
		if (!evt)
		{
			logger.error("Asset_Library::变更事件构造失败");
			return false;
		}
		evt->config = payload;
		//组播发布
		return event_terminal.send(evt, acl_key);
	}
}

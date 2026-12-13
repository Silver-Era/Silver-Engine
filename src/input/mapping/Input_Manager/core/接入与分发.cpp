#include "../局部命名空间使用.h"
#include "Engine/EngineFoundation/src/log/日志系统运行包.h"
//获取字段校验工具
#include "Engine/EngineFoundation/src/detail/methods/package/数据校验工具.h"

//引擎命名空间
namespace SilverEngine
{
	//构造函数
	Input_Manager::Input_Manager(void)
	{
		//编号 0 保留为非法哨兵
		id_pool.set(1);
		//生成权限密钥（一次性生成，重复调用返回空，故兜底为 0）
		acl_key = event_terminal.key().value_or(0);
	}

	//事件中转站接入
	bool Input_Manager::attach(void)
	{
		//若已经接入
		if (attached)
			return true;

		//构造事件接收入口
		auto receive_entry = [this](shared_ptr<Event> evt) -> void
			{
				this->event_process(evt);
			};
		//注册事件接收入口（携带权限密钥）
		event_terminal->bind(Port_ID::Evt_Receiver, receive_entry, acl_key);

		//接入事件中转站（获取分配的用户身份密钥）
		if (!event_terminal.attach(acl_key))
		{
			logger.error("Input_Manager::事件中转站接入失败");
			return false;
		}
		//获取中转站身份密钥
		optional<uint64_t> broker_key = event_terminal.broker();
		//若中转站身份密钥未知
		if (!broker_key.has_value())
		{
			logger.error("Input_Manager::中转站身份密钥未知，订阅登记中止");
			return false;
		}

		//订阅事件标识清单
		vector<Event_Identity> needed_events{
			Event_Identity(input_event::category, input_event::create),
			Event_Identity(input_event::category, input_event::destroy),
			Event_Identity(input_event::category, input_event::reload),
			Event_Identity(input_event::category, input_event::forward),
			Event_Identity(input_event::category, input_event::text_route),
			Event_Identity(config_event::config, config_event::load)
		};
		//构造订阅事件清单
		json subscribed_events = json::array();
		//逐条写入订阅事件标识
		for (const auto& needed_event : needed_events)
		{
			//单条订阅事件标识
			json subscribed_event = json::object();
			subscribed_event[event_protocol::field_category] = needed_event.category;
			subscribed_event[event_protocol::field_tag] = needed_event.tag;
			subscribed_events.push_back(subscribed_event);
		}

		//构造订阅登记事件路径（定向至中转站）
		Event_Path path{};
		path.receiver = broker_key;
		//构造订阅登记事件
		shared_ptr<Event> attach_evt = event_terminal.build(path,
			Event_Identity(event_protocol::subscribed_events, event_protocol::add));
		//若事件构造失败
		if (!attach_evt)
		{
			logger.error("Input_Manager::订阅登记事件构造失败");
			return false;
		}
		//写入订阅清单
		attach_evt->config[event_protocol::field_subscribed_events] = subscribed_events;
		//发送订阅登记事件
		if (!event_terminal.send(attach_evt, acl_key))
		{
			logger.error("Input_Manager::订阅登记事件发送失败");
			return false;
		}

		//标记已接入
		attached = true;
		return true;
	}

	//事件处理
	void Input_Manager::event_process(shared_ptr<Event> evt)
	{
		//若事件为空
		if (!evt)
			return;

		//若为配置加载
		if (evt->identity.category == config_event::config && evt->identity.tag == config_event::load)
		{
			config_apply(evt->config);
			return;
		}
		//若事件分类不是输入
		if (evt->identity.category != input_event::category)
			return;

		//若为对象创建
		if (evt->identity.tag == input_event::create)
		{
			object_create(evt->config);
			return;
		}
		//若为对象销毁
		if (evt->identity.tag == input_event::destroy)
		{
			//若目标对象字段无效
			if (!detail::field_check<string>(evt->config, input_event::field_object))
				return;
			object_destroy(evt->config[input_event::field_object]);
			return;
		}
		//若为映射表重载
		if (evt->identity.tag == input_event::reload)
		{
			object_reload(evt->config);
			return;
		}
		//若为原始输入转发
		if (evt->identity.tag == input_event::forward)
		{
			raw_forward(evt);
			return;
		}
		//若为文本会话转发
		if (evt->identity.tag == input_event::text_route)
		{
			text_forward(evt);
			return;
		}
	}

	//语义命令中转
	void Input_Manager::command_relay(shared_ptr<Event> evt)
	{
		//若事件为空
		if (!evt)
		{
			logger.warn("Input_Manager::语义命令为空\n已忽略");
			return;
		}

		//获取映射语义与目标对象
		const string command = evt->config.value("command", string{});
		const string target = evt->config.value("target", string{});

		//若 Enter 的目标是发件对象自家子对象
		if (command == "Enter" && !target.empty() && object_is_child_of(target, evt->config.value(input_event::field_sender, string{})))
		{
			//构造子对象焦点请求
			json config = json::object();
			config["host"] = evt->config.value(input_event::field_sender, string{});
			config["child"] = target;
			//若携带帧号则一并透传
			if (evt->config.contains("frame"))
				config["frame"] = evt->config["frame"];
			//通知焦点系统
			focus_notify(input_event::child_focus, config);
			return;
		}

		//其余语义命令经中转站广播
		if (!event_terminal.send(evt, acl_key))
			logger.error("Input_Manager::语义命令中转失败");
	}

	//焦点系统定向通知
	void Input_Manager::focus_notify(const string& tag, const json& config)
	{
		//构造通知事件（组播投递，订阅者为焦点系统）
		auto evt = event_terminal.build(Event_Identity(input_event::category, tag));
		//若事件构造失败
		if (!evt)
		{
			logger.error("Input_Manager::焦点系统通知构造失败：{}", tag);
			return;
		}
		//写入通知载荷
		evt->config = config;
		//组播发送到焦点系统
		if (!event_terminal.send(evt, acl_key))
			logger.warn("Input_Manager::焦点系统通知发送失败：{}", tag);
	}

	//对象接收入口分发
	void Input_Manager::object_dispatch(const uint64_t& ID, shared_ptr<Event> evt)
	{
		//若事件为空
		if (!evt)
			return;
		//若事件分类不是输入
		if (evt->identity.category != input_event::category)
			return;
		//获取目标对象
		Input_Object* object = object_find(ID);
		//若目标对象不存在
		if (object == nullptr)
			return;

		//若为文本会话
		if (evt->identity.tag == input_event::text_session)
		{
			//构造文本语义事件
			auto text_evt = object->event_terminal.build(
				Event_Identity(input_event::category, input_event::text));
			//若事件构造失败
			if (!text_evt)
			{
				logger.error("Input_Manager::文本语义事件构造失败");
				return;
			}
			//写入会话载荷并广播
			text_evt->config = evt->config;
			//记录发起对象名（替代旧事件字符串发起者）
			text_evt->config[input_event::field_sender] = object->object_name;
			object->event_terminal.send(text_evt, object->acl_key);
			return;
		}
		//非原始输入帧不处理
		if (evt->identity.tag != input_event::raw_frame)
			return;
		//执行原始帧映射
		object_map(ID, evt->config);
	}
}
#include "../局部命名空间使用.h"
//获取事件协议
#include "../../Common/事件协议.h"
//获取日志系统
#include "src/log/日志系统运行包.h"
//获取数据校验工具
#include "src/detail/methods/package/数据校验工具.h"

namespace SilverEngine
{
	//构造函数
	Event_Terminal::Event_Terminal()
	{
		//启用随机数生成模式
		key_pool.set(Num_Allocate_Order::Random);
		//生成初始用户身份密钥（接入中转站时由中转站重新分配）
		user_key = key_pool.get();
		//生成终端身份密钥
		terminal_key = key_pool.get();
	}

	//空事件警告
	bool Event_Terminal::empty_event_warn(shared_ptr<Event> evt) const
	{
		//若事件为空
		if (!evt)
		{
			logger.warn("Event_Terminal::事件为空");
			logger.warn("Event_Terminal::处理终止");
			return true;
		}
		else
			return false;
	}

	//权限密钥生成
	optional<uint64_t> Event_Terminal::key(std::optional<uint64_t> primary_key)
	{
		//若权限密钥匹配成功
		if (primary_key == terminal_port.acl_key)
		{
			//若已存在旧权限密钥
			if (terminal_port.acl_key.has_value())
				//禁用旧权限密钥
				key_pool.ban(terminal_port.acl_key.value());
			//生成新权限密钥并返回
			return terminal_port.acl_key = key_pool.get();
		}
		//若权限密钥匹配失败则返回无效值
		else
			return nullopt;
	}

	//中转站身份密钥查询
	optional<uint64_t> Event_Terminal::broker(void) const
	{
		//返回中转站身份密钥
		return broker_key;
	}

	//用户身份密钥生成
	optional<uint64_t> Event_Terminal::identity(const uint64_t& acl_key)
	{
		//若权限密钥校验失败
		if (!terminal_port.acl_key_check(acl_key))
			//返回当前身份密钥
			return user_key;

		//若未接入事件中转站则自行生成身份密钥
		if (!is_attached)
		{
			//若已存在旧身份密钥
			if (user_key.has_value())
				//禁用旧身份密钥
				key_pool.ban(user_key.value());
			//生成新身份密钥
			user_key = key_pool.get();
			//返回当前身份密钥
			return user_key;
		}

		//若中转站身份密钥未知
		if (!broker_key.has_value())
		{
			logger.error("Event_Terminal::中转站身份密钥未知");
			logger.error("Event_Terminal::身份密钥更换失败");
			return user_key;
		}

		//构造身份密钥更换请求路径
		Event_Path path{};
		//记录请求发起者
		path.sender = user_key;
		//定向至中转站
		path.receiver = broker_key;
		//构造请求事件
		shared_ptr<Event> appliance = build(path,
			Event_Identity{ event_protocol::subscriber,event_protocol::identity_change });
		//若请求事件构造失败
		if (!appliance)
		{
			logger.error("Event_Terminal::请求事件构造失败");
			logger.error("Event_Terminal::旧身份密钥保持有效");
			return user_key;
		}

		//注入用户身份密钥
		appliance->config[event_protocol::field_user_key] =
			user_key.has_value() ? json(user_key.value()) : json(nullptr);
		//注入终端身份密钥
		appliance->config[event_protocol::field_terminal_key] =
			terminal_key.has_value() ? json(terminal_key.value()) : json(nullptr);
		//发送请求事件
		if (!send(appliance, terminal_port.acl_key.value_or(0)))
		{
			logger.error("Event_Terminal::身份密钥更换请求发送失败");
			logger.error("Event_Terminal::旧身份密钥保持有效");
			return user_key;
		}

		//若应答携带有效的新身份密钥
		if (detail::field_check<uint64_t>(appliance->config, event_protocol::field_user_key))
			//记录新身份密钥
			user_key = appliance->config[event_protocol::field_user_key].get<uint64_t>();
		else
		{
			logger.error("Event_Terminal::中转站响应失败");
			logger.error("Event_Terminal::旧身份密钥保持有效");
		}

		//返回当前身份密钥
		return user_key;
	}

	//事件构造
	shared_ptr<Event> Event_Terminal::build(void) const
	{
		return shared_ptr<Event>(new(nothrow)Event());
	}

	//事件构造 —— 事件表示构造
	shared_ptr<Event> Event_Terminal::build(const Event_Identity& identity) const
	{
		return shared_ptr<Event>(new(nothrow)Event(identity));
	}

	//事件构造 —— 对象表示构造
	shared_ptr<Event> Event_Terminal::build(const Event_Path& path,
		const Event_Identity& identity) const
	{
		return shared_ptr<Event>(new(nothrow)Event(path, identity));
	}

	//中转站接入
	std::optional<uint64_t> Event_Terminal::attach(const uint64_t& acl_key)
	{
		//若权限密钥校验失败
		if (!terminal_port.acl_key_check(acl_key))
			//返回接入失败(未分配新身份密钥)
			return nullopt;
		//若中转站接入端口未绑定
		if (!terminal_port.check(Port_ID::Broker_Attacher))
		{
			logger.error("Event_Terminal::事件中转站接入端口未绑定");
			logger.error("Event_Terminal::接入失败");
			//返回接入失败(未分配新身份密钥)
			return nullopt;
		}

		//构造接入信息
		shared_ptr<Event> attach_info = build();
		//若接入信息构造失败
		if (!attach_info)
		{
			logger.error("Event_Terminal::接入信息构造失败");
			logger.error("Event_Terminal::接入失败");
			return nullopt;
		}

		//注入用户身份密钥
		attach_info->config[event_protocol::field_user_key] =
			user_key.has_value() ? json(user_key.value()) : json(nullptr);
		//注入终端身份密钥
		attach_info->config[event_protocol::field_terminal_key] =
			terminal_key.has_value() ? json(terminal_key.value()) : json(nullptr);

		//封装事件接收器
		auto stream = [this](shared_ptr<Event> evt) -> void
			{
				//内部根据用户端口注册情况自动定向事件流
				this->receive(evt);
			};
		//接入中转站并获取应答
		shared_ptr<Event> response = (*terminal_port.broker_attacher)(attach_info, stream);
		//若中转站未返回应答
		if (!response)
		{
			logger.error("Event_Terminal::中转站未返回接入应答");
			logger.error("Event_Terminal::接入失败");
			return nullopt;
		}
		//若接入未成功
		if (!detail::field_check<bool>(response->config, event_protocol::field_subscribed) ||
			!response->config[event_protocol::field_subscribed].get<bool>())
		{
			logger.error("Event_Terminal::中转站驳回接入请求");
			logger.error("Event_Terminal::接入失败");
			return nullopt;
		}
		//若应答未携带用户身份密钥或中转站身份密钥
		if (!detail::field_check<uint64_t>(response->config, event_protocol::field_user_key) ||
			!detail::field_check<uint64_t>(response->config, event_protocol::field_broker_key))
		{
			logger.error("Event_Terminal::接入应答载荷无效");
			logger.error("Event_Terminal::接入失败");
			return nullopt;
		}

		//记录分配的用户身份密钥
		user_key = response->config[event_protocol::field_user_key].get<uint64_t>();
		//记录中转站身份密钥
		broker_key = response->config[event_protocol::field_broker_key].get<uint64_t>();
		//标记已接入中转站
		is_attached = true;
		//返回新身份密钥
		return user_key;
	}

	//事件发送 —— 单事件重载
	bool Event_Terminal::send(shared_ptr<Event> evt, const uint64_t& acl_key, bool upload_user_key) const
	{
		//若权限密钥校验失败
		if (!terminal_port.acl_key_check(acl_key))
		{
			logger.error("Event_Terminal::功能已锁定");
			return false;
		}
		else
		{
			//若事件为空
			if (empty_event_warn(evt))
				return false;

			//若事件未指定发起者
			if (!evt->path.sender.has_value() && user_key.has_value())
				//注入自身身份密钥
				evt->path.sender = user_key;
			//判断事件是否发往中转站（终端身份密钥只在此方向上传）
			const bool to_broker = broker_key.has_value() && evt->path.receiver.has_value() &&
				evt->path.receiver.value() == broker_key.value();
			//若需上传用户身份密钥且尚未携带
			if (upload_user_key && user_key.has_value() &&
				!evt->config.contains(event_protocol::field_user_key))
				//注入用户身份密钥
				evt->config[event_protocol::field_user_key] = user_key.value();
			//若发往中转站且未携带终端身份密钥
			if (to_broker && terminal_key.has_value() &&
				!evt->config.contains(event_protocol::field_terminal_key))
				//注入终端身份密钥
				evt->config[event_protocol::field_terminal_key] = terminal_key.value();

			//若注册单事件发送入口
			if (terminal_port.check(Port_ID::Evt_Sender))
			{
				//发送事件
				(*terminal_port.evt_sender)(evt);
				//返回发送成功
				return true;
			}
			//若注册多事件发送入口
			else if (terminal_port.check(Port_ID::Evts_Sender))
			{
				//降级使用多事件发送接口
				(*terminal_port.evts_sender)({ evt });
				//日志警告
				logger.warn("Event_Terminal::未注册单事件发送入口");
				logger.warn("Event_Terminal::现临时使用多事件发送入口接管逻辑");
				return true;
			}
			//若无可用接口则报错
			else
			{
				logger.error("Event_Terminal::未注册有效入口");
				return false;
			}
		}
	}

	//事件发送 —— 多事件重载
	bool Event_Terminal::send(vector<shared_ptr<Event>> events, const uint64_t& acl_key, bool upload_user_key) const
	{
		//若权限密钥校验失败
		if (!terminal_port.acl_key_check(acl_key))
		{
			logger.error("Event_Terminal::功能已锁定");
			return false;
		}
		else
		{
			//逐条注入发起者、用户身份密钥与（仅发往中转站时的）终端身份密钥
			for (auto& evt : events)
			{
				//若事件为空则跳过
				if (!evt)
					continue;
				//若事件未指定发起者
				if (!evt->path.sender.has_value() && user_key.has_value())
					//注入自身身份密钥
					evt->path.sender = user_key;
				//若需上传用户身份密钥且尚未携带
				if (upload_user_key && user_key.has_value() &&
					!evt->config.contains(event_protocol::field_user_key))
					//注入用户身份密钥
					evt->config[event_protocol::field_user_key] = user_key.value();
				//判断该事件是否发往中转站
				const bool to_broker = broker_key.has_value() && evt->path.receiver.has_value() &&
					evt->path.receiver.value() == broker_key.value();
				//若发往中转站且未携带终端身份密钥
				if (to_broker && terminal_key.has_value() &&
					!evt->config.contains(event_protocol::field_terminal_key))
					//注入终端身份密钥
					evt->config[event_protocol::field_terminal_key] = terminal_key.value();
			}

			//若注册多事件发送入口
			if (terminal_port.check(Port_ID::Evts_Sender))
			{
				//发送事件
				(*terminal_port.evts_sender)(events);
				//返回发送成功
				return true;
			}
			//若注册单事件发送入口
			else if (terminal_port.check(Port_ID::Evt_Sender))
			{
				//分多次发送事件
				for (auto& evt : events)
					(*terminal_port.evt_sender)(evt);
				//日志警告
				logger.warn("Event_Terminal::未注册多事件发送入口");
				logger.warn("Event_Terminal::现临时使用单事件发送入口接管逻辑");
				return true;
			}
			//若无可用接口则报错
			else
			{
				logger.error("Event_Terminal::未注册有效入口");
				return false;
			}
		}
	}

	//事件接收 —— 单事件重载
	void Event_Terminal::receive(shared_ptr<Event> evt)
	{
		//若事件为空
		if (empty_event_warn(evt))
			return;

		//若注册单事件接收入口
		if (terminal_port.check(Port_ID::Evt_Receiver))
			(*terminal_port.evt_receiver)(evt);
		//若注册多事件接收入口
		else if (terminal_port.check(Port_ID::Evts_Receiver))
		{
			//降级使用多事件接收接口
			(*terminal_port.evts_receiver)({ evt });
			//日志警告
			logger.warn("Event_Terminal::未注册单事件接收入口");
			logger.warn("Event_Terminal::现临时使用多事件接收入口接管逻辑");
		}
		//若未额外注册则使用原生通道
		else
			event_set.push_back(evt);
	}

	//事件接收 —— 多事件重载
	void Event_Terminal::receive(vector<shared_ptr<Event>> events)
	{
		//剔除空事件
		std::erase(events, nullptr);
		//若事件集合为空
		if (events.empty())
			return;

		//若注册多事件接收入口
		if (terminal_port.check(Port_ID::Evts_Receiver))
			(*terminal_port.evts_receiver)(events);
		//若注册单事件接收入口
		else if (terminal_port.check(Port_ID::Evt_Receiver))
		{
			//分多次接收事件
			for (auto& evt : events)
				(*terminal_port.evt_receiver)(evt);
			//日志警告
			logger.warn("Event_Terminal::未注册多事件接收入口");
			logger.warn("Event_Terminal::现临时使用单事件接收入口接管逻辑");
		}
		//若未额外注册则使用原生通道
		else
			event_set.insert(event_set.end(), events.begin(), events.end());
	}

	//订阅清单查询
	const vector<Event_Identity> Event_Terminal::subscriber_events_check(const uint64_t& acl_key) const
	{
		//订阅事件标识清单
		vector<Event_Identity> subscribed_events{};
		//若权限密钥校验失败
		if (!terminal_port.acl_key_check(acl_key))
			return subscribed_events;
		//若中转站身份密钥未知
		if (!broker_key.has_value())
		{
			logger.error("Event_Terminal::中转站身份密钥未知");
			logger.error("Event_Terminal::订阅清单查询失败");
			return subscribed_events;
		}

		//构造查询事件路径（定向至中转站）
		Event_Path path{};
		path.receiver = broker_key;
		//构造查询事件
		shared_ptr<Event> appliance = build(path,
			Event_Identity{ event_protocol::subscribed_events,event_protocol::check });
		//若查询事件构造失败
		if (!appliance)
		{
			logger.error("Event_Terminal::查询事件构造失败");
			return subscribed_events;
		}
		//发送查询事件
		if (!send(appliance, acl_key))
		{
			logger.error("Event_Terminal::订阅清单查询发送失败");
			return subscribed_events;
		}
		//若应答未携带订阅清单
		if (!detail::field_check<json>(appliance->config, event_protocol::field_subscribed_events) ||
			!appliance->config[event_protocol::field_subscribed_events].is_array())
		{
			logger.error("Event_Terminal::订阅清单应答无效");
			return subscribed_events;
		}
		//逐条解析订阅清单
		for (const auto& item : appliance->config[event_protocol::field_subscribed_events])
		{
			//若条目字段无效则跳过
			if (!detail::field_check<string>(item, event_protocol::field_category) ||
				!detail::field_check<string>(item, event_protocol::field_tag))
				continue;
			//记录订阅事件标识
			subscribed_events.emplace_back(item[event_protocol::field_category],
				item[event_protocol::field_tag]);
		}

		//返回订阅清单
		return subscribed_events;
	}

	//事件查阅
	const vector<shared_ptr<Event>>* Event_Terminal::query(const uint64_t& acl_key) const
	{
		//若权限密钥校验失败
		if (!terminal_port.acl_key_check(acl_key))
		{
			logger.error("Event_Terminal::功能已锁定");
			return nullptr;
		}
		//若密钥校验通过则发送事件集合
		else
			return &event_set;		
	}

	//事件清空
	bool Event_Terminal::clear(const uint64_t& acl_key)
	{
		//若权限密钥校验失败
		if (!terminal_port.acl_key_check(acl_key))
		{
			logger.error("Event_Terminal::功能已锁定");
			return false;
		}
		//若密钥校验通过则清空事件结合
		else
		{
			event_set.clear();
			//返回清空成功
			return true;
		}
	}

}

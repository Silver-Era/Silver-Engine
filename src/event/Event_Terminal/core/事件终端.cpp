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

	//中转站协议应答拦截（待应答接收器存在时消费一次）
	bool Event_Terminal::reply_take(const std::shared_ptr<Event>& evt)
	{
		//若事件为空或不存在待应答接收器
		if (!evt || !pending_reply)
			return false;
		//若事件未携带协议处理结果字段（仅协议应答携带）
		if (!detail::field_check<bool>(evt->config, event_protocol::field_success))
			return false;

		//取出待应答接收器并解除挂起
		auto handler = pending_reply;
		pending_reply = nullptr;
		//交由待应答接收器处理
		handler(evt);

		//标记事件已被应答通道消费
		return true;
	}

	//中转站协议请求（注入身份密钥、定向中转站、等待一次性应答）
	bool Event_Terminal::broker_request(const uint64_t& acl_key, const char* category, const char* tag,
		const nlohmann::json& payload, std::shared_ptr<Event>& reply) const
	{
		//清空应答缓存
		reply.reset();
		//若权限密钥校验失败
		if (!terminal_port.acl_key_check(acl_key))
			return false;
		//若已存在待应答接收器（禁止重入）
		if (pending_reply)
		{
			logger.error("Event_Terminal::中转站协议请求重入");
			return false;
		}
		//若中转站身份密钥未知
		if (!broker_key.has_value())
		{
			logger.error("Event_Terminal::中转站身份密钥未知");
			logger.error("Event_Terminal::中转站协议请求终止");
			return false;
		}

		//构造定向至中转站的请求路径
		Event_Path path{};
		path.receiver = broker_key;
		//构造请求事件
		shared_ptr<Event> appliance = build(path, Event_Identity{ category, tag });
		//若请求事件构造失败
		if (!appliance)
		{
			logger.error("Event_Terminal::请求事件构造失败");
			return false;
		}

		//写入请求载荷
		appliance->config = payload;
		//注入用户身份密钥
		appliance->config[event_protocol::field_user_key] =
			user_key.has_value() ? json(user_key.value()) : json(nullptr);
		//注入终端身份密钥（仅本通道上传，供中转站鉴权）
		appliance->config[event_protocol::field_terminal_key] =
			terminal_key.has_value() ? json(terminal_key.value()) : json(nullptr);

		//挂起一次性应答接收器
		pending_reply = [&reply](shared_ptr<Event> response)
			{
				//缓存中转站应答
				reply = response;
			};
		//发送请求事件
		const bool sent = send(appliance, acl_key);
		//解除一次性应答接收器
		pending_reply = nullptr;
		//若请求未能发出
		if (!sent)
		{
			logger.error("Event_Terminal::中转站协议请求发送失败");
			return false;
		}
		//若未收到中转站应答
		if (!reply)
		{
			logger.error("Event_Terminal::未收到中转站应答");
			return false;
		}

		//返回请求完成
		return true;
	}

	//订阅事件变更（订阅登记/订阅注销共用）
	bool Event_Terminal::subscriber_events_change(const uint64_t& acl_key, const char* tag,
		const std::vector<Event_Identity>& identities)
	{
		//构造订阅事件清单
		json subscribed_events = json::array();
		//逐条写入订阅事件标识
		for (const auto& identity : identities)
		{
			//单条订阅事件标识
			json entry = json::object();
			entry[event_protocol::field_category] = identity.category;
			entry[event_protocol::field_tag] = identity.tag;
			subscribed_events.push_back(entry);
		}
		//构造请求载荷
		json payload = json::object();
		payload[event_protocol::field_subscribed_events] = subscribed_events;

		//发送订阅事件变更请求并获取应答
		shared_ptr<Event> reply = nullptr;
		if (!broker_request(acl_key, event_protocol::subscribed_events, tag, payload, reply))
			return false;
		//若应答标记处理成功
		if (detail::field_check<bool>(reply->config, event_protocol::field_success) &&
			reply->config[event_protocol::field_success].get<bool>())
			return true;

		//记录协议处理失败
		logger.error("Event_Terminal::订阅事件变更被驳回");
		//若应答携带失败原因码
		if (detail::field_check<string>(reply->config, event_protocol::field_error))
			logger.error("Event_Terminal::失败原因 {}",
				reply->config[event_protocol::field_error].get<string>());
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

		//构造身份密钥更换请求载荷
		const json payload = json::object();
		//发送身份密钥更换请求并获取应答
		shared_ptr<Event> reply = nullptr;
		if (!broker_request(acl_key, event_protocol::subscriber, event_protocol::identity_change,
			payload, reply))
		{
			logger.error("Event_Terminal::身份密钥更换请求失败");
			logger.error("Event_Terminal::旧身份密钥保持有效");
			return user_key;
		}
		//若应答标记处理失败
		if (!detail::field_check<bool>(reply->config, event_protocol::field_success) ||
			!reply->config[event_protocol::field_success].get<bool>())
		{
			logger.error("Event_Terminal::中转站驳回身份密钥更换请求");
			//若应答携带失败原因码
			if (detail::field_check<string>(reply->config, event_protocol::field_error))
				logger.error("Event_Terminal::失败原因 {}",
					reply->config[event_protocol::field_error].get<string>());
			logger.error("Event_Terminal::旧身份密钥保持有效");
			return user_key;
		}
		//若应答未携带新身份密钥
		if (!detail::field_check<uint64_t>(reply->config, event_protocol::field_user_key))
		{
			logger.error("Event_Terminal::身份密钥更换应答无效");
			logger.error("Event_Terminal::旧身份密钥保持有效");
			return user_key;
		}

		//禁用旧身份密钥
		if (user_key.has_value())
			key_pool.ban(user_key.value());
		//记录新身份密钥
		user_key = reply->config[event_protocol::field_user_key].get<uint64_t>();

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
	bool Event_Terminal::send(shared_ptr<Event> evt, const uint64_t& acl_key) const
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
	bool Event_Terminal::send(vector<shared_ptr<Event>> events, const uint64_t& acl_key) const
	{
		//若权限密钥校验失败
		if (!terminal_port.acl_key_check(acl_key))
		{
			logger.error("Event_Terminal::功能已锁定");
			return false;
		}
		else
		{
			//逐条注入发起者
			for (auto& evt : events)
			{
				//若事件为空则跳过
				if (!evt)
					continue;
				//若事件未指定发起者
				if (!evt->path.sender.has_value() && user_key.has_value())
					//注入自身身份密钥
					evt->path.sender = user_key;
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

		//若事件已由中转站协议应答通道消费
		if (reply_take(evt))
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

		//若存在待应答接收器
		if (pending_reply)
		{
			//逐条分拣中转站协议应答
			for (auto it = events.begin(); it != events.end();)
			{
				//若事件已由中转站协议应答通道消费则移除
				if (reply_take(*it))
					it = events.erase(it);
				else
					++it;
			}
			//若剩余事件为空
			if (events.empty())
				return;
		}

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

	//订阅事件登记
	bool Event_Terminal::subscriber_events_add(const uint64_t& acl_key,
		const std::vector<Event_Identity>& identities)
	{
		//发起订阅登记请求
		return subscriber_events_change(acl_key, event_protocol::add, identities);
	}

	//订阅事件注销
	bool Event_Terminal::subscriber_events_remove(const uint64_t& acl_key,
		const std::vector<Event_Identity>& identities)
	{
		//发起订阅注销请求
		return subscriber_events_change(acl_key, event_protocol::remove, identities);
	}

	//订阅清单查询
	optional<vector<Event_Identity>> Event_Terminal::subscriber_events_check(const uint64_t& acl_key) const
	{
		//构造查询请求载荷
		const json payload = json::object();
		//发送订阅清单查询请求并获取应答
		shared_ptr<Event> reply = nullptr;
		if (!broker_request(acl_key, event_protocol::subscribed_events,
			event_protocol::check, payload, reply))
			return nullopt;
		//若应答标记处理失败
		if (!detail::field_check<bool>(reply->config, event_protocol::field_success) ||
			!reply->config[event_protocol::field_success].get<bool>())
		{
			logger.error("Event_Terminal::订阅清单查询被驳回");
			//若应答携带失败原因码
			if (detail::field_check<string>(reply->config, event_protocol::field_error))
				logger.error("Event_Terminal::失败原因 {}",
					reply->config[event_protocol::field_error].get<string>());
			return nullopt;
		}
		//若应答未携带订阅清单
		if (!detail::field_check<json>(reply->config, event_protocol::field_subscribed_events) ||
			!reply->config[event_protocol::field_subscribed_events].is_array())
		{
			logger.error("Event_Terminal::订阅清单应答无效");
			return nullopt;
		}

		//订阅事件标识清单
		vector<Event_Identity> subscribed_events{};
		//逐条解析订阅清单
		for (const auto& item : reply->config[event_protocol::field_subscribed_events])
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

	//中转站退出
	bool Event_Terminal::detach(const uint64_t& acl_key)
	{
		//构造退出请求载荷
		const json payload = json::object();
		//发送退出请求并获取应答
		shared_ptr<Event> reply = nullptr;
		if (!broker_request(acl_key, event_protocol::subscriber, event_protocol::detach,
			payload, reply))
			return false;
		//若应答标记处理失败
		if (!detail::field_check<bool>(reply->config, event_protocol::field_success) ||
			!reply->config[event_protocol::field_success].get<bool>())
		{
			logger.error("Event_Terminal::中转站退出请求被驳回");
			//若应答携带失败原因码
			if (detail::field_check<string>(reply->config, event_protocol::field_error))
				logger.error("Event_Terminal::失败原因 {}",
					reply->config[event_protocol::field_error].get<string>());
			return false;
		}

		//清除接入状态（用户身份密钥保留供重接入）
		is_attached = false;
		broker_key = nullopt;

		//返回退出成功
		return true;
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

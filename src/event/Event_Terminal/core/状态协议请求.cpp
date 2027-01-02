#include "../局部命名空间使用.h"
//获取事件协议
#include "../../Common/事件协议.h"
//获取日志系统
#include "src/log/日志系统运行包.h"
//获取数据校验工具
#include "src/detail/methods/package/数据校验工具.h"

namespace SilverEngine
{
	//中转站接入
	optional<uint64_t> Event_Terminal::attach(const uint64_t& acl_key)
	{
		//若权限密钥校验失败
		if (!terminal_port.acl_key_check(acl_key))
			//返回接入失败(未分配新身份密钥)
			return nullopt;
		//若中转站接入端口未绑定
		else if (!terminal_port.check(Port_ID::Broker_Attacher))
		{
			logger.error("Event_Terminal::事件中转站接入端口未绑定");
			logger.error("Event_Terminal::接入失败");
			//返回接入失败(未分配新身份密钥)
			return nullopt;
		}
		//若身份密钥未生成
		else if (!user_key.has_value() || !terminal_key.has_value())
		{
			logger.error("Event_Terminal::初始身份密钥未生成");
			logger.error("Event_Terminal::接入失败");
			//返回接入失败(未分配新身份密钥)
			return nullopt;
		}

		//构造接入声明
		shared_ptr<Event> attach_state = build();
		//若接入声明构造失败
		if (!attach_state)
		{
			logger.error("Event_Terminal::接入信息构造失败");
			logger.error("Event_Terminal::接入失败");
			return nullopt;
		}

		//注入用户身份密钥
		attach_state->config[evt_protocol::F_user_key] = user_key.value();
		//注入终端身份密钥
		attach_state->config[evt_protocol::F_terminal_key] = terminal_key.value();
		//封装事件接收器
		auto stream = [this](shared_ptr<Event> evt) -> void
			{
				//内部根据用户端口注册情况自动定向事件流
				this->receive(evt);
			};

		//接入中转站并获取应答
		shared_ptr<Event> response = (*terminal_port.broker_attacher)(attach_state, stream);
		//若中转站未返回应答
		if (!response)
		{
			logger.error("Event_Terminal::中转站未返回接入应答");
			logger.error("Event_Terminal::接入失败");
			return nullopt;
		}
		//若接入未成功
		else if (!detail::field_check<bool>(response->config, evt_protocol::F_subscribed) ||
			!response->config[evt_protocol::F_subscribed].get<bool>())
		{
			logger.error("Event_Terminal::中转站驳回接入请求");
			logger.error("Event_Terminal::接入失败");
			return nullopt;
		}
		//若应答未携带用户身份密钥或中转站身份密钥
		else if (!detail::field_check<uint64_t>(response->config, evt_protocol::F_user_key) ||
			!detail::field_check<uint64_t>(response->config, evt_protocol::F_broker_key))
		{
			logger.error("Event_Terminal::接入应答载荷无效");
			logger.error("Event_Terminal::接入失败");
			return nullopt;
		}

		//记录分配的用户身份密钥
		user_key = response->config[evt_protocol::F_user_key].get<uint64_t>();
		//记录中转站身份密钥
		broker_key = response->config[evt_protocol::F_broker_key].get<uint64_t>();
		//标记已接入中转站
		is_attached = true;
		//返回新身份密钥
		return user_key;
	}

	//中转站退出
	bool Event_Terminal::detach(const uint64_t& acl_key)
	{
		//构造请求事件
		shared_ptr<Event> appliance = build
		(Event_Identity{ evt_protocol::subscriber, evt_protocol::detach }, json{});
		//构造应答接收事件
		shared_ptr<Event> reply = nullptr;
		//若应答接收失败
		if (!broker_request(acl_key, appliance,reply))
			return false;
		//若应答标记处理失败
		if (!detail::field_check<bool>(reply->config, evt_protocol::F_success) ||
			!reply->config[evt_protocol::F_success].get<bool>())
		{
			logger.error("Event_Terminal::中转站退出请求被驳回");
			//若应答携带失败原因码
			if (detail::field_check<string>(reply->config, evt_protocol::F_error))
				logger.error("Event_Terminal::失败原因 {}",
					reply->config[evt_protocol::F_error].get<string>());
			return false;
		}

		//清除接入状态
		is_attached = false;
		broker_key = nullopt;

		//返回退出成功
		return true;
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

		//构造请求事件
		shared_ptr<Event> appliance = build
		(Event_Identity{ evt_protocol::subscriber, evt_protocol::identity_change }, json{});
		//构造应答接收事件
		shared_ptr<Event> reply = nullptr;
		//若应答接收失败
		if (!broker_request(acl_key,appliance, reply))
		{
			logger.error("Event_Terminal::身份密钥更换请求失败");
			logger.error("Event_Terminal::旧身份密钥保持有效");
			return user_key;
		}
		//若应答标记处理失败
		if (!detail::field_check<bool>(reply->config, evt_protocol::F_success) ||
			!reply->config[evt_protocol::F_success].get<bool>())
		{
			logger.error("Event_Terminal::中转站驳回身份密钥更换请求");
			//若应答携带失败原因码
			if (detail::field_check<string>(reply->config, evt_protocol::F_error))
				logger.error("Event_Terminal::失败原因 {}",
					reply->config[evt_protocol::F_error].get<string>());
			logger.error("Event_Terminal::旧身份密钥保持有效");
			return user_key;
		}
		//若应答未携带新身份密钥
		if (!detail::field_check<uint64_t>(reply->config, evt_protocol::F_user_key))
		{
			logger.error("Event_Terminal::身份密钥更换应答无效");
			logger.error("Event_Terminal::旧身份密钥保持有效");
			return user_key;
		}

		//禁用旧身份密钥
		if (user_key.has_value())
			key_pool.ban(user_key.value());
		//记录新身份密钥
		user_key = reply->config[evt_protocol::F_user_key].get<uint64_t>();

		//返回当前身份密钥
		return user_key;
	}

}

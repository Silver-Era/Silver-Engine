#include "../局部命名空间使用.h"
//获取事件协议
#include "../../Common/事件协议.h"
//获取日志系统
#include "src/log/日志系统运行包.h"
//获取数据校验工具
#include "src/detail/methods/package/数据校验工具.h"

namespace SilverEngine
{
	//中转站协议应答拦截（待应答接收器存在时消费一次）
	bool Event_Terminal::reply_take(const std::shared_ptr<Event> evt)
	{
		//若事件为空或不存在待应答接收器
		if (!evt || !pending_reply)
			return false;
		//若事件未携带协议处理结果字段（仅协议应答携带）
		if (!detail::field_check<bool>(evt->config, evt_protocol::F_success))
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
	bool Event_Terminal::broker_request(const uint64_t& acl_key,
		std::shared_ptr<Event> appliance, std::shared_ptr<Event>& reply) const
	{
		//若权限密钥校验失败
		if (!terminal_port.acl_key_check(acl_key))
			return false;
		//若已存在待应答接收器（禁止重入）
		if (pending_reply)
		{
			logger.error("Event_Terminal::中转站协议请求重入");
			return false;
		}
		//若身份密钥未生成
		else if (!user_key.has_value() || !terminal_key.has_value())
		{
			logger.error("Event_Terminal::初始身份密钥未生成");
			logger.error("Event_Terminal::中转站协议请求终止");
			return false;
		}
		//若中转站身份密钥未知
		else if (!broker_key.has_value())
		{
			logger.error("Event_Terminal::中转站身份密钥未知");
			logger.error("Event_Terminal::中转站协议请求终止");
			return false;
		}
		//若请求事件无效
		else if (!appliance)
		{
			logger.error("Event_Terminal::请求事件无效");
			logger.error("Event_Terminal::中转站协议请求终止");
			return false;
		}

		//构造请求事件并定向中转站
		appliance->path = Event_Path{ user_key.value(),broker_key.value()};
		//若请求事件构造失败
		if (!appliance)
		{
			logger.error("Event_Terminal::请求事件构造失败");
			return false;
		}

		//注入用户身份密钥
		appliance->config[evt_protocol::F_user_key] = user_key.value();
		//注入终端身份密钥（仅本通道上传，供中转站鉴权）
		appliance->config[evt_protocol::F_terminal_key] = terminal_key.value();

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
		else if (!reply)
		{
			logger.error("Event_Terminal::未收到中转站应答");
			return false;
		}

		//返回请求完成
		return true;
	}

}

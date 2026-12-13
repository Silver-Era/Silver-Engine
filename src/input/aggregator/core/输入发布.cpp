#include "../局部命名空间使用.h"
//输入聚合器声明（含事件终端）
#include "Engine/EngineSystem/src/input/aggregator/输入聚合.h"
//原始帧载荷构造
#include "Engine/EngineSystem/src/input/aggregator/系统输入桥.h"
//输入事件词汇
#include "Engine/EngineSystem/src/input/common/输入事件.h"
//中转站协议（订阅者退出）
#include "Engine/EngineFoundation/src/event/Common/事件协议.h"
//日志
#include "Engine/EngineFoundation/src/log/日志系统运行包.h"

namespace SilverEngine
{
	//构造（生成事件终端权限密钥）
	Input_Aggregator::Input_Aggregator(void)
	{
		//一次性生成密钥（重复调用返回空，故兜底为 0）
		acl_key = event_terminal.key().value_or(0);
	}

	//接入事件中转站（懒接入）
	bool Input_Aggregator::attach(void)
	{
		//已接入则幂等成功
		if (attached_flag)
			return true;
		/*
		端口未绑定则静默跳过
		应用层可能晚于窗口创建完成端口绑定，故不做一次性硬失败，留待后续帧重试。
		*/
		if (!event_terminal->check(Port_ID::Broker_Attacher) ||
			!event_terminal->check(Port_ID::Evt_Sender))
		{
			//仅提示一次，避免逐帧刷屏
			if (!attach_warned)
			{
				logger.debug("输入聚合器::事件端口未绑定，原始帧暂不发布");
				attach_warned = true;
			}
			return false;
		}
		//接入中转站
		if (!event_terminal.attach(acl_key))
		{
			logger.warn("输入聚合器::事件中转站接入失败");
			return false;
		}
		attached_flag = true;
		return true;
	}

	//退出事件中转站
	void Input_Aggregator::detach(void)
	{
		//未接入则忽略
		if (!attached_flag)
			return;
		//获取中转站身份密钥
		std::optional<uint64_t> broker_key = event_terminal.broker();
		//若中转站身份密钥未知
		if (!broker_key.has_value())
		{
			logger.warn("输入聚合器::中转站身份密钥未知，退出请求跳过");
			attached_flag = false;
			return;
		}

		//构造订阅者退出事件路径（定向至中转站）
		Event_Path path{};
		path.receiver = broker_key;
		//构造订阅者退出事件
		auto evt = event_terminal.build(path,
			Event_Identity(event_protocol::subscriber, event_protocol::detach));
		//若事件构造成功则发送
		if (evt)
			event_terminal.send(evt, acl_key);
		//清除接入标记（密钥保留供重接入）
		attached_flag = false;
	}

	//是否已接入
	bool Input_Aggregator::attached(void) const
	{
		return attached_flag;
	}

	//原始帧文本模式设置
	void Input_Aggregator::raw_text_mode_set(bool enabled)
	{
		raw_text_mode = enabled;
	}

	//原始帧文本模式
	bool Input_Aggregator::raw_text_mode_get(void) const
	{
		return raw_text_mode;
	}

	//发布本帧原始输入
	void Input_Aggregator::raw_publish(void)
	{
		//未接入则尝试懒接入（失败跳过发布）
		if (!attach())
			return;
		//构造载荷
		nlohmann::json payload;
		if (!input_bridge::raw_build(frame, raw_text_mode, payload, window_id))
			return;
		//构造组播事件（接收者留空 = 组播，订阅 Input/Raw 的模块自动收取）
		auto evt = event_terminal.build(
			Event_Identity(input_event::category, input_event::raw));
		if (!evt)
		{
			logger.error("输入聚合器::原始帧事件构造失败");
			return;
		}
		evt->config = std::move(payload);
		//发布
		if (!event_terminal.send(evt, acl_key))
			logger.warn("输入聚合器::原始帧发布失败");
	}
}

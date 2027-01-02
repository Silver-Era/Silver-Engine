#include "../局部命名空间使用.h"
//获取事件协议
#include "../../Common/事件协议.h"
//获取日志系统
#include "src/log/日志系统运行包.h"
//获取数据校验工具
#include "src/detail/methods/package/数据校验工具.h"

namespace SilverEngine
{
	//事件构造
	shared_ptr<Event> Event_Terminal::build(void) const
	{
		return shared_ptr<Event>(new(nothrow)Event());
	}

	//含参事件构造 —— 以事件标识构造
	shared_ptr<Event> Event_Terminal::build(const Event_Identity& identity)const
	{
		return shared_ptr<Event>(new(nothrow)Event(identity));
	}

	//含参事件构造 —— 以事件路径构造
	shared_ptr<Event> Event_Terminal::build(const Event_Path& path)const
	{
		return shared_ptr<Event>(new(nothrow)Event(path));
	}

	//含参事件构造 —— 以事件载荷构造
	shared_ptr<Event> Event_Terminal::build(const nlohmann::json& config)const
	{
		return shared_ptr<Event>(new(nothrow)Event(config));
	}

	//含参事件构造 —— 路径标识混合构造
	shared_ptr<Event> Event_Terminal::build(const Event_Path& path, const Event_Identity& identity)const
	{
		return shared_ptr<Event>(new(nothrow)Event(path,identity));
	}

	//含参事件构造 —— 路径载荷混合构造
	shared_ptr<Event> Event_Terminal::build(const Event_Path& path, const nlohmann::json& config)const
	{
		return shared_ptr<Event>(new(nothrow)Event(path,config));
	}

	//含参事件构造 —— 标识载荷混合构造
	shared_ptr<Event> Event_Terminal::build(const Event_Identity& identity, const nlohmann::json& config)const
	{
		return shared_ptr<Event>(new(nothrow)Event(identity,config));
	}

	//含参事件构造 —— 全量构造
	shared_ptr<Event> Event_Terminal::build(const Event_Path& path, const Event_Identity& identity,
		const nlohmann::json& config)const
	{
		return shared_ptr<Event>(new(nothrow)Event(path,identity,config));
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
	bool Event_Terminal::send(vector<shared_ptr<Event>> evts, const uint64_t& acl_key) const
	{
		//若权限密钥校验失败
		if (!terminal_port.acl_key_check(acl_key))
		{
			logger.error("Event_Terminal::功能已锁定");
			return false;
		}
		else
		{
			//若注册多事件发送入口
			if (terminal_port.check(Port_ID::Evts_Sender))
			{
				//发送事件
				(*terminal_port.evts_sender)(evts);
				//返回发送成功
				return true;
			}
			//若注册单事件发送入口
			else if (terminal_port.check(Port_ID::Evt_Sender))
			{
				//分多次发送事件
				for (auto& evt : evts)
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
	void Event_Terminal::receive(vector<shared_ptr<Event>> evts)
	{
		//剔除空事件
		std::erase(evts, nullptr);
		//若事件集合为空
		if (evts.empty())
			return;

		//若存在待应答接收器
		if (pending_reply)
		{
			//逐条分拣中转站协议应答
			for (auto it = evts.begin(); it != evts.end();)
			{
				//若事件已由中转站协议应答通道消费则移除
				if (reply_take(*it))
					it = evts.erase(it);
				else
					++it;
			}
			//若剩余事件为空
			if (evts.empty())
				return;
		}

		//若注册多事件接收入口
		if (terminal_port.check(Port_ID::Evts_Receiver))
			(*terminal_port.evts_receiver)(evts);
		//若注册单事件接收入口
		else if (terminal_port.check(Port_ID::Evt_Receiver))
		{
			//分多次接收事件
			for (auto& evt : evts)
				(*terminal_port.evt_receiver)(evt);
			//日志警告
			logger.warn("Event_Terminal::未注册多事件接收入口");
			logger.warn("Event_Terminal::现临时使用单事件接收入口接管逻辑");
		}
		//若未额外注册则使用原生通道
		else
			event_set.insert(event_set.end(), evts.begin(), evts.end());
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

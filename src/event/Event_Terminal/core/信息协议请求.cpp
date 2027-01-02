#include "../局部命名空间使用.h"
//获取事件协议
#include "../../Common/事件协议.h"
//获取日志系统
#include "src/log/日志系统运行包.h"
//获取数据校验工具
#include "src/detail/methods/package/数据校验工具.h"

namespace SilverEngine
{
	//中转站身份密钥查询
	optional<uint64_t> Event_Terminal::broker(void) const
	{
		//返回中转站身份密钥
		return broker_key;
	}

	//订阅事件变更（订阅登记/订阅注销共用）
	bool Event_Terminal::subscriber_evts_change(const uint64_t& acl_key, const char* tag,
		const std::vector<Event_Identity>& identities)
	{
		//构造请求事件
		shared_ptr<Event> appliance = build
		(Event_Identity{ evt_protocol::subscribed_evts, tag }, json{});
		//构造应答接收事件
		shared_ptr<Event> reply = nullptr;

		//构造订阅事件清单
		json subscribed_evts = json::array();
		//逐条写入订阅事件标识
		for (const auto& identity : identities)
		{
			//单条订阅事件标识
			json entry = json::object();
			entry[evt_protocol::F_category] = identity.category;
			entry[evt_protocol::F_tag] = identity.tag;
			subscribed_evts.push_back(entry);
		}
		appliance->config[evt_protocol::F_subscribed_evts] = subscribed_evts;

		//若应答接收失败
		if (!broker_request(acl_key,appliance,reply))
			return false;
		//若应答标记处理成功
		if (detail::field_check<bool>(reply->config, evt_protocol::F_success) &&
			reply->config[evt_protocol::F_success].get<bool>())
			return true;

		//记录协议处理失败
		logger.error("Event_Terminal::订阅事件变更被驳回");
		//若应答携带失败原因码
		if (detail::field_check<string>(reply->config, evt_protocol::F_error))
			logger.error("Event_Terminal::失败原因 {}",
				reply->config[evt_protocol::F_error].get<string>());
		return false;
	}

	//订阅事件登记
	bool Event_Terminal::subscriber_evts_add(const uint64_t& acl_key,
		const std::vector<Event_Identity>& identities)
	{
		//发起订阅登记请求
		return subscriber_evts_change(acl_key, evt_protocol::add, identities);
	}

	//订阅事件注销
	bool Event_Terminal::subscriber_evts_remove(const uint64_t& acl_key,
		const std::vector<Event_Identity>& identities)
	{
		//发起订阅注销请求
		return subscriber_evts_change(acl_key, evt_protocol::remove, identities);
	}

	//订阅清单查询
	optional<vector<Event_Identity>> Event_Terminal::subscriber_evts_check(const uint64_t& acl_key) const
	{
		//构造请求事件
		shared_ptr<Event> appliance = build
		(Event_Identity{ evt_protocol::subscribed_evts,evt_protocol::check }, json{});
		//构造应答接收事件
		shared_ptr<Event> reply = nullptr;
		//若应答接收失败
		if (!broker_request(acl_key,appliance, reply))
			return nullopt;
		//若应答标记处理失败
		if (!detail::field_check<bool>(reply->config, evt_protocol::F_success) ||
			!reply->config[evt_protocol::F_success].get<bool>())
		{
			logger.error("Event_Terminal::订阅清单查询被驳回");
			//若应答携带失败原因码
			if (detail::field_check<string>(reply->config, evt_protocol::F_error))
				logger.error("Event_Terminal::失败原因 {}",
					reply->config[evt_protocol::F_error].get<string>());
			return nullopt;
		}
		//若应答未携带订阅清单
		if (!detail::field_check<json>(reply->config, evt_protocol::F_subscribed_evts) ||
			!reply->config[evt_protocol::F_subscribed_evts].is_array())
		{
			logger.error("Event_Terminal::订阅清单应答无效");
			return nullopt;
		}

		//订阅事件标识清单
		vector<Event_Identity> subscribed_evts{};
		//逐条解析订阅清单
		for (const auto& item : reply->config[evt_protocol::F_subscribed_evts])
		{
			//若条目字段无效则跳过
			if (!detail::field_check<string>(item, evt_protocol::F_category) ||
				!detail::field_check<string>(item, evt_protocol::F_tag))
				continue;
			//记录订阅事件标识
			subscribed_evts.emplace_back(item[evt_protocol::F_category],
				item[evt_protocol::F_tag]);
		}

		//返回订阅清单
		return subscribed_evts;
	}

}

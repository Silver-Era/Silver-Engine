#pragma once
#include <functional>
#include <memory>
#include <string>
#include <vector>
#include <nlohmann/json.hpp>

//获取事件中转器
#include "Engine/EngineFoundation/src/event/Event_Broker/事件中转器.h"
//获取事件协议
#include "Engine/EngineFoundation/src/event/Common/事件协议.h"

//事件中转器测试公共辅助
namespace event_broker_test
{
	//事件类型简写
	using SilverEngine::Event;
	using SilverEngine::Event_Identity;
	using SilverEngine::Event_Path;
	namespace protocol = SilverEngine::event_protocol;

	//构造测试事件
	inline std::shared_ptr<Event> make_event(const std::string& category, const std::string& tag,
		const nlohmann::json& config = nlohmann::json::object())
	{
		//构造事件并写入载荷
		std::shared_ptr<Event> evt = std::make_shared<Event>(Event_Identity(category, tag));
		evt->config = config;
		return evt;
	}

	//订阅者接入结果
	struct Attach_Result
	{
		//接入是否成功
		bool ok = false;
		//订阅者用户身份密钥
		uint64_t user_key = 0;
		//中转站身份密钥
		uint64_t broker_key = 0;
	};

	//接入中转站（seed_key 为订阅者自带的初始密钥，terminal_key 为终端身份密钥）
	inline Attach_Result attach_subscriber(SilverEngine::Event_Broker& broker, uint64_t seed_key,
		uint64_t terminal_key, std::function<void(std::shared_ptr<Event>)> receiver)
	{
		//接入结果
		Attach_Result result{};
		//构造接入信息
		std::shared_ptr<Event> info = std::make_shared<Event>();
		info->config[protocol::field_user_key] = seed_key;
		info->config[protocol::field_terminal_key] = terminal_key;
		//接入并获取应答
		std::shared_ptr<Event> response = broker.attach(info, receiver);
		//若应答为空
		if (!response)
			return result;
		//读取接入结果
		result.ok = response->config.value(protocol::field_subscribed, false);
		//读取分配的用户身份密钥
		if (response->config.contains(protocol::field_user_key))
			result.user_key = response->config[protocol::field_user_key].get<uint64_t>();
		//读取中转站身份密钥
		if (response->config.contains(protocol::field_broker_key))
			result.broker_key = response->config[protocol::field_broker_key].get<uint64_t>();
		return result;
	}

	//构造订阅清单数组
	inline nlohmann::json make_subscribed_events(const std::vector<Event_Identity>& identities)
	{
		//订阅事件清单
		nlohmann::json subscribed_events = nlohmann::json::array();
		//逐条写入订阅事件标识
		for (const auto& identity : identities)
		{
			//单条事件标识对象
			nlohmann::json entry = nlohmann::json::object();
			entry[protocol::field_category] = identity.category;
			entry[protocol::field_tag] = identity.tag;
			subscribed_events.push_back(entry);
		}
		return subscribed_events;
	}

	//构造订阅管理事件（定向至中转站）
	inline std::shared_ptr<Event> make_management_event(uint64_t user_key, uint64_t terminal_key,
		uint64_t broker_key, const std::string& tag,
		const nlohmann::json& subscribed_events = nlohmann::json())
	{
		//构造订阅事件
		std::shared_ptr<Event> evt = make_event(protocol::subscribed_events, tag);
		//定向至中转站
		evt->path.receiver = broker_key;
		//记录发起者
		evt->path.sender = user_key;
		//写入身份密钥
		evt->config[protocol::field_user_key] = user_key;
		evt->config[protocol::field_terminal_key] = terminal_key;
		//仅当提供订阅清单时写入
		if (!subscribed_events.is_null())
			evt->config[protocol::field_subscribed_events] = subscribed_events;
		return evt;
	}

	//构造订阅者管理事件（身份密钥更换 / 退出）
	inline std::shared_ptr<Event> make_subscriber_event(uint64_t user_key, uint64_t terminal_key,
		uint64_t broker_key, const std::string& tag)
	{
		//构造订阅者事件
		std::shared_ptr<Event> evt = make_event(protocol::subscriber, tag);
		//定向至中转站
		evt->path.receiver = broker_key;
		//记录发起者
		evt->path.sender = user_key;
		//写入身份密钥
		evt->config[protocol::field_user_key] = user_key;
		evt->config[protocol::field_terminal_key] = terminal_key;
		return evt;
	}

	//读取应答上的订阅清单
	inline std::vector<Event_Identity> reply_list_of(const std::shared_ptr<Event>& evt)
	{
		//订阅清单结果
		std::vector<Event_Identity> identities{};
		//若应答为空或未携带清单
		if (!evt || !evt->config.contains(protocol::field_subscribed_events) ||
			!evt->config[protocol::field_subscribed_events].is_array())
			return identities;
		//逐条解析
		for (const auto& entry : evt->config[protocol::field_subscribed_events])
		{
			//跳过字段不完整的条目
			if (!entry.contains(protocol::field_category) || !entry.contains(protocol::field_tag))
				continue;
			identities.emplace_back(entry[protocol::field_category].get<std::string>(),
				entry[protocol::field_tag].get<std::string>());
		}
		return identities;
	}
}

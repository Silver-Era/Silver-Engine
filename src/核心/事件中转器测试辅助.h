#pragma once
#include <functional>
#include <memory>
#include <string>
#include <vector>

//获取事件中转器
#include "Engine/EngineFoundation/src/event/Event_Broker/事件中转器.h"

//事件中转器测试公共辅助
namespace event_broker_test
{
	//构造测试事件
	inline std::shared_ptr<SilverEngine::Event> make_event(const std::string& sender_object,
		const std::string& target_object, const std::string& category, const std::string& tag)
	{
		//空配置包
		const nlohmann::json config = nlohmann::json::object();
		//返回共享事件
		return std::make_shared<SilverEngine::Event>(sender_object, target_object, category, tag, config);
	}

	//构造订阅清单
	inline std::vector<SilverEngine::Event> make_needed(const std::string& category,
		const std::string& tag)
	{
		//单条订阅记录
		return { SilverEngine::Event("", "", category, tag, nlohmann::json::object()) };
	}

	//派生订阅者权限密钥（同名订阅者密钥恒定）
	inline uint64_t acl_key_of(const std::string& subscriber)
	{
		return static_cast<uint64_t>(std::hash<std::string>{}(subscriber));
	}

	//构造订阅事件清单
	inline nlohmann::json make_subscribed_events(const std::vector<SilverEngine::Event>& events)
	{
		//订阅事件清单
		nlohmann::json subscribed_events = nlohmann::json::array();
		//逐条写入订阅事件标识
		for (const auto& event : events)
			subscribed_events.push_back(nlohmann::json::object({
				{"category", event.identity.category},
				{"tag", event.identity.tag}
			}));
		return subscribed_events;
	}

	//构造订阅管理事件
	inline std::shared_ptr<SilverEngine::Event> make_management_event(
		const std::string& category, const std::string& tag,
		const std::string& object, uint64_t acl_key,
		const nlohmann::json& subscribed_events = nlohmann::json())
	{
		//订阅管理载荷
		nlohmann::json payload = nlohmann::json::object();
		payload["object"] = object;
		payload["acl_key"] = acl_key;
		//仅当提供订阅清单时写入
		if (!subscribed_events.is_null())
			payload["subscribed_events"] = subscribed_events;
		return std::make_shared<SilverEngine::Event>("", "", category, tag, payload);
	}

	//测试辅助：接入中转站并登记订阅清单（等价封装旧 attach(subscriber, needed_events, receiver) 语义）
	inline void attach_and_subscribe(SilverEngine::Event_Broker& broker, const std::string& subscriber,
		const std::vector<SilverEngine::Event>& needed_events,
		std::function<void(std::shared_ptr<SilverEngine::Event>)> receiver)
	{
		//派生该订阅者权限密钥
		const uint64_t acl_key = acl_key_of(subscriber);

		//若订阅清单与接收入口双空（等价旧语义的「注销」）
		if (needed_events.empty() && !receiver)
		{
			//投递退出事件（由中转站自身注销该订阅者）
			broker.receive(make_management_event("Subscriber", "Detach", subscriber, acl_key));
			return;
		}

		//接入中转站（仅登记订阅者身份与接收入口）
		broker.attach(subscriber, acl_key, receiver);
		//若订阅清单为空则无需登记订阅
		if (needed_events.empty())
			return;

		//投递订阅事件（由中转站自身登记订阅清单）
		broker.receive(make_management_event("Subscribed_Events", "Add", subscriber, acl_key,
			make_subscribed_events(needed_events)));
	}
}

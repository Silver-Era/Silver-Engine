/*
原始帧发布测试（L1 无 GPU）
覆盖：Input_Aggregator 帧推进后组播 Input/Raw，载荷 text_mode 与 _window 字段随窗口状态；
     未接入事件中转站时发布静默跳过，不影响帧快照。
*/
#include <gtest/gtest.h>

//事件中转器与终端
#include "Engine/EngineFoundation/src/event/Event_Broker/事件中转器.h"
//输入聚合器（含原始帧发布）
#include "Engine/EngineSystem/src/input/aggregator/输入聚合.h"

//游戏引擎命名空间
using namespace SilverEngine;

namespace
{
	//构造并喂入一个键盘事件
	void feed_key(Input_Aggregator& aggregator, uint32_t type, SDL_Scancode scancode)
	{
		SDL_Event event{};
		event.type = type;
		event.key.scancode = scancode;
		event.key.repeat = false;
		event.key.down = (type == SDL_EVENT_KEY_DOWN);
		aggregator.event_feed(&event);
	}
}

//文本模式随原始帧发布：raw_text_mode_set(true) 后载荷 text_mode 为真
TEST(Input_Publish_Test, 文本模式随原始帧组播)
{
	//中转站、发布者与采集终端
	Event_Broker broker{};
	Input_Aggregator aggregator{};
	Event_Terminal capture{};

	//发布者端口
	aggregator.event_terminal->bind(Port_ID::Broker_Attacher,
		[&broker](const std::string& name, const uint64_t& key, auto receiver) -> void
		{ broker.attach(name, key, receiver); });
	aggregator.event_terminal->bind(Port_ID::Evt_Sender,
		[&broker](std::shared_ptr<Event> evt) -> void { broker.receive(evt); });
	ASSERT_TRUE(aggregator.attach());

	//采集终端端口
	auto capture_key = capture.key();
	ASSERT_TRUE(capture_key.has_value());
	Event_Terminal& capture_ref = capture;
	capture_ref->bind(Port_ID::Broker_Attacher,
		[&broker](const std::string& name, const uint64_t& key, auto receiver) -> void
		{ broker.attach(name, key, receiver); });
	capture_ref->bind(Port_ID::Evt_Sender,
		[&broker](std::shared_ptr<Event> evt) -> void { broker.receive(evt); });
	ASSERT_TRUE(capture.attach("Capture", capture_key.value()));

	//订阅 Input/Raw
	nlohmann::json subscription = nlohmann::json::object();
	subscription["object"] = "Capture";
	subscription["acl_key"] = static_cast<uint64_t>(capture_key.value());
	nlohmann::json item = nlohmann::json::object();
	item["category"] = "Input";
	item["tag"] = "Raw";
	subscription["subscribed_events"] = nlohmann::json::array({ item });
	auto sub_event = capture.build("", "", "Subscribed_Events", "Add");
	ASSERT_TRUE(sub_event);
	sub_event->config = subscription;
	ASSERT_TRUE(capture.send(sub_event, capture_key.value()));

	//采集载荷
	std::vector<nlohmann::json> raws;
	capture_ref->bind(Port_ID::Evt_Receiver,
		[&raws](std::shared_ptr<Event> evt) -> void
		{
			//原始帧载荷含 keys 字段
			if (evt->config.contains("keys"))
				raws.push_back(evt->config);
		});

	//开启文本模式并喂入 W 按下
	aggregator.raw_text_mode_set(true);
	feed_key(aggregator, SDL_EVENT_KEY_DOWN, SDL_SCANCODE_W);
	aggregator.frame_advance(0.016, 1280, 720, 1.0f);

	//应收到一帧原始载荷，且 text_mode 为真、按住快照含 W
	ASSERT_EQ(raws.size(), std::size_t{1});
	EXPECT_TRUE(raws.front().value("text_mode", false));
	ASSERT_TRUE(raws.front()["held"].is_array());
	EXPECT_EQ(raws.front()["held"].size(), std::size_t{1});

	//清理发布者接入
	aggregator.detach();
}

//未接入中转站：发布静默跳过，帧快照仍正常推进
TEST(Input_Publish_Test, 未接入中转站时发布跳过且快照可用)
{
	Input_Aggregator aggregator;
	feed_key(aggregator, SDL_EVENT_KEY_DOWN, SDL_SCANCODE_SPACE);
	aggregator.frame_advance(0.016, 1280, 720, 1.0f);

	//快照仍记录按键
	EXPECT_TRUE(aggregator.frame_get().key_held(SDL_SCANCODE_SPACE));
	//未接入不崩溃、不抛异常（到达此处即通过）
	SUCCEED();
}

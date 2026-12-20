//事件中转器测试：覆盖接入鉴权、订阅清单增删查应答、组播屏蔽、身份密钥更换、下线与载荷校验
#include <gtest/gtest.h>

//获取中转器与公共辅助
#include "事件中转器测试辅助.h"

using namespace event_broker_test;

//事件中转器测试夹具
class Event_Broker_Test : public ::testing::Test
{
protected:
	//被测中转器
	SilverEngine::Event_Broker broker;

	//订阅者视图
	struct Subscriber
	{
		//用户身份密钥
		uint64_t user_key = 0;
		//终端身份密钥
		uint64_t terminal_key = 0;
		//中转站身份密钥
		uint64_t broker_key = 0;
		//收件箱（接收器与用例共享）
		std::shared_ptr<std::vector<std::shared_ptr<Event>>> inbox =
			std::make_shared<std::vector<std::shared_ptr<Event>>>();
	};

	//接入订阅者
	Subscriber subscribe(uint64_t terminal_key, const std::vector<Event_Identity>& list)
	{
		//自增种子密钥
		static uint64_t seed = 1000;
		//订阅者视图
		Subscriber sub{};
		sub.terminal_key = terminal_key;
		//接入并留存收件箱
		const Attach_Result attached = attach_subscriber(broker, seed++, terminal_key,
			[inbox = sub.inbox](std::shared_ptr<Event> evt) { inbox->push_back(evt); });
		sub.user_key = attached.user_key;
		sub.broker_key = attached.broker_key;
		//登记订阅清单
		if (!list.empty())
			broker.receive(make_management_event(sub.user_key, terminal_key, sub.broker_key,
				protocol::add, make_subscribed_events(list)));
		//清空接入后收件箱里的非订阅邮件
		sub.inbox->clear();
		return sub;
	}
};

//接入：新订阅者获得重新分配的密钥与中转站密钥
TEST_F(Event_Broker_Test, 新订阅者获得新密钥)
{
	//订阅者收件箱
	auto inbox = std::make_shared<std::vector<std::shared_ptr<Event>>>();
	//接入
	const Attach_Result attached = attach_subscriber(broker, 1001, 2001,
		[inbox](std::shared_ptr<Event> evt) { inbox->push_back(evt); });
	//接入应成功
	ASSERT_TRUE(attached.ok);
	//密钥应被重新分配（不等于提交的种子密钥）
	EXPECT_NE(attached.user_key, 0u);
	EXPECT_NE(attached.user_key, 1001u);
	//应回传中转站身份密钥
	EXPECT_NE(attached.broker_key, 0u);
}

//接入：终端身份密钥不匹配时被驳回
TEST_F(Event_Broker_Test, 终端密钥不匹配接入被驳回)
{
	//订阅者收件箱
	auto inbox = std::make_shared<std::vector<std::shared_ptr<Event>>>();
	//首次接入
	const Attach_Result first = attach_subscriber(broker, 1002, 2002,
		[inbox](std::shared_ptr<Event> evt) { inbox->push_back(evt); });
	ASSERT_TRUE(first.ok);

	//以同一用户密钥但错误终端密钥再次接入
	std::shared_ptr<Event> info = std::make_shared<Event>();
	info->config[protocol::field_user_key] = first.user_key;
	info->config[protocol::field_terminal_key] = 9999;
	//接入应答
	const std::shared_ptr<Event> response = broker.attach(info,
		[](std::shared_ptr<Event>) {});
	//应答应标记接入失败
	ASSERT_NE(response, nullptr);
	EXPECT_FALSE(response->config.value(protocol::field_subscribed, true));
}

//接入：空接收器被驳回
TEST_F(Event_Broker_Test, 空接收器接入被驳回)
{
	//构造接入信息
	std::shared_ptr<Event> info = std::make_shared<Event>();
	info->config[protocol::field_user_key] = 1003;
	info->config[protocol::field_terminal_key] = 2003;
	//以空接收器接入
	const std::shared_ptr<Event> response = broker.attach(info, nullptr);
	//应答应标记接入失败
	ASSERT_NE(response, nullptr);
	EXPECT_FALSE(response->config.value(protocol::field_subscribed, true));
}

//订阅添加：只回本次真正生效的合法清单
TEST_F(Event_Broker_Test, 添加只回合法清单)
{
	//订阅者
	const Subscriber sub = subscribe(2001, { Event_Identity("输入", "按键") });
	ASSERT_NE(sub.user_key, 0u);

	//再次添加同一条目与一条新条目
	broker.receive(make_management_event(sub.user_key, sub.terminal_key, sub.broker_key,
		protocol::add, make_subscribed_events({ Event_Identity("输入", "按键"),
			Event_Identity("输入", "松开") })));

	//应答应只包含新条目
	ASSERT_FALSE(sub.inbox->empty());
	const std::vector<Event_Identity> legal = reply_list_of(sub.inbox->back());
	ASSERT_EQ(legal.size(), 1u);
	EXPECT_EQ(legal[0].tag, "松开");
}

//订阅移除：只回实际移除的条目
TEST_F(Event_Broker_Test, 移除只回实际移除项)
{
	//订阅者
	const Subscriber sub = subscribe(2002, { Event_Identity("输入", "按键"),
		Event_Identity("输入", "松开") });
	ASSERT_NE(sub.user_key, 0u);

	//移除一条已订阅与一条未订阅
	broker.receive(make_management_event(sub.user_key, sub.terminal_key, sub.broker_key,
		protocol::remove, make_subscribed_events({ Event_Identity("输入", "按键"),
			Event_Identity("输入", "滚轮") })));

	//应答应只包含实际移除项
	ASSERT_FALSE(sub.inbox->empty());
	const std::vector<Event_Identity> legal = reply_list_of(sub.inbox->back());
	ASSERT_EQ(legal.size(), 1u);
	EXPECT_EQ(legal[0].tag, "按键");
}

//订阅查询：回全部订阅清单
TEST_F(Event_Broker_Test, 查询回全部清单)
{
	//订阅者
	const Subscriber sub = subscribe(2003, { Event_Identity("输入", "按键"),
		Event_Identity("输入", "松开") });
	ASSERT_NE(sub.user_key, 0u);

	//查询订阅清单
	broker.receive(make_management_event(sub.user_key, sub.terminal_key, sub.broker_key,
		protocol::check));

	//应答应包含全部两条
	ASSERT_FALSE(sub.inbox->empty());
	EXPECT_EQ(reply_list_of(sub.inbox->back()).size(), 2u);
}

//组播：屏蔽发起者自身
TEST_F(Event_Broker_Test, 组播屏蔽发起者)
{
	//两个订阅同一事件的订阅者
	const Subscriber sender = subscribe(2004, { Event_Identity("输入", "按键") });
	const Subscriber other = subscribe(2005, { Event_Identity("输入", "按键") });
	ASSERT_NE(sender.user_key, 0u);
	ASSERT_NE(other.user_key, 0u);

	//构造发起者为 sender 的事件
	std::shared_ptr<Event> evt = make_event("输入", "按键");
	evt->path.sender = sender.user_key;
	//投递事件
	broker.receive(evt);

	//发起者不应收到自己的事件
	EXPECT_TRUE(sender.inbox->empty());
	//其他订阅者应收到
	ASSERT_EQ(other.inbox->size(), 1u);
}

//组播：无接收器的订阅权限被跳过且不抛异常
TEST_F(Event_Broker_Test, 无接收器条目被跳过)
{
	//订阅者
	const Subscriber sub = subscribe(2006, { Event_Identity("输入", "按键") });
	ASSERT_NE(sub.user_key, 0u);

	//再次以空接收器接入（覆盖其接收器为空）
	std::shared_ptr<Event> info = std::make_shared<Event>();
	info->config[protocol::field_user_key] = sub.user_key;
	info->config[protocol::field_terminal_key] = sub.terminal_key;
	broker.attach(info, nullptr);

	//投递事件不应崩溃
	EXPECT_NO_THROW(broker.receive(make_event("输入", "按键")));
}

//空事件：接收与处理均安全返回
TEST_F(Event_Broker_Test, 空事件不崩溃)
{
	//空事件接收
	EXPECT_NO_THROW(broker.receive(std::shared_ptr<Event>{}));
	//空事件处理
	EXPECT_NO_THROW(broker.process(std::shared_ptr<Event>{}));
	//空批次接收
	EXPECT_NO_THROW(broker.receive(std::vector<std::shared_ptr<Event>>{}));
}

//载荷校验：标识不完整、未登记与保留标签均被丢弃
TEST_F(Event_Broker_Test, 载荷校验拦截非法事件)
{
	//订阅者
	const Subscriber sub = subscribe(2007, { Event_Identity("输入", "按键") });
	ASSERT_NE(sub.user_key, 0u);

	//标识不完整的事件
	broker.receive(make_event("", "按键"));
	//未登记的标识
	broker.receive(make_event("输入", "未登记"));
	//保留标签
	broker.receive(make_event("输入", protocol::all));

	//三种非法事件都不应投递给订阅者
	EXPECT_TRUE(sub.inbox->empty());
}

//定向投递：指定接收者时只投递给该订阅者
TEST_F(Event_Broker_Test, 定向投递只命中目标)
{
	//两个订阅同一事件的订阅者
	const Subscriber first = subscribe(2008, { Event_Identity("输入", "按键") });
	const Subscriber second = subscribe(2009, { Event_Identity("输入", "按键") });

	//定向投递给 first
	std::shared_ptr<Event> evt = make_event("输入", "按键");
	evt->path.receiver = first.user_key;
	broker.receive(evt);

	//仅 first 收到
	EXPECT_EQ(first.inbox->size(), 1u);
	EXPECT_TRUE(second.inbox->empty());
}

//身份密钥更换：换发新密钥、对外广播新旧密钥、定向应答请求方并迁移订阅
TEST_F(Event_Broker_Test, 身份密钥更换对外广播并迁移订阅)
{
	//外部观察者：订阅身份密钥更换标识
	const Subscriber observer = subscribe(2012,
		{ Event_Identity(protocol::subscriber, protocol::identity_change) });
	//被更换方：订阅业务事件
	const Subscriber sub = subscribe(2010, { Event_Identity("输入", "按键") });
	ASSERT_NE(observer.user_key, 0u);
	ASSERT_NE(sub.user_key, 0u);

	//构造并投递身份密钥更换请求
	std::shared_ptr<Event> request = make_subscriber_event(sub.user_key, sub.terminal_key,
		sub.broker_key, protocol::identity_change);
	broker.receive(request);

	//请求事件不再被写回（其中仍是旧密钥，新密钥只经应答与广播暴露）
	ASSERT_TRUE(request->config.contains(protocol::field_user_key));
	EXPECT_EQ(request->config[protocol::field_user_key].get<uint64_t>(), sub.user_key);

	//外部观察者应收到广播，且同时携带新密钥与废弃密钥
	ASSERT_EQ(observer.inbox->size(), 1u);
	const std::shared_ptr<Event> notice = observer.inbox->back();
	ASSERT_TRUE(notice->config.contains(protocol::field_user_key));
	const uint64_t fresh_key = notice->config[protocol::field_user_key].get<uint64_t>();
	EXPECT_NE(fresh_key, sub.user_key);
	ASSERT_TRUE(notice->config.contains(protocol::field_abandoned_key));
	EXPECT_EQ(notice->config[protocol::field_abandoned_key].get<uint64_t>(), sub.user_key);

	//请求方应收到定向应答，同样携带新旧密钥
	ASSERT_EQ(sub.inbox->size(), 1u);
	const std::shared_ptr<Event> reply = sub.inbox->back();
	EXPECT_TRUE(reply->config.value(protocol::field_success, false));
	EXPECT_EQ(reply->config[protocol::field_user_key].get<uint64_t>(), fresh_key);
	EXPECT_EQ(reply->config[protocol::field_abandoned_key].get<uint64_t>(), sub.user_key);

	//新密钥继承原订阅
	sub.inbox->clear();
	broker.receive(make_event("输入", "按键"));
	EXPECT_FALSE(sub.inbox->empty());
}

//订阅者退出：下线后不再接收事件
TEST_F(Event_Broker_Test, 退出后不再投递)
{
	//订阅者
	const Subscriber sub = subscribe(2011, { Event_Identity("输入", "按键") });
	ASSERT_NE(sub.user_key, 0u);

	//发起退出
	broker.receive(make_subscriber_event(sub.user_key, sub.terminal_key, sub.broker_key,
		protocol::detach));
	//清空收件箱
	sub.inbox->clear();

	//投递事件
	broker.receive(make_event("输入", "按键"));
	//退出后不应再收到
	EXPECT_TRUE(sub.inbox->empty());
}

//失败应答：终端身份密钥不匹配时回 key_mismatch
TEST_F(Event_Broker_Test, 终端密钥不匹配回失败应答)
{
	//订阅者
	const Subscriber sub = subscribe(2013, { Event_Identity("输入", "按键") });
	ASSERT_NE(sub.user_key, 0u);

	//以错误终端身份密钥发起订阅登记
	broker.receive(make_management_event(sub.user_key, sub.terminal_key + 1, sub.broker_key,
		protocol::add, make_subscribed_events({ Event_Identity("输入", "松开") })));

	//应收到失败应答并携带原因码
	ASSERT_EQ(sub.inbox->size(), 1u);
	const std::shared_ptr<Event> reply = sub.inbox->back();
	EXPECT_FALSE(reply->config.value(protocol::field_success, true));
	EXPECT_EQ(reply->config.value(protocol::field_error, std::string{}),
		std::string(protocol::error_key_mismatch));
}

//失败应答：订阅清单缺失时回 payload_invalid
TEST_F(Event_Broker_Test, 订阅清单缺失回失败应答)
{
	//订阅者
	const Subscriber sub = subscribe(2014, { Event_Identity("输入", "按键") });
	ASSERT_NE(sub.user_key, 0u);

	//发起不带订阅清单的登记
	broker.receive(make_management_event(sub.user_key, sub.terminal_key, sub.broker_key,
		protocol::add));

	//应收到失败应答并携带原因码
	ASSERT_EQ(sub.inbox->size(), 1u);
	const std::shared_ptr<Event> reply = sub.inbox->back();
	EXPECT_FALSE(reply->config.value(protocol::field_success, true));
	EXPECT_EQ(reply->config.value(protocol::field_error, std::string{}),
		std::string(protocol::error_payload_invalid));
}

//成功应答：订阅登记回 success 与本次合法清单
TEST_F(Event_Broker_Test, 订阅登记回成功应答)
{
	//订阅者
	const Subscriber sub = subscribe(2016, { Event_Identity("输入", "按键") });
	ASSERT_NE(sub.user_key, 0u);

	//登记新条目
	broker.receive(make_management_event(sub.user_key, sub.terminal_key, sub.broker_key,
		protocol::add, make_subscribed_events({ Event_Identity("输入", "松开") })));

	//应收到成功应答
	ASSERT_EQ(sub.inbox->size(), 1u);
	EXPECT_TRUE(sub.inbox->back()->config.value(protocol::field_success, false));
	EXPECT_FALSE(sub.inbox->back()->config.contains(protocol::field_error));
}

//接入失败：终端密钥不匹配回 key_mismatch
TEST_F(Event_Broker_Test, 接入密钥不匹配回原因码)
{
	//订阅者收件箱
	auto inbox = std::make_shared<std::vector<std::shared_ptr<Event>>>();
	//首次接入
	const Attach_Result first = attach_subscriber(broker, 1017, 2017,
		[inbox](std::shared_ptr<Event> evt) { inbox->push_back(evt); });
	ASSERT_TRUE(first.ok);

	//以同一用户密钥但错误终端密钥再次接入
	std::shared_ptr<Event> info = std::make_shared<Event>();
	info->config[protocol::field_user_key] = first.user_key;
	info->config[protocol::field_terminal_key] = 9999;
	const std::shared_ptr<Event> response = broker.attach(info,
		[](std::shared_ptr<Event>) {});

	//应答应标记失败并携带原因码
	ASSERT_NE(response, nullptr);
	EXPECT_FALSE(response->config.value(protocol::field_success, true));
	EXPECT_EQ(response->config.value(protocol::field_error, std::string{}),
		std::string(protocol::error_key_mismatch));
}

//接入失败：空接收器回 no_receiver
TEST_F(Event_Broker_Test, 空接收器回原因码)
{
	//构造接入信息
	std::shared_ptr<Event> info = std::make_shared<Event>();
	info->config[protocol::field_user_key] = 1018;
	info->config[protocol::field_terminal_key] = 2018;
	//以空接收器接入
	const std::shared_ptr<Event> response = broker.attach(info, nullptr);

	//应答应标记失败并携带原因码
	ASSERT_NE(response, nullptr);
	EXPECT_FALSE(response->config.value(protocol::field_success, true));
	EXPECT_EQ(response->config.value(protocol::field_error, std::string{}),
		std::string(protocol::error_no_receiver));
}

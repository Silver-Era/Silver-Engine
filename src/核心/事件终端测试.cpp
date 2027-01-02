//事件终端测试：覆盖权限密钥、身份密钥、接入应答、端口密钥校验、发送注入与原生通道
#include <gtest/gtest.h>

//获取事件终端
#include "Engine/EngineFoundation/src/event/Event_Terminal/事件终端.h"
//获取事件协议
#include "Engine/EngineFoundation/src/event/Common/事件协议.h"

namespace protocol = SilverEngine::evt_protocol;

//事件终端测试夹具
class Event_Terminal_Test : public ::testing::Test
{
protected:
	//被测终端
	SilverEngine::Event_Terminal terminal;
	//权限密钥
	uint64_t key = 0;
	//最近一次接入信息
	std::shared_ptr<SilverEngine::Event> last_attach_info;
	//最近一次接入时终端交出的接收器
	std::function<void(std::shared_ptr<SilverEngine::Event>)> last_stream;
	//最近一次发送出的事件
	std::shared_ptr<SilverEngine::Event> last_sent;

	//伪造中转站：绑定中转站接入端口
	void bind_fake_broker(bool accept = true, uint64_t user_key = 777, uint64_t broker_key = 888)
	{
		terminal->bind(SilverEngine::Port_ID::Broker_Attacher,
			[this, accept, user_key, broker_key]
			(std::shared_ptr<SilverEngine::Event> info,
				std::function<void(std::shared_ptr<SilverEngine::Event>)> stream)
				-> std::shared_ptr<SilverEngine::Event>
			{
				//留存接入信息与接收器
				last_attach_info = info;
				last_stream = stream;
				//构造接入应答
				std::shared_ptr<SilverEngine::Event> response =
					std::make_shared<SilverEngine::Event>();
				response->config[protocol::F_subscribed] = accept;
				response->config[protocol::F_user_key] = user_key;
				response->config[protocol::F_broker_key] = broker_key;
				return response;
			});
	}

	void SetUp() override
	{
		//生成权限密钥
		key = terminal.key().value();
	}
};

//权限密钥：首次生成返回非零值
TEST_F(Event_Terminal_Test, 首次生成密钥有效)
{
	//密钥不应为零
	EXPECT_NE(key, 0u);
}

//权限密钥：类型为无符号64位
TEST_F(Event_Terminal_Test, 权限密钥类型为无符号64位)
{
	//权限密钥接口必须返回无符号64位可选值
	static_assert(std::is_same_v<decltype(terminal.key()), std::optional<uint64_t>>);
	SUCCEED();
}

//权限密钥：未携带旧密钥时二次生成被驳回
TEST_F(Event_Terminal_Test, 二次生成需携带旧密钥)
{
	//未携带旧密钥
	EXPECT_FALSE(terminal.key().has_value());
	//携带错误密钥
	EXPECT_FALSE(terminal.key(key + 1).has_value());
}

//权限密钥：携带旧密钥可换发新密钥
TEST_F(Event_Terminal_Test, 携带旧密钥可换发新密钥)
{
	//换发新密钥
	const std::optional<uint64_t> fresh = terminal.key(key);
	//新密钥有效且不同于旧密钥
	ASSERT_TRUE(fresh.has_value());
	EXPECT_NE(fresh.value(), key);
	//旧密钥立即失效
	EXPECT_FALSE(terminal.attach(key).has_value());
}

//接入：未绑定中转站端口时失败
TEST_F(Event_Terminal_Test, 未绑定中转站端口接入失败)
{
	//接入应失败
	EXPECT_FALSE(terminal.attach(key).has_value());
}

//接入：权限密钥错误时失败
TEST_F(Event_Terminal_Test, 错误权限密钥接入失败)
{
	//绑定伪造中转站
	bind_fake_broker();
	//以错误密钥接入
	EXPECT_FALSE(terminal.attach(key + 1).has_value());
}

//接入：成功时返回分配的身份密钥并保存中转站密钥
TEST_F(Event_Terminal_Test, 接入成功返回身份密钥)
{
	//绑定伪造中转站
	bind_fake_broker(true, 777, 888);
	//接入
	const std::optional<uint64_t> identity = terminal.attach(key);
	//应返回中转站分配的身份密钥
	ASSERT_TRUE(identity.has_value());
	EXPECT_EQ(identity.value(), 777u);
	//中转站身份密钥应被保存
	ASSERT_TRUE(terminal.broker().has_value());
	EXPECT_EQ(terminal.broker().value(), 888u);
	//接入信息应携带终端身份密钥
	ASSERT_NE(last_attach_info, nullptr);
	EXPECT_TRUE(last_attach_info->config.contains(protocol::F_terminal_key));
}

//接入：中转站驳回时返回空且不记录密钥
TEST_F(Event_Terminal_Test, 接入被驳回不记录密钥)
{
	//绑定拒绝接入的伪造中转站
	bind_fake_broker(false);
	//接入应失败
	EXPECT_FALSE(terminal.attach(key).has_value());
	//中转站身份密钥应保持未知
	EXPECT_FALSE(terminal.broker().has_value());
}

//端口：接收端口未携带密钥时拒绝绑定
TEST_F(Event_Terminal_Test, 接收端口未携带密钥拒绝绑定)
{
	//未携带密钥绑定接收入口
	terminal->bind(SilverEngine::Port_ID::Evt_Receiver,
		[](std::shared_ptr<SilverEngine::Event>) {});
	//接收入口不应注册成功
	EXPECT_FALSE(terminal->check(SilverEngine::Port_ID::Evt_Receiver));
}

//端口：接收端口携带正确密钥可绑定
TEST_F(Event_Terminal_Test, 接收端口携带密钥可绑定)
{
	//携带密钥绑定接收入口
	terminal->bind(SilverEngine::Port_ID::Evt_Receiver,
		[](std::shared_ptr<SilverEngine::Event>) {}, key);
	//接收入口应注册成功
	EXPECT_TRUE(terminal->check(SilverEngine::Port_ID::Evt_Receiver));
}

//端口：发送端口首次免密钥绑定
TEST_F(Event_Terminal_Test, 发送端口首次免密钥绑定)
{
	//首次绑定发送端口
	terminal->bind(SilverEngine::Port_ID::Evt_Sender,
		[](std::shared_ptr<SilverEngine::Event>) {});
	//发送端口应注册成功
	EXPECT_TRUE(terminal->check(SilverEngine::Port_ID::Evt_Sender));
}

//发送：错误密钥被拒绝且不调用发送入口
TEST_F(Event_Terminal_Test, 错误密钥发送失败)
{
	//发送次数
	int sent = 0;
	//绑定发送端口
	terminal->bind(SilverEngine::Port_ID::Evt_Sender,
		[&sent](std::shared_ptr<SilverEngine::Event>) { ++sent; });
	//以错误密钥发送
	EXPECT_FALSE(terminal.send(std::make_shared<SilverEngine::Event>(), key + 1));
	//发送入口不应被调用
	EXPECT_EQ(sent, 0);
}

//发送：空事件返回失败
TEST_F(Event_Terminal_Test, 发送空事件返回失败)
{
	//绑定发送端口
	terminal->bind(SilverEngine::Port_ID::Evt_Sender,
		[](std::shared_ptr<SilverEngine::Event>) {});
	//发送空事件
	EXPECT_FALSE(terminal.send(std::shared_ptr<SilverEngine::Event>{}, key));
}

//发送：普通事件只注入发起者，不上传任何身份密钥
//发送：普通发送不改写事件路径，也不上传身份密钥
TEST_F(Event_Terminal_Test, 普通发送不改写事件路径)
{
	//绑定伪造中转站并接入
	bind_fake_broker(true, 777, 888);
	ASSERT_TRUE(terminal.attach(key).has_value());
	//绑定发送端口，留存发出的事件
	terminal->bind(SilverEngine::Port_ID::Evt_Sender,
		[this](std::shared_ptr<SilverEngine::Event> evt) { last_sent = evt; }, key);

	//构造普通业务事件并发送
	std::shared_ptr<SilverEngine::Event> evt =
		std::make_shared<SilverEngine::Event>(
			SilverEngine::Event_Identity("输入", "按键"));
	//发送事件
	EXPECT_TRUE(terminal.send(evt, key));
	//事件路径原样保留（发起者由调用方自行声明）
	ASSERT_TRUE(last_sent != nullptr);
	EXPECT_FALSE(last_sent->path.sender.has_value());
	//普通发送不得携带用户身份密钥（仅协议通道上传）
	EXPECT_FALSE(last_sent->config.contains(protocol::F_user_key));
	//普通发送不得携带终端身份密钥（鉴权凭证只经协议通道）
	EXPECT_FALSE(last_sent->config.contains(protocol::F_terminal_key));
}

//发送：定向中转站的普通发送同样不上传鉴权凭证
TEST_F(Event_Terminal_Test, 定向中转站的普通发送不上传鉴权凭证)
{
	//绑定伪造中转站并接入
	bind_fake_broker(true, 777, 888);
	ASSERT_TRUE(terminal.attach(key).has_value());
	//绑定发送端口，留存发出的事件
	terminal->bind(SilverEngine::Port_ID::Evt_Sender,
		[this](std::shared_ptr<SilverEngine::Event> evt) { last_sent = evt; }, key);

	//构造定向至中转站的普通事件
	std::shared_ptr<SilverEngine::Event> evt =
		std::make_shared<SilverEngine::Event>(
			SilverEngine::Event_Identity(protocol::subscribed_evts, protocol::check));
	evt->path.receiver = 888;
	//发送事件
	EXPECT_TRUE(terminal.send(evt, key));
	//不得携带用户身份密钥与终端身份密钥
	ASSERT_TRUE(last_sent != nullptr);
	EXPECT_FALSE(last_sent->config.contains(protocol::F_user_key));
	EXPECT_FALSE(last_sent->config.contains(protocol::F_terminal_key));
}

//发送：调用方显式声明的发起者被原样保留
TEST_F(Event_Terminal_Test, 显式发起者被原样保留)
{
	//绑定伪造中转站并接入
	bind_fake_broker(true, 777, 888);
	ASSERT_TRUE(terminal.attach(key).has_value());
	//绑定发送端口，留存发出的事件
	terminal->bind(SilverEngine::Port_ID::Evt_Sender,
		[this](std::shared_ptr<SilverEngine::Event> evt) { last_sent = evt; }, key);

	//构造已声明发起者的业务事件
	std::shared_ptr<SilverEngine::Event> evt =
		std::make_shared<SilverEngine::Event>(
			SilverEngine::Event_Identity("输入", "按键"));
	evt->path.sender = 4242;
	//发送事件
	EXPECT_TRUE(terminal.send(evt, key));
	//发起者应保持调用方声明的值
	ASSERT_TRUE(last_sent != nullptr);
	ASSERT_TRUE(last_sent->path.sender.has_value());
	EXPECT_EQ(last_sent->path.sender.value(), 4242u);
}

//协议通道：订阅登记请求定向中转站并携带双密钥
TEST_F(Event_Terminal_Test, 订阅登记请求携带双密钥)
{
	//绑定伪造中转站并接入
	bind_fake_broker(true, 777, 888);
	ASSERT_TRUE(terminal.attach(key).has_value());
	//绑定发送端口：留存请求并回送成功应答
	terminal->bind(SilverEngine::Port_ID::Evt_Sender,
		[this](std::shared_ptr<SilverEngine::Event> evt)
		{
			//留存请求事件
			last_sent = evt;
			//构造成功应答（沿用请求标识）
			std::shared_ptr<SilverEngine::Event> reply =
				std::make_shared<SilverEngine::Event>(evt->identity);
			reply->config[protocol::F_success] = true;
			//模拟中转站定向回执
			last_stream(reply);
		}, key);

	//登记一条订阅事件
	EXPECT_TRUE(terminal.subscriber_evts_add(key,
		{ SilverEngine::Event_Identity("输入", "按键") }));
	//请求应定向至中转站
	ASSERT_TRUE(last_sent != nullptr);
	ASSERT_TRUE(last_sent->path.receiver.has_value());
	EXPECT_EQ(last_sent->path.receiver.value(), 888u);
	//应携带用户身份密钥
	ASSERT_TRUE(last_sent->config.contains(protocol::F_user_key));
	EXPECT_EQ(last_sent->config[protocol::F_user_key].get<uint64_t>(), 777u);
	//应携带终端身份密钥供中转站鉴权
	EXPECT_TRUE(last_sent->config.contains(protocol::F_terminal_key));
	//订阅清单随请求下发
	ASSERT_TRUE(last_sent->config[protocol::F_subscribed_evts].is_array());
	EXPECT_EQ(last_sent->config[protocol::F_subscribed_evts].size(), 1u);
}

//协议通道：订阅注销请求走同一通道
TEST_F(Event_Terminal_Test, 订阅注销请求走同一通道)
{
	//绑定伪造中转站并接入
	bind_fake_broker(true, 777, 888);
	ASSERT_TRUE(terminal.attach(key).has_value());
	//绑定发送端口：留存请求并回送成功应答
	terminal->bind(SilverEngine::Port_ID::Evt_Sender,
		[this](std::shared_ptr<SilverEngine::Event> evt)
		{
			//留存请求事件
			last_sent = evt;
			//构造成功应答
			std::shared_ptr<SilverEngine::Event> reply =
				std::make_shared<SilverEngine::Event>(evt->identity);
			reply->config[protocol::F_success] = true;
			//模拟中转站定向回执
			last_stream(reply);
		}, key);

	//注销一条订阅事件
	EXPECT_TRUE(terminal.subscriber_evts_remove(key,
		{ SilverEngine::Event_Identity("输入", "按键") }));
	//请求标识应为订阅注销
	ASSERT_TRUE(last_sent != nullptr);
	EXPECT_EQ(last_sent->identity.tag, protocol::remove);
	//应携带终端身份密钥
	EXPECT_TRUE(last_sent->config.contains(protocol::F_terminal_key));
}

//协议通道：中转站驳回时返回假
TEST_F(Event_Terminal_Test, 订阅登记被驳回返回假)
{
	//绑定伪造中转站并接入
	bind_fake_broker(true, 777, 888);
	ASSERT_TRUE(terminal.attach(key).has_value());
	//绑定发送端口：回送失败应答
	terminal->bind(SilverEngine::Port_ID::Evt_Sender,
		[this](std::shared_ptr<SilverEngine::Event> evt)
		{
			//构造失败应答（携带原因码）
			std::shared_ptr<SilverEngine::Event> reply =
				std::make_shared<SilverEngine::Event>(evt->identity);
			reply->config[protocol::F_success] = false;
			reply->config[protocol::F_error] = protocol::error_key_mismatch;
			//模拟中转站定向回执
			last_stream(reply);
		}, key);

	//登记应失败
	EXPECT_FALSE(terminal.subscriber_evts_add(key,
		{ SilverEngine::Event_Identity("输入", "按键") }));
}

//接收：未注册接收入口时事件落入原生集合
TEST_F(Event_Terminal_Test, 未注册接收端口时落原生集合)
{
	//接收一条事件
	terminal.receive(std::make_shared<SilverEngine::Event>(
		SilverEngine::Event_Identity("输入", "按键")));
	//原生集合应留存该事件
	ASSERT_NE(terminal.query(key), nullptr);
	EXPECT_EQ(terminal.query(key)->size(), 1u);
}

//接收：空事件被丢弃
TEST_F(Event_Terminal_Test, 接收空事件被丢弃)
{
	//接收空事件
	terminal.receive(std::shared_ptr<SilverEngine::Event>{});
	//原生集合应为空
	ASSERT_NE(terminal.query(key), nullptr);
	EXPECT_TRUE(terminal.query(key)->empty());
}

//接收：注册接收入口后事件被转发且不落原生集合
TEST_F(Event_Terminal_Test, 注册接收端口后事件被转发)
{
	//转发次数
	int received = 0;
	//绑定接收入口
	terminal->bind(SilverEngine::Port_ID::Evt_Receiver,
		[&received](std::shared_ptr<SilverEngine::Event>) { ++received; }, key);
	//接收一条事件
	terminal.receive(std::make_shared<SilverEngine::Event>(
		SilverEngine::Event_Identity("输入", "按键")));
	//事件应被转发
	EXPECT_EQ(received, 1);
	//原生集合不应留存
	EXPECT_TRUE(terminal.query(key)->empty());
}

//查阅与清空：错误密钥被拒绝
TEST_F(Event_Terminal_Test, 错误密钥查阅与清空被拒绝)
{
	//接收一条事件
	terminal.receive(std::make_shared<SilverEngine::Event>(
		SilverEngine::Event_Identity("输入", "按键")));
	//错误密钥查阅返回空指针
	EXPECT_EQ(terminal.query(key + 1), nullptr);
	//错误密钥清空失败
	EXPECT_FALSE(terminal.clear(key + 1));
	//事件仍在集合中
	ASSERT_NE(terminal.query(key), nullptr);
	EXPECT_EQ(terminal.query(key)->size(), 1u);
}

//查阅与清空：正确密钥可用
TEST_F(Event_Terminal_Test, 正确密钥清空成功)
{
	//接收两条事件
	terminal.receive(std::make_shared<SilverEngine::Event>(
		SilverEngine::Event_Identity("输入", "按键")));
	terminal.receive(std::make_shared<SilverEngine::Event>(
		SilverEngine::Event_Identity("输入", "松开")));
	//清空事件集合
	EXPECT_TRUE(terminal.clear(key));
	//集合应为空
	EXPECT_TRUE(terminal.query(key)->empty());
}

//订阅清单查询：应答清单被解析为标识集合
TEST_F(Event_Terminal_Test, 订阅清单查询解析应答)
{
	//绑定伪造中转站并接入
	bind_fake_broker(true, 777, 888);
	ASSERT_TRUE(terminal.attach(key).has_value());
	//绑定发送端口：回送带清单的成功应答
	terminal->bind(SilverEngine::Port_ID::Evt_Sender,
		[this](std::shared_ptr<SilverEngine::Event> evt)
		{
			//构造成功应答
			std::shared_ptr<SilverEngine::Event> reply =
				std::make_shared<SilverEngine::Event>(evt->identity);
			reply->config[protocol::F_success] = true;
			//写入两条订阅记录
			reply->config[protocol::F_subscribed_evts] = nlohmann::json::array({
				nlohmann::json::object({ {protocol::F_category, "输入"}, {protocol::F_tag, "按键"} }),
				nlohmann::json::object({ {protocol::F_category, "输入"}, {protocol::F_tag, "松开"} })
			});
			//模拟中转站定向回执
			last_stream(reply);
		}, key);

	//查询订阅清单
	const std::optional<std::vector<SilverEngine::Event_Identity>> list =
		terminal.subscriber_evts_check(key);
	//应答应被解析
	ASSERT_TRUE(list.has_value());
	ASSERT_EQ(list->size(), 2u);
	//首条记录类别正确
	EXPECT_EQ((*list)[0].category, "输入");
	//次条记录标签正确
	EXPECT_EQ((*list)[1].tag, "松开");
}

//订阅清单查询：失败应答返回空
TEST_F(Event_Terminal_Test, 订阅清单查询失败应答返回空)
{
	//绑定伪造中转站并接入
	bind_fake_broker(true, 777, 888);
	ASSERT_TRUE(terminal.attach(key).has_value());
	//绑定发送端口：回送失败应答
	terminal->bind(SilverEngine::Port_ID::Evt_Sender,
		[this](std::shared_ptr<SilverEngine::Event> evt)
		{
			//构造失败应答
			std::shared_ptr<SilverEngine::Event> reply =
				std::make_shared<SilverEngine::Event>(evt->identity);
			reply->config[protocol::F_success] = false;
			reply->config[protocol::F_error] = protocol::error_payload_invalid;
			//模拟中转站定向回执
			last_stream(reply);
		}, key);

	//查询应返回空
	EXPECT_FALSE(terminal.subscriber_evts_check(key).has_value());
}

//订阅清单查询：未接入时查询失败
TEST_F(Event_Terminal_Test, 未接入时订阅清单查询失败)
{
	//未接入时查询
	EXPECT_FALSE(terminal.subscriber_evts_check(key).has_value());
}

//身份密钥更换：成功时记录新密钥并用于后续发送
TEST_F(Event_Terminal_Test, 身份密钥更换成功更新密钥)
{
	//绑定伪造中转站并接入
	bind_fake_broker(true, 777, 888);
	ASSERT_TRUE(terminal.attach(key).has_value());
	//绑定发送端口：留存请求并回送新密钥
	terminal->bind(SilverEngine::Port_ID::Evt_Sender,
		[this](std::shared_ptr<SilverEngine::Event> evt)
		{
			//留存请求事件
			last_sent = evt;
			//构造成功应答（携带新密钥与废弃密钥）
			std::shared_ptr<SilverEngine::Event> reply =
				std::make_shared<SilverEngine::Event>(evt->identity);
			reply->config[protocol::F_success] = true;
			reply->config[protocol::F_user_key] = 999;
			reply->config[protocol::F_abandoned_key] = 777;
			//模拟中转站定向回执
			last_stream(reply);
		}, key);

	//更换身份密钥
	const std::optional<uint64_t> fresh = terminal.identity(key);
	//应返回中转站分配的新密钥
	ASSERT_TRUE(fresh.has_value());
	EXPECT_EQ(fresh.value(), 999u);
	//请求应携带终端身份密钥
	ASSERT_TRUE(last_sent != nullptr);
	EXPECT_TRUE(last_sent->config.contains(protocol::F_terminal_key));

	//再次换钥时请求携带的用户身份密钥已是上次分配的新值
	EXPECT_EQ(terminal.identity(key).value_or(0), 999u);
	ASSERT_TRUE(last_sent != nullptr);
	ASSERT_TRUE(last_sent->config.contains(protocol::F_user_key));
	EXPECT_EQ(last_sent->config[protocol::F_user_key].get<uint64_t>(), 999u);
}

//身份密钥更换：失败时返回旧密钥
TEST_F(Event_Terminal_Test, 身份密钥更换失败保留旧密钥)
{
	//绑定伪造中转站并接入
	bind_fake_broker(true, 777, 888);
	ASSERT_TRUE(terminal.attach(key).has_value());
	//绑定发送端口：回送失败应答
	terminal->bind(SilverEngine::Port_ID::Evt_Sender,
		[this](std::shared_ptr<SilverEngine::Event> evt)
		{
			//构造失败应答
			std::shared_ptr<SilverEngine::Event> reply =
				std::make_shared<SilverEngine::Event>(evt->identity);
			reply->config[protocol::F_success] = false;
			reply->config[protocol::F_error] = protocol::error_key_pool_exhausted;
			//模拟中转站定向回执
			last_stream(reply);
		}, key);

	//更换身份密钥应返回旧密钥
	const std::optional<uint64_t> kept = terminal.identity(key);
	ASSERT_TRUE(kept.has_value());
	EXPECT_EQ(kept.value(), 777u);
}

//退出：未接入时失败
TEST_F(Event_Terminal_Test, 未接入时退出失败)
{
	//未接入时退出
	EXPECT_FALSE(terminal.detach(key));
}

//退出：成功应答后清除中转站密钥
TEST_F(Event_Terminal_Test, 退出成功清除中转站密钥)
{
	//绑定伪造中转站并接入
	bind_fake_broker(true, 777, 888);
	ASSERT_TRUE(terminal.attach(key).has_value());
	//绑定发送端口：回送成功应答
	terminal->bind(SilverEngine::Port_ID::Evt_Sender,
		[this](std::shared_ptr<SilverEngine::Event> evt)
		{
			//构造成功应答
			std::shared_ptr<SilverEngine::Event> reply =
				std::make_shared<SilverEngine::Event>(evt->identity);
			reply->config[protocol::F_success] = true;
			//模拟中转站定向回执
			last_stream(reply);
		}, key);

	//退出中转站
	EXPECT_TRUE(terminal.detach(key));
	//中转站身份密钥应被清除
	EXPECT_FALSE(terminal.broker().has_value());
}

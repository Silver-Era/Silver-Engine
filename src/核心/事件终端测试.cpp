//事件终端测试：覆盖权限密钥生成、密钥校验、发送与接收通道、原生事件集合与中转站接入
#include <gtest/gtest.h>

//获取事件终端
#include "Engine/EngineFoundation/src/event/Event_Terminal/事件终端.h"

//构造测试事件
static std::shared_ptr<SilverEngine::Event> make_event(const std::string& category,
	const std::string& tag)
{
	//空配置包
	const nlohmann::json config = nlohmann::json::object();
	//返回共享事件
	return std::make_shared<SilverEngine::Event>("", "", category, tag, config);
}

//事件终端测试夹具
class Event_Terminal_Test : public ::testing::Test
{
protected:
	//被测终端
	SilverEngine::Event_Terminal terminal;
};

//权限密钥：类型为无符号64位
TEST_F(Event_Terminal_Test, 权限密钥类型为无符号64位)
{
	//权限密钥接口必须返回无符号64位可选值
	static_assert(std::is_same_v<decltype(terminal.key()), std::optional<uint64_t>>);
	SUCCEED();
}

//权限密钥：首次生成返回有效非零值
TEST_F(Event_Terminal_Test, 首次生成密钥有效)
{
	//生成权限密钥
	const uint64_t key = terminal.key().value();
	//密钥不应为零
	EXPECT_NE(key, 0);
}

//权限密钥：重复生成返回无效值
TEST_F(Event_Terminal_Test, 重复生成密钥返回无效值)
{
	//首次生成
	const uint64_t first = terminal.key().value();
	//再次生成
	const std::optional<uint64_t> second = terminal.key();
	//首次有效
	EXPECT_NE(first, 0);
	//再次应返回无效值
	EXPECT_FALSE(second.has_value());
}

//密钥校验：密钥不匹配时发送失败
TEST_F(Event_Terminal_Test, 错误密钥发送失败)
{
	//生成权限密钥
	const uint64_t key = terminal.key().value();
	//注册发送通道
	terminal->bind(SilverEngine::Port_ID::Evt_Sender, [](std::shared_ptr<SilverEngine::Event>) {});
	//以错误密钥发送
	EXPECT_FALSE(terminal.send(make_event("输入", "按键"), key + 1));
}

//发送空事件：返回失败且不调用发送入口
TEST_F(Event_Terminal_Test, 发送空事件返回失败)
{
	//生成权限密钥
	const uint64_t key = terminal.key().value();
	//发送入口调用次数
	int sent = 0;
	//注册发送通道
	terminal->bind(SilverEngine::Port_ID::Evt_Sender,
		[&sent](std::shared_ptr<SilverEngine::Event>) { ++sent; });
	//发送空事件
	EXPECT_FALSE(terminal.send(std::shared_ptr<SilverEngine::Event>{}, key));
	//发送入口不应被调用
	EXPECT_EQ(sent, 0);
}

//发送通道：未注册时发送失败
TEST_F(Event_Terminal_Test, 未注册发送通道时发送失败)
{
	//生成权限密钥
	const uint64_t key = terminal.key().value();
	//未注册任何发送通道
	EXPECT_FALSE(terminal.send(make_event("输入", "按键"), key));
}

//事件构造：以事件标识构造并写入收发对象
TEST_F(Event_Terminal_Test, 标识构造写入事件字段)
{
	//待写入标识
	const SilverEngine::Event_Identity identity("输入", "按键");
	//以标识构造事件
	const std::shared_ptr<SilverEngine::Event> evt =
		terminal.build("发送者", "接收者", identity);
	//事件应构造成功
	ASSERT_NE(evt, nullptr);
	//发起者一致
	EXPECT_EQ(evt->sender, "发送者");
	//目标一致
	EXPECT_EQ(evt->receiver, "接收者");
	//事件标识一致
	EXPECT_TRUE(evt->identity == identity);
}

//发送通道：注册后发送成功且事件被送出
TEST_F(Event_Terminal_Test, 注册后发送成功)
{
	//生成权限密钥
	const uint64_t key = terminal.key().value();
	//送出次数
	int sent = 0;
	//注册发送通道（注册接口返回 Terminal_Port&，仅注册）
	terminal->bind(SilverEngine::Port_ID::Evt_Sender,
		[&sent](std::shared_ptr<SilverEngine::Event>) { ++sent; });
	//发送事件
	EXPECT_TRUE(terminal.send(make_event("输入", "按键"), key));
	//事件应被送出一次
	EXPECT_EQ(sent, 1);
}

//发送通道：批量重载可用
TEST_F(Event_Terminal_Test, 批量发送重载可用)
{
	//生成权限密钥
	const uint64_t key = terminal.key().value();
	//送出事件数
	size_t sent_count = 0;
	//注册批量发送通道（多事件重载，仅注册）
	terminal->bind(SilverEngine::Port_ID::Evts_Sender,
		[&sent_count](std::vector<std::shared_ptr<SilverEngine::Event>> events)
		{ sent_count = events.size(); });
	//批量发送两条事件
	std::vector<std::shared_ptr<SilverEngine::Event>> events{
		make_event("输入", "按键"), make_event("输入", "松开")
	};
	EXPECT_TRUE(terminal.send(events, key));
	//两条事件应整体送出
	EXPECT_EQ(sent_count, 2u);
}

//接收通道：未注册时事件落入原生集合
TEST_F(Event_Terminal_Test, 未注册接收通道时落原生集合)
{
	//生成权限密钥
	const uint64_t key = terminal.key().value();
	//接收一条事件
	terminal.receive(make_event("输入", "按键"));
	//原生集合应留存该事件
	EXPECT_EQ(terminal.query(key)->size(), 1u);
}

//接收通道：注册后事件被转发且不落原生集合
TEST_F(Event_Terminal_Test, 注册接收通道后事件被转发)
{
	//生成权限密钥
	const uint64_t key = terminal.key().value();
	//接收次数
	int received = 0;
	//注册接收通道（仅注册）
	terminal->bind(SilverEngine::Port_ID::Evt_Receiver,
		[&received](std::shared_ptr<SilverEngine::Event>) { ++received; });
	//接收一条事件
	terminal.receive(make_event("输入", "按键"));
	//事件应被转发
	EXPECT_EQ(received, 1);
	//原生集合不应留存
	EXPECT_EQ(terminal.query(key)->size(), 0u);
}

//接收通道：批量重载可用
TEST_F(Event_Terminal_Test, 批量接收入口可用)
{
	//生成权限密钥
	const uint64_t key = terminal.key().value();
	//接收事件数
	size_t received_count = 0;
	//注册批量接收通道（多事件重载，仅注册）
	terminal->bind(SilverEngine::Port_ID::Evts_Receiver,
		[&received_count](std::vector<std::shared_ptr<SilverEngine::Event>> events)
		{ received_count = events.size(); });
	//批量接收两条事件
	std::vector<std::shared_ptr<SilverEngine::Event>> events{
		make_event("输入", "按键"), make_event("输入", "松开")
	};
	terminal.receive(events);
	//两条事件应整体转发
	EXPECT_EQ(received_count, 2u);
	//原生集合不应留存
	EXPECT_EQ(terminal.query(key)->size(), 0u);
}

//事件清空：密钥错误时清空失败
TEST_F(Event_Terminal_Test, 错误密钥清空失败)
{
	//生成权限密钥
	const uint64_t key = terminal.key().value();
	//接收一条事件
	terminal.receive(make_event("输入", "按键"));
	//以错误密钥清空
	EXPECT_FALSE(terminal.clear(key + 1));
	//事件仍在集合中
	EXPECT_EQ(terminal.query(key)->size(), 1u);
}

//事件清空：密钥正确时集合被清空
TEST_F(Event_Terminal_Test, 正确密钥清空成功)
{
	//生成权限密钥
	const uint64_t key = terminal.key().value();
	//接收两条事件
	terminal.receive(make_event("输入", "按键"));
	terminal.receive(make_event("输入", "松开"));
	//清空事件集合
	EXPECT_TRUE(terminal.clear(key));
	//集合应为空
	EXPECT_EQ(terminal.query(key)->size(), 0u);
}

//发送与接收：send 计入发送通道，未注册接收通道时事件落入原生集合
TEST_F(Event_Terminal_Test, 发送走通道且接收落入原生集合)
{
	//生成权限密钥
	const uint64_t key = terminal.key().value();
	//送出次数
	int sent = 0;
	//注册发送通道
	terminal->bind(SilverEngine::Port_ID::Evt_Sender, [&sent](std::shared_ptr<SilverEngine::Event>) { ++sent; });
	//发送：走发送通道，计数应增加
	EXPECT_TRUE(terminal.send(make_event("输入", "按键"), key));
	EXPECT_EQ(sent, 1);
	//接收：未注册接收通道，事件应落入原生集合
	terminal.receive(make_event("输入", "松开"));
	EXPECT_EQ(terminal.query(key)->size(), 1u);
}

//接入中转站：密钥不匹配时接入失败
TEST_F(Event_Terminal_Test, 错误密钥接入失败)
{
	//生成权限密钥
	const uint64_t key = terminal.key().value();
	//以错误密钥接入
	EXPECT_FALSE(terminal.attach("模块", key + 1));
}

//接入中转站：接入信息被完整传递给接入入口
TEST_F(Event_Terminal_Test, 接入信息被传递给接入入口)
{
	//生成权限密钥
	const uint64_t key = terminal.key().value();
	//接入入口收到的模块名
	std::string received_name;
	//接入入口收到的权限密钥
	uint64_t received_key = 0;
	//接入入口接到的接收通道
	std::function<void(std::shared_ptr<SilverEngine::Event>)> received_entry;

	//先注册单事件接收入口，避免接入时解引用未初始化的入口指针
	terminal->bind(SilverEngine::Port_ID::Evt_Receiver,
		[](std::shared_ptr<SilverEngine::Event>) {});
	//注册中转站接入入口
	terminal->bind(SilverEngine::Port_ID::Broker_Attacher,
		[&](auto&& module_name, auto&& acl_key, auto&& entry)
		{
			//留存模块名
			received_name = module_name;
			//留存权限密钥
			received_key = acl_key;
			//留存接收通道
			received_entry = entry;
		});

	//接入中转站
	EXPECT_TRUE(terminal.attach("模块", key));
	//模块名应被传递
	EXPECT_EQ(received_name, "模块");
	//权限密钥应被传递
	EXPECT_EQ(received_key, static_cast<uint64_t>(key));
	//接收通道应可用
	EXPECT_TRUE(static_cast<bool>(received_entry));
}

//接入中转站：经接入通道送入的事件最终转交给已注册的接收通道
TEST_F(Event_Terminal_Test, 接入后经通道送入事件)
{
	//生成权限密钥
	const uint64_t key = terminal.key().value();
	//接入入口接到的接收通道
	std::function<void(std::shared_ptr<SilverEngine::Event>)> received_entry;
	//已注册接收通道的转发次数
	int forwarded = 0;

	//注册单事件接收入口
	terminal->bind(SilverEngine::Port_ID::Evt_Receiver,
		[&forwarded](std::shared_ptr<SilverEngine::Event>) { ++forwarded; });
	//注册中转站接入入口
	terminal->bind(SilverEngine::Port_ID::Broker_Attacher,
		[&received_entry](auto&&, auto&&, auto&& entry) { received_entry = entry; });

	//接入中转站
	EXPECT_TRUE(terminal.attach("模块", key));
	//经接入通道送入一条事件
	received_entry(make_event("输入", "按键"));
	//事件应被转交给已注册的接收通道
	EXPECT_EQ(forwarded, 1);
	//已注册接收通道时，原生集合不应留存事件
	EXPECT_EQ(terminal.query(key)->size(), 0u);
}

//密钥未生成：所有对外接口一律锁定，不再默认开放
TEST_F(Event_Terminal_Test, 密钥未生成时接口全部锁定)
{
	//注册发送通道（仅注册，不涉及权限校验）
	terminal->bind(SilverEngine::Port_ID::Evt_Sender, [](std::shared_ptr<SilverEngine::Event>) {});
	//未生成密钥时发送被拒绝
	EXPECT_FALSE(terminal.send(make_event("输入", "按键"), 0));
	//未生成密钥时清空被拒绝
	EXPECT_FALSE(terminal.clear(0));
	//未生成密钥时接入被拒绝
	EXPECT_FALSE(terminal.attach("模块", 0));
	//未生成密钥时查阅返回空指针
	EXPECT_EQ(terminal.query(0), nullptr);
}

//错误密钥查询：返回空指针
TEST_F(Event_Terminal_Test, 错误密钥查询返回空指针)
{
	//生成权限密钥
	const uint64_t key = terminal.key().value();
	//以错误密钥查询应返回空指针
	EXPECT_EQ(terminal.query(key + 1), nullptr);
	//以正确密钥查询应可用
	EXPECT_NE(terminal.query(key), nullptr);
}

//零密钥访问：已生成非零密钥后，以零密钥调用各接口一律被拒绝
TEST_F(Event_Terminal_Test, 零密钥访问被拒绝)
{
	//生成权限密钥
	const uint64_t key = terminal.key().value();
	//密钥应为非零
	EXPECT_NE(key, 0);
	//注册发送通道
	terminal->bind(SilverEngine::Port_ID::Evt_Sender, [](std::shared_ptr<SilverEngine::Event>) {});
	//以零密钥发送被拒绝
	EXPECT_FALSE(terminal.send(make_event("输入", "按键"), 0));
	//以零密钥清空被拒绝
	EXPECT_FALSE(terminal.clear(0));
	//以零密钥接入被拒绝
	EXPECT_FALSE(terminal.attach("模块", 0));
	//以零密钥查阅返回空指针
	EXPECT_EQ(terminal.query(0), nullptr);
}

//空事件批量发送：空集合发送成功且统计数量为零
TEST_F(Event_Terminal_Test, 空事件批量发送成功)
{
	//生成权限密钥
	const uint64_t key = terminal.key().value();
	//批量送出事件数（初值设为他值以确认被刷新）
	size_t sent_count = 999;
	//注册批量发送通道
	terminal->bind(SilverEngine::Port_ID::Evts_Sender,
		[&sent_count](std::vector<std::shared_ptr<SilverEngine::Event>> events)
		{ sent_count = events.size(); });
	//空事件集合
	std::vector<std::shared_ptr<SilverEngine::Event>> events;
	//空集合也应发送成功
	EXPECT_TRUE(terminal.send(events, key));
	//统计到的数量应为零
	EXPECT_EQ(sent_count, 0u);
}

//大批量接收：多条事件整体落入原生集合
TEST_F(Event_Terminal_Test, 大批量接收落入原生集合)
{
	//生成权限密钥
	const uint64_t key = terminal.key().value();
	//构造大批量事件
	std::vector<std::shared_ptr<SilverEngine::Event>> events;
	for (int index = 0; index < 128; index++)
		events.push_back(make_event("输入", "按键"));
	//批量接收
	terminal.receive(events);
	//全部落入原生集合
	EXPECT_EQ(terminal.query(key)->size(), 128u);
}

//重复注册接收通道：以最新注册的通道为准
TEST_F(Event_Terminal_Test, 重复注册接收通道以最新为准)
{
	//生成权限密钥
	const uint64_t key = terminal.key().value();
	//旧通道转发次数
	int old_received = 0;
	//新通道转发次数
	int new_received = 0;
	//注册旧接收通道
	terminal->bind(SilverEngine::Port_ID::Evt_Receiver,
		[&old_received](std::shared_ptr<SilverEngine::Event>) { ++old_received; });
	//注册新接收通道覆盖旧通道
	terminal->bind(SilverEngine::Port_ID::Evt_Receiver,
		[&new_received](std::shared_ptr<SilverEngine::Event>) { ++new_received; });
	//接收一条事件
	terminal.receive(make_event("输入", "按键"));
	//旧通道不应被调用
	EXPECT_EQ(old_received, 0);
	//新通道应被调用一次
	EXPECT_EQ(new_received, 1);
	//已注册接收通道时原生集合不应留存
	EXPECT_EQ(terminal.query(key)->size(), 0u);
}

//接入后多次发送：接入成功后可连续发送并累计
TEST_F(Event_Terminal_Test, 接入后多次发送累计)
{
	//生成权限密钥
	const uint64_t key = terminal.key().value();
	//送出次数
	int sent = 0;
	//注册接收通道（接入时使用）
	terminal->bind(SilverEngine::Port_ID::Evt_Receiver, [](std::shared_ptr<SilverEngine::Event>) {});
	//注册接入入口
	terminal->bind(SilverEngine::Port_ID::Broker_Attacher,[](auto&&, auto&&, auto&&) {});
	//注册发送通道
	terminal->bind(SilverEngine::Port_ID::Evt_Sender, [&sent](std::shared_ptr<SilverEngine::Event>) { ++sent; });
	//接入中转站
	EXPECT_TRUE(terminal.attach("模块", key));
	//连续发送三条事件
	EXPECT_TRUE(terminal.send(make_event("输入", "按键"), key));
	EXPECT_TRUE(terminal.send(make_event("输入", "松开"), key));
	EXPECT_TRUE(terminal.send(make_event("输入", "摇杆"), key));
	//三条都应被送出
	EXPECT_EQ(sent, 3);
}

//错误密钥接入：接入信息不落地
TEST_F(Event_Terminal_Test, 错误密钥接入信息不落地)
{
	//生成权限密钥
	const uint64_t key = terminal.key().value();
	//接入入口收到的模块名
	std::string received_name;
	//注册接收通道（避免接入时使用未初始化的入口）
	terminal->bind(SilverEngine::Port_ID::Evt_Receiver, [](std::shared_ptr<SilverEngine::Event>) {});
	//注册接入入口
	terminal->bind(SilverEngine::Port_ID::Broker_Attacher,
		[&received_name](auto&& name, auto&&, auto&&) { received_name = name; });
	//以错误密钥接入
	EXPECT_FALSE(terminal.attach("模块", key + 1));
	//接入信息不应被传递
	EXPECT_TRUE(received_name.empty());
}

//清空后原密钥仍可用：清空事件后可继续接收与查阅
TEST_F(Event_Terminal_Test, 清空后原密钥仍可用)
{
	//生成权限密钥
	const uint64_t key = terminal.key().value();
	//接收两条事件
	terminal.receive(make_event("输入", "按键"));
	terminal.receive(make_event("输入", "松开"));
	//清空事件集合
	EXPECT_TRUE(terminal.clear(key));
	//清空后集合应为空
	EXPECT_EQ(terminal.query(key)->size(), 0u);
	//再次接收一条事件
	terminal.receive(make_event("输入", "摇杆"));
	//原密钥仍可查阅，集合规模为一
	EXPECT_EQ(terminal.query(key)->size(), 1u);
}


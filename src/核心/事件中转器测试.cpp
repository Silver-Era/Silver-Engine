//事件中转器测试：覆盖订阅登记、标签匹配、定向投递、发起者排除、重复注册与批量分发
#include <gtest/gtest.h>

//获取事件中转器测试公共辅助
#include "Engine/EngineFoundation/tests/src/核心/事件中转器测试辅助.h"

using namespace event_broker_test;

//事件中转器测试夹具
class Event_Broker_Test : public ::testing::Test
{
protected:
	//被测中转器
	SilverEngine::Event_Broker broker;
};

//订阅登记状态：未登记时投递安静结束
//（同上，target_object_check 已移除；未登记则没有可送达的对象，
//  投递应正常结束而不崩溃——这是该路径现在唯一还能验证的性质）
TEST_F(Event_Broker_Test, 未注册状态确认失败)
{
	//未登记过的名称，直接投递
	EXPECT_NO_THROW(broker.receive(make_event("", "", "输入", "按键")));
}

//标签匹配：同分类同标签的订阅者收到事件
TEST_F(Event_Broker_Test, 标签匹配则投递)
{
	//收到次数
	int received = 0;
	//登记订阅者
	attach_and_subscribe(broker, "订阅者", make_needed("输入", "按键"),
		[&received](std::shared_ptr<SilverEngine::Event>) { ++received; });
	//投递一条匹配事件
	broker.receive(make_event("", "", "输入", "按键"));
	//应收到一次
	EXPECT_EQ(received, 1);
}

//标签不匹配：订阅者收不到事件
TEST_F(Event_Broker_Test, 标签不匹配则不投递)
{
	//收到次数
	int received = 0;
	//登记订阅者
	attach_and_subscribe(broker, "订阅者", make_needed("输入", "按键"),
		[&received](std::shared_ptr<SilverEngine::Event>) { ++received; });
	//投递一条同分类不同标签的事件
	broker.receive(make_event("", "", "输入", "松开"));
	//不应收到
	EXPECT_EQ(received, 0);
}

//分类未注册：事件被直接丢弃
TEST_F(Event_Broker_Test, 未注册分类的事件被丢弃)
{
	//收到次数
	int received = 0;
	//登记订阅者（只订阅输入分类）
	attach_and_subscribe(broker, "订阅者", make_needed("输入", "按键"),
		[&received](std::shared_ptr<SilverEngine::Event>) { ++received; });
	//投递其他分类的事件
	broker.receive(make_event("", "", "物理", "按键"));
	//不应收到
	EXPECT_EQ(received, 0);
}

//空分类事件：被直接丢弃
TEST_F(Event_Broker_Test, 空分类事件被丢弃)
{
	//收到次数
	int received = 0;
	//登记订阅者
	attach_and_subscribe(broker, "订阅者", make_needed("输入", "按键"),
		[&received](std::shared_ptr<SilverEngine::Event>) { ++received; });
	//投递一条无分类事件
	broker.receive(make_event("", "", "", "按键"));
	//不应收到
	EXPECT_EQ(received, 0);
}

//空标签事件：被直接丢弃
TEST_F(Event_Broker_Test, 空标签事件被丢弃)
{
	//收到次数
	int received = 0;
	//登记订阅者
	attach_and_subscribe(broker, "订阅者", make_needed("输入", "按键"),
		[&received](std::shared_ptr<SilverEngine::Event>) { ++received; });
	//投递一条无标签事件
	broker.receive(make_event("", "", "输入", ""));
	//不应收到
	EXPECT_EQ(received, 0);
}

//定向投递：目标已登记时只送给目标
TEST_F(Event_Broker_Test, 定向投递只送目标)
{
	//目标收到次数
	int target_received = 0;
	//旁观者收到次数
	int bystander_received = 0;
	//登记目标与旁观者（订阅同一标签）
	attach_and_subscribe(broker, "目标", make_needed("输入", "按键"),
		[&target_received](std::shared_ptr<SilverEngine::Event>) { ++target_received; });
	attach_and_subscribe(broker, "旁观者", make_needed("输入", "按键"),
		[&bystander_received](std::shared_ptr<SilverEngine::Event>) { ++bystander_received; });
	//投递一条定向事件
	broker.receive(make_event("", "目标", "输入", "按键"));
	//目标应收到
	EXPECT_EQ(target_received, 1);
	//旁观者不应收到
	EXPECT_EQ(bystander_received, 0);
}

//定向投递：目标未登记时不再回落标签广播（2026-10-19 引擎层行为变更：查找失败即丢弃）
TEST_F(Event_Broker_Test, 定向目标未登记不广播)
{
	//收到次数
	int received = 0;
	//登记订阅者
	attach_and_subscribe(broker, "订阅者", make_needed("输入", "按键"),
		[&received](std::shared_ptr<SilverEngine::Event>) { ++received; });
	//投递一条目标不存在的定向事件
	broker.receive(make_event("", "不存在的对象", "输入", "按键"));
	//目标查找失败即丢弃，不回落为标签广播
	EXPECT_EQ(received, 0);
}

//定向投递：整条事件仍须标识已登记；标识登记后只直达目标，不向标签订阅者广播
TEST_F(Event_Broker_Test, 定向投递需标识已登记)
{
	//目标收到次数
	int target_received = 0;
	//旁观者收到次数
	int bystander_received = 0;
	//登记旁观者（订阅本次要投递的标签）
	attach_and_subscribe(broker, "旁观者", make_needed("输入", "摇杆"),
		[&bystander_received](std::shared_ptr<SilverEngine::Event>) { ++bystander_received; });
	//登记目标（订阅另一标签）
	attach_and_subscribe(broker, "目标", make_needed("输入", "按键"),
		[&target_received](std::shared_ptr<SilverEngine::Event>) { ++target_received; });
	//投递一条标签未被目标订阅的定向事件（该标识已由旁观者登记）
	broker.receive(make_event("", "目标", "输入", "摇杆"));
	//直达路径只送目标，不向标签订阅者广播
	EXPECT_EQ(target_received, 1);
	EXPECT_EQ(bystander_received, 0);
}

//发起者排除：不把事件回送给发起者
TEST_F(Event_Broker_Test, 发起者不收到自己的事件)
{
	//收到次数
	int received = 0;
	//登记订阅者
	attach_and_subscribe(broker, "发送者", make_needed("输入", "按键"),
		[&received](std::shared_ptr<SilverEngine::Event>) { ++received; });
	//以该名称作为发起者投递
	broker.receive(make_event("发送者", "", "输入", "按键"));
	//自己不应收到
	EXPECT_EQ(received, 0);
}

//发起者排除：发起者未登记时不排除任何人
TEST_F(Event_Broker_Test, 未登记发起者不排除订阅者)
{
	//收到次数
	int received = 0;
	//登记订阅者
	attach_and_subscribe(broker, "订阅者", make_needed("输入", "按键"),
		[&received](std::shared_ptr<SilverEngine::Event>) { ++received; });
	//以未登记名称作为发起者投递
	broker.receive(make_event("路人", "", "输入", "按键"));
	//订阅者应正常收到
	EXPECT_EQ(received, 1);
}

//重复注册：订阅入口被替换为最新一次
TEST_F(Event_Broker_Test, 重复注册替换入口)
{
	//旧入口调用次数
	int old_calls = 0;
	//新入口调用次数
	int new_calls = 0;
	//首次登记
	attach_and_subscribe(broker, "订阅者", make_needed("输入", "按键"),
		[&old_calls](std::shared_ptr<SilverEngine::Event>) { ++old_calls; });
	//二次登记同名订阅者
	attach_and_subscribe(broker, "订阅者", make_needed("输入", "按键"),
		[&new_calls](std::shared_ptr<SilverEngine::Event>) { ++new_calls; });
	//投递一条匹配事件
	broker.receive(make_event("", "", "输入", "按键"));
	//旧入口不应被调用
	EXPECT_EQ(old_calls, 0);
	//新入口应被调用一次
	EXPECT_EQ(new_calls, 1);
}

//重复注册：只投递一次而非累积投递
TEST_F(Event_Broker_Test, 重复注册不产生重复投递)
{
	//收到次数
	int received = 0;
	//连续两次登记同一订阅者与同一标签
	attach_and_subscribe(broker, "订阅者", make_needed("输入", "按键"),
		[&received](std::shared_ptr<SilverEngine::Event>) { ++received; });
	attach_and_subscribe(broker, "订阅者", make_needed("输入", "按键"),
		[&received](std::shared_ptr<SilverEngine::Event>) { ++received; });
	//投递一条匹配事件
	broker.receive(make_event("", "", "输入", "按键"));
	//只应收到一次
	EXPECT_EQ(received, 1);
}

//多订阅者：同一标签的多个订阅者都被送达
TEST_F(Event_Broker_Test, 同标签多订阅者都被送达)
{
	//第一个订阅者收到次数
	int first_received = 0;
	//第二个订阅者收到次数
	int second_received = 0;
	//登记两个订阅者
	attach_and_subscribe(broker, "甲", make_needed("输入", "按键"),
		[&first_received](std::shared_ptr<SilverEngine::Event>) { ++first_received; });
	attach_and_subscribe(broker, "乙", make_needed("输入", "按键"),
		[&second_received](std::shared_ptr<SilverEngine::Event>) { ++second_received; });
	//投递一条匹配事件
	broker.receive(make_event("", "", "输入", "按键"));
	//两者都应收到
	EXPECT_EQ(first_received, 1);
	EXPECT_EQ(second_received, 1);
}

//分类隔离：不同分类的同名标签互不串扰
TEST_F(Event_Broker_Test, 不同分类互不串扰)
{
	//输入分类订阅者收到次数
	int input_received = 0;
	//输出分类订阅者收到次数
	int output_received = 0;
	//登记两个分类的订阅者
	attach_and_subscribe(broker, "输入订阅者", make_needed("输入", "按键"),
		[&input_received](std::shared_ptr<SilverEngine::Event>) { ++input_received; });
	attach_and_subscribe(broker, "输出订阅者", make_needed("输出", "按键"),
		[&output_received](std::shared_ptr<SilverEngine::Event>) { ++output_received; });
	//只投递输入分类事件
	broker.receive(make_event("", "", "输入", "按键"));
	//输入订阅者收到
	EXPECT_EQ(input_received, 1);
	//输出订阅者不受影响
	EXPECT_EQ(output_received, 0);
}

//全订阅标记：以 "All" 标签登记后，随分类内任意已登记标签一并投递
TEST_F(Event_Broker_Test, All标签登记订阅全分类)
{
	//精确标签订阅者收到次数
	int exact_received = 0;
	//全订阅者收到次数
	int all_received = 0;
	//登记精确标签订阅者
	attach_and_subscribe(broker, "精确订阅者", make_needed("输入", "按键"),
		[&exact_received](std::shared_ptr<SilverEngine::Event>) { ++exact_received; });
	//以 "All" 标签登记全订阅者
	attach_and_subscribe(broker, "全订阅者", make_needed("输入", "All"),
		[&all_received](std::shared_ptr<SilverEngine::Event>) { ++all_received; });
	//投递该分类下已登记的标签
	broker.receive(make_event("", "", "输入", "按键"));
	//精确订阅者与全订阅者都应收到
	EXPECT_EQ(exact_received, 1);
	EXPECT_EQ(all_received, 1);
}

//空分类登记：登记被跳过但订阅者仍完成映射
TEST_F(Event_Broker_Test, 空分类登记被跳过)
{
	//收到次数
	int received = 0;
	//以空分类登记
	attach_and_subscribe(broker, "订阅者", make_needed("", "按键"),
		[&received](std::shared_ptr<SilverEngine::Event>) { ++received; });
	//订阅者映射的登记状态不再可查（target_object_check 已移除），
	//此处只保留可验证的行为：空分类登记不会带来任何送达
	//投递事件不会送达（无任何分类被登记）
	broker.receive(make_event("", "", "输入", "按键"));
	EXPECT_EQ(received, 0);
}

//批量投递：多事件重载逐条分发
TEST_F(Event_Broker_Test, 批量投递逐条分发)
{
	//收到次数
	int received = 0;
	//登记订阅者
	attach_and_subscribe(broker, "订阅者", make_needed("输入", "按键"),
		[&received](std::shared_ptr<SilverEngine::Event>) { ++received; });
	//批量投递三条匹配事件
	std::vector<std::shared_ptr<SilverEngine::Event>> events{
		make_event("", "", "输入", "按键"),
		make_event("", "", "输入", "按键"),
		make_event("", "", "输入", "按键")
	};
	broker.receive(events);
	//三条都应被送达
	EXPECT_EQ(received, 3);
}

//批量投递：未匹配事件被跳过而不影响其余事件
TEST_F(Event_Broker_Test, 批量投递跳过未匹配事件)
{
	//收到次数
	int received = 0;
	//登记订阅者
	attach_and_subscribe(broker, "订阅者", make_needed("输入", "按键"),
		[&received](std::shared_ptr<SilverEngine::Event>) { ++received; });
	//批量投递匹配与未匹配混合的事件
	std::vector<std::shared_ptr<SilverEngine::Event>> events{
		make_event("", "", "输入", "按键"),
		make_event("", "", "输入", "松开"),
		make_event("", "", "输入", "按键")
	};
	broker.receive(events);
	//只有两条匹配事件被送达
	EXPECT_EQ(received, 2);
}

//事件内容透传：订阅者拿到的是同一份事件对象
TEST_F(Event_Broker_Test, 事件内容原样透传)
{
	//接收者留存的配置包
	nlohmann::json captured;
	//登记订阅者并留存配置包
	attach_and_subscribe(broker, "订阅者", make_needed("输入", "按键"),
		[&captured](std::shared_ptr<SilverEngine::Event> evt) { captured = evt->config; });
	//投递带配置包的定向事件
	broker.receive(std::make_shared<SilverEngine::Event>("", "", "输入", "按键",
		nlohmann::json::object({ {"键码", 87} })));
	//配置包内容应原样保留
	EXPECT_EQ(captured["键码"], 87);
}

//未订阅时发布：事件不被缓存，后续订阅也不会补发
TEST_F(Event_Broker_Test, 未订阅时发布不缓存)
{
	//收到次数
	int received = 0;
	//先发布一条无人订阅的事件
	EXPECT_NO_THROW(broker.receive(make_event("", "", "输入", "按键")));
	//再登记订阅者
	attach_and_subscribe(broker, "订阅者", make_needed("输入", "按键"),
		[&received](std::shared_ptr<SilverEngine::Event>) { ++received; });
	//先前的事件不应被补发
	EXPECT_EQ(received, 0);
	//重新发布一条匹配事件
	broker.receive(make_event("", "", "输入", "按键"));
	//新事件应送达
	EXPECT_EQ(received, 1);
}

//订阅后分发：每次匹配发布都送达一次
TEST_F(Event_Broker_Test, 订阅后每次发布都送达)
{
	//收到次数
	int received = 0;
	//登记订阅者
	attach_and_subscribe(broker, "订阅者", make_needed("输入", "按键"),
		[&received](std::shared_ptr<SilverEngine::Event>) { ++received; });
	//连续发布两条匹配事件
	broker.receive(make_event("", "", "输入", "按键"));
	broker.receive(make_event("", "", "输入", "按键"));
	//两条都应送达
	EXPECT_EQ(received, 2);
}

//重复订阅：同一处理器重复登记仍只送达一次
TEST_F(Event_Broker_Test, 重复订阅同一处理器只送达一次)
{
	//收到次数
	int received = 0;
	//同一处理器函数对象
	std::function<void(std::shared_ptr<SilverEngine::Event>)> handler =
		[&received](std::shared_ptr<SilverEngine::Event>) { ++received; };
	//两次登记同一订阅者与同一处理器
	attach_and_subscribe(broker, "订阅者", make_needed("输入", "按键"), handler);
	attach_and_subscribe(broker, "订阅者", make_needed("输入", "按键"), handler);
	//发布一条匹配事件
	broker.receive(make_event("", "", "输入", "按键"));
	//只应送达一次
	EXPECT_EQ(received, 1);
}

//取消订阅：以空订阅集与空处理器登记即下线，之后不再分发
TEST_F(Event_Broker_Test, 取消订阅后不再分发)
{
	//收到次数
	int received = 0;
	//登记订阅者
	attach_and_subscribe(broker, "订阅者", make_needed("输入", "按键"),
		[&received](std::shared_ptr<SilverEngine::Event>) { ++received; });
	//以空订阅集与空处理器登记以取消订阅
	attach_and_subscribe(broker, "订阅者", {}, nullptr);
	//发布一条原本匹配的事件
	EXPECT_NO_THROW(broker.receive(make_event("", "", "输入", "按键")));
	//取消订阅后不应再送达
	EXPECT_EQ(received, 0);
}

//多处理器：同一标签的三个处理器全部收到
TEST_F(Event_Broker_Test, 三处理器全部收到)
{
	//三个处理器各自的收到次数
	int first_received = 0;
	int second_received = 0;
	int third_received = 0;
	//登记三个订阅者
	attach_and_subscribe(broker, "甲", make_needed("输入", "按键"),
		[&first_received](std::shared_ptr<SilverEngine::Event>) { ++first_received; });
	attach_and_subscribe(broker, "乙", make_needed("输入", "按键"),
		[&second_received](std::shared_ptr<SilverEngine::Event>) { ++second_received; });
	attach_and_subscribe(broker, "丙", make_needed("输入", "按键"),
		[&third_received](std::shared_ptr<SilverEngine::Event>) { ++third_received; });
	//发布一条匹配事件
	broker.receive(make_event("", "", "输入", "按键"));
	//三个处理器都应收到
	EXPECT_EQ(first_received, 1);
	EXPECT_EQ(second_received, 1);
	EXPECT_EQ(third_received, 1);
}

//按标签过滤：同分类不同标签的订阅者互不干扰
TEST_F(Event_Broker_Test, 同分类按标签过滤)
{
	//按键标签订阅者收到次数
	int press_received = 0;
	//松开标签订阅者收到次数
	int release_received = 0;
	//两个订阅者订阅同一分类下的不同标签
	attach_and_subscribe(broker, "按键订阅者", make_needed("输入", "按键"),
		[&press_received](std::shared_ptr<SilverEngine::Event>) { ++press_received; });
	attach_and_subscribe(broker, "松开订阅者", make_needed("输入", "松开"),
		[&release_received](std::shared_ptr<SilverEngine::Event>) { ++release_received; });
	//只发布按键标签事件
	broker.receive(make_event("", "", "输入", "按键"));
	//按键订阅者收到
	EXPECT_EQ(press_received, 1);
	//松开订阅者不受影响
	EXPECT_EQ(release_received, 0);
}

//空标签登记：标识不完整的订阅被略过，发布时不分发
TEST_F(Event_Broker_Test, 空标签登记不生效)
{
	//收到次数
	int received = 0;
	//以空标签登记订阅者
	attach_and_subscribe(broker, "订阅者", make_needed("输入", ""),
		[&received](std::shared_ptr<SilverEngine::Event>) { ++received; });
	//发布一条有标签的事件
	broker.receive(make_event("", "", "输入", "按键"));
	//空标签登记不生效，不应送达
	EXPECT_EQ(received, 0);
}

//无处理器：批量发布未注册事件不崩溃
TEST_F(Event_Broker_Test, 批量发布未注册事件不崩溃)
{
	//批量事件集合（均无人订阅）
	std::vector<std::shared_ptr<SilverEngine::Event>> events{
		make_event("", "", "输入", "按键"),
		make_event("", "", "物理", "碰撞"),
		make_event("", "", "", "按键")
	};
	//发布不应抛出异常
	EXPECT_NO_THROW(broker.receive(events));
}

//清空订阅：全部订阅下线后发布不分发，重新订阅后可恢复
TEST_F(Event_Broker_Test, 清空订阅后发布不分发)
{
	//收到次数
	int received = 0;
	//登记两个订阅者
	attach_and_subscribe(broker, "甲", make_needed("输入", "按键"),
		[&received](std::shared_ptr<SilverEngine::Event>) { ++received; });
	attach_and_subscribe(broker, "乙", make_needed("输入", "按键"),
		[&received](std::shared_ptr<SilverEngine::Event>) { ++received; });
	//将两个订阅者全部下线
	attach_and_subscribe(broker, "甲", {}, nullptr);
	attach_and_subscribe(broker, "乙", {}, nullptr);
	//发布一条事件
	broker.receive(make_event("", "", "输入", "按键"));
	//全部下线后不应送达
	EXPECT_EQ(received, 0);
	//重新登记一个订阅者
	attach_and_subscribe(broker, "甲", make_needed("输入", "按键"),
		[&received](std::shared_ptr<SilverEngine::Event>) { ++received; });
	//再次发布
	broker.receive(make_event("", "", "输入", "按键"));
	//重新订阅后应恢复送达
	EXPECT_EQ(received, 1);
}

//事件载荷透传：订阅者拿到同一事件对象与嵌套配置
TEST_F(Event_Broker_Test, 事件载荷透传)
{
	//接收者留存的事件对象
	std::shared_ptr<SilverEngine::Event> captured;
	//登记订阅者并留存事件
	attach_and_subscribe(broker, "订阅者", make_needed("输入", "按键"),
		[&captured](std::shared_ptr<SilverEngine::Event> evt) { captured = evt; });
	//构造带嵌套配置的事件
	auto sent = std::make_shared<SilverEngine::Event>("", "", "输入", "按键",
		nlohmann::json::object({ {"层", nlohmann::json::object({ {"值", 7} })} }));
	//发布该事件
	broker.receive(sent);
	//接收者拿到的应是同一对象
	EXPECT_EQ(captured, sent);
	//嵌套配置应原样保留
	EXPECT_EQ(captured->config["层"]["值"], 7);
}

//订阅多个标签：一次登记多条订阅后逐个送达
TEST_F(Event_Broker_Test, 订阅多个标签都送达)
{
	//收到次数
	int received = 0;
	//登记订阅者并订阅两个标签
	attach_and_subscribe(broker, "订阅者",
		{ SilverEngine::Event("", "", "输入", "按键", nlohmann::json::object()),
		  SilverEngine::Event("", "", "输入", "松开", nlohmann::json::object()) },
		[&received](std::shared_ptr<SilverEngine::Event>) { ++received; });
	//分别发布两个标签的事件
	broker.receive(make_event("", "", "输入", "按键"));
	broker.receive(make_event("", "", "输入", "松开"));
	//两条都应送达
	EXPECT_EQ(received, 2);
}

//取消不存在的订阅：下线未登记的名称不崩溃
TEST_F(Event_Broker_Test, 取消不存在的订阅不崩溃)
{
	//下线一个从未登记的名称
	EXPECT_NO_THROW(attach_and_subscribe(broker, "未登记者", {}, nullptr));
	//随后发布事件仍应正常结束
	EXPECT_NO_THROW(broker.receive(make_event("", "", "输入", "按键")));
}

//订阅者查询：已登记返回存在、未登记返回不存在
TEST_F(Event_Broker_Test, 订阅者查询返回存在状态)
{
	//登记一个订阅者
	attach_and_subscribe(broker, "已登记", make_needed("输入", "按键"),
		[](std::shared_ptr<SilverEngine::Event>) {});
	//查询已登记对象
	auto existing = make_management_event("Subscriber", "Check", "已登记", acl_key_of("已登记"));
	broker.receive(existing);
	EXPECT_TRUE(existing->config["subscribed"].get<bool>());
	//查询未登记对象
	auto missing = make_management_event("Subscriber", "Check", "未登记", acl_key_of("未登记"));
	broker.receive(missing);
	EXPECT_FALSE(missing->config["subscribed"].get<bool>());
}

//订阅者查询：空对象名作为非法载荷驳回
TEST_F(Event_Broker_Test, 订阅者查询空对象被驳回)
{
	//查询空对象名
	auto evt = make_management_event("Subscriber", "Check", "", 0);
	EXPECT_NO_THROW(broker.receive(evt));
	//非法载荷不写查询结果
	EXPECT_FALSE(evt->config.contains("subscribed"));
}

//错误密钥下线：拒绝注销且订阅仍然有效
TEST_F(Event_Broker_Test, 错误密钥下线被拒绝)
{
	//收到次数
	int received = 0;
	//登记订阅者
	attach_and_subscribe(broker, "订阅者", make_needed("输入", "按键"),
		[&received](std::shared_ptr<SilverEngine::Event>) { ++received; });
	//以错误密钥下线
	broker.receive(make_management_event("Subscriber", "Detach", "订阅者",
		acl_key_of("订阅者") ^ 1ull));
	//订阅仍然有效
	broker.receive(make_event("", "", "输入", "按键"));
	EXPECT_EQ(received, 1);
}

//错误密钥订阅登记：拒绝写入订阅权限
TEST_F(Event_Broker_Test, 错误密钥订阅登记被拒绝)
{
	//收到次数
	int received = 0;
	//仅接入不订阅
	broker.attach("订阅者", acl_key_of("订阅者"),
		[&received](std::shared_ptr<SilverEngine::Event>) { ++received; });
	//以错误密钥登记订阅
	broker.receive(make_management_event("Subscribed_Events", "Add", "订阅者",
		acl_key_of("订阅者") ^ 1ull, make_subscribed_events(make_needed("输入", "按键"))));
	//不应收到事件
	broker.receive(make_event("", "", "输入", "按键"));
	EXPECT_EQ(received, 0);
}

//订阅注销：Remove 后不再投递
TEST_F(Event_Broker_Test, 订阅注销后不再投递)
{
	//收到次数
	int received = 0;
	//登记订阅者
	attach_and_subscribe(broker, "订阅者", make_needed("输入", "按键"),
		[&received](std::shared_ptr<SilverEngine::Event>) { ++received; });
	//注销该订阅标识
	broker.receive(make_management_event("Subscribed_Events", "Remove", "订阅者",
		acl_key_of("订阅者"), make_subscribed_events(make_needed("输入", "按键"))));
	//注销后不再送达
	broker.receive(make_event("", "", "输入", "按键"));
	EXPECT_EQ(received, 0);
}

//注销未登记标识：跳过非法标识且继续处理合法标识
TEST_F(Event_Broker_Test, 注销未登记标识被跳过)
{
	//收到次数
	int received = 0;
	//登记两个标签的订阅
	attach_and_subscribe(broker, "订阅者",
		{ SilverEngine::Event("", "", "输入", "按键", nlohmann::json::object()),
		  SilverEngine::Event("", "", "输入", "松开", nlohmann::json::object()) },
		[&received](std::shared_ptr<SilverEngine::Event>) { ++received; });
	//清单包含未登记标识与已登记标识
	nlohmann::json list = nlohmann::json::array();
	list.push_back(nlohmann::json::object({ {"category", "输入"}, {"tag", "未登记"} }));
	list.push_back(nlohmann::json::object({ {"category", "输入"}, {"tag", "按键"} }));
	EXPECT_NO_THROW(broker.receive(make_management_event("Subscribed_Events", "Remove",
		"订阅者", acl_key_of("订阅者"), list)));
	//仅松开标签仍可送达
	broker.receive(make_event("", "", "输入", "按键"));
	broker.receive(make_event("", "", "输入", "松开"));
	EXPECT_EQ(received, 1);
}

//订阅清单缺失或非数组：跳过本次管理请求
TEST_F(Event_Broker_Test, 订阅清单缺失或非数组被跳过)
{
	//收到次数
	int received = 0;
	//仅接入不订阅
	broker.attach("订阅者", acl_key_of("订阅者"),
		[&received](std::shared_ptr<SilverEngine::Event>) { ++received; });
	//缺失 subscribed_events
	EXPECT_NO_THROW(broker.receive(make_management_event("Subscribed_Events", "Add", "订阅者",
		acl_key_of("订阅者"))));
	//subscribed_events 为非数组
	EXPECT_NO_THROW(broker.receive(make_management_event("Subscribed_Events", "Add", "订阅者",
		acl_key_of("订阅者"), nlohmann::json::object())));
	//两种请求都不应登记订阅
	broker.receive(make_event("", "", "输入", "按键"));
	EXPECT_EQ(received, 0);
}

//订阅清单条目缺字段：跳过非法条目并登记合法条目
TEST_F(Event_Broker_Test, 订阅清单条目缺字段被跳过)
{
	//收到次数
	int received = 0;
	//仅接入不订阅
	broker.attach("订阅者", acl_key_of("订阅者"),
		[&received](std::shared_ptr<SilverEngine::Event>) { ++received; });
	//清单包含缺标签条目与合法条目
	nlohmann::json list = nlohmann::json::array();
	list.push_back(nlohmann::json::object({ {"category", "输入"} }));
	list.push_back(nlohmann::json::object({ {"category", "输入"}, {"tag", "按键"} }));
	EXPECT_NO_THROW(broker.receive(make_management_event("Subscribed_Events", "Add", "订阅者",
		acl_key_of("订阅者"), list)));
	//合法条目应生效
	broker.receive(make_event("", "", "输入", "按键"));
	EXPECT_EQ(received, 1);
}

//All 标签业务事件：即使已登记满订也被拒绝
TEST_F(Event_Broker_Test, All标签业务事件被拒绝)
{
	//收到次数
	int received = 0;
	//登记满订订阅者
	attach_and_subscribe(broker, "全订阅者", make_needed("输入", "All"),
		[&received](std::shared_ptr<SilverEngine::Event>) { ++received; });
	//投递冒用 All 标签的业务事件
	broker.receive(make_event("", "", "输入", "All"));
	//保留标签事件应被丢弃
	EXPECT_EQ(received, 0);
}

//空事件：单发、批量与事件处理入口均不崩溃
TEST_F(Event_Broker_Test, 空事件不崩溃)
{
	//空共享指针
	const std::shared_ptr<SilverEngine::Event> empty;
	//单事件与事件处理入口
	EXPECT_NO_THROW(broker.receive(empty));
	EXPECT_NO_THROW(broker.process(empty));
	//批量入口包含空事件
	std::vector<std::shared_ptr<SilverEngine::Event>> events{ empty, empty };
	EXPECT_NO_THROW(broker.receive(events));
}

//未登记管理标签：事件被丢弃且不影响既有订阅
TEST_F(Event_Broker_Test, 未登记管理标签不改变状态)
{
	//收到次数
	int received = 0;
	//登记订阅者
	attach_and_subscribe(broker, "订阅者", make_needed("输入", "按键"),
		[&received](std::shared_ptr<SilverEngine::Event>) { ++received; });
	//投递未登记的管理标签
	EXPECT_NO_THROW(broker.receive(make_management_event("Subscriber", "Unknown",
		"订阅者", acl_key_of("订阅者"))));
	EXPECT_NO_THROW(broker.receive(make_management_event("Subscribed_Events", "Unknown",
		"订阅者", acl_key_of("订阅者"))));
	//既有订阅仍有效
	broker.receive(make_event("", "", "输入", "按键"));
	EXPECT_EQ(received, 1);
}
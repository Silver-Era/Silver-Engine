//事件结构体测试：覆盖路径/标识/配置包构造、相等语义与哈希特化（含"发起者不参与等值"约定）
#include <gtest/gtest.h>

//获取事件结构体
#include "Engine/EngineFoundation/src/event/Event/事件.h"

namespace
{
	//构造测试事件
	SilverEngine::Event make_event(uint64_t sender, uint64_t receiver,
		const std::string& category, const std::string& tag, const nlohmann::json& config = nlohmann::json::object())
	{
		//构造事件路径
		const SilverEngine::Event_Path path(sender, receiver);
		//按全量构造生成事件
		return SilverEngine::Event(path, SilverEngine::Event_Identity(category, tag), config);
	}
}

//事件测试夹具
class Event_Test : public ::testing::Test
{
};

//默认构造：路径未指定、标识为空、配置包为 null
TEST_F(Event_Test, 默认构造各字段为空)
{
	//默认构造的事件
	SilverEngine::Event evt;
	//发起者未指定
	EXPECT_FALSE(evt.path.sender.has_value());
	//接收者未指定
	EXPECT_FALSE(evt.path.receiver.has_value());
	//分类为空
	EXPECT_TRUE(evt.identity.category.empty());
	//标签为空
	EXPECT_TRUE(evt.identity.tag.empty());
	//配置包为 null
	EXPECT_TRUE(evt.config.is_null());
}

//全量构造：路径、标识与配置包逐项写入
TEST_F(Event_Test, 全量构造逐项写入)
{
	//带配置包的事件
	const SilverEngine::Event evt = make_event(11, 22, "输入", "按键",
		nlohmann::json::object({ {"键码", 65} }));
	//发起者被写入
	EXPECT_EQ(evt.path.sender.value(), 11u);
	//接收者被写入
	EXPECT_EQ(evt.path.receiver.value(), 22u);
	//分类被写入
	EXPECT_EQ(evt.identity.category, "输入");
	//标签被写入
	EXPECT_EQ(evt.identity.tag, "按键");
	//配置包内容被写入
	EXPECT_EQ(evt.config["键码"], 65);
}

//相等比较：标识、接收者与配置一致即相等
TEST_F(Event_Test, 关键字段一致即相等)
{
	//两份同内容事件
	const SilverEngine::Event first = make_event(11, 22, "输入", "按键");
	const SilverEngine::Event second = make_event(11, 22, "输入", "按键");
	//应判定相等
	EXPECT_TRUE(first == second);
}

//相等比较：发起者不参与比较
TEST_F(Event_Test, 发起者不参与相等比较)
{
	//仅发起者不同
	const SilverEngine::Event first = make_event(11, 22, "输入", "按键");
	const SilverEngine::Event second = make_event(99, 22, "输入", "按键");
	//仍判定相等
	EXPECT_TRUE(first == second);
}

//相等比较：标识、接收者、配置任一不同即不相等
TEST_F(Event_Test, 任一关键字段不同即不相等)
{
	//基准事件
	const SilverEngine::Event base = make_event(11, 22, "输入", "按键");
	//分类不同
	EXPECT_FALSE(base == make_event(11, 22, "输出", "按键"));
	//标签不同
	EXPECT_FALSE(base == make_event(11, 22, "输入", "松开"));
	//接收者不同
	EXPECT_FALSE(base == make_event(11, 33, "输入", "按键"));
	//配置包不同
	EXPECT_FALSE(base == make_event(11, 22, "输入", "按键",
		nlohmann::json::object({ {"键码", 66} })));
}

//哈希一致：相等事件哈希值相同
TEST_F(Event_Test, 相等事件哈希一致)
{
	//两份同内容事件
	const SilverEngine::Event first = make_event(11, 22, "输入", "按键",
		nlohmann::json::object({ {"键码", 65} }));
	const SilverEngine::Event second = make_event(11, 22, "输入", "按键",
		nlohmann::json::object({ {"键码", 65} }));
	//哈希值应一致
	EXPECT_EQ(std::hash<SilverEngine::Event>{}(first), std::hash<SilverEngine::Event>{}(second));
}

//哈希特化：哈希同样忽略发起者（与相等口径一致）
TEST_F(Event_Test, 哈希忽略发起者)
{
	//仅发起者不同
	const SilverEngine::Event first = make_event(11, 22, "输入", "按键");
	const SilverEngine::Event second = make_event(99, 22, "输入", "按键");
	//哈希值应一致
	EXPECT_EQ(std::hash<SilverEngine::Event>{}(first), std::hash<SilverEngine::Event>{}(second));
}

//哈希容器：相等事件在无序集合中只保留一份
TEST_F(Event_Test, 无序集合去重)
{
	//以事件为键的无序集合
	std::unordered_set<SilverEngine::Event> event_set;
	//插入两份同内容事件
	event_set.insert(make_event(11, 22, "输入", "按键"));
	event_set.insert(make_event(11, 22, "输入", "按键"));
	//集合规模应为一
	EXPECT_EQ(event_set.size(), 1u);
}

//哈希容器：不同标签互不覆盖
TEST_F(Event_Test, 无序集合区分标签)
{
	//以事件为键的无序集合
	std::unordered_set<SilverEngine::Event> event_set;
	//插入两份标签不同的事件
	event_set.insert(make_event(11, 22, "输入", "按键"));
	event_set.insert(make_event(11, 22, "输入", "松开"));
	//集合规模应为二
	EXPECT_EQ(event_set.size(), 2u);
}

//事件路径：相等与哈希按两端密钥计算
TEST_F(Event_Test, 事件路径相等与哈希)
{
	//同内容路径
	const SilverEngine::Event_Path first(11, 22);
	const SilverEngine::Event_Path second(11, 22);
	//接收者不同的路径
	const SilverEngine::Event_Path other(11, 33);
	//未指定接收者的单参路径
	const SilverEngine::Event_Path sender_only(11);
	//同内容应相等
	EXPECT_TRUE(first == second);
	//接收者不同应不相等
	EXPECT_FALSE(first == other);
	//单参与双参不相等
	EXPECT_FALSE(first == sender_only);
	//相等路径哈希一致
	EXPECT_EQ(std::hash<SilverEngine::Event_Path>{}(first), std::hash<SilverEngine::Event_Path>{}(second));
}

//未指定接收者的事件：接收者与指定值的事件不相等
TEST_F(Event_Test, 未指定接收者与指定接收者不相等)
{
	//未指定接收者
	const SilverEngine::Event broadcast(SilverEngine::Event_Path(11),
		SilverEngine::Event_Identity("输入", "按键"));
	//指定接收者
	const SilverEngine::Event unicast(SilverEngine::Event_Path(11, 22),
		SilverEngine::Event_Identity("输入", "按键"));
	//两者不相等
	EXPECT_FALSE(broadcast == unicast);
}

//配置包可承载嵌套结构：多层内容原样保留
TEST_F(Event_Test, 配置包支持嵌套结构)
{
	//含嵌套数组与对象的配置包
	nlohmann::json config = nlohmann::json::object();
	config["位置"] = nlohmann::json::object({ {"x", 1.5}, {"y", -2.5} });
	config["路径"] = std::vector<std::string>{ "起点", "终点" };
	//构造携带该配置包的事件
	const SilverEngine::Event evt = make_event(11, 22, "移动", "寻路", config);
	//嵌套数值应保留
	EXPECT_DOUBLE_EQ(evt.config["位置"]["x"].get<double>(), 1.5);
	//嵌套数组应保留
	EXPECT_EQ(evt.config["路径"].size(), 2u);
	//中文内容应保留
	EXPECT_EQ(evt.config["路径"][1].get<std::string>(), "终点");
}

//拷贝构造：拷贝件与原件各字段一致，且载荷改写互不影响
TEST_F(Event_Test, 拷贝构造后字段一致且载荷独立)
{
	//原始事件
	SilverEngine::Event origin = make_event(11, 22, "输入", "按键",
		nlohmann::json::object({ {"键码", 65} }));
	//拷贝构造副本
	SilverEngine::Event copy = origin;
	//路径一致
	EXPECT_TRUE(copy.path == origin.path);
	//标识一致
	EXPECT_TRUE(copy.identity == origin.identity);
	//配置包一致
	EXPECT_EQ(copy.config, origin.config);
	//改写原件配置包
	origin.config["键码"] = 99;
	//副本应保持原值
	EXPECT_EQ(copy.config["键码"], 65);
}

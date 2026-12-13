//配置加载器测试：覆盖可信根目录的建立、卸载、增量重建与只读缓存加载链路
#include <gtest/gtest.h>

//获取配置加载器
#include "Engine/EngineFoundation/src/loader/config/Config_Loader/配置加载器.h"
//获取事件中转器
#include "Engine/EngineFoundation/src/event/Event_Broker/事件中转器.h"
//获取路径字符串转换工具
#include "Engine/EngineFoundation/src/detail/methods/路径字符串转换.h"
//获取可执行文件目录（测试根目录基址）
#include "Engine/EngineFoundation/src/detail/methods/文件路径获取.h"

//配置加载器测试夹具
class Config_Loader_Test : public ::testing::Test
{
protected:
	//被测对象名
	static constexpr const char* object_name = "测试对象";
	//订阅对象权限密钥（订阅对象并非真实终端，此处取固定值）
	static constexpr uint64_t object_key = 1;

	//事件中转器
	SilverEngine::Event_Broker broker{};
	//被测配置加载器
	SilverEngine::Config_Loader loader{};
	//投递到的配置事件
	std::vector<std::shared_ptr<SilverEngine::Event>> delivered{};

	//条目事件类别（缺省回落 Config；置空表示条目不写该字段）
	std::string entry_category = "Config";
	//条目事件标签（缺省回落 Load；置空表示条目不写该字段）
	std::string entry_tag = "Load";
	//订阅者订阅的事件类别（缺省为 Config/Load）
	std::string subscribe_category = "Config";
	//订阅者订阅的事件标签（缺省为 Config/Load）
	std::string subscribe_tag = "Load";

	//本次用例根目录名
	std::string root_name{};
	//可信根索引目录文本
	std::string root_route{};
	//可信根配置目录文本
	std::string root_config{};
	//对象索引目录文本
	std::string object_route{};
	//对象配置目录文本
	std::string object_config{};
	//对象配置文件路径文本
	std::string config_path{};

	//测试收尾
	void TearDown(void) override
	{
		//清除本次用例产生的测试根目录
		if (!root_name.empty())
			std::filesystem::remove_all(SilverEngine::detail::exe_dir_get() /
				SilverEngine::detail::string_to_path(root_name));
	}

	//绝对路径获取
	static std::filesystem::path absolute_get(const std::string& text)
	{
		//以可执行文件目录为基准拼接
		return SilverEngine::detail::exe_dir_get() / SilverEngine::detail::string_to_path(text);
	}

	//可信根目录准备（nest 为真时把对象目录下探一层，用于区分可信根目录与对象自身目录）
	void root_make(const std::string& name, bool nest)
	{
		//记录本次根目录名
		root_name = name;
		//构造各级目录文本
		root_route = name + "/索引";
		root_config = name + "/配置";
		object_route = nest ? root_route + "/对象甲" : root_route;
		object_config = nest ? root_config + "/对象甲" : root_config;
		config_path = object_config + "/配置.json";

		//建立对象索引目录与对象配置目录
		std::filesystem::create_directories(absolute_get(object_route));
		std::filesystem::create_directories(absolute_get(object_config));

		//写入初态路由文件（仅含路由条目、无任何脏标记）
		route_file_reset();

		//组装配置文件内容
		nlohmann::json config_file;
		config_file["键"] = "值";
		//写入配置文件
		std::ofstream config_stream(absolute_get(config_path));
		config_stream << config_file.dump(4);
		config_stream.close();
	}

	//路由文件重置（覆盖写回「仅含路由条目、无任何脏标记」的初态）
	//被 root_make 用于建立初态；也被需要「让后续扫描再次投递」的用例用于清除脏标记
	void route_file_reset(void)
	{
		//组装初态路由文件内容（顶层无脏标记、条目无脏标记）
		nlohmann::json route_file;
		route_file["config_routes"] = nlohmann::json::array();
		nlohmann::json entry;
		entry["object"] = object_name;
		entry["config_path"] = config_path;
		//若条目事件类别非空则写入条目（置空即不写入，用于构造缺事件标识的条目）
		if (!entry_category.empty())
			entry["event_category"] = entry_category;
		//若条目事件标签非空则写入条目（置空即不写入，用于构造缺事件标识的条目）
		if (!entry_tag.empty())
			entry["event_tag"] = entry_tag;
		route_file["config_routes"].push_back(entry);

		//覆盖写回路由文件
		std::ofstream route_stream(absolute_get(object_route + "/路由.json"));
		route_stream << route_file.dump(4);
		route_stream.close();
	}

	//终端接入中转站
	void loader_attach(void)
	{
		//绑定中转站接入端口
		loader.event_terminal->bind(SilverEngine::Port_ID::Broker_Attacher,
			[this](std::shared_ptr<SilverEngine::Event> info,
				std::function<void(std::shared_ptr<SilverEngine::Event>)> entry)
				-> std::shared_ptr<SilverEngine::Event>
			{ return broker.attach(info, entry); });
		//绑定单事件发送端口
		loader.event_terminal->bind(SilverEngine::Port_ID::Evt_Sender,
			[this](std::shared_ptr<SilverEngine::Event> evt)
			{ broker.receive(evt); });
		//绑定多事件发送端口
		loader.event_terminal->bind(SilverEngine::Port_ID::Evts_Sender,
			[this](std::vector<std::shared_ptr<SilverEngine::Event>> events)
			{ broker.receive(events); });
		//接入中转站
		loader.attach();
	}

	//订阅对象接入（接收配置投递）
	void object_attach(void)
	{
		//构造订阅对象接入信息
		std::shared_ptr<SilverEngine::Event> info = std::make_shared<SilverEngine::Event>();
		info->config["user_key"] = object_key;
		info->config["terminal_key"] = object_key + 1;
		//接入中转站并留存接收器
		std::shared_ptr<SilverEngine::Event> response = broker.attach(info,
			[this](std::shared_ptr<SilverEngine::Event> evt) { delivered.push_back(evt); });
		ASSERT_NE(response, nullptr);
		//读取分配的用户身份密钥与中转站密钥
		const uint64_t user_key = response->config["user_key"].get<uint64_t>();
		const uint64_t broker_key = response->config["broker_key"].get<uint64_t>();

		//构造订阅事件清单
		nlohmann::json subscribed_events = nlohmann::json::array();
		//单条订阅事件标识
		nlohmann::json subscribed_event = nlohmann::json::object();
		subscribed_event["category"] = subscribe_category;
		subscribed_event["tag"] = subscribe_tag;
		subscribed_events.push_back(subscribed_event);

		//构造订阅登记事件（定向中转站）
		std::shared_ptr<SilverEngine::Event> evt = std::make_shared<SilverEngine::Event>(
			SilverEngine::Event_Identity("Subscribed_Events", "Add"));
		evt->path.receiver = broker_key;
		evt->path.sender = user_key;
		evt->config["user_key"] = user_key;
		evt->config["terminal_key"] = object_key + 1;
		evt->config["subscribed_events"] = subscribed_events;
		//送交中转站（由中转站自身登记该订阅清单）
		broker.receive(evt);
		//剔除订阅应答，只保留后续投递的配置事件
		delivered.clear();
	}

	//事件发送（组播；配置加载器已订阅对应类别）
	void event_send(const std::string& category, const std::string& tag,
		const nlohmann::json& config)
	{
		//构造事件
		auto evt = loader.event_terminal.build(SilverEngine::Event_Identity(category, tag));
		//填充载荷
		evt->config = config;
		//送交中转站
		broker.receive(evt);
	}

	//可信根目录载荷
	static nlohmann::json root_payload(const std::string& route, const std::string& config)
	{
		//组装载荷
		nlohmann::json payload;
		payload["route"] = route;
		payload["config"] = config;
		return payload;
	}

	//对象配置加载载荷
	nlohmann::json object_payload(void) const
	{
		//组装载荷（显式指定该对象的配置文件）
		nlohmann::json payload;
		payload["object"] = object_name;
		payload["files"] = nlohmann::json::array();
		payload["files"].push_back(config_path);
		return payload;
	}

	//路由加载载荷
	static nlohmann::json route_payload(const std::string& route, const std::string& config)
	{
		//组装载荷
		nlohmann::json payload;
		payload["object"] = object_name;
		payload["route"] = route;
		payload["config"] = config;
		return payload;
	}
};

//可信根加载：建立缓存后对象配置可被加载
TEST_F(Config_Loader_Test, 可信根添加后配置可加载)
{
	//准备测试目录
	root_make("可信根测试_添加", false);
	//接入终端与订阅对象
	loader_attach();
	object_attach();

	//加载可信根目录
	event_send("Believed_Root", "Load", root_payload(root_route, root_config));
	//请求对象配置加载
	event_send("Config_File", "Load", object_payload());

	//应投递一次配置
	ASSERT_EQ(delivered.size(), 1u);
	//投递内容应为配置文件正文
	EXPECT_EQ(delivered[0]->config["键"].get<std::string>(), "值");
}

//可信根重复加载：已登记的可信根目录被跳过
TEST_F(Config_Loader_Test, 重复添加可信根被跳过)
{
	//准备测试目录
	root_make("可信根测试_重复添加", false);
	//接入终端与订阅对象
	loader_attach();
	object_attach();

	//加载可信根目录
	event_send("Believed_Root", "Load", root_payload(root_route, root_config));
	//请求对象配置加载
	event_send("Config_File", "Load", object_payload());
	ASSERT_EQ(delivered.size(), 1u);

	//再次加载同一可信根目录（应被跳过，缓存条目脏标记不被重置）
	event_send("Believed_Root", "Load", root_payload(root_route, root_config));
	//再次请求对象配置加载
	event_send("Config_File", "Load", object_payload());

	//脏标记仍在，不应再次投递
	EXPECT_EQ(delivered.size(), 1u);
}

//可信根增量重建：卸载后重新加载会重新登记并重扫重建缓存
TEST_F(Config_Loader_Test, 可信根增量重建恢复缓存)
{
	//准备下探一层的测试目录
	root_make("可信根测试_重建", true);
	//接入终端与订阅对象
	loader_attach();
	object_attach();

	//加载可信根目录（登记并建立缓存；加载本身即时投递一次）
	event_send("Believed_Root", "Load", root_payload(root_route, root_config));
	ASSERT_EQ(delivered.size(), 1u);
	//卸载可信根目录（清除该根下的对象缓存并取消登记）
	event_send("Believed_Root", "Unload", root_payload(root_route, root_config));

	//重置路由文件脏标记：使重建扫描不会被文件头脏标记跳过
	route_file_reset();
	//增量重建可信根目录（已随卸载取消登记 ⇒ 重新登记并重扫建立缓存，再次投递）
	event_send("Believed_Root", "Load", root_payload(root_route, root_config));
	ASSERT_EQ(delivered.size(), 2u);

	//请求对象配置加载：缓存条目已带本轮脏标记 ⇒ 不再重复投递
	event_send("Config_File", "Load", object_payload());
	ASSERT_EQ(delivered.size(), 2u);
	EXPECT_EQ(delivered.back()->config["键"].get<std::string>(), "值");
}

//可信根载荷缺失：事件被驳回
TEST_F(Config_Loader_Test, 可信根载荷缺失被驳回)
{
	//接入终端与订阅对象（不准备任何测试目录）
	loader_attach();
	object_attach();

	//构造缺少配置目录字段的载荷
	nlohmann::json payload;
	payload["route"] = "可信根测试_载荷";
	//发送载荷不完整的添加事件
	event_send("Believed_Root", "Add", payload);
	//请求对象配置加载
	event_send("Config_File", "Load", object_payload());

	//事件被驳回，缓存未建立，不应投递
	EXPECT_EQ(delivered.size(), 0u);
}

//路由加载：仅对象自身目录对命中缓存
TEST_F(Config_Loader_Test, 路由加载仅认对象自身目录对)
{
	//准备下探一层的测试目录
	root_make("可信根测试_目录对", true);
	//接入终端与订阅对象
	loader_attach();
	object_attach();

	//加载可信根目录（本语义下「加载」会登记并建立缓存，且即时投递一次）
	event_send("Believed_Root", "Load", root_payload(root_route, root_config));

	//以可信根目录对请求路由加载（非对象自身目录对，应被驳回：投递数不增加）
	const size_t baseline_count = delivered.size();
	event_send("Route", "Load", route_payload(root_route, root_config));
	EXPECT_EQ(delivered.size(), baseline_count);

	//重置路由文件脏标记：使对象自身目录对的加载能真正再次投递（否则会被文件头脏标记跳过）
	route_file_reset();
	//以对象自身目录对请求路由加载（应命中缓存并投递）
	event_send("Route", "Load", route_payload(object_route, object_config));
	ASSERT_EQ(delivered.size(), baseline_count + 1);
	EXPECT_EQ(delivered.back()->config["键"].get<std::string>(), "值");
}

//条目自定义事件名：投递事件按条目 event_category/event_tag 发送
TEST_F(Config_Loader_Test, 条目自定义事件名生效)
{
	//配置条目自定义事件名与对应订阅者
	entry_category = "Property";
	entry_tag = "Push";
	subscribe_category = "Property";
	subscribe_tag = "Push";
	//准备测试目录
	root_make("配置事件名测试_自定义", false);
	//接入终端与订阅对象
	loader_attach();
	object_attach();

	//加载可信根目录（应即时按自定义事件名投递一次）
	event_send("Believed_Root", "Load", root_payload(root_route, root_config));

	//应投递一次，且事件名与条目一致
	ASSERT_EQ(delivered.size(), 1u);
	EXPECT_EQ(delivered[0]->identity.category, "Property");
	EXPECT_EQ(delivered[0]->identity.tag, "Push");
}

//条目自定义事件名无订阅者：投递被中转站丢弃
TEST_F(Config_Loader_Test, 条目自定义事件名无订阅者被丢弃)
{
	//配置条目自定义事件名，但订阅者仍只订阅夹具缺省事件名（Config/Load）
	entry_category = "Property";
	entry_tag = "Push";
	//准备测试目录
	root_make("配置事件名测试_无订阅", false);
	//接入终端与订阅对象
	loader_attach();
	object_attach();

	//加载可信根目录（投递事件名为 Property/Push，无订阅者应答）
	event_send("Believed_Root", "Load", root_payload(root_route, root_config));

	//投递被丢弃，订阅者收不到事件
	EXPECT_EQ(delivered.size(), 0u);
}

//条目事件名缺省回落：未写 event_category/event_tag 时回落 Config/Load
TEST_F(Config_Loader_Test, 条目事件名缺省回落)
{
	//条目不写事件标识字段（置空即不写入）
	entry_category = "";
	entry_tag = "";
	//订阅者订阅缺省事件名
	subscribe_category = "Config";
	subscribe_tag = "Load";
	//准备测试目录
	root_make("配置事件名测试_回落", false);
	//接入终端与订阅对象
	loader_attach();
	object_attach();

	//加载可信根目录（应即时按缺省事件名投递一次）
	event_send("Believed_Root", "Load", root_payload(root_route, root_config));

	//应投递一次，且事件名为缺省值
	ASSERT_EQ(delivered.size(), 1u);
	EXPECT_EQ(delivered[0]->identity.category, "Config");
	EXPECT_EQ(delivered[0]->identity.tag, "Load");
}

//条目事件名独立回落：仅写 event_category 时 event_tag 回落 Load
TEST_F(Config_Loader_Test, 条目事件名独立回落)
{
	//条目仅写事件类别，事件标签留空
	entry_category = "Property";
	entry_tag = "";
	//订阅者订阅「自定义类别 + 缺省标签」
	subscribe_category = "Property";
	subscribe_tag = "Load";
	//准备测试目录
	root_make("配置事件名测试_独立回落", false);
	//接入终端与订阅对象
	loader_attach();
	object_attach();

	//加载可信根目录（事件标签应独立回落 Load）
	event_send("Believed_Root", "Load", root_payload(root_route, root_config));

	//应投递一次，且标签为缺省值
	ASSERT_EQ(delivered.size(), 1u);
	EXPECT_EQ(delivered[0]->identity.category, "Property");
	EXPECT_EQ(delivered[0]->identity.tag, "Load");
}

//条目事件标识命中预定义事件：条目被驳回而不投递
TEST_F(Config_Loader_Test, 条目使用预定义事件标识被驳回)
{
	//条目使用配置加载器的预定义事件标识
	entry_category = "Config_File";
	entry_tag = "Load";
	//订阅者订阅同一标识（若未被驳回则会收到事件，以此捕获回归）
	subscribe_category = "Config_File";
	subscribe_tag = "Load";
	//准备测试目录
	root_make("配置事件名测试_保留", false);
	//接入终端与订阅对象
	loader_attach();
	object_attach();

	//加载可信根目录（条目事件标识命中预定义事件，该条目被驳回）
	event_send("Believed_Root", "Load", root_payload(root_route, root_config));

	//条目被驳回，订阅者收不到事件
	EXPECT_EQ(delivered.size(), 0u);
}

//配置卸载：卸载指定文件后可经路由加载重建
TEST_F(Config_Loader_Test, 配置卸载后可重建)
{
	//准备测试目录
	root_make("配置卸载测试", false);
	//接入终端与订阅对象
	loader_attach();
	object_attach();

	//加载可信根目录（即时投递一次）
	event_send("Believed_Root", "Load", root_payload(root_route, root_config));
	ASSERT_EQ(delivered.size(), 1u);

	//卸载该对象的指定配置文件缓存（条目标记与文件头标记一并被抹除）
	event_send("Config_File", "Unload", object_payload());
	//再次请求对象配置加载：缓存已清且无文件清单可加载，不应投递
	event_send("Config_File", "Load", object_payload());
	EXPECT_EQ(delivered.size(), 1u);

	//以同一目录对请求路由加载（登记仍在、标记已抹除 ⇒ 重新扫描并投递）
	event_send("Route", "Load", route_payload(object_route, object_config));
	ASSERT_EQ(delivered.size(), 2u);
	EXPECT_EQ(delivered.back()->config["键"].get<std::string>(), "值");
}

//路由卸载：卸载该目录对后可经路由加载重建
TEST_F(Config_Loader_Test, 路由卸载后可重建)
{
	//准备测试目录
	root_make("路由卸载测试", false);
	//接入终端与订阅对象
	loader_attach();
	object_attach();

	//加载可信根目录（即时投递一次）
	event_send("Believed_Root", "Load", root_payload(root_route, root_config));
	ASSERT_EQ(delivered.size(), 1u);

	//卸载该目录对下该对象的缓存
	event_send("Route", "Unload", route_payload(object_route, object_config));
	//对象配置缓存已清，加载不再投递
	event_send("Config_File", "Load", object_payload());
	EXPECT_EQ(delivered.size(), 1u);

	//以同一目录对请求路由加载（重新扫描并投递）
	event_send("Route", "Load", route_payload(object_route, object_config));
	ASSERT_EQ(delivered.size(), 2u);
	EXPECT_EQ(delivered.back()->config["键"].get<std::string>(), "值");
}

//配置卸载空载荷：未给 files 时全量卸载该对象
TEST_F(Config_Loader_Test, 配置卸载空载荷全卸载)
{
	//准备测试目录
	root_make("配置全卸载测试", false);
	//接入终端与订阅对象
	loader_attach();
	object_attach();

	//加载可信根目录（即时投递一次）
	event_send("Believed_Root", "Load", root_payload(root_route, root_config));
	ASSERT_EQ(delivered.size(), 1u);

	//构造仅含对象字段的卸载载荷（无 files ⇒ 全量卸载）
	nlohmann::json payload;
	payload["object"] = object_name;
	event_send("Config_File", "Unload", payload);
	//对象配置缓存已清，加载不再投递
	event_send("Config_File", "Load", object_payload());
	EXPECT_EQ(delivered.size(), 1u);

	//以同一目录对请求路由加载（重新扫描并投递）
	event_send("Route", "Load", route_payload(object_route, object_config));
	ASSERT_EQ(delivered.size(), 2u);
}

//非法卸载目标：对象无缓存或目录对未登记时被驳回
TEST_F(Config_Loader_Test, 非法卸载目标被驳回)
{
	//准备测试目录
	root_make("非法卸载测试", false);
	//接入终端与订阅对象
	loader_attach();
	object_attach();

	//加载可信根目录（即时投递一次）
	event_send("Believed_Root", "Load", root_payload(root_route, root_config));
	ASSERT_EQ(delivered.size(), 1u);

	//卸载一个无配置记录的对象（应被驳回）
	nlohmann::json bad_payload;
	bad_payload["object"] = "不存在对象";
	event_send("Config_File", "Unload", bad_payload);
	//卸载一个未登记的目录对（应被驳回）
	event_send("Route", "Unload", route_payload(object_route + "/无此目录", object_config + "/无此目录"));
	//对象配置缓存未被清除，仍可命中脏标记而不重复投递
	event_send("Config_File", "Load", object_payload());

	//投递数保持不变
	EXPECT_EQ(delivered.size(), 1u);
}
//资产库测试：扫描登记、错误分类、路径索引、依赖闭包与拓扑序、配置应用、事件查询
#include "资产测试辅助.h"

//获取事件中转器（事件查询用例）
#include "Engine/EngineFoundation/src/event/Event_Broker/事件中转器.h"
//获取终端端口
#include "Engine/EngineFoundation/src/event/Event_Terminal/终端端口.h"

namespace
{
	//测试标识文本（32 位小写十六进制）
	constexpr const char* id_a = "00000000000000000000000000000001";
	constexpr const char* id_b = "00000000000000000000000000000002";
	constexpr const char* id_c = "00000000000000000000000000000003";
	constexpr const char* id_missing = "0000000000000000000000000000000f";

	//标识文本转标识
	SilverEngine::Asset_Id id_of(const char* text)
	{
		SilverEngine::Asset_Id id{};
		SilverEngine::asset_id_parse(text, id);
		return id;
	}

	//绑定终端到中转站（供事件用例接线）
	void broker_bind(SilverEngine::Event_Terminal& terminal, SilverEngine::Event_Broker& broker)
	{
		terminal->bind(SilverEngine::Port_ID::Broker_Attacher,
			[&broker](std::shared_ptr<SilverEngine::Event> info,
				std::function<void(std::shared_ptr<SilverEngine::Event>)> receiver)
			{
				return broker.attach(info, receiver);
			});
		terminal->bind(SilverEngine::Port_ID::Evt_Sender,
			[&broker](std::shared_ptr<SilverEngine::Event> evt) { broker.receive(evt); });
	}

	//订阅事件标识（定向中转站登记）
	void subscribe_identity(SilverEngine::Event_Terminal& terminal, uint64_t acl_key,
		const char* category, const char* tag)
	{
		//取中转站密钥
		const std::optional<uint64_t> broker_key = terminal.broker();
		if (!broker_key.has_value())
			return;
		//构造订阅登记事件
		SilverEngine::Event_Path path{};
		path.receiver = broker_key;
		const std::shared_ptr<SilverEngine::Event> add = terminal.build(path,
			SilverEngine::Event_Identity("Subscribed_Events", "Add"));
		if (!add)
			return;
		//订阅清单
		nlohmann::json item = nlohmann::json::object();
		item["category"] = category;
		item["tag"] = tag;
		add->config["subscribed_events"] = nlohmann::json::array({ item });
		terminal.send(add, acl_key);
	}
}

//扫描：正常资产登记、路径双索引（大小写与反斜杠归一化）
TEST(Asset_Library_Test, 扫描登记与路径双索引)
{
	//准备资产根
	asset_test::clean("库A");
	asset_test::write_text("库A/meshes/立方体.obj", "v 0 0 0\n");
	asset_test::write_meta("库A", "meshes/立方体.obj", id_a, "mesh");

	//扫描
	SilverEngine::Asset_Library library;
	SilverEngine::Asset_Scan_Report report;
	ASSERT_TRUE(library.scan(asset_test::root_text("库A"), report));
	EXPECT_EQ(report.assets, 1u);
	EXPECT_TRUE(report.errors.empty());

	//按标识取路径
	const SilverEngine::Asset_Id id = id_of(id_a);
	std::string path;
	ASSERT_TRUE(library.asset_path_get(id, path));
	EXPECT_EQ(path, "meshes/立方体.obj");

	//按路径取标识（大小写与反斜杠归一化）
	SilverEngine::Asset_Id back{};
	ASSERT_TRUE(library.asset_id_get("MESHES\\立方体.OBJ", back));
	EXPECT_EQ(back, id);
	EXPECT_EQ(library.asset_generation_get(id), 0u);
}

//扫描：缺 meta / meta 非法 / GUID 重复 / 悬空依赖 / 孤儿 meta 五类错误
TEST(Asset_Library_Test, 扫描错误分类)
{
	//准备资产根
	asset_test::clean("库B");
	//正常项（带悬空依赖）
	asset_test::write_text("库B/a.obj", "v 0 0 0\n");
	asset_test::write_meta("库B", "a.obj", id_a, "mesh", "[\"" + std::string(id_missing) + "\"]");
	//重复标识
	asset_test::write_text("库B/b.obj", "v 0 0 0\n");
	asset_test::write_meta("库B", "b.obj", id_a, "mesh");
	//缺少 meta
	asset_test::write_text("库B/c.obj", "v 0 0 0\n");
	//缺少 source（meta 非法）
	asset_test::write_text("库B/d.obj", "v 0 0 0\n");
	asset_test::write_text("库B/d.obj.meta", "{\"id\":\"" + std::string(id_b) + "\",\"type\":\"mesh\"}");
	//孤儿 meta
	asset_test::write_text("库B/孤儿.txt.meta",
		"{\"id\":\"" + std::string(id_c) + "\",\"type\":\"mesh\",\"source\":\"孤儿.txt\"}");

	//扫描
	SilverEngine::Asset_Library library;
	SilverEngine::Asset_Scan_Report report;
	ASSERT_TRUE(library.scan(asset_test::root_text("库B"), report));
	//仅 a 登记成功
	EXPECT_EQ(report.assets, 1u);
	//五类错误各一条
	EXPECT_EQ(report.errors.size(), 5u);
}

//依赖：反向依赖闭包与拓扑序（被依赖者在前）
TEST(Asset_Library_Test, 依赖闭包与拓扑序)
{
	//三个资产：c 依赖 b，b 依赖 a
	asset_test::clean("库C");
	asset_test::write_text("库C/a.obj", "v 0 0 0\n");
	asset_test::write_meta("库C", "a.obj", id_a, "mesh");
	asset_test::write_text("库C/b.obj", "v 0 0 0\n");
	asset_test::write_meta("库C", "b.obj", id_b, "mesh", "[\"" + std::string(id_a) + "\"]");
	asset_test::write_text("库C/c.obj", "v 0 0 0\n");
	asset_test::write_meta("库C", "c.obj", id_c, "mesh", "[\"" + std::string(id_b) + "\"]");

	//扫描
	SilverEngine::Asset_Library library;
	SilverEngine::Asset_Scan_Report report;
	ASSERT_TRUE(library.scan(asset_test::root_text("库C"), report));
	ASSERT_EQ(report.assets, 3u);

	//从 a 出发：闭包包含依赖方 b、c，顺序为 a → b → c
	const std::vector<SilverEngine::Asset_Id> order = library.asset_reload_order_build({ id_of(id_a) });
	ASSERT_EQ(order.size(), 3u);
	EXPECT_EQ(order[0], id_of(id_a));
	EXPECT_EQ(order[1], id_of(id_b));
	EXPECT_EQ(order[2], id_of(id_c));

	//反向依赖查询
	EXPECT_EQ(library.asset_dependent_list(id_of(id_a)).size(), 1u);
	EXPECT_EQ(library.asset_dependency_list(id_of(id_b)).size(), 1u);
}

//配置：应用根与导入选项、分级回退（仅导入 / 同时回退资产根）
TEST(Asset_Library_Test, 配置应用与分级回退)
{
	//资产库与调用方显式添加的根（不属于配置，回退时应保留）
	SilverEngine::Asset_Library library;
	ASSERT_TRUE(library.asset_root_add(asset_test::root_text("显式根")));

	//配置内容
	nlohmann::json config;
	config["roots"] = nlohmann::json::array({ "库D" });
	config["import"] = nlohmann::json::object({
		{"write_meta", false},
		{"texture_max_size", 512u}
		});
	//应用（相对基准目录）：显式根 ＋ 配置根
	ASSERT_TRUE(library.asset_config_apply(config, "out/资产测试"));
	ASSERT_EQ(library.asset_root_list().size(), 2u);
	//导入选项生效
	SilverEngine::Asset_Import_Defaults defaults = library.import_defaults_get();
	EXPECT_FALSE(defaults.write_meta);
	EXPECT_EQ(defaults.texture_max_size, 512u);

	//仅回退导入：导入选项回默认，配置根保留
	library.asset_config_reset(SilverEngine::Asset_Config_Reset_Scope::Import_Only);
	defaults = library.import_defaults_get();
	EXPECT_TRUE(defaults.write_meta);
	EXPECT_EQ(defaults.texture_max_size, 16384u);
	EXPECT_EQ(library.asset_root_list().size(), 2u);

	//重新应用后完整回退：只移除配置根，显式根保留
	ASSERT_TRUE(library.asset_config_apply(config, "out/资产测试"));
	library.asset_config_reset(SilverEngine::Asset_Config_Reset_Scope::Import_And_Roots);
	ASSERT_EQ(library.asset_root_list().size(), 1u);
	EXPECT_NE(library.asset_root_list()[0].find("显式根"), std::string::npos);

	//配置再次投递时替换旧配置根（不会累积）
	nlohmann::json another = config;
	another["roots"] = nlohmann::json::array({ "库F" });
	ASSERT_TRUE(library.asset_config_apply(another, "out/资产测试"));
	ASSERT_EQ(library.asset_root_list().size(), 2u);
}

//事件：配置投递与卸载的分级回退（事件路径与 API 路径等价）
TEST(Asset_Library_Test, 配置事件分级回退)
{
	//中转站与资产库接线
	SilverEngine::Event_Broker broker;
	SilverEngine::Asset_Library library;
	broker_bind(library.event_terminal, broker);
	ASSERT_TRUE(library.attach());

	//观察者终端（发送配置事件）
	SilverEngine::Event_Terminal observer;
	broker_bind(observer, broker);
	//先生成权限密钥再接入（接入需携带密钥）
	const uint64_t observer_key = observer.key().value();
	ASSERT_TRUE(observer.attach(observer_key));

	//投递配置（带根与基准目录）
	std::shared_ptr<SilverEngine::Event> config_evt = observer.build(
		SilverEngine::Event_Identity("Asset", "Config"));
	ASSERT_NE(config_evt, nullptr);
	config_evt->config["roots"] = nlohmann::json::array({ "库G" });
	config_evt->config["base"] = "out/资产测试";
	config_evt->config["import"] = nlohmann::json::object({ {"write_meta", false} });
	ASSERT_TRUE(observer.send(config_evt, observer_key));
	ASSERT_EQ(library.asset_root_list().size(), 1u);
	EXPECT_FALSE(library.import_defaults_get().write_meta);

	//仅回退导入
	const std::shared_ptr<SilverEngine::Event> unload_import = observer.build(
		SilverEngine::Event_Identity("Asset", "ConfigUnload"));
	ASSERT_NE(unload_import, nullptr);
	unload_import->config["scope"] = "import";
	ASSERT_TRUE(observer.send(unload_import, observer_key));
	EXPECT_EQ(library.asset_root_list().size(), 1u);
	EXPECT_TRUE(library.import_defaults_get().write_meta);

	//完整回退（默认）
	const std::shared_ptr<SilverEngine::Event> unload_all = observer.build(
		SilverEngine::Event_Identity("Asset", "ConfigUnload"));
	ASSERT_NE(unload_all, nullptr);
	ASSERT_TRUE(observer.send(unload_all, observer_key));
	EXPECT_TRUE(library.asset_root_list().empty());
}

//事件：扫描与查询经事件协议与 public API 结果一致（接口双轨）
TEST(Asset_Library_Test, 事件查询与接口双轨)
{
	//准备资产根并先扫描
	asset_test::clean("库E");
	asset_test::write_text("库E/meshes/立方体.obj", "v 0 0 0\n");
	asset_test::write_meta("库E", "meshes/立方体.obj", id_a, "mesh");

	//中转站与资产库接线
	SilverEngine::Event_Broker broker;
	SilverEngine::Asset_Library library;
	broker_bind(library.event_terminal, broker);
	ASSERT_TRUE(library.attach());
	ASSERT_TRUE(library.asset_root_add(asset_test::root_text("库E")));
	SilverEngine::Asset_Scan_Report report;
	ASSERT_TRUE(library.scan(asset_test::root_text("库E"), report));

	//观察者终端
	SilverEngine::Event_Terminal observer;
	broker_bind(observer, broker);
	//先生成权限密钥再绑定接收入口（绑定需携带密钥）
	const uint64_t observer_key = observer.key().value();
	std::shared_ptr<SilverEngine::Event> reply;
	observer->bind(SilverEngine::Port_ID::Evt_Receiver,
		[&reply](std::shared_ptr<SilverEngine::Event> evt) { reply = evt; }, observer_key);
	ASSERT_TRUE(observer.attach(observer_key));
	//订阅查询结果（否则应答标识未登记，会被中转站丢弃）
	subscribe_identity(observer, observer_key, "Asset", "QueryResult");

	//构造查询事件
	const std::shared_ptr<SilverEngine::Event> query = observer.build(
		SilverEngine::Event_Identity("Asset", "Query"));
	ASSERT_NE(query, nullptr);
	query->config["id"] = id_a;
	ASSERT_TRUE(observer.send(query, observer_key));

	//应答与 public API 一致
	ASSERT_NE(reply, nullptr);
	EXPECT_TRUE(reply->config["success"].get<bool>());
	EXPECT_EQ(reply->config["path"].get<std::string>(), "meshes/立方体.obj");
	EXPECT_EQ(reply->config["type"].get<std::string>(), "mesh");
	std::string api_path;
	ASSERT_TRUE(library.asset_path_get(id_of(id_a), api_path));
	EXPECT_EQ(reply->config["path"].get<std::string>(), api_path);
}

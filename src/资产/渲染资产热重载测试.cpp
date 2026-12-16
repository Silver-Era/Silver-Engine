/*
渲染资产热重载测试（资产导入及管理系统 · 一期）
覆盖：按标识重建纹理 / 网格 / 动画 / 材质（变更可见、代次递增）、
      事件驱动热重载（Changed / BatchChanged → pump → 重建与结果回报）、失败隔离。
*/
#include "src/渲染资产加载测试辅助.h"

//获取热重载桥
#include "Engine/EngineRenderer/src/render/Asset/资产热重载.h"
//获取资产库
#include "Engine/EngineSystem/src/asset/资产库.h"
//获取事件中转器
#include "Engine/EngineFoundation/src/event/Event_Broker/事件中转器.h"
//获取终端端口
#include "Engine/EngineFoundation/src/event/Event_Terminal/终端端口.h"

namespace
{
	//测试标识
	constexpr const char* reload_texture = "00000000000000000000000000000021";
	constexpr const char* reload_mesh = "00000000000000000000000000000022";
	constexpr const char* reload_animation = "00000000000000000000000000000023";
	constexpr const char* reload_material = "00000000000000000000000000000024";
	constexpr const char* reload_missing = "00000000000000000000000000000025";

	//标识文本转标识
	SilverEngine::Asset_Id reload_id(const char* text)
	{
		SilverEngine::Asset_Id id{};
		SilverEngine::asset_id_parse(text, id);
		return id;
	}

	//终端接线（中转站接入 + 发送）
	void reload_bind(SilverEngine::Event_Terminal& terminal, SilverEngine::Event_Broker& broker)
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
}

//按标识重建：纹理尺寸、网格顶点数、动画时长、材质句柄均随源变化
TEST(Renderer_Asset_Reload_Test, 按标识重建变更可见)
{
	//渲染器
	SilverEngine::Renderer_Config config;
	config.width = ASSET_WIDTH;
	config.height = ASSET_HEIGHT;
	config.hidden = true;
	SilverEngine::Renderer renderer;
	ASSERT_TRUE(renderer.init(config));

	//资产库（仅提供依赖顺序，未登记也可用）
	SilverEngine::Asset_Library library;
	SilverEngine::Asset_Reload_Bridge bridge(renderer, library);

	// ———— 纹理：4×4 → 8×8 ————
	write_bmp(asset_dir() / L"重载.bmp", 4, 4);
	const SilverEngine::Asset_Id texture_id = reload_id(reload_texture);
	ASSERT_TRUE(bridge.asset_record_register(texture_id, SilverEngine::Asset_Type::Texture,
		asset_utf8("重载.bmp"), 0));
	uint64_t texture_handle = 0;
	ASSERT_TRUE(bridge.asset_rebuild(texture_id, texture_handle));
	uint32_t width = 0;
	uint32_t height = 0;
	ASSERT_TRUE(renderer.resource().texture_size(texture_handle, &width, &height));
	EXPECT_EQ(width, 4u);
	EXPECT_EQ(height, 4u);
	//改写源后重建
	write_bmp(asset_dir() / L"重载.bmp", 8, 8);
	ASSERT_TRUE(bridge.asset_rebuild(texture_id, texture_handle));
	ASSERT_TRUE(renderer.resource().texture_size(texture_handle, &width, &height));
	EXPECT_EQ(width, 8u);
	EXPECT_EQ(height, 8u);
	EXPECT_EQ(bridge.asset_generation_get(texture_id), 2u);

	// ———— 网格：3 顶点 → 4 顶点 ————
	write_text(asset_dir() / L"重载.obj", "v 0 0 0\nv 1 0 0\nv 0 1 0\nf 1 2 3\n");
	const SilverEngine::Asset_Id mesh_id = reload_id(reload_mesh);
	ASSERT_TRUE(bridge.asset_record_register(mesh_id, SilverEngine::Asset_Type::Mesh,
		asset_utf8("重载.obj"), 0));
	uint64_t mesh_handle = 0;
	ASSERT_TRUE(bridge.asset_rebuild(mesh_id, mesh_handle));
	uint32_t vertex_count = 0;
	uint32_t index_count = 0;
	ASSERT_TRUE(renderer.resource().mesh_counts(mesh_handle, &vertex_count, &index_count));
	EXPECT_EQ(vertex_count, 3u);
	//改写为四边形（4 顶点 / 6 索引）
	write_text(asset_dir() / L"重载.obj",
		"v -1 -1 0\nv 1 -1 0\nv 1 1 0\nv -1 1 0\nf 1 2 3\nf 1 3 4\n");
	ASSERT_TRUE(bridge.asset_rebuild(mesh_id, mesh_handle));
	ASSERT_TRUE(renderer.resource().mesh_counts(mesh_handle, &vertex_count, &index_count));
	EXPECT_EQ(vertex_count, 4u);
	EXPECT_EQ(index_count, 6u);

	// ———— 动画：时长 1.0 → 2.0 ————
	write_text(asset_dir() / L"重载.anim",
		"{\"name\":\"走\",\"duration\":1.0,\"tracks\":[{\"bone\":\"root\",\"channel\":\"translation\","
		"\"keys\":[{\"time\":0,\"value\":[0,0,0]},{\"time\":1,\"value\":[1,0,0]}]}]}");
	const SilverEngine::Asset_Id animation_id = reload_id(reload_animation);
	ASSERT_TRUE(bridge.asset_record_register(animation_id, SilverEngine::Asset_Type::Animation,
		asset_utf8("重载.anim"), 0));
	std::shared_ptr<SilverEngine::Animation_Clip> clip;
	ASSERT_TRUE(bridge.asset_rebuild_clip(animation_id, clip));
	ASSERT_NE(clip, nullptr);
	EXPECT_FLOAT_EQ(clip->duration, 1.0f);
	//改写时长后重建
	write_text(asset_dir() / L"重载.anim",
		"{\"name\":\"走\",\"duration\":2.0,\"tracks\":[{\"bone\":\"root\",\"channel\":\"translation\","
		"\"keys\":[{\"time\":0,\"value\":[0,0,0]},{\"time\":2,\"value\":[1,0,0]}]}]}");
	ASSERT_TRUE(bridge.asset_rebuild_clip(animation_id, clip));
	ASSERT_NE(clip, nullptr);
	EXPECT_FLOAT_EQ(clip->duration, 2.0f);

	// ———— 材质：重建出有效句柄 ————
	write_text(asset_dir() / L"重载.mtl", "newmtl 甲\nKd 0.8 0.2 0.2\nNs 64\n");
	const SilverEngine::Asset_Id material_id = reload_id(reload_material);
	ASSERT_TRUE(bridge.asset_record_register(material_id, SilverEngine::Asset_Type::Material,
		asset_utf8("重载.mtl"), 0));
	uint64_t material_handle = 0;
	ASSERT_TRUE(bridge.asset_rebuild(material_id, material_handle));
	EXPECT_NE(material_handle, 0u);
}

//事件驱动：Changed / BatchChanged 入队、pump 重建、失败隔离与代次递增
TEST(Renderer_Asset_Reload_Test, 事件驱动热重载与失败隔离)
{
	//渲染器
	SilverEngine::Renderer_Config config;
	config.width = ASSET_WIDTH;
	config.height = ASSET_HEIGHT;
	config.hidden = true;
	SilverEngine::Renderer renderer;
	ASSERT_TRUE(renderer.init(config));

	//中转站与接线
	SilverEngine::Event_Broker broker;
	SilverEngine::Asset_Library library;
	reload_bind(library.event_terminal, broker);
	ASSERT_TRUE(library.attach());

	SilverEngine::Asset_Reload_Bridge bridge(renderer, library);
	reload_bind(bridge.event_terminal, broker);
	ASSERT_TRUE(bridge.attach());

	//登记一份有效纹理与一份缺失路径
	write_bmp(asset_dir() / L"事件重载.bmp", 4, 4);
	const SilverEngine::Asset_Id texture_id = reload_id(reload_texture);
	ASSERT_TRUE(bridge.asset_record_register(texture_id, SilverEngine::Asset_Type::Texture,
		asset_utf8("事件重载.bmp"), 0));
	const SilverEngine::Asset_Id missing_id = reload_id(reload_missing);
	ASSERT_TRUE(bridge.asset_record_register(missing_id, SilverEngine::Asset_Type::Texture,
		asset_utf8("不存在.bmp"), 0));

	//发布批量变更
	ASSERT_TRUE(library.asset_changed_publish({ texture_id, missing_id }, "测试"));
	EXPECT_EQ(bridge.pending_count(), 2u);

	//泵：一个成功一个失败
	const uint32_t success = bridge.pump();
	EXPECT_EQ(success, 1u);
	EXPECT_EQ(bridge.pending_count(), 0u);
	//有效项代次递增、缺失项保持 0
	EXPECT_EQ(bridge.asset_generation_get(texture_id), 1u);
	EXPECT_EQ(bridge.asset_generation_get(missing_id), 0u);

	//再次单条变更：事件与 public API 代次口径一致
	ASSERT_TRUE(library.asset_changed_publish({ texture_id }, "测试"));
	EXPECT_EQ(bridge.pump(), 1u);
	EXPECT_EQ(bridge.asset_generation_get(texture_id), 2u);
	uint64_t handle = 0;
	ASSERT_TRUE(bridge.asset_rebuild(texture_id, handle));
	EXPECT_EQ(bridge.asset_generation_get(texture_id), 3u);
}

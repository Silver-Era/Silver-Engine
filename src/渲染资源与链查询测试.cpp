/*
渲染层资源计数与链查询测试（第一百一十三～一百一十六轮）
覆盖：资源计数（网格 / 纹理 / 管线 / 字体 / 目标 / 材质）、聚光灯数量、后处理链各级采样数查询。
*/
#include <gtest/gtest.h>


//获取渲染器门面与网格数据
#include "Engine/EngineRenderer/src/render/Renderer/渲染器.h"
//契约常量（实现常量的唯一来源）
#include "测试辅助/渲染契约常量.h"
#include "测试辅助/渲染测试辅助.h"

namespace
{
	using byjy_render_test::DEFAULT_TEXTURE_COUNT;
	using byjy_render_test::DEFAULT_PIPELINE_COUNT;
	using byjy_render_test::DEFAULT_RENDER_TARGET_COUNT;

	//构造隐藏窗口配置
	SilverEngine::Renderer_Config hidden_config(void)
	{
		return byjy_render_test::hidden_config(320, 180);
	}

	//构造三角形网格
	inline SilverEngine::Mesh_Data triangle_data(void)
	{
		return byjy_render_test::triangle_data();
	}
}

//资源与链查询测试夹具
class Renderer_Resource_Test : public ::testing::Test
{
};

//资源计数：随加载 / 卸载正确增减
TEST_F(Renderer_Resource_Test, 资源计数随加载卸载变化)
{
	SilverEngine::Renderer renderer;
	//未初始化全零
	SilverEngine::Renderer_Resource_Counts empty = renderer.resource_counts();
	EXPECT_EQ(empty.meshes, 0u);
	EXPECT_EQ(empty.textures, 0u);
	EXPECT_EQ(empty.pipelines, 0u);

	ASSERT_TRUE(renderer.init(hidden_config()));
	SilverEngine::Renderer_Resource_Counts initial = renderer.resource_counts();
	//初始化后：默认白纹理 ＋ 默认天空盒立方体、默认场景管线 ＋ 外扩描边管线（第二百二十八轮）、方向光与聚光阴影目标各一（第一百二十五 / 484 轮）
	EXPECT_EQ(initial.meshes, 0u);
	EXPECT_EQ(initial.textures, DEFAULT_TEXTURE_COUNT);
	//管线：默认场景 ＋ 外扩描边 ＋ 原生 UI 纯色 ＋ 原生 UI 文字
	EXPECT_EQ(initial.pipelines, DEFAULT_PIPELINE_COUNT);
	EXPECT_EQ(initial.fonts, 0u);
	EXPECT_EQ(initial.render_targets, DEFAULT_RENDER_TARGET_COUNT);
	EXPECT_EQ(initial.materials, 0u);

	//加载各类资源
	SilverEngine::Mesh_Handle mesh = 0;
	uint64_t texture = 0;
	uint64_t font = 0;
	uint64_t pipeline = 0;
	uint64_t target = 0;
	SilverEngine::Material_Handle material = 0;
	const uint8_t pixel[4] = { 255, 255, 255, 255 };
	ASSERT_TRUE(renderer.resource().mesh_load(mesh, triangle_data()));
	ASSERT_TRUE(renderer.resource().texture_load(texture, pixel, 1, 1));
	ASSERT_TRUE(renderer.ui().font_load_file(font, "C:\\Windows\\Fonts\\consola.ttf", 16));
	ASSERT_TRUE(renderer.resource().pipeline_load(pipeline, "后处理.vert.spv", "反色.frag.spv"));
	ASSERT_TRUE(renderer.resource().render_target_create(target, 64, 64));
	ASSERT_TRUE(renderer.resource().material_load(material, SilverEngine::Material_Data{}));

	SilverEngine::Renderer_Resource_Counts loaded = renderer.resource_counts();
	EXPECT_EQ(loaded.meshes, 1u);
	//默认白纹理 ＋ 默认天空盒立方体 ＋ 测试纹理 ＋ 字体图集
	EXPECT_EQ(loaded.textures, DEFAULT_TEXTURE_COUNT + 2u);
	//在初始化基线之上新增测试管线
	EXPECT_EQ(loaded.pipelines, DEFAULT_PIPELINE_COUNT + 1u);
	EXPECT_EQ(loaded.fonts, 1u);
	EXPECT_EQ(loaded.render_targets, DEFAULT_RENDER_TARGET_COUNT + 1u);
	EXPECT_EQ(loaded.materials, 1u);

	//卸载后回落
	renderer.resource().material_unload(material);
	renderer.resource().render_target_destroy(target);
	renderer.resource().pipeline_unload(pipeline);
	renderer.ui().font_unload(font);
	renderer.resource().texture_unload(texture);
	renderer.resource().mesh_unload(mesh);
	SilverEngine::Renderer_Resource_Counts unloaded = renderer.resource_counts();
	EXPECT_EQ(unloaded.meshes, 0u);
	EXPECT_EQ(unloaded.textures, DEFAULT_TEXTURE_COUNT);
	//回落到初始化基线（含原生 UI 两条管线）
	EXPECT_EQ(unloaded.pipelines, DEFAULT_PIPELINE_COUNT);
	EXPECT_EQ(unloaded.fonts, 0u);
	EXPECT_EQ(unloaded.render_targets, DEFAULT_RENDER_TARGET_COUNT);
	EXPECT_EQ(unloaded.materials, 0u);
}

//聚光灯数量：仅统计 is_spot 为真的光源
TEST_F(Renderer_Resource_Test, 聚光灯数量统计)
{
	SilverEngine::Renderer renderer;
	EXPECT_EQ(renderer.scene().spot_light_count(), 0u);
	ASSERT_TRUE(renderer.init(hidden_config()));
	EXPECT_EQ(renderer.scene().spot_light_count(), 0u);

	const float position[3] = { 0.0f, 0.0f, 1.0f };
	const float direction[3] = { 0.0f, 0.0f, -1.0f };
	const float color[3] = { 1.0f, 1.0f, 1.0f };
	//一个点光源
	ASSERT_TRUE(renderer.scene().light_add_point(position, color, 5.0f, 1.0f, 0.0f));
	EXPECT_EQ(renderer.scene().spot_light_count(), 0u);
	//两个聚光灯
	ASSERT_TRUE(renderer.scene().light_add_spot(position, direction, color, 5.0f, 1.0f, 20.0f, 30.0f, 0.0f));
	ASSERT_TRUE(renderer.scene().light_add_spot(position, direction, color, 5.0f, 1.0f, 10.0f, 20.0f, 0.0f));
	EXPECT_EQ(renderer.scene().spot_light_count(), 2u);
	EXPECT_EQ(renderer.scene().point_light_count(), 3u);
	//清空后归零
	renderer.scene().lights_clear();
	EXPECT_EQ(renderer.scene().spot_light_count(), 0u);
}

//后处理链采样数查询：按级序写回并支持容量截断
TEST_F(Renderer_Resource_Test, 后处理链采样数查询)
{
	SilverEngine::Renderer renderer;
	ASSERT_TRUE(renderer.init(hidden_config()));
	//未设链返回 0
	uint32_t samples[4] = {};
	EXPECT_EQ(renderer.device().post_chain_sample_counts(samples, 4), 0u);

	//两条管线（单采样模式）
	uint64_t first = 0;
	uint64_t second = 0;
	ASSERT_TRUE(renderer.resource().pipeline_load(first, "后处理.vert.spv", "反色.frag.spv"));
	ASSERT_TRUE(renderer.resource().pipeline_load(second, "后处理.vert.spv", "灰度.frag.spv"));
	uint64_t chain[2] = { first, second };
	ASSERT_TRUE(renderer.device().post_chain_set(chain, 2));

	//单采样下两级均应为 1
	EXPECT_EQ(renderer.device().post_chain_sample_counts(samples, 4), 2u);
	EXPECT_EQ(samples[0], 1u);
	EXPECT_EQ(samples[1], 1u);
	//容量 1 只写第一级
	uint32_t one[1] = {};
	EXPECT_EQ(renderer.device().post_chain_sample_counts(one, 1), 1u);
	EXPECT_EQ(one[0], 1u);
	//空出参返回 0
	EXPECT_EQ(renderer.device().post_chain_sample_counts(nullptr, 4), 0u);

	renderer.device().post_chain_set(nullptr, 0);
	renderer.resource().pipeline_unload(second);
	renderer.resource().pipeline_unload(first);
}

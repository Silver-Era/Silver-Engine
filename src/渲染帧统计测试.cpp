/*
渲染帧统计测试（L2 隐藏窗口）
覆盖：未初始化取帧统计为零；空帧（无绘制项）的帧数推进与帧时间；
      绘制项数与实例数累计与登记项一致（逐次绘制 / 实例化绘制混合）；
      累计口径（frame_total_ms 单调不减且等于逐帧快照之和）与 GPU 样本数口径
      （支持时 gpu_samples = 帧数 − 在途帧数；不支持时两字段恒 0 的优雅降级）。
断言不断言具体耗时数值（机器相关），只断言「帧时间 > 0」「计数与登记项一致」与「累计 / 样本数关系」。
*/
#include <gtest/gtest.h>


//获取渲染器门面（含帧统计结构）与网格数据
#include "Engine/EngineRenderer/src/render/Renderer/渲染器.h"
#include "测试辅助/渲染测试辅助.h"

namespace
{
	//构造隐藏窗口配置
	SilverEngine::Renderer_Config hidden_config(void)
	{
		return byjy_render_test::hidden_config(64, 36);
	}

	//构造三角形网格（三顶点、三索引）
	inline SilverEngine::Mesh_Data triangle_data(void)
	{
		return byjy_render_test::triangle_data();
	}
}

//渲染帧统计测试夹具
class Renderer_Stats_Test : public ::testing::Test
{
};

//未初始化时取帧统计，各项为零
TEST_F(Renderer_Stats_Test, 未初始化取帧统计为零)
{
	SilverEngine::Renderer renderer;
	SilverEngine::Frame_Stats stats = renderer.frame_stats_get();
	EXPECT_EQ(stats.frames, 0u);
	EXPECT_EQ(stats.draw_items, 0u);
	EXPECT_EQ(stats.instances, 0u);
	EXPECT_EQ(stats.frame_ms, 0.0);
}

//空帧（无绘制项）：帧数推进、绘制计数为零、帧时间大于零
TEST_F(Renderer_Stats_Test, 空帧计数为零且帧时间大于零)
{
	SilverEngine::Renderer renderer;
	ASSERT_TRUE(renderer.init(hidden_config()));
	//不登记任何绘制项，推进一帧
	ASSERT_TRUE(renderer.frame_render());
	SilverEngine::Frame_Stats stats = renderer.frame_stats_get();
	EXPECT_EQ(stats.frames, 1u);
	EXPECT_EQ(stats.draw_items, 0u);
	EXPECT_EQ(stats.instances, 0u);
	EXPECT_GT(stats.frame_ms, 0.0);
}

//绘制计数与登记项一致：逐次绘制项与实例化绘制项混合
TEST_F(Renderer_Stats_Test, 绘制计数与登记项一致)
{
	SilverEngine::Renderer renderer;
	ASSERT_TRUE(renderer.init(hidden_config()));
	SilverEngine::Mesh_Handle mesh = 0;
	ASSERT_TRUE(renderer.resource().mesh_load(mesh, triangle_data()));
	//初始统计为零
	SilverEngine::Frame_Stats initial = renderer.frame_stats_get();
	EXPECT_EQ(initial.frames, 0u);
	EXPECT_EQ(initial.draw_items, 0u);
	EXPECT_EQ(initial.instances, 0u);

	//第一帧：登记一个逐次绘制项（1 实例）
	ASSERT_TRUE(renderer.resource().mesh_draw(mesh, nullptr));
	ASSERT_TRUE(renderer.frame_render());
	SilverEngine::Frame_Stats after_first = renderer.frame_stats_get();
	EXPECT_EQ(after_first.frames, 1u);
	EXPECT_EQ(after_first.draw_items, 1u);
	EXPECT_EQ(after_first.instances, 1u);
	EXPECT_GT(after_first.frame_ms, 0.0);

	//第二帧：登记一个 3 实例的实例化绘制项
	ASSERT_TRUE(renderer.resource().mesh_draw_instanced(mesh, nullptr, 3));
	ASSERT_TRUE(renderer.frame_render());
	SilverEngine::Frame_Stats after_second = renderer.frame_stats_get();
	EXPECT_EQ(after_second.frames, 2u);
	EXPECT_EQ(after_second.draw_items, 2u);
	EXPECT_EQ(after_second.instances, 4u);
	EXPECT_GT(after_second.frame_ms, 0.0);

	renderer.resource().mesh_unload(mesh);
}

//累计主机侧耗时单调不减，且等于逐帧快照 frame_ms 之和
TEST_F(Renderer_Stats_Test, 累计主机侧耗时单调不减)
{
	SilverEngine::Renderer renderer;
	ASSERT_TRUE(renderer.init(hidden_config()));
	SilverEngine::Mesh_Handle mesh = 0;
	ASSERT_TRUE(renderer.resource().mesh_load(mesh, triangle_data()));
	//上一帧的累计值（用于单调性比较）
	double previous_total = 0.0;
	//逐帧快照 frame_ms 之和
	double sum_frame_ms = 0.0;
	for (uint32_t index = 0; index < 5; ++index)
	{
		ASSERT_TRUE(renderer.resource().mesh_draw(mesh, nullptr));
		ASSERT_TRUE(renderer.frame_render());
		SilverEngine::Frame_Stats stats = renderer.frame_stats_get();
		//累计值不得回退
		EXPECT_GE(stats.frame_total_ms, previous_total) << "第 " << index << " 帧累计耗时回退";
		//累计本帧快照耗时
		sum_frame_ms += stats.frame_ms;
		previous_total = stats.frame_total_ms;
	}
	SilverEngine::Frame_Stats stats = renderer.frame_stats_get();
	EXPECT_EQ(stats.frames, 5u);
	EXPECT_GT(stats.frame_total_ms, 0.0);
	//累计值恰为各帧快照之和（同一累加顺序，故按位相等）
	EXPECT_DOUBLE_EQ(stats.frame_total_ms, sum_frame_ms);
	renderer.resource().mesh_unload(mesh);
}

//GPU 样本数与帧数关系符合「按帧槽环形读回」口径；不支持时两字段恒 0（优雅降级）
TEST_F(Renderer_Stats_Test, GPU样本数与帧数关系符合口径)
{
	SilverEngine::Renderer renderer;
	ASSERT_TRUE(renderer.init(hidden_config()));
	//在途帧数（配置默认 2）
	constexpr uint64_t OVERLAP = 2;
	//连续渲染 6 帧（帧槽首轮未写时间戳，故可读回样本数为 帧数 − 在途帧数）
	constexpr uint64_t FRAMES = 6;
	for (uint64_t index = 0; index < FRAMES; ++index)
		ASSERT_TRUE(renderer.frame_render());
	SilverEngine::Frame_Stats stats = renderer.frame_stats_get();
	EXPECT_EQ(stats.frames, FRAMES);
	//若设备支持 GPU 时间戳
	if (renderer.compute().gpu_timestamp_supported())
	{
		EXPECT_EQ(stats.gpu_samples, FRAMES - OVERLAP);
		EXPECT_GT(stats.gpu_total_ms, 0.0);
	}
	//不支持则三个 GPU 字段恒 0（不报错、不影响渲染）
	else
	{
		EXPECT_EQ(stats.gpu_samples, 0u);
		EXPECT_EQ(stats.gpu_total_ms, 0.0);
		EXPECT_EQ(stats.gpu_frame_ms, 0.0);
	}
}

/*
实际绘制量与登记量在合法输入下应一致（第十一轮口径）
空帧 + 正常绘制项各若干帧：登记项全部完整，故 drawn_items 应等于 draw_items、drawn_instances 等于 instances。
多级后处理链的后处理项同样计入两侧（各 1 项 / 1 实例），故链路径下也应相等。
*/
TEST_F(Renderer_Stats_Test, 实际绘制量等于登记量)
{
	SilverEngine::Renderer renderer;
	ASSERT_TRUE(renderer.init(hidden_config()));
	SilverEngine::Mesh_Handle mesh = 0;
	ASSERT_TRUE(renderer.resource().mesh_load(mesh, triangle_data()));
	//本用例验证「登记项完整性」，故关闭静态合批（合批会让相邻等价项合并为一次实例化绘制）
	renderer.device().static_batching_set(false);
	//三帧：分别登记 1 / 2 / 0 个绘制项
	for (uint32_t index = 0; index < 2; ++index)
		ASSERT_TRUE(renderer.resource().mesh_draw(mesh, nullptr));
	ASSERT_TRUE(renderer.frame_render());
	ASSERT_TRUE(renderer.resource().mesh_draw(mesh, nullptr));
	ASSERT_TRUE(renderer.frame_render());
	ASSERT_TRUE(renderer.frame_render());
	SilverEngine::Frame_Stats stats = renderer.frame_stats_get();
	EXPECT_EQ(stats.frames, 3u);
	EXPECT_EQ(stats.draw_items, 3u);
	EXPECT_EQ(stats.instances, 3u);
	//所有登记项均完整 → 实际绘制量与登记量相等
	EXPECT_EQ(stats.drawn_items, stats.draw_items);
	EXPECT_EQ(stats.drawn_instances, stats.instances);
	renderer.resource().mesh_unload(mesh);
}

//不使用材质 / 纹理的纯空帧：实际绘制量恒为 0（清屏不产生绘制项）
TEST_F(Renderer_Stats_Test, 空帧实际绘制量为零)
{
	SilverEngine::Renderer renderer;
	ASSERT_TRUE(renderer.init(hidden_config()));
	for (uint32_t index = 0; index < 3; ++index)
		ASSERT_TRUE(renderer.frame_render());
	SilverEngine::Frame_Stats stats = renderer.frame_stats_get();
	EXPECT_EQ(stats.draw_items, 0u);
	EXPECT_EQ(stats.instances, 0u);
	EXPECT_EQ(stats.drawn_items, 0u);
	EXPECT_EQ(stats.drawn_instances, 0u);
}

//构造沿 X 轴平移的模型矩阵（列主序；其余为单位阵）
std::array<float, 16> translated_x(float offset)
{
	return {
		1.0f, 0.0f, 0.0f, 0.0f,
		0.0f, 1.0f, 0.0f, 0.0f,
		0.0f, 0.0f, 1.0f, 0.0f,
		offset, 0.0f, 0.0f, 1.0f,
	};
}

/*
视锥剔除（第二十二轮）：完全在视锥外的实例不登记
三角形局部范围约 ±0.5，平移到 x = 100 远超水平裁剪面（相机 z=3、fov 60° 时约 ±3.08），
故 mesh_draw 应视为合法跳过：返回真但登记量与实际绘制量均为 0。
*/
TEST_F(Renderer_Stats_Test, 视锥外实例被剔除)
{
	SilverEngine::Renderer renderer;
	ASSERT_TRUE(renderer.init(hidden_config()));
	SilverEngine::Mesh_Handle mesh = 0;
	ASSERT_TRUE(renderer.resource().mesh_load(mesh, triangle_data()));
	//平移到视口外后登记（应被剔除）
	std::array<float, 16> matrix = translated_x(100.0f);
	ASSERT_TRUE(renderer.resource().mesh_draw(mesh, matrix.data()));
	ASSERT_TRUE(renderer.frame_render());
	SilverEngine::Frame_Stats stats = renderer.frame_stats_get();
	EXPECT_EQ(stats.frames, 1u);
	EXPECT_EQ(stats.draw_items, 0u);
	EXPECT_EQ(stats.instances, 0u);
	EXPECT_EQ(stats.drawn_items, 0u);
	//剔除计数（第二十三轮）：完全不可见项计 1
	EXPECT_EQ(stats.culled_items, 1u);
	renderer.resource().mesh_unload(mesh);
}

/*
视锥剔除的保守性：与裁剪面相交的实例必须保留
三角形平移到 x = 3（范围约 2.5..3.5）与右裁剪面（约 3.08）相交，故不得剔除。
*/
TEST_F(Renderer_Stats_Test, 部分相交实例不被剔除)
{
	SilverEngine::Renderer renderer;
	ASSERT_TRUE(renderer.init(hidden_config()));
	SilverEngine::Mesh_Handle mesh = 0;
	ASSERT_TRUE(renderer.resource().mesh_load(mesh, triangle_data()));
	std::array<float, 16> matrix = translated_x(3.0f);
	ASSERT_TRUE(renderer.resource().mesh_draw(mesh, matrix.data()));
	ASSERT_TRUE(renderer.frame_render());
	SilverEngine::Frame_Stats stats = renderer.frame_stats_get();
	EXPECT_EQ(stats.frames, 1u);
	EXPECT_EQ(stats.draw_items, 1u);
	EXPECT_EQ(stats.drawn_items, 1u);
	//相交即保留 → 不得计入剔除
	EXPECT_EQ(stats.culled_items, 0u);
	renderer.resource().mesh_unload(mesh);
}

/*
剔除开关（第二十五轮）：关闭后视锥外实例照常登记，culled_items 不增
口径：关闭 → 同一视锥外实例被登记（draw_items / drawn_items 各 +1）；重新开启 → 恢复剔除（culled_items +1）。
*/
TEST_F(Renderer_Stats_Test, 关闭剔除后视锥外实例仍登记)
{
	SilverEngine::Renderer renderer;
	ASSERT_TRUE(renderer.init(hidden_config()));
	//默认开启
	EXPECT_TRUE(renderer.device().cull_enabled());
	//关闭剔除
	renderer.device().cull_enabled_set(false);
	EXPECT_FALSE(renderer.device().cull_enabled());
	SilverEngine::Mesh_Handle mesh = 0;
	ASSERT_TRUE(renderer.resource().mesh_load(mesh, triangle_data()));
	std::array<float, 16> matrix = translated_x(100.0f);
	ASSERT_TRUE(renderer.resource().mesh_draw(mesh, matrix.data()));
	ASSERT_TRUE(renderer.frame_render());
	SilverEngine::Frame_Stats stats = renderer.frame_stats_get();
	EXPECT_EQ(stats.draw_items, 1u);
	EXPECT_EQ(stats.drawn_items, 1u);
	EXPECT_EQ(stats.culled_items, 0u);

	//重新开启：同一实例被剔除
	renderer.device().cull_enabled_set(true);
	ASSERT_TRUE(renderer.resource().mesh_draw(mesh, matrix.data()));
	ASSERT_TRUE(renderer.frame_render());
	stats = renderer.frame_stats_get();
	EXPECT_EQ(stats.draw_items, 1u);
	EXPECT_EQ(stats.culled_items, 1u);
	renderer.resource().mesh_unload(mesh);
}

/*
后处理级数观测（第二十二轮）：未走链的帧 post_stages 恒为 0
连续两帧都不设后处理链，故最近一帧应为直通路径。
*/
TEST_F(Renderer_Stats_Test, 直通路径后处理级数为零)
{
        SilverEngine::Renderer renderer;
        ASSERT_TRUE(renderer.init(hidden_config()));
        for (uint32_t index = 0; index < 2; ++index)
                ASSERT_TRUE(renderer.frame_render());
        SilverEngine::Frame_Stats stats = renderer.frame_stats_get();
        EXPECT_EQ(stats.frames, 2u);
        EXPECT_EQ(stats.post_stages, 0u);
}

/*
按需上传字节入统计（第七十二轮）
口径：`Frame_Stats.scene_upload_bytes` / `instance_upload_bytes` 与门面同名接口同源；
      绘制一帧后两者均大于 0 且与接口返回值一致；静止帧后实例上传不再增长（按需写入）。
*/
TEST_F(Renderer_Stats_Test, 按需上传字节入统计)
{
        SilverEngine::Renderer renderer;
        ASSERT_TRUE(renderer.init(hidden_config()));
        SilverEngine::Mesh_Handle mesh = 0;
        ASSERT_TRUE(renderer.resource().mesh_load(mesh, triangle_data()));
        //首帧：场景 UBO 与实例缓冲均需写入
        ASSERT_TRUE(renderer.resource().mesh_draw(mesh, nullptr));
        ASSERT_TRUE(renderer.frame_render());
        SilverEngine::Frame_Stats stats = renderer.frame_stats_get();
        EXPECT_EQ(stats.scene_upload_bytes, renderer.scene_upload_bytes());
        EXPECT_EQ(stats.instance_upload_bytes, renderer.instance_upload_bytes());
        EXPECT_GT(stats.scene_upload_bytes, 0u);
        EXPECT_GT(stats.instance_upload_bytes, 0u);
        //连续静止帧：实例上传不再增长
        uint64_t before = stats.instance_upload_bytes;
        for (uint32_t index = 0; index < 4; ++index)
        {
                ASSERT_TRUE(renderer.resource().mesh_draw(mesh, nullptr));
                ASSERT_TRUE(renderer.frame_render());
        }
        SilverEngine::Frame_Stats later = renderer.frame_stats_get();
        EXPECT_EQ(later.instance_upload_bytes, renderer.instance_upload_bytes());
        EXPECT_LT(later.instance_upload_bytes, before + 400u) << "静止帧仍在整块上传实例";
        renderer.resource().mesh_unload(mesh);
}

//帧统计清零（第九十一轮）：清零累计量后帧数 / 绘制项 / 上传字节归零，随后渲染重新累计
TEST_F(Renderer_Stats_Test, 帧统计可清零)
{
	SilverEngine::Renderer renderer;
	ASSERT_TRUE(renderer.init(hidden_config()));
	SilverEngine::Mesh_Handle handle = 0;
	ASSERT_TRUE(renderer.resource().mesh_load(handle, triangle_data()));
	ASSERT_TRUE(renderer.resource().mesh_draw(handle, nullptr));
	ASSERT_TRUE(renderer.frame_render());
	SilverEngine::Frame_Stats before = renderer.frame_stats_get();
	EXPECT_EQ(before.frames, 1u);
	EXPECT_GE(before.draw_items, 1u);

	renderer.frame_stats_reset();
	SilverEngine::Frame_Stats cleared = renderer.frame_stats_get();
	EXPECT_EQ(cleared.frames, 0u);
	EXPECT_EQ(cleared.draw_items, 0u);
	EXPECT_EQ(cleared.instances, 0u);
	EXPECT_EQ(cleared.drawn_items, 0u);
	EXPECT_EQ(cleared.scene_upload_bytes, 0u);
	EXPECT_EQ(cleared.instance_upload_bytes, 0u);
	EXPECT_EQ(cleared.culled_items, 0u);

	//清零后重新渲染，累计量从 1 开始
        ASSERT_TRUE(renderer.resource().mesh_draw(handle, nullptr));
        ASSERT_TRUE(renderer.frame_render());
        SilverEngine::Frame_Stats after = renderer.frame_stats_get();
        EXPECT_EQ(after.frames, 1u);
        EXPECT_GE(after.draw_items, 1u);
        renderer.resource().mesh_unload(handle);
}

/*
最近一帧绘制量与累计口径一致（第一百三十二轮）
关闭合批：首帧登记 3 项 → last_draw_items / last_instances = 3；次帧登记 1 项 → 均为 1，累计为 4；
清零累计量后最近一帧量保持不变。
*/
TEST_F(Renderer_Stats_Test, 最近一帧绘制量与累计一致)
{
	SilverEngine::Renderer renderer;
	SilverEngine::Renderer_Config config = hidden_config();
	config.static_batching = false;
	ASSERT_TRUE(renderer.init(config));
	SilverEngine::Mesh_Handle mesh = 0;
	ASSERT_TRUE(renderer.resource().mesh_load(mesh, triangle_data()));

	//首帧：3 项 / 3 实例
	for (uint32_t index = 0; index < 3; ++index)
		ASSERT_TRUE(renderer.resource().mesh_draw(mesh, nullptr));
	ASSERT_TRUE(renderer.frame_render());
	SilverEngine::Frame_Stats first = renderer.frame_stats_get();
	EXPECT_EQ(first.last_draw_items, 3u);
	EXPECT_EQ(first.last_instances, 3u);

	//次帧：1 项 / 1 实例，累计 4
	ASSERT_TRUE(renderer.resource().mesh_draw(mesh, nullptr));
	ASSERT_TRUE(renderer.frame_render());
	SilverEngine::Frame_Stats second = renderer.frame_stats_get();
	EXPECT_EQ(second.last_draw_items, 1u) << "最近一帧量未随帧切换";
	EXPECT_EQ(second.last_instances, 1u);
	EXPECT_EQ(second.draw_items, 4u);

	//清零累计量：最近一帧量保持不变
	renderer.frame_stats_reset();
	SilverEngine::Frame_Stats cleared = renderer.frame_stats_get();
	EXPECT_EQ(cleared.draw_items, 0u);
	EXPECT_EQ(cleared.last_draw_items, 1u) << "清零不应改动最近一帧即时量";
	EXPECT_EQ(cleared.last_instances, 1u);

	renderer.resource().mesh_unload(mesh);
}

/*
最近一帧剔除量（第一百三十二轮）
首帧把网格平移到视锥外：最近一帧剔除 = 1、最近一帧绘制项 = 0、累计剔除 = 1；
次帧画可见网格：最近一帧剔除归 0、最近一帧绘制项 = 1，累计剔除保持 1。
*/
TEST_F(Renderer_Stats_Test, 最近一帧剔除量)
{
	SilverEngine::Renderer renderer;
	ASSERT_TRUE(renderer.init(hidden_config()));
	SilverEngine::Mesh_Handle mesh = 0;
	ASSERT_TRUE(renderer.resource().mesh_load(mesh, triangle_data()));
	ASSERT_TRUE(renderer.device().cull_enabled());

	//视锥外：平移 x = 100（列主序平移位于下标 12）
	float transform[16] = {};
	transform[0] = 1.0f;
	transform[5] = 1.0f;
	transform[10] = 1.0f;
	transform[12] = 100.0f;
	transform[15] = 1.0f;
	ASSERT_TRUE(renderer.resource().mesh_draw(mesh, transform));
	ASSERT_TRUE(renderer.frame_render());
	SilverEngine::Frame_Stats culled = renderer.frame_stats_get();
	EXPECT_EQ(culled.culled_items, 1u);
	EXPECT_EQ(culled.last_culled_items, 1u) << "最近一帧剔除量未记录";
	EXPECT_EQ(culled.last_draw_items, 0u);

	//可见：最近一帧剔除归零，累计保持 1
	ASSERT_TRUE(renderer.resource().mesh_draw(mesh, nullptr));
	ASSERT_TRUE(renderer.frame_render());
	SilverEngine::Frame_Stats visible = renderer.frame_stats_get();
	EXPECT_EQ(visible.culled_items, 1u);
	EXPECT_EQ(visible.last_culled_items, 0u) << "最近一帧剔除量未按帧重置";
	EXPECT_EQ(visible.last_draw_items, 1u);

	renderer.resource().mesh_unload(mesh);
}

/*
主机侧分段与总耗时一致（第一百三十三轮）
直通路径：录制段 > 0，录制 ＋ 提交 ＋ 呈现 ≤ frame_ms；清零累计量后三段即时量保持不变。
*/
TEST_F(Renderer_Stats_Test, 主机侧分段与总耗时一致)
{
	SilverEngine::Renderer renderer;
	ASSERT_TRUE(renderer.init(hidden_config()));
	SilverEngine::Mesh_Handle mesh = 0;
	ASSERT_TRUE(renderer.resource().mesh_load(mesh, triangle_data()));
	ASSERT_TRUE(renderer.resource().mesh_draw(mesh, nullptr));
	ASSERT_TRUE(renderer.frame_render());
	SilverEngine::Frame_Stats stats = renderer.frame_stats_get();
	RecordProperty("host_record_ms", stats.host_record_ms);
	RecordProperty("host_submit_ms", stats.host_submit_ms);
	RecordProperty("host_present_ms", stats.host_present_ms);

	EXPECT_GT(stats.frame_ms, 0.0);
	EXPECT_GT(stats.host_record_ms, 0.0) << "录制段未记录";
	EXPECT_GE(stats.host_submit_ms, 0.0);
	EXPECT_GE(stats.host_present_ms, 0.0);
	EXPECT_LE(stats.host_record_ms + stats.host_submit_ms + stats.host_present_ms, stats.frame_ms + 0.01)
		<< "三段之和超出主机侧总耗时";

	//清零累计量：三段即时量保持
	const double record_before = stats.host_record_ms;
	renderer.frame_stats_reset();
	SilverEngine::Frame_Stats cleared = renderer.frame_stats_get();
	EXPECT_EQ(cleared.frame_ms, stats.frame_ms);
	EXPECT_EQ(cleared.host_record_ms, record_before);
	EXPECT_EQ(cleared.host_submit_ms, stats.host_submit_ms);
	EXPECT_EQ(cleared.host_present_ms, stats.host_present_ms);

	renderer.resource().mesh_unload(mesh);
}

/*
离屏路径不产生呈现段（第一百三十三轮）
渲染到离屏目标：host_present_ms 恒 0，录制 ＋ 提交 ≤ frame_ms。
*/
TEST_F(Renderer_Stats_Test, 离屏路径无呈现段)
{
	SilverEngine::Renderer renderer;
	ASSERT_TRUE(renderer.init(hidden_config()));
	uint64_t target = 0;
	ASSERT_TRUE(renderer.resource().render_target_create(target, renderer.device().extent_width(), renderer.device().extent_height()));
	//设为本帧渲染目标（无返回值入口）
	renderer.device().render_target_set(target);
	SilverEngine::Mesh_Handle mesh = 0;
	ASSERT_TRUE(renderer.resource().mesh_load(mesh, triangle_data()));
	ASSERT_TRUE(renderer.resource().mesh_draw(mesh, nullptr));
	ASSERT_TRUE(renderer.frame_render());
	SilverEngine::Frame_Stats stats = renderer.frame_stats_get();
	RecordProperty("offscreen_record_ms", stats.host_record_ms);

	EXPECT_GT(stats.frame_ms, 0.0);
	EXPECT_GT(stats.host_record_ms, 0.0);
	EXPECT_EQ(stats.host_present_ms, 0.0) << "离屏路径不应有呈现段";
	EXPECT_LE(stats.host_record_ms + stats.host_submit_ms, stats.frame_ms + 0.01);

	renderer.resource().mesh_unload(mesh);
	renderer.resource().render_target_destroy(target);
}

/*
主机侧分段累计口径（第一百三十四轮）
连续 4 帧后：录制累计 > 0，三段累计之和 ≤ frame_total_ms；清零后三段累计归零。
*/
TEST_F(Renderer_Stats_Test, 主机侧分段累计)
{
	SilverEngine::Renderer renderer;
	ASSERT_TRUE(renderer.init(hidden_config()));
	SilverEngine::Mesh_Handle mesh = 0;
	ASSERT_TRUE(renderer.resource().mesh_load(mesh, triangle_data()));
	for (uint32_t index = 0; index < 4; ++index)
	{
		ASSERT_TRUE(renderer.resource().mesh_draw(mesh, nullptr));
		ASSERT_TRUE(renderer.frame_render());
	}
	SilverEngine::Frame_Stats stats = renderer.frame_stats_get();
	RecordProperty("host_record_total_ms", stats.host_record_total_ms);
	RecordProperty("frame_total_ms", stats.frame_total_ms);
	EXPECT_GT(stats.host_record_total_ms, 0.0) << "录制累计未累加";
	EXPECT_GE(stats.host_submit_total_ms, 0.0);
	EXPECT_GE(stats.host_present_total_ms, 0.0);
	EXPECT_LE(stats.host_record_total_ms + stats.host_submit_total_ms + stats.host_present_total_ms,
		stats.frame_total_ms + 0.01) << "三段累计之和超出主机侧累计";

	//清零：三段累计归零，即时量保持
	const double record_last = stats.host_record_ms;
	renderer.frame_stats_reset();
	SilverEngine::Frame_Stats cleared = renderer.frame_stats_get();
	EXPECT_EQ(cleared.frame_total_ms, 0.0);
	EXPECT_EQ(cleared.host_record_total_ms, 0.0);
	EXPECT_EQ(cleared.host_submit_total_ms, 0.0);
	EXPECT_EQ(cleared.host_present_total_ms, 0.0);
	EXPECT_EQ(cleared.host_record_ms, record_last);

	renderer.resource().mesh_unload(mesh);
}

/*
离屏累计不含呈现段（第一百三十四轮）
渲染到离屏目标两帧：host_present_total_ms 恒 0，录制 ＋ 提交累计 ≤ frame_total_ms。
*/
TEST_F(Renderer_Stats_Test, 离屏累计不含呈现段)
{
	SilverEngine::Renderer renderer;
	ASSERT_TRUE(renderer.init(hidden_config()));
	uint64_t target = 0;
	ASSERT_TRUE(renderer.resource().render_target_create(target, renderer.device().extent_width(), renderer.device().extent_height()));
	renderer.device().render_target_set(target);
	SilverEngine::Mesh_Handle mesh = 0;
	ASSERT_TRUE(renderer.resource().mesh_load(mesh, triangle_data()));
	for (uint32_t index = 0; index < 2; ++index)
	{
		ASSERT_TRUE(renderer.resource().mesh_draw(mesh, nullptr));
		ASSERT_TRUE(renderer.frame_render());
	}
	SilverEngine::Frame_Stats stats = renderer.frame_stats_get();
	EXPECT_GT(stats.host_record_total_ms, 0.0);
	EXPECT_EQ(stats.host_present_total_ms, 0.0) << "离屏帧不应累计呈现段";
	EXPECT_LE(stats.host_record_total_ms + stats.host_submit_total_ms, stats.frame_total_ms + 0.01);

	renderer.resource().mesh_unload(mesh);
	renderer.resource().render_target_destroy(target);
}

/*
阴影重绘与复用计数（第一百四十五轮）
口径：同一静态场景连续两帧——第二帧签名一致，阴影图复用；
      第三帧改变模型矩阵后签名变化，必须重绘。断言累计次数与最近一帧标志。
      清零后两个累计次数归零，最近一次绘制项数保持不变。
*/
TEST_F(Renderer_Stats_Test, 阴影重绘与复用计数)
{
	SilverEngine::Renderer renderer;
	ASSERT_TRUE(renderer.init(hidden_config()));
	//方向光沿 +Z、强度 1、环境光 0，并开启阴影
	SilverEngine::Camera_Data camera{};
	SilverEngine::Light_Data light{};
	light.direction[2] = 1.0f;
	light.intensity = 1.0f;
	light.ambient = 0.0f;
	SilverEngine::Fog_Data fog{};
	renderer.scene().scene_apply(camera, light, fog);
	renderer.scene().shadow_enable_set(true);
	SilverEngine::Mesh_Handle mesh = 0;
	ASSERT_TRUE(renderer.resource().mesh_load(mesh, triangle_data()));

	//第一帧：必须重绘
	ASSERT_TRUE(renderer.resource().mesh_draw(mesh, nullptr));
	ASSERT_TRUE(renderer.frame_render());
	SilverEngine::Frame_Stats first = renderer.frame_stats_get();
	EXPECT_EQ(first.shadow_redraws, 1u) << "首帧未重绘阴影图";
	EXPECT_EQ(first.shadow_reuses, 0u);
	EXPECT_GE(first.last_shadow_items, 1u) << "重绘项数未记录";
	EXPECT_EQ(first.shadow_last_redrawn, 1u);

	//第二帧：输入一致 → 复用
	ASSERT_TRUE(renderer.resource().mesh_draw(mesh, nullptr));
	ASSERT_TRUE(renderer.frame_render());
	SilverEngine::Frame_Stats second = renderer.frame_stats_get();
	EXPECT_EQ(second.shadow_redraws, 1u) << "输入未变却重绘了阴影图";
	EXPECT_EQ(second.shadow_reuses, 1u) << "输入未变却未记为复用";
	EXPECT_EQ(second.shadow_last_redrawn, 0u);

	//第三帧：改变模型矩阵 → 必须重绘
	float scaled[16] = {};
	scaled[0] = 0.5f;
	scaled[5] = 0.5f;
	scaled[10] = 0.5f;
	scaled[15] = 1.0f;
	ASSERT_TRUE(renderer.resource().mesh_draw(mesh, scaled));
	ASSERT_TRUE(renderer.frame_render());
	SilverEngine::Frame_Stats third = renderer.frame_stats_get();
	EXPECT_EQ(third.shadow_redraws, 2u) << "输入变化后未重绘阴影图";
	EXPECT_EQ(third.shadow_reuses, 1u);
	EXPECT_EQ(third.shadow_last_redrawn, 1u);

	//清零：累计归零，最近一次量保持
	const uint32_t last_items = third.last_shadow_items;
	renderer.frame_stats_reset();
	SilverEngine::Frame_Stats cleared = renderer.frame_stats_get();
	EXPECT_EQ(cleared.shadow_redraws, 0u);
	EXPECT_EQ(cleared.shadow_reuses, 0u);
	EXPECT_EQ(cleared.last_shadow_items, last_items);

	renderer.resource().mesh_unload(mesh);
}

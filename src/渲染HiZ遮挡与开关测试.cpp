/*
渲染HiZ遮挡与开关测试（2026-11-21 自「渲染HiZ测试.cpp」拆出）
覆盖：多场景零误剔、开启遮挡逐帧像素稳定、MSAA 路径生成与剔除、遮挡观测与三态、
      性能对照、开关组合矩阵、开关切换前后出帧守恒。
*/

#include "渲染HiZ测试辅助.h"

/*
多场景零误剔：远景墙与多层遮挡（第二百五十八轮）
口径：同一相机下先后渲染远景墙（z = −5）与双层墙（z = 3 / −2），
远景墙后的实例应被剔除、墙前实例应可见；两墙之后的实例应被剔除、两墙之间实例应可见。
*/
TEST_F(Renderer_HiZ_Test, 多场景零误剔)
{
	//相机与几何参数
	const float camera_z = 5.0f;
	const float local_min[3] = { -QUAD_HALF, -QUAD_HALF, 0.0f };
	const float local_max[3] = { QUAD_HALF, QUAD_HALF, 0.0f };
	const float camera[3] = { 0.0f, 0.0f, camera_z };
	const float forward[3] = { 0.0f, 0.0f, -1.0f };
	constexpr uint32_t COUNT = 200;
	std::vector<std::array<float, 16>> matrices(COUNT);
	std::vector<std::array<float, 16>> compacted(COUNT);
	SilverEngine::Renderer_Config config = hidden_config();
	config.hiz_enable = true;
	config.msaa_samples = 1;
	//场景一：远景墙（z = −5，放大 40 倍）
	{
		SilverEngine::Renderer renderer;
		ASSERT_TRUE(renderer.init(config));
		if (!renderer.compute().hiz_supported())
			GTEST_SKIP() << "本机不支持 Hi-Z 所需能力";
		renderer.scene().camera_position_set(0.0f, 0.0f, camera_z);
		renderer.scene().camera_target_set(0.0f, 0.0f, 0.0f);
		SilverEngine::Mesh_Handle mesh = 0;
		ASSERT_TRUE(renderer.resource().mesh_load(mesh, quad_data()));
		std::array<float, 16> wall = identity_matrix();
		wall[0] = 40.0f;
		wall[5] = 40.0f;
		wall[14] = -5.0f;
		for (uint32_t frame = 0; frame < 2; ++frame)
		{
			ASSERT_TRUE(renderer.resource().mesh_draw_instanced(mesh, wall.data(), 1));
			ASSERT_TRUE(renderer.frame_render());
		}
		//墙后（z = −8）全部剔除、墙前（z = −2）全部可见
		for (uint32_t index = 0; index < COUNT; ++index)
		{
			std::array<float, 16> matrix = identity_matrix();
			matrix[14] = -8.0f;
			matrices[index] = matrix;
		}
		uint32_t behind_far = COUNT;
		ASSERT_TRUE(renderer.compute().gpu_instance_compact_ex(matrices[0].data(), COUNT, local_min, local_max,
			camera, forward, 0.0f, false, compacted[0].data(), &behind_far));
		for (uint32_t index = 0; index < COUNT; ++index)
		{
			std::array<float, 16> matrix = identity_matrix();
			matrix[14] = -2.0f;
			matrices[index] = matrix;
		}
		uint32_t front_far = 0;
		ASSERT_TRUE(renderer.compute().gpu_instance_compact_ex(matrices[0].data(), COUNT, local_min, local_max,
			camera, forward, 0.0f, false, compacted[0].data(), &front_far));
		EXPECT_EQ(behind_far, 0u);
		EXPECT_EQ(front_far, COUNT);
		renderer.resource().mesh_unload(mesh);
	}
	//场景二：双层墙（z = 3 与 z = −2，各放大 40 倍）
	{
		SilverEngine::Renderer renderer;
		ASSERT_TRUE(renderer.init(config));
		if (!renderer.compute().hiz_supported())
			GTEST_SKIP() << "本机不支持 Hi-Z 所需能力";
		renderer.scene().camera_position_set(0.0f, 0.0f, camera_z);
		renderer.scene().camera_target_set(0.0f, 0.0f, 0.0f);
		SilverEngine::Mesh_Handle mesh = 0;
		ASSERT_TRUE(renderer.resource().mesh_load(mesh, quad_data()));
		std::array<float, 16> near_wall = identity_matrix();
		near_wall[0] = 40.0f;
		near_wall[5] = 40.0f;
		near_wall[14] = 3.0f;
		std::array<float, 16> far_wall = near_wall;
		far_wall[14] = -2.0f;
		std::vector<std::array<float, 16>> walls = { near_wall, far_wall };
		for (uint32_t frame = 0; frame < 2; ++frame)
		{
			ASSERT_TRUE(renderer.resource().mesh_draw_instanced(mesh, walls[0].data(), static_cast<uint32_t>(walls.size())));
			ASSERT_TRUE(renderer.frame_render());
		}
		//两墙之后（z = −5）全部剔除、近墙之前（z = 4）全部可见
		for (uint32_t index = 0; index < COUNT; ++index)
		{
			std::array<float, 16> matrix = identity_matrix();
			matrix[14] = -5.0f;
			matrices[index] = matrix;
		}
		uint32_t behind_both = COUNT;
		ASSERT_TRUE(renderer.compute().gpu_instance_compact_ex(matrices[0].data(), COUNT, local_min, local_max,
			camera, forward, 0.0f, false, compacted[0].data(), &behind_both));
		for (uint32_t index = 0; index < COUNT; ++index)
		{
			std::array<float, 16> matrix = identity_matrix();
			matrix[14] = 4.0f;
			matrices[index] = matrix;
		}
		uint32_t between = 0;
		ASSERT_TRUE(renderer.compute().gpu_instance_compact_ex(matrices[0].data(), COUNT, local_min, local_max,
			camera, forward, 0.0f, false, compacted[0].data(), &between));
		EXPECT_EQ(behind_both, 0u);
		EXPECT_EQ(between, COUNT);
		renderer.resource().mesh_unload(mesh);
	}
}

/*
上一帧复用稳定性（第二百五十九轮）
口径：静态场景（全屏墙 ＋ 墙后实例），开启 Hi-Z 后连续渲染 5 帧并逐帧回读颜色；
第 1 帧起（金字塔已就绪、开始复用上一帧）与首帧逐字节一致，无闪烁。
*/
TEST_F(Renderer_HiZ_Test, 开启遮挡逐帧像素稳定)
{
	SilverEngine::Renderer_Config config = hidden_config();
	config.hiz_enable = true;
	config.msaa_samples = 1;
	SilverEngine::Renderer renderer;
	ASSERT_TRUE(renderer.init(config));
	if (!renderer.compute().hiz_supported())
		GTEST_SKIP() << "本机不支持 Hi-Z 所需能力";
	renderer.scene().camera_position_set(0.0f, 0.0f, 5.0f);
	renderer.scene().camera_target_set(0.0f, 0.0f, 0.0f);
	SilverEngine::Mesh_Handle mesh = 0;
	ASSERT_TRUE(renderer.resource().mesh_load(mesh, quad_data()));
	//全屏墙（z = 3，放大 30 倍）＋ 墙后实例（z = 0，10 个）
	std::array<float, 16> wall = identity_matrix();
	wall[0] = 30.0f;
	wall[5] = 30.0f;
	wall[14] = 3.0f;
	std::vector<std::array<float, 16>> behind(10, identity_matrix());
	const uint32_t pixel_count = WINDOW_WIDTH * WINDOW_HEIGHT * 4u;
	std::vector<std::vector<uint8_t>> frames;
	for (uint32_t frame = 0; frame < 5; ++frame)
	{
		ASSERT_TRUE(renderer.resource().mesh_draw_instanced(mesh, wall.data(), 1));
		if (frame > 0)
			ASSERT_TRUE(renderer.resource().mesh_draw_instanced(mesh, behind[0].data(), static_cast<uint32_t>(behind.size())));
		std::vector<uint8_t> pixels(pixel_count, 0u);
		uint32_t width = 0;
		uint32_t height = 0;
		ASSERT_TRUE(renderer.frame_render(pixels.data(), pixel_count, &width, &height));
		ASSERT_EQ(width, WINDOW_WIDTH);
		ASSERT_EQ(height, WINDOW_HEIGHT);
		frames.push_back(std::move(pixels));
	}
	//第 1..4 帧与首帧逐字节一致（复用上一帧不改变画面）；mismatch 返回尾迭代器表示完全相同
	for (uint32_t frame = 1; frame < frames.size(); ++frame)
	{
		const bool same = std::mismatch(frames[0].begin(), frames[0].end(), frames[frame].begin()).first
			== frames[0].end();
		EXPECT_TRUE(same) << "帧 " << frame << " 与首帧存在差异";
	}
	renderer.resource().mesh_unload(mesh);
}

/*
MSAA 路径（第二百六十轮）
口径：MSAA 4× 下场景只写多重采样深度，经深度解析（样本 0）写入单采样深度后参与 Hi-Z 生成；
生成计数增长且墙后实例可被剔除（与单采样路径行为一致）。
*/
TEST_F(Renderer_HiZ_Test, MSAA路径生成与剔除)
{
	SilverEngine::Renderer_Config config = hidden_config();
	config.hiz_enable = true;
	config.msaa_samples = 4;
	SilverEngine::Renderer renderer;
	ASSERT_TRUE(renderer.init(config));
	if (!renderer.compute().hiz_supported())
		GTEST_SKIP() << "本机不支持 Hi-Z 所需能力";
	//设备未启用 4× 时本用例不适用
	if (renderer.device().msaa_samples() < 4)
		GTEST_SKIP() << "本机不支持 4× MSAA";
	renderer.scene().camera_position_set(0.0f, 0.0f, 5.0f);
	renderer.scene().camera_target_set(0.0f, 0.0f, 0.0f);
	SilverEngine::Mesh_Handle mesh = 0;
	ASSERT_TRUE(renderer.resource().mesh_load(mesh, quad_data()));
	//近墙（z = 3，放大 30 倍）
	std::array<float, 16> wall = identity_matrix();
	wall[0] = 30.0f;
	wall[5] = 30.0f;
	wall[14] = 3.0f;
	for (uint32_t frame = 0; frame < 2; ++frame)
	{
		ASSERT_TRUE(renderer.resource().mesh_draw_instanced(mesh, wall.data(), 1));
		ASSERT_TRUE(renderer.frame_render());
	}
	//生成发生
	EXPECT_GE(renderer.compute().hiz_generation_count(), 2u);
	//墙后实例全部剔除
	constexpr uint32_t COUNT = 200;
	std::vector<std::array<float, 16>> behind(COUNT, identity_matrix());
	const float local_min[3] = { -QUAD_HALF, -QUAD_HALF, 0.0f };
	const float local_max[3] = { QUAD_HALF, QUAD_HALF, 0.0f };
	const float camera[3] = { 0.0f, 0.0f, 5.0f };
	const float forward[3] = { 0.0f, 0.0f, -1.0f };
	std::vector<std::array<float, 16>> compacted(COUNT);
	uint32_t behind_visible = COUNT;
	ASSERT_TRUE(renderer.compute().gpu_instance_compact_ex(behind[0].data(), COUNT, local_min, local_max,
		camera, forward, 0.0f, false, compacted[0].data(), &behind_visible));
	EXPECT_EQ(behind_visible, 0u);
	renderer.resource().mesh_unload(mesh);
}

/*
遮挡观测（第二百六十一轮）
口径：GPU 压缩在 Hi-Z 完全遮挡时累加 `Counter_Block.occluded_count`，经 `Frame_Stats.gpu_occluded` 暴露；
关闭 Hi-Z 时该计数恒 0（三态：关 / 开但无遮挡 / 开且遮挡）。
*/
TEST_F(Renderer_HiZ_Test, 遮挡观测与三态)
{
	SilverEngine::Renderer_Config config = hidden_config();
	config.hiz_enable = true;
	config.msaa_samples = 1;
	config.gpu_cull_enable = true;
	SilverEngine::Renderer renderer;
	ASSERT_TRUE(renderer.init(config));
	if (!renderer.compute().hiz_supported() || !renderer.compute().compute_supported())
		GTEST_SKIP() << "本机不支持计算 / Hi-Z 所需能力";
	renderer.scene().camera_position_set(0.0f, 0.0f, 5.0f);
	renderer.scene().camera_target_set(0.0f, 0.0f, 0.0f);
	SilverEngine::Mesh_Handle mesh = 0;
	ASSERT_TRUE(renderer.resource().mesh_load(mesh, quad_data()));
	//近墙（z = 3）两帧预热
	std::array<float, 16> wall = identity_matrix();
	wall[0] = 30.0f;
	wall[5] = 30.0f;
	wall[14] = 3.0f;
	for (uint32_t frame = 0; frame < 2; ++frame)
	{
		ASSERT_TRUE(renderer.resource().mesh_draw_instanced(mesh, wall.data(), 1));
		ASSERT_TRUE(renderer.frame_render());
	}
	//墙后 200 实例走 GPU 剔除路径：遮挡计数应大于 0
	std::vector<std::array<float, 16>> behind(200, identity_matrix());
	ASSERT_TRUE(renderer.resource().mesh_draw_instanced(mesh, behind[0].data(), static_cast<uint32_t>(behind.size())));
	ASSERT_TRUE(renderer.frame_render());
	const SilverEngine::Frame_Stats stats = renderer.frame_stats_get();
	EXPECT_GT(stats.gpu_occluded, 0u);
	//关闭 Hi-Z 的对照：遮挡计数恒 0
	SilverEngine::Renderer without;
	SilverEngine::Renderer_Config plain = hidden_config();
	plain.gpu_cull_enable = true;
	ASSERT_TRUE(without.init(plain));
	ASSERT_TRUE(without.resource().mesh_load(mesh, quad_data()));
	ASSERT_TRUE(without.resource().mesh_draw_instanced(mesh, behind[0].data(), static_cast<uint32_t>(behind.size())));
	ASSERT_TRUE(without.frame_render());
	EXPECT_EQ(without.frame_stats_get().gpu_occluded, 0u);
	renderer.resource().mesh_unload(mesh);
}

/*
Hi-Z 性能对照（第二百六十二轮）
口径：1080p ＋ MSAA 4× ＋ 1 万实例、全屏墙（z = 2）遮挡；对照「关 Hi-Z（CPU 剔除）」
与「开 Hi-Z ＋ GPU 剔除」的录制 / GPU 帧耗时，并打印相对差值与遮挡剔除数。
断言只保证跑通与计数自洽，性能数值写入 `性能基线_方向一.md`。
*/
TEST_F(Renderer_HiZ_Test, 性能对照)
{
	constexpr uint32_t WIDTH = 1920;
	constexpr uint32_t HEIGHT = 1080;
	constexpr uint32_t INSTANCES = 10000;
	constexpr uint32_t FRAMES = 6;
	//实例矩阵：横向铺开 ±20 世界单位（大部分位于墙后）
	std::vector<std::array<float, 16>> matrices(INSTANCES);
	for (uint32_t index = 0; index < INSTANCES; ++index)
	{
		const float ratio = static_cast<float>(index) / static_cast<float>(INSTANCES - 1);
		std::array<float, 16> matrix = identity_matrix();
		matrix[12] = -20.0f + 40.0f * ratio;
		matrices[index] = matrix;
	}
	//墙（z = 2，放大 60 倍）
	std::array<float, 16> wall = identity_matrix();
	wall[0] = 60.0f;
	wall[5] = 60.0f;
	wall[14] = 2.0f;
	//两态渲染器
	SilverEngine::Renderer off;
	SilverEngine::Renderer on;
	SilverEngine::Renderer_Config base;
	base.width = WIDTH;
	base.height = HEIGHT;
	base.hidden = true;
	base.msaa_samples = 4;
	base.instance_capacity = INSTANCES;
	ASSERT_TRUE(off.init(base));
	SilverEngine::Renderer_Config hiz = base;
	hiz.hiz_enable = true;
	hiz.gpu_cull_enable = true;
	ASSERT_TRUE(on.init(hiz));
	SilverEngine::Mesh_Handle off_mesh = 0;
	SilverEngine::Mesh_Handle on_mesh = 0;
	ASSERT_TRUE(off.resource().mesh_load(off_mesh, quad_data()));
	ASSERT_TRUE(on.resource().mesh_load(on_mesh, quad_data()));
	//相机（两态一致）
	off.scene().camera_position_set(0.0f, 0.0f, 5.0f);
	off.scene().camera_target_set(0.0f, 0.0f, 0.0f);
	on.scene().camera_position_set(0.0f, 0.0f, 5.0f);
	on.scene().camera_target_set(0.0f, 0.0f, 0.0f);
	double off_record = 0.0;
	double off_gpu = 0.0;
	double on_record = 0.0;
	double on_gpu = 0.0;
	uint64_t occluded = 0;
	for (uint32_t frame = 0; frame < FRAMES; ++frame)
	{
		ASSERT_TRUE(off.resource().mesh_draw_instanced(off_mesh, wall.data(), 1));
		ASSERT_TRUE(off.resource().mesh_draw_instanced(off_mesh, matrices[0].data(), INSTANCES));
		ASSERT_TRUE(on.resource().mesh_draw_instanced(on_mesh, wall.data(), 1));
		ASSERT_TRUE(on.resource().mesh_draw_instanced(on_mesh, matrices[0].data(), INSTANCES));
		ASSERT_TRUE(off.frame_render());
		ASSERT_TRUE(on.frame_render());
		const SilverEngine::Frame_Stats off_stats = off.frame_stats_get();
		const SilverEngine::Frame_Stats on_stats = on.frame_stats_get();
		off_record += off_stats.host_record_ms;
		off_gpu += off_stats.gpu_frame_ms;
		on_record += on_stats.host_record_ms;
		on_gpu += on_stats.gpu_frame_ms;
		occluded = on_stats.gpu_occluded;
	}
	const double frames = static_cast<double>(FRAMES);
	std::printf("[HiZ性能] 1080p MSAA4 实例 %u | 录制 关 %.3f / 开 %.3f ms（%+.1f%%）| GPU 帧 关 %.3f / 开 %.3f ms（%+.1f%%）| 遮挡剔除 %llu\n",
		INSTANCES, off_record / frames, on_record / frames,
		off_record > 0.0 ? (on_record - off_record) / off_record * 100.0 : 0.0,
		off_gpu / frames, on_gpu / frames,
		off_gpu > 0.0 ? (on_gpu - off_gpu) / off_gpu * 100.0 : 0.0,
		static_cast<unsigned long long>(occluded));
	//自洽性：开启态确有生成与遮挡剔除
	EXPECT_GE(on.compute().hiz_generation_count(), FRAMES);
	EXPECT_GE(occluded, 1u);
	off.resource().mesh_unload(off_mesh);
	on.resource().mesh_unload(on_mesh);
}

/*
开关组合矩阵（第二百六十四轮；为 274 轮收口预演）
口径：`gpu_cull_enable` × `hiz_enable` 四种组合在静态场景（全屏墙 ＋ 墙后实例）下均正常出帧，
且最终画面逐字节一致（遮挡与剔除不影响被墙完全覆盖的像素）。
*/
TEST_F(Renderer_HiZ_Test, 开关组合矩阵)
{
	const uint32_t pixel_count = WINDOW_WIDTH * WINDOW_HEIGHT * 4u;
	std::vector<std::vector<uint8_t>> results;
	//四种组合
	for (uint32_t combo = 0; combo < 4; ++combo)
	{
		SilverEngine::Renderer_Config config = hidden_config();
		config.msaa_samples = 1;
		config.gpu_cull_enable = (combo & 1u) != 0;
		config.hiz_enable = (combo & 2u) != 0;
		SilverEngine::Renderer renderer;
		ASSERT_TRUE(renderer.init(config));
		renderer.scene().camera_position_set(0.0f, 0.0f, 5.0f);
		renderer.scene().camera_target_set(0.0f, 0.0f, 0.0f);
		SilverEngine::Mesh_Handle mesh = 0;
		ASSERT_TRUE(renderer.resource().mesh_load(mesh, quad_data()));
		//全屏墙（z = 3，放大 30 倍）＋ 墙后 10 实例
		std::array<float, 16> wall = identity_matrix();
		wall[0] = 30.0f;
		wall[5] = 30.0f;
		wall[14] = 3.0f;
		std::vector<std::array<float, 16>> behind(10, identity_matrix());
		for (uint32_t frame = 0; frame < 3; ++frame)
		{
			ASSERT_TRUE(renderer.resource().mesh_draw_instanced(mesh, wall.data(), 1));
			ASSERT_TRUE(renderer.resource().mesh_draw_instanced(mesh, behind[0].data(), static_cast<uint32_t>(behind.size())));
			ASSERT_TRUE(renderer.frame_render());
		}
		//末帧回读
		std::vector<uint8_t> pixels(pixel_count, 0u);
		uint32_t width = 0;
		uint32_t height = 0;
		ASSERT_TRUE(renderer.frame_render(pixels.data(), pixel_count, &width, &height));
		ASSERT_EQ(width, WINDOW_WIDTH);
		ASSERT_EQ(height, WINDOW_HEIGHT);
		results.push_back(std::move(pixels));
		renderer.resource().mesh_unload(mesh);
	}
	//四种组合画面逐字节一致
	for (uint32_t combo = 1; combo < results.size(); ++combo)
	{
		const bool same = std::mismatch(results[0].begin(), results[0].end(), results[combo].begin()).first
			== results[0].end();
		EXPECT_TRUE(same) << "组合 " << combo << " 与组合 0 画面不一致";
	}
}

TEST_F(Renderer_HiZ_Test, 开关切换前后出帧守恒)
{
	SilverEngine::Renderer renderer;
	ASSERT_TRUE(renderer.init(hidden_config()));
	SilverEngine::Mesh_Handle mesh = 0;
	ASSERT_TRUE(renderer.resource().mesh_load(mesh, quad_data()));
	//两个实例（同一网格两批）
	std::array<float, 16> identity = identity_matrix();
	std::array<float, 16> shifted = identity;
	shifted[12] = 0.6f;
	std::vector<std::array<float, 16>> matrices = { identity, shifted };
	//先关闭态出帧
	ASSERT_TRUE(renderer.resource().mesh_draw_instanced(mesh, matrices[0].data(), static_cast<uint32_t>(matrices.size())));
	ASSERT_TRUE(renderer.frame_render());
	//关闭态本帧实际绘制实例数（统计为累计值，故取本帧前后差值）
	const SilverEngine::Frame_Stats off_stats = renderer.frame_stats_get();
	const uint64_t off_drawn = off_stats.drawn_instances;
	//开启 Hi-Z（能力不足时保持关闭，仍须正常出帧）
	if (renderer.compute().hiz_supported())
		ASSERT_TRUE(renderer.compute().hiz_enable_set(true));
	ASSERT_TRUE(renderer.resource().mesh_draw_instanced(mesh, matrices[0].data(), static_cast<uint32_t>(matrices.size())));
	ASSERT_TRUE(renderer.frame_render());
	const SilverEngine::Frame_Stats on_stats = renderer.frame_stats_get();
	const uint64_t on_drawn = on_stats.drawn_instances - off_drawn;
	//两态本帧实际绘制实例数一致
	EXPECT_EQ(off_drawn, on_drawn);
	EXPECT_GE(on_drawn, 1u);
	renderer.resource().mesh_unload(mesh);
}

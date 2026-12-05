/*
渲染后处理反射测试（第一百六十七轮 · 屏幕空间反射）
覆盖：强度 0 原样输出（与直通逐通道差 ≤ 2）/ 强度 1 在斜置镜面上出现反射差异 / 未初始化设置无副作用。
口径：场景为「绕 X 轴 −30° 的镜面四边形（下前方）＋ 沿反射方向悬在其上方的小立方体」；
      镜面法线 (0, 0.5, 0.87)，反射射线朝相机上方走并在屏幕内命中立方体，
      取样颜色与镜面自身明暗不同，故断言差异像素数（结构性），不做逐字节比对。
      通道序无关：只比较逐通道最大差与像素计数，不假定 R/G/B 顺序。
*/
#include "渲染后处理链测试辅助.h"
#include "测试辅助/渲染测试辅助.h"

namespace
{
	//镜面：绕 X 轴 −30° 的四边形（放大 3 倍、下移 0.6、后移 0.4；列主序矩阵）
	std::array<float, 16> mirror_matrix(void)
	{
		//旋转 −30° 的正余弦
		const float cosine = 0.8660254f;
		const float sine = -0.5f;
		//缩放系数
		const float scale = 3.0f;
		return {
			scale, 0.0f, 0.0f, 0.0f,
			0.0f, cosine * scale, sine * scale, 0.0f,
			0.0f, -sine * scale, cosine * scale, 0.0f,
			0.0f, -0.6f, -0.4f, 1.0f,
		};
	}

	//目标立方体：沿镜面反射方向（0, 0.8, 0.6）悬在上方
	std::array<float, 16> target_matrix(void)
	{
		return {
			1.0f, 0.0f, 0.0f, 0.0f,
			0.0f, 1.0f, 0.0f, 0.0f,
			0.0f, 0.0f, 1.0f, 0.0f,
			0.0f, 1.1f, 0.9f, 1.0f,
		};
	}

	//登记「镜面 ＋ 目标」两侧几何（每帧重新登记，避免被上一帧消费）
	void scene_mirror(SilverEngine::Renderer& renderer, SilverEngine::Mesh_Handle mirror, SilverEngine::Mesh_Handle target)
	{
		const std::array<float, 16> mirror_position = mirror_matrix();
		const std::array<float, 16> target_position = target_matrix();
		ASSERT_TRUE(renderer.resource().mesh_draw(mirror, mirror_position.data()));
		ASSERT_TRUE(renderer.resource().mesh_draw(target, target_position.data()));
	}

	//统计两帧之间逐通道差达到 threshold 的像素数（通道序无关）
	uint32_t differing_pixels(const std::vector<uint8_t>& left, const std::vector<uint8_t>& right, int threshold)
	{
		uint32_t count = 0;
		for (uint32_t y = 0; y < WINDOW_HEIGHT; ++y)
			for (uint32_t x = 0; x < WINDOW_WIDTH; ++x)
			{
				std::array<uint8_t, 4> a = pixel_get(left, x, y);
				std::array<uint8_t, 4> b = pixel_get(right, x, y);
				//逐通道比较（前三个通道）
				int maximum = 0;
				for (std::size_t index = 0; index < 3; ++index)
				{
					int delta = static_cast<int>(a[index]) - static_cast<int>(b[index]);
					if (delta < 0)
						delta = -delta;
					if (delta > maximum)
						maximum = delta;
				}
				if (maximum >= threshold)
					++count;
			}
		return count;
	}

	//准备「目标组 ＋ 单级后处理 ＋ 镜面 / 立方体」并渲染一帧（edge < 0 表示不设边缘宽度）
	std::vector<uint8_t> render_with(const char* shader, const std::array<float, 4>& params,
		float edge = -1.0f)
	{
		SilverEngine::Renderer renderer;
		EXPECT_TRUE(renderer.init(hidden_config()));
		uint64_t scene_target = 0;
		EXPECT_TRUE(renderer.resource().render_target_create(scene_target, renderer.device().extent_width(), renderer.device().extent_height()));
		uint64_t pass = post_pipeline_register(renderer, shader);
		EXPECT_NE(pass, 0u);
		//链先于 present_set 设置（与既有遮蔽用例同序）
		EXPECT_TRUE(renderer.device().post_chain_set(&pass, 1));
		renderer.device().post_stage_param4_set(0, params[0], params[1], params[2], params[3]);
		//边缘淡出宽度（第三百七十七轮；仅反射级读取第三组推送的 x 分量）
		if (edge >= 0.0f)
			renderer.device().post_stage_color4_set(0, edge, 0.0f, 0.0f, 0.0f);
		renderer.device().render_target_present_set(scene_target);
		SilverEngine::Mesh_Handle mirror = 0;
		EXPECT_TRUE(renderer.resource().mesh_load(mirror, quad_data()));
		SilverEngine::Mesh_Handle target = 0;
		EXPECT_TRUE(renderer.resource().mesh_cube_load(target, 0.4f));
		scene_mirror(renderer, mirror, target);
		std::vector<uint8_t> pixels(pixel_bytes());
		EXPECT_TRUE(renderer.frame_render(pixels.data(), static_cast<uint32_t>(pixels.size())));
		renderer.resource().mesh_unload(mirror);
		renderer.resource().mesh_unload(target);
		renderer.resource().pipeline_unload(pass);
		renderer.resource().render_target_destroy(scene_target);
		return pixels;
	}
}

//强度 0 时反射阶段原样输出：与直通画面逐通道差不超过 2
TEST_F(Renderer_Post_Chain_Test, 反射强度为零原样输出)
{
	SilverEngine::Renderer probe;
	ASSERT_TRUE(probe.init(hidden_config()));
	if (!probe.compute().readback_supported())
		GTEST_SKIP() << "本机交换链图像不具备传输源用法";

	std::vector<uint8_t> reference = render_with("后处理.frag.spv", { 0.0f, 0.0f, 0.0f, 0.0f });
	std::vector<uint8_t> disabled = render_with("屏幕空间反射.frag.spv", { 0.0f, 0.5f, 8.0f, 1.0f });
	int difference = max_channel_diff(reference, disabled);
	RecordProperty("ssr_disabled_max_diff", difference);
	EXPECT_LE(difference, 2) << "强度 0 未原样输出（最大差 " << difference << "）";
}

/*
强度 1 时镜面出现反射（第一百六十七轮）
口径：镜面与目标立方体同时入画；反射射线在屏幕空间命中立方体，
      断言差异像素数 > 20 且不超过画面四成（避免整体破坏）。
*/
TEST_F(Renderer_Post_Chain_Test, 反射在镜面上产生差异)
{
	std::vector<uint8_t> reference = render_with("后处理.frag.spv", { 0.0f, 0.0f, 0.0f, 0.0f });
	std::vector<uint8_t> reflected = render_with("屏幕空间反射.frag.spv", { 1.0f, 0.5f, 8.0f, 1.0f });
	uint32_t changes = differing_pixels(reflected, reference, 8);
	RecordProperty("ssr_changed_pixels", static_cast<int>(changes));
	EXPECT_GT(changes, 20u) << "反射未在画面上产生可见差异";
	EXPECT_LT(changes, WINDOW_WIDTH * WINDOW_HEIGHT * 2 / 5) << "反射改变了过多像素（疑似整体替换）";
}

//未初始化设置无副作用
TEST_F(Renderer_Post_Chain_Test, 反射未初始化设置无副作用)
{
	SilverEngine::Renderer renderer;
	renderer.device().post_stage_param4_set(0, 1.0f, 0.5f, 8.0f, 1.0f);
	renderer.device().post_chain_set(nullptr, 0);
	SUCCEED();
}

/*
反射边缘淡出宽度可配（第三百七十七轮）
口径：屏幕空间反射的「屏幕边缘淡出」宽度由第三组推送的 x 分量控制，未设置（≤ 0）回落 0.15。
1. 未设置与显式 0.15 两帧逐通道差 ≤ 2（回落口径与旧行为一致）；
2. 极窄（0.001，几乎不淡出）与加宽（0.4）两帧在画面上存在差异（参数生效）。
*/
TEST_F(Renderer_Post_Chain_Test, 反射边缘淡出宽度可配)
{
	std::vector<uint8_t> unset = render_with("屏幕空间反射.frag.spv", { 1.0f, 0.5f, 8.0f, 1.0f });
	std::vector<uint8_t> default_width = render_with("屏幕空间反射.frag.spv", { 1.0f, 0.5f, 8.0f, 1.0f }, 0.15f);
	std::vector<uint8_t> narrow = render_with("屏幕空间反射.frag.spv", { 1.0f, 0.5f, 8.0f, 1.0f }, 0.001f);
	std::vector<uint8_t> wide = render_with("屏幕空间反射.frag.spv", { 1.0f, 0.5f, 8.0f, 1.0f }, 0.4f);
	//回落口径：未设置与显式默认宽度一致
	int default_diff = max_channel_diff(unset, default_width);
	RecordProperty("ssr_edge_default_diff", default_diff);
	EXPECT_LE(default_diff, 2) << "未设置边缘宽度未回落默认 0.15（最大差 " << default_diff << "）";
	//参数生效：极窄与加宽之间存在差异
	uint32_t changed = differing_pixels(narrow, wide, 2);
	RecordProperty("ssr_edge_changed_pixels", static_cast<int>(changed));
	std::cout << "[反射边缘] 极窄 vs 加宽 差异像素=" << changed << std::endl;
	EXPECT_GT(changed, 0u) << "边缘淡出宽度参数未生效";
}

/*
反向外扩描边测试（L2 隐藏窗口 + 像素回读；第二百二十八轮）
覆盖：默认关闭（只登记主体项、画面无描边色）；开启后额外登记描边项且轮廓出现描边色；
      outline_clear 复位；宽度与颜色非法值归一（负值 / 超界 / 非有限值）。
断言对 BGRA / RGBA 通道序无关（只用「最大通道 ≥ 200 且次小通道 ≤ 30」判定纯红描边色）。
*/
#include <gtest/gtest.h>


//获取渲染器门面（含外扩描边接口）
#include "Engine/EngineRenderer/src/render/Renderer/渲染器.h"
#include "测试辅助/渲染测试辅助.h"

namespace
{
	//窗口尺寸（与回读断言配套）
	constexpr uint32_t WINDOW_WIDTH = 64;
	constexpr uint32_t WINDOW_HEIGHT = 36;

	//构造隐藏窗口配置
	SilverEngine::Renderer_Config hidden_config(void)
	{
		return byjy_render_test::hidden_config(WINDOW_WIDTH, WINDOW_HEIGHT);
	}

	//本帧像素字节数（RGBA8 紧排）
	inline uint32_t pixel_bytes(void)
	{
		return byjy_render_test::pixel_bytes(WINDOW_WIDTH, WINDOW_HEIGHT);
	}

	//取指定像素的四个字节
	inline std::array<uint8_t, 4> pixel_get(const std::vector<uint8_t>& pixels, uint32_t x, uint32_t y)
	{
		return byjy_render_test::pixel_get(pixels, x, y, WINDOW_WIDTH);
	}

	/*
	统计「纯红」像素数（容差口径）
	纯红描边输出为 (255, 0, 0)；排序后「最大通道 ≥ 200 且次小通道 ≤ 30」即命中，
	故与 BGRA / RGBA 通道序无关，且能排除清屏色（sRGB 下最小通道约 63）与灰白几何。
	*/
	uint32_t red_count(const std::vector<uint8_t>& pixels)
	{
		uint32_t count = 0;
		for (std::size_t offset = 0; offset + 3 < pixels.size(); offset += 4)
		{
			std::array<uint8_t, 4> channels = { pixels[offset], pixels[offset + 1], pixels[offset + 2], pixels[offset + 3] };
			std::sort(channels.begin(), channels.end());
			//最大通道足够亮、次小通道足够暗即为纯色（红 / 蓝 / 绿任一单通道高亮）
			if (channels[3] >= 200 && channels[1] <= 30)
				++count;
		}
		return count;
	}

	//取指定行上「左侧连续纯红像素」的个数（描边环的横向厚度；第二百三十轮）
	uint32_t red_run_left(const std::vector<uint8_t>& pixels, uint32_t y)
	{
		uint32_t run = 0;
		//自左向右扫描，遇到首个纯红像素后开始计数，遇到非纯红即结束
		bool started = false;
		for (uint32_t x = 0; x < WINDOW_WIDTH; ++x)
		{
			std::array<uint8_t, 4> channels = pixel_get(pixels, x, y);
			std::sort(channels.begin(), channels.end());
			const bool is_red = channels[3] >= 200 && channels[1] <= 30;
			if (is_red)
			{
				started = true;
				++run;
			}
			else if (started)
				break;
		}
		return run;
	}
}

//反向外扩描边测试夹具
class Renderer_Outline_Test : public ::testing::Test
{
};

//默认关闭：只登记一个主体项，画面无描边色
TEST_F(Renderer_Outline_Test, 默认关闭不登记描边项)
{
	SilverEngine::Renderer renderer;
	ASSERT_TRUE(renderer.init(hidden_config()));
	if (!renderer.compute().readback_supported())
		GTEST_SKIP() << "本机交换链图像不具备传输源用法";
	//默认外扩宽度为 0
	EXPECT_EQ(renderer.scene().outline_width(), 0.0f);
	//加载立方体并登记绘制
	SilverEngine::Mesh_Handle cube = 0;
	ASSERT_TRUE(renderer.resource().mesh_cube_load(cube, 0.5f));
	ASSERT_TRUE(renderer.resource().mesh_draw(cube, nullptr));
	std::vector<uint8_t> pixels(pixel_bytes());
	ASSERT_TRUE(renderer.frame_render(pixels.data(), static_cast<uint32_t>(pixels.size())));
	//关闭时只登记主体项
	EXPECT_EQ(renderer.frame_stats_get().last_draw_items, 1u);
	//画面不含纯色（描边色）像素
	EXPECT_EQ(red_count(pixels), 0u);
	renderer.resource().mesh_unload(cube);
}

//开启后：额外登记一条描边项，轮廓出现描边色；outline_clear 后恢复
TEST_F(Renderer_Outline_Test, 开启后轮廓出现描边色)
{
	SilverEngine::Renderer renderer;
	ASSERT_TRUE(renderer.init(hidden_config()));
	if (!renderer.compute().readback_supported())
		GTEST_SKIP() << "本机交换链图像不具备传输源用法";
	//加载立方体
	SilverEngine::Mesh_Handle cube = 0;
	ASSERT_TRUE(renderer.resource().mesh_cube_load(cube, 0.5f));

	//第一帧：开启 0.5 世界单位外扩 ＋ 纯红描边
	const float red[3] = { 1.0f, 0.0f, 0.0f };
	renderer.scene().outline_set(0.5f, red);
	EXPECT_NEAR(renderer.scene().outline_width(), 0.5f, 1e-6f);
	ASSERT_TRUE(renderer.resource().mesh_draw(cube, nullptr));
	std::vector<uint8_t> outline_pixels(pixel_bytes());
	ASSERT_TRUE(renderer.frame_render(outline_pixels.data(), static_cast<uint32_t>(outline_pixels.size())));
	//描边项 ＋ 主体项各一
	EXPECT_EQ(renderer.frame_stats_get().last_draw_items, 2u);
	//轮廓处应出现成片纯红像素
	EXPECT_GT(red_count(outline_pixels), 20u) << "外扩描边未产生可见轮廓";

	//第二帧：关闭描边，描边项消失且画面无描边色
	renderer.scene().outline_clear();
	ASSERT_TRUE(renderer.resource().mesh_draw(cube, nullptr));
	std::vector<uint8_t> plain_pixels(pixel_bytes());
	ASSERT_TRUE(renderer.frame_render(plain_pixels.data(), static_cast<uint32_t>(plain_pixels.size())));
	EXPECT_EQ(renderer.frame_stats_get().last_draw_items, 1u);
	EXPECT_EQ(red_count(plain_pixels), 0u);
	renderer.resource().mesh_unload(cube);
}

//宽度与颜色归一：负值 / 超界 / 非有限值
TEST_F(Renderer_Outline_Test, 宽度与颜色非法值归一)
{
	SilverEngine::Renderer renderer;
	ASSERT_TRUE(renderer.init(hidden_config()));
	//负宽度按 0（关闭）
	renderer.scene().outline_set(-0.5f, nullptr);
	EXPECT_EQ(renderer.scene().outline_width(), 0.0f);
	//非有限宽度按 0
	renderer.scene().outline_set(std::numeric_limits<float>::quiet_NaN(), nullptr);
	EXPECT_EQ(renderer.scene().outline_width(), 0.0f);
	//超界宽度钳到 1
	const float over[3] = { 2.0f, -1.0f, 0.5f };
	renderer.scene().outline_set(2.0f, over);
	EXPECT_NEAR(renderer.scene().outline_width(), 1.0f, 1e-6f);
	//颜色逐分量钳到 [0, 1]（非有限值按 0）
	float color[3] = { -1.0f, -1.0f, -1.0f };
	renderer.scene().outline_color(color);
	EXPECT_NEAR(color[0], 1.0f, 1e-6f);
	EXPECT_NEAR(color[1], 0.0f, 1e-6f);
	EXPECT_NEAR(color[2], 0.5f, 1e-6f);
}

/*
视距补偿（第二百三十轮）：同一宽度下，远处物体的轮廓像素厚度应与近处接近
不做补偿时，宽度是固定世界单位，投影到屏幕的像素厚度会随距离成反比缩小（4 倍远处只剩 1/4）。
*/
TEST_F(Renderer_Outline_Test, 描边宽度按视距补偿)
{
	SilverEngine::Renderer renderer;
	ASSERT_TRUE(renderer.init(hidden_config()));
	if (!renderer.compute().readback_supported())
		GTEST_SKIP() << "本机交换链图像不具备传输源用法";
	//加载球体（球面法线连续，外扩轮廓在各方向一致，便于测量厚度）与纯红描边
	SilverEngine::Mesh_Handle sphere = 0;
	ASSERT_TRUE(renderer.resource().mesh_sphere_load(sphere, 0.5f, 24, 16));
	const float red[3] = { 1.0f, 0.0f, 0.0f };
	renderer.scene().outline_set(1.0f, red);

	//近处（相机距原点 3 单位，即补偿参考距离）
	renderer.scene().camera_position_set(0.0f, 0.0f, 3.0f);
	renderer.scene().camera_target_set(0.0f, 0.0f, 0.0f);
	ASSERT_TRUE(renderer.resource().mesh_draw(sphere, nullptr));
	std::vector<uint8_t> near_pixels(pixel_bytes());
	ASSERT_TRUE(renderer.frame_render(near_pixels.data(), static_cast<uint32_t>(near_pixels.size())));
	uint32_t near_thickness = red_run_left(near_pixels, WINDOW_HEIGHT / 2);

	//远处（相机距原点 12 单位，补偿后屏幕厚度应与近处接近）
	renderer.scene().camera_position_set(0.0f, 0.0f, 12.0f);
	renderer.scene().camera_target_set(0.0f, 0.0f, 0.0f);
	ASSERT_TRUE(renderer.resource().mesh_draw(sphere, nullptr));
	std::vector<uint8_t> far_pixels(pixel_bytes());
	ASSERT_TRUE(renderer.frame_render(far_pixels.data(), static_cast<uint32_t>(far_pixels.size())));
	uint32_t far_thickness = red_run_left(far_pixels, WINDOW_HEIGHT / 2);

	//近处厚度至少 2 像素（确认描边确实出现）
	EXPECT_GE(near_thickness, 2u) << "近处未检出描边";
	//远近厚度相差不超过 1.6 倍（补偿有效；未补偿时 4 倍距离会差约 4 倍）
	EXPECT_GE(far_thickness, 2u) << "远处未检出描边（补偿可能失效）";
	const float ratio = static_cast<float>(far_thickness) / static_cast<float>(near_thickness);
	EXPECT_GT(ratio, 1.0f / 1.6f) << "远近描边厚度比过小：" << near_thickness << " vs " << far_thickness;
	EXPECT_LT(ratio, 1.6f) << "远近描边厚度比过大：" << near_thickness << " vs " << far_thickness;
	renderer.resource().mesh_unload(sphere);
}

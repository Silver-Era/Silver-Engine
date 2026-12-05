/*
渲染 UI 安全区测试（第九百八十九轮）
覆盖：安全区四边存取与负值夹紧、流式排列内缩、与排列内边距叠加、网格区域内缩。
*/
#include <gtest/gtest.h>

#include "Engine/EngineRenderer/src/render/UI/用户界面.h"

//游戏引擎命名空间
using namespace SilverEngine;

namespace
{
	//构造空帧
	Input_Frame idle_frame(void)
	{
		Input_Frame input{};
		input.window_width = 320;
		input.window_height = 180;
		return input;
	}
}

//渲染 UI 安全区测试夹具
class Renderer_Ui_Safe_Area_Test : public ::testing::Test
{
};

//安全区存取、负值夹紧与未知句柄
TEST_F(Renderer_Ui_Safe_Area_Test, 存取与夹紧)
{
	Ui_Context ui;
	const Ui_Handle host = ui.panel_create(ui.root_get(),
		Ui_Rect{ 20.0f, 20.0f, 200.0f, 100.0f }, Ui_Color{ 0.1f, 0.1f, 0.1f, 1.0f });
	ASSERT_NE(host, 0u);

	//默认全零
	float left = 9.0f, top = 9.0f, right = 9.0f, bottom = 9.0f;
	ASSERT_TRUE(ui.safe_area_get(host, left, top, right, bottom));
	EXPECT_FLOAT_EQ(left, 0.0f);
	EXPECT_FLOAT_EQ(top, 0.0f);
	EXPECT_FLOAT_EQ(right, 0.0f);
	EXPECT_FLOAT_EQ(bottom, 0.0f);

	//正常设置
	ASSERT_TRUE(ui.safe_area_set(host, 10.0f, 6.0f, 20.0f, 4.0f));
	ASSERT_TRUE(ui.safe_area_get(host, left, top, right, bottom));
	EXPECT_FLOAT_EQ(left, 10.0f);
	EXPECT_FLOAT_EQ(top, 6.0f);
	EXPECT_FLOAT_EQ(right, 20.0f);
	EXPECT_FLOAT_EQ(bottom, 4.0f);

	//负值按 0
	ASSERT_TRUE(ui.safe_area_set(host, -5.0f, -1.0f, 0.0f, 0.0f));
	ASSERT_TRUE(ui.safe_area_get(host, left, top, right, bottom));
	EXPECT_FLOAT_EQ(left, 0.0f);
	EXPECT_FLOAT_EQ(top, 0.0f);

	//未知句柄：设置失败、读取失败且输出清零
	EXPECT_FALSE(ui.safe_area_set(9999u, 1.0f, 1.0f, 1.0f, 1.0f));
	left = 9.0f;
	EXPECT_FALSE(ui.safe_area_get(9999u, left, top, right, bottom));
	EXPECT_FLOAT_EQ(left, 0.0f);
}

//流式横向排列按安全区四边内缩
TEST_F(Renderer_Ui_Safe_Area_Test, 流式排列内缩)
{
	Ui_Context ui;
	const Ui_Handle host = ui.panel_create(ui.root_get(),
		Ui_Rect{ 20.0f, 20.0f, 200.0f, 100.0f }, Ui_Color{ 0.1f, 0.1f, 0.1f, 1.0f });
	ASSERT_NE(host, 0u);
	ASSERT_TRUE(ui.flow_set(host, Ui_Flow::Horizontal, 0.0f, 0.0f));
	ASSERT_TRUE(ui.safe_area_set(host, 10.0f, 6.0f, 20.0f, 4.0f));
	const Ui_Handle child = ui.panel_create(host,
		Ui_Rect{ 0.0f, 0.0f, 30.0f, 20.0f }, Ui_Color{ 1.0f, 1.0f, 1.0f, 1.0f });
	ASSERT_NE(child, 0u);

	ui.frame_begin(idle_frame());
	Ui_Rect rect{};
	ASSERT_TRUE(ui.rect_get(child, rect));
	EXPECT_FLOAT_EQ(rect.x, 30.0f) << "左安全区 10 应叠加容器左边";
	EXPECT_FLOAT_EQ(rect.y, 26.0f) << "上安全区 6 应叠加容器上边";
	EXPECT_FLOAT_EQ(rect.w, 30.0f);
	EXPECT_FLOAT_EQ(rect.h, 20.0f);
}

//安全区与排列内边距叠加
TEST_F(Renderer_Ui_Safe_Area_Test, 与内边距叠加)
{
	Ui_Context ui;
	const Ui_Handle host = ui.panel_create(ui.root_get(),
		Ui_Rect{ 20.0f, 20.0f, 200.0f, 100.0f }, Ui_Color{ 0.1f, 0.1f, 0.1f, 1.0f });
	ASSERT_NE(host, 0u);
	ASSERT_TRUE(ui.flow_set(host, Ui_Flow::Horizontal, 0.0f, 4.0f));
	ASSERT_TRUE(ui.safe_area_set(host, 6.0f, 2.0f, 0.0f, 0.0f));
	const Ui_Handle child = ui.panel_create(host,
		Ui_Rect{ 0.0f, 0.0f, 30.0f, 20.0f }, Ui_Color{ 1.0f, 1.0f, 1.0f, 1.0f });
	ASSERT_NE(child, 0u);

	ui.frame_begin(idle_frame());
	Ui_Rect rect{};
	ASSERT_TRUE(ui.rect_get(child, rect));
	EXPECT_FLOAT_EQ(rect.x, 30.0f) << "内边距 4 与左安全区 6 叠加";
	EXPECT_FLOAT_EQ(rect.y, 26.0f) << "内边距 4 与上安全区 2 叠加";
}

//网格排列按安全区收缩可用区域
TEST_F(Renderer_Ui_Safe_Area_Test, 网格区域内缩)
{
	Ui_Context ui;
	const Ui_Handle host = ui.panel_create(ui.root_get(),
		Ui_Rect{ 20.0f, 20.0f, 200.0f, 200.0f }, Ui_Color{ 0.1f, 0.1f, 0.1f, 1.0f });
	ASSERT_NE(host, 0u);
	ASSERT_TRUE(ui.grid_set(host, 2, 10.0f));
	ASSERT_TRUE(ui.safe_area_set(host, 10.0f, 10.0f, 10.0f, 20.0f));

	Ui_Handle children[4]{};
	for (int index = 0; index < 4; ++index)
	{
		children[index] = ui.panel_create(host,
			Ui_Rect{ 0.0f, 0.0f, 10.0f, 10.0f }, Ui_Color{ 1.0f, 1.0f, 1.0f, 1.0f });
		ASSERT_NE(children[index], 0u);
	}

	//可用区域 180 × 170：单元格 85 × 80
	ui.frame_begin(idle_frame());
	Ui_Rect rect{};
	ASSERT_TRUE(ui.rect_get(children[0], rect));
	EXPECT_FLOAT_EQ(rect.x, 30.0f);
	EXPECT_FLOAT_EQ(rect.y, 30.0f);
	EXPECT_FLOAT_EQ(rect.w, 85.0f);
	EXPECT_FLOAT_EQ(rect.h, 80.0f);
	ASSERT_TRUE(ui.rect_get(children[1], rect));
	EXPECT_FLOAT_EQ(rect.x, 125.0f);
	EXPECT_FLOAT_EQ(rect.y, 30.0f);
	ASSERT_TRUE(ui.rect_get(children[2], rect));
	EXPECT_FLOAT_EQ(rect.x, 30.0f);
	EXPECT_FLOAT_EQ(rect.y, 120.0f);
	ASSERT_TRUE(ui.rect_get(children[3], rect));
	EXPECT_FLOAT_EQ(rect.x, 125.0f);
	EXPECT_FLOAT_EQ(rect.y, 120.0f);
}

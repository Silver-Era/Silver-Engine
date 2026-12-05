/*
渲染 UI 禁用态继承测试（第九百九十一轮）
覆盖：祖先禁用使后代有效不可用、点击 / 焦点 / Tab 导航 / 语义命令均不生效，恢复后复原。
*/
#include <gtest/gtest.h>
#include <SDL3/SDL.h>

#include "Engine/EngineRenderer/src/render/UI/用户界面.h"

//游戏引擎命名空间
using namespace SilverEngine;

namespace
{
	//构造零输入帧
	Input_Frame frame_make(float x, float y)
	{
		Input_Frame input{};
		input.window_width = 320;
		input.window_height = 180;
		input.pointer.x = x;
		input.pointer.y = y;
		return input;
	}

	//完整点击（按下帧 ＋ 抬起帧）
	void click_at(Ui_Context& ui, float x, float y)
	{
		Input_Frame press = frame_make(x, y);
		press.pointer.button_pressed[0] = true;
		press.pointer.button_down[0] = true;
		ui.frame_begin(press);

		Input_Frame release = frame_make(x, y);
		release.pointer.button_released[0] = true;
		ui.frame_begin(release);
	}

	//按键帧
	Input_Frame key_frame(int scancode)
	{
		Input_Frame input{};
		input.window_width = 320;
		input.window_height = 180;
		input.key_pressed.push_back(scancode);
		return input;
	}
}

//渲染 UI 禁用态继承测试夹具
class Renderer_Ui_Disabled_Inherit_Test : public ::testing::Test
{
};

//祖先禁用：后代不响应点击、不获焦；恢复后正常
TEST_F(Renderer_Ui_Disabled_Inherit_Test, 后代不响应点击)
{
	Ui_Context ui;
	const Ui_Handle panel = ui.panel_create(ui.root_get(),
		Ui_Rect{ 20.0f, 20.0f, 120.0f, 80.0f }, Ui_Color{ 0.1f, 0.1f, 0.1f, 1.0f });
	const Ui_Handle button = ui.button_create(panel,
		Ui_Rect{ 30.0f, 30.0f, 80.0f, 30.0f }, "A");
	ASSERT_NE(panel, 0u);
	ASSERT_NE(button, 0u);
	EXPECT_TRUE(ui.enabled_effective_get(button));

	//禁用祖先：后代有效不可用
	ASSERT_TRUE(ui.enabled_set(panel, false));
	EXPECT_FALSE(ui.enabled_effective_get(button));
	click_at(ui, 60.0f, 45.0f);
	EXPECT_FALSE(ui.clicked_consume(button));
	EXPECT_FALSE(ui.focused_get(button));

	//恢复祖先：后代可用
	ASSERT_TRUE(ui.enabled_set(panel, true));
	EXPECT_TRUE(ui.enabled_effective_get(button));
	click_at(ui, 60.0f, 45.0f);
	EXPECT_TRUE(ui.clicked_consume(button));
	EXPECT_TRUE(ui.focused_get(button));
}

//持有焦点后祖先被禁用：下一帧清除焦点
TEST_F(Renderer_Ui_Disabled_Inherit_Test, 焦点随祖先禁用失效)
{
	Ui_Context ui;
	const Ui_Handle panel = ui.panel_create(ui.root_get(),
		Ui_Rect{ 20.0f, 20.0f, 120.0f, 80.0f }, Ui_Color{ 0.1f, 0.1f, 0.1f, 1.0f });
	const Ui_Handle button = ui.button_create(panel,
		Ui_Rect{ 30.0f, 30.0f, 80.0f, 30.0f }, "A");
	ASSERT_NE(panel, 0u);
	ASSERT_NE(button, 0u);

	click_at(ui, 60.0f, 45.0f);
	ASSERT_TRUE(ui.focused_get(button));

	//禁用祖先并推进一帧：焦点失效
	ASSERT_TRUE(ui.enabled_set(panel, false));
	ui.frame_begin(frame_make(0.0f, 0.0f));
	EXPECT_FALSE(ui.focused_get(button));
}

//Tab 导航跳过有效不可用控件
TEST_F(Renderer_Ui_Disabled_Inherit_Test, Tab导航跳过)
{
	Ui_Context ui;
	const Ui_Handle panel = ui.panel_create(ui.root_get(),
		Ui_Rect{ 10.0f, 10.0f, 100.0f, 60.0f }, Ui_Color{ 0.1f, 0.1f, 0.1f, 1.0f });
	const Ui_Handle hidden_button = ui.button_create(panel,
		Ui_Rect{ 20.0f, 20.0f, 60.0f, 24.0f }, "A");
	const Ui_Handle normal_button = ui.button_create(ui.root_get(),
		Ui_Rect{ 140.0f, 10.0f, 60.0f, 24.0f }, "B");
	ASSERT_NE(panel, 0u);
	ASSERT_NE(hidden_button, 0u);
	ASSERT_NE(normal_button, 0u);
	ASSERT_TRUE(ui.enabled_set(panel, false));

	//Tab 应直接落到可用按钮
	ui.frame_begin(key_frame(SDL_SCANCODE_TAB));
	EXPECT_TRUE(ui.focused_get(normal_button));
	EXPECT_FALSE(ui.focused_get(hidden_button));
}

//语义命令对有效不可用控件不生效
TEST_F(Renderer_Ui_Disabled_Inherit_Test, 命令不生效)
{
	Ui_Context ui;
	const Ui_Handle panel = ui.panel_create(ui.root_get(),
		Ui_Rect{ 20.0f, 20.0f, 120.0f, 80.0f }, Ui_Color{ 0.1f, 0.1f, 0.1f, 1.0f });
	const Ui_Handle button = ui.button_create(panel,
		Ui_Rect{ 30.0f, 30.0f, 80.0f, 30.0f }, "A");
	ASSERT_NE(panel, 0u);
	ASSERT_NE(button, 0u);
	ui.command_bind("act", button);

	//祖先禁用：命令被拒绝
	ASSERT_TRUE(ui.enabled_set(panel, false));
	EXPECT_FALSE(ui.command_dispatch("act"));
	EXPECT_FALSE(ui.clicked_consume(button));

	//恢复后命令生效
	ASSERT_TRUE(ui.enabled_set(panel, true));
	EXPECT_TRUE(ui.command_dispatch("act"));
}

//多级嵌套与未知句柄
TEST_F(Renderer_Ui_Disabled_Inherit_Test, 多级嵌套)
{
	Ui_Context ui;
	const Ui_Handle outer = ui.panel_create(ui.root_get(),
		Ui_Rect{ 10.0f, 10.0f, 200.0f, 120.0f }, Ui_Color{ 0.1f, 0.1f, 0.1f, 1.0f });
	const Ui_Handle inner = ui.panel_create(outer,
		Ui_Rect{ 20.0f, 20.0f, 150.0f, 80.0f }, Ui_Color{ 0.2f, 0.2f, 0.2f, 1.0f });
	const Ui_Handle leaf = ui.button_create(inner,
		Ui_Rect{ 30.0f, 30.0f, 80.0f, 30.0f }, "A");
	ASSERT_NE(outer, 0u);
	ASSERT_NE(inner, 0u);
	ASSERT_NE(leaf, 0u);
	EXPECT_TRUE(ui.enabled_effective_get(leaf));

	//最外层禁用：两级后代均不可用
	ASSERT_TRUE(ui.enabled_set(outer, false));
	EXPECT_FALSE(ui.enabled_effective_get(inner));
	EXPECT_FALSE(ui.enabled_effective_get(leaf));
	//未知句柄
	EXPECT_FALSE(ui.enabled_effective_get(9999u));
}

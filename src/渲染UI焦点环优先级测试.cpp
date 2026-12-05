/*
渲染 UI 焦点环优先级测试（第九百九十轮）
覆盖：本地焦点与系统焦点同时存在时只绘制一圈环（几何量不叠加），清除系统焦点后恢复本地环。
*/
#include <gtest/gtest.h>

#include "Engine/EngineRenderer/src/render/UI/用户界面.h"
#include "Engine/EngineRenderer/src/render/UI/UI渲染器.h"
#include "Engine/EngineRenderer/src/render/Renderer/渲染器.h"

//游戏引擎命名空间
using namespace SilverEngine;

namespace
{
	//构造隐藏窗口配置
	Renderer_Config hidden_config(uint32_t width, uint32_t height)
	{
		Renderer_Config config;
		config.width = width;
		config.height = height;
		config.hidden = true;
		return config;
	}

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
}

//渲染 UI 焦点环优先级测试夹具
class Renderer_Ui_Focus_Ring_Test : public ::testing::Test
{
};

//系统焦点优先：同时持有时不叠加第二圈环
TEST_F(Renderer_Ui_Focus_Ring_Test, 系统焦点优先)
{
	SilverEngine::Renderer renderer;
	ASSERT_TRUE(renderer.init(hidden_config(320, 180)));
	Ui_Context* ui = renderer.ui().ui_context();
	ASSERT_NE(ui, nullptr);

	const Ui_Handle button = ui->button_create(ui->root_get(),
		Ui_Rect{ 20.0f, 20.0f, 80.0f, 30.0f }, "A");
	ASSERT_NE(button, 0u);
	click_at(*ui, 60.0f, 35.0f);
	ASSERT_TRUE(ui->focused_get(button));

	//仅本地焦点环
	ASSERT_TRUE(renderer.frame_render());
	const uint32_t focus_indices = renderer.ui().ui_render_stats().indices;

	//附加系统焦点：仍只应有一圈环（几何量不变）
	ASSERT_TRUE(ui->input_name_set(button, "UI.A"));
	ui->system_focus_apply("UI", "UI.A", "", false);
	ASSERT_TRUE(ui->system_focused_get(button));
	ASSERT_TRUE(ui->focused_get(button));
	ASSERT_TRUE(renderer.frame_render());
	EXPECT_EQ(renderer.ui().ui_render_stats().indices, focus_indices)
		<< "系统焦点存在时不应再叠加本地焦点环";

	//清除系统焦点：恢复本地环，几何量仍一致
	ui->system_focus_apply("UI", "", "", false);
	ASSERT_FALSE(ui->system_focused_get(button));
	ASSERT_TRUE(renderer.frame_render());
	EXPECT_EQ(renderer.ui().ui_render_stats().indices, focus_indices);
}

//无焦点不绘制焦点环
TEST_F(Renderer_Ui_Focus_Ring_Test, 无焦点无环)
{
	SilverEngine::Renderer renderer;
	ASSERT_TRUE(renderer.init(hidden_config(320, 180)));
	Ui_Context* ui = renderer.ui().ui_context();
	ASSERT_NE(ui, nullptr);

	const Ui_Handle button = ui->button_create(ui->root_get(),
		Ui_Rect{ 20.0f, 20.0f, 80.0f, 30.0f }, "A");
	ASSERT_NE(button, 0u);
	ASSERT_FALSE(ui->focused_get(button));

	ASSERT_TRUE(renderer.frame_render());
	const Ui_Render_Stats unfocused = renderer.ui().ui_render_stats();
	//仅按钮背景 1 条纯色记录、6 个索引
	EXPECT_EQ(unfocused.solid_draws, 1u);
	EXPECT_EQ(unfocused.indices, 6u);
}

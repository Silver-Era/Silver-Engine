/*
渲染材质基础与光栅测试（2026-11-21 自「渲染材质测试.cpp」拆出）
覆盖：未初始化登记失败、登记卸载幂等、混合档登记绘制、无效句柄回落、不同材质像素可区分、
      同混合档共享管线、逐物体 PBR / 色调 / 自发光字段、双面渲染、关闭深度写入、
      贴图旋转、Alpha 裁剪、实例化绘制法线贴图。
*/

#include "渲染材质测试辅助.h"

TEST_F(Renderer_Material_Test, 未初始化登记材质失败)
{
	SilverEngine::Renderer renderer;
	SilverEngine::Material_Handle handle = 9;
	SilverEngine::Material_Data data{};
	EXPECT_FALSE(renderer.resource().material_load(handle, data));
	//句柄须被复位为 0（无效）
	EXPECT_EQ(handle, 0u);
}

//登记与卸载材质：句柄有效、卸载幂等、槽可复用
TEST_F(Renderer_Material_Test, 登记卸载材质幂等)
{
	SilverEngine::Renderer renderer;
	ASSERT_TRUE(renderer.init(hidden_config()));
	//主色纹理
	uint64_t texture = 0;
	std::vector<uint8_t> texels = solid_color(255, 0, 0);
	ASSERT_TRUE(renderer.resource().texture_load(texture, texels.data(), 4, 4));
	//登记不透明材质（沿用默认场景管线）
	SilverEngine::Material_Data data{};
	data.texture = texture;
	SilverEngine::Material_Handle first = 0;
	ASSERT_TRUE(renderer.resource().material_load(first, data));
	EXPECT_GE(first, 1u);
	//重复卸载幂等
	renderer.resource().material_unload(first);
	renderer.resource().material_unload(first);
	//槽可复用：再次登记成功
	SilverEngine::Material_Handle second = 0;
	ASSERT_TRUE(renderer.resource().material_load(second, data));
	EXPECT_GE(second, 1u);
	renderer.resource().material_unload(second);
	renderer.resource().texture_unload(texture);
}

//非不透明混合档材质自动登记具名管线并可正常绘制
TEST_F(Renderer_Material_Test, 混合档材质登记并绘制)
{
	SilverEngine::Renderer renderer;
	ASSERT_TRUE(renderer.init(hidden_config()));
	//纯绿纹理与四边形
	uint64_t texture = 0;
	std::vector<uint8_t> texels = solid_color(0, 255, 0);
	ASSERT_TRUE(renderer.resource().texture_load(texture, texels.data(), 4, 4));
	SilverEngine::Mesh_Handle mesh = 0;
	ASSERT_TRUE(renderer.resource().mesh_load(mesh, quad_data()));
	//登记 Alpha 混合档材质（门面按默认场景着色器对登记具名管线）
	SilverEngine::Material_Data data{};
	data.texture = texture;
	data.blend = SilverEngine::Blend_Mode::Alpha;
	SilverEngine::Material_Handle material = 0;
	ASSERT_TRUE(renderer.resource().material_load(material, data));
	ASSERT_GE(material, 1u);
	//绑定材质并绘制一帧
	renderer.resource().material_bind_set(material);
	ASSERT_TRUE(renderer.resource().mesh_draw(mesh, full_screen_matrix().data()));
	ASSERT_TRUE(renderer.frame_render());
	//卸载材质（其自有的具名管线随之释放）
	renderer.resource().material_unload(material);
	renderer.resource().mesh_unload(mesh);
	renderer.resource().texture_unload(texture);
}

//无效材质句柄回落默认：绑定后仍可正常绘制一帧
TEST_F(Renderer_Material_Test, 无效材质句柄回落默认)
{
	SilverEngine::Renderer renderer;
	ASSERT_TRUE(renderer.init(hidden_config()));
	//从未登记过的句柄
	renderer.resource().material_bind_set(9999u);
	SilverEngine::Mesh_Handle mesh = 0;
	ASSERT_TRUE(renderer.resource().mesh_load(mesh, quad_data()));
	ASSERT_TRUE(renderer.resource().mesh_draw(mesh, full_screen_matrix().data()));
	ASSERT_TRUE(renderer.frame_render());
	renderer.resource().mesh_unload(mesh);
}

/*
核心验收：同一网格以不同材质绘制产生可区分的像素结果
两材质共享同一网格与同一管线，仅纹理不同；分别绘制两帧并回读，
断言：① 两帧均被纹理着色（非回落默认白纹理）；② 两帧的颜色不同（可区分）。
*/
TEST_F(Renderer_Material_Test, 同一网格不同材质像素可区分)
{
	SilverEngine::Renderer renderer;
	ASSERT_TRUE(renderer.init(hidden_config()));
	//若本机不支持像素回读则跳过
	if (!renderer.compute().readback_supported())
		GTEST_SKIP() << "本机交换链图像不具备传输源用法";
	//同一网格
	SilverEngine::Mesh_Handle mesh = 0;
	ASSERT_TRUE(renderer.resource().mesh_load(mesh, quad_data()));
	//两材质：红 / 蓝纹理，其余一致
	uint64_t red_texture = 0;
	std::vector<uint8_t> red_texels = solid_color(255, 0, 0);
	ASSERT_TRUE(renderer.resource().texture_load(red_texture, red_texels.data(), 4, 4));
	uint64_t blue_texture = 0;
	std::vector<uint8_t> blue_texels = solid_color(0, 0, 255);
	ASSERT_TRUE(renderer.resource().texture_load(blue_texture, blue_texels.data(), 4, 4));
	SilverEngine::Material_Data red_data{};
	red_data.texture = red_texture;
	SilverEngine::Material_Handle red_material = 0;
	ASSERT_TRUE(renderer.resource().material_load(red_material, red_data));
	SilverEngine::Material_Data blue_data{};
	blue_data.texture = blue_texture;
	SilverEngine::Material_Handle blue_material = 0;
	ASSERT_TRUE(renderer.resource().material_load(blue_material, blue_data));

	//第一帧：绑红材质并铺满全屏绘制
	renderer.resource().material_bind_set(red_material);
	ASSERT_TRUE(renderer.resource().mesh_draw(mesh, full_screen_matrix().data()));
	std::vector<uint8_t> red_pixels(pixel_bytes());
	ASSERT_TRUE(renderer.frame_render(red_pixels.data(), static_cast<uint32_t>(red_pixels.size())));
	std::array<uint8_t, 4> red_center = pixel_get(red_pixels, WINDOW_WIDTH / 2, WINDOW_HEIGHT / 2);

	//第二帧：绑蓝材质并铺满全屏绘制
	renderer.resource().material_bind_set(blue_material);
	ASSERT_TRUE(renderer.resource().mesh_draw(mesh, full_screen_matrix().data()));
	std::vector<uint8_t> blue_pixels(pixel_bytes());
	ASSERT_TRUE(renderer.frame_render(blue_pixels.data(), static_cast<uint32_t>(blue_pixels.size())));
	std::array<uint8_t, 4> blue_center = pixel_get(blue_pixels, WINDOW_WIDTH / 2, WINDOW_HEIGHT / 2);

	//两帧均被纹理着色（非回落默认白纹理：白纹理下绿通道会饱和）
	EXPECT_LT(red_center[1], 60) << "红材质帧疑似回落默认白纹理：" << pixel_text(red_center);
	EXPECT_LT(blue_center[1], 60) << "蓝材质帧疑似回落默认白纹理：" << pixel_text(blue_center);
	//两帧外通道均饱和（确为单一外色，而非清屏色）
	EXPECT_TRUE(outer_saturated(red_center)) << "红材质帧非饱和外色：" << pixel_text(red_center);
	EXPECT_TRUE(outer_saturated(blue_center)) << "蓝材质帧非饱和外色：" << pixel_text(blue_center);
	//两帧像素可区分（外通道首字节不同；通道序无关）
	EXPECT_NE(red_center[0], blue_center[0])
		<< "两材质像素不可区分：红 " << pixel_text(red_center) << " 蓝 " << pixel_text(blue_center);
	//整帧数据亦不同（强化「可区分」）
	EXPECT_NE(red_pixels, blue_pixels);

	renderer.resource().material_unload(red_material);
	renderer.resource().material_unload(blue_material);
	renderer.resource().mesh_unload(mesh);
	renderer.resource().texture_unload(red_texture);
	renderer.resource().texture_unload(blue_texture);
}

/*
同一混合档的多个材质共享该档的具名管线
具名管线所有权归门面（随关闭统一释放），故卸载其一不应影响另一：
本例在卸载 first 后仍以 second 绑定并绘制成功。
*/
TEST_F(Renderer_Material_Test, 同混合档材质共享管线)
{
	SilverEngine::Renderer renderer;
	ASSERT_TRUE(renderer.init(hidden_config()));
	//纯绿纹理与四边形
	uint64_t texture = 0;
	std::vector<uint8_t> texels = solid_color(0, 255, 0);
	ASSERT_TRUE(renderer.resource().texture_load(texture, texels.data(), 4, 4));
	SilverEngine::Mesh_Handle mesh = 0;
	ASSERT_TRUE(renderer.resource().mesh_load(mesh, quad_data()));
	//两条同一（Alpha）混合档的材质
	SilverEngine::Material_Data data{};
	data.texture = texture;
	data.blend = SilverEngine::Blend_Mode::Alpha;
	SilverEngine::Material_Handle first = 0;
	SilverEngine::Material_Handle second = 0;
	ASSERT_TRUE(renderer.resource().material_load(first, data));
	ASSERT_TRUE(renderer.resource().material_load(second, data));
	EXPECT_NE(first, second);
	//卸载其一
	renderer.resource().material_unload(first);
	//另一仍可绑定并绘制一帧（共享的具名管线未随卸载释放）
	renderer.resource().material_bind_set(second);
	ASSERT_TRUE(renderer.resource().mesh_draw(mesh, full_screen_matrix().data()));
        ASSERT_TRUE(renderer.frame_render());
        renderer.resource().material_unload(second);
        renderer.resource().mesh_unload(mesh);
        renderer.resource().texture_unload(texture);
}

/*
逐物体 PBR 覆盖字段（第六十八轮）
口径：Material_Data 声明 pbr_override 且参数合法时，绑定后门面吸附状态与材质一致；
      参数非法（粗糙度 0 / 9、金属度 1.5、非数）按「不覆盖」登记；
      绑定句柄 0 清除覆盖；未绑定材质前默认不覆盖。
*/
TEST_F(Renderer_Material_Test, 逐物体PBR覆盖字段)
{
	SilverEngine::Renderer renderer;
	ASSERT_TRUE(renderer.init(hidden_config()));
	//默认不覆盖
	EXPECT_FALSE(renderer.resource().material_pbr_active());
	EXPECT_FLOAT_EQ(renderer.resource().material_pbr_roughness(), 1.0f);
	EXPECT_FLOAT_EQ(renderer.resource().material_pbr_metallic(), 0.0f);

	//合法覆盖材质
	SilverEngine::Material_Data data;
	data.pbr_override = true;
	data.pbr_roughness = 2.5f;
	data.pbr_metallic = 0.25f;
	SilverEngine::Material_Handle handle = 0;
	ASSERT_TRUE(renderer.resource().material_load(handle, data));
	renderer.resource().material_bind_set(handle);
	EXPECT_TRUE(renderer.resource().material_pbr_active());
	EXPECT_FLOAT_EQ(renderer.resource().material_pbr_roughness(), 2.5f);
	EXPECT_FLOAT_EQ(renderer.resource().material_pbr_metallic(), 0.25f);
	//绑定 0 清除覆盖
	renderer.resource().material_bind_set(0);
	EXPECT_FALSE(renderer.resource().material_pbr_active());

	//非法参数按不覆盖登记
	SilverEngine::Material_Data invalid_rough;
	invalid_rough.pbr_override = true;
	invalid_rough.pbr_roughness = 9.0f;
	SilverEngine::Material_Handle invalid_handle = 0;
	ASSERT_TRUE(renderer.resource().material_load(invalid_handle, invalid_rough));
	renderer.resource().material_bind_set(invalid_handle);
	EXPECT_FALSE(renderer.resource().material_pbr_active());
	//非数同样视为非法
	SilverEngine::Material_Data nan_metallic;
	nan_metallic.pbr_override = true;
	nan_metallic.pbr_metallic = std::nanf("");
	SilverEngine::Material_Handle nan_handle = 0;
	ASSERT_TRUE(renderer.resource().material_load(nan_handle, nan_metallic));
	renderer.resource().material_bind_set(nan_handle);
	EXPECT_FALSE(renderer.resource().material_pbr_active());

	renderer.resource().material_unload(nan_handle);
	renderer.resource().material_unload(invalid_handle);
	renderer.resource().material_unload(handle);
}

/*
逐物体色调覆盖字段（第六十九轮）
口径：`Material_Data` 声明 tint_override 且四分量合法时，绑定后门面吸附状态与材质一致；
      分量越界（1.5）按「不覆盖」登记；绑定句柄 0 清除；未绑定时默认不启用且取值为白。
*/
TEST_F(Renderer_Material_Test, 逐物体色调覆盖字段)
{
	SilverEngine::Renderer renderer;
	ASSERT_TRUE(renderer.init(hidden_config()));
	//默认不启用、取值为白
	EXPECT_FALSE(renderer.resource().material_tint_active());
	float white[4] = {};
	renderer.resource().material_tint_get(white);
	for (std::size_t index = 0; index < 4; ++index)
		EXPECT_FLOAT_EQ(white[index], 1.0f);

	//合法色调材质
	SilverEngine::Material_Data data;
	data.tint_override = true;
	data.tint[0] = 1.0f;
	data.tint[1] = 0.5f;
	data.tint[2] = 0.25f;
	data.tint[3] = 1.0f;
	SilverEngine::Material_Handle handle = 0;
	ASSERT_TRUE(renderer.resource().material_load(handle, data));
	renderer.resource().material_bind_set(handle);
	EXPECT_TRUE(renderer.resource().material_tint_active());
	float actual[4] = {};
	renderer.resource().material_tint_get(actual);
	EXPECT_FLOAT_EQ(actual[1], 0.5f);
	EXPECT_FLOAT_EQ(actual[2], 0.25f);
	//绑定 0 清除
	renderer.resource().material_bind_set(0);
	EXPECT_FALSE(renderer.resource().material_tint_active());

	//非法分量按不覆盖登记
	SilverEngine::Material_Data invalid;
	invalid.tint_override = true;
	invalid.tint[0] = 1.5f;
	SilverEngine::Material_Handle invalid_handle = 0;
	ASSERT_TRUE(renderer.resource().material_load(invalid_handle, invalid));
	renderer.resource().material_bind_set(invalid_handle);
	EXPECT_FALSE(renderer.resource().material_tint_active());

	renderer.resource().material_unload(invalid_handle);
	renderer.resource().material_unload(handle);
}

/*
逐物体自发光字段（第七十轮）
口径：`Material_Data.emissive` 合法值（2.5）绑定后门面取值一致；越界（9）按 0 登记；
      绑定句柄 0 清除；未绑定时默认 0。
*/
TEST_F(Renderer_Material_Test, 逐物体自发光字段)
{
	SilverEngine::Renderer renderer;
	ASSERT_TRUE(renderer.init(hidden_config()));
	//默认 0
	EXPECT_FLOAT_EQ(renderer.resource().material_emissive(), 0.0f);

	//合法自发光材质
	SilverEngine::Material_Data data;
	data.emissive = 2.5f;
	SilverEngine::Material_Handle handle = 0;
	ASSERT_TRUE(renderer.resource().material_load(handle, data));
	renderer.resource().material_bind_set(handle);
	EXPECT_FLOAT_EQ(renderer.resource().material_emissive(), 2.5f);
	//绑定 0 清除
	renderer.resource().material_bind_set(0);
	EXPECT_FLOAT_EQ(renderer.resource().material_emissive(), 0.0f);

	//越界按 0 登记
	SilverEngine::Material_Data invalid;
	invalid.emissive = 9.0f;
	SilverEngine::Material_Handle invalid_handle = 0;
	ASSERT_TRUE(renderer.resource().material_load(invalid_handle, invalid));
	renderer.resource().material_bind_set(invalid_handle);
	EXPECT_FLOAT_EQ(renderer.resource().material_emissive(), 0.0f);

	renderer.resource().material_unload(invalid_handle);
	renderer.resource().material_unload(handle);
}

/*
双面渲染开关（第一百七十二轮）
口径：四边形索引反转为背面；默认材质被背面剔除（中心为清屏色），
     double_sided 材质关闭剔除后照常着色（中心为白色）。
*/
TEST_F(Renderer_Material_Test, 双面渲染使背面可见)
{
	SilverEngine::Renderer renderer;
	ASSERT_TRUE(renderer.init(hidden_config()));
	if (!renderer.compute().readback_supported())
		GTEST_SKIP() << "本机交换链图像不具备传输源用法";
	uint64_t texture = 0;
	std::vector<uint8_t> texels = solid_color(255, 255, 255);
	ASSERT_TRUE(renderer.resource().texture_load(texture, texels.data(), 4, 4));
	//背面网格（索引反转为顺时针，正面变背面）
	SilverEngine::Mesh_Data data = quad_data();
	data.indices = { 0, 2, 1, 0, 3, 2 };
	SilverEngine::Mesh_Handle mesh = 0;
	ASSERT_TRUE(renderer.resource().mesh_load(mesh, data));
	SilverEngine::Camera_Data camera{};
	SilverEngine::Light_Data light{};
	SilverEngine::Fog_Data fog{};
	renderer.scene().scene_apply(camera, light, fog);

	//默认材质（背面剔除）
	SilverEngine::Material_Data single{};
	single.texture = texture;
	SilverEngine::Material_Handle single_handle = 0;
	ASSERT_TRUE(renderer.resource().material_load(single_handle, single));
	renderer.resource().material_bind_set(single_handle);
	ASSERT_TRUE(renderer.resource().mesh_draw(mesh, nullptr));
	std::vector<uint8_t> single_pixels(pixel_bytes());
	ASSERT_TRUE(renderer.frame_render(single_pixels.data(), static_cast<uint32_t>(single_pixels.size())));

	//双面材质（关闭背面剔除）
	SilverEngine::Material_Data double_sided{};
	double_sided.texture = texture;
	double_sided.double_sided = true;
	SilverEngine::Material_Handle double_handle = 0;
	ASSERT_TRUE(renderer.resource().material_load(double_handle, double_sided));
	renderer.resource().material_bind_set(double_handle);
	ASSERT_TRUE(renderer.resource().mesh_draw(mesh, nullptr));
	std::vector<uint8_t> double_pixels(pixel_bytes());
	ASSERT_TRUE(renderer.frame_render(double_pixels.data(), static_cast<uint32_t>(double_pixels.size())));

	const std::array<uint8_t, 4> single_center = pixel_get(single_pixels, WINDOW_WIDTH / 2, WINDOW_HEIGHT / 2);
	const std::array<uint8_t, 4> double_center = pixel_get(double_pixels, WINDOW_WIDTH / 2, WINDOW_HEIGHT / 2);
	//外通道较大者（R 与 B；避开通道序）
	const uint8_t single_outer = single_center[0] > single_center[2] ? single_center[0] : single_center[2];
	const uint8_t double_outer = double_center[0] > double_center[2] ? double_center[0] : double_center[2];
	RecordProperty("double_sided_single_outer", static_cast<uint32_t>(single_outer));
	RecordProperty("double_sided_double_outer", static_cast<uint32_t>(double_outer));

	EXPECT_LE(single_outer, 150u) << "背面未被剔除（" << pixel_text(single_center) << "）";
	EXPECT_GE(double_outer, 200u) << "双面渲染未使背面可见（" << pixel_text(double_center) << "）";

	renderer.resource().mesh_unload(mesh);
	renderer.resource().material_unload(single_handle);
	renderer.resource().material_unload(double_handle);
	renderer.resource().texture_unload(texture);
}

/*
关闭深度写入使后绘制者覆盖（第一百七十三轮）
口径：近四边形（红，z = 0.2）先绘制、远四边形（灰，z = -0.5）后绘制；
     近材质正常写深度时，远处灰面因深度测试失败被丢弃（中心外通道 ≥ 200，红）；
     近材质关闭深度写入时，远处灰面通过测试并覆盖（中心外通道落在 100..170，灰）。
*/
TEST_F(Renderer_Material_Test, 关闭深度写入使后绘制者覆盖)
{
	SilverEngine::Renderer renderer;
	ASSERT_TRUE(renderer.init(hidden_config()));
	if (!renderer.compute().readback_supported())
		GTEST_SKIP() << "本机交换链图像不具备传输源用法";
	/*
	单一白纹理 ＋ 逐物体色调区分前后两层
	同一帧内不同纹理无法共存（set1 为帧槽共享，后绑定会覆盖前绑定），故用推送常量里的色调区分。
	*/
	uint64_t albedo = 0;
	std::vector<uint8_t> white_texels = solid_color(255, 255, 255);
	ASSERT_TRUE(renderer.resource().texture_load(albedo, white_texels.data(), 4, 4));
	//近 / 远四边形（仅改顶点 z）
	SilverEngine::Mesh_Data near_data = quad_data();
	for (SilverEngine::Vertex& vertex : near_data.vertices)
		vertex.position[2] = 0.2f;
	SilverEngine::Mesh_Data far_data = quad_data();
	for (SilverEngine::Vertex& vertex : far_data.vertices)
		vertex.position[2] = -0.5f;
	SilverEngine::Mesh_Handle near_mesh = 0;
	SilverEngine::Mesh_Handle far_mesh = 0;
	ASSERT_TRUE(renderer.resource().mesh_load(near_mesh, near_data));
	ASSERT_TRUE(renderer.resource().mesh_load(far_mesh, far_data));
	SilverEngine::Camera_Data camera{};
	SilverEngine::Light_Data light{};
	SilverEngine::Fog_Data fog{};
	renderer.scene().scene_apply(camera, light, fog);

	//基线：仅绘制近红面，确认其本身可见（排除朝向 / 深度范围问题）
	SilverEngine::Material_Data baseline{};
	baseline.texture = albedo;
	baseline.tint_override = true;
	baseline.tint[0] = 1.0f;
	baseline.tint[1] = 0.0f;
	baseline.tint[2] = 0.0f;
	baseline.tint[3] = 1.0f;
	SilverEngine::Material_Handle baseline_handle = 0;
	ASSERT_TRUE(renderer.resource().material_load(baseline_handle, baseline));
	renderer.resource().material_bind_set(baseline_handle);
	ASSERT_TRUE(renderer.resource().mesh_draw(near_mesh, nullptr));
	std::vector<uint8_t> baseline_pixels(pixel_bytes());
	ASSERT_TRUE(renderer.frame_render(baseline_pixels.data(), static_cast<uint32_t>(baseline_pixels.size())));
	const std::array<uint8_t, 4> baseline_center = pixel_get(baseline_pixels, WINDOW_WIDTH / 2, WINDOW_HEIGHT / 2);
	const uint8_t baseline_outer = baseline_center[0] > baseline_center[2] ? baseline_center[0] : baseline_center[2];
	RecordProperty("depth_write_baseline_outer", static_cast<uint32_t>(baseline_outer));
	EXPECT_GE(baseline_outer, 200u) << "近红面基线不可见（" << pixel_text(baseline_center) << "）";
	renderer.resource().material_unload(baseline_handle);

	//渲染「近红 + 远灰」并返回中心像素（由 near_depth_write 决定近材质是否写深度）
	auto render_two_layers = [&](bool near_depth_write)
	{
		SilverEngine::Material_Data front_material{};
		front_material.texture = albedo;
		front_material.tint_override = true;
		front_material.tint[0] = 1.0f;
		front_material.tint[1] = 0.0f;
		front_material.tint[2] = 0.0f;
		front_material.tint[3] = 1.0f;
		front_material.depth_write = near_depth_write;
		SilverEngine::Material_Handle front_handle = 0;
		EXPECT_TRUE(renderer.resource().material_load(front_handle, front_material));
		renderer.resource().material_bind_set(front_handle);
		EXPECT_TRUE(renderer.resource().mesh_draw(near_mesh, nullptr));

		SilverEngine::Material_Data back_material{};
		back_material.texture = albedo;
		back_material.tint_override = true;
		back_material.tint[0] = 0.3f;
		back_material.tint[1] = 0.3f;
		back_material.tint[2] = 0.3f;
		back_material.tint[3] = 1.0f;
		SilverEngine::Material_Handle back_handle = 0;
		EXPECT_TRUE(renderer.resource().material_load(back_handle, back_material));
		renderer.resource().material_bind_set(back_handle);
		EXPECT_TRUE(renderer.resource().mesh_draw(far_mesh, nullptr));

		std::vector<uint8_t> pixels(pixel_bytes());
		EXPECT_TRUE(renderer.frame_render(pixels.data(), static_cast<uint32_t>(pixels.size())));
		renderer.resource().material_unload(front_handle);
		renderer.resource().material_unload(back_handle);
		return pixel_get(pixels, WINDOW_WIDTH / 2, WINDOW_HEIGHT / 2);
	};

	const std::array<uint8_t, 4> keep_center = render_two_layers(true);
	const std::array<uint8_t, 4> skip_center = render_two_layers(false);
	//外通道较大者（R 与 B；避开通道序）
	const uint8_t keep_outer = keep_center[0] > keep_center[2] ? keep_center[0] : keep_center[2];
	const uint8_t skip_outer = skip_center[0] > skip_center[2] ? skip_center[0] : skip_center[2];
	RecordProperty("depth_write_keep_outer", static_cast<uint32_t>(keep_outer));
	RecordProperty("depth_write_skip_outer", static_cast<uint32_t>(skip_outer));

	EXPECT_GE(keep_outer, 200u) << "写深度时远处灰面未被正确遮挡（" << pixel_text(keep_center) << "）";
	EXPECT_GE(skip_outer, 110u) << "关闭深度写入后未见覆盖（" << pixel_text(skip_center) << "）";
	EXPECT_LE(skip_outer, 180u) << "关闭深度写入后远处灰面未覆盖近处红面（" << pixel_text(skip_center) << "）";

	renderer.resource().mesh_unload(near_mesh);
	renderer.resource().mesh_unload(far_mesh);
	renderer.resource().texture_unload(albedo);
}

/*
材质贴图 UV 旋转（第一百八十三轮）
口径：四色象限纹理铺满视口；旋转 0（基准）与 90° 对比，图案整体旋转 → 应有一批像素显著变色。
      旋转 0 的路径已由其余材质用例覆盖（默认不旋转，画面与引入前一致）。
*/
TEST_F(Renderer_Material_Test, 材质贴图旋转改变采样)
{
	SilverEngine::Renderer renderer;
	ASSERT_TRUE(renderer.init(hidden_config()));
	if (!renderer.compute().readback_supported())
		GTEST_SKIP() << "本机交换链图像不具备传输源用法";

	//四色象限纹理（左上红 / 右上绿 / 左下蓝 / 右下白；4×4）
	std::vector<uint8_t> texels(4 * 4 * 4);
	for (uint32_t y = 0; y < 4; ++y)
		for (uint32_t x = 0; x < 4; ++x)
		{
			std::size_t offset = (static_cast<std::size_t>(y) * 4 + x) * 4;
			const bool left = x < 2;
			const bool top = y < 2;
			texels[offset] = left ? 255 : (top ? 0 : 255);
			texels[offset + 1] = left ? 0 : (top ? 255 : 255);
			texels[offset + 2] = left ? 0 : (top ? 0 : 255);
			texels[offset + 3] = 255;
		}
	uint64_t texture = 0;
	ASSERT_TRUE(renderer.resource().texture_load(texture, texels.data(), 4, 4));
	SilverEngine::Mesh_Handle mesh = 0;
	ASSERT_TRUE(renderer.resource().mesh_load(mesh, quad_data()));

	//基准材质（不旋转）
	SilverEngine::Material_Data plain{};
	plain.texture = texture;
	SilverEngine::Material_Handle plain_material = 0;
	ASSERT_TRUE(renderer.resource().material_load(plain_material, plain));
	renderer.resource().material_bind_set(plain_material);
	ASSERT_TRUE(renderer.resource().mesh_draw(mesh, full_screen_matrix().data()));
	std::vector<uint8_t> base(pixel_bytes());
	ASSERT_TRUE(renderer.frame_render(base.data(), static_cast<uint32_t>(base.size())));

	//旋转 90° 的同款材质
	SilverEngine::Material_Data rotated = plain;
	rotated.uv_rotation = 1.5708f;
	SilverEngine::Material_Handle rotated_material = 0;
	ASSERT_TRUE(renderer.resource().material_load(rotated_material, rotated));
	renderer.resource().material_bind_set(rotated_material);
	ASSERT_TRUE(renderer.resource().mesh_draw(mesh, full_screen_matrix().data()));
	std::vector<uint8_t> turned(pixel_bytes());
	ASSERT_TRUE(renderer.frame_render(turned.data(), static_cast<uint32_t>(turned.size())));

	//图案旋转后应有大量像素改变（任一通道差 ≥ 30）
	std::size_t changed = 0;
	for (std::size_t index = 0; index + 3 < base.size(); index += 4)
	{
		int delta = 0;
		for (std::size_t channel = 0; channel < 3; ++channel)
		{
			int difference = static_cast<int>(base[index + channel]) - static_cast<int>(turned[index + channel]);
			if (difference < 0)
				difference = -difference;
			if (difference > delta)
				delta = difference;
		}
		if (delta >= 30)
			++changed;
	}
	RecordProperty("uv_rotation_changed_pixels", static_cast<uint32_t>(changed));
	EXPECT_GT(changed, 100u) << "UV 旋转未改变贴图采样（变化像素 " << changed << "）";

	renderer.resource().material_unload(plain_material);
	renderer.resource().material_unload(rotated_material);
	renderer.resource().mesh_unload(mesh);
	renderer.resource().texture_unload(texture);
}

/*
材质 Alpha 裁剪（第一百八十三轮）
口径：左半红（alpha 255）/ 右半蓝（alpha 0）的 4×4 纹理；阈值 0.5 时右半片元被丢弃，
      右半区域出现大量变化、左半区域保持逐字节不变。
*/
TEST_F(Renderer_Material_Test, 材质Alpha裁剪丢弃低不透明度区域)
{
	SilverEngine::Renderer renderer;
	ASSERT_TRUE(renderer.init(hidden_config()));
	if (!renderer.compute().readback_supported())
		GTEST_SKIP() << "本机交换链图像不具备传输源用法";

	//左半红（不透明）/ 右半蓝（alpha 0）
	std::vector<uint8_t> texels(4 * 4 * 4);
	for (uint32_t y = 0; y < 4; ++y)
		for (uint32_t x = 0; x < 4; ++x)
		{
			std::size_t offset = (static_cast<std::size_t>(y) * 4 + x) * 4;
			const bool left = x < 2;
			texels[offset] = left ? 255 : 0;
			texels[offset + 1] = 0;
			texels[offset + 2] = left ? 0 : 255;
			texels[offset + 3] = left ? 255 : 0;
		}
	uint64_t texture = 0;
	ASSERT_TRUE(renderer.resource().texture_load(texture, texels.data(), 4, 4));
	SilverEngine::Mesh_Handle mesh = 0;
	ASSERT_TRUE(renderer.resource().mesh_load(mesh, quad_data()));

	//基准材质（不裁剪）
	SilverEngine::Material_Data plain{};
	plain.texture = texture;
	SilverEngine::Material_Handle plain_material = 0;
	ASSERT_TRUE(renderer.resource().material_load(plain_material, plain));
	renderer.resource().material_bind_set(plain_material);
	ASSERT_TRUE(renderer.resource().mesh_draw(mesh, full_screen_matrix().data()));
	std::vector<uint8_t> base(pixel_bytes());
	ASSERT_TRUE(renderer.frame_render(base.data(), static_cast<uint32_t>(base.size())));

	//阈值 0.5 的材质
	SilverEngine::Material_Data cutoff = plain;
	cutoff.alpha_cutoff = 0.5f;
	SilverEngine::Material_Handle cutoff_material = 0;
	ASSERT_TRUE(renderer.resource().material_load(cutoff_material, cutoff));
	renderer.resource().material_bind_set(cutoff_material);
	ASSERT_TRUE(renderer.resource().mesh_draw(mesh, full_screen_matrix().data()));
	std::vector<uint8_t> clipped(pixel_bytes());
	ASSERT_TRUE(renderer.frame_render(clipped.data(), static_cast<uint32_t>(clipped.size())));

	//左半（x < 宽度一半）应逐字节不变；右半应有大量像素被丢弃（露出清屏色）
	int left_max_delta = 0;
	std::size_t right_changed = 0;
	for (uint32_t y = 0; y < WINDOW_HEIGHT; ++y)
		for (uint32_t x = 0; x < WINDOW_WIDTH; ++x)
		{
			std::size_t offset = (static_cast<std::size_t>(y) * WINDOW_WIDTH + x) * 4;
			int delta = 0;
			for (std::size_t channel = 0; channel < 3; ++channel)
			{
				int difference = static_cast<int>(base[offset + channel]) - static_cast<int>(clipped[offset + channel]);
				if (difference < 0)
					difference = -difference;
				if (difference > delta)
					delta = difference;
			}
			//左半区域只看最大差
			if (x < WINDOW_WIDTH / 2)
			{
				if (delta > left_max_delta)
					left_max_delta = delta;
			}
			//右半区域统计变化像素
			else if (delta >= 30)
				++right_changed;
		}
	RecordProperty("alpha_cutoff_left_delta", static_cast<uint32_t>(left_max_delta));
	RecordProperty("alpha_cutoff_right_changed", static_cast<uint32_t>(right_changed));

	EXPECT_LE(left_max_delta, 2) << "不透明区域被 Alpha 裁剪影响（最大差 " << left_max_delta << "）";
	EXPECT_GT(right_changed, 100u) << "低不透明度区域未按阈值被丢弃（变化像素 " << right_changed << "）";

	renderer.resource().material_unload(plain_material);
	renderer.resource().material_unload(cutoff_material);
	renderer.resource().mesh_unload(mesh);
	renderer.resource().texture_unload(texture);
}

/*
实例化绘制的材质贴图参数一致性（第一百八十四轮）
口径：同一材质（带法线贴图 + 法线强度 1）分别用 mesh_draw 与 mesh_draw_instanced（单位矩阵 1 个实例）绘制，
      两帧应逐像素一致——实例化路径此前未写推送常量 offset 80 的 x / y，法线映射会丢失。
*/
TEST_F(Renderer_Material_Test, 实例化绘制保留法线贴图参数)
{
	SilverEngine::Renderer renderer;
	ASSERT_TRUE(renderer.init(hidden_config()));
	if (!renderer.compute().readback_supported())
		GTEST_SKIP() << "本机交换链图像不具备传输源用法";

	//反照率（白）与法线贴图（切线空间法线明显倾斜，使受光与几何法线不同）
	uint64_t albedo = 0;
	std::vector<uint8_t> albedo_texels = solid_color(255, 255, 255);
	ASSERT_TRUE(renderer.resource().texture_load(albedo, albedo_texels.data(), 4, 4));
	uint64_t normal_texels = 0;
	std::vector<uint8_t> normals(4 * 4 * 4);
	for (std::size_t index = 0; index < normals.size(); index += 4)
	{
		normals[index] = 200;      //x = 0.784 → 切线方向倾斜
		normals[index + 1] = 60;   //y = 0.235
		normals[index + 2] = 200;  //z = 0.784
		normals[index + 3] = 255;
	}
	ASSERT_TRUE(renderer.resource().texture_load(normal_texels, normals.data(), 4, 4));

	//带正面法线的四边形
	SilverEngine::Mesh_Data quad = quad_data();
	for (SilverEngine::Vertex& vertex : quad.vertices)
	{
		vertex.normal[0] = 0.0f;
		vertex.normal[1] = 0.0f;
		vertex.normal[2] = 1.0f;
	}
	SilverEngine::Mesh_Handle mesh = 0;
	ASSERT_TRUE(renderer.resource().mesh_load(mesh, quad));

	//斜射方向光 + 少量环境光，使法线扰动产生可见明暗差异
	SilverEngine::Camera_Data camera{};
	SilverEngine::Light_Data light{};
	light.direction[0] = 0.6f;
	light.direction[1] = -0.6f;
	light.direction[2] = -0.6f;
	light.intensity = 1.0f;
	light.ambient = 0.2f;
	SilverEngine::Fog_Data fog{};
	renderer.scene().scene_apply(camera, light, fog);

	//带法线贴图的材质
	SilverEngine::Material_Data data{};
	data.texture = albedo;
	data.normal_texture = normal_texels;
	data.normal_strength = 1.0f;
	SilverEngine::Material_Handle material = 0;
	ASSERT_TRUE(renderer.resource().material_load(material, data));
	renderer.resource().material_bind_set(material);

	//逐次绘制
	ASSERT_TRUE(renderer.resource().mesh_draw(mesh, nullptr));
	std::vector<uint8_t> single(pixel_bytes());
	ASSERT_TRUE(renderer.frame_render(single.data(), static_cast<uint32_t>(single.size())));

	//实例化绘制（单位矩阵 1 个实例）
	const std::array<float, 16> identity = {
		1.0f, 0.0f, 0.0f, 0.0f,
		0.0f, 1.0f, 0.0f, 0.0f,
		0.0f, 0.0f, 1.0f, 0.0f,
		0.0f, 0.0f, 0.0f, 1.0f,
	};
	ASSERT_TRUE(renderer.resource().mesh_draw_instanced(mesh, identity.data(), 1));
	std::vector<uint8_t> instanced(pixel_bytes());
	ASSERT_TRUE(renderer.frame_render(instanced.data(), static_cast<uint32_t>(instanced.size())));

	//两帧逐像素最大差（法线映射丢失时差异显著）
	int maximum = 0;
	for (std::size_t index = 0; index < single.size(); ++index)
	{
		int delta = static_cast<int>(single[index]) - static_cast<int>(instanced[index]);
		if (delta < 0)
			delta = -delta;
		if (delta > maximum)
			maximum = delta;
	}
	RecordProperty("instanced_normal_max_diff", maximum);
	EXPECT_LE(maximum, 2) << "实例化绘制未保留法线贴图参数（最大差 " << maximum << "）";

	renderer.resource().material_unload(material);
	renderer.resource().mesh_unload(mesh);
	renderer.resource().texture_unload(albedo);
	renderer.resource().texture_unload(normal_texels);
}

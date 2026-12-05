/*
渲染PBR基础口径测试（2026-11-21 自「渲染PBR参数测试.cpp」拆出）
覆盖：全局非法参数忽略、逐物体覆盖优先、多重散射补偿、镜面抗锯齿、介电掠射菲涅尔、
      金属菲涅尔口径、环境 BRDF 近似与随粗糙度变化、光泽度映射、各向异性、皮肤 wrap、布料 sheen。
*/

#include "渲染PBR参数测试辅助.h"

TEST_F(Renderer_Scene_Test, PBR全局非法参数被忽略)
{
	SilverEngine::Renderer renderer;
	ASSERT_TRUE(renderer.init(hidden_config()));
	BYJY_REQUIRE_READBACK(renderer);
	SilverEngine::Mesh_Handle mesh = 0;
	uint64_t texture = 0;
	pbr_param_scene_register(renderer, mesh, texture);
	//合法基线
	renderer.scene().pbr_roughness_set(0.5f);
	renderer.scene().pbr_metallic_set(0.2f);
	std::vector<uint8_t> baseline = pbr_param_frame(renderer, mesh);
	//粗糙度越界（0 与 9）应被忽略
	renderer.scene().pbr_roughness_set(0.0f);
	std::vector<uint8_t> low = pbr_param_frame(renderer, mesh);
	EXPECT_EQ(low, baseline) << "粗糙度下越界未被忽略";
	renderer.scene().pbr_roughness_set(9.0f);
	std::vector<uint8_t> high = pbr_param_frame(renderer, mesh);
	EXPECT_EQ(high, baseline) << "粗糙度上越界未被忽略";
	//金属度越界（-0.1 与 1.5）应被忽略
	renderer.scene().pbr_metallic_set(-0.1f);
	std::vector<uint8_t> metal_low = pbr_param_frame(renderer, mesh);
	EXPECT_EQ(metal_low, baseline) << "金属度下越界未被忽略";
	renderer.scene().pbr_metallic_set(1.5f);
	std::vector<uint8_t> metal_high = pbr_param_frame(renderer, mesh);
	EXPECT_EQ(metal_high, baseline) << "金属度上越界未被忽略";
	renderer.resource().mesh_unload(mesh);
	renderer.resource().texture_unload(texture);
}

/*
逐物体 PBR 覆盖优先于全局参数：
1) 同一覆盖材质在全局粗糙度变化时画面保持一致（全局被覆盖）；
2) 两个覆盖材质（0.2 / 0.8）画面可区分（覆盖参数确实参与着色）。
*/
TEST_F(Renderer_Scene_Test, PBR逐物体覆盖优先于全局)
{
	SilverEngine::Renderer renderer;
	ASSERT_TRUE(renderer.init(hidden_config()));
	BYJY_REQUIRE_READBACK(renderer);
	SilverEngine::Mesh_Handle mesh = 0;
	uint64_t texture = 0;
	pbr_param_scene_register(renderer, mesh, texture);
	//覆盖材质：偏光滑（0.2）与偏粗糙（0.8）
	SilverEngine::Material_Data smooth_data;
	smooth_data.pbr_override = true;
	smooth_data.pbr_roughness = 0.2f;
	smooth_data.pbr_metallic = 0.0f;
	smooth_data.texture = texture;
	SilverEngine::Material_Handle smooth_handle = 0;
	ASSERT_TRUE(renderer.resource().material_load(smooth_handle, smooth_data));
	SilverEngine::Material_Data rough_data = smooth_data;
	rough_data.pbr_roughness = 0.8f;
	SilverEngine::Material_Handle rough_handle = 0;
	ASSERT_TRUE(renderer.resource().material_load(rough_handle, rough_data));

	//全局粗糙度 0.9：覆盖材质画面
	renderer.scene().pbr_roughness_set(0.9f);
	renderer.resource().material_bind_set(smooth_handle);
	EXPECT_TRUE(renderer.resource().material_pbr_active()) << "逐物体 PBR 覆盖未登记";
	EXPECT_FLOAT_EQ(renderer.resource().material_pbr_roughness(), 0.2f);
	std::vector<uint8_t> smooth_global_high = pbr_param_frame(renderer, mesh);
	//全局改为 0.1：同一覆盖材质画面应不变（全局被覆盖）
	renderer.scene().pbr_roughness_set(0.1f);
	std::vector<uint8_t> smooth_global_low = pbr_param_frame(renderer, mesh);
	EXPECT_LE(byjy_render_test::max_channel_diff(smooth_global_high, smooth_global_low), 2)
		<< "全局粗糙度变化影响了逐物体覆盖";
	//换偏粗糙覆盖材质：画面应可区分
	renderer.scene().pbr_roughness_set(0.9f);
	renderer.resource().material_bind_set(rough_handle);
	std::vector<uint8_t> rough_frame = pbr_param_frame(renderer, mesh);
	EXPECT_GT(byjy_render_test::changed_pixels(smooth_global_high, rough_frame, 6), 0u)
		<< "逐物体粗糙度覆盖未改变画面";
	renderer.resource().material_unload(rough_handle);
	renderer.resource().material_unload(smooth_handle);
	renderer.resource().mesh_unload(mesh);
	renderer.resource().texture_unload(texture);
}

//多重散射能量补偿：高粗糙金属提亮，低粗糙几乎不变
TEST_F(Renderer_Scene_Test, PBR多重散射补偿)
{
	SilverEngine::Renderer renderer;
	ASSERT_TRUE(renderer.init(hidden_config()));
	BYJY_REQUIRE_READBACK(renderer);
	SilverEngine::Mesh_Handle mesh = 0;
	uint64_t texture = 0;
	pbr_param_scene_register(renderer, mesh, texture);
	//纯白反照率使金属 F0 接近 1，放大补偿差异
	uint64_t white = 0;
	std::vector<uint8_t> white_texels = solid_white();
	ASSERT_TRUE(renderer.resource().texture_load(white, white_texels.data(), 2, 2));
	renderer.resource().texture_bind_set(white);
	renderer.scene().pbr_metallic_set(1.0f);
	const float direction[3] = { 0.0f, 0.0f, -1.0f };
	const float color[3] = { 1.0f, 1.0f, 1.0f };
	renderer.scene().light_set(direction, color, 1.0f, 0.0f);
	renderer.scene().specular_set(0.5f, 64.0f);
	//按粗糙度与开关取帧
	auto frame_with = [&](float roughness, bool multiscatter)
	{
		renderer.scene().pbr_roughness_set(roughness);
		renderer.scene().pbr_multiscatter_set(multiscatter);
		return pbr_param_frame(renderer, mesh);
	};
	std::vector<uint8_t> high_off = frame_with(0.9f, false);
	std::vector<uint8_t> high_on = frame_with(0.9f, true);
	EXPECT_TRUE(renderer.scene().pbr_multiscatter()) << "多重散射开关未登记";
	std::vector<uint8_t> low_off = frame_with(0.1f, false);
	std::vector<uint8_t> low_on = frame_with(0.1f, true);
	uint32_t high_changed = byjy_render_test::changed_pixels(high_off, high_on, 3);
	uint32_t low_changed = byjy_render_test::changed_pixels(low_off, low_on, 3);
	EXPECT_GT(high_changed, 0u) << "高粗糙金属未获得能量补偿";
	EXPECT_LE(low_changed, high_changed) << "低粗糙补偿强于高粗糙";
	RecordProperty("multiscatter_high_changed", static_cast<int>(high_changed));
	RecordProperty("multiscatter_low_changed", static_cast<int>(low_changed));
	RecordProperty("multiscatter_high_off_center", static_cast<int>(center_brightness(high_off)));
	RecordProperty("multiscatter_high_on_center", static_cast<int>(center_brightness(high_on)));
	renderer.resource().texture_unload(white);
	renderer.resource().mesh_unload(mesh);
	renderer.resource().texture_unload(texture);
}

//镜面抗锯齿：球面高频法线处粗糙度被加宽，关闭态两帧稳定
TEST_F(Renderer_Scene_Test, PBR镜面抗锯齿)
{
	SilverEngine::Renderer renderer;
	ASSERT_TRUE(renderer.init(hidden_config()));
	BYJY_REQUIRE_READBACK(renderer);
	SilverEngine::Mesh_Handle cube = 0;
	uint64_t texture = 0;
	pbr_param_scene_register(renderer, cube, texture);
	//白色金属球（球面法线导数在轮廓处显著）
	uint64_t white = 0;
	std::vector<uint8_t> white_texels = solid_white();
	ASSERT_TRUE(renderer.resource().texture_load(white, white_texels.data(), 2, 2));
	renderer.resource().texture_bind_set(white);
	SilverEngine::Mesh_Handle sphere = 0;
	ASSERT_TRUE(renderer.resource().mesh_sphere_load(sphere, 1.0f, 32, 16));
	renderer.scene().pbr_metallic_set(1.0f);
	renderer.scene().pbr_roughness_set(0.15f);
	const float direction[3] = { 0.0f, 0.0f, -1.0f };
	const float color[3] = { 1.0f, 1.0f, 1.0f };
	renderer.scene().light_set(direction, color, 1.0f, 0.0f);
	renderer.scene().specular_set(1.0f, 64.0f);
	//关闭态两帧一致
	renderer.scene().pbr_specular_aa_set(false);
	std::vector<uint8_t> off_first = pbr_param_frame(renderer, sphere);
	std::vector<uint8_t> off_second = pbr_param_frame(renderer, sphere);
	EXPECT_EQ(off_first, off_second) << "镜面抗锯齿关闭态两帧不一致";
	//开启后画面应可区分
	renderer.scene().pbr_specular_aa_set(true);
	EXPECT_TRUE(renderer.scene().pbr_specular_aa());
	std::vector<uint8_t> on = pbr_param_frame(renderer, sphere);
	uint32_t changed = byjy_render_test::changed_pixels(off_second, on, 1);
	EXPECT_GT(changed, 0u) << "镜面抗锯齿未改变画面";
	RecordProperty("specular_aa_changed_pixels", static_cast<int>(changed));
	renderer.resource().mesh_unload(sphere);
	renderer.resource().texture_unload(white);
	renderer.resource().mesh_unload(cube);
	renderer.resource().texture_unload(texture);
}

/*
Fresnel-roughness 与 F90 口径统一（方向九第 718 轮）
黑色介电球 ＋ 白色环境：漫反射为零，轮廓只显示环境镜面项；
开启后 F90 = max(1 − roughness, F0) 使掠射反射收敛，轮廓变暗。
*/
TEST_F(Renderer_Scene_Test, PBR介电掠射菲涅尔收敛)
{
	SilverEngine::Renderer renderer;
	ASSERT_TRUE(renderer.init(hidden_config()));
	BYJY_REQUIRE_READBACK(renderer);
	//纯黑反照率（漫反射为零，只保留环境镜面）
	uint64_t black = 0;
	std::vector<uint8_t> black_texels(2 * 2 * 4, 0);
	ASSERT_TRUE(renderer.resource().texture_load(black, black_texels.data(), 2, 2));
	renderer.resource().texture_bind_set(black);
	SilverEngine::Mesh_Handle sphere = 0;
	ASSERT_TRUE(renderer.resource().mesh_sphere_load(sphere, 1.0f, 32, 16));
	//介电 ＋ 中高粗糙度 ＋ 白色环境
	renderer.scene().pbr_enable_set(true);
	renderer.scene().pbr_roughness_absolute_set(true);
	renderer.scene().pbr_metallic_set(0.0f);
	renderer.scene().pbr_roughness_set(0.5f);
	const float direction[3] = { 0.0f, 0.0f, -1.0f };
	const float color[3] = { 1.0f, 1.0f, 1.0f };
	renderer.scene().light_set(direction, color, 0.0f, 0.0f);
	const float environment[3] = { 1.0f, 1.0f, 1.0f };
	renderer.scene().environment_set(environment, 1.0f);
	//关闭态基线
	renderer.scene().pbr_fresnel_roughness_set(false);
	std::vector<uint8_t> off = pbr_param_frame(renderer, sphere);
	//开启后轮廓掠射区应变暗
	renderer.scene().pbr_fresnel_roughness_set(true);
	EXPECT_TRUE(renderer.scene().pbr_fresnel_roughness());
	std::vector<uint8_t> on = pbr_param_frame(renderer, sphere);
	uint32_t dimmed = byjy_render_test::darkened_count(on, off, 3.0f);
	EXPECT_GT(dimmed, 0u) << "介电掠射菲涅尔未收敛";
	RecordProperty("fresnel_dielectric_dimmed", static_cast<int>(dimmed));
	renderer.resource().mesh_unload(sphere);
	renderer.resource().texture_unload(black);
}

//Fresnel-roughness 与 F90 口径统一（方向九第 718 轮）：白色金属 F0 ≈ 1 → F90 仍为 1，两态逐字节一致
TEST_F(Renderer_Scene_Test, PBR金属菲涅尔口径不变)
{
	SilverEngine::Renderer renderer;
	ASSERT_TRUE(renderer.init(hidden_config()));
	BYJY_REQUIRE_READBACK(renderer);
	SilverEngine::Mesh_Handle cube = 0;
	uint64_t texture = 0;
	pbr_param_scene_register(renderer, cube, texture);
	//纯白反照率使金属 F0 接近 1
	uint64_t white = 0;
	std::vector<uint8_t> white_texels = solid_white();
	ASSERT_TRUE(renderer.resource().texture_load(white, white_texels.data(), 2, 2));
	renderer.resource().texture_bind_set(white);
	SilverEngine::Mesh_Handle sphere = 0;
	ASSERT_TRUE(renderer.resource().mesh_sphere_load(sphere, 1.0f, 32, 16));
	renderer.scene().pbr_metallic_set(1.0f);
	renderer.scene().pbr_roughness_set(0.5f);
	const float direction[3] = { 0.0f, 0.0f, -1.0f };
	const float color[3] = { 1.0f, 1.0f, 1.0f };
	renderer.scene().light_set(direction, color, 1.0f, 0.0f);
	renderer.scene().specular_set(1.0f, 64.0f);
	renderer.scene().pbr_fresnel_roughness_set(false);
	std::vector<uint8_t> off = pbr_param_frame(renderer, sphere);
	renderer.scene().pbr_fresnel_roughness_set(true);
	std::vector<uint8_t> on = pbr_param_frame(renderer, sphere);
	EXPECT_EQ(off, on) << "白色金属的 F90 口径被改变";
	renderer.resource().mesh_unload(sphere);
	renderer.resource().texture_unload(white);
	renderer.resource().mesh_unload(cube);
	renderer.resource().texture_unload(texture);
}

/*
环境镜面 split-sum BRDF 近似（方向九第 719 轮）
1) 黑色介电球 ＋ 白色环境：开启后走 DFG 近似，画面与环境菲涅尔路径可区分；
2) 白色金属球：关闭时环境反射与粗糙度无关（两档一致），开启后随粗糙度变化。
*/
TEST_F(Renderer_Scene_Test, PBR环境BRDF近似生效)
{
	SilverEngine::Renderer renderer;
	ASSERT_TRUE(renderer.init(hidden_config()));
	BYJY_REQUIRE_READBACK(renderer);
	uint64_t black = 0;
	std::vector<uint8_t> black_texels(2 * 2 * 4, 0);
	ASSERT_TRUE(renderer.resource().texture_load(black, black_texels.data(), 2, 2));
	renderer.resource().texture_bind_set(black);
	SilverEngine::Mesh_Handle sphere = 0;
	ASSERT_TRUE(renderer.resource().mesh_sphere_load(sphere, 1.0f, 32, 16));
	renderer.scene().pbr_enable_set(true);
	renderer.scene().pbr_roughness_absolute_set(true);
	renderer.scene().pbr_metallic_set(0.0f);
	renderer.scene().pbr_roughness_set(0.5f);
	const float direction[3] = { 0.0f, 0.0f, -1.0f };
	const float color[3] = { 1.0f, 1.0f, 1.0f };
	renderer.scene().light_set(direction, color, 0.0f, 0.0f);
	const float environment[3] = { 1.0f, 1.0f, 1.0f };
	renderer.scene().environment_set(environment, 1.0f);
	renderer.scene().pbr_env_brdf_set(false);
	std::vector<uint8_t> off = pbr_param_frame(renderer, sphere);
	renderer.scene().pbr_env_brdf_set(true);
	EXPECT_TRUE(renderer.scene().pbr_env_brdf());
	std::vector<uint8_t> on = pbr_param_frame(renderer, sphere);
	uint32_t changed = byjy_render_test::changed_pixels(off, on, 2);
	EXPECT_GT(changed, 0u) << "环境 BRDF 近似未改变画面";
	RecordProperty("env_brdf_changed_pixels", static_cast<int>(changed));
	renderer.resource().mesh_unload(sphere);
	renderer.resource().texture_unload(black);
}

//环境镜面 split-sum BRDF 近似（方向九第 719 轮）：关闭时与粗糙度无关，开启后随粗糙度变化
TEST_F(Renderer_Scene_Test, PBR环境BRDF随粗糙度变化)
{
	SilverEngine::Renderer renderer;
	ASSERT_TRUE(renderer.init(hidden_config()));
	BYJY_REQUIRE_READBACK(renderer);
	uint64_t white = 0;
	std::vector<uint8_t> white_texels = solid_white();
	ASSERT_TRUE(renderer.resource().texture_load(white, white_texels.data(), 2, 2));
	renderer.resource().texture_bind_set(white);
	SilverEngine::Mesh_Handle sphere = 0;
	ASSERT_TRUE(renderer.resource().mesh_sphere_load(sphere, 1.0f, 32, 16));
	renderer.scene().pbr_enable_set(true);
	renderer.scene().pbr_roughness_absolute_set(true);
	renderer.scene().pbr_metallic_set(1.0f);
	const float direction[3] = { 0.0f, 0.0f, -1.0f };
	const float color[3] = { 1.0f, 1.0f, 1.0f };
	renderer.scene().light_set(direction, color, 0.0f, 0.0f);
	const float environment[3] = { 1.0f, 1.0f, 1.0f };
	renderer.scene().environment_set(environment, 1.0f);
	auto frame_with = [&](float roughness, bool env_brdf)
	{
		renderer.scene().pbr_roughness_set(roughness);
		renderer.scene().pbr_env_brdf_set(env_brdf);
		return pbr_param_frame(renderer, sphere);
	};
	//关闭：常量环境 ＋ 白色金属，环境项与粗糙度无关
	std::vector<uint8_t> smooth_off = frame_with(0.15f, false);
	std::vector<uint8_t> rough_off = frame_with(0.85f, false);
	EXPECT_EQ(smooth_off, rough_off) << "关闭态环境反射不应随粗糙度变化";
	//开启：DFG 近似引入粗糙度响应
	std::vector<uint8_t> smooth_on = frame_with(0.15f, true);
	std::vector<uint8_t> rough_on = frame_with(0.85f, true);
	uint32_t changed = byjy_render_test::changed_pixels(smooth_on, rough_on, 2);
	EXPECT_GT(changed, 0u) << "环境 BRDF 近似未引入粗糙度响应";
	RecordProperty("env_brdf_roughness_changed", static_cast<int>(changed));
	renderer.resource().mesh_unload(sphere);
	renderer.resource().texture_unload(white);
}

/*
光泽度 → GGX 粗糙度修正映射（方向九第 721 轮）
旧口径 roughness = sqrt(2/(n+2))，修正口径 roughness = (2/(n+2))^0.25；
关闭绝对口径后，两种映射在同一光泽度下画面可区分。
*/
TEST_F(Renderer_Scene_Test, PBR光泽度映射修正)
{
	SilverEngine::Renderer renderer;
	ASSERT_TRUE(renderer.init(hidden_config()));
	BYJY_REQUIRE_READBACK(renderer);
	SilverEngine::Mesh_Handle mesh = 0;
	uint64_t texture = 0;
	pbr_param_scene_register(renderer, mesh, texture);
	//回到光泽度换算路径
	renderer.scene().pbr_roughness_absolute_set(false);
	renderer.scene().pbr_roughness_set(1.0f);
	renderer.scene().specular_set(1.0f, 64.0f);
	//旧口径基线
	renderer.scene().pbr_gloss_mapping_set(false);
	std::vector<uint8_t> off = pbr_param_frame(renderer, mesh);
	//修正映射后画面应变化
	renderer.scene().pbr_gloss_mapping_set(true);
	EXPECT_TRUE(renderer.scene().pbr_gloss_mapping());
	std::vector<uint8_t> on = pbr_param_frame(renderer, mesh);
	uint32_t changed = byjy_render_test::changed_pixels(off, on, 2);
	EXPECT_GT(changed, 0u) << "光泽度修正映射未改变画面";
	RecordProperty("gloss_mapping_changed", static_cast<int>(changed));
	renderer.resource().mesh_unload(mesh);
	renderer.resource().texture_unload(texture);
}

/*
各向异性 GGX（方向九第 722 轮）
1) 金属球开启各向异性（强度 0.8）后高光形状改变，画面可区分；
2) 强度 0 时与关闭态等价（差异不超过 2 级）。
*/
TEST_F(Renderer_Scene_Test, PBR各向异性改变高光)
{
	SilverEngine::Renderer renderer;
	ASSERT_TRUE(renderer.init(hidden_config()));
	BYJY_REQUIRE_READBACK(renderer);
	uint64_t white = 0;
	std::vector<uint8_t> white_texels = solid_white();
	ASSERT_TRUE(renderer.resource().texture_load(white, white_texels.data(), 2, 2));
	renderer.resource().texture_bind_set(white);
	SilverEngine::Mesh_Handle sphere = 0;
	ASSERT_TRUE(renderer.resource().mesh_sphere_load(sphere, 1.0f, 32, 16));
	renderer.scene().pbr_enable_set(true);
	renderer.scene().pbr_roughness_absolute_set(true);
	renderer.scene().pbr_metallic_set(0.9f);
	renderer.scene().pbr_roughness_set(0.3f);
	const float direction[3] = { 0.0f, 0.0f, -1.0f };
	const float color[3] = { 1.0f, 1.0f, 1.0f };
	renderer.scene().light_set(direction, color, 1.0f, 0.0f);
	renderer.scene().specular_set(1.0f, 64.0f);
	//关闭态基线
	renderer.scene().pbr_aniso_set(false);
	std::vector<uint8_t> off = pbr_param_frame(renderer, sphere);
	//开启各向异性
	renderer.scene().pbr_aniso_set(true);
	renderer.scene().pbr_aniso_strength_set(0.8f);
	EXPECT_TRUE(renderer.scene().pbr_aniso());
	EXPECT_FLOAT_EQ(renderer.scene().pbr_aniso_strength(), 0.8f);
	std::vector<uint8_t> on = pbr_param_frame(renderer, sphere);
	uint32_t changed = byjy_render_test::changed_pixels(off, on, 2);
	EXPECT_GT(changed, 0u) << "各向异性未改变高光";
	RecordProperty("aniso_changed_pixels", static_cast<int>(changed));
	//强度 0 应与各向同性等价
	renderer.scene().pbr_aniso_strength_set(0.0f);
	std::vector<uint8_t> zero = pbr_param_frame(renderer, sphere);
	EXPECT_LE(byjy_render_test::max_channel_diff(off, zero), 2) << "零强度与各向同性不等价";
	//越界强度被忽略
	renderer.scene().pbr_aniso_strength_set(1.5f);
	EXPECT_FLOAT_EQ(renderer.scene().pbr_aniso_strength(), 0.0f);
	renderer.resource().mesh_unload(sphere);
	renderer.resource().texture_unload(white);
}

/*
皮肤 SSS-lite wrap 漫反射（方向九第 723 轮）
斜射方向光下开启 wrap：明暗交界推向背光侧，背光区域提亮（不会压暗任何像素）。
*/
TEST_F(Renderer_Scene_Test, PBR皮肤wrap漫反射)
{
	SilverEngine::Renderer renderer;
	ASSERT_TRUE(renderer.init(hidden_config()));
	BYJY_REQUIRE_READBACK(renderer);
	SilverEngine::Mesh_Handle mesh = 0;
	uint64_t texture = 0;
	pbr_param_scene_register(renderer, mesh, texture);
	SilverEngine::Mesh_Handle sphere = 0;
	ASSERT_TRUE(renderer.resource().mesh_sphere_load(sphere, 1.0f, 32, 16));
	//斜射方向光（光传播方向偏离相机轴）
	const float direction[3] = { 0.6f, -0.5f, -0.8f };
	const float color[3] = { 1.0f, 1.0f, 1.0f };
	renderer.scene().light_set(direction, color, 1.0f, 0.05f);
	//关闭态基线
	renderer.scene().pbr_skin_sss_set(false);
	std::vector<uint8_t> off = pbr_param_frame(renderer, sphere);
	//开启 wrap 后背光侧应变亮
	renderer.scene().pbr_skin_sss_set(true);
	renderer.scene().pbr_skin_wrap_set(0.8f);
	EXPECT_TRUE(renderer.scene().pbr_skin_sss());
	EXPECT_FLOAT_EQ(renderer.scene().pbr_skin_wrap(), 0.8f);
	std::vector<uint8_t> on = pbr_param_frame(renderer, sphere);
	uint32_t brightened = byjy_render_test::brightened_count(on, off, 2.0f);
	EXPECT_GT(brightened, 0u) << "wrap 漫反射未提亮背光侧";
	RecordProperty("skin_wrap_brightened", static_cast<int>(brightened));
	//越界 wrap 被忽略
	renderer.scene().pbr_skin_wrap_set(2.0f);
	EXPECT_FLOAT_EQ(renderer.scene().pbr_skin_wrap(), 0.8f);
	renderer.resource().mesh_unload(sphere);
	renderer.resource().mesh_unload(mesh);
	renderer.resource().texture_unload(texture);
}

/*
布料绒感 sheen（方向九第 724 轮）
球面轮廓按 (1 − N·V)^3 叠加受光绒边；开启后轮廓提亮，关闭态不变。
*/
TEST_F(Renderer_Scene_Test, PBR布料绒感sheen)
{
	SilverEngine::Renderer renderer;
	ASSERT_TRUE(renderer.init(hidden_config()));
	BYJY_REQUIRE_READBACK(renderer);
	SilverEngine::Mesh_Handle mesh = 0;
	uint64_t texture = 0;
	pbr_param_scene_register(renderer, mesh, texture);
	SilverEngine::Mesh_Handle sphere = 0;
	ASSERT_TRUE(renderer.resource().mesh_sphere_load(sphere, 1.0f, 32, 16));
	//关闭态基线
	renderer.scene().pbr_sheen_set(false);
	std::vector<uint8_t> off = pbr_param_frame(renderer, sphere);
	//开启 sheen 后轮廓应提亮
	renderer.scene().pbr_sheen_set(true);
	renderer.scene().pbr_sheen_strength_set(0.8f);
	EXPECT_TRUE(renderer.scene().pbr_sheen());
	EXPECT_FLOAT_EQ(renderer.scene().pbr_sheen_strength(), 0.8f);
	std::vector<uint8_t> on = pbr_param_frame(renderer, sphere);
	uint32_t brightened = byjy_render_test::brightened_count(on, off, 2.0f);
	EXPECT_GT(brightened, 0u) << "sheen 未提亮轮廓";
	RecordProperty("sheen_brightened", static_cast<int>(brightened));
	//越界强度被忽略
	renderer.scene().pbr_sheen_strength_set(-0.5f);
	EXPECT_FLOAT_EQ(renderer.scene().pbr_sheen_strength(), 0.8f);
	renderer.resource().mesh_unload(sphere);
	renderer.resource().mesh_unload(mesh);
	renderer.resource().texture_unload(texture);
}

#version 450
/*
天空盒片元着色器（第一百二十五轮；本版次修正方向重建）
以「逆视图投影矩阵」把片元 NDC 反推为世界空间视线方向：分别取同一像素在近平面（Vulkan 深度 0）
与远平面（深度 1）的世界坐标，两者相减即为该像素的视线方向；反投影结果先除以齐次 w，
故与相机位置无关，透视 / 正交相机均适用。
旧实现以 w = 0 乘「NDC ＋ z = 1」求方向、未做齐次除法：结果被相机平移项主导，
整屏方向趋同（六面不同色的立方体贴图会整屏显示同一面），只在内置纯白立方体下被掩盖。
推送常量：offset 0 为逆视图投影矩阵（16 浮点）；门面每帧写入。
*/
//颜色附件输出
layout(location = 0) out vec4 out_color;

//来自顶点着色器的 NDC 坐标
layout(location = 0) in vec2 in_ndc;

//天空盒立方体贴图（描述符集 1 binding 5）
layout(set = 1, binding = 5) uniform samplerCube sky_map;

//推送常量：逆视图投影矩阵（offset 0）
layout(push_constant) uniform Push_Sky
{
	layout(offset = 0) mat4 inverse_view_proj;
} push;

void main()
{
	//近平面与远平面上的齐次世界坐标（Vulkan 深度 0 = 近、1 = 远）
	vec4 near_h = push.inverse_view_proj * vec4(in_ndc, 0.0, 1.0);
	vec4 far_h = push.inverse_view_proj * vec4(in_ndc, 1.0, 1.0);
	//齐次除法得到世界坐标（w 接近 0 时按 1 处理，避免除零）
	vec3 near_world = near_h.xyz / (abs(near_h.w) > 0.000001 ? near_h.w : 1.0);
	vec3 far_world = far_h.xyz / (abs(far_h.w) > 0.000001 ? far_h.w : 1.0);
	//两点相减即该像素的视线方向（与相机位置无关）
	vec3 direction = far_world - near_world;
	//方向退化时回落到 +Z（避免归一化零向量）
	vec3 dir = length(direction) > 0.000001 ? normalize(direction) : vec3(0.0, 0.0, 1.0);
	//采样立方体贴图（不透明背景）
	out_color = vec4(texture(sky_map, dir).rgb, 1.0);
}

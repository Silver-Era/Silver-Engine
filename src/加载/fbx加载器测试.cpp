//FBX 加载器测试：最小 ASCII FBX 解析、缺法线补齐、选项控制、非法输入拒绝与清空
#include <gtest/gtest.h>

//获取 FBX 加载器
#include "Engine/EngineFoundation/src/loader/assets/Fbx_Loader/fbx加载器.h"

namespace
{
	//临时文件目录（相对可执行文件目录）
	std::filesystem::path fbx_dir(void)
	{
		return std::filesystem::path(L"out") / std::filesystem::path(L"fbx加载器测试");
	}

	//临时文件的宽字符路径
	std::filesystem::path fbx_wide(const std::string& name)
	{
		std::u8string u8(reinterpret_cast<const char8_t*>(name.data()), name.size());
		return fbx_dir() / std::filesystem::path(u8);
	}

	//临时文件的 UTF-8 窄路径（供接口入参）
	std::string fbx_text(const std::string& name)
	{
		return std::string("out/fbx加载器测试/") + name;
	}

	//写文本文件（目录自动创建）
	void write_text(const std::string& name, const std::string& text)
	{
		std::error_code code;
		std::filesystem::create_directories(fbx_dir(), code);
		std::ofstream file(fbx_wide(name), std::ios::binary | std::ios::trunc);
		file.write(text.data(), static_cast<std::streamsize>(text.size()));
	}

	//最小 ASCII FBX 7.4（单三角网格 ＋ 单材质，无显式法线）
	std::string minimal_ascii_fbx(void)
	{
		return
			"; FBX 7.4.0 project file\n"
			"FBXHeaderExtension:  {\n"
			"\tFBXHeaderVersion: 1003\n"
			"\tFBXVersion: 7400\n"
			"}\n"
			"GlobalSettings:  {\n"
			"\tVersion: 1000\n"
			"\tProperties70:  {\n"
			"\t\tP: \"UnitScaleFactor\", \"double\", \"Number\", \"\",1\n"
			"\t}\n"
			"}\n"
			"Objects:  {\n"
			"\tGeometry: 100, \"Geometry::Tri\", \"Mesh\" {\n"
			"\t\tVertices: *9 {\n"
			"\t\t\ta: 0,0,0,1,0,0,0,1,0\n"
			"\t\t}\n"
			"\t\tPolygonVertexIndex: *3 {\n"
			"\t\t\ta: 0,1,-3\n"
			"\t\t}\n"
			"\t}\n"
			"\tModel: 200, \"Model::Tri\", \"Mesh\" {\n"
			"\t\tVersion: 232\n"
			"\t\tProperties70:  {\n"
			"\t\t}\n"
			"\t\tShading: T\n"
			"\t\tCulling: \"CullingOff\"\n"
			"\t}\n"
			"\tMaterial: 300, \"Material::Red\", \"\" {\n"
			"\t\tVersion: 102\n"
			"\t\tShadingModel: \"phong\"\n"
			"\t\tProperties70:  {\n"
			"\t\t\tP: \"DiffuseColor\", \"Color\", \"\", \"A\",0.8,0.1,0.1\n"
			"\t\t}\n"
			"\t}\n"
			"}\n"
			"Connections:  {\n"
			"\tC: \"OO\",200,0\n"
			"\tC: \"OO\",100,200\n"
			"\tC: \"OO\",300,200\n"
			"}\n";
	}

	//构造占位结果（验证失败清空）
	SilverEngine::Fbx_Asset placeholder_asset(void)
	{
		SilverEngine::Fbx_Asset asset;
		asset.materials.push_back(SilverEngine::Fbx_Material{});
		asset.textures.push_back(SilverEngine::Fbx_Texture{});
		asset.bones.push_back(SilverEngine::Fbx_Bone{});
		asset.animations.push_back(SilverEngine::Fbx_Animation{});
		return asset;
	}
}

//最小 ASCII FBX：解析出单图元三角网格、材质与补齐的面法线
TEST(Fbx_Loader_Test, 最小ASCII解析)
{
	//准备
	write_text("三角.fbx", minimal_ascii_fbx());
	SilverEngine::Fbx_Asset asset;
	ASSERT_TRUE(SilverEngine::Fbx_Loader::load_file(fbx_text("三角.fbx"), asset));

	//网格与图元
	ASSERT_EQ(asset.meshes.size(), 1u);
	EXPECT_EQ(asset.meshes[0].name, "Tri");
	ASSERT_EQ(asset.meshes[0].primitives.size(), 1u);
	const SilverEngine::Fbx_Primitive& primitive = asset.meshes[0].primitives[0];
	EXPECT_EQ(primitive.data.vertices.size(), 3u);
	EXPECT_EQ(primitive.data.indices.size(), 3u);
	EXPECT_FALSE(primitive.data.indices[0] == primitive.data.indices[1]);
	EXPECT_TRUE(primitive.skinned_vertices.empty());
	EXPECT_EQ(primitive.bone_count, 0u);

	//位置与 UV（缺 UV 填 0；默认单位归一化：UnitScaleFactor = 1 → 厘米口径 ×0.01）
	EXPECT_FLOAT_EQ(primitive.data.vertices[0].position[0], 0.0f);
	EXPECT_FLOAT_EQ(primitive.data.vertices[1].position[0], 0.01f);
	EXPECT_FLOAT_EQ(primitive.data.vertices[2].position[1], 0.01f);
	EXPECT_FLOAT_EQ(primitive.data.vertices[0].uv[0], 0.0f);
	EXPECT_FLOAT_EQ(primitive.data.vertices[0].uv[1], 0.0f);

	//缺法线按面法线补齐（+Z）
	for (const SilverEngine::Vertex& vertex : primitive.data.vertices)
	{
		EXPECT_FLOAT_EQ(vertex.normal[0], 0.0f);
		EXPECT_FLOAT_EQ(vertex.normal[1], 0.0f);
		EXPECT_NEAR(vertex.normal[2], 1.0f, 1e-5f);
	}

	//材质与图元材质下标
	ASSERT_EQ(asset.materials.size(), 1u);
	EXPECT_EQ(asset.materials[0].name, "Red");
	EXPECT_EQ(primitive.material, 0);
	EXPECT_NEAR(asset.materials[0].base_color[0], 0.8f, 1e-4f);
	EXPECT_NEAR(asset.materials[0].base_color[1], 0.1f, 1e-4f);
	EXPECT_NEAR(asset.materials[0].base_color[2], 0.1f, 1e-4f);
	EXPECT_EQ(asset.materials[0].alpha_mode, 0);

	//无骨架与动画
	EXPECT_TRUE(asset.bones.empty());
	EXPECT_TRUE(asset.animations.empty());
}

//选项：关闭动画解析仍可加载；体量上限拒绝
TEST(Fbx_Loader_Test, 选项与体量上限)
{
	//准备
	write_text("三角选项.fbx", minimal_ascii_fbx());
	SilverEngine::Fbx_Load_Options options;
	options.load_animation = false;
	SilverEngine::Fbx_Asset asset;
	ASSERT_TRUE(SilverEngine::Fbx_Loader::load_file(fbx_text("三角选项.fbx"), asset, options));
	EXPECT_EQ(asset.meshes.size(), 1u);
	EXPECT_TRUE(asset.animations.empty());

	//关闭单位归一化：保留 FBX 原始数值
	SilverEngine::Fbx_Load_Options raw_options;
	raw_options.normalize_units = false;
	SilverEngine::Fbx_Asset raw_asset;
	ASSERT_TRUE(SilverEngine::Fbx_Loader::load_file(fbx_text("三角选项.fbx"), raw_asset, raw_options));
	ASSERT_EQ(raw_asset.meshes.size(), 1u);
	ASSERT_FALSE(raw_asset.meshes[0].primitives.empty());
	EXPECT_FLOAT_EQ(raw_asset.meshes[0].primitives[0].data.vertices[1].position[0], 1.0f);

	//体量上限小于文件实际大小
	options.file_size_limit = 8;
	SilverEngine::Fbx_Asset limited = placeholder_asset();
	EXPECT_FALSE(SilverEngine::Fbx_Loader::load_file(fbx_text("三角选项.fbx"), limited, options));
	EXPECT_TRUE(limited.meshes.empty());
	EXPECT_TRUE(limited.materials.empty());
	EXPECT_TRUE(limited.textures.empty());
	EXPECT_TRUE(limited.bones.empty());
	EXPECT_TRUE(limited.animations.empty());
}

//非法输入：缺文件 / 空文件 / 非 FBX / 损坏内容均拒绝并清空输出
TEST(Fbx_Loader_Test, 非法输入拒绝并清空)
{
	//缺文件
	SilverEngine::Fbx_Asset asset = placeholder_asset();
	EXPECT_FALSE(SilverEngine::Fbx_Loader::load_file(fbx_text("不存在.fbx"), asset));
	EXPECT_TRUE(asset.meshes.empty());
	EXPECT_TRUE(asset.materials.empty());
	EXPECT_TRUE(asset.bones.empty());

	//空路径
	asset = placeholder_asset();
	EXPECT_FALSE(SilverEngine::Fbx_Loader::load_file("", asset));
	EXPECT_TRUE(asset.meshes.empty());

	//空文件
	write_text("空.fbx", "");
	asset = placeholder_asset();
	EXPECT_FALSE(SilverEngine::Fbx_Loader::load_file(fbx_text("空.fbx"), asset));
	EXPECT_TRUE(asset.meshes.empty());

	//非 FBX 文本
	write_text("非FBX.fbx", "hello world, not an fbx file");
	asset = placeholder_asset();
	EXPECT_FALSE(SilverEngine::Fbx_Loader::load_file(fbx_text("非FBX.fbx"), asset));
	EXPECT_TRUE(asset.meshes.empty());

	//截断的二进制 FBX 头
	write_text("损坏.fbx", std::string("Kaydara FBX Binary  \x00\x1a\x00", 23));
	asset = placeholder_asset();
	EXPECT_FALSE(SilverEngine::Fbx_Loader::load_file(fbx_text("损坏.fbx"), asset));
	EXPECT_TRUE(asset.meshes.empty());
}

//最小 ASCII FBX 动画夹具（动画栈 ＋ 单平移曲线：0 → 10）
std::string minimal_ascii_animation_fbx(void)
{
	return
		"; FBX 7.4.0 project file\n"
		"FBXHeaderExtension:  {\n"
		"\tFBXHeaderVersion: 1003\n"
		"\tFBXVersion: 7400\n"
		"}\n"
		"GlobalSettings:  {\n"
		"\tVersion: 1000\n"
		"\tProperties70:  {\n"
		"\t\tP: \"UnitScaleFactor\", \"double\", \"Number\", \"\",1\n"
		"\t}\n"
		"}\n"
		"Objects:  {\n"
		"\tAnimationStack: 400, \"AnimStack::Take 001\", \"\" {\n"
		"\t\tProperties70:  {\n"
		"\t\t\tP: \"LocalStart\", \"KTime\", \"Time\", \"\",0\n"
		"\t\t\tP: \"LocalStop\", \"KTime\", \"Time\", \"\",46186158000\n"
		"\t\t\tP: \"ReferenceStart\", \"KTime\", \"Time\", \"\",0\n"
		"\t\t\tP: \"ReferenceStop\", \"KTime\", \"Time\", \"\",46186158000\n"
		"\t\t}\n"
		"\t}\n"
		"\tAnimationLayer: 401, \"AnimLayer::BaseLayer\", \"\" {\n"
		"\t}\n"
		"\tAnimationCurveNode: 402, \"AnimCurveNode::T\", \"\" {\n"
		"\t\tProperties70:  {\n"
		"\t\t\tP: \"d|X\", \"Number\", \"\", \"A\",0\n"
		"\t\t\tP: \"d|Y\", \"Number\", \"\", \"A\",0\n"
		"\t\t\tP: \"d|Z\", \"Number\", \"\", \"A\",0\n"
		"\t\t}\n"
		"\t}\n"
		"\tAnimationCurve: 403, \"AnimCurve::\", \"\" {\n"
		"\t\tDefault: 0\n"
		"\t\tKeyVer: 4008\n"
		"\t\tKeyTime: *2 {\n"
		"\t\t\ta: 0,46186158000\n"
		"\t\t}\n"
		"\t\tKeyValueFloat: *2 {\n"
		"\t\t\ta: 0,10\n"
		"\t\t}\n"
		"\t\tKeyAttrFlags: *1 {\n"
		"\t\t\ta: 24836\n"
		"\t\t}\n"
		"\t\tKeyAttrDataFloat: *4 {\n"
		"\t\t\ta: 0,0,0,0\n"
		"\t\t}\n"
		"\t\tKeyAttrRefCount: *1 {\n"
		"\t\t\ta: 2\n"
		"\t\t}\n"
		"\t}\n"
		"\tModel: 200, \"Model::Bone\", \"LimbNode\" {\n"
		"\t\tVersion: 232\n"
		"\t\tProperties70:  {\n"
		"\t\t\tP: \"Lcl Translation\", \"Lcl Translation\", \"\", \"A\",0,0,0\n"
		"\t\t}\n"
		"\t}\n"
		"}\n"
		"Connections:  {\n"
		"\tC: \"OO\",200,0\n"
		"\tC: \"OO\",403,402\n"
		"\tC: \"OP\",403,402, \"d|X\"\n"
		"\tC: \"OO\",402,401\n"
		"\tC: \"OO\",401,400\n"
		"\tC: \"OP\",402,200, \"Lcl Translation\"\n"
		"}\n";
}

//最小动画：轨道骨骼名 / 通道 / 时间转秒 / 平移关键帧按单位归一化缩放
TEST(Fbx_Loader_Test, 最小动画解析与归一化)
{
	write_text("动画.fbx", minimal_ascii_animation_fbx());
	SilverEngine::Fbx_Asset asset;
	ASSERT_TRUE(SilverEngine::Fbx_Loader::load_file(fbx_text("动画.fbx"), asset));
	ASSERT_EQ(asset.animations.size(), 1u);
	const SilverEngine::Fbx_Animation& animation = asset.animations[0];
	EXPECT_EQ(animation.name, "Take 001");
	EXPECT_NEAR(animation.duration, 1.0f, 1e-3f);
	ASSERT_EQ(animation.tracks.size(), 3u);
	const SilverEngine::Fbx_Animation_Track& translation = animation.tracks[0];
	EXPECT_EQ(translation.bone, "Bone");
	EXPECT_EQ(translation.channel, SilverEngine::Fbx_Channel::Translation);
	ASSERT_EQ(translation.keys.size(), 2u);
	EXPECT_NEAR(translation.keys.front().time, 0.0f, 1e-4f);
	EXPECT_NEAR(translation.keys.back().time, 1.0f, 1e-3f);
	//原始 10 经厘米口径归一化 ×0.01 → 0.1
	EXPECT_NEAR(translation.keys.back().value[0], 0.1f, 1e-3f);

	//关闭归一化：保留原始 10
	SilverEngine::Fbx_Load_Options raw_options;
	raw_options.normalize_units = false;
	SilverEngine::Fbx_Asset raw_asset;
	ASSERT_TRUE(SilverEngine::Fbx_Loader::load_file(fbx_text("动画.fbx"), raw_asset, raw_options));
	ASSERT_EQ(raw_asset.animations.size(), 1u);
	ASSERT_FALSE(raw_asset.animations[0].tracks.empty());
	EXPECT_NEAR(raw_asset.animations[0].tracks[0].keys.back().value[0], 10.0f, 1e-3f);
}

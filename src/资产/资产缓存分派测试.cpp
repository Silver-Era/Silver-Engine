//资产缓存分派测试：共享 / 异步网格按扩展名分派 FBX 与 glTF，FBX 材质库与动画片段共享加载
#include <gtest/gtest.h>
#include <chrono>
#include <thread>

#include "src/测试辅助/渲染测试辅助.h"
#include "Engine/EngineRenderer/src/render/Asset/资产缓存.h"

using namespace byjy_render_test;

namespace
{
	//临时文件目录（纯 ASCII：测试写文件用窄路径，避免本地编码差异）
	const char* const CACHE_TEST_DIR = "out/asset_cache_dispatch_test/";

	//写文本文件（目录自动创建）
	void write_text(const std::string& name, const std::string& text)
	{
		std::error_code code;
		std::filesystem::create_directories(std::filesystem::path(CACHE_TEST_DIR), code);
		std::ofstream file(std::string(CACHE_TEST_DIR) + name, std::ios::binary | std::ios::trunc);
		file.write(text.data(), static_cast<std::streamsize>(text.size()));
	}

	//清理临时目录
	void directory_clean(void)
	{
		std::error_code code;
		std::filesystem::remove_all(std::filesystem::path(CACHE_TEST_DIR), code);
	}

	//最小 ASCII FBX 7.4（单三角网格 ＋ 单材质）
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

	//最小 ASCII FBX 动画（单动画栈 ＋ 单平移曲线）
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

	//最小 glTF（单三角网格；缓冲区为 data URI）
	std::string minimal_gltf(void)
	{
		return
			"{\"asset\":{\"version\":\"2.0\"},"
			"\"buffers\":[{\"byteLength\":42,\"uri\":\"data:application/octet-stream;base64,"
			"AAAAAAAAAAAAAAAAAACAPwAAAAAAAAAAAAAAAAAAgD8AAAAAAAABAAIA\"}],"
			"\"bufferViews\":[{\"buffer\":0,\"byteOffset\":0,\"byteLength\":36},"
			"{\"buffer\":0,\"byteOffset\":36,\"byteLength\":6}],"
			"\"accessors\":[{\"bufferView\":0,\"componentType\":5126,\"count\":3,\"type\":\"VEC3\"},"
			"{\"bufferView\":1,\"componentType\":5123,\"count\":3,\"type\":\"SCALAR\"}],"
			"\"meshes\":[{\"primitives\":[{\"attributes\":{\"POSITION\":0},\"indices\":1,\"mode\":4}]}],"
			"\"nodes\":[{\"mesh\":0}],\"scenes\":[{\"nodes\":[0]}],\"scene\":0}";
	}

	//轮询异步任务直到完成（最多 1 秒）
	SilverEngine::Mesh_Handle async_wait(SilverEngine::Renderer& renderer, SilverEngine::Asset_Async_Task& task)
	{
		SilverEngine::Mesh_Handle handle = 0;
		for (int attempt = 0; attempt < 200; ++attempt)
		{
			if (SilverEngine::asset_mesh_async_poll(renderer, task, handle) && handle != 0)
				return handle;
			std::this_thread::sleep_for(std::chrono::milliseconds(5));
		}
		return 0;
	}
}

//共享网格：按扩展名分派 FBX / glTF，引用计数与失败不入缓存
TEST(Renderer_AssetCache_Dispatch_Test, 共享网格分派)
{
	directory_clean();
	write_text("tri.fbx", minimal_ascii_fbx());
	write_text("tri.gltf", minimal_gltf());
	SilverEngine::Renderer renderer;
	ASSERT_TRUE(renderer.init(hidden_config()));

	//FBX：同路径复用同一句柄
	SilverEngine::Mesh_Handle first = 0;
	ASSERT_TRUE(SilverEngine::asset_mesh_shared_load(renderer, first, std::string(CACHE_TEST_DIR) + "tri.fbx"));
	ASSERT_NE(first, 0u);
	EXPECT_EQ(SilverEngine::asset_cache_count(renderer), 1u);
	SilverEngine::Mesh_Handle second = 0;
	ASSERT_TRUE(SilverEngine::asset_mesh_shared_load(renderer, second, std::string(CACHE_TEST_DIR) + "tri.fbx"));
	EXPECT_EQ(first, second);
	EXPECT_EQ(SilverEngine::asset_cache_count(renderer), 1u);
	uint32_t vertex_count = 0;
	uint32_t index_count = 0;
	ASSERT_TRUE(renderer.resource().mesh_counts(first, &vertex_count, &index_count));
	EXPECT_EQ(vertex_count, 3u);
	EXPECT_EQ(index_count, 3u);
	//两次释放后条目移除
	SilverEngine::asset_mesh_release(renderer, first);
	EXPECT_EQ(SilverEngine::asset_cache_count(renderer), 1u);
	SilverEngine::asset_mesh_release(renderer, second);
	EXPECT_EQ(SilverEngine::asset_cache_count(renderer), 0u);

	//glTF：按扩展名分派
	SilverEngine::Mesh_Handle gltf_handle = 0;
	ASSERT_TRUE(SilverEngine::asset_mesh_shared_load(renderer, gltf_handle,
		std::string(CACHE_TEST_DIR) + "tri.gltf"));
	ASSERT_NE(gltf_handle, 0u);
	ASSERT_TRUE(renderer.resource().mesh_counts(gltf_handle, &vertex_count, &index_count));
	EXPECT_EQ(vertex_count, 3u);
	EXPECT_EQ(index_count, 3u);
	EXPECT_EQ(SilverEngine::asset_cache_count(renderer), 1u);
	SilverEngine::asset_mesh_release(renderer, gltf_handle);
	EXPECT_EQ(SilverEngine::asset_cache_count(renderer), 0u);

	//缺文件：失败且不入缓存
	SilverEngine::Mesh_Handle missing = 99;
	EXPECT_FALSE(SilverEngine::asset_mesh_shared_load(renderer, missing,
		std::string(CACHE_TEST_DIR) + "missing.fbx"));
	EXPECT_EQ(missing, 0u);
	EXPECT_EQ(SilverEngine::asset_cache_count(renderer), 0u);
	directory_clean();
}

//异步网格：按扩展名分派 FBX / glTF 后台解析、主线程建资源
TEST(Renderer_AssetCache_Dispatch_Test, 异步网格分派)
{
	directory_clean();
	write_text("tri.fbx", minimal_ascii_fbx());
	write_text("tri.gltf", minimal_gltf());
	SilverEngine::Renderer renderer;
	ASSERT_TRUE(renderer.init(hidden_config()));

	//FBX 异步
	SilverEngine::Asset_Async_Task fbx_task;
	ASSERT_TRUE(SilverEngine::asset_mesh_async_load(renderer, fbx_task,
		std::string(CACHE_TEST_DIR) + "tri.fbx"));
	const SilverEngine::Mesh_Handle fbx_handle = async_wait(renderer, fbx_task);
	ASSERT_NE(fbx_handle, 0u);
	uint32_t vertex_count = 0;
	uint32_t index_count = 0;
	ASSERT_TRUE(renderer.resource().mesh_counts(fbx_handle, &vertex_count, &index_count));
	EXPECT_EQ(vertex_count, 3u);
	EXPECT_EQ(index_count, 3u);
	//幂等轮询
	SilverEngine::Mesh_Handle again = 0;
	ASSERT_TRUE(SilverEngine::asset_mesh_async_poll(renderer, fbx_task, again));
	EXPECT_EQ(again, fbx_handle);
	renderer.resource().mesh_unload(fbx_handle);

	//glTF 异步
	SilverEngine::Asset_Async_Task gltf_task;
	ASSERT_TRUE(SilverEngine::asset_mesh_async_load(renderer, gltf_task,
		std::string(CACHE_TEST_DIR) + "tri.gltf"));
	const SilverEngine::Mesh_Handle gltf_handle = async_wait(renderer, gltf_task);
	ASSERT_NE(gltf_handle, 0u);
	ASSERT_TRUE(renderer.resource().mesh_counts(gltf_handle, &vertex_count, &index_count));
	EXPECT_EQ(vertex_count, 3u);
	EXPECT_EQ(index_count, 3u);
	renderer.resource().mesh_unload(gltf_handle);
	directory_clean();
}

//共享材质库：FBX 按扩展名分派并正常释放
TEST(Renderer_AssetCache_Dispatch_Test, 共享材质库分派FBX)
{
	directory_clean();
	write_text("tri.fbx", minimal_ascii_fbx());
	SilverEngine::Renderer renderer;
	ASSERT_TRUE(renderer.init(hidden_config()));
	std::vector<SilverEngine::Material_Handle> handles;
	ASSERT_TRUE(SilverEngine::asset_material_library_load(renderer,
		std::string(CACHE_TEST_DIR) + "tri.fbx", handles));
	ASSERT_EQ(handles.size(), 1u);
	EXPECT_NE(handles[0], 0u);
	EXPECT_EQ(SilverEngine::asset_cache_count(renderer), 1u);
	SilverEngine::asset_material_library_release(renderer, std::string(CACHE_TEST_DIR) + "tri.fbx");
	EXPECT_EQ(SilverEngine::asset_cache_count(renderer), 0u);
	directory_clean();
}

//共享动画：FBX 按 #下标 / #动画名 选择片段、引用复用、越界失败与热重载驱逐
TEST(Renderer_AssetCache_Dispatch_Test, 共享动画分派FBX)
{
	directory_clean();
	write_text("anim.fbx", minimal_ascii_animation_fbx());
	SilverEngine::Renderer renderer;
	ASSERT_TRUE(renderer.init(hidden_config()));
	const std::string anim_path = std::string(CACHE_TEST_DIR) + "anim.fbx";

	//下标选择器
	std::shared_ptr<SilverEngine::Animation_Clip> clip;
	ASSERT_TRUE(SilverEngine::asset_animation_shared_load(renderer, anim_path + "#0", clip));
	ASSERT_TRUE(clip != nullptr);
	EXPECT_EQ(clip->name, "Take 001");
	EXPECT_TRUE(SilverEngine::animation_clip_valid(*clip));
	EXPECT_EQ(SilverEngine::asset_cache_count(renderer), 1u);
	//同键复用同一片段
	std::shared_ptr<SilverEngine::Animation_Clip> same;
	ASSERT_TRUE(SilverEngine::asset_animation_shared_load(renderer, anim_path + "#0", same));
	EXPECT_EQ(clip, same);
	SilverEngine::asset_animation_release(renderer, anim_path + "#0");
	EXPECT_EQ(SilverEngine::asset_cache_count(renderer), 1u);
	SilverEngine::asset_animation_release(renderer, anim_path + "#0");
	EXPECT_EQ(SilverEngine::asset_cache_count(renderer), 0u);

	//名称选择器
	clip.reset();
	ASSERT_TRUE(SilverEngine::asset_animation_shared_load(renderer, anim_path + "#Take 001", clip));
	ASSERT_TRUE(clip != nullptr);
	EXPECT_EQ(clip->name, "Take 001");
	SilverEngine::asset_animation_release(renderer, anim_path + "#Take 001");
	EXPECT_EQ(SilverEngine::asset_cache_count(renderer), 0u);

	//越界下标失败且不入缓存
	clip.reset();
	EXPECT_FALSE(SilverEngine::asset_animation_shared_load(renderer, anim_path + "#9", clip));
	EXPECT_EQ(clip, nullptr);
	EXPECT_EQ(SilverEngine::asset_cache_count(renderer), 0u);

	//热重载驱逐
	clip.reset();
	ASSERT_TRUE(SilverEngine::asset_animation_shared_load(renderer, anim_path + "#0", clip));
	ASSERT_TRUE(SilverEngine::asset_cache_entry_evict(renderer, "anim", anim_path + "#0"));
	EXPECT_EQ(SilverEngine::asset_cache_count(renderer), 0u);
	directory_clean();
}

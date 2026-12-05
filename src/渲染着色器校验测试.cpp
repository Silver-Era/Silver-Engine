/*
渲染着色器校验测试（L1 无窗口）
覆盖：着色器目录缺失、着色器文件为空、字节码长度非 4 字节倍数、SPIR-V 魔数不匹配
      —— 四种异常着色器输入均应使初始化失败。
做法：在 out/ 下的临时目录（命名单用 ASCII，避免中文路径在本地码页下的解析歧义）
      伪造异常 .spv，设置 Renderer_Config::shader_dir 指向该目录，用例结束删除。
*/
#include <gtest/gtest.h>

//获取渲染器门面与配置
#include "Engine/EngineRenderer/src/render/Renderer/渲染器.h"
#include "测试辅助/渲染测试辅助.h"
//文件系统与文件流

namespace
{
	//临时着色器根目录（相对当前工作目录，纯 ASCII 命名）
	const char* shader_probe_dir = "out/test_tmp/render_shader_check";
	//「不存在的着色器目录」路径（用于目录缺失用例）
	const char* shader_missing_dir = "out/test_tmp/render_shader_missing";
	//渲染层运行期加载的顶点着色器文件名
	const char* vertex_shader_name = "场景.vert.spv";

	//以二进制写入指定字节内容到文件
	bool write_bytes(const std::filesystem::path& path, const void* data, std::size_t size)
	{
		//以二进制、截断方式打开
		std::ofstream stream(path, std::ios::binary | std::ios::trunc);
		//若打开失败
		if (!stream.is_open())
			return false;
		//写出字节
		stream.write(reinterpret_cast<const char*>(data), static_cast<std::streamsize>(size));
		stream.close();
		return true;
	}

	//构造隐藏窗口配置，并指定着色器目录
	SilverEngine::Renderer_Config shader_config(const std::string& shader_dir)
	{
		SilverEngine::Renderer_Config config;
		config.width = 320;
		config.height = 180;
		config.hidden = true;
		config.shader_dir = shader_dir;
		return config;
	}
}

//着色器校验测试夹具
class Renderer_Shader_Test : public ::testing::Test
{
protected:
	void SetUp() override
	{
		//清掉两处临时目录并重建着色器目录
		std::error_code code;
		std::filesystem::remove_all(shader_probe_dir, code);
		std::filesystem::remove_all(shader_missing_dir, code);
		std::filesystem::create_directories(shader_probe_dir, code);
	}
	void TearDown() override
	{
		//用例结束清理临时目录
		std::error_code code;
		std::filesystem::remove_all(shader_probe_dir, code);
		std::filesystem::remove_all(shader_missing_dir, code);
	}
};

//着色器目录不存在时初始化失败
TEST_F(Renderer_Shader_Test, 着色器目录缺失初始化失败)
{
	SilverEngine::Renderer renderer;
	//指向从未创建的目录
	EXPECT_FALSE(renderer.init(shader_config(shader_missing_dir)));
	EXPECT_FALSE(renderer.valid());
}

//着色器文件为空时初始化失败
TEST_F(Renderer_Shader_Test, 空着色器文件初始化失败)
{
	//创建零字节的顶点着色器
	const std::filesystem::path path = std::filesystem::path(shader_probe_dir) / vertex_shader_name;
	ASSERT_TRUE(write_bytes(path, nullptr, 0));
	SilverEngine::Renderer renderer;
	EXPECT_FALSE(renderer.init(shader_config(shader_probe_dir)));
	EXPECT_FALSE(renderer.valid());
}

//字节码长度非 4 字节倍数时初始化失败
TEST_F(Renderer_Shader_Test, 长度非四倍字节初始化失败)
{
	//六字节：含正确魔数但长度不是 4 的倍数
	const uint8_t bytes[6] = { 0x03, 0x02, 0x23, 0x07, 0x00, 0x00 };
	const std::filesystem::path path = std::filesystem::path(shader_probe_dir) / vertex_shader_name;
	ASSERT_TRUE(write_bytes(path, bytes, sizeof(bytes)));
	SilverEngine::Renderer renderer;
	EXPECT_FALSE(renderer.init(shader_config(shader_probe_dir)));
	EXPECT_FALSE(renderer.valid());
}

//SPIR-V 魔数不匹配时初始化失败
TEST_F(Renderer_Shader_Test, 魔数不匹配初始化失败)
{
	//八字节：长度为 4 的倍数但首字并非 SPIR-V 魔数
	const uint8_t bytes[8] = { 0x00, 0x00, 0x00, 0x00, 0x01, 0x01, 0x01, 0x01 };
	const std::filesystem::path path = std::filesystem::path(shader_probe_dir) / vertex_shader_name;
	ASSERT_TRUE(write_bytes(path, bytes, sizeof(bytes)));
	SilverEngine::Renderer renderer;
	EXPECT_FALSE(renderer.init(shader_config(shader_probe_dir)));
	EXPECT_FALSE(renderer.valid());
}

/*
着色器加载失败后的回滚契约（第十八轮）
失败点位于初始化第 ⑩ 步，其前已完成平台 / 实例 / 设备 / 表面 / 内存 / 交换链 / 帧 / 着色器模块，
故本用例实际检验这八步的逆序回滚：资源计数归零、尺寸归零、帧推进拒绝、关闭幂等。
*/
TEST_F(Renderer_Shader_Test, 着色器失败后回滚契约)
{
	SilverEngine::Renderer renderer;
	//指向从未创建的目录，使第 ⑩ 步失败
	ASSERT_FALSE(renderer.init(shader_config(shader_missing_dir)));
	EXPECT_FALSE(renderer.valid());
	//交换链尺寸归零（交换链已随回滚销毁）
	EXPECT_EQ(renderer.device().extent_width(), 0u);
	EXPECT_EQ(renderer.device().extent_height(), 0u);
	//资源计数全部归零（网格 / 纹理 / 管线 / 字体 / 渲染目标 / 材质）
	const SilverEngine::Renderer_Resource_Counts counts = renderer.resource_counts();
	EXPECT_EQ(counts.meshes, 0u);
	EXPECT_EQ(counts.textures, 0u);
	EXPECT_EQ(counts.pipelines, 0u);
	EXPECT_EQ(counts.fonts, 0u);
	EXPECT_EQ(counts.render_targets, 0u);
	EXPECT_EQ(counts.materials, 0u);
	//未初始化时推进一帧失败
	EXPECT_FALSE(renderer.frame_render());
	//失败后再关闭两次不得崩溃（幂等）
	renderer.shutdown();
	renderer.shutdown();
	EXPECT_FALSE(renderer.valid());
}

//着色器加载失败后可重新初始化成功（回滚未污染实现体）
TEST_F(Renderer_Shader_Test, 着色器失败后可重新初始化)
{
	SilverEngine::Renderer renderer;
	//先以缺失目录失败一次
	ASSERT_FALSE(renderer.init(shader_config(shader_missing_dir)));
	EXPECT_FALSE(renderer.valid());
	//再用默认着色器目录初始化（相对可执行目录的 shaders）
	SilverEngine::Renderer_Config good;
	good.width = 320;
	good.height = 180;
	good.hidden = true;
	ASSERT_TRUE(renderer.init(good)) << "失败回滚后重新初始化失败";
	EXPECT_TRUE(renderer.valid());
	//能正常推进一帧
	EXPECT_TRUE(renderer.frame_render());
	//关闭后仍可再次初始化
	renderer.shutdown();
	ASSERT_TRUE(renderer.init(good));
	EXPECT_TRUE(renderer.valid());
}

//失败与成功交替：反复初始化 / 关闭不得残留或二次销毁
TEST_F(Renderer_Shader_Test, 失败成功交替不残留)
{
	SilverEngine::Renderer renderer;
	SilverEngine::Renderer_Config good;
	good.width = 320;
	good.height = 180;
	good.hidden = true;
	//三轮「失败 → 成功 → 关闭」
	for (int round = 0; round < 3; ++round)
	{
		EXPECT_FALSE(renderer.init(shader_config(shader_missing_dir))) << "第 " << round << " 轮失败注入未生效";
		EXPECT_FALSE(renderer.valid());
		ASSERT_TRUE(renderer.init(good)) << "第 " << round << " 轮重初始化失败";
		EXPECT_TRUE(renderer.valid());
		EXPECT_TRUE(renderer.frame_render());
		renderer.shutdown();
		EXPECT_FALSE(renderer.valid());
	}
}

//资产元数据测试：默认构造、读写往返、非法内容拒绝、源路径解析、文件内容哈希
#include <gtest/gtest.h>

//获取资产元数据
#include "Engine/EngineFoundation/src/asset/资产元数据.h"

namespace
{
	//临时文件目录（相对可执行文件目录）
	std::filesystem::path meta_dir(void)
	{
		return std::filesystem::path(L"out") / std::filesystem::path(L"资产元数据测试");
	}

	//临时文件的宽字符路径
	std::filesystem::path meta_wide(const std::string& name)
	{
		const std::string text = name;
		std::u8string u8(reinterpret_cast<const char8_t*>(text.data()), text.size());
		return meta_dir() / std::filesystem::path(u8);
	}

	//临时文件的 UTF-8 窄路径（供读写接口入参）
	std::string meta_text(const std::string& name)
	{
		return std::string("out/资产元数据测试/") + name;
	}

	//写 UTF-8 文本文件（目录自动创建）
	void write_text(const std::string& name, const std::string& text)
	{
		std::error_code code;
		std::filesystem::create_directories(meta_dir(), code);
		std::ofstream file(meta_wide(name), std::ios::binary | std::ios::trunc);
		file << text;
	}
}

//默认构造：标识、类型与相对路径逐项写入
TEST(Asset_Meta_Test, 默认构造逐项写入)
{
	//已知标识
	const SilverEngine::Asset_Id id{ 0x11ull, 0x22ull };
	//构造默认元数据
	const SilverEngine::Asset_Meta meta = SilverEngine::asset_meta_default_build(
		id, SilverEngine::Asset_Type::Texture, "textures/角色.png");
	EXPECT_EQ(meta.id, id);
	EXPECT_EQ(meta.type, SilverEngine::Asset_Type::Texture);
	EXPECT_EQ(meta.source, "textures/角色.png");
	EXPECT_EQ(meta.importer, 1u);
	EXPECT_FALSE(meta.content_hash_valid);
	EXPECT_TRUE(meta.dependencies.empty());
}

//读写往返：标识、类型、哈希、导入设置与依赖逐项一致
TEST(Asset_Meta_Test, 读写往返逐项一致)
{
	//元数据
	SilverEngine::Asset_Meta meta;
	meta.id = SilverEngine::Asset_Id{ 0x0123456789abcdefull, 0xfedcba9876543210ull };
	meta.type = SilverEngine::Asset_Type::Material;
	meta.source = "materials/金属.mtl";
	meta.importer = 3;
	meta.content_hash = 0xe71fa2190541574bull;
	meta.content_hash_valid = true;
	meta.import = nlohmann::json::object({ {"srgb", false}, {"mips", true} });
	meta.dependencies.push_back(SilverEngine::Asset_Id{ 1, 2 });
	meta.dependencies.push_back(SilverEngine::Asset_Id{ 3, 4 });

	//写出后读回
	const std::string path = meta_text("往返.mtl.meta");
	ASSERT_TRUE(SilverEngine::asset_meta_write(meta, path));
	SilverEngine::Asset_Meta loaded;
	ASSERT_TRUE(SilverEngine::asset_meta_read(path, loaded));

	//逐项比对
	EXPECT_EQ(loaded.id, meta.id);
	EXPECT_EQ(loaded.type, meta.type);
	EXPECT_EQ(loaded.source, meta.source);
	EXPECT_EQ(loaded.importer, meta.importer);
	EXPECT_TRUE(loaded.content_hash_valid);
	EXPECT_EQ(loaded.content_hash, meta.content_hash);
	EXPECT_EQ(loaded.import, meta.import);
	ASSERT_EQ(loaded.dependencies.size(), 2u);
	EXPECT_EQ(loaded.dependencies[0], meta.dependencies[0]);
	EXPECT_EQ(loaded.dependencies[1], meta.dependencies[1]);
}

//读取：路径不存在时返回假并清空输出
TEST(Asset_Meta_Test, 读取不存在时清空输出)
{
	//哨兵元数据
	SilverEngine::Asset_Meta meta = SilverEngine::asset_meta_default_build(
		SilverEngine::Asset_Id{ 1, 1 }, SilverEngine::Asset_Type::Mesh, "x.obj");
	EXPECT_FALSE(SilverEngine::asset_meta_read(meta_text("不存在.obj.meta"), meta));
	//输出被清空（标识归零、路径为空）
	EXPECT_EQ(meta.id, SilverEngine::Asset_Id{});
	EXPECT_TRUE(meta.source.empty());
}

//读取：JSON 非法 / 字段缺失 / 标识非法 / 哈希非法一律拒绝
TEST(Asset_Meta_Test, 非法内容一律拒绝)
{
	//JSON 语法错误
	write_text("语法错误.meta", "{ 不是 JSON ");
	SilverEngine::Asset_Meta meta;
	EXPECT_FALSE(SilverEngine::asset_meta_read(meta_text("语法错误.meta"), meta));

	//缺 source 字段
	write_text("缺路径.meta",
		"{\"id\":\"0123456789abcdef0123456789abcdef\",\"type\":\"mesh\"}");
	EXPECT_FALSE(SilverEngine::asset_meta_read(meta_text("缺路径.meta"), meta));

	//标识非法
	write_text("标识非法.meta",
		"{\"id\":\"XYZ\",\"type\":\"mesh\",\"source\":\"a.obj\"}");
	EXPECT_FALSE(SilverEngine::asset_meta_read(meta_text("标识非法.meta"), meta));

	//哈希非法
	write_text("哈希非法.meta",
		"{\"id\":\"0123456789abcdef0123456789abcdef\",\"type\":\"mesh\","
		"\"source\":\"a.obj\",\"content_hash\":\"not-a-hash\"}");
	EXPECT_FALSE(SilverEngine::asset_meta_read(meta_text("哈希非法.meta"), meta));

	//依赖项非字符串
	write_text("依赖非法.meta",
		"{\"id\":\"0123456789abcdef0123456789abcdef\",\"type\":\"mesh\","
		"\"source\":\"a.obj\",\"dependencies\":[42]}");
	EXPECT_FALSE(SilverEngine::asset_meta_read(meta_text("依赖非法.meta"), meta));
}

//源路径解析：空根返回原路径，非空根拼接并规范化
TEST(Asset_Meta_Test, 源路径解析)
{
	//元数据
	const SilverEngine::Asset_Meta meta = SilverEngine::asset_meta_default_build(
		SilverEngine::Asset_Id{ 1, 2 }, SilverEngine::Asset_Type::Mesh, "meshes/立方体.obj");
	//空根原样返回
	EXPECT_EQ(SilverEngine::asset_meta_source_resolve(meta, ""), "meshes/立方体.obj");
	//非空根拼接
	EXPECT_EQ(SilverEngine::asset_meta_source_resolve(meta, "D:/项目/assets"),
		"D:/项目/assets/meshes/立方体.obj");
}

//文件内容哈希：与直接计算一致，缺失文件返回假
TEST(Asset_Meta_Test, 文件内容哈希)
{
	//写入已知内容
	const std::string content = "abc";
	write_text("哈希.txt", content);
	//读取并计算
	uint64_t hash = 0;
	ASSERT_TRUE(SilverEngine::asset_file_hash(meta_text("哈希.txt"), hash));
	EXPECT_EQ(hash, SilverEngine::asset_content_hash(content.data(), content.size()));
	//缺失文件返回假
	EXPECT_FALSE(SilverEngine::asset_file_hash(meta_text("哈希缺失.txt"), hash));
}

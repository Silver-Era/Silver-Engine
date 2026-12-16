//资产标识测试：生成有效性与唯一性、解析 / 文本化往返、非法文本拒绝、内容哈希固定向量
#include <gtest/gtest.h>

//获取资产标识
#include "Engine/EngineFoundation/src/asset/资产标识.h"

namespace
{
	//合法标识文本（32 位小写十六进制）
	constexpr const char* valid_text = "0123456789abcdef0123456789abcdef";
}

//生成：批量标识均有效且不重复
TEST(Asset_Id_Test, 批量生成均有效且不重复)
{
	//标识集合（哈希特化参与去重）
	std::unordered_set<SilverEngine::Asset_Id> ids;
	for (int index = 0; index < 1024; ++index)
		ids.insert(SilverEngine::asset_id_generate());
	//数量与生成次数一致
	EXPECT_EQ(ids.size(), 1024u);
	//每个标识均有效
	for (const auto& id : ids)
		EXPECT_TRUE(SilverEngine::asset_id_valid(id));
}

//解析与文本化：合法文本往返一致
TEST(Asset_Id_Test, 合法文本往返一致)
{
	//解析合法文本
	SilverEngine::Asset_Id id;
	ASSERT_TRUE(SilverEngine::asset_id_parse(valid_text, id));
	//高段与低段均按十六进制解析
	EXPECT_EQ(id.high, 0x0123456789abcdefull);
	EXPECT_EQ(id.low, 0x0123456789abcdefull);
	//文本化回到原文本
	EXPECT_EQ(SilverEngine::asset_id_text(id), valid_text);
}

//解析：非法文本一律拒绝且不改动输出
TEST(Asset_Id_Test, 非法文本拒绝且不改动输出)
{
	//哨兵值
	const SilverEngine::Asset_Id sentinel{ 11, 22 };
	//逐类非法文本
	const std::vector<std::string> invalid
	{
		"",
		"0123456789abcdef0123456789abcde",
		"0123456789abcdef0123456789abcdef0",
		"0123456789ABCDEF0123456789abcdef",
		"0123456789abcdef0123456789abcdeg",
		"00000000000000000000000000000000",
	};
	for (const auto& text : invalid)
	{
		SilverEngine::Asset_Id id = sentinel;
		EXPECT_FALSE(SilverEngine::asset_id_parse(text, id)) << text;
		//失败不改动输出
		EXPECT_EQ(id, sentinel);
	}
}

//内容哈希：空数据与已知向量固定
TEST(Asset_Id_Test, 内容哈希固定向量)
{
	//FNV-1a 64 偏移基
	EXPECT_EQ(SilverEngine::asset_content_hash(nullptr, 0), 14695981039346656037ull);
	//已知向量 "abc"
	const std::string text = "abc";
	EXPECT_EQ(SilverEngine::asset_content_hash(text.data(), text.size()), 0xe71fa2190541574bull);
	//不同内容不同哈希
	const std::string other = "abd";
	EXPECT_NE(SilverEngine::asset_content_hash(text.data(), text.size()),
		SilverEngine::asset_content_hash(other.data(), other.size()));
}

#pragma once
//预编译头
#include "Engine/EngineFoundation/common/前置头文件包含.h"
//获取哈希混合工具
#include "Engine/EngineFoundation/src/detail/methods/哈希混合.h"

/*
资产标识（资产导入及管理系统 · 一期）
128 位资产标识：由导入环节生成，文本形为 32 位小写十六进制。
标识不承载类型信息（类型由元数据单独记录），全零视为无效标识；
标识与文件路径解耦，使资产改名 / 移动不会断引用。
*/
namespace SilverEngine
{
    //资产标识（两段 64 位）
    struct Asset_Id
    {
        //高 64 位
        uint64_t high = 0;
        //低 64 位
        uint64_t low = 0;

        //默认相等比较（两段同时相等）
        bool operator==(const Asset_Id&) const = default;
    };

    //生成资产标识（随机生成；全零结果自动修正）
    Asset_Id asset_id_generate(void);

    //解析资产标识文本（严格 32 位小写十六进制；成功写出，失败不改动输出）
    bool asset_id_parse(const std::string& text, Asset_Id& out);

    //资产标识文本化（32 位小写十六进制）
    std::string asset_id_text(const Asset_Id& id);

    //资产标识有效性（两段不全为零）
    bool asset_id_valid(const Asset_Id& id);

    //内容哈希（FNV-1a 64；供资产变更检测与去重）
    uint64_t asset_content_hash(const void* data, size_t size);
}

//哈希特化
namespace std
{
    //资产标识哈希特化
    template<>
    struct hash<SilverEngine::Asset_Id>
    {
        std::size_t operator()(const SilverEngine::Asset_Id& id) const noexcept
        {
            std::size_t seed = 0;
            SilverEngine::detail::hash_combine(seed, id.high);
            SilverEngine::detail::hash_combine(seed, id.low);
            return seed;
        }
    };

    //资产标识格式化特化（输出 32 位小写十六进制）
    template<>
    struct formatter<SilverEngine::Asset_Id>
    {
        //忽略格式说明符
        constexpr auto parse(format_parse_context& ctx)
        {
            return ctx.begin();
        }
        //输出两段拼接文本
        auto format(const SilverEngine::Asset_Id& id, format_context& ctx) const
        {
            return std::format_to(ctx.out(), "{:016x}{:016x}", id.high, id.low);
        }
    };
}

#pragma once
//预编译头
#include "Engine/EngineFoundation/common/前置头文件包含.h"
//获取资产标识
#include "资产标识.h"
//获取 JSON（元数据文件格式）
#include <nlohmann/json.hpp>

/*
资产元数据（资产导入及管理系统 · 一期）
每个资产源文件旁放一份 `<源文件名>.meta`，记录标识、类型、相对路径、导入设置、内容哈希与依赖。
元数据只描述资产本身，不保存绝对路径；读写失败一律返回假并清空输出，不抛异常。
*/
namespace SilverEngine
{
    //资产类型
    enum class Asset_Type : uint8_t
    {
        //网格（OBJ / glTF 静态子集）
        Mesh = 0,
        //材质库（MTL）
        Material = 1,
        //纹理（图像文件）
        Texture = 2,
        //动画片段（JSON）
        Animation = 3,
        //骨架资产（JSON）
        Skeleton = 4,
        //关卡文本
        Level = 5,
        //场景清单
        Manifest = 6,
        //配置文件
        Config = 7,
        //FBX 模型（网格 / 骨架 / 动画，2026-12-16 新增）
        Fbx = 8,
        //MMD 模型（PMX，2026-12-18 新增）
        Mmd = 9,
    };

    //资产类型文本化（小写；未知类型返回空串）
    const char* asset_type_text(Asset_Type type);

    //资产类型解析（严格匹配小写文本；失败不改动输出）
    bool asset_type_parse(const std::string& text, Asset_Type& out);

    //元数据字段名（读写共用，避免两处漂移）
    namespace asset_meta_field
    {
        //资产标识
        inline constexpr const char* id = "id";
        //资产类型
        inline constexpr const char* type = "type";
        //相对源路径
        inline constexpr const char* source = "source";
        //导入器版本
        inline constexpr const char* importer = "importer";
        //内容哈希
        inline constexpr const char* content_hash = "content_hash";
        //导入设置
        inline constexpr const char* import = "import";
        //依赖标识
        inline constexpr const char* dependencies = "dependencies";
    }

    //资产元数据
    struct Asset_Meta
    {
        //资产标识
        Asset_Id id{};
        //资产类型
        Asset_Type type = Asset_Type::Mesh;
        //相对资产根的 UTF-8 正斜杠路径
        std::string source;
        //导入器版本
        uint32_t importer = 1;
        //内容哈希
        uint64_t content_hash = 0;
        //内容哈希是否有效
        bool content_hash_valid = false;
        //导入设置（一期透传保存）
        nlohmann::json import = nlohmann::json::object();
        //依赖的资产标识
        std::vector<Asset_Id> dependencies;
    };

    //元数据文件路径（源路径 ＋ ".meta"）
    std::string asset_meta_path(const std::string& source_path);

    //读取元数据（路径不可读 / JSON 非法 / 字段缺失 / 标识非法均返回假并清空输出）
    bool asset_meta_read(const std::string& path, Asset_Meta& out);

    //写出元数据（JSON，缩进 4；失败返回假）
    bool asset_meta_write(const Asset_Meta& meta, const std::string& path);

    //构造默认元数据（标识、类型、相对路径）
    Asset_Meta asset_meta_default_build(const Asset_Id& id, Asset_Type type,
        const std::string& source);

    //解析源文件绝对路径（root 为空时返回 source 本身）
    std::string asset_meta_source_resolve(const Asset_Meta& meta, const std::string& root);

    //文件内容哈希（整文件读取后按 FNV-1a 64；读取失败返回假）
    bool asset_file_hash(const std::string& path, uint64_t& out);
}

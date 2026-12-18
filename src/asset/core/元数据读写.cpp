//获取模块局部命名空间使用
#include "../局部命名空间使用.h"
//路径字符串转换
#include "src/detail/methods/路径字符串转换.h"
//路径规范化
#include "src/detail/methods/文件路径规范化.h"
//整文件读取与路径存在性检查
#include "src/detail/methods/文件路径可用性校验.h"

namespace SilverEngine
{
    //模块私有实现
    namespace
    {
        //读取整文件为文本（失败返回假）
        bool file_text_read(const std::string& path_text, std::string& out)
        {
            //整文件字节
            std::vector<unsigned char> bytes;
            //错误码
            std::error_code code;
            //读取失败
            if (!detail::file_read_whole(path_text, bytes, code))
                return false;
            //逐字节构造文本
            out.assign(reinterpret_cast<const char*>(bytes.data()), bytes.size());
            return true;
        }

        //16 位小写十六进制转 64 位值（非法返回假）
        bool hash_text_parse(const std::string& text, uint64_t& out)
        {
            //长度必须为 16
            if (text.size() != 16)
                return false;
            //逐字符解析
            uint64_t value = 0;
            for (const char ch : text)
            {
                //非法字符整次拒绝（只接受小写十六进制）
                int digit = -1;
                if (ch >= '0' && ch <= '9')
                    digit = ch - '0';
                else if (ch >= 'a' && ch <= 'f')
                    digit = ch - 'a' + 10;
                if (digit < 0)
                    return false;
                value = (value << 4) | static_cast<uint64_t>(digit);
            }
            //成功写出
            out = value;
            return true;
        }
    }

    //资产类型文本化
    const char* asset_type_text(Asset_Type type)
    {
        //按类型分派
        switch (type)
        {
        case Asset_Type::Mesh:      return "mesh";
        case Asset_Type::Material:  return "material";
        case Asset_Type::Texture:   return "texture";
        case Asset_Type::Animation: return "animation";
        case Asset_Type::Skeleton:  return "skeleton";
        case Asset_Type::Level:     return "level";
        case Asset_Type::Manifest:  return "manifest";
        case Asset_Type::Config:    return "config";
        case Asset_Type::Fbx:       return "fbx";
        case Asset_Type::Mmd:       return "mmd";
        }
        //未知类型
        return "";
    }

    //资产类型解析
    bool asset_type_parse(const std::string& text, Asset_Type& out)
    {
        //逐类型比对（严格小写）
        if (text == "mesh")      out = Asset_Type::Mesh;
        else if (text == "material")  out = Asset_Type::Material;
        else if (text == "texture")   out = Asset_Type::Texture;
        else if (text == "animation") out = Asset_Type::Animation;
        else if (text == "skeleton")  out = Asset_Type::Skeleton;
        else if (text == "level")     out = Asset_Type::Level;
        else if (text == "manifest")  out = Asset_Type::Manifest;
        else if (text == "config")    out = Asset_Type::Config;
        else if (text == "fbx")       out = Asset_Type::Fbx;
        else if (text == "mmd")       out = Asset_Type::Mmd;
        else
            return false;
        return true;
    }

    //元数据文件路径
    std::string asset_meta_path(const std::string& source_path)
    {
        return source_path + ".meta";
    }

    //读取元数据
    bool asset_meta_read(const std::string& path_text, Asset_Meta& out)
    {
        //先清空输出（失败口径：清空，不留半成品）
        out = Asset_Meta{};
        //读取文件文本
        std::string text;
        if (!file_text_read(path_text, text))
            return false;

        //解析 JSON（失败不抛异常）
        const nlohmann::json config = nlohmann::json::parse(text.begin(), text.end(), nullptr, false);
        //非对象或解析失败
        if (config.is_discarded() || !config.is_object())
            return false;

        //解析结果
        Asset_Meta meta;

        //资产标识
        if (!config.contains(asset_meta_field::id) || !config[asset_meta_field::id].is_string())
            return false;
        if (!asset_id_parse(config[asset_meta_field::id].get<std::string>(), meta.id))
            return false;

        //资产类型
        if (!config.contains(asset_meta_field::type) || !config[asset_meta_field::type].is_string())
            return false;
        if (!asset_type_parse(config[asset_meta_field::type].get<std::string>(), meta.type))
            return false;

        //源路径
        if (!config.contains(asset_meta_field::source) || !config[asset_meta_field::source].is_string())
            return false;
        meta.source = config[asset_meta_field::source].get<std::string>();
        if (meta.source.empty())
            return false;

        //导入器版本（可选，缺省 1）
        if (config.contains(asset_meta_field::importer))
        {
            if (!config[asset_meta_field::importer].is_number_unsigned())
                return false;
            meta.importer = config[asset_meta_field::importer].get<uint32_t>();
        }

        //内容哈希（可选）
        if (config.contains(asset_meta_field::content_hash))
        {
            if (!config[asset_meta_field::content_hash].is_string())
                return false;
            if (!hash_text_parse(config[asset_meta_field::content_hash].get<std::string>(),
                meta.content_hash))
                return false;
            meta.content_hash_valid = true;
        }

        //导入设置（可选，必须为对象）
        if (config.contains(asset_meta_field::import))
        {
            if (!config[asset_meta_field::import].is_object())
                return false;
            meta.import = config[asset_meta_field::import];
        }

        //依赖标识（可选，必须为字符串数组）
        if (config.contains(asset_meta_field::dependencies))
        {
            if (!config[asset_meta_field::dependencies].is_array())
                return false;
            for (const auto& item : config[asset_meta_field::dependencies])
            {
                //非字符串项整次拒绝
                if (!item.is_string())
                    return false;
                //标识非法整次拒绝
                Asset_Id dependency{};
                if (!asset_id_parse(item.get<std::string>(), dependency))
                    return false;
                meta.dependencies.push_back(dependency);
            }
        }

        //成功写出
        out = meta;
        return true;
    }

    //写出元数据
    bool asset_meta_write(const Asset_Meta& meta, const std::string& path_text)
    {
        //组装元数据内容
        nlohmann::json config;
        config[asset_meta_field::id] = asset_id_text(meta.id);
        config[asset_meta_field::type] = asset_type_text(meta.type);
        config[asset_meta_field::source] = meta.source;
        config[asset_meta_field::importer] = meta.importer;
        //内容哈希仅在有效时写出
        if (meta.content_hash_valid)
            config[asset_meta_field::content_hash] = std::format("{:016x}", meta.content_hash);
        config[asset_meta_field::import] = meta.import.is_object() ? meta.import : nlohmann::json::object();
        //依赖标识文本数组
        nlohmann::json dependencies = nlohmann::json::array();
        for (const auto& dependency : meta.dependencies)
            dependencies.push_back(asset_id_text(dependency));
        config[asset_meta_field::dependencies] = dependencies;

        //目标路径
        const std::filesystem::path target = detail::string_to_path(path_text);
        //确保父目录存在
        if (!target.parent_path().empty())
        {
            std::error_code code;
            std::filesystem::create_directories(target.parent_path(), code);
        }

        //写出文件
        std::ofstream file(target, std::ios::binary | std::ios::trunc);
        if (!file.is_open())
            return false;
        file << config.dump(4);
        return static_cast<bool>(file);
    }

    //构造默认元数据
    Asset_Meta asset_meta_default_build(const Asset_Id& id, Asset_Type type,
        const std::string& source)
    {
        //逐字段写入
        Asset_Meta meta;
        meta.id = id;
        meta.type = type;
        meta.source = source;
        return meta;
    }

    //解析源文件绝对路径
    std::string asset_meta_source_resolve(const Asset_Meta& meta, const std::string& root)
    {
        //未给根目录时按相对路径原样返回
        if (root.empty())
            return meta.source;
        //根目录拼接相对路径后规范化
        const std::filesystem::path root_path = detail::string_to_path(root);
        const std::filesystem::path source_path = detail::string_to_path(meta.source);
        std::string resolved = detail::path_to_string(detail::path_normalize(root_path / source_path));
        //统一分隔符为正斜杠（与 meta.source 口径一致）
        for (char& ch : resolved)
        {
            if (ch == '\\')
                ch = '/';
        }
        return resolved;
    }

    //文件内容哈希
    bool asset_file_hash(const std::string& path_text, uint64_t& out)
    {
        //整文件字节
        std::vector<unsigned char> bytes;
        //错误码
        std::error_code code;
        //读取失败
        if (!detail::file_read_whole(path_text, bytes, code))
            return false;
        //按 FNV-1a 64 计算
        out = asset_content_hash(bytes.data(), bytes.size());
        return true;
    }
}

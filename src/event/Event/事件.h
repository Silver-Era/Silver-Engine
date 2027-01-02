#pragma once
//预编译头
#include "Engine/EngineFoundation/common/前置头文件包含.h"
//获取 JSON 解析外部库
#include <nlohmann/json.hpp>
//获取哈希混合工具
#include "Engine/EngineFoundation/src/detail/methods/哈希混合.h"

//游戏引擎命名空间
namespace SilverEngine
{
    //辅助工具命名空间
    namespace detail
    {
        //可选值哈希 —— 标准库未提供 std::hash<std::optional<T>> 特化
        template<typename T>
        inline size_t optional_hash(const std::optional<T>& value) noexcept
        {
            //空值以固定常量表达
            if (!value.has_value())
                return static_cast<size_t>(0x9e3779b9u);
            //有值则委托给元素类型哈希
            return std::hash<T>{}(value.value());
        }
    }

    //事件路径
    struct Event_Path
    {
        //事件发送者
        std::optional<uint64_t> sender = std::nullopt;
        //事件接收者
        std::optional<uint64_t> receiver = std::nullopt;

        //默认构造函数
        Event_Path()
        {

        }
        //含参构造函数 —— 携带发起者路径
        Event_Path(const uint64_t& sender)
        {
            this->sender = sender;
        }
        //含参构造函数 —— 携带完整路径
        Event_Path(const uint64_t& sender, const uint64_t& receiver)
        {
            this->sender = sender;
            this->receiver = receiver;
        }

        //使用默认等于运算符
        bool operator==(const Event_Path& other) const
        {
            if (this->sender == other.sender &&
                this->receiver == other.receiver)
                return true;
            else
                return false;
        }

    };

    //事件标识
    struct Event_Identity
    {
        //事件分类
        std::string category{};
        //事件标签
        std::string tag{};

        //默认构造函数
        Event_Identity()
        {

        }
        //含参构造函数 —— 构造事件标签
        Event_Identity(const std::string& category, const std::string& tag)
        {
            this->category = category;
            this->tag = tag;
        }

        //使用默认等于运算符
        bool operator==(const Event_Identity& other) const
        {
            if (this->category == other.category &&
                this->tag == other.tag)
                return true;
            else
                return false;
        }
    };

    //事件
    struct Event
    {
        //默认构造函数
        Event()
        {

        }
        //含参构造函数 —— 以事件标识构造
        Event(const Event_Identity& identity)
            : identity(identity)
        {

        }
        //含参构造函数 —— 以事件路径构造
        Event(const Event_Path& path) : path(path)
        {

        }
        //含参构造函数 —— 以事件载荷构造
        Event(const nlohmann::json& config) : config(config)
        {

        }
        //含参构造函数 —— 路径标识混合构造
        Event(const Event_Path& path, const Event_Identity& identity)
            : path(path), identity(identity)
        {

        }
        //含参构造函数 —— 路径载荷混合构造
        Event(const Event_Path& path, const nlohmann::json& config)
            : path(path),config(config)
        {

        }
        //含参构造函数 —— 标识载荷混合构造
        Event(const Event_Identity& identity, const nlohmann::json& config)
            :identity(identity), config(config)
        {

        }
        //含参构造函数 —— 全量构造
        Event(const Event_Path& path, const Event_Identity& identity,
            const nlohmann::json& config)
            : path(path), identity(identity), config(config)
        {

        }

        //默认析构函数
        ~Event()
        {

        }

        //事件路径
        Event_Path path{};
        //事件标识
        Event_Identity identity{};
        //配置包
        nlohmann::json config;

        //相等判定 —— 不含发起者，仅发起者不同的事件视为同一事件
        bool operator==(const Event& other) const
        {
            if (this->identity == other.identity &&
                this->path.receiver == other.path.receiver &&
                this->config == other.config)
                return true;
            else
                return false;
        }
    };
}

namespace std
{
    //事件路径哈希
    template<>
    struct hash<SilverEngine::Event_Path>
    {
        size_t operator()(const SilverEngine::Event_Path& path) const noexcept
        {
            //哈希种子
            size_t seed = 0;
            //混入事件发送者
            SilverEngine::detail::hash_combine(seed,
                SilverEngine::detail::optional_hash(path.sender));
            //混入事件接收者
            SilverEngine::detail::hash_combine(seed,
                SilverEngine::detail::optional_hash(path.receiver));
            return seed;
        }
    };

    //事件标识哈希
    template<>
    struct hash<SilverEngine::Event_Identity>
    {
        size_t operator()(const SilverEngine::Event_Identity& identity) const noexcept
        {
            //哈希种子
            size_t seed = 0;
            //混入事件分类
            SilverEngine::detail::hash_combine(seed, hash<string>{}(identity.category));
            //混入事件标签
            SilverEngine::detail::hash_combine(seed, hash<string>{}(identity.tag));
            return seed;
        }
    };

    //事件哈希 —— 口径与 Event::operator== 严格一致
    template<>
    struct hash<SilverEngine::Event>
    {
        size_t operator()(const SilverEngine::Event& evt) const
        {
            //事件标识哈希
            size_t seed = hash<SilverEngine::Event_Identity>{}(evt.identity);
            //混入事件接收者（不含发起者）
            SilverEngine::detail::hash_combine(seed,
                SilverEngine::detail::optional_hash(evt.path.receiver));
            //配置包转字符串后混入
            std::string config_str = evt.config.dump();
            SilverEngine::detail::hash_combine(seed, hash<std::string>{}(config_str));
            return seed;
        }
    };
}
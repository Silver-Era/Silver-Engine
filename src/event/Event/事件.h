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
        //含参构造函数 —— 构造事件标签
        Event(const std::string& category, const std::string& tag)
            : identity(category, tag)
        {

        }
        //含参构造函数 —— 以事件标识构造
        Event(const Event_Identity& identity)
            : identity(identity)
        {

        }
        //含参构造函数 —— 构造对象标签
        Event(const std::string& sender, const std::string& receiver,
            const std::string& category, const std::string& tag)
            : sender(sender), receiver(receiver), identity(category, tag)
        {

        }
        //含参构造函数 —— 以事件标识构造对象标签
        Event(const std::string& sender, const std::string& receiver,
            const Event_Identity& identity)
            : sender(sender), receiver(receiver), identity(identity)
        {

        }
        //含参构造函数 —— 全量构造
        Event(const std::string& sender, const std::string& receiver,
            const std::string& category, const std::string& tag,
            const nlohmann::json& config)
            : sender(sender), receiver(receiver), identity(category, tag), config(config)
        {

        }

        //默认析构函数
        ~Event()
        {

        }

        //事件发起者
        std::string sender{};
        //事件目标
        std::string receiver{};
        //事件标识
        Event_Identity identity{};
        //配置包
        nlohmann::json config;

        //使用默认等于运算符
        bool operator==(const Event& other) const
        {
            if (this->identity == other.identity &&
                this->receiver == other.receiver &&
                this->config == other.config)
                return true;
            else
                return false;
        }
    };
}

namespace std
{
    template<>
    struct hash<SilverEngine::Event_Identity>
    {
        size_t operator()(const SilverEngine::Event_Identity& identity) const noexcept
        {
            size_t seed = 0;
            SilverEngine::detail::hash_combine(seed, hash<string>{}(identity.category));
            SilverEngine::detail::hash_combine(seed, hash<string>{}(identity.tag));
            return seed;
        }
    };

    template<>
    struct hash<SilverEngine::Event>
    {
        size_t operator()(const SilverEngine::Event& evt) const noexcept
        {
            std::hash<std::string> str_hasher;
            //事件标识哈希
            size_t seed = hash<SilverEngine::Event_Identity>{}(evt.identity);

            //混入事件目标
            SilverEngine::detail::hash_combine(seed, str_hasher(evt.receiver));

            //将 json 转为字符串再哈希；dump() 可能抛异常，但 noexcept 要求不抛，这里假设不会
            std::string config_str = evt.config.dump();
            SilverEngine::detail::hash_combine(seed, str_hasher(config_str));

            return seed;
        }
    };
}

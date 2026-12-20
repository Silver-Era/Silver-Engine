#pragma once
//预编译头
#include "Engine/EngineFoundation/common/前置头文件包含.h"
//获取事件类型与事件标识
#include "../Event/事件.h"
//获取数据校验工具
#include "Engine/EngineFoundation/src/detail/methods/package/数据校验工具.h"
//获取数值池
#include "Engine/EngineFoundation/src/detail/class/Number_Pool/数值池.h"

namespace SilverEngine
{
    //事件中转器
    class Event_Broker
    {
        //订阅者数据
        struct Subscriber_Data
        {
            //订阅者终端密钥
            uint64_t terminal_key;
            //事件转发入口
            std::function<void(std::shared_ptr<Event> evt)> receiver;
            //订阅事件集合
            std::unordered_set<Event_Identity> subscribed_events;
        };

        //身份密钥池
        Number_Pool<uint64_t> user_key_pool{};
        //中转站自身用户身份密钥
        uint64_t broker_user_key = 0;
        //订阅者数据集合
        std::unordered_map<uint64_t,Subscriber_Data> subscriber_data;
        //事件订阅权限集合
        std::unordered_map<Event_Identity, std::vector<uint64_t>> acl_set;

        //空事件警告
        bool empty_event_warn(std::shared_ptr<Event> evt);
        //事件载荷校验
        bool event_payload_check(std::shared_ptr<Event> evt);
        //身份密钥解析
        std::pair<std::optional<uint64_t>, std::optional<uint64_t>> 
            identity_key_parse(std::shared_ptr<Event> evt);
        //身份密钥校验
        std::shared_ptr<Event> identity_key_check(std::optional<uint64_t> user_key, 
            std::optional<uint64_t> terminal_key);
        //订阅事件清单序列化
        nlohmann::json subscribed_events_build
        (const std::vector<Event_Identity>& subscribed_events) const;
        //协议应答构造
        std::shared_ptr<Event> reply_build(const Event_Identity& identity, bool success,
            const char* error = nullptr);
        //协议应答投递
        bool reply_push(std::shared_ptr<Event> response,
            const std::function<void(std::shared_ptr<Event>)>& receiver);

        //事件定向发送
        bool event_unicast(std::shared_ptr<Event> evt);
        //事件组播发送
        bool event_multicast(std::shared_ptr<Event> evt);
        //订阅者分支处理
        void subscriber_branch_process(std::shared_ptr<Event> evt);
        //订阅事件分支处理
        void events_branch_process(std::shared_ptr<Event> evt);

    public:
        //构造函数
        Event_Broker(void);
        //析构函数
        ~Event_Broker(void) = default;
        //拷贝构造函数
        Event_Broker(const Event_Broker&) = default;
        //拷贝赋值函数
        Event_Broker& operator=(const Event_Broker&) = default;
        //移动构造函数
        Event_Broker(Event_Broker&&) = default;
        //移动赋值函数
        Event_Broker& operator=(Event_Broker&&) = default;

        //中转站接入
        std::shared_ptr<Event> attach(std::shared_ptr<Event> attach_info,
            std::function<void(std::shared_ptr<Event>)> receiver);
        //事件接收 —— 单事件重载
        void receive(std::shared_ptr<Event> evt);
        //事件接收 —— 多事件重载
        void receive(std::vector<std::shared_ptr<Event>> event_set);
        //事件处理
        void process(std::shared_ptr<Event> evt);
    };
}

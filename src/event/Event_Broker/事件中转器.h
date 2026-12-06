#pragma once
//预编译头
#include "Engine/EngineFoundation/common/前置头文件包含.h"
//获取事件类型与事件标识
#include "../Event/事件.h"
//获取数据校验工具
#include "Engine/EngineFoundation/src/detail/methods/package/数据校验工具.h"

namespace SilverEngine
{
    //事件中转器
    class Event_Broker
    {
        //事件订阅权限集合
        std::unordered_map<Event_Identity, std::vector<uint64_t>> acl_set;
        //事件订阅者集合
        std::unordered_map<std::string, uint64_t> mapping{};
        //事件转发入口集合
        std::unordered_map<uint64_t, std::function<void(std::shared_ptr<Event> evt)>>
            receivers;

        //空事件警告
        bool empty_event_warn(std::shared_ptr<Event> evt);
        //事件载荷校验
        bool event_payload_check(std::shared_ptr<Event> evt);
        //事件对象查找
        std::optional<uint64_t> event_object_find(std::shared_ptr<Event> evt, std::string object);
        //权限密钥校验
        bool acl_key_check(std::shared_ptr<Event> evt,const uint64_t& candidate_key);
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
        void attach(const std::string& subscriber,const uint64_t& acl_key,
            std::function<void(std::shared_ptr<Event>)> receiver);
        //事件接收 —— 单事件重载
        void receive(std::shared_ptr<Event> evt);
        //事件接收 —— 多事件重载
        void receive(std::vector<std::shared_ptr<Event>> event_set);
        //事件处理
        void process(std::shared_ptr<Event> evt);
    };
}

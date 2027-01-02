#pragma once
//预编译头
#include "Engine/EngineFoundation/common/前置头文件包含.h"
//获取事件类型与事件标识
#include "../Event/事件.h"
//获取事件协议
#include "../Common/事件协议.h"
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
            std::unordered_set<Event_Identity> subscribed_evts;
        };

        //事件协议合集
        struct Reply_Protocols
        {
            //身份密钥更换协议
            Event_Identity key_change{ evt_protocol::subscriber, evt_protocol::identity_change };
            //订阅退出协议
            Event_Identity detach{ evt_protocol::subscriber, evt_protocol::detach };
            //订阅事件增加协议
            Event_Identity evts_add{ evt_protocol::subscribed_evts, evt_protocol::add };
            //订阅事件移除协议
            Event_Identity evts_remove{ evt_protocol::subscribed_evts, evt_protocol::remove };
            //订阅事件查看协议
            Event_Identity evts_check{ evt_protocol::subscribed_evts, evt_protocol::check };

            //std::vector转换函数
            std::vector<Event_Identity> to_vector() const
            {
                return { key_change, detach, evts_add, evts_remove, evts_check };
            }
        } protocols;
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
        //身份密钥变更
        std::optional<uint64_t> identity_key_change(uint64_t abandoned_key);
        //身份密钥变更写入
        void identity_key_write(std::shared_ptr<Event> evt,
            std::pair<std::optional<uint64_t>, std::optional<uint64_t>> keys);

        //订阅事件清单序列化
        nlohmann::json subscribed_evts_build
        (const std::vector<Event_Identity>& subscribed_evts) const;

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

        //协议响应初始化
        bool protocol_reply_initialize(std::shared_ptr<Event> evt,
            std::pair<std::optional<uint64_t>, std::optional<uint64_t>>& keys);
        //响应协议分派
        void reply_protocol_dispatch(std::shared_ptr<Event> evt,
            std::pair<std::optional<uint64_t>, std::optional<uint64_t>>& keys);
        //订阅者身份密钥更换协议响应
        void key_change_protocol_reply(std::shared_ptr<Event> evt,
            std::pair<std::optional<uint64_t>, std::optional<uint64_t>>& keys,
            std::function<void(std::shared_ptr<Event>)> receiver);
        //订阅者退出协议响应
        void detach_protocol_reply(std::shared_ptr<Event> evt,
            std::pair<std::optional<uint64_t>, std::optional<uint64_t>>& keys,
            std::function<void(std::shared_ptr<Event>)> receiver);
        //订阅事件修改协议响应
        void evts_amend_protocol_reply(std::shared_ptr<Event> evt,
            std::pair<std::optional<uint64_t>, std::optional<uint64_t>>& keys,
            std::function<void(std::shared_ptr<Event>)> receiver);
        //订阅事件查询协议响应
        void evts_check_protocol_reply(std::shared_ptr<Event> evt,
            std::pair<std::optional<uint64_t>, std::optional<uint64_t>>& keys,
            std::function<void(std::shared_ptr<Event>)> receiver);
        //无效协议响应
        void invalid_protocol_reply(std::shared_ptr<Event> evt,
            std::pair<std::optional<uint64_t>, std::optional<uint64_t>>& keys,
            std::function<void(std::shared_ptr<Event>)> receiver);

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
        //协议应答
        void protocol_reply(std::shared_ptr<Event> evt);
    };
}

#pragma once
//预编译头
#include "Engine/EngineFoundation/common/前置头文件包含.h"

//游戏引擎命名空间
namespace SilverEngine
{
    /*
    事件中转站协议词汇
    中转站自身的订阅登记、订阅者查询与配置投递约定集中于此，
    避免各模块各写一份协议字符串导致发送侧与接收侧漂移。
    */
    namespace evt_protocol
    {
        // ———— 对象名称 ————
        
        inline constexpr const char* event_broker = "Event_Broker";
        inline constexpr const char* event_terminal = "Event_Terminal";

        // ———— 订阅登记协议 ————

        //订阅事件清单
        inline constexpr const char* subscribed_evts = "Subscribed_Events";
        //订阅登记
        inline constexpr const char* add = "Add";
        //订阅注销
        inline constexpr const char* remove = "Remove";
        //订阅查看
        inline constexpr const char* check = "Check";

        // ———— 订阅者查询协议 ————

        //订阅者查询
        inline constexpr const char* subscriber = "Subscriber";
        //订阅者身份密钥更换
        inline constexpr const char* identity_change = "Identity_Change";
        //订阅者退出
        inline constexpr const char* detach = "Detach";

        // ———— 保留标签 ————

        //中转站保留标签（该标签下的事件会被中转站直接丢弃）
        inline constexpr const char* all = "All";

        // ———— 载荷字段名 ————

        //废弃用户身份密钥
        inline constexpr const char* F_abandoned_key = "abandoned_key";
        //用户身份密钥
        inline constexpr const char* F_user_key = "user_key";
        //终端身份密钥
        inline constexpr const char* F_terminal_key = "terminal_key";
        //中转站身份密钥
        inline constexpr const char* F_broker_key = "broker_key";
        //密钥有效性
        inline constexpr const char* F_key_valid = "key_valid";
        //密钥匹配性
        inline constexpr const char* F_key_matched = "key_matched";

        //订阅事件清单
        inline constexpr const char* F_subscribed_evts = "subscribed_evts";
        //订阅者存在性
        inline constexpr const char* F_subscribed = "subscribed";

        //事件类别名
        inline constexpr const char* F_category = "category";
        //事件标签名
        inline constexpr const char* F_tag = "tag";

        //协议处理成败
        inline constexpr const char* F_success = "success";
        //协议失败原因码
        inline constexpr const char* F_error = "error";

        // ———— 失败原因码 ————

        //订阅者不存在
        inline constexpr const char* error_subscriber_missing = "subscriber_missing";
        //终端身份密钥不匹配
        inline constexpr const char* error_key_mismatch = "key_mismatch";
        //请求载荷无效
        inline constexpr const char* error_payload_invalid = "payload_invalid";
        //身份密钥池耗尽
        inline constexpr const char* error_key_pool_exhausted = "key_pool_exhausted";
        //请求方无有效接收器
        inline constexpr const char* error_no_receiver = "no_receiver";
    }
}

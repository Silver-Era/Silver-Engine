#include "../局部命名空间使用.h"
//获取事件协议
#include "../../Common/事件协议.h"
//获取日志系统
#include "src/log/日志系统运行包.h"

//引擎命名空间
namespace SilverEngine
{
    //构造函数
    Event_Broker::Event_Broker(void)
    {
        //启用随机数生成模式
        user_key_pool.set(Num_Allocate_Order::Random);

        //构造订阅声明
        shared_ptr<Event> suscribe_state(new(nothrow) Event());
        //若声明构造失败
        if (!suscribe_state)
        {
            logger.error("Event_Broker::构造初始化失败!!!内存严重不足!!!");
            return;
        }

        //简化表示路径
        auto& config = suscribe_state->config;
        //计算并保存中转站自身用户身份密钥
        broker_user_key = static_cast<uint64_t>(hash<string>{}(evt_protocol::event_broker));
        //注入用户身份密钥
        config[evt_protocol::F_user_key] = broker_user_key;
        //注入终端身份密钥
        config[evt_protocol::F_terminal_key] = static_cast<uint64_t>(hash<string>{}(evt_protocol::event_terminal));

        //封装协议应答入口
        auto evt_reply = [this](shared_ptr<Event> evt)
            {
                this->protocol_reply(evt);
            };
        //自身接入事件系统
        shared_ptr<Event> response = attach(suscribe_state, evt_reply);
        //若接入应答无效或接入失败
        if (!response || !response->config.value(evt_protocol::F_subscribed, false))
        {
            logger.error("Event_Broker::自身接入事件系统失败");
            return;
        }
        //记录中转站最终用户身份密钥
        else if (detail::field_check<uint64_t>(config,evt_protocol::F_user_key))
            broker_user_key = response->config[evt_protocol::F_user_key].get<uint64_t>();

        //逐条登记自身订阅权限
        for (const auto& identity : protocols.to_vector())
            acl_set[identity].push_back(broker_user_key);
    }
}


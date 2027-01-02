#include "../局部命名空间使用.h"
//获取事件协议
#include "../../Common/事件协议.h"
//获取日志系统
#include "src/log/日志系统运行包.h"

//引擎命名空间
namespace SilverEngine
{
    //协议响应初始化
    bool Event_Broker::protocol_reply_initialize(shared_ptr<Event> evt,
        pair<optional<uint64_t>, optional<uint64_t>>& keys)
    {
        //解析身份密钥
        keys = identity_key_parse(evt);
        //校验身份密钥
        std::shared_ptr<Event> check_result = identity_key_check(keys.first, keys.second);

        //若目标订阅者不存在
        if (!check_result->config[evt_protocol::F_subscribed])
        {
            logger.warn("Event_Broker::目标订阅者不存在");
            logger.warn("Event_Broker::无有效接收器可下达应答，已丢弃");
            return false;
        }

        //若密钥校验未通过
        if (!check_result->config[evt_protocol::F_key_matched])
        {
            logger.warn("Event_Broker::密钥校验未通过");
            //下达失败应答（终端身份密钥不匹配）
            reply_push(reply_build(evt->identity, false, evt_protocol::error_key_mismatch),
                subscriber_data[keys.first.value()].receiver);
            return false;
        }
        else
            return true;
    }

    //事件协议分派
    void Event_Broker::reply_protocol_dispatch(shared_ptr<Event> evt,
        pair<optional<uint64_t>,optional<uint64_t>>& keys)
    {
        //留存请求方接收器（身份迁移/退出后订阅数据即失效）
        const std::function<void(std::shared_ptr<Event>)> receiver =
            subscriber_data[keys.first.value()].receiver;

        //若为订阅者身份密钥更换协议
        if (evt->identity == protocols.key_change)
            key_change_protocol_reply(evt,keys,receiver);
        //若为订阅者退出协议
        else if (evt->identity == protocols.detach)
            detach_protocol_reply(evt, keys, receiver);
        //若为订阅事件修改协议
        else if (evt->identity == protocols.evts_add || evt->identity == protocols.evts_remove)
            evts_amend_protocol_reply(evt, keys, receiver);
        //若为订阅事件查看协议
        else if (evt->identity == protocols.evts_check)
            evts_check_protocol_reply(evt, keys, receiver);
        //若为未知响应协议
        else
            invalid_protocol_reply(evt, keys, receiver);
    }

    //协议应答构造
    shared_ptr<Event> Event_Broker::reply_build(const Event_Identity& identity,
        bool success, const char* error)
    {
        //构造应答事件
        shared_ptr<Event> response(new(nothrow) Event());
        //若应答事件构造失败
        if (!response)
        {
            logger.error("Event_Broker::应答事件构造失败");
            return response;
        }

        //应答沿用请求标识，请求方可按同一标识分发
        response->identity = identity;
        //应答以中转站为发起者（组播时屏蔽中转站自身）
        response->path.sender = broker_user_key;
        //记录协议处理结果
        response->config[evt_protocol::F_success] = success;
        //若处理失败且给出原因码
        if (!success && error)
            response->config[evt_protocol::F_error] = error;

        //返回应答事件
        return response;
    }

    //协议应答投递
    bool Event_Broker::reply_push(shared_ptr<Event> response,
        const function<void(shared_ptr<Event>)>& receiver)
    {
        //若应答事件或接收器无效
        if (!response || !receiver)
        {
            logger.warn("Event_Broker::应答事件投递失败");
            return false;
        }
        else
        {
            //直投请求方接收器
            receiver(response);
            //返回投递成功
            return true;
        }
    }

    //订阅者身份密钥更换协议响应
    void Event_Broker::key_change_protocol_reply(shared_ptr<Event> evt,
        pair<optional<uint64_t>, optional<uint64_t>>& keys,
        function<void(shared_ptr<Event>)> receiver)
    {
        //简化表示路径
        auto& abandoned_key = keys.first.value();
        //查找旧订阅者数据
        auto subscriber_it = subscriber_data.find(abandoned_key);
        //若旧订阅者不存在或其接收器无效
        if (subscriber_it == subscriber_data.end() || !subscriber_it->second.receiver)
        {
            logger.warn("Event_Broker::目标订阅者不存在");
            logger.warn("Event_Broker::身份密钥更换失败");
            return;
        }

        //进行身份密钥变更
        std::optional<uint64_t> new_user_key = identity_key_change(abandoned_key);
        //若失败则下达失败应答(密钥池耗尽)
        if(!new_user_key.has_value())
        {
            reply_push(reply_build(evt->identity, false, evt_protocol::error_key_pool_exhausted), receiver);
            return;
        }

        //迁移订阅者数据
        subscriber_data.emplace(new_user_key.value(), subscriber_it->second);
        //卸载原始订阅者数据
        subscriber_data.erase(subscriber_it);
        //迁移订阅权限（旧密钥同步替换为新密钥）
        for (auto& acl : acl_set)
        {
            //简化表示路径
            auto& subscribers = acl.second;
            for (auto& subscriber : subscribers)
            {
                //若订阅者密钥匹配则替换为新密钥
                if (subscriber == abandoned_key)
                    subscriber = new_user_key.value();
            }
        }

        //构造请求方应答（携带身份密钥替换情况）
        shared_ptr<Event> response = reply_build(evt->identity, true);
        //若应答事件构造失败
        if (!response)
            logger.error("Event_Broker::应答事件构造失败");
        else
        {
            //密钥变更写入
            identity_key_write(response, { new_user_key, abandoned_key });
            //定向回执请求方（组播按发起者屏蔽，请求方需单独告知）
            reply_push(response, receiver);
        }

        //构造身份变化广播事件
        shared_ptr<Event> broadcast(new(nothrow) Event());
        //若事件构造失败
        if (!broadcast)
            logger.error("Event_Broker::身份变化组播事件构造失败");
        else
        {
            //应答沿用请求标识
            broadcast->identity = evt->identity;
            //应答以中转站为发起者（组播时屏蔽中转站自身）
            broadcast->path.sender = broker_user_key;
            //密钥变更写入
            identity_key_write(broadcast, { new_user_key, abandoned_key });
            //向订阅该标识的外部方统一广播身份变化（新密钥与旧密钥同时暴露）
            event_multicast(broadcast);
        }
    }

    //订阅者退出协议响应
    void Event_Broker::detach_protocol_reply(shared_ptr<Event> evt,
        pair<optional<uint64_t>, optional<uint64_t>>& keys,
        function<void(shared_ptr<Event>)> receiver)
    {
        //简化表示路径
        auto& user_key = keys.first.value();
        //卸载目标订阅者数据
        subscriber_data.erase(user_key);
        //清除订阅者接收权限
        for (auto& acl : acl_set)
        {
            //简化表示路径
            auto& subscribers = acl.second;
            for (uint64_t index = 0; index < subscribers.size(); index++)
            {
                //若ID匹配则清除该权限
                if (subscribers[index] == user_key)
                {
                    subscribers.erase(subscribers.begin() + index);
                    break;
                }
            }
        }

        logger.info("事件中转站接入已下线");
        //下达成功应答（接收器已在订阅数据卸载前留存）
        reply_push(reply_build(evt->identity, true), receiver);
    }

    //订阅事件修改协议响应
    void Event_Broker::evts_amend_protocol_reply(shared_ptr<Event> evt,
        pair<optional<uint64_t>, optional<uint64_t>>& keys,
        function<void(shared_ptr<Event>)> receiver)
    {
        //简化表示路径
        auto& config = evt->config;
        auto& user_key = keys.first.value();
        //获取订阅者数据
        auto& data = subscriber_data[user_key].subscribed_evts;

        //若订阅事件清单缺失或非数组
        if (!detail::field_check<json>(config, evt_protocol::F_subscribed_evts) ||
            !config[evt_protocol::F_subscribed_evts].is_array())
        {
            logger.warn("Event_Broker::订阅事件清单缺失或非数组");
            //下达失败应答（请求载荷无效）
            reply_push(reply_build(evt->identity, false,
                evt_protocol::error_payload_invalid), receiver);
            return;
        }

        //构造成功应答事件
        shared_ptr<Event> response = reply_build(evt->identity, true);
        //若应答事件构建失败
        if (!response)
        {
            logger.error("Event_Broker::无法构建应答事件");
            logger.error("Event_Broker::事件响应失败");
            return;
        }
        else
        {
            //本次处理生效的合法事件清单
            vector<Event_Identity> legal_evts{};
            //逐条登记订阅事件
            for (const auto& subscribed_event : config[evt_protocol::F_subscribed_evts])
            {
                //若订阅事件标识信息不完整
                if (!detail::field_check<string>(subscribed_event, evt_protocol::F_category) ||
                    !detail::field_check<string>(subscribed_event, evt_protocol::F_tag))
                {
                    logger.warn("Event_Broker::订阅事件标识信息不完整\n事件响应失败");
                    continue;
                }

                //获取订阅事件标识
                Event_Identity identity(subscribed_event[evt_protocol::F_category],
                    subscribed_event[evt_protocol::F_tag]);

                //获取该事件标识订阅者列表
                auto& acl_keys = acl_set[identity];
                //查找目标订阅者迭代器
                auto it = find(acl_keys, user_key);
                //若为订阅事件添加分支
                if (evt->identity.tag == evt_protocol::add)
                {
                    //若订阅者已持有该事件权限
                    if (it != acl_keys.end())
                    {
                        logger.warn("Event_Broker::目标事件已订阅");
                        logger.warn("Event_Broker::请勿二次订阅");
                        continue;
                    }
                    //更新订阅者订阅事件集合
                    data.insert(identity);
                    //登记订阅者权限
                    acl_keys.push_back(user_key);
                    //记录本次合法订阅事件
                    legal_evts.push_back(identity);
                }
                //若为订阅事件移除分支
                else
                {
                    //若订阅者未持有该事件权限
                    if (it == acl_keys.end())
                    {
                        logger.warn("Event_Broker::目标事件未订阅");
                        logger.warn("Event_Broker::移除请求失败");
                        continue;
                    }
                    //从订阅者订阅事件集合中卸载
                    data.erase(identity);
                    //卸载订阅者权限
                    acl_keys.erase(it);
                    //记录本次合法移除事件
                    legal_evts.push_back(identity);
                }
            }

            //若为订阅事件添加分支
            if (evt->identity.tag == evt_protocol::add)
                logger.info("Event_Broker::目标事件已登记");
            //若为订阅事件移除分支
            else
                logger.info("Event_Broker::目标事件已注销");

            //装载本次合法事件清单
            response->config[evt_protocol::F_subscribed_evts] =
                subscribed_evts_build(legal_evts);
            //投递应答事件
            reply_push(response, receiver);

        }

    }

    //订阅事件查询协议响应
    void Event_Broker::evts_check_protocol_reply(shared_ptr<Event> evt,
        pair<optional<uint64_t>, optional<uint64_t>>& keys,
        function<void(shared_ptr<Event>)> receiver)
    {
        //获取订阅者数据
        auto& data = subscriber_data[keys.first.value()].subscribed_evts;

        //构造成功应答事件
        shared_ptr<Event> response = reply_build(evt->identity, true);
        //若应答事件构建失败
        if (!response)
        {
            logger.error("Event_Broker::无法构建应答事件");
            logger.error("Event_Broker::事件响应失败");
            return;
        }
        else
        {
            //装载订阅者当前全部订阅事件清单
            response->config[evt_protocol::F_subscribed_evts] =
                subscribed_evts_build(vector<Event_Identity>(data.begin(), data.end()));
            //投递应答事件
            reply_push(response, receiver);
        }
    }

    //无效协议响应
    void Event_Broker::invalid_protocol_reply(shared_ptr<Event> evt,
        pair<optional<uint64_t>, optional<uint64_t>>& keys,
        function<void(shared_ptr<Event>)> receiver)
    {
        //输出警告日志
        logger.warn("Event_Broker::未知响应协议标签");
        //下达失败应答（请求载荷无效）
        reply_push(reply_build(evt->identity, false, evt_protocol::error_payload_invalid),
            receiver);
    }

    //协议应答
    void Event_Broker::protocol_reply(shared_ptr<Event> evt)
    {
        //若事件为空则结束响应
        if (empty_event_warn(evt))
            return;
        else
        {
            //身份密钥存储
            pair<optional<uint64_t>, optional<uint64_t>> keys;
            //若响应协议初始化成功
            if (protocol_reply_initialize(evt, keys))
                //响应协议分派
                reply_protocol_dispatch(evt, keys);
            else
            {
                logger.warn("Event_Broker::响应协议初始化失败");
                logger.warn("Event_Broker::响应已停止");
            }
        }
    }
}


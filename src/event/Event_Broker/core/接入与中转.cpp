#include "../局部命名空间使用.h"
//获取事件协议
#include "../../Common/事件协议.h"
//获取日志系统
#include "src/log/日志系统运行包.h"

//引擎命名空间
namespace SilverEngine
{
    //事件定向发送
    bool Event_Broker::event_unicast(shared_ptr<Event> evt)
    {
        //若未指定接收对象
        if (!evt->path.receiver.has_value())
            //返回需二次处理
            return false;
        else
        {
            //简化表示路径
            uint64_t target_key = evt->path.receiver.value();
            //获取目标订阅者数据
            auto subscriber = subscriber_data.find(target_key);
            //若目标订阅者存在
            if (subscriber != subscriber_data.end())
                subscriber->second.receiver(evt);
            else
                logger.warn("Event_Broker::未发现定向投递对象\n事件响应失败");

            //定向投递事件不被二次处理
            return true;
        }
    }

    //事件组播发送
    bool Event_Broker::event_multicast(std::shared_ptr<Event> evt)
    {
        //事件发起者身份密钥记录
        std::optional<uint64_t> sender_key = evt->path.sender;
        //该事件标识的订阅者密钥列表
        vector<uint64_t> user_keys{};

        //查找该事件标识的订阅权限
        auto itself_acl = acl_set.find(evt->identity);
        //若该事件标识已登记订阅权限
        if (itself_acl != acl_set.end())
            user_keys = itself_acl->second;

        //查找满订标识的订阅权限
        auto all_acl = acl_set.find(Event_Identity (evt->identity.category, evt_protocol::all));
        //若满订标识已登记订阅权限
        if (all_acl != acl_set.end())
            user_keys.insert(user_keys.end(), all_acl->second.begin(), all_acl->second.end());

        //发送事件
        for (const auto& user_key : user_keys)
        {
            //若发起者注入自身用户密钥与当前订阅者一致则屏蔽发起者
            if (sender_key.has_value() && user_key == sender_key.value())
                continue;

            //获取目标订阅者数据
            auto suscriber = subscriber_data.find(user_key);
            //若目标订阅者不存在或未登记有效接收器
            if (suscriber == subscriber_data.end() || !suscriber->second.receiver)
            {
                logger.warn("Event_Broker::订阅者 {} 未登记有效接收器", user_key);
                logger.warn("Event_Broker::事件投递失败", user_key);
            }
            else
                //投递事件
                suscriber->second.receiver(evt);
        }

        //组播发送完成
        return true;
    }

    //事件接收 —— 单事件重载
    void Event_Broker::receive(shared_ptr<Event> evt)
    {
        //若事件为空
        if (empty_event_warn(evt))
            return;
        //若事件载荷校验未通过
        if (!event_payload_check(evt))
            return;

        //若为定向发送
        if (event_unicast(evt))
            return;
        //反之事件组播
        else
            event_multicast(evt);
    }

    //事件接收 —— 多事件重载
    void Event_Broker::receive(vector<shared_ptr<Event>> event_set)
    {
        //批处理事件
        for (int process_time = 0; process_time < event_set.size(); process_time++)
            receive(event_set[process_time]);
    }

    //订阅者登记注册
    std::shared_ptr<Event> Event_Broker::attach
    (std::shared_ptr<Event> attach_info,
        std::function<void(std::shared_ptr<Event>)> receiver)
    {
        //构造回复事件
        shared_ptr<Event> response(new(nothrow)Event());
        //若回复事件构造失败
        if (!response)
        {
            logger.warn("Event_Broker::无法分配内存构造有效回复事件");
            logger.warn("Event_Broker::接入已终止");
            return response;
        }

        //简化表示路径
        auto& config = response->config;
        //标记接入失败
        config[evt_protocol::F_subscribed] = false;
        //标记处理失败
        config[evt_protocol::F_success] = false;
        //回传中转站身份密钥，供订阅者定向订阅管理事件
        config[evt_protocol::F_broker_key] = broker_user_key;

        //若事件接收器不存在
        if (!receiver)
        {
            logger.warn("Event_Broker::未包含有效事件接收器");
            logger.info("Event_Broker::接入失败");
            //记录接入失败原因
            config[evt_protocol::F_error] = evt_protocol::error_no_receiver;
        }
        else
        {
            //解析身份密钥
            pair<optional<uint64_t>, optional<uint64_t>> keys =identity_key_parse(attach_info);
            //校验身份密钥
            shared_ptr<Event> check_results = identity_key_check(keys.first, keys.second);
            //若身份密钥有效
            if (check_results->config[evt_protocol::F_key_valid])
            {
                //简化表示路径
                auto& user_key = keys.first.value();
                auto& terminal_key = keys.second.value();
                //若为新增订阅者或密钥检验通过
                if (!check_results->config[evt_protocol::F_subscribed] ||
                    check_results->config[evt_protocol::F_key_matched])
                {
                    //若为新增订阅者
                    if (!check_results->config[evt_protocol::F_subscribed])
                    {
                        //订阅者原有身份密钥移入黑名单保证其失效
                        user_key_pool.ban(user_key);
                        //分配新身份密钥
                        optional<uint64_t> new_user_key = user_key_pool.get();
                        //若身份密钥池已耗尽
                        if (!new_user_key.has_value())
                        {
                            logger.error("Event_Broker::身份密钥池已耗尽");
                            logger.error("Event_Broker::接入失败");
                            //记录接入失败原因
                            config[evt_protocol::F_error] =
                                evt_protocol::error_key_pool_exhausted;
                            return response;
                        }
                        else
                        {
                            //记录新身份密钥
                            user_key = new_user_key.value();
                            //分配新身份密钥并注册该订阅者
                            subscriber_data.emplace(user_key, Subscriber_Data{});
                            //保存终端身份密钥
                            subscriber_data[user_key].terminal_key = terminal_key;
                        }
                    }

                    //初始化/覆盖事件接收器
                    subscriber_data[user_key].receiver = receiver;
                    //记录接入成功信息
                    config[evt_protocol::F_subscribed] = true;
                    //记录处理成功
                    config[evt_protocol::F_success] = true;
                    //记录新用户身份密钥/若为二次接入则仍为原身份密钥
                    config[evt_protocol::F_user_key] = user_key;
                }
                else
                {
                    logger.warn("Event_Broker::终端身份密钥匹配失败");
                    logger.warn("Event_Broker::接入失败");
                    //记录接入失败原因
                    config[evt_protocol::F_error] = evt_protocol::error_key_mismatch;
                }
            }
            else
            {
                logger.warn("Event_Broker::接入信息载荷无效");
                logger.warn("Event_Broker::接入失败");
                //记录接入失败原因
                config[evt_protocol::F_error] = evt_protocol::error_payload_invalid;
            }
        }

        //返回接入信息
        return response;
    }

}


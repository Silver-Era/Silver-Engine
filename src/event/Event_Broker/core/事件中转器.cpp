#include "../局部命名空间使用.h"
#include "src/log/日志系统运行包.h"

//引擎命名空间
namespace SilverEngine
{
    //构造函数
    Event_Broker::Event_Broker(void)
    {
        //生成自身权限密钥
        uint64_t acl_key = static_cast<uint64_t>(std::hash<std::string>{}("Event_Broker"));
        //封装事件处理入口
        auto evt_process = [this](std::shared_ptr<Event> evt)
            {
                this->process(evt);
            };
        //自身接入事件系统
        attach("Event_Broker", acl_key, evt_process);

        //中转站保留事件标识（自身处理契约的入口标识）
        vector<Event_Identity> reserved_identities{
            Event_Identity(event_protocol::subscriber, event_protocol::check),
            Event_Identity(event_protocol::subscriber, event_protocol::detach),
            Event_Identity(event_protocol::subscribed_events, event_protocol::add),
            Event_Identity(event_protocol::subscribed_events, event_protocol::remove)
        };
        //逐条登记自身订阅权限（否则这些事件会被事件接收直接丢弃）
        for (const auto& identity : reserved_identities)
            acl_set[identity].push_back(acl_key);
    }

    //空事件警告
    bool Event_Broker::empty_event_warn(shared_ptr<Event> evt)
    {
        //若事件为空
        if (!evt)
        {
            logger.warn("Event_Broker::事件为空\n已略过该事件处理");
            return true;
        }
        else
            return false;
    }

    //事件载荷校验
    bool Event_Broker::event_payload_check(shared_ptr<Event> evt)
    {
        //默认事件载荷完整有效
        bool valid = true;

        //若事件标识信息不完整
        if (evt->identity.category.empty() || evt->identity.tag.empty())
        {
            logger.warn("Event_Broker::事件标识信息不完整\n已略过该事件处理");
            valid = false;
        }
        //若事件标识未注册
        if (!acl_set.count(evt->identity))
        {
            logger.warn("Event_Broker::事件订阅者不存在\n已略过该事件处理");
            valid = false;
        }
        //若事件标签为已占用字段
        if (evt->identity.tag == event_protocol::all)
        {
            logger.warn("Event_Broker::All标签已占用\n已略过该事件处理");
            valid = false;
        }

        return valid;
    }

    //事件对象查找
    optional<uint64_t> Event_Broker::event_object_find(shared_ptr<Event> evt, string object)
    {
        //若查找对象为空
        if (object.empty())
            return nullopt;

        //查找事件对象
        auto it = mapping.find(object);
        //若事件对象存在
        if (it != mapping.end())
            return it->second;
        else
            return nullopt;
    }

    //权限密钥校验
    bool Event_Broker::acl_key_check(shared_ptr<Event> evt, const uint64_t& candidate_key)
    {
        //若目标对象权限密钥字段无效
        if (!detail::field_check<uint64_t>(evt->config, event_protocol::field_acl_key))
        {
            logger.warn("Event_Broker::目标对象权限密钥字段无效");
            return false;
        }

        //若权限密钥匹配失败
        if (candidate_key != evt->config[event_protocol::field_acl_key])
        {
            logger.error("Event_Broker::权限密钥不匹配");
            return false;
        }
        else
            return true;
    }

    //事件定向发送
    bool Event_Broker::event_unicast(shared_ptr<Event> evt)
    {
        //若未指定接收对象
        if (evt->receiver.empty())
            return false;
        else
        {
            //获取目标权限密钥
            optional<uint64_t> target_key = event_object_find(evt,evt->receiver);
            //若目标存在
            if(target_key.has_value())
                //使用密钥映射事件接收端口定向发送事件
                receivers[target_key.value()](evt);
            else
                logger.warn("Event_Broker::未发现定向投递对象\n已略过该事件处理");;
            return true;
        }
    }

    //事件组播发送
    bool Event_Broker::event_multicast(std::shared_ptr<Event> evt)
    {
        //事件发起者权限密钥记录
        std::optional<uint64_t> sender_key = event_object_find(evt, evt->sender);

        //获取该事件标识订阅者列表
        vector<uint64_t> acl_keys = acl_set[evt->identity];
        //该事件分类的满订标识
        Event_Identity all_identity(evt->identity.category, event_protocol::all);
        //获取该事件分类满订阅者列表
        acl_keys.insert(acl_keys.end(),
            acl_set[all_identity].begin(),
            acl_set[all_identity].end());

        //发送事件
        for (int send_time = 0; send_time < acl_keys.size(); send_time++)
        {
            //若发起者密钥可查询且存在则屏蔽发起者
            if (!sender_key.has_value() || acl_keys[send_time] != sender_key)
                receivers[acl_keys[send_time]](evt);
        }

        //组播发送完成
        return true;
    }

    //订阅者分支处理
    void Event_Broker::subscriber_branch_process(std::shared_ptr<Event> evt)
    {
        //简化表示路径
        auto& config = evt->config;
        //获取目标对象名
        string object = config[event_protocol::field_object];
        //获取目标对象权限密钥
        optional<uint64_t> target_key = event_object_find(evt, object);

        //若为订阅者查看分支
        if (evt->identity.tag == event_protocol::check)
        {
            //若待查询对象不存在
            if (!target_key.has_value())
                config[event_protocol::field_subscribed] = false;
            else
                config[event_protocol::field_subscribed] = true;
            return;
        }
        //若为订阅者退出分支
        else if (evt->identity.tag == event_protocol::detach)
        {
            //若待退出订阅者不存在
            if (!target_key.has_value())
            {
                logger.warn("Event_Broker::目标订阅者不存在");
                logger.warn("Event_Broker::无法卸载其订阅记录");
                return;
            }

            //若权限密钥匹配失败
            if(!acl_key_check(evt,target_key.value()))
                logger.error("Event_Broker::已驳回该违规操作");
            else
            {
                //取消订阅者编号映射
                mapping.erase(object);
                //卸载订阅者接收入口
                receivers.erase(target_key.value());
                //清除订阅者接收权限
                for (auto& acl : acl_set)
                {
                    //简化表示路径
                    auto& subscribers = acl.second;
                    for (uint64_t index = 0; index < subscribers.size(); index++)
                    {
                        //若ID匹配则清除该权限
                        if (subscribers[index] == target_key)
                        {
                            subscribers.erase(subscribers.begin() + index);
                            break;
                        }
                    }
                }

                logger.info("事件中转站接入已下线");
            }
        }
    }

    //订阅事件分支处理
    void Event_Broker::events_branch_process(std::shared_ptr<Event> evt)
    {
        //简化表示路径
        auto& config = evt->config;

        //获取目标订阅者名称
        string object = config[event_protocol::field_object];
        //获取目标订阅者权限密钥
        optional<uint64_t> subscriber_key = event_object_find(evt, object);
        //若目标订阅者不存在
        if(!subscriber_key.has_value())
        {
            logger.warn("Event_Broker::目标订阅者不存在");
            logger.warn("Event_Broker::无法更新其订阅记录");
            return;
        }

        //若权限密钥匹配失败
        if (!acl_key_check(evt, subscriber_key.value()))
            logger.error("Event_Broker::已驳回该违规操作");
        else
        {
            //若为订阅事件添加分支
            if (evt->identity.tag == event_protocol::add)
            {
                //若订阅事件清单缺失或非数组
                if (!detail::field_check<json>(config, event_protocol::field_subscribed_events) ||
                    !config[event_protocol::field_subscribed_events].is_array())
                {
                    logger.warn("Event_Broker::订阅事件清单缺失或非数组\n已略过该事件");
                    return;
                }

                //逐条登记订阅事件
                for (const auto& subscribed_event : config[event_protocol::field_subscribed_events])
                {
                    //若订阅事件标识信息不完整
                    if (!detail::field_check<string>(subscribed_event, event_protocol::field_category) ||
                        !detail::field_check<string>(subscribed_event, event_protocol::field_tag))
                    {
                        logger.warn("Event_Broker::订阅事件标识信息不完整\n已略过该事件");
                        continue;
                    }

                    //获取订阅事件标识
                    Event_Identity identity(subscribed_event[event_protocol::field_category],
                        subscribed_event[event_protocol::field_tag]);
                    //获取该事件标识订阅者列表
                    auto& acl_keys = acl_set[identity];
                    //已授权标记
                    bool is_added = false;
                    //匹配订阅者是否已授权
                    for (uint64_t index = 0; index < acl_keys.size(); index++)
                    {
                        //若订阅者已授权
                        if (acl_keys[index] == subscriber_key)
                        {
                            is_added = true;
                            break;
                        }
                    }
                    //若订阅者尚未授权
                    if (!is_added)
                        //登记订阅者权限密钥
                        acl_keys.push_back(subscriber_key.value());
                }

                logger.info("事件中转站订阅事件已登记");
            }
            //若为订阅事件移除分支
            else if (evt->identity.tag == event_protocol::remove)
            {
                //若订阅事件清单缺失或非数组
                if (!detail::field_check<nlohmann::json>(config, event_protocol::field_subscribed_events) ||
                    !config[event_protocol::field_subscribed_events].is_array())
                {
                    logger.warn("Event_Broker::订阅事件清单缺失或非数组\n已略过该事件");
                    return;
                }

                //逐条移除订阅事件
                for (const auto& subscribed_event : config[event_protocol::field_subscribed_events])
                {
                    //若订阅事件标识信息不完整
                    if (!detail::field_check<string>(subscribed_event, event_protocol::field_category) ||
                        !detail::field_check<string>(subscribed_event, event_protocol::field_tag))
                    {
                        logger.warn("Event_Broker::订阅事件标识信息不完整\n已略过该事件");
                        continue;
                    }

                    //获取订阅事件标识
                    Event_Identity identity(subscribed_event[event_protocol::field_category], subscribed_event[event_protocol::field_tag]);
                    //查找该事件标识订阅者列表
                    auto acl_it = acl_set.find(identity);
                    //若该事件标识未登记任何订阅者
                    if (acl_it == acl_set.end())
                    {
                        logger.warn("Event_Broker::订阅事件标识未登记\n已略过该事件");
                        continue;
                    }
                    //获取订阅者列表
                    auto& acl_keys = acl_it->second;
                    //逐项匹配待移除订阅者
                    for (uint64_t index = 0; index < acl_keys.size(); index++)
                    {
                        //若订阅者已授权
                        if (acl_keys[index] == subscriber_key)
                        {
                            //移除订阅者权限密钥
                            acl_keys.erase(acl_keys.begin() + index);
                            break;
                        }
                    }
                }

                logger.info("事件中转站订阅事件已注销");
            }
        }

    }

    //订阅者登记注册
    void Event_Broker::attach
    (const string& subscriber, const uint64_t& acl_key,
        function<void(shared_ptr<Event>)> receiver)
    {
        //若接入者为空或事件接收器不存在
        if (subscriber.empty() || !receiver)
        {
            logger.warn("Event_Broker::订阅者为空或未包含有效事件接收器");
            logger.info("接入失败");
            return;
        }

        //注册订阅者权限密钥
        mapping.insert_or_assign(subscriber, acl_key);
        //注册事件接收器
        receivers.insert_or_assign(acl_key, receiver);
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

    //事件处理
    void Event_Broker::process(shared_ptr<Event> evt)
    {
        //若事件为空
        if (empty_event_warn(evt))
            return;

        //简化表示路径
        auto& config = evt->config;

        //若目标对象字段无效
        if (!detail::field_check<string>(config, event_protocol::field_object))
        {
            logger.warn("Event_Broker::目标对象字段无效\n已略过该事件");
            return;
        }

        //若为订阅者分支
        if (evt->identity.category == event_protocol::subscriber)
        {
            //若为订阅者查看分支
            if(evt->identity.tag == event_protocol::check)
            {
                //获取待查询对象名
                string obejct = config[event_protocol::field_object];
                //查询目标对象
                auto it = mapping.find(obejct);
                //若目标对象不存在
                if (it == mapping.end())
                    //设置目标对象不存在
                    config[event_protocol::field_subscribed] = false;
                else
                    //设置目标对象存在
                    config[event_protocol::field_subscribed] = true;
            }
            //若为订阅者退出分支
            else if (evt->identity.tag == event_protocol::detach)
            {
                //获取待退出订阅者名称
                string object = config[event_protocol::field_object];
                //待退出订阅者权限密钥记录
                uint64_t suscriber_key;
                //查找待退出订阅者
                auto it = mapping.find(object);
                //若待退出订阅者存在
                if (it != mapping.end())
                    suscriber_key = it->second;
                //若待退出订阅者不存在
                else
                {
                    logger.warn("Event_Broker::目标订阅者不存在");
                    logger.warn("Event_Broker::无法卸载其订阅记录");
                    return;
                }
                
                //若目标对象权限密钥字段无效
                if (!detail::field_check<uint64_t>(config, event_protocol::field_acl_key))
                {
                    logger.warn("Event_Broker::目标对象权限密钥字段无效\n已略过该事件");
                    return;
                }
                //检查密钥是否匹配
                if (suscriber_key == config[event_protocol::field_acl_key])
                {
                    //取消订阅者编号映射
                    mapping.erase(object);
                    //卸载订阅者接收入口
                    receivers.erase(suscriber_key);
                    //清除订阅者接收权限
                    for (auto& acl : acl_set)
                    {
                        //简化表示路径
                        auto& subscribers = acl.second;
                        for (uint64_t index = 0; index < subscribers.size(); index++)
                        {
                            //若ID匹配则清除该权限
                            if (subscribers[index] == suscriber_key)
                            {
                                subscribers.erase(subscribers.begin() + index);
                                break;
                            }
                        }
                    }

                    logger.info("事件中转站接入已下线");
                }
                else
                {
                    logger.error("Event_Broker::权限密钥不匹配");
                    logger.error("Event_Broker::已驳回该违规操作");
                } 
            }
        }
        //若为订阅事件分支
        if (evt->identity.category == event_protocol::subscribed_events)
        {
            //获取目标订阅者名称
            string object = config[event_protocol::field_object];
            //目标订阅者权限密钥记录
            uint64_t suscriber_key;
            //查找目标订阅者
            auto it = mapping.find(object);
            //若目标订阅者存在
            if (it != mapping.end())
                suscriber_key = it->second;
            //若目标订阅者不存在
            else
            {
                logger.warn("Event_Broker::目标订阅者不存在");
                logger.warn("Event_Broker::无法更新其订阅记录");
                return;
            }

            //若目标对象权限密钥字段无效
            if (!detail::field_check<uint64_t>(config, event_protocol::field_acl_key))
            {
                logger.warn("Event_Broker::目标对象权限密钥字段无效\n已略过该事件");
                return;
            }
            //检查密钥是否匹配
            if (suscriber_key == config[event_protocol::field_acl_key])
            {
                //若为订阅事件添加分支
                if (evt->identity.tag == event_protocol::add)
                {
                    //若订阅事件清单缺失或非数组
                    if (!detail::field_check<nlohmann::json>(config, event_protocol::field_subscribed_events) ||
                        !config[event_protocol::field_subscribed_events].is_array())
                    {
                        logger.warn("Event_Broker::订阅事件清单缺失或非数组\n已略过该事件");
                        return;
                    }

                    //逐条登记订阅事件
                    for (const auto& subscribed_event : config[event_protocol::field_subscribed_events])
                    {
                        //若订阅事件标识信息不完整
                        if (!detail::field_check<string>(subscribed_event, event_protocol::field_category) ||
                            !detail::field_check<string>(subscribed_event, event_protocol::field_tag))
                        {
                            logger.warn("Event_Broker::订阅事件标识信息不完整\n已略过该事件");
                            continue;
                        }

                        //获取订阅事件标识
                        Event_Identity identity(subscribed_event[event_protocol::field_category], subscribed_event[event_protocol::field_tag]);
                        //获取该事件标识订阅者列表
                        auto& acl_keys = acl_set[identity];
                        //已授权标记
                        bool is_added = false;
                        //匹配订阅者是否已授权
                        for (uint64_t index = 0; index < acl_keys.size(); index++)
                        {
                            //若订阅者已授权
                            if (acl_keys[index] == suscriber_key)
                            {
                                is_added = true;
                                break;
                            }
                        }
                        //若订阅者尚未授权
                        if (!is_added)
                            //登记订阅者权限密钥
                            acl_keys.push_back(suscriber_key);
                    }

                    logger.info("事件中转站订阅事件已登记");
                }
                //若为订阅事件移除分支
                else if (evt->identity.tag == event_protocol::remove)
                {
                    //若订阅事件清单缺失或非数组
                    if (!detail::field_check<nlohmann::json>(config, event_protocol::field_subscribed_events) ||
                        !config[event_protocol::field_subscribed_events].is_array())
                    {
                        logger.warn("Event_Broker::订阅事件清单缺失或非数组\n已略过该事件");
                        return;
                    }

                    //逐条移除订阅事件
                    for (const auto& subscribed_event : config[event_protocol::field_subscribed_events])
                    {
                        //若订阅事件标识信息不完整
                        if (!detail::field_check<string>(subscribed_event, event_protocol::field_category) ||
                            !detail::field_check<string>(subscribed_event, event_protocol::field_tag))
                        {
                            logger.warn("Event_Broker::订阅事件标识信息不完整\n已略过该事件");
                            continue;
                        }

                        //获取订阅事件标识
                        Event_Identity identity(subscribed_event[event_protocol::field_category], subscribed_event[event_protocol::field_tag]);
                        //查找该事件标识订阅者列表
                        auto acl_it = acl_set.find(identity);
                        //若该事件标识未登记任何订阅者
                        if (acl_it == acl_set.end())
                        {
                            logger.warn("Event_Broker::订阅事件标识未登记\n已略过该事件");
                            continue;
                        }
                        //获取订阅者列表
                        auto& acl_keys = acl_it->second;
                        //逐项匹配待移除订阅者
                        for (uint64_t index = 0; index < acl_keys.size(); index++)
                        {
                            //若订阅者已授权
                            if (acl_keys[index] == suscriber_key)
                            {
                                //移除订阅者权限密钥
                                acl_keys.erase(acl_keys.begin() + index);
                                break;
                            }
                        }
                    }

                    logger.info("事件中转站订阅事件已注销");
                }
            }
            else
            {
                logger.error("Event_Broker::权限密钥不匹配");
                logger.error("Event_Broker::已驳回该违规操作");
            }
        }
    }

}


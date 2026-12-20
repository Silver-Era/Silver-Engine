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
        //构造接入信息
        shared_ptr<Event> attach_info(new(nothrow) Event());
        //若信息构造失败
        if (!attach_info)
        {
            logger.error("Event_Broker::构造初始化失败!!!内存严重不足!!!");
            return;
        }
        //简化表示路径
        auto& config = attach_info->config;

        //计算并保存中转站自身用户身份密钥
        broker_user_key = static_cast<uint64_t>(std::hash<std::string>{}("Event_Broker"));
        //注入用户身份密钥
        config[event_protocol::field_user_key] = broker_user_key;
        //注入终端身份密钥
        config[event_protocol::field_terminal_key] = static_cast<uint64_t>(std::hash<std::string>{}("Event_Terminal"));
        //封装事件处理入口
        auto evt_process = [this](std::shared_ptr<Event> evt)
            {
                this->process(evt);
            };
        //自身接入事件系统
        shared_ptr<Event> response = attach(attach_info, evt_process);
        //若接入应答无效或接入失败
        if (!response || !response->config.value(event_protocol::field_subscribed, false))
        {
            logger.error("Event_Broker::自身接入事件系统失败");
            return;
        }
        //记录中转站最终用户身份密钥
        if (response->config.contains(event_protocol::field_user_key) &&
            response->config[event_protocol::field_user_key].is_number_unsigned())
            broker_user_key = response->config[event_protocol::field_user_key].get<uint64_t>();

        //中转站保留事件标识（自身处理契约的入口标识）
        vector<Event_Identity> reserved_identities{
            Event_Identity(event_protocol::subscriber, event_protocol::identity_change),
            Event_Identity(event_protocol::subscriber, event_protocol::detach),
            Event_Identity(event_protocol::subscribed_events, event_protocol::add),
            Event_Identity(event_protocol::subscribed_events, event_protocol::remove),
            Event_Identity(event_protocol::subscribed_events, event_protocol::check)
        };
        //逐条登记自身订阅权限
        for (const auto& identity : reserved_identities)
            acl_set[identity].push_back(broker_user_key);
    }

    //空事件警告
    bool Event_Broker::empty_event_warn(shared_ptr<Event> evt)
    {
        //若事件为空
        if (!evt)
        {
            logger.warn("Event_Broker::事件为空\n事件响应失败");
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
            logger.warn("Event_Broker::事件标识信息不完整\n事件响应失败");
            valid = false;
        }
        //若事件标识未注册
        if (!acl_set.count(evt->identity))
        {
            logger.warn("Event_Broker::事件订阅者不存在\n事件响应失败");
            valid = false;
        }
        //若事件标签为已占用字段
        if (evt->identity.tag == event_protocol::all)
        {
            logger.warn("Event_Broker::All标签已占用\n事件响应失败");
            valid = false;
        }

        return valid;
    }

    //身份密钥解析
    pair<optional<uint64_t>, optional<uint64_t>> Event_Broker::identity_key_parse(shared_ptr<Event> evt)
    {
        //构造身份密钥对
        pair<optional<uint64_t>, optional<uint64_t>> keys{};
        //若事件为空
        if (!evt)
            //返回无效密钥
            return keys;
        else
        {
            //简化表示路径
            auto& config = evt->config;
            //若目标用户/终端身份密钥字段无效
            if (!detail::field_check<uint64_t>(config, event_protocol::field_user_key) ||
                !detail::field_check<uint64_t>(config, event_protocol::field_terminal_key))
            {
                logger.warn("Event_Broker::目标用户身份/终端密钥字段无效");
                logger.warn("Event_Broker::解析失败");
                return keys;
            }
            else
            {
                //解析身份密钥
                keys.first = config[event_protocol::field_user_key];
                keys.second = config[event_protocol::field_terminal_key];
                //返回密钥对
                return keys;
            }
        }
    }

    //身份密钥校验
    shared_ptr<Event> Event_Broker::identity_key_check(optional<uint64_t> user_key, 
        optional<uint64_t> terminal_key)
    {
        //构造校验结果
        shared_ptr<Event> check_result(new(nothrow) Event());
        //若校验结果构造失败
        if (!check_result)
        {
            logger.error("Event_Broker::内存严重不足!!!");
            logger.error("Event_Broker::无法进行密钥校验!!!");
            return check_result;
        }
        //简化表示路径
        auto& config = check_result->config;

        //若身份密钥无效
        if (!user_key.has_value() || !terminal_key.has_value())
        {
            logger.warn("Event_Broker::目标用户身份/终端密钥字段无效");
            logger.warn("Event_Broker::校验未通过");
            //标记密钥无效
            config[event_protocol::field_key_valid] = false;
            //标记订阅者不存在
            config[event_protocol::field_subscribed] = false;
            //标记密钥不匹配
            config[event_protocol::field_key_matched] = false;
        }
        else
        {
            //标记密钥有效
            config[event_protocol::field_key_valid] = true;
            //查找目标订阅者
            auto it = subscriber_data.find(user_key.value());
            //若目标订阅者不存在
            if (it == subscriber_data.end())
            {
                logger.warn("Event_Broker::目标订阅者不存在");
                logger.warn("Event_Broker::校验未通过");
                //标记订阅者不存在
                config[event_protocol::field_subscribed] = false;
            }
            //若目标订阅者存在
            else
            {
                //标记订阅者存在
                config[event_protocol::field_subscribed] = true;
                //若终端密钥匹配
                if (it->second.terminal_key == terminal_key)
                    //标记校验通过
                    config[event_protocol::field_key_matched] = true;
                else
                {
                    logger.warn("Event_Broker::终端身份密钥匹配失败");
                    logger.warn("Event_Broker::校验未通过");
                    //标记校验失败
                    config[event_protocol::field_key_matched] = false;
                }
            }
        }

        //返回校验结果
        return check_result;
    }

    //事件定向发送
    bool Event_Broker::event_unicast(shared_ptr<Event> evt)
    {
        //若未指定接收对象
        if (!evt->path.receiver.has_value())
            return false;
        else
        {
            //简化表示路径
            uint64_t target_key = evt->path.receiver.value();
            //获取目标订阅者数据
            auto it = subscriber_data.find(target_key);
            //若目标订阅者
            if(it != subscriber_data.end())
                //使用密钥映射事件接收端口定向发送事件
                it->second.receiver(evt);
            else
                logger.warn("Event_Broker::未发现定向投递对象\n事件响应失败");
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
        auto acl_it = acl_set.find(evt->identity);
        //若该事件标识已登记订阅权限
        if (acl_it != acl_set.end())
            user_keys = acl_it->second;
        //该事件分类的满订标识
        Event_Identity all_identity(evt->identity.category, event_protocol::all);
        //查找满订标识的订阅权限
        auto all_it = acl_set.find(all_identity);
        //若满订标识已登记订阅权限
        if (all_it != acl_set.end())
            user_keys.insert(user_keys.end(), all_it->second.begin(), all_it->second.end());

        //发送事件
        for (const auto& user_key : user_keys)
        {
            //若发起者密钥可查询且与当前订阅者一致则屏蔽发起者
            if (sender_key.has_value() && user_key == sender_key.value())
                continue;
            //获取目标订阅者数据
            auto it = subscriber_data.find(user_key);
            //若目标订阅者未登记有效接收器
            if (it == subscriber_data.end() || !it->second.receiver)
            {
                logger.warn("Event_Broker::订阅者 {} 未登记有效接收器，已跳过投递", user_key);
                continue;
            }
            //投递事件
            it->second.receiver(evt);
        }

        //组播发送完成
        return true;
    }

    //订阅者分支处理
    void Event_Broker::subscriber_branch_process(std::shared_ptr<Event> evt)
    {
        //解析身份密钥
        std::pair<std::optional<uint64_t>, std::optional<uint64_t>> keys =
            identity_key_parse(evt);
        //校验身份密钥
        std::shared_ptr<Event> check_result = identity_key_check(keys.first, keys.second);

        //若目标订阅者不存在
        if (!check_result->config[event_protocol::field_subscribed])
        {
            logger.warn("Event_Broker::目标订阅者不存在");
            logger.warn("Event_Broker::无有效接收器可下达应答，已丢弃");
            return;
        }
        //留存请求方接收器（身份迁移/退出后订阅数据即失效）
        const std::function<void(std::shared_ptr<Event>)> receiver =
            subscriber_data[keys.first.value()].receiver;

        //若密钥校验未通过
        if (!check_result->config[event_protocol::field_key_matched])
        {
            logger.warn("Event_Broker::已驳回此违规操作");
            //下达失败应答（终端身份密钥不匹配）
            reply_push(reply_build(evt->identity, false, event_protocol::error_key_mismatch),
                receiver);
            return;
        }

        //若为订阅者身份密钥更换分支
        if (evt->identity.tag == event_protocol::identity_change)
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
            //禁用旧用户身份密钥
            user_key_pool.ban(abandoned_key);
            //分配新用户身份密钥
            optional<uint64_t> new_user_key = user_key_pool.get();
            //若身份密钥池已耗尽
            if (!new_user_key.has_value())
            {
                logger.error("Event_Broker::身份密钥池已耗尽");
                logger.error("Event_Broker::身份密钥更换失败");
                //下达失败应答（密钥池耗尽）
                reply_push(reply_build(evt->identity, false,
                    event_protocol::error_key_pool_exhausted), receiver);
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

            //构造身份变化广播事件
            shared_ptr<Event> broadcast(new(nothrow) Event());
            //若事件构造失败
            if (broadcast)
            {
                //应答沿用请求标识
                broadcast->identity = evt->identity;
                //应答以中转站为发起者（组播时屏蔽中转站自身）
                broadcast->path.sender = broker_user_key;
                //记录新用户身份密钥
                broadcast->config[event_protocol::field_user_key] = new_user_key.value();
                //记录废弃用户身份密钥
                broadcast->config[event_protocol::field_abandoned_key] = abandoned_key;
                //向订阅该标识的外部方统一广播身份变化（新密钥与旧密钥同时暴露）
                event_multicast(broadcast);
            }
            else
                logger.error("Event_Broker::身份变化广播事件构造失败");

            //构造请求方应答（携带身份密钥替换情况）
            shared_ptr<Event> response = reply_build(evt->identity, true);
            //若应答事件构造失败
            if (!response)
            {
                logger.error("Event_Broker::应答事件构造失败");
                return;
            }
            //记录新用户身份密钥
            response->config[event_protocol::field_user_key] = new_user_key.value();
            //记录废弃用户身份密钥
            response->config[event_protocol::field_abandoned_key] = abandoned_key;
            //定向回执请求方（组播按发起者屏蔽，请求方需单独告知）
            reply_push(response, receiver);
        }
        //若为订阅者退出分支
        else if (evt->identity.tag == event_protocol::detach)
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
        //若为未知订阅者标签
        else
        {
            logger.warn("Event_Broker::未知订阅者协议标签");
            //下达失败应答（请求载荷无效）
            reply_push(reply_build(evt->identity, false, event_protocol::error_payload_invalid),
                receiver);
        }
    }

    //订阅事件清单序列化
    json Event_Broker::subscribed_events_build(
        const vector<Event_Identity>& subscribed_events) const
    {
        //构造事件清单数组
        json event_list = json::array();
        //逐条写入事件标识
        for (const auto& identity : subscribed_events)
        {
            //构造单条事件标识对象
            json entry = json::object();
            //记录事件类别
            entry[event_protocol::field_category] = identity.category;
            //记录事件标签
            entry[event_protocol::field_tag] = identity.tag;
            //追加到事件清单
            event_list.push_back(entry);
        }

        //返回事件清单
        return event_list;
    }

    //协议应答构造
    std::shared_ptr<Event> Event_Broker::reply_build(const Event_Identity& identity,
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
        response->config[event_protocol::field_success] = success;
        //若处理失败且给出原因码
        if (!success && error)
            response->config[event_protocol::field_error] = error;

        //返回应答事件
        return response;
    }

    //协议应答投递
    bool Event_Broker::reply_push(std::shared_ptr<Event> response,
        const std::function<void(std::shared_ptr<Event>)>& receiver)
    {
        //若应答事件或接收器无效
        if (!response || !receiver)
        {
            logger.warn("Event_Broker::应答事件投递失败");
            return false;
        }
        //直投请求方接收器
        receiver(response);

        //返回投递成功
        return true;
    }

    //订阅事件分支处理
    void Event_Broker::events_branch_process(std::shared_ptr<Event> evt)
    {
        //简化表示路径
        auto& config = evt->config;

        //解析身份密钥
        std::pair<std::optional<uint64_t>, std::optional<uint64_t>> keys =
            identity_key_parse(evt);
        //校验身份密钥
        std::shared_ptr<Event> check_result = identity_key_check(keys.first, keys.second);
        //若目标订阅者不存在
        if (!check_result->config[event_protocol::field_subscribed])
        {
            logger.warn("Event_Broker::目标订阅者不存在");
            logger.warn("Event_Broker::无有效接收器可下达应答，已丢弃");
            return;
        }
        //留存请求方接收器
        const std::function<void(std::shared_ptr<Event>)> receiver =
            subscriber_data[keys.first.value()].receiver;

        //若密钥校验未通过
        if (!check_result->config[event_protocol::field_key_matched])
        {
            logger.warn("Event_Broker::已驳回此违规操作");
            //下达失败应答（终端身份密钥不匹配）
            reply_push(reply_build(evt->identity, false, event_protocol::error_key_mismatch),
                receiver);
            return;
        }

        //简化表示路径
        auto& user_key = keys.first.value();
        //获取订阅者数据
        auto& data = subscriber_data[user_key].subscribed_events;

        //若为订阅事件添加/移除分支
        if (evt->identity.tag == event_protocol::add ||
            evt->identity.tag == event_protocol::remove)
        {
            //若订阅事件清单缺失或非数组
            if (!detail::field_check<json>(config, event_protocol::field_subscribed_events) ||
                !config[event_protocol::field_subscribed_events].is_array())
            {
                logger.warn("Event_Broker::订阅事件清单缺失或非数组");
                //下达失败应答（请求载荷无效）
                reply_push(reply_build(evt->identity, false,
                    event_protocol::error_payload_invalid), receiver);
                return;
            }

            //本次处理生效的合法事件清单
            vector<Event_Identity> legal_events{};

            //逐条登记订阅事件
            for (const auto& subscribed_event : config[event_protocol::field_subscribed_events])
            {
                //若订阅事件标识信息不完整
                if (!detail::field_check<string>(subscribed_event, event_protocol::field_category) ||
                    !detail::field_check<string>(subscribed_event, event_protocol::field_tag))
                {
                    logger.warn("Event_Broker::订阅事件标识信息不完整\n事件响应失败");
                    continue;
                }

                //获取订阅事件标识
                Event_Identity identity(subscribed_event[event_protocol::field_category],
                    subscribed_event[event_protocol::field_tag]);
                //获取该事件标识订阅者列表
                auto& acl_keys = acl_set[identity];
                //查找目标订阅者迭代器
                auto it = find(acl_keys, user_key);

                //若为订阅事件添加分支
                if (evt->identity.tag == event_protocol::add)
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
                    legal_events.push_back(identity);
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
                    legal_events.push_back(identity);
                }
            }

            //若为订阅事件添加分支
            if (evt->identity.tag == event_protocol::add)
                logger.info("Event_Broker::目标事件已登记");
            //若为订阅事件移除分支
            else
                logger.info("Event_Broker::目标事件已注销");

            //构造成功应答事件
            shared_ptr<Event> response = reply_build(evt->identity, true);
            //若应答事件构建失败
            if (!response)
            {
                logger.error("Event_Broker::无法构建应答事件");
                logger.error("Event_Broker::事件响应失败");
                return;
            }
            //装载本次合法事件清单
            response->config[event_protocol::field_subscribed_events] =
                subscribed_events_build(legal_events);
            //投递应答事件
            reply_push(response, receiver);
        }
        //若为订阅事件查询分支
        else if (evt->identity.tag == event_protocol::check)
        {
            //构造成功应答事件
            shared_ptr<Event> response = reply_build(evt->identity, true);
            //若应答事件构建失败
            if (!response)
            {
                logger.error("Event_Broker::无法构建应答事件");
                logger.error("Event_Broker::事件响应失败");
                return;
            }
            //装载订阅者当前全部订阅事件清单
            response->config[event_protocol::field_subscribed_events] =
                subscribed_events_build(vector<Event_Identity>(data.begin(), data.end()));
            //投递应答事件
            reply_push(response, receiver);
        }
        //若为未知订阅事件标签
        else
        {
            logger.warn("Event_Broker::未知订阅事件协议标签");
            //下达失败应答（请求载荷无效）
            reply_push(reply_build(evt->identity, false, event_protocol::error_payload_invalid),
                receiver);
        }
    }

    //订阅者登记注册
    std::shared_ptr<Event> Event_Broker::attach
    (std::shared_ptr<Event> attach_info,
        std::function<void(std::shared_ptr<Event>)> receiver)
    {
        //构造回复事件
        shared_ptr<Event> response(new(nothrow)Event());
        //若回复事件构造失败
        if(!response)
        {
            logger.warn("Event_Broker::无法分配内存构造有效回复事件");
            logger.warn("Event_Broker::接入已终止");
            return response;
        }

        //简化表示路径
        auto& config = response->config;
        //标记接入失败
        config[event_protocol::field_subscribed] = false;
        //标记处理失败
        config[event_protocol::field_success] = false;
        //回传中转站身份密钥，供订阅者定向订阅管理事件
        config[event_protocol::field_broker_key] = broker_user_key;

        //若事件接收器不存在
        if (!receiver)
        {
            logger.warn("Event_Broker::未包含有效事件接收器");
            logger.info("接入失败");
            //记录接入失败原因
            config[event_protocol::field_error] = event_protocol::error_no_receiver;
        }
        else
        {
            //解析身份密钥
            std::pair<std::optional<uint64_t>, std::optional<uint64_t>> keys = 
                identity_key_parse(attach_info);
            //校验身份密钥
            std::shared_ptr<Event> check_results = identity_key_check(keys.first, keys.second);
            //若身份密钥有效
            if (check_results->config[event_protocol::field_key_valid])
            {
                //简化表示路径
                auto& user_key = keys.first.value();
                auto& terminal_key = keys.second.value();
                //若为新增订阅者或密钥检验通过
                if (!check_results->config[event_protocol::field_subscribed] ||
                     check_results->config[event_protocol::field_key_matched])
                {
                    //若为新增订阅者
                    if (!check_results->config[event_protocol::field_subscribed])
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
                            config[event_protocol::field_error] =
                                event_protocol::error_key_pool_exhausted;
                            return response;
                        }
                        //记录新身份密钥
                        user_key = new_user_key.value();
                        //分配新身份密钥并注册该订阅者
                        subscriber_data.emplace(user_key, Subscriber_Data{});
                        //保存终端身份密钥
                        subscriber_data[user_key].terminal_key = terminal_key;
                    }
                    //初始化/覆盖事件接收器
                    subscriber_data[user_key].receiver = receiver;
                    //记录接入成功信息
                    config[event_protocol::field_subscribed] = true;
                    //记录处理成功
                    config[event_protocol::field_success] = true;
                    //记录新用户身份密钥
                    config[event_protocol::field_user_key] = user_key;
                }
                else
                {
                    logger.warn("Event_Broker::终端身份密钥匹配失败");
                    logger.warn("Event_Broker::接入失败");
                    //记录接入失败原因
                    config[event_protocol::field_error] = event_protocol::error_key_mismatch;
                }
            }
            else
            {
                logger.warn("Event_Broker::接入信息载荷无效");
                logger.warn("Event_Broker::接入失败");
                //记录接入失败原因
                config[event_protocol::field_error] = event_protocol::error_payload_invalid;
            }
        }

        //返回接入信息
        return response;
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
        //若为订阅者分支
        else if (evt->identity.category == event_protocol::subscriber)
            subscriber_branch_process(evt);
        //若为订阅事件分支
        else if (evt->identity.category == event_protocol::subscribed_events)
            events_branch_process(evt);
    }

}


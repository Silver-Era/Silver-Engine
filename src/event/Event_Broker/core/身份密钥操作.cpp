#include "../局部命名空间使用.h"
//获取事件协议
#include "../../Common/事件协议.h"
//获取日志系统
#include "src/log/日志系统运行包.h"

//引擎命名空间
namespace SilverEngine
{
    //身份密钥解析
    pair<optional<uint64_t>, optional<uint64_t>> Event_Broker::identity_key_parse(shared_ptr<Event> evt)
    {
        //构造身份密钥对
        pair<optional<uint64_t>, optional<uint64_t>> keys{};
        //若事件为空
        if (empty_event_warn(evt))
        {
            //返回无效密钥
            return keys;
        }
        else
        {
            //简化表示路径
            auto& config = evt->config;
            //若目标用户/终端身份密钥字段无效
            if (!detail::field_check<uint64_t>(config, evt_protocol::F_user_key) ||
                !detail::field_check<uint64_t>(config, evt_protocol::F_terminal_key))
            {
                logger.warn("Event_Broker::目标用户身份/终端密钥字段无效");
                logger.warn("Event_Broker::解析失败");
                return keys;
            }
            else
            {
                //解析身份密钥
                keys.first = config[evt_protocol::F_user_key];
                keys.second = config[evt_protocol::F_terminal_key];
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
            config[evt_protocol::F_key_valid] = false;
            //标记订阅者不存在
            config[evt_protocol::F_subscribed] = false;
            //标记密钥不匹配
            config[evt_protocol::F_key_matched] = false;
        }
        else
        {
            //标记密钥有效
            config[evt_protocol::F_key_valid] = true;
            //查找目标订阅者
            auto it = subscriber_data.find(user_key.value());
            //若目标订阅者不存在
            if (it == subscriber_data.end())
            {
                logger.warn("Event_Broker::目标订阅者不存在");
                logger.warn("Event_Broker::校验未通过");
                //标记订阅者不存在
                config[evt_protocol::F_subscribed] = false;
            }
            //若目标订阅者存在
            else
            {
                //标记订阅者存在
                config[evt_protocol::F_subscribed] = true;
                //若终端密钥匹配
                if (it->second.terminal_key == terminal_key)
                    //标记校验通过
                    config[evt_protocol::F_key_matched] = true;
                else
                {
                    logger.warn("Event_Broker::终端身份密钥匹配失败");
                    logger.warn("Event_Broker::校验未通过");
                    //标记校验失败
                    config[evt_protocol::F_key_matched] = false;
                }
            }
        }

        //返回校验结果
        return check_result;
    }

    //身份密钥变更
    optional<uint64_t> Event_Broker::identity_key_change(uint64_t abandoned_key)
    {
        //禁用旧用户身份密钥
        user_key_pool.ban(abandoned_key);
        //分配新用户身份密钥
        optional<uint64_t> new_user_key = user_key_pool.get();
        //若身份密钥池已耗尽
        if (!new_user_key.has_value())
        {
            logger.error("Event_Broker::身份密钥池已耗尽");
            logger.error("Event_Broker::身份密钥更换失败");
            return nullopt;
        }
        else
            return new_user_key;
    }

    //身份密钥变更写入
    void Event_Broker::identity_key_write(shared_ptr<Event> evt,
        pair<optional<uint64_t>, optional<uint64_t>> keys)
    {
        //记录新用户身份密钥
        evt->config[evt_protocol::F_user_key] = keys.first.value();
        //记录废弃用户身份密钥
        evt->config[evt_protocol::F_abandoned_key] = keys.second.value();
    }

}


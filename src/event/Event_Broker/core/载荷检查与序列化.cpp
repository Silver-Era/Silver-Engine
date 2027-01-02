#include "../局部命名空间使用.h"
//获取事件协议
#include "../../Common/事件协议.h"
//获取日志系统
#include "src/log/日志系统运行包.h"

//引擎命名空间
namespace SilverEngine
{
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
            logger.warn("Event_Broker::事件标识无订阅者注册\n事件响应失败");
            valid = false;
        }
        //若事件标签为已占用字段
        if (evt->identity.tag == evt_protocol::all)
        {
            logger.warn("Event_Broker::All标签已占用\n事件响应失败");
            valid = false;
        }

        return valid;
    }

    //订阅事件清单序列化
    json Event_Broker::subscribed_evts_build
    (const vector<Event_Identity>& subscribed_evts) const
    {
        //构造事件清单数组
        json event_list = json::array();
        //逐条写入事件标识
        for (const auto& identity : subscribed_evts)
        {
            //构造单条事件标识对象
            json entry = json::object();
            //记录事件类别
            entry[evt_protocol::F_category] = identity.category;
            //记录事件标签
            entry[evt_protocol::F_tag] = identity.tag;
            //追加到事件清单
            event_list.push_back(entry);
        }

        //返回事件清单
        return event_list;
    }

}


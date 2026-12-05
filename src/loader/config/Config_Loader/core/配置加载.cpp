#include "../局部命名空间使用.h"
#include "src/log/日志系统运行包.h"

//引擎命名空间
namespace SilverEngine
{
    //接收者存在性检查（向中转站询问目标对象是否接入）
    bool Config_Loader::receiver_check(const std::string& object)
    {
        //构造查看事件（目标对象名经载荷传递，事件目标留空以命中中转站自身处理契约）
        auto evt = event_terminal.build("", "", event_protocol::subscriber, event_protocol::check);
        //若事件构造失败
        if (evt == nullptr)
            return false;
        //写入待查询对象名
        evt->config[event_protocol::field_object] = object;
        //发送查看事件（中转站同步处理并就地写入答复字段）
        if (!event_terminal.send(evt, acl_key))
            return false;

        //若答复字段无效或目标尚未接入
        if (!detail::field_check<bool>(evt->config, event_protocol::field_subscribed) ||
            !evt->config[event_protocol::field_subscribed].get<bool>())
            return false;
        //若目标对象存在
        else
            return true;
    }

    //对象配置投递（读配置 → 按条目事件名投递 → 写条目标记）
    bool Config_Loader::object_config_deliver(const std::string& object, const std::string& config_path,
        uint64_t mark, json& entry)
    {
        //格式化为绝对文件路径
        path absolute_config_path = base_dir_get() / detail::string_to_path(config_path);
        //配置数据记录
        json config_data;
        //读取配置文件
        file_read(absolute_config_path, config_data);

        //若配置数据读取失败
        if (config_data.is_null())
        {
            logger.error("Config_Loader::配置读取失败");
            logger.error("失败路径:{}", detail::path_to_string(absolute_config_path));
            return false;
        }

        //剔除可能存在的脏标记字段（脏标记不参与投递）
        if (config_data.is_object())
            config_data.erase(config_event::field_dirty_mark);

        //取条目事件类别（缺省回落 Config）
        const string event_category = detail::field_check<string>(entry, config_event::field_event_category)
            ? entry[config_event::field_event_category].get<string>() : event_protocol::config;
        //取条目事件标签（缺省回落 Load）
        const string event_tag = detail::field_check<string>(entry, config_event::field_event_tag)
            ? entry[config_event::field_event_tag].get<string>() : event_protocol::load;
        //若条目事件标识命中配置加载器预定义事件
        if (event_identifier_reserved(event_category, event_tag))
        {
            logger.error("Config_Loader::条目事件标识命中预定义事件，配置投递中止");
            return false;
        }
        //构造配置事件
        auto evt = event_terminal.build("Config_Loader", object, event_category, event_tag);
        //若配置事件构造失败
        if (evt == nullptr)
        {
            logger.error("Config_Loader::配置事件构造失败");
            return false;
        }

        //填充配置数据
        evt->config = config_data;
        //发送配置事件
        if (event_terminal->check(Port_ID::Evt_Sender))
            event_terminal.send(evt, acl_key);
        else if (event_terminal->check(Port_ID::Evts_Sender))
            event_terminal.send(vector<shared_ptr<Event>>{evt}, acl_key);
        else
        {
            logger.error("Config_Loader::配置事件发送失败");
            logger.error("配置工作无法完成");
            return false;
        }

        //投递成功后写入条目标记（只有真正阅读配置并发送配置才写脏标记）
        entry[config_event::field_dirty_mark] = mark;
        //报告事件信息
        logger.info("Config_Loader::已发送配置事件: {}", object);
        //返回投递成功
        return true;
    }

    //单份配置文件处理
    bool Config_Loader::config_file_process(const string& config_path, json& entry,
        const string& object)
    {
        //计算该「对象×文件」本轮标记
        const uint64_t want_mark = mark_make(object, config_path);
        //脏标记命中表示本轮已加载过该对象该文件
        const bool marked = detail::field_check<uint64_t>(entry, config_event::field_dirty_mark) &&
            entry[config_event::field_dirty_mark].get<uint64_t>() == want_mark;

        //若本轮已加载过
        if (marked)
        {
            //若为事件明确指定则发出警告日志
            if (!object.empty())
                logger.warn("Config_Loader::事件指定但无需重新加载的文件，已跳过: {}", config_path);
            return false;
        }

        //若配置投递成功
        if (!object_config_deliver(object, config_path, want_mark, entry))
            return false;
        //若配置投递失败
        else
            return true;
    }

    //配置路由加载（事件指定配置目录）
    void Config_Loader::route_load(const Config_Content& content,bool delivery,
        const std::string& object)
    {
        //扫描目录记录
        vector<string> route_files{};
        //扫描路由文件（绝对路径）
        content_scan(detail::path_to_string(content.route), route_files);

        //若未扫描到可用路由文件
        if (route_files.empty())
        {
            logger.error("Config_Loader::未检测到任何路由文件");
            return;
        }

        //逐份处理路由文件
        for (const auto& route_file : route_files)
        {
            //路由文件读取路径转换
            const path file_path = detail::string_to_path(route_file);
            //顶层脏标记与路由条目
            json mark = json();
            json entries = json();
            //读取路由文件（查阅路由文件头）
            route_file_read(file_path, mark, entries);

            //若路由条目格式非法
            if (!entries.is_array())
            {
                logger.error("Config_Loader::当前路由文件内容格式非法");
                continue;
            }
            //计算该路由文件本轮标记
            const uint64_t want_mark = mark_make(detail::path_to_string(file_path));
            //若路由文件头命中则无需重新加载
            if (mark.is_number_unsigned() && mark.get<uint64_t>() == want_mark)
            {
                logger.warn("Config_Loader::事件指定但无需重新加载的路由文件，已跳过: {}",
                    detail::path_to_string(file_path));
                continue;
            }

            //重新解析该路由文件并更新对象配置文件路径缓存
            route_file_process(content, file_path, object, {}, delivery);
        }
    }

    //配置加载(事件指定配置文件)
    void Config_Loader::config_load(const std::string object, const json& request)
    {
        //查找目标对象的配置文件缓存
        auto file_caches = config_files.find(object);
        //若目标对象尚无配置记录
        if (file_caches == config_files.end())
        {
            logger.error("Config_Loader::目标对象尚无配置记录: {}", object);
            return;
        }

        //若事件指定加载文件清单(存在容器非空检查)
        if (detail::field_check<vector<string>>(request, config_event::field_files))
        {
            //逐个收集有效文件路径
            for (const auto& file : request[config_event::field_files])
            {
                //若文件非空
                if (!file.empty())
                {
                    //查找目标文件是否缓存
                    auto file_cache = file_caches->second.find(file);
                    //若目标文件已缓存
                    if (file_cache != file_caches->second.end())
                        config_file_process(file, file_cache->second, object);
                    //若目标文件未缓存
                    else
                        logger.warn("Config_Loader::目标配置文件未缓存\n请更新配置路由索引再次尝试");
                }
            }
        }
        //若指定加载文件集为空
        else
        {
            //全量加载缓存配置数据
            for (auto& file : file_caches->second)
                config_file_process(file.first, file.second, object);
        }

    }
}

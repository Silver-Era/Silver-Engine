#pragma once
//预编译头
#include "Engine/EngineFoundation/common/前置头文件包含.h"
//获取字符串视图
#include <string_view>
//获取预定义事件类型
#include "../Event/事件.h"
//获取日志系统
#include "Engine/EngineFoundation/src/log/日志系统运行包.h"

//终端端口定义
namespace SilverEngine
{
    //终端端口列表
    enum class Port_ID
    {
        None,
        Broker_Attacher,
        Evt_Sender,
        Evts_Sender,
        Evt_Receiver,
        Evts_Receiver
    };

}

//终端端口format特化
namespace std
{
    //终端端口编号格式化特化
    template<>
    struct formatter<SilverEngine::Port_ID>
    {
        //忽略格式说明符，不做特殊解析
        constexpr auto parse(format_parse_context& ctx)
        {
            return ctx.begin();
        }
        //输出端口名称
        auto format(const SilverEngine::Port_ID& ID, format_context& ctx) const
        {
            //端口名称表（顺序与枚举值一致）
            static constexpr std::string_view names[] =
            {
                "None", "Broker_Attacher", "Evt_Sender",
                "Evts_Sender", "Evt_Receiver", "Evts_Receiver"
            };
            //获取端口编号
            const size_t index = static_cast<size_t>(ID);
            //编号越界时回退为数值输出
            if (index >= std::size(names))
                return std::format_to(ctx.out(), "Port_ID({})", index);
            //输出端口名称
            return std::format_to(ctx.out(), "{}", names[index]);
        }
    };
}

namespace SilverEngine
{
	//事件终端前置声明
	class Event_Terminal;

	//终端接口
	class Terminal_Port
	{
	private:
		//事件入口类型别名 —— 单事件重载
		using Event_Handler = std::function<void(std::shared_ptr<Event>)>;
		//事件入口类型别名 —— 多事件重载
		using Events_Handler = std::function<void(std::vector<std::shared_ptr<Event>>)>;
		//接口入口类型别名
		using Broker_Attacher = std::function<std::shared_ptr<Event>(std::shared_ptr<Event> attach_info,
            std::function<void(std::shared_ptr<Event>)> receiver)>;

        //权限密钥
        std::optional<uint64_t> acl_key = std::nullopt;

		//接口注册表
		std::vector<Port_ID> binding_table{};

		//中转站接入入口
		std::unique_ptr<Broker_Attacher> broker_attacher;

		//事件发送入口 —— 单事件重载
		std::unique_ptr<Event_Handler> evt_sender;
		//事件发送入口 —— 多事件重载
		std::unique_ptr<Events_Handler> evts_sender;

		//事件接收入口 —— 单事件重载
		std::unique_ptr<Event_Handler> evt_receiver;
		//事件接收入口 —— 多事件重载
		std::unique_ptr<Events_Handler> evts_receiver;

        //权限密钥校验
        bool acl_key_check(const std::optional<uint64_t>& acl_key) const
        {
            //若当前尚未生成密钥
            if (!this->acl_key.has_value())
            {
                logger.error("Event_Terminal::密钥未生成");
                logger.error("Event_Terminal::功能已锁定");
                return false;
            }
            //若未携带权限密钥
            if (!acl_key.has_value())
            {
                logger.error("Event_Terminal::未携带权限密钥");
                logger.error("Event_Terminal::功能已锁定");
                return false;
            }
            //若权限密钥不匹配
            if (this->acl_key.value() != acl_key.value())
            {
                logger.error("Event_Terminal::密钥不匹配");
                logger.error("Event_Terminal::功能已锁定");
                return false;
            }

            return true;
        }
		//函数包装器内存分配
		template <typename Ret,typename... Args>
		bool memory_malloc(std::unique_ptr<std::function<Ret(Args ...)>>& target) const
        {
            //为目标对象分配内存
            target.reset(new(std::nothrow) std::function<Ret(Args ...)>);
            //返回内存分配结果
            return static_cast<bool>(target);
        }
		//函数接口注册
		template <typename Ret,typename... Args>
		bool function_register(Port_ID ID,std::unique_ptr<std::function<Ret(Args ...)>>& target,
			std::function<Ret(Args ...)> function)
        {
            //若内存分配成功
            if (memory_malloc(target))
            {
                //注册函数接口
                *(target) = function;
                //记录当前端口已绑定
                binding_table.push_back(ID);
                //返回注册成功
                return true;
            }
            //若内存分配失败
            else
                //返回注册失败
                return false;
        }
	public:
		//事件终端友元
		friend class Event_Terminal;

        //终端端口绑定
        template <typename T>
        Terminal_Port& bind(const Port_ID& ID, T callback,std::optional<uint64_t> acl_key = std::nullopt)
        {
            //若回调可绑定中转站接入端口
            if constexpr (std::is_invocable_v<T, std::shared_ptr<Event>, Event_Handler>)
            {
                //若回调返回类型为事件指针
                if constexpr (std::is_convertible_v<std::invoke_result_t<T, std::shared_ptr<Event>,
                    Event_Handler>, std::shared_ptr<Event>>)
                {
                    //若接口ID不匹配
                    if (ID != Port_ID::Broker_Attacher)
                    {
                        //记录ID匹配失败日志
                        logger.error("Event_Terminal::ID匹配失败");
                        logger.error("Event_Terminal::已驳回中转站接入端口绑定请求");
                    }
                    //若接口已注册且密钥匹配失败
                    else if (broker_attacher && !acl_key_check(acl_key))
                    {
                        //记录接口注册失败日志
                        logger.error("Event_Terminal::二次绑定但密钥尚未生成/匹配失败");
                        logger.error("Event_Terminal::已驳回中转站接入端口绑定请求");
                        //驳回本次绑定
                        return *this;
                    }
                    //绑定中转站接入端口
                    function_register(Port_ID::Broker_Attacher, broker_attacher, Broker_Attacher(callback));
                }
                //若回调返回类型不是事件指针
                else
                    logger.error("Terminal_Port::中转站接入端口回调必须返回std::shared_ptr<Event>");
            }
            //若回调可绑定单事件重载端口
            else if constexpr (std::is_invocable_v<T, std::shared_ptr<Event>>)
            {
                //若接口ID为单事件发送端口
                if (ID == Port_ID::Evt_Sender)
                {
                    //若接口已注册且密钥匹配失败
                    if (evt_sender && !acl_key_check(acl_key))
                    {
                        //记录接口注册失败日志
                        logger.error("Event_Terminal::二次绑定但密钥尚未生成/匹配失败");
                        logger.error("Event_Terminal::已驳回中转站单事件发送端口绑定请求");
                    }
                    else
                        //绑定单事件发送端口
                        function_register(Port_ID::Evt_Sender, evt_sender, Event_Handler(callback));
                }
                //若接口ID为单事件接收端口
                else if (ID == Port_ID::Evt_Receiver)
                {
                    //若密钥匹配失败
                    if (!acl_key_check(acl_key))
                    {
                        //记录接口注册失败日志
                        logger.error("Event_Terminal::密钥匹配失败");
                        logger.error("Event_Terminal::已驳回中转站单事件接收端口绑定请求");
                    }
                    else
                        //绑定单事件接收端口
                        function_register(Port_ID::Evt_Receiver, evt_receiver, Event_Handler(callback));
                }
                //若接口ID不属于单事件发送/接收端口
                else
                    //记录ID匹配失败日志
                    logger.error("Event_Terminal::ID匹配失败\n已驳回单事件发送/接收端口绑定请求");
            }
            //若回调可绑定多事件重载端口
            else if constexpr (std::is_invocable_v<T, std::vector<std::shared_ptr<Event>>>)
            {
               //若接口ID为多事件发送端口
                if (ID == Port_ID::Evts_Sender)
                {
                    //若接口已注册且密钥匹配失败
                    if (evts_sender && !acl_key_check(acl_key))
                    {
                        //记录接口注册失败日志
                        logger.error("Event_Terminal::二次绑定但密钥尚未生成/匹配失败");
                        logger.error("Event_Terminal::已驳回中转站多事件发送端口绑定请求");
                    }
                    else
                        //绑定多事件发送端口
                        function_register(Port_ID::Evts_Sender, evts_sender, Events_Handler(callback));
                }
                //若接口ID为多事件接收端口
                else if (ID == Port_ID::Evts_Receiver)
                {
                    //若接口已注册且密钥匹配失败
                    if (!acl_key_check(acl_key))
                    {
                        //记录接口注册失败日志
                        logger.error("Event_Terminal::密钥匹配失败");
                        logger.error("Event_Terminal::已驳回中转站多事件接收端口绑定请求");
                    }
                    else
                        //绑定多事件接收端口
                        function_register(Port_ID::Evts_Receiver, evts_receiver, Events_Handler(callback));
                }
                //若接口ID不属于多事件发送/接收端口
                else
                    //记录ID匹配失败日志
                    logger.error("Event_Terminal::ID匹配失败\n已驳回多事件发送/接收端口绑定请求");
                
            }
            //若传入回调类型不受支持
            else
                //编译期断言拦截不支持的callback类型
                static_assert(!sizeof(T), "Terminal_Port::bind: 不支持的callback类型");

            //统一返回
            return *this;
        }
        //接口注入验证
		bool check(const Port_ID& ID) const
        {
            //匹配已接入接口ID集合
            for (auto& inerface_ID : binding_table)
            {
                //若目标接口ID已注册
                if (inerface_ID == ID)
                    return true;
            }

            return false;
        }
		//已注册接口返回
		std::vector<Port_ID> state(void) const
        {
            //已注册接口存储缓冲
            std::vector<Port_ID> buffer{};
            //匹配已接入接口ID集合
            for (auto& inerface_ID : binding_table)
                buffer.push_back(inerface_ID);
            //返回注册情况
            return buffer;
        }
	};
}
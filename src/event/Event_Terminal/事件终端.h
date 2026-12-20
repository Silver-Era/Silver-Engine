#pragma once
//预编译头
#include "Engine/EngineFoundation/common/前置头文件包含.h"
//获取预定义事件类型
#include "../Event/事件.h"
//获取终端接口
#include "终端端口.h"
//获取数值池
#include "Engine/EngineFoundation/src/detail/class/Number_Pool/数值池.h"

//游戏引擎命名空间
namespace SilverEngine
{
	//事件终端
	class Event_Terminal
	{
	private:
		//用户身份密钥
		std::optional<uint64_t> user_key = std::nullopt;
		//中转站身份密钥
		std::optional<uint64_t> broker_key = std::nullopt;
		//终端身份密钥
		std::optional<uint64_t> terminal_key = std::nullopt;
		//密钥池
		Number_Pool<uint64_t> key_pool{};
		//中转站接入标记
		bool is_attached = false;

		//事件集合
		std::vector<std::shared_ptr<Event>> event_set{};
		//终端接口
		Terminal_Port terminal_port;

		//空事件警告
		bool empty_event_warn(std::shared_ptr<Event> evt) const ;

	public:
		//构造函数
		Event_Terminal();
		//析构函数
		~Event_Terminal() = default;
		//默认移动构造函数
		Event_Terminal(Event_Terminal&&) = default;
		//默认移动复制函数
		Event_Terminal& operator=(Event_Terminal&&) = default;

		//终端接口快捷通道
		Terminal_Port* operator->(void)
		{
			return &terminal_port;
		}

		//权限密钥生成
		std::optional<uint64_t> key(std::optional<uint64_t> primary_key = std::nullopt);
		//用户身份密钥生成
		std::optional<uint64_t> identity(const uint64_t& acl_key);
		//中转站身份密钥查询
		std::optional<uint64_t> broker(void) const;

		//事件构造
		std::shared_ptr<Event> build(void) const;
		//事件构造 —— 事件表示构造
		std::shared_ptr<Event> build(const Event_Identity& identity) const;
		//事件构造 —— 对象表示构造
		std::shared_ptr<Event> build(const Event_Path& path,
			const Event_Identity& identity) const;

		//中转站接入
		std::optional<uint64_t> attach(const uint64_t& acl_key);

		//事件发送 —— 单事件重载
		bool send(std::shared_ptr<Event> evt, const uint64_t& acl_key, bool upload_user_key = true) const;
		//事件发送 —— 多事件重载
		bool send(std::vector<std::shared_ptr<Event>> events,const uint64_t& acl_key, bool upload_user_key = true) const;
		//事件接收 —— 单事件重载
		void receive(std::shared_ptr<Event> evt);
		//事件接收 —— 多事件重载
		void receive(std::vector<std::shared_ptr<Event>> events);
		//订阅清单查询
		const std::vector<Event_Identity> subscriber_events_check(const uint64_t& acl_key) const;
		//事件查阅
		const std::vector<std::shared_ptr<Event>>* query(const uint64_t& acl_key) const;
		//事件清空
		bool clear(const uint64_t& acl_key);

	};
}
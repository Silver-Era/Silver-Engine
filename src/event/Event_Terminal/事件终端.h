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
		//终端身份密钥
		std::optional<uint64_t> terminal_key = std::nullopt;
		//中转站身份密钥
		std::optional<uint64_t> broker_key = std::nullopt;

		//密钥池
		Number_Pool<uint64_t> key_pool{};
		//中转站接入标记
		bool is_attached = false;

		//事件集合
		std::vector<std::shared_ptr<Event>> event_set{};
		//终端接口
		Terminal_Port terminal_port;
		//待应答接收器（一次性，仅承接中转站管理协议应答）
		mutable std::function<void(std::shared_ptr<Event>)> pending_reply = nullptr;

		//空事件警告
		bool empty_event_warn(std::shared_ptr<Event> evt) const ;
		//中转站协议应答拦截（待应答接收器存在时消费一次）
		bool reply_take(const std::shared_ptr<Event> evt);
		//中转站协议请求（注入身份密钥、定向中转站、等待一次性应答）
		bool broker_request(const uint64_t& acl_key, 
			std::shared_ptr<Event> appliance, std::shared_ptr<Event>& reply) const;
		//订阅事件变更（订阅登记/订阅注销共用）
		bool subscriber_evts_change(const uint64_t& acl_key, const char* tag,
			const std::vector<Event_Identity>& identities);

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
		//含参事件构造 —— 以事件标识构造
		std::shared_ptr<Event> build(const Event_Identity& identity)const;
		//含参事件构造 —— 以事件路径构造
		std::shared_ptr<Event> build(const Event_Path& path)const;
		//含参事件构造 —— 以事件载荷构造
		std::shared_ptr<Event> build(const nlohmann::json& config)const;
		//含参事件构造 —— 路径标识混合构造
		std::shared_ptr<Event> build(const Event_Path& path, const Event_Identity& identity)const;
		//含参事件构造 —— 路径载荷混合构造
		std::shared_ptr<Event> build(const Event_Path& path, const nlohmann::json& config)const;
		//含参事件构造 —— 标识载荷混合构造
		std::shared_ptr<Event> build(const Event_Identity& identity, const nlohmann::json& config)const;
		//含参事件构造 —— 全量构造
		std::shared_ptr<Event> build(const Event_Path& path, const Event_Identity& identity,
			const nlohmann::json& config)const;

		//中转站接入
		std::optional<uint64_t> attach(const uint64_t& acl_key);
		//中转站退出
		bool detach(const uint64_t& acl_key);

		//事件发送 —— 单事件重载
		bool send(std::shared_ptr<Event> evt, const uint64_t& acl_key) const;
		//事件发送 —— 多事件重载
		bool send(std::vector<std::shared_ptr<Event>> evts,const uint64_t& acl_key) const;
		//事件接收 —— 单事件重载
		void receive(std::shared_ptr<Event> evt);
		//事件接收 —— 多事件重载
		void receive(std::vector<std::shared_ptr<Event>> evts);

		//订阅事件登记
		bool subscriber_evts_add(const uint64_t& acl_key,
			const std::vector<Event_Identity>& identities);
		//订阅事件注销
		bool subscriber_evts_remove(const uint64_t& acl_key,
			const std::vector<Event_Identity>& identities);
		//订阅清单查询
		std::optional<std::vector<Event_Identity>> subscriber_evts_check(const uint64_t& acl_key) const;

		//事件查阅
		const std::vector<std::shared_ptr<Event>>* query(const uint64_t& acl_key) const;
		//事件清空
		bool clear(const uint64_t& acl_key);

	};
}
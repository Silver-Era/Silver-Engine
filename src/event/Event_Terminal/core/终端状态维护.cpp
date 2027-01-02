#include "../局部命名空间使用.h"
//获取事件协议
#include "../../Common/事件协议.h"
//获取日志系统
#include "src/log/日志系统运行包.h"
//获取数据校验工具
#include "src/detail/methods/package/数据校验工具.h"

namespace SilverEngine
{
	//构造函数
	Event_Terminal::Event_Terminal()
	{
		//启用随机数生成模式
		key_pool.set(Num_Allocate_Order::Random);
		//生成初始用户身份密钥（接入中转站时由中转站重新分配）
		user_key = key_pool.get();
		//生成终端身份密钥
		terminal_key = key_pool.get();
	}

	//权限密钥生成
	optional<uint64_t> Event_Terminal::key(std::optional<uint64_t> primary_key)
	{
		//若权限密钥匹配成功
		if (primary_key == terminal_port.acl_key)
		{
			//若已存在旧权限密钥
			if (terminal_port.acl_key.has_value())
				//禁用旧权限密钥
				key_pool.ban(terminal_port.acl_key.value());
			//生成新权限密钥并返回
			return terminal_port.acl_key = key_pool.get();
		}
		//若权限密钥匹配失败则返回无效值
		else
			return nullopt;
	}

}

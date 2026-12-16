#pragma once
//预编译头
#include "Engine/EngineSystem/common/前置头文件包含.h"
//获取路径规范化工具
#include "Engine/EngineFoundation/src/detail/methods/文件路径规范化.h"

/*
资产库内部辅助设施（模块私有）
路径键口径：统一 '/' 分隔符、去除尾部 '/'；Windows 下大小写不敏感，键再做 ASCII 小写。
*/
namespace SilverEngine
{
	//模块私有实现
	namespace detail
	{
		//相对路径键（用于路径索引与比较）
		inline std::string asset_path_key(const std::string& relative_path)
		{
			//基础规范化（分隔符统一、剥离前导）
			std::string key = path_key_normalize(relative_path, "");
			//去除尾部 '/'
			if (!key.empty() && key.back() == '/')
				key.pop_back();
			//ASCII 大写转小写
			for (char& ch : key)
			{
				if (ch >= 'A' && ch <= 'Z')
					ch = static_cast<char>(ch - 'A' + 'a');
			}
			return key;
		}

		//相对路径文本（正斜杠、无前导 './'）
		inline std::string asset_relative_text(const std::filesystem::path& root,
			const std::filesystem::path& file)
		{
			//取相对根目录的路径
			const std::filesystem::path relative = file.lexically_relative(root);
			//转 UTF-8 文本
			std::string text = path_to_string(relative);
			//统一分隔符
			for (char& ch : text)
			{
				if (ch == '\\')
					ch = '/';
			}
			return text;
		}
	}
}

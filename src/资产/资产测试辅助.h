#pragma once
#include <gtest/gtest.h>

//获取资产库与导入管线
#include "Engine/EngineSystem/src/asset/资产库.h"
#include "Engine/EngineSystem/src/asset/导入管线.h"

//资产测试公共辅助
namespace asset_test
{
	//临时目录宽路径（相对可执行文件目录）
	inline std::filesystem::path root_wide(const std::string& name)
	{
		const std::string text = "out/资产测试/" + name;
		std::u8string u8(reinterpret_cast<const char8_t*>(text.data()), text.size());
		return std::filesystem::path(u8);
	}

	//临时文件 UTF-8 窄路径
	inline std::string root_text(const std::string& name)
	{
		return std::string("out/资产测试/") + name;
	}

	//写 UTF-8 文本文件（目录自动创建）
	inline void write_text(const std::string& name, const std::string& text)
	{
		std::error_code code;
		std::filesystem::create_directories(root_wide(name).parent_path(), code);
		std::ofstream file(root_wide(name), std::ios::binary | std::ios::trunc);
		file << text;
	}

	//写二进制文件
	inline void write_bytes(const std::string& name, const std::vector<uint8_t>& bytes)
	{
		std::error_code code;
		std::filesystem::create_directories(root_wide(name).parent_path(), code);
		std::ofstream file(root_wide(name), std::ios::binary | std::ios::trunc);
		file.write(reinterpret_cast<const char*>(bytes.data()),
			static_cast<std::streamsize>(bytes.size()));
	}

	//清空测试目录
	inline void clean(const std::string& name)
	{
		std::error_code code;
		std::filesystem::remove_all(root_wide(name), code);
	}

	//写标准 meta（root 为测试根目录名，source 为相对该根的路径）
	inline void write_meta(const std::string& root_name, const std::string& source_name,
		const std::string& id_text, const char* type, const std::string& dependencies_json = "[]")
	{
		const std::string meta =
			"{\"id\":\"" + id_text + "\",\"type\":\"" + type + "\",\"source\":\"" +
			source_name + "\",\"dependencies\":" + dependencies_json + "}";
		write_text(root_name + "/" + source_name + ".meta", meta);
	}

	//构造 24 位 BMP（纯红；2×2）
	inline std::vector<uint8_t> bmp_2x2(void)
	{
		//行字节数（4 字节对齐）
		const uint32_t row_bytes = 8;
		//文件总长
		const uint32_t file_size = 54 + row_bytes * 2;
		std::vector<uint8_t> bytes(file_size, 0);
		//文件头
		bytes[0] = 'B';
		bytes[1] = 'M';
		bytes[2] = static_cast<uint8_t>(file_size & 0xFF);
		bytes[3] = static_cast<uint8_t>((file_size >> 8) & 0xFF);
		bytes[10] = 54;
		//信息头
		bytes[14] = 40;
		bytes[18] = 2;
		bytes[22] = 2;
		bytes[26] = 1;
		bytes[28] = 24;
		bytes[34] = static_cast<uint8_t>(row_bytes * 2);
		//像素（纯红 BGR）
		for (uint32_t row = 0; row < 2; ++row)
		{
			for (uint32_t column = 0; column < 2; ++column)
			{
				const size_t offset = 54 + row * row_bytes + column * 3;
				bytes[offset + 2] = 255;
			}
		}
		return bytes;
	}
}

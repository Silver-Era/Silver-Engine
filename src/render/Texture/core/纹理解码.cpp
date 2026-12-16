#include "../局部命名空间使用.h"
//获取结果检查出口（含日志系统）
#include "src/render/Renderer/core/结果检查.h"
//获取 Foundation 图像加载器（图像探测 / 解码 / 哈希）
#include "Engine/EngineFoundation/src/loader/assets/Texture_Loader/图像加载器.h"

namespace SilverEngine
{
	/*
	从文件创建纹理
	流程：由 Foundation 图像加载器解码为 RGBA8 → 走既有内存像素路径创建纹理。
	任何一步失败都不留下半初始化记录（句柄保持 0）。
	尺寸上限传 0（不限制），保持本入口此前对任意尺寸图像的行为。
	*/
	bool Texture_Context::texture_create_from_file(uint64_t& handle_out, const std::string& path)
	{
		//默认无有效句柄
		handle_out = 0;
		//前置：模块必须已构建
		if (!valid())
		{
			logger.error("纹理:: 从文件创建纹理时模块尚未构建");
			return false;
		}

		//图像解码（RGBA8 紧排 ＋ 尺寸与源通道信息）
		vector<uint8_t> pixels;
		Texture_Image_Info info;
		std::string error;
		if (!texture_image_load(path, pixels, info, &error, 0))
		{
			logger.error("纹理:: 解码失败 {}（{}）", path, error);
			return false;
		}
		//解码尺寸非法（防御性校验；加载器成功时通常已保证为正）
		if (info.width == 0 || info.height == 0)
		{
			logger.error("纹理:: 解码尺寸非法（{} × {}）", info.width, info.height);
			return false;
		}

		//复用内存像素路径创建纹理（纹理创建会把像素拷入设备资源）
		const bool created = texture_create_from_memory(handle_out, pixels.data(),
			info.width, info.height);
		//若创建失败
		if (!created)
		{
			logger.error("纹理:: 解码成功但从像素创建纹理失败 {}", path);
			handle_out = 0;
			return false;
		}
		logger.info("纹理:: 已从文件创建纹理 {}（{} × {}，源通道数 {}）",
			path, info.width, info.height, info.channels);
		return true;
	}
}

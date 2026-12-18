#pragma once
//预编译头
#include "Engine/EngineFoundation/common/前置头文件包含.h"
//图像加载器公共类型
#include "../图像加载器.h"

/*
图像解码扩展（2026-12-18 新增）
在 stb_image 基础上增加 WebP / DDS（BCn）/ KTX2（未压缩 RGBA8 与 Basis ETC1S / UASTC）支持：
  1) ext_format_detect  —— 按魔数判定是否属于扩展格式（非扩展格式回落 stb_image）；
  2) ext_probe          —— 只解析文件头，输出尺寸 / 通道信息；
  3) ext_decode         —— 解码为 RGBA8 像素（失败清空输出并写原因）。
*/
namespace SilverEngine
{
    namespace image_detail
    {
        //是否属于扩展格式（WebP / DDS / KTX2）
        bool ext_format_detect(const uint8_t* bytes, size_t size);
        //扩展格式文件头探测
        bool ext_probe(const uint8_t* bytes, size_t size, Texture_Image_Info& out, std::string* error);
        //扩展格式解码为 RGBA8
        bool ext_decode(const uint8_t* bytes, size_t size, std::vector<uint8_t>& pixels_rgba8,
            Texture_Image_Info& out, std::string* error);
    }
}

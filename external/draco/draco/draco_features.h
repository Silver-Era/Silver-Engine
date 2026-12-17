// GENERATED FILE -- DO NOT EDIT
// Draco v1.5.7 特性头（固定配置：默认网格 / 点云编解码特性全开，转码器 / 插件关闭）
// 生成口径对应 Draco 默认 CMake 选项（DRACO_MESH_COMPRESSION / DRACO_POINT_CLOUD_COMPRESSION 等全 ON）。
#ifndef DRACO_FEATURES_H_
#define DRACO_FEATURES_H_

#define DRACO_POINT_CLOUD_COMPRESSION_SUPPORTED
#define DRACO_MESH_COMPRESSION_SUPPORTED
#define DRACO_NORMAL_ENCODING_SUPPORTED
#define DRACO_STANDARD_EDGEBREAKER_SUPPORTED
#define DRACO_PREDICTIVE_EDGEBREAKER_SUPPORTED
#define DRACO_BACKWARDS_COMPATIBILITY_SUPPORTED
#define DRACO_ATTRIBUTE_INDICES_DEDUPLICATION_SUPPORTED
#define DRACO_ATTRIBUTE_VALUES_DEDUPLICATION_SUPPORTED

// MSVC 常见转换告警屏蔽（与 Draco 默认生成口径一致）
#pragma warning(disable:4018)
#pragma warning(disable:4146)
#pragma warning(disable:4244)
#pragma warning(disable:4267)
#pragma warning(disable:4305)
#pragma warning(disable:4661)
#pragma warning(disable:4800)
#pragma warning(disable:4804)

#endif  // DRACO_FEATURES_H_

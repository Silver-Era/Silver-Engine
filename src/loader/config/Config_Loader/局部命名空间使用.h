#pragma once
#include "配置加载器.h"
#include "Common/配置事件.h"
#include "Engine/EngineFoundation/src/event/Common/事件协议.h"

// ---------- 容器 -----------
using std::vector;

// ---------- 输入输出与流 ----------
using std::ifstream;
using std::ofstream;

// ---------- 错误与异常 ----------
using std::error_code;
using std::exception;

// ---------- 函数对象与内存管理 ----------
using std::function;
using std::nothrow;      // 与 new 搭配，归于内存分配
using std::shared_ptr;

// ---------- 字符串与容器 ----------
using std::string;
using std::u8string;
using std::vector;
using std::optional;
using std::nullopt;

// ---------- 文件系统（C++20） ----------
using std::filesystem::exists;
using std::filesystem::is_regular_file;
using std::filesystem::path;
using std::filesystem::recursive_directory_iterator;

// ---------- nlohmann::json --------
using nlohmann::json;
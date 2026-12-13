#pragma once
#include "输入管理器.h"
#include "Engine/EngineFoundation/src/event/Common/事件协议.h"
#include "Engine/EngineFoundation/src/loader/config/Config_Loader/Common/配置事件.h"

// ---------- 基本类型别名 ----------
using std::string;
using std::optional;

// ---------- 容器 ----------
using std::vector;
using std::unordered_map;
using std::unordered_set;

// ---------- 智能指针与内存分配 ----------
using std::shared_ptr;
using std::nothrow;

// ---------- JSON ----------
using nlohmann::json;

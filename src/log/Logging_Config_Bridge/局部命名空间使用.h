#pragma once
#include "日志配置桥接.h"
#include "Common/日志事件.h"
#include "Engine/EngineFoundation/src/event/Common/事件协议.h"
#include "Engine/EngineFoundation/src/loader/config/Config_Loader/Common/配置事件.h"

// ---------- 容器 ----------
using std::string;
using std::vector;
using std::optional;
using std::nullopt;

// ---------- 函数对象与内存管理 ----------
using std::shared_ptr;

// ---------- nlohmann::json --------
using nlohmann::json;
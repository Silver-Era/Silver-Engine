//薄入口 —— TestRenderer.exe 的 main
//============================================================================
// 位置：Application/Test/tests/Renderer/entry/薄入口.cpp
// 职责：只跑渲染层用例，不打开图形选择器。
// 资源：产物落在 Test 层根，与 assets/ 和 shaders/ 同级（引擎环境按 exe 目录解析）。
//============================================================================
#include <gtest/gtest.h>

#include <windows.h>
#include <iostream>
#include <new>

//进程级共享设备控制（钉住 / 释放 / 创建计数）
#include "Engine/EngineRenderer/src/render/Renderer/渲染设备.h"

//测试注册锚：由 TestRenderer.lib 提供
extern "C" void byjy_test_anchor_renderer();

/*
套件级共享设备监听
每个测试套件开始时钉住进程级共享设备，结束时释放：
套件内各用例复用同一套 Vulkan 实例 / 物理设备 / 逻辑设备 / 队列，不再逐用例重建；
套件之间仍按钉住周期自动回收，保持故障隔离。
*/
class Shared_Device_Listener : public ::testing::EmptyTestEventListener
{
public:
	//套件开始：钉住共享设备
	void OnTestSuiteStart(const ::testing::TestSuite&) override
	{
		SilverEngine::device_shared_pin();
	}
	//套件结束：释放钉住
	void OnTestSuiteEnd(const ::testing::TestSuite&) override
	{
		SilverEngine::device_shared_unpin();
	}
};

int main(int argc, char** argv)
{
    //控制台切 UTF-8，保证中文用例名可读
    ::SetConsoleOutputCP(CP_UTF8);
    ::SetConsoleCP(CP_UTF8);

    //交给 googletest 解析参数
    ::testing::InitGoogleTest(&argc, argv);

    //强制引用注册锚：测试库未被整体收编时在这里链接失败
    byjy_test_anchor_renderer();

    //挂载套件级共享设备监听（监听器由 gtest 接管释放）
    ::testing::UnitTest::GetInstance()->listeners().Append(new(std::nothrow) Shared_Device_Listener());

    //执行本层全部用例
    int result = RUN_ALL_TESTS();

    //输出设备核心创建次数（验证套件级共享是否生效：应远小于用例数）
    std::cout << "设备核心创建次数: " << SilverEngine::device_shared_create_count() << std::endl;
    return result;
}

//数据校验器测试：覆盖字段存在性、整数/浮点/字符串/容器类型校验与路径有效性检查
#include <gtest/gtest.h>

//获取数据校验工具
#include "Engine/EngineFoundation/src/detail/methods/package/数据校验工具.h"
//获取引擎环境（用于取得真实存在的文件路径）
#include "Engine/EngineFoundation/src/detail/methods/文件路径获取.h"
//获取路径字符串转换工具
#include "Engine/EngineFoundation/src/detail/methods/路径字符串转换.h"

//数据校验器测试夹具
class Data_Validator_Test : public ::testing::Test
{
};

//整数字段：数值字段通过校验
TEST_F(Data_Validator_Test, 整数字段通过)
{
	//含整数字段的配置
	nlohmann::json config = nlohmann::json::object();
	config["数量"] = 5;
	//整数类型校验应通过
	EXPECT_TRUE(SilverEngine::detail::field_check<int>(config, "数量"));
}

//整数字段：文本内容被拒绝
TEST_F(Data_Validator_Test, 整数字段拒绝文本)
{
	//整数字段被填成文本
	nlohmann::json config = nlohmann::json::object();
	config["数量"] = "五";
	//整数类型校验应失败
	EXPECT_FALSE(SilverEngine::detail::field_check<int>(config, "数量"));
}

//整数字段：浮点内容被拒绝
TEST_F(Data_Validator_Test, 整数字段拒绝浮点)
{
	//整数字段被填成浮点数
	nlohmann::json config = nlohmann::json::object();
	config["数量"] = 1.5;
	//整数类型校验应失败
	EXPECT_FALSE(SilverEngine::detail::field_check<int>(config, "数量"));
}

//浮点字段：小数内容通过校验
TEST_F(Data_Validator_Test, 浮点字段通过)
{
	//含浮点字段的配置
	nlohmann::json config = nlohmann::json::object();
	config["速度"] = 1.5;
	//浮点类型校验应通过
	EXPECT_TRUE(SilverEngine::detail::field_check<double>(config, "速度"));
}

//浮点字段：整数内容被拒绝
TEST_F(Data_Validator_Test, 浮点字段拒绝整数)
{
	//浮点字段被填成整数
	nlohmann::json config = nlohmann::json::object();
	config["速度"] = 1;
	//浮点类型校验应失败
	EXPECT_FALSE(SilverEngine::detail::field_check<double>(config, "速度"));
}

//字符串字段：非空文本通过校验
TEST_F(Data_Validator_Test, 字符串字段通过)
{
	//含文本字段的配置
	nlohmann::json config = nlohmann::json::object();
	config["名称"] = "引擎";
	//文本类型校验应通过
	EXPECT_TRUE(SilverEngine::detail::field_check<std::string>(config, "名称"));
}

//字符串字段：空文本被拒绝（回归用例）
//引擎层已为字符串字段补上类型检查与空值检查，原先被放行的空文本现在会被拦下，
//故此处由「现状固化 + 禁用用例」转为正式回归用例。
TEST_F(Data_Validator_Test, 空字符串字段被拒绝)
{
	//文本字段被留空
	nlohmann::json config = nlohmann::json::object();
	config["名称"] = "";
	//非空检查应失败
	EXPECT_FALSE(SilverEngine::detail::field_check<std::string>(config, "名称"));
}

//字符串字段：数值内容被拒绝
TEST_F(Data_Validator_Test, 字符串字段拒绝数值)
{
	//文本字段被填成数值
	nlohmann::json config = nlohmann::json::object();
	config["名称"] = 9;
	//文本类型校验应失败
	EXPECT_FALSE(SilverEngine::detail::field_check<std::string>(config, "名称"));
}

//容器字段：非空数组通过校验
TEST_F(Data_Validator_Test, 数组字段通过)
{
	//含数组字段的配置
	nlohmann::json config = nlohmann::json::object();
	config["路径组"] = std::vector<std::string>{ "a", "b" };
	//容器类型校验应通过
	EXPECT_TRUE(SilverEngine::detail::field_check<std::vector<std::string>>(config, "路径组"));
}

//字符串字段：空数组被非空检查拦下（与字符串对比，证明检查本身会生效）
TEST_F(Data_Validator_Test, 空数组字段被拒绝)
{
	//数组字段被留空
	nlohmann::json config = nlohmann::json::object();
	config["路径组"] = nlohmann::json::array();
	//非空检查应失败
	EXPECT_FALSE(SilverEngine::detail::field_check<std::vector<std::string>>(config, "路径组"));
}

//嵌套对象字段：非空对象通过校验
TEST_F(Data_Validator_Test, 嵌套对象字段通过)
{
	//含嵌套对象的配置
	nlohmann::json config = nlohmann::json::object();
	config["配置"] = nlohmann::json::object({ {"内层", 1} });
	//对象类型校验应通过
	EXPECT_TRUE(SilverEngine::detail::field_check<nlohmann::json>(config, "配置"));
}

//缺失字段：直接判定失败
TEST_F(Data_Validator_Test, 缺失字段被拒绝)
{
	//空配置对象
	nlohmann::json config = nlohmann::json::object();
	//不存在的字段校验应失败
	EXPECT_FALSE(SilverEngine::detail::field_check<int>(config, "数量"));
}

//布尔字段：布尔值通过校验（回归用例）
//修复后语义：数据校验器.h 的 if constexpr 链改为 else if constexpr，
//          布尔分支不再落入整数分支，布尔字段可以正常通过校验。
TEST_F(Data_Validator_Test, 布尔字段通过)
{
	//含布尔字段的配置
	nlohmann::json config = nlohmann::json::object();
	config["启用"] = true;
	//布尔类型校验应通过
	EXPECT_TRUE(SilverEngine::detail::field_check<bool>(config, "启用"));
}

//布尔字段：非布尔内容被拒绝
TEST_F(Data_Validator_Test, 布尔字段拒绝整数)
{
	//布尔字段被填成整数
	nlohmann::json config = nlohmann::json::object();
	config["启用"] = 1;
	//布尔类型校验应失败
	EXPECT_FALSE(SilverEngine::detail::field_check<bool>(config, "启用"));
}

//路径检查：真实存在的可执行文件通过
TEST_F(Data_Validator_Test, 路径检查放行真实文件)
{
	//以当前可执行文件为被测路径
	EXPECT_TRUE(SilverEngine::detail::path_check(SilverEngine::detail::exe_path_get()));
}

//路径检查：目录不是可读取文件
TEST_F(Data_Validator_Test, 路径检查拒绝目录)
{
	//以可执行文件所在目录为被测路径
	EXPECT_FALSE(SilverEngine::detail::path_check(SilverEngine::detail::exe_dir_get()));
}

//路径检查：不存在的路径被拒绝
TEST_F(Data_Validator_Test, 路径检查拒绝不存在路径)
{
	//构造指向不存在盘符的路径
	const std::filesystem::path missing = SilverEngine::detail::string_to_path("Z:/不存在的目录/文件.json");
	//该路径应被拒绝
	EXPECT_FALSE(SilverEngine::detail::path_check(missing));
}

//路径检查：空路径被拒绝
TEST_F(Data_Validator_Test, 路径检查拒绝空路径)
{
	//默认构造的空路径
	EXPECT_FALSE(SilverEngine::detail::path_check(std::filesystem::path{}));
}

//路径检查字符串重载：UTF-8 文本可定位真实文件
TEST_F(Data_Validator_Test, 字符串重载放行真实文件)
{
	//把可执行文件路径转为 UTF-8 文本
	const std::string exe_path = SilverEngine::detail::path_to_string(SilverEngine::detail::exe_path_get());
	//字符串重载应同样放行
	EXPECT_TRUE(SilverEngine::detail::path_check(exe_path));
}

//路径检查字符串重载：不存在的文本路径被拒绝
TEST_F(Data_Validator_Test, 字符串重载拒绝不存在路径)
{
	//指向不存在盘符的 UTF-8 文本
	const std::string missing = "Z:/不存在的目录/文件.json";
	//字符串重载应拒绝
	EXPECT_FALSE(SilverEngine::detail::path_check(missing));
}

//路径检查字符串重载：空文本被拒绝
TEST_F(Data_Validator_Test, 字符串重载拒绝空文本)
{
	//空文本路径
	EXPECT_FALSE(SilverEngine::detail::path_check(std::string{}));
}

//缺失字符串字段：直接判定失败
TEST_F(Data_Validator_Test, 缺失字符串字段被拒绝)
{
	//空配置对象
	nlohmann::json config = nlohmann::json::object();
	//不存在的字符串字段校验应失败
	EXPECT_FALSE(SilverEngine::detail::field_check<std::string>(config, "名称"));
}

//数组字段：对象内容被拒绝
TEST_F(Data_Validator_Test, 数组字段拒绝对象)
{
	//数组字段被填成对象
	nlohmann::json config = nlohmann::json::object();
	config["路径组"] = nlohmann::json::object({ {"a", 1} });
	//容器类型校验应失败
	EXPECT_FALSE(SilverEngine::detail::field_check<std::vector<std::string>>(config, "路径组"));
}

//空对象字段：被非空检查拦下
TEST_F(Data_Validator_Test, 空对象字段被拒绝)
{
	//对象字段被留空
	nlohmann::json config = nlohmann::json::object();
	config["配置"] = nlohmann::json::object();
	//非空检查应失败
	EXPECT_FALSE(SilverEngine::detail::field_check<nlohmann::json>(config, "配置"));
}

//空值字段：null 内容被拒绝
TEST_F(Data_Validator_Test, 空值字段被拒绝)
{
	//数值字段被填成空值
	nlohmann::json config = nlohmann::json::object();
	config["数量"] = nullptr;
	//整数类型校验应失败
	EXPECT_FALSE(SilverEngine::detail::field_check<int>(config, "数量"));
}

//数组元素类型不符：被拒绝
TEST_F(Data_Validator_Test, 数组元素类型不符被拒绝)
{
	//数组字段内混入数值元素
	nlohmann::json config = nlohmann::json::object();
	config["路径组"] = nlohmann::json::array({ "a", 1 });
	//容器元素类型校验应失败
	EXPECT_FALSE(SilverEngine::detail::field_check<std::vector<std::string>>(config, "路径组"));
}

//整数零值：边界值通过校验
TEST_F(Data_Validator_Test, 整数零值通过)
{
	//整数字段被填成零
	nlohmann::json config = nlohmann::json::object();
	config["数量"] = 0;
	//整数类型校验应通过
	EXPECT_TRUE(SilverEngine::detail::field_check<int>(config, "数量"));
}

//整数负值：边界值通过校验
TEST_F(Data_Validator_Test, 整数负值通过)
{
	//整数字段被填成负数
	nlohmann::json config = nlohmann::json::object();
	config["数量"] = -42;
	//整数类型校验应通过
	EXPECT_TRUE(SilverEngine::detail::field_check<int>(config, "数量"));
}

//整数极大值：边界值通过校验
TEST_F(Data_Validator_Test, 整数极大值通过)
{
	//整数字段被填成极大值
	nlohmann::json config = nlohmann::json::object();
	config["数量"] = 1234567890123LL;
	//整数类型校验应通过
	EXPECT_TRUE(SilverEngine::detail::field_check<int>(config, "数量"));
}

//嵌套对象缺失内层字段：内层校验失败
TEST_F(Data_Validator_Test, 嵌套对象缺失内层字段被拒绝)
{
	//嵌套对象仅含无关字段
	nlohmann::json config = nlohmann::json::object();
	config["配置"] = nlohmann::json::object({ {"其它", 1} });
	//直接对嵌套对象校验其缺失的内层字段应失败
	EXPECT_FALSE(SilverEngine::detail::field_check<int>(config["配置"], "内层"));
}

//布尔字段：文本内容被拒绝
TEST_F(Data_Validator_Test, 布尔字段拒绝文本)
{
	//布尔字段被填成文本
	nlohmann::json config = nlohmann::json::object();
	config["启用"] = "true";
	//布尔类型校验应失败
	EXPECT_FALSE(SilverEngine::detail::field_check<bool>(config, "启用"));
}
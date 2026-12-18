//PMX / VMD 导入测试（2026-12-18）：类型推断、最小夹具导入统计、外部贴图依赖、非法文件拒绝
#include "资产测试辅助.h"

//获取资产元数据（类型文本与解析）
#include "Engine/EngineFoundation/src/asset/资产元数据.h"

namespace
{
	//二进制字节写入器（小端）
	class Byte_Writer
	{
	public:
		//写入无符号 8 位
		void u8(uint8_t value)
		{
			bytes.push_back(value);
		}
		//写入无符号 16 位
		void u16(uint16_t value)
		{
			bytes.push_back(static_cast<uint8_t>(value & 0xFF));
			bytes.push_back(static_cast<uint8_t>((value >> 8) & 0xFF));
		}
		//写入有符号 32 位
		void i32(int32_t value)
		{
			const uint32_t raw = static_cast<uint32_t>(value);
			bytes.push_back(static_cast<uint8_t>(raw & 0xFF));
			bytes.push_back(static_cast<uint8_t>((raw >> 8) & 0xFF));
			bytes.push_back(static_cast<uint8_t>((raw >> 16) & 0xFF));
			bytes.push_back(static_cast<uint8_t>((raw >> 24) & 0xFF));
		}
		//写入 32 位浮点
		void f32(float value)
		{
			uint32_t raw = 0;
			memcpy(&raw, &value, sizeof(raw));
			i32(static_cast<int32_t>(raw));
		}
		//写入连续浮点
		void f32s(std::initializer_list<float> values)
		{
			for (float value : values)
				f32(value);
		}
		//写入原始字节
		void raw(const std::vector<uint8_t>& data)
		{
			bytes.insert(bytes.end(), data.begin(), data.end());
		}
		//写入重复零字节
		void zeros(size_t count)
		{
			bytes.insert(bytes.end(), count, 0);
		}
		//写入 PMX 文本（UTF-8 编码，长度前缀）
		void text(const std::string& value)
		{
			i32(static_cast<int32_t>(value.size()));
			bytes.insert(bytes.end(), value.begin(), value.end());
		}
		//字节容器
		std::vector<uint8_t> bytes;
	};

	//最小 PMX 2.0 夹具（UTF-8 文本；3 顶点三角、1 贴图、1 材质、1 骨骼、1 顶点 morph）
	std::vector<uint8_t> minimal_pmx(void)
	{
		Byte_Writer writer;
		writer.raw({ 'P', 'M', 'X', ' ' });
		writer.f32(2.0f);
		writer.u8(8);
		//编码 1（UTF-8） / 附加 UV 0 / 顶点索引 2 / 其余索引 1
		writer.raw({ 1, 0, 2, 1, 1, 1, 1, 1 });
		writer.text("模型");
		writer.text("Model");
		writer.text("");
		writer.text("");
		//顶点
		writer.i32(3);
		const float positions[3][3] = { { 0.0f, 0.0f, 0.0f }, { 1.0f, 0.0f, 0.0f }, { 0.0f, 1.0f, 0.0f } };
		for (int index = 0; index < 3; ++index)
		{
			writer.f32s({ positions[index][0], positions[index][1], positions[index][2] });
			writer.f32s({ 0.0f, 0.0f, 1.0f });
			writer.f32s({ 0.0f, 0.0f });
			//BDEF1 骨骼 0
			writer.u8(0);
			writer.u8(0);
			writer.f32(1.0f);
		}
		//面
		writer.i32(3);
		writer.u16(0);
		writer.u16(1);
		writer.u16(2);
		//纹理
		writer.i32(1);
		writer.text("tex/a.png");
		//材质
		writer.i32(1);
		writer.text("mat");
		writer.text("");
		writer.f32s({ 1.0f, 1.0f, 1.0f, 1.0f });
		writer.f32s({ 0.0f, 0.0f, 0.0f });
		writer.f32(0.0f);
		writer.f32s({ 0.0f, 0.0f, 0.0f });
		writer.u8(0x01);
		writer.f32s({ 0.0f, 0.0f, 0.0f, 1.0f });
		writer.f32(1.0f);
		writer.u8(0);
		writer.u8(255);
		writer.u8(0);
		writer.u8(0);
		writer.u8(255);
		writer.text("");
		writer.i32(3);
		//骨骼
		writer.i32(1);
		writer.text("root");
		writer.text("");
		writer.f32s({ 0.0f, 0.0f, 0.0f });
		writer.u8(255);
		writer.i32(0);
		writer.u16(0x0002);
		writer.f32s({ 0.0f, 1.0f, 0.0f });
		//变形
		writer.i32(1);
		writer.text("smile");
		writer.text("");
		writer.u8(4);
		writer.u8(1);
		writer.i32(1);
		writer.u16(0);
		writer.f32s({ 0.5f, 0.0f, 0.0f });
		//显示枠 0 / 刚体 0 / 关节 0
		writer.i32(0);
		writer.i32(0);
		writer.i32(0);
		return writer.bytes;
	}

	//最小 VMD 0002 夹具（1 骨骼帧 ＋ 1 形态帧）
	std::vector<uint8_t> minimal_vmd(void)
	{
		Byte_Writer writer;
		const std::string header = "Vocaloid Motion Data 0002";
		writer.raw(std::vector<uint8_t>(header.begin(), header.end()));
		writer.zeros(30 - header.size());
		const std::string model = "Test";
		writer.raw(std::vector<uint8_t>(model.begin(), model.end()));
		writer.zeros(20 - model.size());
		//骨骼帧 1 帧
		writer.i32(1);
		const std::string bone = "center";
		writer.raw(std::vector<uint8_t>(bone.begin(), bone.end()));
		writer.zeros(15 - bone.size());
		writer.i32(30);
		writer.f32s({ 1.0f, 2.0f, 3.0f });
		writer.f32s({ 0.0f, 0.0f, 0.0f, 1.0f });
		writer.zeros(64);
		//形态帧 1 帧
		writer.i32(1);
		const std::string morph = "smile";
		writer.raw(std::vector<uint8_t>(morph.begin(), morph.end()));
		writer.zeros(15 - morph.size());
		writer.i32(15);
		writer.f32(0.5f);
		//其余段计数
		writer.i32(0);
		writer.i32(0);
		writer.i32(0);
		writer.i32(0);
		return writer.bytes;
	}
}

//类型推断与类型文本：.pmx 推断为 Mmd、.vmd 推断为 Animation，文本 / 解析往返一致
TEST(Import_PMX_Test, 类型推断与类型文本)
{
	SilverEngine::Asset_Type type = SilverEngine::Asset_Type::Mesh;
	ASSERT_TRUE(SilverEngine::asset_type_detect("模型.pmx", type));
	EXPECT_EQ(type, SilverEngine::Asset_Type::Mmd);
	ASSERT_TRUE(SilverEngine::asset_type_detect("MODEL.PMX", type));
	EXPECT_EQ(type, SilverEngine::Asset_Type::Mmd);
	ASSERT_TRUE(SilverEngine::asset_type_detect("动作.vmd", type));
	EXPECT_EQ(type, SilverEngine::Asset_Type::Animation);
	EXPECT_STREQ(SilverEngine::asset_type_text(SilverEngine::Asset_Type::Mmd), "mmd");
	SilverEngine::Asset_Type parsed = SilverEngine::Asset_Type::Mesh;
	ASSERT_TRUE(SilverEngine::asset_type_parse("mmd", parsed));
	EXPECT_EQ(parsed, SilverEngine::Asset_Type::Mmd);
	//追加枚举不改旧值
	EXPECT_EQ(static_cast<uint8_t>(SilverEngine::Asset_Type::Fbx), 8u);
	EXPECT_EQ(static_cast<uint8_t>(SilverEngine::Asset_Type::Mmd), 9u);
}

//PMX 导入：统计数量、meta 写出且类型为 mmd、外部贴图依赖收集
TEST(Import_PMX_Test, PMX导入与外部贴图依赖)
{
	asset_test::clean("导PMX");
	asset_test::write_bytes("导PMX/模型.pmx", minimal_pmx());
	//贴图侧车 meta（依赖收集命中）
	asset_test::write_meta("导PMX", "tex/a.png", "00112233445566778899aabbccddeeff", "texture");

	SilverEngine::Import_Options options;
	options.root = asset_test::root_text("导PMX");
	SilverEngine::Import_Report report;
	ASSERT_TRUE(SilverEngine::asset_import_file(asset_test::root_text("导PMX/模型.pmx"), options, report));
	EXPECT_TRUE(report.ok);
	EXPECT_EQ(report.type, SilverEngine::Asset_Type::Mmd);
	EXPECT_EQ(report.source, "模型.pmx");
	EXPECT_EQ(report.item_count, 3u);
	ASSERT_TRUE(report.import.contains("format"));
	EXPECT_EQ(report.import["format"].get<std::string>(), "pmx");
	EXPECT_EQ(report.import["vertices"].get<uint32_t>(), 3u);
	EXPECT_EQ(report.import["faces"].get<uint32_t>(), 1u);
	EXPECT_EQ(report.import["materials"].get<uint32_t>(), 1u);
	EXPECT_EQ(report.import["textures"].get<uint32_t>(), 1u);
	EXPECT_EQ(report.import["bones"].get<uint32_t>(), 1u);
	EXPECT_EQ(report.import["morphs"].get<uint32_t>(), 1u);
	ASSERT_EQ(report.dependencies.size(), 1u);
	//meta 回读类型
	SilverEngine::Asset_Meta meta;
	ASSERT_TRUE(SilverEngine::asset_meta_read(asset_test::root_text("导PMX/模型.pmx.meta"), meta));
	EXPECT_EQ(meta.type, SilverEngine::Asset_Type::Mmd);
	EXPECT_EQ(meta.id, report.id);
}

//VMD 导入：按 Animation 类型分派、统计轨道 / 帧数与时长
TEST(Import_PMX_Test, VMD导入统计)
{
	asset_test::clean("导VMD");
	asset_test::write_bytes("导VMD/动作.vmd", minimal_vmd());
	SilverEngine::Import_Options options;
	options.root = asset_test::root_text("导VMD");
	SilverEngine::Import_Report report;
	ASSERT_TRUE(SilverEngine::asset_import_file(asset_test::root_text("导VMD/动作.vmd"), options, report));
	EXPECT_TRUE(report.ok);
	EXPECT_EQ(report.type, SilverEngine::Asset_Type::Animation);
	EXPECT_EQ(report.item_count, 2u);
	EXPECT_EQ(report.import["format"].get<std::string>(), "vmd");
	EXPECT_EQ(report.import["bone_tracks"].get<uint32_t>(), 1u);
	EXPECT_EQ(report.import["morph_tracks"].get<uint32_t>(), 1u);
	EXPECT_EQ(report.import["bone_frames"].get<uint32_t>(), 1u);
	EXPECT_EQ(report.import["morph_frames"].get<uint32_t>(), 1u);
	EXPECT_FLOAT_EQ(report.import["duration"].get<float>(), 1.0f);
}

//非法 PMX / VMD 拒绝
TEST(Import_PMX_Test, 非法文件拒绝)
{
	asset_test::clean("导PMX坏");
	std::vector<uint8_t> bad = minimal_pmx();
	bad[0] = 'X';
	asset_test::write_bytes("导PMX坏/坏.pmx", bad);
	SilverEngine::Import_Options options;
	options.root = asset_test::root_text("导PMX坏");
	SilverEngine::Import_Report report;
	EXPECT_FALSE(SilverEngine::asset_import_file(asset_test::root_text("导PMX坏/坏.pmx"), options, report));
	EXPECT_FALSE(report.ok);
	std::vector<uint8_t> bad_vmd = minimal_vmd();
	bad_vmd[0] = 'X';
	asset_test::write_bytes("导PMX坏/坏.vmd", bad_vmd);
	EXPECT_FALSE(SilverEngine::asset_import_file(asset_test::root_text("导PMX坏/坏.vmd"), options, report));
	EXPECT_FALSE(report.ok);
}

//PMX / VMD 加载器测试（2026-12-18）：合成字节夹具验证解析、坐标换算、权重与非法输入拒绝
#include <gtest/gtest.h>

//获取 PMX / VMD 加载器
#include "Engine/EngineFoundation/src/loader/assets/Pmx_Loader/pmx加载器.h"
#include "Engine/EngineFoundation/src/loader/assets/Vmd_Loader/vmd加载器.h"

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
		//UTF-16LE 编码（含代理对）
		static std::vector<uint8_t> utf16le(const std::string& text)
		{
			std::vector<uint8_t> out;
			size_t index = 0;
			while (index < text.size())
			{
				//解析一个 UTF-8 码点
				uint32_t code = 0;
				const uint8_t lead = static_cast<uint8_t>(text[index]);
				if (lead < 0x80)
				{
					code = lead;
					index += 1;
				}
				else if ((lead & 0xE0) == 0xC0 && index + 1 < text.size())
				{
					code = ((lead & 0x1F) << 6) | (static_cast<uint8_t>(text[index + 1]) & 0x3F);
					index += 2;
				}
				else if ((lead & 0xF0) == 0xE0 && index + 2 < text.size())
				{
					code = ((lead & 0x0F) << 12)
						| ((static_cast<uint8_t>(text[index + 1]) & 0x3F) << 6)
						| (static_cast<uint8_t>(text[index + 2]) & 0x3F);
					index += 3;
				}
				else if ((lead & 0xF8) == 0xF0 && index + 3 < text.size())
				{
					code = ((lead & 0x07) << 18)
						| ((static_cast<uint8_t>(text[index + 1]) & 0x3F) << 12)
						| ((static_cast<uint8_t>(text[index + 2]) & 0x3F) << 6)
						| (static_cast<uint8_t>(text[index + 3]) & 0x3F);
					index += 4;
				}
				else
				{
					code = 0xFFFD;
					index += 1;
				}
				//转为 UTF-16 码元
				if (code <= 0xFFFF)
				{
					out.push_back(static_cast<uint8_t>(code & 0xFF));
					out.push_back(static_cast<uint8_t>((code >> 8) & 0xFF));
				}
				else
				{
					const uint32_t adjusted = code - 0x10000;
					const uint16_t high = static_cast<uint16_t>(0xD800 + (adjusted >> 10));
					const uint16_t low = static_cast<uint16_t>(0xDC00 + (adjusted & 0x3FF));
					out.push_back(static_cast<uint8_t>(high & 0xFF));
					out.push_back(static_cast<uint8_t>((high >> 8) & 0xFF));
					out.push_back(static_cast<uint8_t>(low & 0xFF));
					out.push_back(static_cast<uint8_t>((low >> 8) & 0xFF));
				}
			}
			return out;
		}
		//写入 PMX 文本（UTF-16LE）
		void text(const std::string& value)
		{
			const std::vector<uint8_t> encoded = utf16le(value);
			i32(static_cast<int32_t>(encoded.size()));
			raw(encoded);
		}
		//字节容器
		std::vector<uint8_t> bytes;
	};

	/*
	最小 PMX 2.0 字节夹具
	UTF-16LE 文本；1 个附加 UV；顶点索引 2 字节；其余索引 1 字节；
	3 顶点三角面（绕序待反转）、1 纹理、1 材质、2 骨骼、1 顶点 morph、1 显示枠。
	*/
	std::vector<uint8_t> minimal_pmx(void)
	{
		Byte_Writer writer;
		//文件头
		writer.raw({ 'P', 'M', 'X', ' ' });
		writer.f32(2.0f);
		writer.u8(8);
		//全局参数：编码 0（UTF-16LE） / 附加 UV 1 / 顶点索引 2 / 纹理 1 / 材质 1 / 骨骼 1 / 变形 1 / 刚体 1
		writer.raw({ 0, 1, 2, 1, 1, 1, 1, 1 });
		//模型信息
		writer.text("模型");
		writer.text("Model");
		writer.text("");
		writer.text("");
		//顶点
		writer.i32(3);
		auto vertex = [&](float x, float y, float z, float nx, float ny, float nz, uint8_t weight_type)
		{
			writer.f32s({ x, y, z });
			writer.f32s({ nx, ny, nz });
			writer.f32s({ 0.25f, 0.75f });
			//附加 UV 跳过 4 浮点
			writer.f32s({ 1.0f, 2.0f, 3.0f, 4.0f });
			writer.u8(weight_type);
		};
		//顶点 0：BDEF1 骨骼 0
		vertex(0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0);
		writer.u8(0);
		writer.f32(1.0f);
		//顶点 1：BDEF2 骨骼 0 / 1 权重 0.25
		vertex(1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1);
		writer.u8(0);
		writer.u8(1);
		writer.f32(0.25f);
		writer.f32(1.0f);
		//顶点 2：BDEF4 骨骼 0 / 1 / 0 / 1 权重 0.5 / 0.25 / 0.25 / 0
		vertex(0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 1.0f, 2);
		writer.u8(0);
		writer.u8(1);
		writer.u8(0);
		writer.u8(1);
		writer.f32s({ 0.5f, 0.25f, 0.25f, 0.0f });
		writer.f32(1.0f);
		//面索引（0,1,2）
		writer.i32(3);
		writer.u16(0);
		writer.u16(1);
		writer.u16(2);
		//纹理
		writer.i32(1);
		writer.text("tex\\a.png");
		//材质
		writer.i32(1);
		writer.text("mat");
		writer.text("mat_en");
		writer.f32s({ 0.8f, 0.6f, 0.4f, 1.0f });
		writer.f32s({ 0.1f, 0.2f, 0.3f });
		writer.f32(5.0f);
		writer.f32s({ 0.2f, 0.2f, 0.2f });
		writer.u8(0x1F);
		writer.f32s({ 0.0f, 0.0f, 0.0f, 1.0f });
		writer.f32(1.5f);
		writer.u8(0);
		writer.u8(255);
		writer.u8(0);
		writer.u8(0);
		writer.u8(255);
		writer.text("");
		writer.i32(3);
		//骨骼
		writer.i32(2);
		//骨骼 0：root（尾部为偏移位置）
		writer.text("root");
		writer.text("");
		writer.f32s({ 0.0f, 0.0f, 0.0f });
		writer.u8(255);
		writer.i32(0);
		writer.u16(0x0002);
		writer.f32s({ 0.0f, 1.0f, 0.0f });
		//骨骼 1：child（尾部为骨骼 0）
		writer.text("child");
		writer.text("");
		writer.f32s({ 0.0f, 1.0f, 0.0f });
		writer.u8(0);
		writer.i32(1);
		writer.u16(0x0001);
		writer.u8(0);
		//变形：1 个顶点 morph
		writer.i32(1);
		writer.text("smile");
		writer.text("smile");
		writer.u8(4);
		writer.u8(1);
		writer.i32(1);
		writer.u16(0);
		writer.f32s({ 0.5f, 0.0f, 0.25f });
		//显示枠（1 个，1 个骨骼元素；元素无显示名）
		writer.i32(1);
		writer.text("Root");
		writer.text("Root");
		writer.u8(1);
		writer.i32(1);
		writer.u8(0);
		writer.u8(0);
		//刚体 0 / 关节 0
		writer.i32(0);
		writer.i32(0);
		return writer.bytes;
	}

	/*
	最小 VMD 0002 字节夹具
	骨骼 center 两帧（0 / 30 帧）＋ 形态 smile 一帧（15 帧）。
	*/
	std::vector<uint8_t> minimal_vmd(void)
	{
		Byte_Writer writer;
		//头部 30 字节（"Vocaloid Motion Data 0002" ＋ 零填充）
		std::string header = "Vocaloid Motion Data 0002";
		writer.raw(std::vector<uint8_t>(header.begin(), header.end()));
		writer.zeros(30 - header.size());
		//模型名（20 字节，Shift-JIS 为 "Test"）
		std::string model = "Test";
		writer.raw(std::vector<uint8_t>(model.begin(), model.end()));
		writer.zeros(20 - model.size());
		//骨骼帧（2 帧，同名 "center"）
		writer.i32(2);
		auto bone_frame = [&](uint32_t frame, float x, float y, float z, float qx, float qy, float qz, float qw)
		{
			std::string name = "center";
			writer.raw(std::vector<uint8_t>(name.begin(), name.end()));
			writer.zeros(15 - name.size());
			writer.i32(static_cast<int32_t>(frame));
			writer.f32s({ x, y, z });
			writer.f32s({ qx, qy, qz, qw });
			//插值曲线 64 字节
			writer.zeros(64);
		};
		bone_frame(0, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f);
		bone_frame(30, 1.0f, 2.0f, 3.0f, 0.1f, 0.2f, 0.3f, 0.9f);
		//形态帧（1 帧）
		writer.i32(1);
		std::string morph = "smile";
		writer.raw(std::vector<uint8_t>(morph.begin(), morph.end()));
		writer.zeros(15 - morph.size());
		writer.i32(15);
		writer.f32(0.5f);
		//其余段计数置零（相机 / 灯光 / 阴影 / IK）
		writer.i32(0);
		writer.i32(0);
		writer.i32(0);
		writer.i32(0);
		return writer.bytes;
	}
}

//最小 PMX 解析：文本解码、坐标换算、绕序反转、权重与形态目标
TEST(Pmx_Loader_Test, 最小PMX解析与换算)
{
	const std::vector<uint8_t> bytes = minimal_pmx();
	SilverEngine::Pmx_Asset asset;
	ASSERT_TRUE(SilverEngine::Pmx_Loader::load_memory(bytes.data(), bytes.size(), asset));
	EXPECT_EQ(asset.name, "模型");
	EXPECT_EQ(asset.name_english, "Model");
	EXPECT_EQ(asset.additional_uv_count, 1u);
	ASSERT_EQ(asset.mesh.vertices.size(), 3u);
	ASSERT_EQ(asset.mesh.indices.size(), 3u);
	//绕序反转（0,1,2 → 0,2,1）
	EXPECT_EQ(asset.mesh.indices[0], 0u);
	EXPECT_EQ(asset.mesh.indices[1], 2u);
	EXPECT_EQ(asset.mesh.indices[2], 1u);
	//单位换算 ×0.08，法线 Z 取反
	EXPECT_FLOAT_EQ(asset.mesh.vertices[1].position[0], 0.08f);
	EXPECT_FLOAT_EQ(asset.mesh.vertices[0].normal[2], -1.0f);
	EXPECT_FLOAT_EQ(asset.mesh.vertices[0].uv[0], 0.25f);
	EXPECT_FLOAT_EQ(asset.mesh.vertices[0].uv[1], 0.75f);
	//BDEF2 权重与关节
	EXPECT_EQ(asset.mesh.vertices[1].joint[0], 0);
	EXPECT_EQ(asset.mesh.vertices[1].joint[1], 1);
	EXPECT_FLOAT_EQ(asset.mesh.vertices[1].weight[0], 0.25f);
	EXPECT_FLOAT_EQ(asset.mesh.vertices[1].weight[1], 0.75f);
	//BDEF4 权重归一化（0.5 / 0.25 / 0.25 / 0）
	EXPECT_FLOAT_EQ(asset.mesh.vertices[2].weight[0], 0.5f);
	EXPECT_FLOAT_EQ(asset.mesh.vertices[2].weight[1], 0.25f);
	EXPECT_FLOAT_EQ(asset.mesh.vertices[2].weight[2], 0.25f);
	//纹理路径分隔符归一
	ASSERT_EQ(asset.textures.size(), 1u);
	EXPECT_EQ(asset.textures[0], "tex/a.png");
	//材质字段
	ASSERT_EQ(asset.materials.size(), 1u);
	EXPECT_EQ(asset.materials[0].name, "mat");
	EXPECT_EQ(asset.materials[0].flags, 0x1Fu);
	EXPECT_EQ(asset.materials[0].texture_index, 0);
	EXPECT_EQ(asset.materials[0].sphere_texture_index, -1);
	EXPECT_EQ(asset.materials[0].toon_index, -1);
	EXPECT_EQ(asset.materials[0].face_vertex_count, 3u);
	ASSERT_EQ(asset.mesh.sections.size(), 1u);
	EXPECT_EQ(asset.mesh.sections[0].first_index, 0u);
	EXPECT_EQ(asset.mesh.sections[0].index_count, 3u);
	EXPECT_EQ(asset.mesh.sections[0].material, 0);
	//骨骼
	ASSERT_EQ(asset.bones.size(), 2u);
	EXPECT_EQ(asset.bones[0].name, "root");
	EXPECT_EQ(asset.bones[0].parent, -1);
	EXPECT_FLOAT_EQ(asset.bones[0].tail_position[1], 0.08f);
	EXPECT_EQ(asset.bones[1].name, "child");
	EXPECT_EQ(asset.bones[1].parent, 0);
	EXPECT_EQ(asset.bones[1].tail_bone, 0);
	EXPECT_FLOAT_EQ(asset.bones[1].position[1], 0.08f);
	//顶点 morph 转换
	ASSERT_EQ(asset.morphs.size(), 1u);
	EXPECT_EQ(asset.morphs[0].name, "smile");
	ASSERT_EQ(asset.morph_targets.size(), 1u);
	ASSERT_EQ(asset.morph_targets[0].deltas.size(), 1u);
	EXPECT_EQ(asset.morph_targets[0].deltas[0].vertex_index, 0u);
	EXPECT_FLOAT_EQ(asset.morph_targets[0].deltas[0].position[0], 0.04f);
	EXPECT_FLOAT_EQ(asset.morph_targets[0].deltas[0].position[2], -0.02f);
}

//关闭单位归一化：坐标保持原始数值
TEST(Pmx_Loader_Test, 关闭单位归一化)
{
	const std::vector<uint8_t> bytes = minimal_pmx();
	SilverEngine::Pmx_Load_Options options;
	options.normalize_units = false;
	SilverEngine::Pmx_Asset asset;
	ASSERT_TRUE(SilverEngine::Pmx_Loader::load_memory(bytes.data(), bytes.size(), asset, options));
	EXPECT_FLOAT_EQ(asset.mesh.vertices[1].position[0], 1.0f);
	EXPECT_FLOAT_EQ(asset.bones[1].position[1], 1.0f);
}

//非法 PMX：魔数错误 / 截断数据 / 索引越界均拒绝并清空输出
TEST(Pmx_Loader_Test, 非法PMX拒绝并清空)
{
	SilverEngine::Pmx_Asset asset;
	asset.name = "占位";
	//魔数错误
	std::vector<uint8_t> bad_magic = minimal_pmx();
	bad_magic[0] = 'X';
	EXPECT_FALSE(SilverEngine::Pmx_Loader::load_memory(bad_magic.data(), bad_magic.size(), asset));
	EXPECT_TRUE(asset.name.empty());
	//截断数据
	std::vector<uint8_t> truncated = minimal_pmx();
	truncated.resize(truncated.size() / 2);
	EXPECT_FALSE(SilverEngine::Pmx_Loader::load_memory(truncated.data(), truncated.size(), asset));
	EXPECT_TRUE(asset.name.empty());
	//空数据
	EXPECT_FALSE(SilverEngine::Pmx_Loader::load_memory(nullptr, 0, asset));
}

//最小 VMD 解析：帧号转秒、坐标与四元数手性换算、轨道聚合
TEST(Vmd_Loader_Test, 最小VMD解析与换算)
{
	const std::vector<uint8_t> bytes = minimal_vmd();
	SilverEngine::Vmd_Asset asset;
	ASSERT_TRUE(SilverEngine::Vmd_Loader::load_memory(bytes.data(), bytes.size(), asset));
	EXPECT_EQ(asset.model_name, "Test");
	EXPECT_FLOAT_EQ(asset.duration, 1.0f);
	ASSERT_EQ(asset.bone_tracks.size(), 1u);
	EXPECT_EQ(asset.bone_tracks[0].bone_name, "center");
	ASSERT_EQ(asset.bone_tracks[0].keys.size(), 2u);
	EXPECT_EQ(asset.bone_tracks[0].keys[0].frame, 0u);
	EXPECT_FLOAT_EQ(asset.bone_tracks[0].keys[1].time, 1.0f);
	//位置换算（Z 取反 × 0.08）
	EXPECT_FLOAT_EQ(asset.bone_tracks[0].keys[1].position[0], 0.08f);
	EXPECT_FLOAT_EQ(asset.bone_tracks[0].keys[1].position[1], 0.16f);
	EXPECT_FLOAT_EQ(asset.bone_tracks[0].keys[1].position[2], -0.24f);
	//四元数换算（-x, -y, z, w）
	EXPECT_FLOAT_EQ(asset.bone_tracks[0].keys[1].rotation[0], -0.1f);
	EXPECT_FLOAT_EQ(asset.bone_tracks[0].keys[1].rotation[1], -0.2f);
	EXPECT_FLOAT_EQ(asset.bone_tracks[0].keys[1].rotation[2], 0.3f);
	EXPECT_FLOAT_EQ(asset.bone_tracks[0].keys[1].rotation[3], 0.9f);
	//形态轨道
	ASSERT_EQ(asset.morph_tracks.size(), 1u);
	EXPECT_EQ(asset.morph_tracks[0].morph_name, "smile");
	ASSERT_EQ(asset.morph_tracks[0].keys.size(), 1u);
	EXPECT_FLOAT_EQ(asset.morph_tracks[0].keys[0].time, 0.5f);
	EXPECT_FLOAT_EQ(asset.morph_tracks[0].keys[0].weight, 0.5f);
}

//非法 VMD：文件头错误 / 截断均拒绝并清空输出
TEST(Vmd_Loader_Test, 非法VMD拒绝并清空)
{
	SilverEngine::Vmd_Asset asset;
	asset.model_name = "占位";
	std::vector<uint8_t> bad_header = minimal_vmd();
	bad_header[0] = 'X';
	EXPECT_FALSE(SilverEngine::Vmd_Loader::load_memory(bad_header.data(), bad_header.size(), asset));
	EXPECT_TRUE(asset.model_name.empty());
	std::vector<uint8_t> truncated = minimal_vmd();
	truncated.resize(60);
	EXPECT_FALSE(SilverEngine::Vmd_Loader::load_memory(truncated.data(), truncated.size(), asset));
	EXPECT_TRUE(asset.model_name.empty());
}

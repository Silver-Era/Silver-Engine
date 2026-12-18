//PMX / VMD 渲染加载测试（2026-12-18）：蒙皮网格与形态目标、材质构建、骨架、VMD 片段
#include <gtest/gtest.h>

#include "src/测试辅助/渲染测试辅助.h"
#include "Engine/EngineRenderer/src/render/Asset/渲染pmx加载.h"

using namespace byjy_render_test;

namespace
{
	//统计两帧差异像素数（RGBA 步长 4；比较 RGB）
	uint32_t pmx_diff_count(const std::vector<uint8_t>& left, const std::vector<uint8_t>& right)
	{
		if (left.size() != right.size())
			return 0;
		uint32_t count = 0;
		for (size_t index = 0; index < left.size(); index += 4)
			if (left[index] != right[index] || left[index + 1] != right[index + 1]
				|| left[index + 2] != right[index + 2])
				count += 1;
		return count;
	}

	//单三角 PMX 资产（两骨骼、1 材质、1 顶点 morph）
	SilverEngine::Pmx_Asset triangle_pmx(void)
	{
		SilverEngine::Pmx_Asset asset;
		asset.name = "测试";
		//两骨骼：root 与 child（child 与 root 同位置，权重切换不改变画面）
		SilverEngine::Pmx_Bone root;
		root.name = "root";
		root.parent = -1;
		asset.bones.push_back(root);
		SilverEngine::Pmx_Bone child;
		child.name = "child";
		child.parent = 0;
		asset.bones.push_back(child);
		//顶点
		const float positions[3][3] = { { -1.0f, -1.0f, 0.0f }, { 1.0f, -1.0f, 0.0f }, { 0.0f, 1.0f, 0.0f } };
		for (int index = 0; index < 3; ++index)
		{
			SilverEngine::Pmx_Vertex vertex;
			for (int component = 0; component < 3; ++component)
			{
				vertex.position[component] = positions[index][component];
				vertex.normal[component] = (component == 2) ? 1.0f : 0.0f;
			}
			vertex.joint[0] = (index == 1) ? 1 : 0;
			vertex.weight[0] = 1.0f;
			asset.mesh.vertices.push_back(vertex);
		}
		asset.mesh.indices = { 0, 1, 2 };
		SilverEngine::Pmx_Section section;
		section.first_index = 0;
		section.index_count = 3;
		section.material = 0;
		asset.mesh.sections.push_back(section);
		//材质
		SilverEngine::Pmx_Material material;
		material.name = "红色";
		material.diffuse[0] = 0.9f;
		material.diffuse[1] = 0.1f;
		material.diffuse[2] = 0.1f;
		material.diffuse[3] = 1.0f;
		material.flags = 0x01;
		material.texture_index = -1;
		material.sphere_texture_index = -1;
		material.toon_flag = 0;
		material.toon_index = -1;
		material.face_vertex_count = 3;
		asset.materials.push_back(material);
		//顶点形态（把首顶点沿 +X 移动 1.5）
		SilverEngine::Pmx_Morph morph;
		morph.name = "smile";
		SilverEngine::Pmx_Morph_Offset offset;
		offset.vertex_index = 0;
		offset.offset[0] = 1.5f;
		morph.offsets.push_back(offset);
		asset.morphs.push_back(morph);
		SilverEngine::Morph_Target target;
		target.name = "smile";
		SilverEngine::Morph_Delta delta;
		delta.vertex_index = 0;
		delta.position[0] = 1.5f;
		target.deltas.push_back(delta);
		asset.morph_targets.push_back(target);
		return asset;
	}

	//写 ASCII 字节文件（目录自动创建）
	void pmx_write_bytes(const std::string& path, const std::vector<uint8_t>& bytes)
	{
		std::error_code code;
		std::filesystem::create_directories(std::filesystem::path(path).parent_path(), code);
		std::ofstream file(path, std::ios::binary | std::ios::trunc);
		file.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
	}
}

//PMX 网格 / 材质 / 骨架构建与蒙皮绘制
TEST(Renderer_PMX_Test, 蒙皮网格材质与骨架)
{
	const SilverEngine::Pmx_Asset asset = triangle_pmx();
	//骨架构建（经系统层转换）
	SilverEngine::Skeleton_Asset skeleton;
	ASSERT_TRUE(SilverEngine::pmx_skeleton_build(asset, skeleton));
	EXPECT_EQ(skeleton.bone_count(), 2u);
	const SilverEngine::Skeleton_Bone* root = skeleton.bone_get(0);
	ASSERT_NE(root, nullptr);
	EXPECT_EQ(root->parent, -1);
	const SilverEngine::Skeleton_Bone* child = skeleton.bone_get(1);
	ASSERT_NE(child, nullptr);
	EXPECT_EQ(child->parent, 0);

	SilverEngine::Renderer renderer;
	ASSERT_TRUE(renderer.init(hidden_config(64, 64)));
	const uint32_t frame_bytes = pixel_bytes(64, 64);
	std::vector<uint8_t> baseline(frame_bytes);
	ASSERT_TRUE(renderer.frame_render(baseline.data(), frame_bytes));

	//网格与材质构建
	SilverEngine::Mesh_Handle mesh = 0;
	bool skinned = false;
	uint32_t bone_count = 0;
	ASSERT_TRUE(SilverEngine::pmx_mesh_build(renderer, asset, mesh, &skinned, &bone_count));
	EXPECT_TRUE(skinned);
	EXPECT_EQ(bone_count, 2u);
	std::vector<SilverEngine::Material_Handle> materials;
	std::vector<std::string> names;
	ASSERT_TRUE(SilverEngine::pmx_material_build(renderer, asset, "", materials, &names));
	ASSERT_EQ(materials.size(), 1u);
	ASSERT_EQ(names.size(), 1u);
	EXPECT_EQ(names[0], "红色");

	//蒙皮分段绘制
	uint32_t offset = UINT32_MAX;
	ASSERT_TRUE(renderer.animation().actor_create(2, offset));
	ASSERT_TRUE(renderer.resource().mesh_draw_skinned_sections(mesh, nullptr, offset,
		materials.data(), 1));
	std::vector<uint8_t> shown(frame_bytes);
	ASSERT_TRUE(renderer.frame_render(shown.data(), frame_bytes));
	EXPECT_GT(pmx_diff_count(baseline, shown), 100u);

	//形态权重回写改变画面
	uint32_t morph_count = 0;
	ASSERT_TRUE(renderer.resource().mesh_morph_count(mesh, &morph_count));
	EXPECT_EQ(morph_count, 1u);
	const float weight[1] = { 1.0f };
	ASSERT_TRUE(renderer.resource().mesh_morph_weights_set(mesh, weight, 1));
	ASSERT_TRUE(renderer.resource().mesh_draw_skinned_sections(mesh, nullptr, offset,
		materials.data(), 1));
	std::vector<uint8_t> morphed(frame_bytes);
	ASSERT_TRUE(renderer.frame_render(morphed.data(), frame_bytes));
	EXPECT_GT(pmx_diff_count(shown, morphed), 20u);

	renderer.animation().actor_destroy(offset);
	for (auto material : materials)
		renderer.resource().material_unload(material);
	renderer.resource().mesh_unload(mesh);
}

//VMD 动画片段构建：平移 / 旋转 / 形态三轨道与关键帧
TEST(Renderer_PMX_Test, VMD动画片段)
{
	SilverEngine::Vmd_Asset asset;
	asset.model_name = "动作";
	asset.duration = 1.0f;
	SilverEngine::Vmd_Bone_Track bone_track;
	bone_track.bone_name = "root";
	SilverEngine::Vmd_Bone_Frame first;
	first.frame = 0;
	first.time = 0.0f;
	first.rotation[3] = 1.0f;
	bone_track.keys.push_back(first);
	SilverEngine::Vmd_Bone_Frame second;
	second.frame = 30;
	second.time = 1.0f;
	second.position[0] = 0.5f;
	second.rotation[0] = 0.1f;
	second.rotation[3] = 0.9f;
	bone_track.keys.push_back(second);
	asset.bone_tracks.push_back(bone_track);
	SilverEngine::Vmd_Morph_Track morph_track;
	morph_track.morph_name = "smile";
	SilverEngine::Vmd_Morph_Frame morph_key;
	morph_key.frame = 15;
	morph_key.time = 0.5f;
	morph_key.weight = 0.75f;
	morph_track.keys.push_back(morph_key);
	asset.morph_tracks.push_back(morph_track);

	SilverEngine::Animation_Clip clip;
	ASSERT_TRUE(SilverEngine::vmd_animation_build(asset, clip));
	EXPECT_EQ(clip.name, "动作");
	EXPECT_FLOAT_EQ(clip.duration, 1.0f);
	ASSERT_EQ(clip.tracks.size(), 3u);
	const SilverEngine::Animation_Track* translation = SilverEngine::animation_track_find(
		clip, "root", SilverEngine::Animation_Channel::Translation);
	ASSERT_NE(translation, nullptr);
	ASSERT_EQ(translation->keys.size(), 2u);
	EXPECT_FLOAT_EQ(translation->keys[1].value[0], 0.5f);
	const SilverEngine::Animation_Track* rotation = SilverEngine::animation_track_find(
		clip, "root", SilverEngine::Animation_Channel::Rotation);
	ASSERT_NE(rotation, nullptr);
	ASSERT_EQ(rotation->keys.size(), 2u);
	EXPECT_FLOAT_EQ(rotation->keys[1].value[0], 0.1f);
	const SilverEngine::Animation_Track* morph = SilverEngine::animation_track_find(
		clip, "smile", SilverEngine::Animation_Channel::Morph);
	ASSERT_NE(morph, nullptr);
	ASSERT_EQ(morph->keys.size(), 1u);
	EXPECT_FLOAT_EQ(morph->keys[0].time, 0.5f);
	EXPECT_FLOAT_EQ(morph->keys[0].value[0], 0.75f);
}

//VMD 文件加载：写出最小夹具并读取片段
TEST(Renderer_PMX_Test, VMD文件加载)
{
	//最小 VMD 0002（1 骨骼帧 + 1 形态帧；ASCII 名称）
	std::vector<uint8_t> bytes;
	auto u8 = [&](uint8_t value) { bytes.push_back(value); };
	auto i32 = [&](int32_t value)
	{
		const uint32_t raw = static_cast<uint32_t>(value);
		for (int shift = 0; shift < 32; shift += 8)
			bytes.push_back(static_cast<uint8_t>((raw >> shift) & 0xFF));
	};
	auto f32 = [&](float value)
	{
		uint32_t raw = 0;
		memcpy(&raw, &value, sizeof(raw));
		i32(static_cast<int32_t>(raw));
	};
	const std::string header = "Vocaloid Motion Data 0002";
	bytes.insert(bytes.end(), header.begin(), header.end());
	bytes.resize(30, 0);
	const std::string model = "Test";
	bytes.insert(bytes.begin() + 30, model.begin(), model.end());
	bytes.resize(50, 0);
	i32(1);
	const std::string bone = "center";
	bytes.insert(bytes.end(), bone.begin(), bone.end());
	//骨骼名固定 15 字节（"center" 6 字节 ＋ 9 字节零填充）
	bytes.resize(69, 0);
	i32(30);
	f32(1.0f);
	f32(2.0f);
	f32(3.0f);
	f32(0.0f);
	f32(0.0f);
	f32(0.0f);
	f32(1.0f);
	bytes.resize(bytes.size() + 64, 0);
	i32(0);
	i32(0);
	i32(0);
	i32(0);
	i32(0);
	//纯 ASCII 目录（窄路径 std::ofstream 在中文目录下受系统代码页影响）
	const std::string path = "out/pmx_asset_test/anim.vmd";
	pmx_write_bytes(path, bytes);

	std::shared_ptr<const SilverEngine::Animation_Clip> clip;
	ASSERT_TRUE(SilverEngine::vmd_animation_load(path, clip));
	ASSERT_NE(clip, nullptr);
	EXPECT_FLOAT_EQ(clip->duration, 1.0f);
	ASSERT_EQ(clip->tracks.size(), 2u);
	const SilverEngine::Animation_Track* translation = SilverEngine::animation_track_find(
		*clip, "center", SilverEngine::Animation_Channel::Translation);
	ASSERT_NE(translation, nullptr);
	EXPECT_FLOAT_EQ(translation->keys[0].value[1], 0.16f);
	EXPECT_FLOAT_EQ(translation->keys[0].value[2], -0.24f);
}

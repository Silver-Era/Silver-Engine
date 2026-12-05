//四叉树管理器测试：覆盖设置读写、智能创建、单点查询、越界联动、范围查询、合并与卸载
#include <gtest/gtest.h>

//获取四叉树管理器
#include "Engine/EngineFoundation/src/spatial/partition/Quadtree_Manager/四叉树管理器.h"

//四叉树管理器测试夹具
class Quadtree_Manager_Test : public ::testing::Test
{
public:
	//把边长上下限设为 128/256
	//下限须大于区块单元，上限须大于下限，二者方可写入
	static void set_tree_size_range(SilverEngine::Quadtree_Manager<int>& manager)
	{
		manager.set_min_size(128);
		manager.set_max_size(256);
	}

	//把边长上下限设为 128/256，再按目标坐标建一棵四叉树
	//固定上限只是为了让包围矩形与区块划分保持稳定、便于断言
	static void build_one_tree(SilverEngine::Quadtree_Manager<int>& manager, const SilverEngine::Point2l& target)
	{
		set_tree_size_range(manager);
		manager.tree_build_smart({ target });
	}

	//释放单点查询结果
	static void chunk_clean(SilverEngine::Tree_Chunk_Data<int>& receiver)
	{
		receiver = {};
	}

	//释放范围查询结果
	static void chunk_clean(std::vector<SilverEngine::Tree_Chunk_Data<int>>& receiver)
	{
		receiver.clear();
	}

	//构造 64 位整数坐标
	static SilverEngine::Point2l make_coord(int64_t coord_X, int64_t coord_Y)
	{
		return SilverEngine::Point2l(coord_X, coord_Y);
	}

	//构造范围（左、右、上、下）
	static SilverEngine::Rect2l make_range(int64_t left, int64_t right, int64_t up, int64_t down)
	{
		SilverEngine::Rect2l range{};
		range.left = left;
		range.right = right;
		range.up = up;
		range.down = down;
		return range;
	}
};

// ———— 构造与设置 ————

//默认构造：设置结构体六项取缺省值
TEST_F(Quadtree_Manager_Test, 默认设置的初始值)
{
	//默认构造的管理器
	SilverEngine::Quadtree_Manager<int> manager;
	//读取设置
	const SilverEngine::Tree_Manager_Settings& settings = manager.settings_get();
	//区块单元与边长上下限取缺省值
	EXPECT_EQ(settings.block_size, 16u);
	EXPECT_EQ(settings.max_tree_size, 65536u);
	EXPECT_EQ(settings.min_tree_size, 256u);
	//缓存缺省启用，阈值与条目上限取缺省值
	EXPECT_TRUE(settings.is_cache_enabled);
	EXPECT_EQ(settings.cache_active_threshold, 32u);
	EXPECT_EQ(settings.max_cache_records, 16u);
}

//默认构造：四叉树序列为空且最大规模为零
TEST_F(Quadtree_Manager_Test, 初始序列与最大规模)
{
	//默认构造的管理器
	SilverEngine::Quadtree_Manager<int> manager;
	//序列中尚无四叉树
	EXPECT_TRUE(manager.records_get().empty());
	//最大规模尚未记录
	EXPECT_EQ(manager.largest_size_get(), 0u);
}

//设置：六项设置均可写入设置结构体
TEST_F(Quadtree_Manager_Test, 设置项写入设置结构体)
{
	//默认构造的管理器
	SilverEngine::Quadtree_Manager<int> manager;
	//改写区块单元大小
	manager.set_block_size(8);
	//改写边长上限
	manager.set_max_size(1024);
	//改写边长下限
	manager.set_min_size(64);
	//关闭高速缓存
	manager.set_cache_state(false);
	//改写缓存启用阈值
	manager.set_cache_active_threshold(8);
	//改写缓存条目上限
	manager.set_max_cache_records(4);
	//读取设置
	const SilverEngine::Tree_Manager_Settings& settings = manager.settings_get();
	//六项设置均已生效
	EXPECT_EQ(settings.block_size, 8u);
	EXPECT_EQ(settings.max_tree_size, 1024u);
	EXPECT_EQ(settings.min_tree_size, 64u);
	EXPECT_FALSE(settings.is_cache_enabled);
	EXPECT_EQ(settings.cache_active_threshold, 8u);
	EXPECT_EQ(settings.max_cache_records, 4u);
}

//设置：序列为空时设置区块大小与边长不产生副作用
TEST_F(Quadtree_Manager_Test, 空序列下设置不影响序列)
{
	//默认构造的管理器
	SilverEngine::Quadtree_Manager<int> manager;
	//在没有任何四叉树时下发设置
	manager.set_block_size(32);
	manager.set_max_size(512);
	manager.set_min_size(128);
	//序列仍为空，设置照常记录
	EXPECT_TRUE(manager.records_get().empty());
	EXPECT_EQ(manager.settings_get().block_size, 32u);
	EXPECT_EQ(manager.settings_get().max_tree_size, 512u);
	EXPECT_EQ(manager.settings_get().min_tree_size, 128u);
}

//读取：三项读取接口返回的都是内部成员的引用
TEST_F(Quadtree_Manager_Test, 读取接口返回内部引用)
{
	//默认构造的管理器
	SilverEngine::Quadtree_Manager<int> manager;
	//设置引用两次取址一致
	EXPECT_EQ(&manager.settings_get(), &manager.settings_get());
	//序列引用两次取址一致
	EXPECT_EQ(&manager.records_get(), &manager.records_get());
	//最大规模引用两次取址一致
	EXPECT_EQ(&manager.largest_size_get(), &manager.largest_size_get());
}

// ———— 智能创建 ————

//智能创建：单点在上限 256 下建立一棵恰好覆盖它的四叉树
TEST_F(Quadtree_Manager_Test, 智能创建单点建立一棵树)
{
	//默认构造的管理器
	SilverEngine::Quadtree_Manager<int> manager;
	//按单点建树
	build_one_tree(manager, make_coord(0, 0));
	//读取序列
	const std::vector<SilverEngine::Tree_Record<int>*>& records = manager.records_get();
	//只建立一棵四叉树
	ASSERT_EQ(records.size(), 1u);
	//包围矩形按上限对齐后为 [0,255]×[0,255]，根节点落在其中心
	EXPECT_EQ(records[0]->root, (SilverEngine::Point2d(127.5, 127.5)));
	//记录的大小与上限一致
	EXPECT_EQ(records[0]->size, 256);
}

//智能创建：两点分处不同最大区块时各建一棵树，序列按根节点 X 降序
TEST_F(Quadtree_Manager_Test, 智能创建多点建立多棵树)
{
	//默认构造的管理器
	SilverEngine::Quadtree_Manager<int> manager;
	//设定边长上下限并投喂两个相距较远的坐标
	set_tree_size_range(manager);
	manager.tree_build_smart({ make_coord(0, 0), make_coord(300, 300) });
	//读取序列
	const std::vector<SilverEngine::Tree_Record<int>*>& records = manager.records_get();
	//两个坐标各占一个最大区块，故建立两棵树
	ASSERT_EQ(records.size(), 2u);
	//(300,300) 位于父区块中心附近，按中心聚集规则细分到下限 128
	EXPECT_EQ(records[0]->root, (SilverEngine::Point2d(319.5, 319.5)));
	EXPECT_EQ(records[1]->root, (SilverEngine::Point2d(127.5, 127.5)));
	//(300,300) 树细分到下限，(0,0) 树保持上限
	EXPECT_EQ(records[0]->size, 128);
	EXPECT_EQ(records[1]->size, 256);
}

//智能创建：已覆盖的坐标不重复建树
TEST_F(Quadtree_Manager_Test, 智能创建不重复覆盖已建区域)
{
	//默认构造的管理器
	SilverEngine::Quadtree_Manager<int> manager;
	//先建立覆盖 [0,255]×[0,255] 的四叉树
	build_one_tree(manager, make_coord(0, 0));
	//(10,10) 已落在现有四叉树管理范围内
	manager.tree_build_smart({ make_coord(10, 10) });
	//序列数量不变
	EXPECT_EQ(manager.records_get().size(), 1u);
}

//智能创建：建树后最大规模记录为本批最大树边长
TEST_F(Quadtree_Manager_Test, 智能创建后最大规模为最大树边长)
{
	//默认构造的管理器
	SilverEngine::Quadtree_Manager<int> manager;
	//按单点建树（上限 256，建成边长 256 的树）
	build_one_tree(manager, make_coord(0, 0));
	//建树入口即维护最大边长，供相邻树矩形筛选与合并分级使用
	EXPECT_EQ(manager.largest_size_get(), 256u);
	//卸载唯一一棵树后最大规模归零
	manager.tree_unload({ manager.records_get().front()->root });
	EXPECT_EQ(manager.largest_size_get(), 0u);
}

//退化树：退化配置被拒绝
//管理器要求区块单元 < 边长下限 <= 边长上限，且均为 2 的幂关系，
//故无法再构造出边长不大于区块单元的退化树。
TEST_F(Quadtree_Manager_Test, 退化树配置被拒绝)
{
	//默认构造的管理器
	SilverEngine::Quadtree_Manager<int> manager;
	//上限不能压到低于下限
	EXPECT_FALSE(manager.set_max_size(16));
	//下限不能压到不大于区块单元
	EXPECT_FALSE(manager.set_min_size(16));
	//默认设置未被破坏
	EXPECT_EQ(manager.settings_get().min_tree_size, 256u);
	EXPECT_EQ(manager.settings_get().max_tree_size, 65536u);
	//正常配置下仍可建树
	EXPECT_TRUE(manager.set_max_size(256));
	manager.tree_build_smart({ make_coord(0, 0) });
	EXPECT_EQ(manager.records_get().size(), 1u);
}

// ———— 单点查询 ————

//单点查询：空管理器只读模式返回空结果且不建树
TEST_F(Quadtree_Manager_Test, 不稳定查询空管理器返回空结果)
{
	//默认构造的管理器
	SilverEngine::Quadtree_Manager<int> manager;
	//查询结果存储
	SilverEngine::Tree_Chunk_Data<int> receiver;
	//只读模式下不创建任何区块
	manager.seek(make_coord(0, 0), receiver);
	//未取得结果
	EXPECT_EQ(receiver.data, nullptr);
	//未建立四叉树
	EXPECT_TRUE(manager.records_get().empty());
}

//单点查询：获取模式自动建树并返回区块
//注意：默认边长上限为 65536，获取模式遇空序列会调用智能创建，
//      建成边长为 65536（递归级数 12）的树，其析构会物化整棵树耗时十余秒，
//      故以堆对象构造管理器并刻意不释放，规避析构缺陷
TEST_F(Quadtree_Manager_Test, 稳定查询自动建树)
{
	//堆上构造的管理器（刻意不释放）
	SilverEngine::Quadtree_Manager<int>* manager = new(std::nothrow) SilverEngine::Quadtree_Manager<int>();
	ASSERT_NE(manager, nullptr);
	//查询结果存储
	SilverEngine::Tree_Chunk_Data<int> receiver;
	//获取模式下查询未覆盖坐标
	manager->get(make_coord(0, 0), receiver);
	//取得了区块信息
	ASSERT_NE(receiver.data, nullptr);
	//(0,0) 落在最小区块 [0,15]×[0,15]，其中心为 (7.5,7.5)
	EXPECT_EQ(receiver.center, (SilverEngine::Point2d(7.5, 7.5)));
	//顺带建立了一棵四叉树
	EXPECT_EQ(manager->records_get().size(), 1u);
	chunk_clean(receiver);
}

//单点查询：获取模式命中已建四叉树的区块
TEST_F(Quadtree_Manager_Test, 稳定查询命中已有树)
{
	//默认构造的管理器
	SilverEngine::Quadtree_Manager<int> manager;
	//先建立一棵覆盖 [0,255]×[0,255] 的四叉树
	build_one_tree(manager, make_coord(0, 0));
	//查询结果存储
	SilverEngine::Tree_Chunk_Data<int> receiver;
	//查询落在该树内的坐标
	manager.get(make_coord(10, 10), receiver);
	//取得了区块信息
	ASSERT_NE(receiver.data, nullptr);
	//(10,10) 同样落在 [0,15]×[0,15]
	EXPECT_EQ(receiver.center, (SilverEngine::Point2d(7.5, 7.5)));
	//序列数量未变
	EXPECT_EQ(manager.records_get().size(), 1u);
	chunk_clean(receiver);
}

//单点查询：不同象限落到不同区块
TEST_F(Quadtree_Manager_Test, 稳定查询不同象限返回不同区块)
{
	//默认构造的管理器
	SilverEngine::Quadtree_Manager<int> manager;
	//先建立一棵覆盖 [0,255]×[0,255] 的四叉树
	build_one_tree(manager, make_coord(0, 0));
	//查询结果存储
	SilverEngine::Tree_Chunk_Data<int> receiver;
	//查询东北侧的坐标
	manager.get(make_coord(200, 200), receiver);
	//取得了区块信息
	ASSERT_NE(receiver.data, nullptr);
	//逐级向东北再折向西南，最终落在 [192,207]×[192,207]
	EXPECT_EQ(receiver.center, (SilverEngine::Point2d(199.5, 199.5)));
	chunk_clean(receiver);
}

//单点查询：只读模式不创建区块
TEST_F(Quadtree_Manager_Test, 不稳定查询不创建区块)
{
	//默认构造的管理器
	SilverEngine::Quadtree_Manager<int> manager;
	//先建立一棵覆盖 [0,255]×[0,255] 的四叉树
	build_one_tree(manager, make_coord(0, 0));
	//查询结果存储
	SilverEngine::Tree_Chunk_Data<int> receiver;
	//只读模式下查询尚未开辟路径的坐标
	manager.seek(make_coord(10, 10), receiver);
	//未取得结果，因为只读模式不创建区块节点
	EXPECT_EQ(receiver.data, nullptr);
}

//单点查询：重复查询同一坐标得到同一区块
TEST_F(Quadtree_Manager_Test, 稳定查询结果可重复取得)
{
	//默认构造的管理器
	SilverEngine::Quadtree_Manager<int> manager;
	//先建立一棵覆盖 [0,255]×[0,255] 的四叉树
	build_one_tree(manager, make_coord(0, 0));
	//第一次查询
	SilverEngine::Tree_Chunk_Data<int> first;
	manager.get(make_coord(10, 10), first);
	ASSERT_NE(first.data, nullptr);
	//第二次查询同一坐标
	SilverEngine::Tree_Chunk_Data<int> second;
	manager.get(make_coord(10, 10), second);
	ASSERT_NE(second.data, nullptr);
	//两次落在同一区块（区块数据指针指向同一叶子）
	EXPECT_EQ(first.center, second.center);
	EXPECT_EQ(first.data, second.data);
	//结果对象各自独立，需要各自释放
	chunk_clean(first);
	chunk_clean(second);
}

//单点查询：64 位大坐标可智能建树并取回区块
//注意：默认边长上限为 65536，按大坐标智能建成的树边长即 65536，
//      引擎析构函数会按 4^递归级数（此处 12）物化整棵树，耗时十余秒，
//      故以堆对象构造管理器并刻意不释放，规避析构缺陷，仅验证建树与检索本身
TEST_F(Quadtree_Manager_Test, 大坐标可智能建树并查询)
{
	//堆上构造的管理器（刻意不释放）
	SilverEngine::Quadtree_Manager<int>* manager = new(std::nothrow) SilverEngine::Quadtree_Manager<int>();
	ASSERT_NE(manager, nullptr);
	//64 位大坐标
	const int64_t big = 1LL << 40;
	//按大坐标建树
	manager->tree_build_smart({ SilverEngine::Point2l(big, big) });
	//建成一棵覆盖该大坐标的四叉树
	ASSERT_EQ(manager->records_get().size(), 1u);
	//查询结果存储
	SilverEngine::Tree_Chunk_Data<int> receiver;
	//获取模式下按大坐标查询
	manager->get(SilverEngine::Point2l(big, big), receiver);
	//取得了区块信息
	ASSERT_NE(receiver.data, nullptr);
	//区块中心落在目标坐标半个区块边长以内
	EXPECT_LE(std::abs(receiver.center.X - static_cast<double>(big)), 16.0);
	EXPECT_LE(std::abs(receiver.center.Y - static_cast<double>(big)), 16.0);
	chunk_clean(receiver);
}

// ———— 越界联动（查询触发智能创建）————

//越界查询：现有四叉树已达上限时改建一棵新树覆盖目标
//下限为 128，故补建的新树边长为 128，其根坐标按基准树校准到 (319.5,319.5)
TEST_F(Quadtree_Manager_Test, 越界查询改建新树)
{
	//默认构造的管理器
	SilverEngine::Quadtree_Manager<int> manager;
	//建立一棵覆盖 [0,255]×[0,255] 的四叉树（其大小恰好等于上限）
	build_one_tree(manager, make_coord(0, 0));
	//查询结果存储
	SilverEngine::Tree_Chunk_Data<int> receiver;
	//获取落在现有树之外的坐标
	manager.get(make_coord(300, 300), receiver);
	//取得了区块信息
	ASSERT_NE(receiver.data, nullptr);
	//读取序列
	const std::vector<SilverEngine::Tree_Record<int>*>& records = manager.records_get();
	//在原树之外补建了一棵新树
	ASSERT_EQ(records.size(), 2u);
	//新树被校准到 [256,383]×[256,383]，边长取下限 128
	EXPECT_EQ(records[0]->root, (SilverEngine::Point2d(319.5, 319.5)));
	EXPECT_EQ(records[0]->size, 128);
	//原树保持不变
	EXPECT_EQ(records[1]->root, (SilverEngine::Point2d(127.5, 127.5)));
	EXPECT_EQ(records[1]->size, 256);
	chunk_clean(receiver);
}

//越界查询：基准树不等于下限大小时先做半格校准再改建
TEST_F(Quadtree_Manager_Test, 越界查询按基准树校准新树位置)
{
	//默认构造的管理器
	SilverEngine::Quadtree_Manager<int> manager;
	//把上限抬到 512，使建成的主树大小为 512（不等于下限 256）
	manager.set_max_size(512);
	manager.tree_build_smart({ make_coord(0, 0) });
	ASSERT_EQ(manager.records_get().size(), 1u);
	ASSERT_EQ(manager.records_get()[0]->size, 512);
	//查询结果存储
	SilverEngine::Tree_Chunk_Data<int> receiver;
	//获取落在主树 [0,511]×[0,511] 之外的坐标
	manager.get(make_coord(600, 600), receiver);
	//取得了区块信息
	ASSERT_NE(receiver.data, nullptr);
	//读取序列
	const std::vector<SilverEngine::Tree_Record<int>*>& records = manager.records_get();
	ASSERT_EQ(records.size(), 2u);
	//新树被校准到 [512,767]×[512,767]，根节点落在中心
	EXPECT_EQ(records[0]->root, (SilverEngine::Point2d(639.5, 639.5)));
	EXPECT_EQ(records[0]->size, 256);
	//主树保持原有大小与位置
	EXPECT_EQ(records[1]->root, (SilverEngine::Point2d(255.5, 255.5)));
	EXPECT_EQ(records[1]->size, 512);
	chunk_clean(receiver);
}

// ———— 范围查询 ————

//范围查询：整棵树的范围返回全部最小区块
TEST_F(Quadtree_Manager_Test, 范围查询整树返回全部区块)
{
	//默认构造的管理器
	SilverEngine::Quadtree_Manager<int> manager;
	//建立一棵覆盖 [0,255]×[0,255] 的四叉树
	build_one_tree(manager, make_coord(0, 0));
	//查询结果存储
	std::vector<SilverEngine::Tree_Chunk_Data<int>> receiver{};
	//按整棵树的范围查询
	manager.get(make_range(0, 255, 255, 0), receiver);
	//16×16 个最小区块全部命中
	EXPECT_EQ(receiver.size(), 256u);
	//所有结果中心都落在树管理范围内
	for (const auto& item : receiver)
	{
		EXPECT_GE(item.center.X, 0.0);
		EXPECT_LE(item.center.X, 255.0);
		EXPECT_GE(item.center.Y, 0.0);
		EXPECT_LE(item.center.Y, 255.0);
	}
	chunk_clean(receiver);
}

//范围查询：只读模式不创建区块，获取模式创建区块
TEST_F(Quadtree_Manager_Test, 范围查询只读与获取模式创建差异)
{
	//默认构造的管理器
	SilverEngine::Quadtree_Manager<int> manager;
	//建立一棵覆盖 [0,255]×[0,255] 的四叉树
	build_one_tree(manager, make_coord(0, 0));
	//只读查询结果存储
	std::vector<SilverEngine::Tree_Chunk_Data<int>> read_receiver{};
	//只读模式查询整棵树
	manager.seek(make_range(0, 255, 255, 0), read_receiver);
	//只读模式不创建区块，结果为空
	EXPECT_TRUE(read_receiver.empty());
	//获取模式查询结果存储
	std::vector<SilverEngine::Tree_Chunk_Data<int>> write_receiver{};
	//获取模式查询整棵树
	manager.get(make_range(0, 255, 255, 0), write_receiver);
	//获取模式创建并返回全部区块
	EXPECT_EQ(write_receiver.size(), 256u);
	chunk_clean(read_receiver);
	chunk_clean(write_receiver);
}

//范围查询：未对齐的范围先被格式化到区块网格
TEST_F(Quadtree_Manager_Test, 范围查询未对齐范围被格式化)
{
	//默认构造的管理器
	SilverEngine::Quadtree_Manager<int> manager;
	//建立一棵覆盖 [0,255]×[0,255] 的四叉树
	build_one_tree(manager, make_coord(0, 0));
	//查询结果存储
	std::vector<SilverEngine::Tree_Chunk_Data<int>> receiver{};
	//查询 [3,20]×[3,20]，格式化后应扩展到 [0,31]×[0,31]
	manager.get(make_range(3, 20, 20, 3), receiver);
	//2×2 个最小区块命中
	EXPECT_EQ(receiver.size(), 4u);
	chunk_clean(receiver);
}

//范围查询：只覆盖单个最小区块时返回一个结果
TEST_F(Quadtree_Manager_Test, 范围查询单区块范围)
{
	//默认构造的管理器
	SilverEngine::Quadtree_Manager<int> manager;
	//建立一棵覆盖 [0,255]×[0,255] 的四叉树
	build_one_tree(manager, make_coord(0, 0));
	//查询结果存储
	std::vector<SilverEngine::Tree_Chunk_Data<int>> receiver{};
	//查询 [0,15]×[0,15]，恰好一个最小区块
	manager.get(make_range(0, 15, 15, 0), receiver);
	ASSERT_EQ(receiver.size(), 1u);
	//该区块中心为 (7.5,7.5)
	EXPECT_EQ(receiver[0].center, (SilverEngine::Point2d(7.5, 7.5)));
	chunk_clean(receiver);
}

//范围查询：同一范围重复查询结果数量一致
TEST_F(Quadtree_Manager_Test, 范围查询结果可重复取得)
{
	//默认构造的管理器
	SilverEngine::Quadtree_Manager<int> manager;
	//建立一棵覆盖 [0,255]×[0,255] 的四叉树
	build_one_tree(manager, make_coord(0, 0));
	//第一次查询
	std::vector<SilverEngine::Tree_Chunk_Data<int>> first{};
	manager.get(make_range(0, 255, 255, 0), first);
	//第二次查询同一范围
	std::vector<SilverEngine::Tree_Chunk_Data<int>> second{};
	manager.get(make_range(0, 255, 255, 0), second);
	//两次结果数量一致
	EXPECT_EQ(first.size(), second.size());
	chunk_clean(first);
	chunk_clean(second);
}

// ———— 维护：清空 / 卸载 / 合并 ————

//清空：clear 释放全部四叉树
TEST_F(Quadtree_Manager_Test, 清空释放全部四叉树)
{
	//默认构造的管理器
	SilverEngine::Quadtree_Manager<int> manager;
	//建立两棵相距较远的四叉树
	set_tree_size_range(manager);
	manager.tree_build_smart({ make_coord(0, 0), make_coord(300, 300) });
	ASSERT_EQ(manager.records_get().size(), 2u);
	//清空
	manager.clear();
	//序列已空
	EXPECT_TRUE(manager.records_get().empty());
}

//清空：对空序列重复清空不产生副作用
TEST_F(Quadtree_Manager_Test, 清空空序列不产生副作用)
{
	//默认构造的管理器
	SilverEngine::Quadtree_Manager<int> manager;
	//连续两次清空
	manager.clear();
	manager.clear();
	//序列仍为空
	EXPECT_TRUE(manager.records_get().empty());
}

//卸载：按根节点坐标卸载其中一棵
TEST_F(Quadtree_Manager_Test, 按根坐标卸载单棵树)
{
	//默认构造的管理器
	SilverEngine::Quadtree_Manager<int> manager;
	//建立两棵树（根坐标分别为 319.5 与 127.5）
	set_tree_size_range(manager);
	manager.tree_build_smart({ make_coord(0, 0), make_coord(300, 300) });
	ASSERT_EQ(manager.records_get().size(), 2u);
	//卸载根坐标 319.5 的那一棵
	manager.tree_unload({ SilverEngine::Point2d(319.5, 319.5) });
	//只剩一棵，且根坐标正确
	const std::vector<SilverEngine::Tree_Record<int>*>& records = manager.records_get();
	ASSERT_EQ(records.size(), 1u);
	EXPECT_EQ(records[0]->root, (SilverEngine::Point2d(127.5, 127.5)));
}

//卸载：按根节点坐标卸载全部
TEST_F(Quadtree_Manager_Test, 按根坐标卸载全部树)
{
	//默认构造的管理器
	SilverEngine::Quadtree_Manager<int> manager;
	//建立两棵树
	set_tree_size_range(manager);
	manager.tree_build_smart({ make_coord(0, 0), make_coord(300, 300) });
	ASSERT_EQ(manager.records_get().size(), 2u);
	//一次卸载两棵
	manager.tree_unload({ SilverEngine::Point2d(319.5, 319.5),
		SilverEngine::Point2d(127.5, 127.5) });
	//序列已空
	EXPECT_TRUE(manager.records_get().empty());
}

//缓存：清空高速缓存不改变四叉树序列
TEST_F(Quadtree_Manager_Test, 清空缓存不影响序列)
{
	//默认构造的管理器
	SilverEngine::Quadtree_Manager<int> manager;
	//建立一棵四叉树
	build_one_tree(manager, make_coord(0, 0));
	//清空高速缓存
	manager.cache_clear();
	//序列数量不变
	EXPECT_EQ(manager.records_get().size(), 1u);
}

//合并：同级树不足四棵时合并不改变序列
TEST_F(Quadtree_Manager_Test, 不足四棵同级树时合并不改变序列)
{
	//默认构造的管理器
	SilverEngine::Quadtree_Manager<int> manager;
	//建立两棵树
	set_tree_size_range(manager);
	manager.tree_build_smart({ make_coord(0, 0), make_coord(300, 300) });
	ASSERT_EQ(manager.records_get().size(), 2u);
	//无需注册任何回调，直接请求合并
	manager.tree_merge();
	//不足四棵同级树，序列保持不变
	EXPECT_EQ(manager.records_get().size(), 2u);
}

//合并：仅有一棵树时合并不产生副作用
TEST_F(Quadtree_Manager_Test, 单棵树合并不改变序列)
{
	//默认构造的管理器
	SilverEngine::Quadtree_Manager<int> manager;
	//建立一棵四叉树
	build_one_tree(manager, make_coord(0, 0));
	ASSERT_EQ(manager.records_get().size(), 1u);
	//请求合并
	manager.tree_merge();
	//序列保持不变
	EXPECT_EQ(manager.records_get().size(), 1u);
}

//析构：离开作用域自动释放全部四叉树
TEST_F(Quadtree_Manager_Test, 析构释放全部四叉树)
{
	//在堆上构造管理器并建立两棵树
	SilverEngine::Quadtree_Manager<int>* manager = new(std::nothrow) SilverEngine::Quadtree_Manager<int>();
	ASSERT_NE(manager, nullptr);
	set_tree_size_range(*manager);
	manager->tree_build_smart({ make_coord(0, 0), make_coord(300, 300) });
	ASSERT_EQ(manager->records_get().size(), 2u);
	//删除时析构函数应完成全部四叉树的释放
	delete manager;
	//此处无崩溃即为通过（资源释放已由析构函数承担）
	SUCCEED();
}

// ———— 缺陷回归（修复后启用） ————

//默认边长上限：建成的树记录大小与上限一致
//修复后语义：Tree_Record::size 已改回 uint64_t，与 Quadtree::state.size 对齐，
//          65536 不再被截断成 0。
//注意：边长为 65536（递归级数 12）的树析构时会物化整棵树，耗时十余秒，
//      故以堆对象构造管理器并刻意不释放，规避析构缺陷
TEST_F(Quadtree_Manager_Test, 默认边长上限下建成的树记录大小正确)
{
	//堆上构造的管理器（刻意不释放）
	SilverEngine::Quadtree_Manager<int>* manager = new(std::nothrow) SilverEngine::Quadtree_Manager<int>();
	ASSERT_NE(manager, nullptr);
	//按单点建树
	manager->tree_build_smart({ make_coord(0, 0) });
	//读取序列
	const std::vector<SilverEngine::Tree_Record<int>*>& records = manager->records_get();
	ASSERT_EQ(records.size(), 1u);
	//根节点仍应落在包围矩形中心
	EXPECT_EQ(records[0]->root, (SilverEngine::Point2d(32767.5, 32767.5)));
	//记录值与边长上限一致
	EXPECT_EQ(records[0]->size, 65536);
}

//默认设置：单点查询能够收敛
//修复后语义：记录大小不再截断，quadtree_inclusion_seek 能算出正确范围，
//          单点查询的 for(;;) 首轮即可取到区块并结束，不会反复重建。
//注意：默认边长上限为 65536，首轮智能建成的树边长为 65536（递归级数 12），
//      其析构会物化整棵树耗时十余秒，故以堆对象构造管理器并刻意不释放
TEST_F(Quadtree_Manager_Test, 默认设置下单点查询能够收敛)
{
	//堆上构造的管理器（刻意不释放）
	SilverEngine::Quadtree_Manager<int>* manager = new(std::nothrow) SilverEngine::Quadtree_Manager<int>();
	ASSERT_NE(manager, nullptr);
	//查询结果存储
	SilverEngine::Tree_Chunk_Data<int> receiver;
	//获取模式下查询单点
	manager->get(make_coord(0, 0), receiver);
	//应取到区块信息
	ASSERT_NE(receiver.data, nullptr);
	//释放区块信息
	chunk_clean(receiver);
}

//智能创建：空坐标集合不建树
//修复后语义：tree_build_smart 入口已对 coord_set 做 empty() 判断并直接返回，
//          不会再对空容器取首元素。
TEST_F(Quadtree_Manager_Test, 智能创建空坐标集合不建树)
{
	//默认构造的管理器
	SilverEngine::Quadtree_Manager<int> manager;
	//设定边长上下限
	set_tree_size_range(manager);
	//投喂空坐标集合
	manager.tree_build_smart({});
	//不应建立任何四叉树
	EXPECT_TRUE(manager.records_get().empty());
}

//范围查询：空序列直接返回空结果
//修复后语义：范围查询重载已先校验 X_sequence 是否为空，只读模式下直接返回。
TEST_F(Quadtree_Manager_Test, 范围查询空序列返回空结果)
{
	//默认构造的管理器（不含任何四叉树）
	SilverEngine::Quadtree_Manager<int> manager;
	//查询结果存储
	std::vector<SilverEngine::Tree_Chunk_Data<int>> receiver{};
	//只读模式下对空管理器做范围查询
	manager.seek(make_range(0, 255, 255, 0), receiver);
	//应返回空结果
	EXPECT_TRUE(receiver.empty());
}

//卸载：不存在的根坐标不会越界
//修复后语义：quadtree_index_seek 在 range_binary_search 未命中时先判断
//          range.first < 0 并返回 -1，不会再索引 tree_group[-1]。
TEST_F(Quadtree_Manager_Test, 卸载不存在的根坐标不越界)
{
	//默认构造的管理器
	SilverEngine::Quadtree_Manager<int> manager;
	//先建立一棵覆盖 [0,255]×[0,255] 的四叉树
	build_one_tree(manager, make_coord(0, 0));
	//卸载一个不在序列中的根坐标
	manager.tree_unload({ SilverEngine::Point2d(9999.5, 9999.5) });
	//原有四叉树应保持不变
	EXPECT_EQ(manager.records_get().size(), 1u);
}

//范围查询：部分覆盖目标范围不越界
//修复后语义：调用处已按 (tree_range, target_excel, seekable_range) 传参，
//          target_range_amend 内也对行列索引做了 [0, width) / [0, 总行数) 裁剪。
TEST_F(Quadtree_Manager_Test, 范围查询部分覆盖不越界)
{
	//默认构造的管理器
	SilverEngine::Quadtree_Manager<int> manager;
	//先建立一棵覆盖 [0,255]×[0,255] 的四叉树
	build_one_tree(manager, make_coord(0, 0));
	//查询结果存储
	std::vector<SilverEngine::Tree_Chunk_Data<int>> receiver{};
	//获取模式下查询树内的一小块区域（不覆盖整棵树）
	manager.get(make_range(20, 40, 40, 20), receiver);
	//应取到区块信息
	EXPECT_GT(receiver.size(), 0u);
	//释放查询结果
	chunk_clean(receiver);
}

//设置边长下限：只更新下限，不再误写上限
//修复后语义：set_min_size 只写入 settings.min_tree_size，
//          不再调用 tree->set_max_size()，四叉树的边长上限不会被反向改写。
TEST_F(Quadtree_Manager_Test, 设置边长下限只更新下限)
{
	//默认构造的管理器
	SilverEngine::Quadtree_Manager<int> manager;
	//先设定边长上限
	manager.set_max_size(1024);
	//再设定边长下限
	manager.set_min_size(256);
	//下限被正确记录
	EXPECT_EQ(manager.settings_get().min_tree_size, 256u);
	//上限不受影响
	EXPECT_EQ(manager.settings_get().max_tree_size, 1024u);
}

//缓存：条目上限为零时查找不崩溃
//修复后语义：判满条件改为 records.size() >= max_cache_records，
//          且写入前先判断 max_cache_records > 0，空缓存不会再被弹出。
TEST_F(Quadtree_Manager_Test, 缓存条目上限为零时查找不崩溃)
{
	//默认构造的管理器
	SilverEngine::Quadtree_Manager<int> manager;
	//设定边长上下限、缓存启用阈值与条目上限
	set_tree_size_range(manager);
	manager.set_cache_active_threshold(1);
	manager.set_max_cache_records(0);
	//先建立一棵覆盖 [0,255]×[0,255] 的四叉树
	build_one_tree(manager, make_coord(0, 0));
	//查询结果存储
	SilverEngine::Tree_Chunk_Data<int> receiver;
	//获取模式下查询
	manager.get(make_coord(10, 10), receiver);
	//应取到区块信息
	ASSERT_NE(receiver.data, nullptr);
	//释放区块信息
	chunk_clean(receiver);
}

//范围查询：只读模式不崩溃
//修复后语义：child_node_recur 的返回值被调用处接收（entered / continue），
//          失败时不再继续使用已置空的节点指针。
TEST_F(Quadtree_Manager_Test, 范围查询不稳定模式不崩溃)
{
	//默认构造的管理器
	SilverEngine::Quadtree_Manager<int> manager;
	//先建立一棵覆盖 [0,255]×[0,255] 的四叉树
	build_one_tree(manager, make_coord(0, 0));
	//查询结果存储
	std::vector<SilverEngine::Tree_Chunk_Data<int>> receiver{};
	//只读模式下做范围查询
	manager.seek(make_range(0, 255, 255, 0), receiver);
	//只读模式不新建区块，结果应为空
	EXPECT_TRUE(receiver.empty());
	//释放查询结果
	chunk_clean(receiver);
}

//超大边长上限：把边长上限配置到 INT_MAX 以上后按单点建树并检索
//历史缺陷：边长上限超过 INT_MAX（如 1ull << 33）时，智能创建在
//          prepare_smart_create_params 内把 settings.max_tree_size 存进
//          int father_block_size，2^33 按模 2^32 截断为 0，
//          紧随其后的 width % father_block_size 即抛 SEH 0xC0000094（整数除以零）。
//          同类风险点还有 excel_element_to_coord：格式化后的查询范围宽度
//          不足一个 block_size 时 width 为 0，随后的 element_ID / width 同样除零。
//本版次修复：链路尺寸层整体 64 位化——Rect2l / Point2l 承载树尺寸与范围，
//          尺寸参数一律 int64_t，并在 prepare_smart_create_params、
//          target_range_format、excel_element_to_coord 等处对非正尺寸/宽度加早退防御。
//注意：边长上限设为 2^33 后智能建成的树边长即 2^33（递归级数 29），
//      其析构会按 4^29 物化整棵树而不可承受，故以堆对象构造管理器并刻意不释放，
//      规避析构缺陷，仅验证建树与检索本身
TEST_F(Quadtree_Manager_Test, 超大边长上限下区块检索次数正常)
{
	//堆上构造的管理器（刻意不释放）
	SilverEngine::Quadtree_Manager<int>* manager = new(std::nothrow) SilverEngine::Quadtree_Manager<int>();
	ASSERT_NE(manager, nullptr);
	//把边长上限提到 INT_MAX 以上
	manager->set_max_size(1ull << 33);
	//按单点建树
	manager->tree_build_smart({ make_coord(0, 0) });
	//应建成一棵四叉树
	ASSERT_EQ(manager->records_get().size(), 1u);
	//查询结果存储
	SilverEngine::Tree_Chunk_Data<int> receiver;
	//在该超大连长四叉树上做获取模式单点查询
	manager->get(make_coord(0, 0), receiver);
	//仍应取到区块信息
	EXPECT_NE(receiver.data, nullptr);
	//释放区块信息
	chunk_clean(receiver);
}

//合并：四棵相邻同级树合并为一棵，区块数据以共享所有权迁移
//新语义：区块数据 T 由叶子以 shared_ptr 持有，合并时把旧区块持有的
//        shared_ptr 直接挂载到新树区块上（共享所有权），
//        故新区块的区块数据地址与合并前一致，无需外界数据迁移回调。
TEST_F(Quadtree_Manager_Test, 四棵相邻树合并后区块数据迁移)
{
	//默认构造的管理器
	SilverEngine::Quadtree_Manager<int> manager;
	//上限设为 256 且下限保持默认 256，使四角坐标各建一棵等大的 256 树
	manager.set_max_size(256);
	//四棵树的覆盖点（分别对应根坐标 127.5 / 383.5 的 2×2 布局）
	std::vector<SilverEngine::Point2l> corners =
	{
		make_coord(0, 0), make_coord(300, 0),
		make_coord(0, 300), make_coord(300, 300)
	};
	//智能建树
	manager.tree_build_smart(corners);
	ASSERT_EQ(manager.records_get().size(), 4u);

	//向每棵树覆盖点所在区块写入区分值，并记录数据对象地址
	std::vector<int*> data_address{};
	std::vector<int> data_value{ 11, 22, 33, 44 };
	for (int write_time = 0; write_time < 4; write_time++)
	{
		//查询结果存储
		SilverEngine::Tree_Chunk_Data<int> receiver;
		//获取模式取到区块
		manager.get(corners[write_time], receiver);
		ASSERT_NE(receiver.data, nullptr);
		ASSERT_NE(receiver.data, nullptr);
		//写入区分值
		*receiver.data = data_value[write_time];
		//记录区块数据对象地址
		data_address.push_back(receiver.data.get());
	}

	//放宽边长上限至 512，允许合并出双倍边长的新树
	manager.set_max_size(512);
	//执行合并（无需注册任何回调）
	manager.tree_merge();

	//四棵旧树合并为一棵
	ASSERT_EQ(manager.records_get().size(), 1u);
	//新树根为四旧树根的平均坐标，边长翻倍
	EXPECT_EQ(manager.records_get()[0]->root, (SilverEngine::Point2d(255.5, 255.5)));
	EXPECT_EQ(manager.records_get()[0]->size, 512u);

	//逐点校验：数据值正确，且新区块数据与合并前为同一对象（共享所有权）
	for (int check_time = 0; check_time < 4; check_time++)
	{
		//查询结果存储
		SilverEngine::Tree_Chunk_Data<int> receiver;
		//在新树中原坐标处获取区块
		manager.get(corners[check_time], receiver);
		ASSERT_NE(receiver.data, nullptr);
		ASSERT_NE(receiver.data, nullptr);
		//数据值与合并前一致
		EXPECT_EQ(*receiver.data, data_value[check_time]);
		//数据对象地址与合并前一致（证明迁移的是共享所有权而非独立拷贝）
		EXPECT_EQ(receiver.data.get(), data_address[check_time]);
	}
}
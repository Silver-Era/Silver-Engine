# 深研预研 · UI 界面系统

> 与 [深研规划-UI-界面系统.md](深研规划-UI-界面系统.md) 同步维护；每轮记录「开发内容 / 当前源码实现 / 预计修改方式」。

## §1 第 875 轮 · 现状盘点与契约草案

### 1.1 当前迭代轮开发内容

- 盘点渲染核心 UI 域现状（控件树 / 交互 / 事件 / 绘制 / 文本 / 用例基线）；
- 划定 UI 深研六类缺口与阶段划分；
- 记录基线：`User_Interface_Test` 7 例、`Ui_Local_Bus_Test` 11 例、`Ui_Event_Bridge_Test` 11 例，合计 29 / 29。

### 1.2 当前源码实现

| 关注点 | 实现位置 | 现状要点 |
| --- | --- | --- |
| 控件树 | `src/render/UI/用户界面.h/.cpp`（`Ui_Context`） | 七种节点类型；节点持绝对像素 `Ui_Rect`；创建顺序即绘制顺序，命中按逆序 |
| 交互 | `src/render/UI/core/交互.cpp`、`用户界面.cpp` | 悬停 / 按下 / 点击 / 焦点 / Tab 导航 / 文本框编辑 / 滑动条拖拽 |
| 域内事件 | `src/render/UI/common/UI事件协议.h`、`core/UI本地总线.h/.cpp` | `category = "UI"`，事件不入全局总线；网关来源标记防回环 |
| 系统事件桥 | `src/render/UI/UI事件桥.h`、`core/UI事件桥.cpp` | 出入站 `Input/Raw`、`Input/MouseFocus`、`Input/ModalPush/Pop`、`Input/TextSession`；订阅 `FocusChanged` / `TextMode` / `Command` / `Text` |
| GPU 绘制 | `src/render/UI/UI渲染器.h`、`core/UI渲染器.cpp` | 每帧重建动态顶点 / 索引；纯色与文字两管线；`Draw_Record.clip` 单层裁剪 |
| 文本 | `UI渲染器::text_append`、`src/render/Text/*` | 单行、左对齐或按区域居中；无换行 / 省略 / 字号分级 |
| 像素用例 | `Application/Test/tests/Renderer/src/用户界面闭环测试.cpp` | 7 例：绘制、悬停点击、文本框、复选框、滑动条、Tab、标签裁剪 |

### 1.3 预计修改方式

- **布局**：在 `Ui_Node` 之外新增布局描述（锚点 / 边距 / 百分比），由 `Ui_Context` 在根尺寸变化时统一重算 `rect`；
  旧路径（直接 `rect_set`）保留。
- **样式**：新增主题 / 样式表结构，节点持样式键与状态位；`Ui_Renderer` 绘制时按状态解析颜色与透明度。
- **裁剪滚动**：`Ui_Renderer` 的 `Draw_Record.clip` 扩展为裁剪栈（逐节点继承并取交）；
  新增滚动容器节点类型与滚动偏移，滚动条复用现有 Slider 交互逻辑。
- **图片 / 文本**：`Ui_Renderer` 增纹理四边形绘制记录；文本增加多行布局纯数据函数与字号参数。
- **性能**：为节点增加布局脏标记与几何缓存，`Ui_Renderer` 仅在脏时重建对应批次。

## §2 第 876 轮 · UI 锚点布局

### 2.1 当前迭代轮开发内容

- 新增布局描述 `Ui_Anchor` / `Ui_Layout` 与纯函数 `ui_layout_rect_resolve`；
- `Ui_Context` 增加 `layout_set / layout_get`，`frame_begin` 在根矩形更新后调用 `layout_apply`；
- `rect_set` 显式矩形优先，自动取消布局。

### 2.2 当前源码实现

- `用户界面.h`：`Ui_Node` 原只有绝对 `Ui_Rect`；本处新增 `Ui_Layout layout` 字段。
- `core/控件树.cpp`：矩形存取集中在 `rect_set / rect_get`；新增布局存取与即时求值。
- `core/交互.cpp::frame_begin`：根节点按 `input.window_width / height` 铺满，随后执行布局重算。
- `core/布局.cpp`（新增）：九宫格解析 ＋ 按创建顺序的层级传播。

### 2.3 预计修改方式

- 后续排列容器在 `layout_apply` 中追加第二遍（容器内子节点顺序排布）；
- 布局脏标记在 `layout_set` / `rect_set` / 根尺寸变化时置位，避免重复重算。

## §3 第 877 轮 · 百分比与尺寸约束

### 3.1 当前迭代轮开发内容

- `Ui_Layout` 增 `width_percent / height_percent / min_width / min_height / max_width / max_height`；
- 解析顺序：像素尺寸 → 百分比 → 最小夹紧 → 最大夹紧；
- 锚点基准位置使用夹紧后的最终尺寸。

### 3.2 当前源码实现

- `core/布局.cpp::ui_layout_rect_resolve`：原先只读取 `width / height`，本处扩展尺寸求解链。
- 百分比取值上限 1；负值或零视为未设置。

### 3.3 预计修改方式

- 878 横纵排列复用同一尺寸求解结果，仅覆盖子节点位置；
- 后续 DPI 缩放可在根矩形换算阶段统一乘缩放因子，布局公式不变。

## §4 第 878 轮 · 横纵排列容器

### 4.1 当前迭代轮开发内容

- 新增 `Ui_Flow{None, Horizontal, Vertical}`；
- `Ui_Node` 增 `flow / flow_gap / flow_padding`，`Ui_Context` 增 `flow_set / flow_get`；
- `frame_begin` 在锚点布局之后执行 `flow_apply`。

### 4.2 当前源码实现

- `core/布局.cpp`：`layout_apply` 按创建顺序重算锚点布局；新增 `flow_apply` 按容器排布直接子节点；
- `core/控件树.cpp`：布局存取与排列存取并列，均做句柄校验。

### 4.3 预计修改方式

- 子节点尺寸仍由各自 `Ui_Layout` / 矩形决定，排列只覆盖位置；
- 后续可增加交叉轴对齐与换行（Wrap），复用当前游标推进逻辑。

## §5 第 879 轮 · 布局与交互同步

### 5.1 当前迭代轮开发内容

- 验证命中测试在布局重算后立即使用新矩形；
- 新增合成鼠标事件的闭环用例（移动 / 按下 / 抬起）。

### 5.2 当前源码实现

- `core/交互.cpp::frame_begin`：根矩形 → `layout_apply` → `flow_apply` → 命中 / 悬停 / 点击；
- `hit_test` 只读 `Ui_Node.rect`，因此布局结果天然参与命中。

### 5.3 预计修改方式

- 后续布局动画（过渡）若引入「目标矩形与当前矩形分离」，命中应使用当前矩形；
- 布局脏标记可减少每帧重复重算。

## §6 第 880 轮 · 布局脏标记

### 6.1 当前迭代轮开发内容

- `Ui_Context` 增 `layout_dirty / layout_apply_count_value / layout_node_count / layout_root_width/height`；
- `frame_begin` 只在根尺寸、节点集合或布局设置变化时执行重算；
- 观测入口 `layout_apply_count()`。

### 6.2 当前源码实现

- `core/交互.cpp::frame_begin`：比对根尺寸与节点数，脏时 `layout_apply + flow_apply`；
- `core/控件树.cpp`：`rect_set / layout_set / flow_set / visible_set / flow_align_set` 置脏。

### 6.3 预计修改方式

- 后续样式 / 裁剪阶段可复用同一脏标记模式（几何缓存按节点记录）。

## §7 第 881 轮 · 排列交叉轴对齐

### 7.1 当前迭代轮开发内容

- 新增 `Ui_Align{Start, Center, End, Stretch}` 与 `Ui_Node.flow_align`；
- `flow_apply` 在交叉轴计算偏移或拉伸。

### 7.2 当前源码实现

- `core/布局.cpp`：内容区尺寸 = 容器矩形 − 2×内边距；`Stretch` 改写子节点交叉轴尺寸；
- 锚点布局仍决定子节点初始尺寸，排列只覆盖位置 / 拉伸。

### 7.3 预计修改方式

- 后续可加 Wrap 换行：游标超过内容区时换行并更新行高。

## §8 第 882 轮 · 布局阶段收口

- 布局阶段能力：锚点 / 百分比 / 最小最大 / 横纵排列 / 交叉轴对齐 / 脏标记；
- 基线：64 节点 60 帧 5.90 ms/帧（含绘制，Debug），稳定帧布局重算 0 次；
- 下一阶段转入样式（主题色板 / 状态色 / 透明度 / 圆角）。

## §9 第 883 轮 · 主题色板与角色契约

- 新增 `Ui_Role`（Custom/Panel/Button/Text_Box/Label/Checkbox/Slider）、`Ui_Visual_State`（Normal/Hovered/Pressed/Disabled/Focused）；
- `Ui_Theme` 九组颜色 + `ui_theme_color` 解析；`Ui_Context::theme_set/get`、`role_set/get`；
- 兼容：`Custom` 角色仍用节点自身 `color`。

## §10 第 884 轮 · 角色接入绘制

- `UI渲染器.cpp`：面板 / 按钮 / 文本框 / 复选框 / 滑动条在 `role != Custom` 时按状态取主题色；
- 按钮不再二次亮度调整；Custom 路径逐字节不变；
- 像素等价用例：角色按钮与显式同色按钮同帧 memcmp 一致。

## §11 第 885 轮 · 不透明度

- `Ui_Node.opacity` + `opacity_set/get`（0..1 夹紧）；
- 绘制期 `with_opacity` 统一乘 alpha（纯色 / 文字 / 光标 / 滑块 / 焦点填充）；
- 像素用例：同色面板 0.5 不透明度明显暗于 1.0。

## §12 第 886 轮 · 样式阶段收口

- 样式 8 / 布局 18 / 既有 UI 29，合计 55 / 55；
- 圆角需额外几何（SDF 或九宫格），单列一轮；原 D 阶段顺延。

## §13 第 887 轮 · 圆角矩形与描边

### 13.1 当前迭代轮开发内容

- `Ui_Node` 增 `corner_radius / border_width / border_color`，`Ui_Context` 增
  `corner_radius_set/get`、`border_set`、`border_width_get`、`border_color_get`；
- `Ui_Renderer` 增 `rounded_quad_append`（圆弧采样 + 中心扇形）与 `background_append`（描边 + 填充）；
- 面板 / 按钮 / 文本框背景、复选框方框、滑动条滑块接入圆角与描边。

### 13.2 当前源码实现

- `core/UI渲染器.cpp::quad_append`：只生成 4 顶点 / 6 索引的轴对齐矩形，`Draw_Record.clip` 单层裁剪；
- `Draw_Record` 已含 `color / text / clip`，故圆弧几何可直接复用同一纯色绘制记录；
- 颜色管线只使用位置属性与推送颜色常量，无 UV 依赖，圆弧三角化无需额外顶点格式。

### 13.3 预计修改方式

- 半径 `<= 0` 时直接复用 `quad_append`，保证既有直角渲染逐字节不变；
- 四角各 8 段采样，半径按短边一半夹紧；扇形三角化要求形状凸，圆角矩形满足；
- 描边以外圈圆角矩形 + 内缩填充实现，内圈半径按内缩量递减；
- 后续 888 滚动容器裁剪沿用 `Draw_Record.clip`，与圆角几何互不影响。

## §14 第 888 轮 · 嵌套裁剪栈

### 14.1 当前迭代轮开发内容

- `Ui_Node` 增 `clip_children`，`Ui_Context` 增 `clip_children_set / clip_children_get`；
- `Ui_Renderer` 增逐槽位继承裁剪表 `inherited_clips` 与匿名命名空间 `rect_intersect`；
- 有效裁剪 = 自身矩形 ∩ 继承裁剪；开启 `clip_children` 时把有效裁剪传给子节点。

### 14.2 当前源码实现

- `core/UI渲染器.cpp::draw`：原先逐节点用 `std::max/min` 直接算「控件矩形 ∩ 窗口」，并无祖先约束；
- `Ui_Context` 槽位下标 + 1 = 句柄，创建顺序父先于子，故一次正序遍历即可完成裁剪传播；
- `Draw_Record.clip` 已是逐绘制记录字段，只需把有效裁剪写入 `current_clip`，scissor 逻辑不变。

### 14.3 预计修改方式

- 继承裁剪按句柄下标存放于复用的 `std::vector<Ui_Rect>`，每帧 `assign(count, window)` 复位；
- 父为 0（根节点）或父下标越界时继承窗口，保证独立子树行为不变；
- 不可见节点仍向下传播裁剪（其子节点绘制不应因父不可见而失去祖先约束）；
- 889 滚动容器复用本机制：容器开启 `clip_children`，内容偏移通过子节点矩形平移实现。

## §15 第 889 轮 · 滚动容器内容偏移

### 15.1 当前迭代轮开发内容

- `Ui_Node` 增 `scroll_x / scroll_y`（内容偏移，>=0）与 `rect_base`（偏移前基准矩形）；
- `Ui_Context` 增 `scroll_set / scroll_get`，私有 `scroll_apply`；
- 交互串接：帧首还原基准矩形 → 锚点布局 → 排列 → 滚动平移。

### 15.2 当前源码实现

- `core/布局.cpp::layout_apply / flow_apply` 直接写 `node.rect`，此前无「偏移前坐标」概念；
- `core/交互.cpp::frame_begin` 仅在脏时布局，随后即做命中；
- `hit_test` 与 `Ui_Renderer::draw` 都只读 `node.rect`，因此平移 `rect` 可同时带动命中与绘制。

### 15.3 预计修改方式

- `rect_base` 在创建 / `rect_set` / 布局 / 排列处写入，滚动只读不写，保证幂等；
- `scroll_apply` 采用「父先于子」的累计偏移数组，嵌套滚动自然叠加；
- 布局脏时先把 `rect` 还原为 `rect_base`，防止在偏移坐标上二次布局漂移；
- 890 滚动条复用 Slider 交互，读写 `scroll_set / scroll_get`，无需新增绘制通路。

## §16 第 890 轮 · 滚动条绑定与拖拽

### 16.1 当前迭代轮开发内容

- `Ui_Node` 增 `scroll_target / scroll_content / scroll_vertical`；
- `Ui_Context` 增 `scroll_bar_bind` 与私有 `scroll_bar_sync`；
- `slider_value_apply` 增 `pointer_y` 入参，纵向滚动条按高度归一化；
- `UI渲染器` 滑动条新增纵向轨道 / 进度 / 滑块分支。

### 16.2 当前源码实现

- `core/交互.cpp`：滑动条原本只按 `pointer.x` 与矩形宽度求比例；
- 按下沿与按住移动两处调用 `slider_value_apply`，均在 `frame_begin` 内；
- `core/UI渲染器.cpp` 滑动条固定横轨（高 4）＋ 10×18 滑块。

### 16.3 预计修改方式

- 绑定信息只存在滚动条节点上，目标容器无需感知；`scroll_bar_sync` 每帧末尾写回偏移；
- 偏移写回后若变化，重跑 `scroll_apply` 使当帧绘制与矩形查询即时生效；
- 最大偏移以目标 `rect_base` 视口尺寸计算，避免滚动后的 `rect` 影响换算；
- 891 滚轮输入在 `frame_begin` 内直接调用 `scroll_set`，可复用同一重绘链路。

## §17 第 891 轮 · 滚轮输入接入

### 17.1 当前迭代轮开发内容

- `core/交互.cpp::frame_begin` 增滚轮分支：自指针命中控件沿父链上溯，
  命中首个 `clip_children` 节点即滚动其内容；
- 步长 24 像素 / 刻度，越界下界夹紧 0；当帧偏移变化补跑 `scroll_apply`。

### 17.2 当前源码实现

- `Input_Frame.pointer` 已含 `wheel_x / wheel_y / wheel_up_ticks / wheel_down_ticks`，由 `SDL事件适配` 逐帧累积并清零；
- 悬停对象 `hovered` 在本轮交互开头已算出，可作为滚轮命中起点；
- 帧末已有 `scroll_bar_sync` 后的 `scroll_apply` 补跑通道。

### 17.3 预计修改方式

- 不改 EngineSystem `Input/*` 协议，直接消费渲染层输入快照；
- 滚动容器判定复用 `clip_children`，避免新增节点类型；
- 内容上限（避免过度滚动）留待 892 阶段收口统一评估；
- 892 收口复跑 UI 全套并整理 D 阶段能力清单。

## §18 第 892 轮 · 裁剪滚动阶段收口

- D 阶段能力：嵌套裁剪栈（888）、滚动容器偏移（889）、滚动条绑定拖拽（890）、滚轮接入（891）；
- 统一约定：滚动只平移 `rect`，`rect_base` 保存基准；裁剪与滚动均在绘制期读取同一矩形，命中天然一致；
- 遗留：内容上限未建模（滚轮仅夹紧下界），E 阶段之后若做惯性 / 内容自适应再补；
- 基线：64 子节点滚动 60 帧 5.91 ms/帧（含绘制，Debug），布局基线 5.89 ms/帧；
- 验证：Debug 73 / 73；Release 在 891 批次 72 / 72（本轮仅新增测试）。

## §19 第 893 轮 · 图片控件

### 19.1 当前迭代轮开发内容

- 新增 `Ui_Node_Type::Image` 与 `Ui_Node.texture`；
- `Ui_Context` 增 `image_create / image_texture_set / image_texture_get`；
- `Ui_Renderer::quad_textured_append` 与 `Draw_Record.texture`，文字 / 图片共用一个纹理管线；
- `UI文字.frag` 改为采样 RGBA 并乘推送色。

### 19.2 当前源码实现

- 绘制记录 `Draw_Record` 原先只有 `text` 标记与全局 `text_atlas`，无法表达逐条不同纹理；
- 文字几何由 `Font_Context::text_geometry_build` 生成，顶点已含 UV；
- UI 文字片元着色器原先只取 alpha 作为覆盖率，RGB 固定使用推送色。

### 19.3 预计修改方式

- 绘制记录携带纹理句柄，绑定变化时重写 UI 描述符集；`text_atlas` 仅保留作文字路径记录；
- 片元输出改为 `push.rgb × tex.rgb`；字形图集 RGB 恒白，文字像素不变；
- 图片 UV 铺满 0..1，后续九宫格可扩展为四边 UV 与拉伸区；
- 894 多行文本在 `text_append` 之上增加行布局纯数据函数，不改顶点格式。

## §20 第 894 轮 · 多行文本布局

### 20.1 当前迭代轮开发内容

- `Ui_Node` 增 `text_wrap / line_height / text_valign`；
- `Ui_Context` 增 `text_layout_set / text_layout_get`；
- `Ui_Renderer::text_append_block`：按 `\n` 分行、按宽度逐码点折行、按行高推进、按 valign 对齐整块。

### 20.2 当前源码实现

- 标签绘制原先固定单行：`y = rect.y + (rect.h - text_height) / 2`，左对齐；
- `text_append` 已支持按区域宽度居中（按钮用），本处直接复用它逐行绘制；
- `Font_Context::text_measure` 可用于宽度度量，`glyphs_ensure` 保证度量前字形已烘焙。

### 20.3 预计修改方式

- 分行与折行放在渲染层（依赖字体度量），节点只保存布局参数；
- 默认 `valign = Center`，单行总高等于字体高度时与旧公式逐字节一致；
- 折行按 UTF-8 首字节推断码点长度，避免拆坏中文；
- 895 文本省略在折行结果上追加尾部省略号策略，不改本处接口。

## §21 第 895 轮 · 单行文本省略

### 21.1 当前迭代轮开发内容

- `Ui_Node` 增 `text_ellipsis`；`Ui_Context` 增 `text_ellipsis_set / text_ellipsis_get`；
- `text_append_block` 增 `ellipsis` 参数：非自动换行时对超宽行做尾部省略。

### 21.2 当前源码实现

- 多行绘制已具备 `Font_Context::text_measure` 与逐码点折行逻辑；
- 标签裁剪本身依赖节点矩形 scissor，未开启省略时超宽文本被硬裁（可能截断半个字形）。

### 21.3 预计修改方式

- 省略在度量层完成，不依赖裁剪：从尾部删码点直到「内容 + …」不超宽；
- 逐码点回退按 UTF-8 续字节判断边界，避免拆坏中文；
- 与自动换行互斥：换行模式的行已适配宽度，不再追加省略号；
- 896 字号分级复用 `font_load_file` 的多字号记录，节点仅保存字体句柄。

## §22 第 896 轮 · 字号分级与字体切换

### 22.1 当前迭代轮开发内容

- `Ui_Node` 增 `text_font`；`Ui_Context` 增 `text_font_set / text_font_get`；
- 绘制侧按控件解析字体与高度（0 回退 UI 全局字体）；
- 修复同一帧内多纹理绘制的描述符重绑。

### 22.2 当前源码实现

- `Ui_Renderer::draw` 原本在循环外用全局 `font_handle` 与 `text_height`；
- 文字 / 图片共用 UI 纹理管线；`ui_texture_bind` 重写 set 1 后，原先只在管线首次切换时绑定一次；
- 字体模块按「文件 + 字号」独立记录，天然支持多字号并存。

### 22.3 预计修改方式

- 循环内按节点取字体记录，标签 / 按钮 / 文本框 / 复选框与光标度量统一使用；
- 每条纹理绘制都重绑 set 1，避免同帧字体 / 图片切换时采样到上一张纹理；
- 897 内容阶段收口：汇总 E 阶段能力并复跑 UI 全套；898 做 UI 深研总收口。

## §23 第 897 轮 · 内容阶段收口

- E 阶段能力：图片控件（893）、多行文本（894）、单行省略（895）、字号分级（896）；
- 统一约定：文字与图片共用纹理管线，逐条绘制重绑 set 1；控件字体 0 回退全局；
- 基线：64 图片节点 60 帧 6.04 ms/帧（含绘制，Debug），滚动 5.93、布局 5.88；
- 遗留：图片九宫格拉伸、富文本行内样式未建模；
- 验证：Debug 84 / 84；Release 在 898 总收口批次统一复跑。

## §24 第 898 轮 · UI 深研总收口

- 规划 875–898 全部完成：布局 / 样式 / 裁剪滚动 / 内容 / 收口；
- Debug 与 Release 均 84 / 84；性能基线布局 5.88、滚动 5.93、内容 6.04 ms/帧；
- 项目导航新建版次 `通用引擎化_3fc71fc+c59fd1f`，`Renderer/界面控件树.md` 增补第八节；
- 未建模项：图片九宫格、富文本行内样式、滚动内容上限、顶点 / 批次缓存。

## §25 第 899–915 轮 · 性能与图片阶段

### 25.1 当前迭代轮开发内容

- 899–901：绘制统计、稳定帧几何缓存、帧槽上传跳过；
- 902–903：文本几何缓存、文本块布局缓存；
- 904：圆角几何去分配；
- 905、911：文本 / 九宫格性能基线；
- 906–907、909–910：图片九宫格、像素边距、绘制合批、面板纹理；
- 912–915：缓存容量可配、分类统计、滚动条归零、进度条控件。

### 25.2 当前源码实现

- `src/render/UI/UI渲染器.h/.cpp`：`Ui_Render_Stats`（11 字段）、四层缓存（稳定帧指纹 / 块布局 / 文本几何 / 帧槽上传）、
  圆角采样表、`quad_textured_append_uv` / `quad_textured_uv_emit` / `image_slice_append`、Progress 绘制分支；
- `src/render/UI/用户界面.h`、`core/控件树.cpp`：`Ui_Node` 切分字段、`image_slice_set/get`、`image_slice_pixels_set`、
  `panel_texture_set/get`、`progress_create`、`Ui_Node_Type::Progress`；
- `core/交互.cpp`：`scroll_bar_sync` 内容不足归零；
- `src/render/Renderer/渲染界面.h`、`core/渲染器_界面.cpp`：`ui_text_cache_limits_set` 门面。

### 25.3 预计修改方式

- 916：补录本阶段预研 / 规划；917：折行空格优先；918：进度条主题角色与像素断言；
- 919：基线守卫收紧；920：阶段 G 收口（UI 全套回归、导航增量）。

## §26 第 923 轮 · 进度条纵向方向

### 26.1 当前迭代轮开发内容

- `Ui_Node` 增 `vertical`（第九百二十三轮，进度条 / 后续滑动条通用方向开关）；
- `Ui_Context` 增 `progress_vertical_set / progress_vertical_get`；
- Progress 绘制前景矩形按方向分支：横向取左对齐宽度，纵向取底部对齐高度；纳入稳定帧指纹。

### 26.2 当前源码实现

- `UI渲染器.cpp` 的 Progress 分支固定构造 `fill{ x, y, w*ratio, h }` 后 `rounded_quad_append`；
- 背景 / 标签 / 圆角与主题角色（922）逻辑与本轮无关，可直接复用；
- 指纹已覆盖 `value`，新增方向必须补录否则改方向不触发重建。

### 26.3 预计修改方式

- 前景矩形改为三元表达式按 `node->vertical` 取纵向（`y + h*(1-ratio)`、高 `h*ratio`）或横向；
- 方向接口与 `text_halign_set/get` 同构：未知句柄设置返回假、读取返回默认横向；
- 924 起在同字段上扩展滑动条步进与垂直方向，避免再引入并列方向字段。

## §27 第 924 轮 · 滑动条步进

### 27.1 当前迭代轮开发内容

- `Ui_Node` 增 `value_step`（第九百二十四轮，>0 为档距，0 为连续）；
- `Ui_Context` 增 `slider_step_set / slider_step_get`（负值按 0）；
- `交互.cpp` 的 `slider_value_apply` 在钳位后按步进量化，量化值走既有事件与回调通道。

### 27.2 当前源码实现

- `slider_value_apply` 按 `scroll_target != 0 && scroll_vertical` 决定轴向，归一化后直接钳到 0..1；
- 值变化即发布 `ui_event::value` 并调用 `on_value`，`value_set` 为程序侧入口不做量化。

### 27.3 预计修改方式

- 量化公式 `floor(ratio / step + 0.5) * step`，再钳到 0..1，保证 0 / 1 端点可达；
- 量化在比较「值是否变化」之前完成，避免回调收到未量化值；
- 925 在 `slider_value_apply` 与绘制分支中接入 `vertical`（普通滑动条），滚动条路径保持原优先级。

## §28 第 925 轮 · 滑动条垂直方向

### 28.1 当前迭代轮开发内容

- `Ui_Context` 增 `slider_vertical_set / slider_vertical_get`（与进度条共用 `Ui_Node.vertical`）；
- `slider_value_apply` 方向判定改为「滚动条看 `scroll_vertical`，普通滑动条看 `vertical`」；
- 普通纵向滑动条自下而上取值（`ratio = 1 - ratio`），滚动条保持自上而下；
- 绘制侧纵向填充与滑块位置按 `reversed` 分支：普通纵向填充贴底、滑块按 `1 - value` 布局。

### 28.2 当前源码实现

- 交互与绘制均以 `scroll_target != 0 && scroll_vertical` 作为唯一纵向条件，普通滑动条恒横向；
- 绘制纵向轨道 / 填充 / 滑块几何已存在，仅需接入新判定与反转。

### 28.3 预计修改方式

- `scroll_linked = scroll_target != 0`，`vertical = scroll_linked ? scroll_vertical : vertical`；
- `reversed = vertical && !scroll_linked`；填充 y 取 `rect.y + (reversed ? h - fill_h : 0)`，滑块 y 取 `rect.y + h * (reversed ? 1 - value : value) - 5`；
- 926 起转向 Radio / Switch 控件，本字段不再扩展。

## §29 第 926 轮 · 单选按钮控件

### 29.1 当前迭代轮开发内容

- `Ui_Node_Type::Radio`、`Ui_Node.radio_group`、`radio_create`、`radio_group_set/get`；
- 交互新增 `radio_select`：选中自身并取消同组其余项（每项各自触发 `on_toggle` 与 `ui_event::toggle`）；
- 鼠标抬起、键盘 Enter / 空格、语义命令三条激活路径统一走 `radio_select`；
- 绘制：圆形环（`background_append` 全圆 + 1.5 px 描边）+ 选中中心圆点（强调色）+ 右侧标签。

### 29.2 当前源码实现

- 复选框在三条激活路径各自内联切换逻辑；单选框需要组内联动，故抽为成员函数；
- 绘制已有 `rounded_quad_append`（全圆）与 `background_append`（描边 + 填充），可直接复用；
- 组键语义：`radio_group != 0` 时按其互斥，否则同父节点为组。

### 29.3 预计修改方式

- `radio_select` 先收集同组待取消句柄再回调，避免回调销毁控件导致遍历失效；取消阶段逐项 `node_find` 重新校验；
- 已选中项再次激活返回假且不发事件（单选不支持点击取消）；
- 927 新增 Switch 控件，复用复选框的 `checked` 与回调通道。

## §30 第 927 轮 · 开关控件

### 30.1 当前迭代轮开发内容

- `Ui_Node_Type::Switch` 与 `switch_create`（复用 `checked` 与 `on_toggle`）；
- 交互：复选框的三条激活路径条件扩展为「Checkbox 或 Switch」，切换逻辑逐字节复用；
- 绘制：轨道（高上限 20、全圆角，选中强调色 / 未选中节点色）+ 滑块（直径 = 轨道高 - 4，选中靠右）。

### 30.2 当前源码实现

- 复选框交互已在鼠标抬起、键盘 Enter / 空格、语义命令三处实现；
- `rounded_quad_append` 在 radius = h/2 时即全圆，可直接用于轨道与滑块。

### 30.3 预计修改方式

- 三处条件改为 `type == Checkbox || type == Switch`，不改切换逻辑本身；
- 绘制新增 Switch 分支两条圆角矩形记录（轨道 + 滑块），修正稳定帧指纹由 `type / checked` 自然覆盖；
- 928 统一 Checkbox / Slider / Radio / Switch 的默认主题角色与禁用态色板。

## §31 第 928 轮 · 控件主题角色收口

### 31.1 当前迭代轮开发内容

- 主题映射调整：`Ui_Role::Checkbox` / `Slider` 常态改为 `theme.text_box`（控件底面），选中 / 滑块前景仍用强调色；
- `checkbox_create` 默认角色 `Checkbox`、`slider_create` 默认角色 `Slider`；
- 禁用态继续统一走 `ui_theme_color(..., Disabled)`；显式 `role_set(Custom)` 仍回退节点颜色。

### 31.2 当前源码实现

- 883 起 Checkbox / Slider 映射到 `theme.accent`，但这两个角色代表控件底面而非前景，默认角色因此一直保持 Custom；
- 复选框绘制已区分「方框底色」与「选中内块（强调色）」；滑动条绘制已区分「轨道底色」与「已选填充（强调色）」，具备接管主题底色的条件。

### 31.3 预计修改方式

- 仅改 `样式.cpp` 两行映射与两个创建函数的默认角色，不改绘制分支；
- 既有样式用例的常态色期望同步改为 `theme.text_box`，新增「控件默认角色与主题跟随」像素用例（改主题红 → 底面变红；回退 Custom → 变暗）；
- 929 转向控件查询接口。

## §32 第 929 轮 · 控件查询接口

### 32.1 当前迭代轮开发内容

- `node_find_by_input_name(name)`：按系统输入对象名返回首个存活控件（空名 / 无匹配返回 0）；
- `child_count(handle)` / `child_at(handle, index)`：只枚举存活直接子节点，按创建顺序排列。

### 32.2 当前源码实现

- 调用方持有创建时返回的句柄；按名字或层级查找只能自行遍历 `node_count / node_at`；
- 节点集合以「下标 + 1 = 句柄」存放，销毁仅置 `alive = false`，遍历必须跳过死槽位。

### 32.3 预计修改方式

- 三个只读查询均对 `nodes` 线性扫描，复杂度 O(n)；`child_at` 用计数器推进到第 index 个匹配项，越界返回 0；
- 父句柄无效（含已销毁）时 `child_count` / `child_at` 返回 0，避免读到已释放子树；
- 930 开始文本框编辑接口，仍以句柄为唯一入口。

## §33 第 930 轮 · 文本框文本设置与光标钳制

### 33.1 当前迭代轮开发内容

- `text_box_text_set / text_box_text_get`、`caret_set / caret_get`；
- 光标统一经 `caret_boundary_floor`：越界夹到串尾、续字节向前回退到字符头；
- 文本替换后光标按新长度重新钳制。

### 33.2 当前源码实现

- 文本框内容仅在创建时写入，`caret` 只在系统文本路由中随插入 / 删除变化；
- 交互侧已有局部 UTF-8 前后码点工具（`utf8_prev / utf8_next`），但只在 交互.cpp 内可见。

### 33.3 预计修改方式

- 在 控件树.cpp 增加文件级 `caret_boundary_floor`，不回改 交互.cpp，避免两份实现互相牵连；
- 串尾视为合法边界（循环条件 `pos < text.size()`），保证空串与末尾光标为 0 / size；
- 931 起在同一组边界工具上实现退格 / 删除与左右移动。

## §34 第 931 轮 · 退格与删除编辑

### 34.1 当前迭代轮开发内容

- `text_box_backspace`：删除光标前一字符并前移光标；`text_box_delete`：删除光标后一字符、光标不动；
- 两者均经 UTF-8 边界工具处理中文，返回是否发生编辑；无可删内容 / 未知句柄返回假。

### 34.2 当前源码实现

- 930 已提供 `caret_boundary_floor` 与 `caret_set/caret_get`；
- 交互侧的系统文本路由直接改字节偏移，未提供可复用的编辑入口。

### 34.3 预计修改方式

- 新增文件级 `utf8_prev_start` / `utf8_next_end`（依赖 `caret_boundary_floor`），不改 交互.cpp；
- 编辑前先夹光标（防外部写入越界），串首 / 串尾直接返回假；
- 932 在同一组边界工具上实现光标移动与 Home / End。

## §35 第 932 轮 · 光标移动与 Home / End

### 35.1 当前迭代轮开发内容

- `caret_move(delta)`：按 UTF-8 码点前后移动，越界夹到串首 / 串尾；
- `caret_home` / `caret_end`：移到串首 / 串尾；
- 三者返回光标是否发生移动，未知句柄返回假。

### 35.2 当前源码实现

- 931 已有 `utf8_prev_start` / `utf8_next_end`，可按码点单步推进；
- 光标写入口只有 `caret_set`（按边界回退），无相对移动语义。

### 35.3 预计修改方式

- `caret_move` 以步数循环推进（正数用 `utf8_next_end`、负数用 `utf8_prev_start`），先夹光标防越界；
- `caret_home/end` 直接写 0 / size，值未变时返回假，便于调用方区分「已到边界」；
- 933 起建立文本选中区间模型，复用同一组码点边界工具。

## §36 第 933 轮 · 文本选中区间模型

### 36.1 当前迭代轮开发内容

- `Ui_Node` 增 `select_begin / select_end`（字节偏移，begin <= end）；
- `select_set(anchor, caret)`：两端各自按 UTF-8 边界回退、越界夹紧后归一化；
- `select_get` 返回归一化区间（未知句柄 0, 0）；`select_clear` 清空。

### 36.2 当前源码实现

- 文本框只有单光标 `caret`，无选区概念；
- 930–932 已提供 `caret_boundary_floor`，可直接用于选区两端归一化。

### 36.3 预计修改方式

- 选区只存归一化后的两个偏移，鼠标锚点在调用方保留（撤销 / 反向拖动语义不在本层）；
- 空选区用 begin == end 表示，`select_clear` 即置 0；
- 934 在绘制侧按选区逐行度量前缀宽度并画高亮。

## §37 第 934 轮 · 选中高亮绘制

### 37.1 当前迭代轮开发内容

- Text_Box 绘制在文本之前增加选区高亮：按前缀宽度度量选区两端，画半透明强调色矩形；
- `select_begin / select_end` 纳入稳定帧指纹（此前只记 caret，改选区不会触发重建）。

### 37.2 当前源码实现

- 文本框绘制顺序为背景 → 文本 → 光标；沿用 `node_record` 与 `Font_Context::text_measure`；
- 933 的选区已保证 begin <= end 且落在字符边界内。

### 37.3 预计修改方式

- 高亮 alpha 取 0.45 再乘节点不透明度；宽度为 0 时不绘制；
- 度量两次前缀（begin / end），均用节点字体记录，字体缺失时跳过（与既有文本绘制一致）；
- 935 起实现复制 / 粘贴回调，选区作为文本导出入口。

### 38.1 当前迭代轮开发内容

- 第 935 轮：复制 / 粘贴回调（文本编辑收尾前的剪贴板接线）。

### 38.2 当前源码实现

- `Ui_Context` 已具备文本设值、光标钳制、退格 / 删除、按码点移动、Home / End、选区（begin <= end）；
- 交互层尚无剪贴板概念，`Ui_Node` 只有 text / caret / select_begin / select_end。

### 38.3 预计修改方式

- `Ui_Context` 增注册接口 `clipboard_handlers_set(get, set, user)`，成员存两个函数指针与用户数据；
- `text_box_copy`：有选区复制选区、否则复制全文，空文本不写；`text_box_paste`：替换选区或插入光标处，光标落插入末尾并清空选区；
- 未注册回调 / 未知句柄 / 空剪贴板均返回假且不改动；公开头变化 → 锚点更新并成套升锁。

### 39.1 当前迭代轮开发内容

- 第 936 轮：输入法组合文本（preedit）——组合期间显示未上屏文本，提交后并入正文。

### 39.2 当前源码实现

- 文本框只有正式文本 `text` 与光标 / 选区；系统文本会话（TextInput）事件经事件桥进入交互层；
- 无组合态概念，无法表达「正在输入但未提交」的拼音串。

### 39.3 预计修改方式

- `Ui_Node` 增组合态文本 `preedit`（UTF-8，默认空）；组合期间绘制在光标位置、不计入正文；
- `Ui_Context` 增 `text_box_preedit_set/get`（设置即进入组合态，置空即退出）；
- 组合态纳入稳定帧指纹与文本块布局键（否则改拼音不重绘）；提交由调用方把 preedit 并入 text 后清空；
- 纯数据用例：设置 / 读取、空串退出、未知句柄、指纹变化。

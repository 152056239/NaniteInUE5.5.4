# 阶段 4 - 016-017 | 按层遍历、叶子记录与 MipLevel 语义

状态：已完成代码证据与专业讲解；RenderDoc 实帧验证待完成。

## 本阶段结论卡

016-017 的核心价值是把 `HierarchyBuffer` 从“静态二进制布局”提升为“可推进的层级工作队列”，并把每个节点槽位的字段写到 GPU Buffer 中供调试。

但必须先纠正三个容易误学的结论：

1. 016 是 **单线程 compute shader 内部模拟的按层队列遍历**，不是后期真正的多 Dispatch 并行分层遍历；
2. 017 会无条件记录全部 `21 × 4 = 84` 个节点槽位，不是只输出叶子；
3. shader 中名为 `NumPages` 的位段，在标准 UE 打包语义里是页数量，而本项目自定义导出从 019 起把这 5 位复用为 `MipLevel`。两种口径不能混写。

一句话心智模型：

```text
Hierarchy node index queue
      ↓ 读取当前层每个节点的 4 个 child slot
非叶子 child → 下一层 node queue
叶子 child   → page/cluster 范围（后续阶段消费）
```

## 1. 从静态层级到运行时遍历

阶段 1、2 已经证明每个 `FPackedHierarchyNode` 占 208 字节，并按 SoA 方式保存 4 个 child slot：

```text
Node N base = N × 208

RawData0[child]  → LODBounds
RawData1[child]  → BoxBoundsCenter + packed errors
RawData2[child]  → BoxBoundsExtent + ChildStartReference
RawData3[child]  → packed Misc2
```

阶段 4 的问题不再是“如何解包一个节点”，而是：

> 解包以后，如何决定下一个要读取的节点集合？

运行时不能假设所有几何都应展开到最细。它应从较粗的表示出发，根据误差、可见性和驻留状态选择某个有效切面。016 先用最简单的层序推进建立这套思维。

## 2. 016 的实际遍历算法

代码入口：`016按层遍历NaniteMesh/Res/Shader/ClusterSelection.hlsl:76-147`。

shader 使用：

```hlsl
[numthreads(1,1,1)]
void MainCS()
```

因此整个遍历由一个线程完成。它维护两组队列元数据：

| 变量 | 含义 |
|---|---|
| `currentArgOffset` | 当前层节点索引在 `OutResult` 中的起点 |
| `currentArgCount` | 当前层还需处理的节点数 |
| `nextArgOffset` | 下一层节点队列的起点 |
| `nextArgCount` | 已收集的下一层节点数 |
| `offset` | `OutResult` 的追加写位置 |
| `currentNodeIndex` | 当前正在展开的 Hierarchy node |

初始化时只把根节点作为当前工作：

```text
currentNodeIndex = 0
currentArgCount  = 1
```

对当前节点的 4 个 child slot，代码重复执行：

```text
GetHierarchyNodeSlice(node, child)
    ↓
如果不是 leaf 且 ChildStartReference != 0
    ↓
把 ChildStartReference 当作下一层 node index 追加到 OutResult
```

当前层计数减到 0 时：

```text
nextArgCount == 0 → 遍历结束
否则 current queue = next queue → 继续下一层
```

它具有 breadth-first / layer-by-layer 的结构，但并没有在每层之间结束 Dispatch，也没有让每个节点对应一个线程。

## 3. 为什么这种实现适合学习、不适合生产

### 3.1 优点

- 状态变量少，容易单步理解；
- 能直观看出当前层队列与下一层队列的关系；
- 无需先处理跨 Dispatch 的计数器、间接参数和同步；
- 适合验证 `ChildStartReference` 的非叶子语义。

### 3.2 局限

- `[numthreads(1,1,1)]` 完全没有利用 GPU 并行；
- `while(true)` 的工作量由数据决定，单线程可能持续很久；
- 4 个 child slot 被手工展开，维护性差；
- 队列与调试输出复用同一个 Buffer，契约不清晰；
- 没有容量检查，错误引用可能造成越界读写；
- 没有 Frustum、HZB、实例或屏幕误差判断。

038 的方向则是把“当前层输入”和“下一层输出”显式化，用多 Pass / 多 Dispatch 逐层处理。阶段 9 会详细分析它的优势和现存并发问题。

## 4. 017 到底输出了什么

`017打印出所有叶子节点的MipLevel/Res/Shader/ClusterSelection.hlsl:143-151` 新增两层循环：

```hlsl
for (uint i = 0; i < 21; i++)
    for (uint j = 0; j < 4; j++)
        OutResult.Store4(..., uint4(i, j, ChildStartReference, NumPages));
```

输出记录为：

```text
uint4(
    hierarchyNodeIndex,
    childSlotIndex,
    ChildStartReference,
    decodedFieldBits9To13
)
```

这里没有启用 `if` 过滤；注释中的判断被注释掉了。因此目录名虽然写“所有叶子节点”，代码实际会写出全部 84 个槽位，其中会同时出现：

- 有效内部节点槽位；
- 有效叶子槽位；
- disabled / sentinel 槽位。

正确用途是 GPU Buffer 检视，而不是把它当成已经过滤好的 leaf list。

## 5. `Misc2` 位域必须分两种语境理解

shader 的通用解包代码写的是：

```text
bits  0..8  → NumChildren / GroupPartSize
bits  9..13 → NumPages
bits 14..29 → StartPageIndex / ResourcePageIndex
```

对应代码：`017.../ClusterSelection.hlsl:56-58`。

### 5.1 标准 UE 打包语义

在 UE 的 `FPackedHierarchyNode` 语境中，这一字段组合描述 group part 大小、资源页数量和资源页索引。也就是说：

```text
NumPages 是页范围元数据
NumPages 不是天然的 MipLevel
```

如果直接对 UE 原生 Hierarchy 数据把 `NumPages` 当几何层级，会得到错误解释。

### 5.2 本项目自定义导出的复用语义

从 019 的导出代码开始：

`019NaniteMesh内存格式以及导出代码/Res/Data/NaniteEncode.cpp:4703-4706`

叶子槽位的 `Misc2` 被重写为：

```cpp
Groups[...].MipLevel << 9 | clusterNum
```

因此对 **本项目重新导出的叶子数据**：

```text
bits 0..8   → clusterNum
bits 9..13  → 项目自定义 MipLevel
```

但是 shader 结构体字段名仍叫 `NumPages`。这是一种“保持位位置不变、复用字段语义”的教学实现，名字已经不能准确表达数据。

专业的后续改进应至少做一项：

- 把 shader 字段改名为 `ProjectMipLevel`；或
- 保留 `NumPages`，另建项目自定义叶子结构并显式转换；或
- 给导出文件增加版本号/魔数，防止不同格式被混读。

## 6. `MipLevel` 在这里表示什么

这里的 `MipLevel` 是构建阶段产生的 **几何层级标签**，用于选择不同粗细的 Cluster 集合。它不是：

- 纹理 mip；
- 屏幕空间误差本身；
- 运行时自动 LOD 决策；
- 页驻留状态；
- 层级节点的物理深度。

这几个概念相关，但不等价：

```text
构建 MipLevel
    = 离线生成的几何粗细标签

自动 LOD
    = 运行时根据投影误差，从 DAG/Hierarchy 中选择有效切面

Page residency
    = 所需几何数据当前是否在 GPU 可访问内存
```

不要仅凭整数大小推断“越大一定越细”或“越大一定越粗”。正确方向必须由具体构建器定义、父子关系和三角形/误差数据共同验证。

## 7. 020 与 026 如何消费这个调试字段

### 7.1 020：找最后一个匹配槽位

`020.../ClusterSelection.hlsl:150-169` 扫描全部 84 个槽位。当 `GlobalConstants_Misc0.x == hierarchyNodeSlice.NumPages` 时，把记录赋给临时变量 `xxxx`。

因为每次匹配都会覆盖前一次结果，循环结束后保留的是 **最后一个匹配项**，不是所有匹配项。它随后解码：

```text
pageIndex     = ChildStartReference >> 8
clusterOffset = ChildStartReference & 0xFF
```

这一版本适合检查某个引用能否正确解包，不适合驱动完整 Cluster 集合。

### 7.2 026：展开所有匹配叶子的 Cluster 范围

`026.../ClusterSelection.hlsl:153-189` 对每个匹配槽位执行：

```text
totalClusterCount += NumChildren
for localCluster in [clusterOffset, clusterOffset + NumChildren)
    append (pageIndex, localCluster)
```

最后写入：

```text
D3D12_DRAW_ARGUMENTS = {384, totalClusterCount, 0, 0}
```

这才形成“手动层级标签 → 可绘制 Cluster 列表 → 实例数”的闭环。但它仍是对固定 21 个节点的全扫描，不是通过屏幕误差做视图相关层级切割。

## 8. 从手动 Mip 到自动 LOD 的正确过渡

原始 Nanite 架构的关键不是全局选择一个 Mip，而是根据视图为不同空间区域选择不同层级，使整张网格形成一个有效切面。SIGGRAPH 2021 演讲将其描述为基于 Cluster 层级/DAG 的 view-dependent cut：当父级和子级在当前视角下的感知差异足够小，可以选择父级；需要更多细节时继续访问子级。

本项目的演化关系应理解为：

```text
016 单线程层序遍历
    ↓ 验证子节点队列
017 导出字段观察
    ↓ 验证层级标签与引用
026 手动选择一个全局 MipLevel
    ↓ 验证不同粗细集合可被绘制
031-034 多线程/多 Pass 遍历
    ↓
038 使用投影尺度与 MaxParentLODError 决定是否继续访问
```

038 的 `ShouldVisitChild` 已进入屏幕误差方向，但并不代表完整 UE 5.5.4 的 LOD、流送和遮挡系统已复刻。其并发写入风险与简化条件见 [阶段 9](stage_09_visitnode_layered_bvh_culling.md)。

## 9. 为什么完整 Nanite 使用 Cluster DAG，而不是简单全局 Mip

如果整个物体只选择一个全局层级，会产生两个问题：

1. 物体近端细节不足，或者远端浪费大量三角形；
2. 层级切换粒度过粗，成本与画质变化明显。

Cluster 级选择允许同一物体的不同部分处于不同精度。原始演讲还说明，构建过程会对 Cluster 分组、合并、简化再拆分，因此结构更接近 DAG 而非单纯树；分组决定还能避免相邻 Cluster 独立选择造成裂缝。

当前项目保留了足以学习“层级引用 → leaf range → Cluster”的子集，但未实现完整的 crack-free group dependency、运行时流送 cut 和页面依赖修补。

## 10. RenderDoc / Buffer 验证任务

仓库当前没有 `.rdc`，所以这里列的是可执行验收步骤。

### 10.1 验证 016 的单线程遍历

1. 定位 `ClusterSelection` Dispatch；
2. 确认 dispatch 为 `1 × 1 × 1`；
3. 检查 Root Signature 的 `HierarchyBuffer` 与 `OutResult`；
4. 在 Dispatch 后按 `uint` 查看 `OutResult`；
5. 从 root 记录开始，手工核对前几项 `ChildStartReference` 是否落在 0..20 的 node 范围。

### 10.2 验证 017 的 84 个槽位

按每条 `uint4` 16 字节解释输出尾部：

```text
nodeIndex | childIndex | childRef | fieldBits9To13
```

确认输出包含 disabled slot，证明代码没有 leaf-only 过滤。不要只截取“看起来合理”的几项。

### 10.3 验证 026 的手动层级集合

对至少两个手动值记录：

| Mip 值 | 匹配 leaf 数 | `totalClusterCount` | Draw instance count | 画面差异 |
|---:|---:|---:|---:|---|
| 待测 | 待测 | 待测 | 待测 | 待测 |
| 待测 | 待测 | 待测 | 待测 | 待测 |

若 `totalClusterCount` 和间接绘制的 `InstanceCount` 不一致，应优先检查 UAV 写入、Barrier 和参数 Buffer 偏移。

建议截图：

```text
stage04_01_single_thread_dispatch.png
stage04_02_hierarchy_output_uint4.png
stage04_03_manual_mip_draw_args.png
stage04_04_two_mip_comparison.png
```

## 11. 高频误区纠正

### 误区 1：016 已经是 GPU 并行 BVH 遍历

错误。它在 GPU 上运行，但只有一个线程；“GPU 执行”与“GPU 并行”不是同义词。

### 误区 2：017 只打印叶子

错误。循环对所有节点和所有 child slot 无条件写入。

### 误区 3：`NumPages` 就是 MipLevel

只对本项目 019 以后自定义导出的叶子位段成立；对标准 UE 数据不成立。

### 误区 4：手动 MipLevel 等于自动 LOD

错误。手动 Mip 是调试全局筛选；自动 LOD 是基于当前视图误差的局部层级切割。

### 误区 5：层级节点深度等于几何 MipLevel

不一定。DAG、分组、构建策略和数据复用都可能让“遍历深度”与“几何标签”不是简单一一对应。

## 12. 面试表达

### 10 秒版

```text
016 用单线程 compute shader 和两个逻辑队列完成了层序 Hierarchy 遍历；017 把 21×4 个槽位的引用与位段写到调试 Buffer。项目从 019 起复用了标准 NumPages 位段保存自定义 MipLevel，所以它只能按项目格式解释，不能泛化成 UE 原生语义。
```

### 1 分钟版

```text
这一阶段先验证 Hierarchy 的运行时推进方式。shader 从 node 0 开始，逐个读取每个节点的 4 个 child slot，把非叶子的 ChildStartReference 追加到下一层队列，当前层耗尽后再处理下一层。实现虽然在 compute shader 中，但 numthreads 是 1，所以主要用于验证数据与队列逻辑。017 又把全部 84 个槽位写入输出供检查，并不是只过滤叶子。需要特别注意，UE 打包字段中的 NumPages 本来是页数量；项目自定义 exporter 从 019 起把 bits 9..13 改写成 MipLevel，后续 026 才用它做手动几何层级筛选。真正自动 LOD 还要根据投影误差形成视图相关的层级切面。
```

## 13. 常见追问与参考回答

### Q1：为什么从根向下遍历？

根或高层表示更粗的几何代理。只有当前视图需要更多细节时才继续访问子级，才能让工作量与屏幕需求相关，而不是与源模型总三角形数线性相关。

### Q2：当前层队列和下一层队列为什么要分开？

它们明确了层级推进边界，便于计算下一轮工作量、生成 Dispatch 参数，并避免本轮新增工作立即干扰本轮消费。

### Q3：`ChildStartReference` 为什么有两种解释？

内部节点时它指向另一个 Hierarchy node；叶子时它编码 page 与 cluster 起点。解释方式必须由 leaf/loaded/enable 语义决定。

### Q4：MipLevel 为什么只是调试入口？

因为它给出离线粗细标签，却没有考虑相机、投影、分辨率、误差和局部空间差异。它适合证明每级数据可访问，不足以决定最终运行时 LOD。

### Q5：为什么说完整结构是 DAG 思维？

Nanite 构建会把多个 Cluster 分组、合并简化再拆分，父子替代关系不是简单独立二叉树；运行时选择还要维持一个无裂缝、数据可驻留的有效 cut。

## 14. 自测题

1. 用自己的话解释 `currentArgCount` 何时变为 `nextArgCount`。
2. 证明 017 输出的是 84 个槽位而非仅 leaf。
3. 写出标准 `Misc2` 三段位域，并说明本项目改写了哪一段。
4. 比较“Hierarchy 深度”“构建 MipLevel”“屏幕空间 LOD”三个概念。
5. 说明 020 为什么只能保留最后一个匹配项。
6. 说明把 016 并行化时需要新增哪些计数器与同步契约。

## 15. 延伸资料

- [阶段 1：BVH 与 Hierarchy 基础](stage_01_bvh_hierarchy_basics.md)
- [阶段 2：叶子节点与分页数据](stage_02_leaf_nodes_and_paged_data.md)
- [阶段 9：VisitNode 与分层 BVH Cull](stage_09_visitnode_layered_bvh_culling.md)
- [Epic：Nanite Technical Details](https://dev.epicgames.com/documentation/en-us/unreal-engine/nanite-technical-details)
- [Brian Karis：Nanite—A Deep Dive（SIGGRAPH 2021 PDF）](https://advances.realtimerendering.com/s2021/Karis_Nanite_SIGGRAPH_Advances_2021_final.pdf)

下一阶段暂时放下真实 Cluster 数据，先用一个硬编码三角形验证硬件光栅管线本身。

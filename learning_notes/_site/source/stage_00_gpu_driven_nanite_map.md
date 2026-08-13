# 阶段 0 - GPU-driven 几何管线与 Nanite 知识体系地图

状态：已建立首版和 BattleFire 目录映射，待结合 GAMES104 视频和 PDF 继续补充证据。

> 范围说明：本页先讲完整 Nanite 的通用架构，再映射到 038 教学项目。038 只实现其中的简化子集；当前 `ClusterCull` 只有 LOD Error 阈值过滤，只有硬件光栅路径，且没有视锥、HZB、背面锥或软件光栅。项目事实与完整 UE 对照不能混写。

## 本阶段目标

阶段 0 不深读源码，也不推论文公式。目标是先建立 Nanite 的整体坐标系：

- Nanite 为什么属于 GPU-driven geometry pipeline。
- Nanite 为什么不能只理解成自动 LOD。
- 离线构建和运行时渲染的边界在哪里。
- `Cluster / Hierarchy / Page / Culling / Rasterization / VisBuffer` 分别站在管线的什么位置。
- BattleFire 文章和 PDF 概念如何映射到本地 DX12 实践工程。

## 资料顺序

```text
0. GAMES104 第 22 节：GPU驱动的几何管线 - Nanite
1. BattleFire 图形学宝典：使用D3D手搓Nanite
2. nanite-for-educators-and-students-2-b01ced77f058.pdf
3. Journey_to_Nanite.pdf
4. Karis_Nanite_SIGGRAPH_Advances_2021_final.pdf
5. Quadric Error Metrics.pdf
6. Nanite - Multiresolution structures for interactive visualization of very large 3D datasets.pdf
7. Nanite+GPU+Driven+Materials.pdf
```

## BattleFire 文章定位

链接：

```text
https://edu.battlefire.cn/#/readtext?bid=129&name=%E6%89%8B%E6%90%93%E8%99%9A%E5%B9%BB5.5.4%E4%B8%AD%E7%9A%84Nanite
```

浏览器确认可访问：

```text
标题：使用D3D手搓Nanite - 图形学宝典
当前可见页：3/9
当前可见章节：代码实践 / BVH数据 / 虚幻NaniteBuild
```

它在学习体系里的作用：

```text
GAMES104
   -> 帮助建立 GPU-driven geometry pipeline 的宏观位置

BattleFire 图形学宝典
   -> 对齐本地 006-038 阶段演化

Karis / Journey / QEM PDF
   -> 补理论来源、设计动机和权威表达

038 最终工程 + RenderDoc
   -> 作为代码讲解、调试和资源流验证的主线

006-037 阶段目录
   -> 作为功能演化和差异对照
```

当前已读到的关键点：

- 每个 NaniteMesh 对应一棵 BVH 树。
- BVH 节点在内存中顺序存储。
- 每个 BVH node 内部包含 4 个 child。
- child 可能是叶子节点，也可能指向另一个 BVH 节点。
- 叶子节点指向若干 Cluster，并能解码出 Cluster 所在分页和范围。

阶段 0 只用它建立“文章 -> 本地工程”的路线感。后续进入阶段 1 时，代码讲解以 `038实现虚幻的LOD自动切换逻辑` 为主线，`006-008` 只用来解释 BVH / Hierarchy 的演化入口。

## BattleFire 1-9 页 -> 本地阶段映射

读取方式：

```text
阶段 0 只抽取页标题、关键章节名和“详情参考视频”名。
后续每个项目阶段再精读对应页，不在阶段 0 吃完整文章。
```

| BattleFire 页 | 页标题 / 章节信号 | 对应本地阶段 | 本地目录 / 主题 | 阶段 0 结论 |
|---|---|---|---|---|
| 1/9 | `简介`、`Nanite Build`、`Culling`、`Rasterization`、`Streaming`、`Shading`、`VisBuffer64` | 阶段 0 总览 | 知识地图，不对应单一目录 | 文章先把 Nanite 拆成 build、culling、rasterization、streaming、shading 和 VisBuffer64，适合做全局路线图。 |
| 2/9 | `Nanite的核心目标`、`参考源码`、`Karis的视频`、`正式进入Nanite` | 阶段 0 + 阶段 1 | 目标认知；`006-008` 的 BVH / Hierarchy 入口 | 这一页把“无极 LOD”和核心数据结构作为入口，并点出 BVH 组织、四叉树和主干逻辑。 |
| 3/9 | `代码实践`、`BVH数据`、`虚幻NaniteBuild` | 阶段 1 | `006`、`007单线程遍历BVH的所有节点`、`008通过数据画出NaniteMesh的BVH树` | 这一页正式进入 BVH 数据：NaniteMesh 对应 BVH，BVH node 有 4 个 child，child 可能是叶子或继续指向节点。 |
| 4/9 | `在GPU上把玩数据` | 阶段 1 + 阶段 2 | `007-008` BVH 遍历 / 画树；`009-010` 叶子节点、Cluster 信息、分页加载后 BVH | 这一页从“看结构”推进到“打印叶子和分页后的叶子”，对应阶段 1、2 的证据入口。 |
| 5/9 | `构建最小系统` | 阶段 3 + 阶段 4 + 阶段 5 + 阶段 6 前半 | `011-015` 最小系统；`016-017` 按层遍历 / MipLevel；`018` 第一个三角形；`019-020` NaniteMesh / MipLevel=10 | 这一页把框架、VisBuffer64、SwapChain、硬件光栅、按层遍历和第一批 ClusterPageData 串起来。 |
| 6/9 | `逻辑串联` | 阶段 6 + 阶段 7 + 阶段 8 + 阶段 9 + 阶段 10 前半 | `021-022` 读 Cluster 渲染；`023-025` VisBuffer64 / 多 Cluster；`026-030` LOD、深度、UE 矩阵；`031-034` VisitNode / 分层剔除；`035` 新硬件光栅内存 | 这一页覆盖最长的工程串联：从能画 Cluster，到 VisBuffer64、多 Cluster、矩阵对齐、VisitNode 和多 pass BVH 剔除。 |
| 7/9 | `自动化LOD` | 阶段 10 | `036插入ClusterCull的渲染节点`、`037新的ClusterPageData数据结构`、`038实现虚幻的LOD自动切换逻辑` | 文章目标是从 BVH 输出候选 Cluster，再按误差阈值筛选并观察距离变化；038 的 W/S 常量上传链路仍需修正和实帧验证。 |
| 8/9 | `虚幻里的HWRasterize`、`Primitive Shader的开关`、`Mesh Shader的开关`、`开启VS+PS流程`、`虚幻里的RasterBinInit` | 阶段 5 / 阶段 10 的虚幻源码补充 | 硬件光栅相关阶段；更多是 UE 原版 HWRasterize 背景 | 本地实践工程主要走简化硬件光栅路径；这一页后续用于对比 UE 原版 Primitive Shader / Mesh Shader / VS+PS 选择。 |
| 9/9 | `简介`、`ToDo` | 后续扩展 | 当前 006-038 主线外 | 这一页是 Nanite Everything 和后续方向，不作为当前 006-038 面试主线的重点。 |

一句话路线：

```text
BattleFire 1-2 页建立目标和总图；3-4 页对应 BVH / Hierarchy / 叶子分页；5-6 页对应最小系统、VisBuffer64、Cluster 渲染、LOD 参数和 VisitNode；7 页对应 ClusterCull 与自动 LOD；8-9 页作为 UE 原版光栅化和后续扩展背景。
```

阶段推进规则：

```text
所有阶段的代码讲解优先基于 038 最终工程。
阶段 1 精读 BattleFire 2-4 页中的 BVH / Hierarchy 片段，006-008 作演化对照。
阶段 2 精读 BattleFire 4 页中的叶子节点、Cluster 和分页片段，009-010 作演化对照。
阶段 3-6 精读 BattleFire 5 页，011-022 作演化对照。
阶段 7-10 精读 BattleFire 6-7 页，023-037 作演化对照。
阶段 8 页只在讲 HWRasterize 与 UE 原版路径差异时补读。
```

## GPU-driven Geometry Pipeline 是什么

用 5-8 句话讲：

1. 传统渲染管线里，CPU 通常负责遍历场景、判断可见性、选择 LOD，并提交大量 draw call。
2. 当场景物体和几何细节变得非常多时，CPU 侧 draw call 提交、状态切换和逐对象调度会成为瓶颈。
3. GPU-driven geometry pipeline 的核心思想是让 CPU 提供大块数据和少量调度，让 GPU 自己完成更多选择、剔除和绘制准备。
4. 这些 GPU 侧工作通常包括 culling、LOD selection、work generation、indirect draw 或自定义光栅化。
5. 这样做的好处是减少 CPU 提交压力，并利用 GPU 的并行能力处理大量几何单元。
6. Nanite 可以看成 GPU-driven geometry pipeline 的代表实现之一，因为它把高模几何预处理成 Cluster 和 Hierarchy，再在运行时让 GPU 参与层级选择、Cluster 筛选和光栅化。
7. Nanite 的输出不是传统意义上直接着色后的颜色，而是先生成 Visibility Buffer，记录每个像素最终看到的几何身份和深度。

## Nanite 在 GPU-driven Pipeline 中的位置

```mermaid
flowchart TD
    A["传统高模资产"] --> B["离线构建 Cluster / Hierarchy / Page"]
    B --> C["运行时加载 HierarchyBuffer / ClusterPageData"]
    C --> D["GPU 层级遍历: NodeAndClusterCull"]
    D --> E["GPU Cluster 筛选: ClusterCull"]
    E --> F["GPU 光栅化: HWRasterize / SWRasterize"]
    F --> G["Visibility Buffer: VisBuffer64"]
    G --> H["Material Resolve / Visualization"]
    H --> I["SwapChain / 屏幕"]
```

关键理解：

```text
Nanite 不是只替你切 LOD。
Nanite 是把高精度几何变成可被 GPU 高效筛选、调度和光栅化的数据结构与运行时管线。
```

## Nanite 总管线

```text
高模资产
   ->
离线切分为 Cluster
   ->
构建 Cluster Group / Hierarchy / BVH
   ->
打包 ClusterPageData / Page
   ->
运行时加载 HierarchyBuffer 和 ClusterPageData
   ->
每帧根据相机遍历 Hierarchy
   ->
根据屏幕误差决定展开节点还是输出候选 Cluster
   ->
ClusterCull 进行 Cluster 级筛选
   ->
VisibleClustersSWHW
   ->
Hardware Rasterize
   ->
VisBuffer64
   ->
Visualization / Material Resolve
   ->
SwapChain / 屏幕
```

## 离线构建 vs 运行时渲染

```mermaid
flowchart LR
    subgraph Offline["离线构建"]
        A["高模 Mesh"] --> B["切分 Cluster"]
        B --> C["构建 Cluster Group"]
        C --> D["构建 Hierarchy / BVH"]
        D --> E["计算误差信息"]
        E --> F["打包 Page / ClusterPageData"]
    end

    subgraph Runtime["运行时渲染"]
        G["加载 HierarchyBuffer / ClusterPageData"] --> H["NodeAndClusterCull"]
        H --> I["ClusterCull"]
        I --> J["HWRasterize"]
        J --> K["VisBuffer64"]
        K --> L["Visualization / Material Resolve"]
    end

    F --> G
```

边界一句话：

```text
离线阶段负责把高模变成运行时可快速选择的数据结构；运行时阶段负责根据当前相机、屏幕误差和可见性，从这些数据里选出当前该画的 Cluster 并生成可见性结果。
```

## 核心概念表

| 概念 | 当前阶段要会说的话 | 本地实践工程对应 |
|---|---|---|
| `Cluster` | Nanite 的基本可绘制几何单元，比完整 Mesh 更细 | `packedCluster` / `ClusterPageData` |
| `Cluster Group` | 多个 Cluster 的上层组织，用来构建多分辨率层级 | PDF 重点，本地实践工程更多体现为层级构建结果 |
| `Hierarchy / BVH` | 运行时从粗到细选择 Cluster 的目录结构 | `mitsuba.bvh` / `HierarchyBuffer` |
| `Page / ClusterPageData` | 真正存放 Cluster 几何数据的分页数据 | `ClusterPageData` |
| `GPU Culling` | GPU 侧完成节点、Cluster 或实例的筛选 | `NodeAndClusterCull.hlsl` / `ClusterCull.hlsl` |
| `Rasterization` | 把可见 Cluster 转成像素级可见性结果 | `HWRasterize.hlsl` |
| `Visibility Buffer` | 每个像素记录看见的几何身份和深度，不是最终颜色 | `VisBuffer64` |

## 视频高频词

### Cluster

高模被切成许多小的几何块。运行时不是以完整模型为基本选择单位，而是以 Cluster 为更细粒度的选择和绘制单位。

### Hierarchy

Cluster 不能每帧全遍历，所以需要层级结构。运行时先判断粗层级是否需要展开，再决定是否进入更细节点。

### GPU Culling

GPU-driven 的关键是把大量筛选工作放到 GPU 上。`NodeAndClusterCull` 和 `ClusterCull` 可以理解为两个不同层次的 GPU 筛选阶段。

### Rasterization

筛选出 Cluster 后还需要光栅化。`HWRasterize` 负责读取可见 Cluster 对应的几何数据并进入光栅化流程。

### Visibility Buffer

Nanite 先解决“每个像素看见谁”，再进入后续材质或可视化。`VisBuffer64` 是几何阶段和后续 shading/visualization 之间的关键中间结果。

## 和本地实践工程的映射

```text
PDF / 视频 / 文章中的 Cluster
   -> ClusterPageData / packedCluster

PDF / 视频 / 文章中的 Hierarchy
   -> mitsuba.bvh / HierarchyBuffer

PDF / 视频 / 文章中的 runtime traversal
   -> NodeAndClusterCull.hlsl

PDF / 视频 / 文章中的 GPU cluster culling
   -> ClusterCull.hlsl

PDF / 视频 / 文章中的 hardware rasterization
   -> HWRasterize.hlsl

PDF / 视频 / 文章中的 Visibility Buffer
   -> VisBuffer64
```

阶段 0 只建立映射，不深入逐行源码。后续代码讲解和调试优先基于这些 038 最终工程文件：

```text
038实现虚幻的LOD自动切换逻辑/App.cpp
038实现虚幻的LOD自动切换逻辑/Nanite.cpp
038实现虚幻的LOD自动切换逻辑/Res/Shader/NodeAndClusterCull.hlsl
038实现虚幻的LOD自动切换逻辑/Res/Shader/ClusterCull.hlsl
038实现虚幻的LOD自动切换逻辑/Res/Shader/HWRasterize.hlsl
038实现虚幻的LOD自动切换逻辑/Res/Shader/Visualization.hlsl
```

## RenderDoc 验证目标

阶段 0 不要求正式分析每个 buffer。以下是下一次抓帧要确认的主 pass 链，不是已完成证据：

```text
RasterClear
-> NodeAndClusterCull
-> ClusterCull
-> HWRasterize
-> Visualization
-> SwapChain
```

仓库当前只有缩略图：

```text
038实现虚幻的LOD自动切换逻辑/_renderdoc_test/Nanite38_thumb.png
```

当前没有可打开、可复核事件和资源的 `.rdc`。缩略图只能说明产生过画面，不能证明 pass 顺序、资源绑定或字段内容。

## 3 分钟面试总述

```text
Nanite 主要解决的是超高精度几何资产在实时渲染中的细节管理问题。传统方案通常需要美术手工制作多级 LOD，并在运行时按距离切换，这会增加资产制作成本，也很难精细地适配每个像素真正需要的几何细节。

Nanite 的做法是先在离线阶段把高模切成很多小的 Cluster，再把这些 Cluster 组织成多分辨率的 Hierarchy，并把真正的几何数据打包成 Page 或 ClusterPageData。这样运行时就不需要直接处理完整高模，而是可以从层级结构中快速选择当前视角下需要的 Cluster。

在完整架构中，运行时会根据相机、投影矩阵和屏幕空间误差遍历 Hierarchy。如果某个节点当前已经足够精细，就输出对应的候选 Cluster；如果不够精细，就继续展开到更细层级。随后还会进行 Cluster 级可见性判断和光栅路径分类，再把结果写入 Visibility Buffer。038 项目只实现了这条链路的简化版本：层级/Cluster 的误差阈值判断、硬件光栅以及 Page/Cluster 调试标识。

从工程实现角度看，可以把这条链路拆成几个关键模块：Hierarchy 负责层级选择，ClusterPageData 提供实际几何数据，ClusterCull 负责 Cluster 级筛选，Rasterization 写入 Visibility Buffer，后续再进入材质解析或调试可视化。面试时应先说完整架构，再明确亲自验证的是哪个简化子集，不把项目原型包装成完整 UE 实现。
```

## 坑点与应对

### 坑点 1：把 Nanite 简化成自动 LOD

应对：

```text
自动 LOD 只是表层结果。Nanite 的核心是离线构建多分辨率 Cluster 数据，运行时根据视角、屏幕误差和可见性选择 Cluster，再通过 GPU 驱动的光栅化和 Visibility Buffer 完成绘制。
```

### 坑点 2：直接看代码导致每个 buffer 都像凭空出现

应对：

```text
先用视频、BattleFire 文章和 PDF 建立概念地图，再把 Cluster、Hierarchy、Page、VisBuffer 映射到项目资源和 pass。
```

### 坑点 3：只讲几何选择，不讲 Visibility Buffer

应对：

```text
Nanite 不只是选出要画的 Cluster，还要把几何可见性结果写到 Visibility Buffer，后续材质或可视化阶段再读取它。
```

## 阶段 0 小测

当前参考答案，后续仍要用 `038` 代码和 RenderDoc 继续校准：

1. 为什么 Nanite 不能简单理解成自动 LOD？

   因为传统 LOD 通常是预先制作的离散层级，运行时多按距离或规则切换有限几级；Nanite 的核心是离线构建 Cluster / Hierarchy / Page 等多分辨率数据，运行时根据视角、可见性和屏幕误差选择当前需要的 Cluster。自动 LOD 是结果之一，不是完整定义。

2. `HierarchyBuffer` 和 `ClusterPageData` 的职责区别是什么？

   `HierarchyBuffer` 存的是层级选择需要的节点信息，例如 child 关系、包围信息、误差信息或指向 Cluster 范围的引用。它更像运行时遍历的目录或导航结构。

   `ClusterPageData` 存的是可被绘制的 Cluster 几何数据和相关元数据，例如顶点、索引、压缩格式、边界信息等。它是真正给光栅化阶段取几何数据的地方。

   更准确地说：`NodeAndClusterCull` 读取 `HierarchyBuffer` 做层级选择，输出候选 Cluster；后续 culling / rasterization 再根据 Cluster 引用读取 `ClusterPageData`。

3. 运行时为什么不直接遍历所有 Cluster？

   因为高模切分后 Cluster 数量可能非常大，逐个处理会让 culling、LOD selection 和绘制准备成本失控。Hierarchy 允许运行时先判断粗粒度节点，再根据屏幕误差等条件决定继续展开还是停止并输出候选 Cluster；完整实现还会结合更多可见性条件。038 当前只可直接证明误差选择，不能声称已经实现视锥或遮挡剔除。

4. `VisBuffer64` 为什么不是最终颜色 Buffer？

   它是 Visibility Buffer，中间结果记录的是“这个像素最终看见了哪个几何单元以及对应深度”等可见性信息，而不是直接存最终颜色。调试实现里后续 `Visualization` 会把它转成调试颜色；完整渲染管线中还会进入材质解析或 shading 阶段。

5. 用一句话说清离线构建阶段和运行时渲染阶段的边界。

   离线构建负责把高模处理成可运行时快速选择和访问的 Cluster / Hierarchy / Page 数据；运行时负责基于当前相机、可见性和屏幕误差选择并光栅化这些数据，不再做高成本网格重建或简化。

## 待补充

- GAMES104 第 22 节实际观看后的 5-8 句话总结。
- PDF 快速阅读后的具体页码或图示定位。
- RenderDoc 中 pass 链截图或事件名记录。

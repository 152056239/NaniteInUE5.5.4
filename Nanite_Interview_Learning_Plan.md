# Nanite DX12 Project Learning Plan for Interview-Oriented Mastery

## 0. 学习目标

本计划的目标不是做短期面试突击，也不是工作级完整复刻 UE5 Nanite 源码，而是在面试边界内系统掌握 Nanite 核心框架。

最终你需要达到的能力：

- 能画出 Nanite 从高模资产到屏幕输出的完整管线。
- 能解释离线构建和运行时渲染分别解决什么问题。
- 能讲清 `Cluster`、`Hierarchy/BVH`、`ClusterPageData`、`VisBuffer64`、`ClusterCull`、`HWRasterize` 的作用。
- 能结合自己的代码实践说明每个模块如何落地，但面试表达中不暴露学习目录和阶段编号。
- 能用 RenderDoc 证明每个关键 pass 的输入、输出和资源流动。
- 能区分论文/UE5 完整 Nanite 与简化 DX12 实现的差异。
- 面试被追问时，能顺着架构推理，而不是只背概念。

## 1. 总体学习原则

每个模块都按同一套结构学习：

```text
模块在总管线的位置
-> 为什么需要它
-> 输入是什么
-> 输出是什么
-> 项目实现在哪里
-> RenderDoc 如何验证
-> 面试如何表达
-> 常见追问和项目应对
```

不做三件事：

- 不逐文件夹流水账式汇报。
- 不重度啃 PDF，不做论文复述。
- 不把简化实践工程说成完整 UE5 Nanite。

资料、代码、RenderDoc 的定位：

```text
PDF       -> 理论来源和设计动机
GAMES104  -> 中文框架课，用来快速建立 Nanite 总体认知
BattleFire -> 项目主线文章，用来对齐本地 006-038 阶段实现
代码      -> 本地实践工程的实现
RenderDoc -> 一帧内真实资源流动的证据
面试表达  -> 把理解压缩成可讲清楚的话
```

代码讲解基准：

```text
阶段编号仍按 006-038 的教学演进推进。
整体代码解释、调试和 RenderDoc 证据，优先基于 038实现虚幻的LOD自动切换逻辑。
006-037 主要用于解释功能是如何一步步演化出来的，不作为每次代码讲解的主战场。
```

这样做的原因：

- `038` 是最终串起来的工程，资源、pass、shader 和 RenderDoc 抓帧最完整，方便统一调试。
- `006-037` 的价值是解释“为什么后来要这样写”，适合作为历史对照。
- 面试表达应该围绕最终运行时主链路讲，不能陷入多个阶段目录的流水账。

面试口径隔离：

```text
内部讲解可以出现：
038、006-037、阶段编号、BattleFire、教学工程目录、具体文件名。

面试表达不要出现：
038、006-037、阶段编号、BattleFire、教学工程、学习计划、目录名。

面试表达应该出现：
Nanite 架构、数据结构、输入输出、运行时链路、工程取舍、可验证的实现理解。
```

## 2. Nanite 总架构图

必须先把这条主线背熟并能画出来：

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
ClusterCull 筛出可见 Cluster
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

面试中的一句话总述：

```text
Nanite 的核心不是简单替代传统 LOD，而是把超高精度网格预处理成可分层选择的 Cluster 结构，运行时根据视角和屏幕误差从层级结构中选择当前需要的可见 Cluster，再通过 GPU 驱动的光栅化与 Visibility Buffer 完成绘制。
```

## 3. 配套 PDF 使用方式

在进入 `006-038` 项目阶段之前，先用现有 PDF 做一次轻量框架学习。目标不是读完论文，而是建立 Nanite 知识体系地图。

阶段 0 的产出必须是：

```text
1. 一张 Nanite 知识体系总图
2. 一张离线构建 vs 运行时渲染边界图
3. 一份核心概念表：Cluster / Group / Hierarchy / Page / Culling / Rasterization / VisBuffer
4. 一段 3 分钟总述：Nanite 是什么、为什么需要、整体怎么跑
```

这一步完成后，再进入项目文件夹阶段学习。

## 3.1 配套视频使用方式

### GAMES104 第 22 节：GPU驱动的几何管线 - Nanite

来源：

- B 站：`22.GPU驱动的几何管线-nanite (Part 1) | GAMES104-现代游戏引擎：从入门到实践`
- BV 号：`BV1Et4y1P7ro`
- 合集下半部分：`BV17G4y1x7VX`
- 用途：作为阶段 0 的中文框架课，帮助建立 Nanite 在现代游戏引擎 GPU-driven geometry pipeline 中的位置。

学习定位：

```text
它不是替代 Karis / Journey PDF 的一手资料，
而是用中文讲法帮你先建立“Nanite 为什么属于 GPU 驱动几何管线”的整体认知。
```

重点关注：

- 传统 CPU-driven draw call 管线为什么会遇到瓶颈。
- GPU-driven pipeline 的核心思想：让 GPU 自己完成更多选择、剔除和绘制调度。
- Nanite 如何把超高模几何组织成可被 GPU 高效选择的数据。
- Cluster / Hierarchy / Culling / Rasterization / Visibility Buffer 在一条 GPU 几何管线中的关系。
- Nanite 与传统 LOD、传统 mesh draw、GPU culling 的区别。

不重度关注：

- 不逐字整理视频笔记。
- 不把视频里的所有引擎背景内容都展开。
- 不把视频讲法当成唯一标准，关键概念仍要回到 Karis SIGGRAPH 和本地代码验证。

阶段 0 看视频的产出：

```text
1. 用 5-8 句话总结 GPU-driven geometry pipeline 是什么。
2. 画出 Nanite 在 GPU-driven pipeline 中的位置。
3. 提炼 5 个面试高频词：
   Cluster / Hierarchy / GPU Culling / Rasterization / Visibility Buffer
4. 把视频中的概念映射到本地实践工程：
   NodeAndClusterCull / ClusterCull / HWRasterize / VisBuffer64
```

面试表达：

```text
我理解 Nanite 不能只当成自动 LOD，它更像 GPU-driven geometry pipeline 的一个代表实现。离线阶段把高模组织成 Cluster 和 Hierarchy，运行时尽量让 GPU 完成层级遍历、Cluster 筛选和光栅化，最后写入 Visibility Buffer。它的重点不是把几个传统 LOD 自动切换，而是把几何细节选择、可见性判断和绘制调度放进更细粒度、更 GPU-friendly 的运行时流程里。
```

## 3.2 配套文章使用方式

### BattleFire 图形学宝典：使用D3D手搓Nanite

来源：

- 链接：`https://edu.battlefire.cn/#/readtext?bid=129&name=%E6%89%8B%E6%90%93%E8%99%9A%E5%B9%BB5.5.4%E4%B8%AD%E7%9A%84Nanite`
- 标题：`使用D3D手搓Nanite - 图形学宝典`
- 用途：作为本地 `006-038` 阶段学习的主线文章，把理论概念和本地 DX12 实践工程接起来。

学习定位：

```text
GAMES104 用来建立 GPU-driven geometry pipeline 的宏观背景。
BattleFire 文章用来对齐本地“手搓 UE5.5.4 Nanite”的工程阶段。
Karis / Journey / QEM 等 PDF 用来补理论来源、设计动机和面试权威表述。
本地代码和 RenderDoc 用来做最终工程证据。
```

重点关注：

- 文章如何把 UE5.5.4 Nanite 的概念拆到可运行的 DX12 实践工程里。
- 每一页提到的工程阶段，分别对应本地哪个编号目录。
- 文章里的 BVH、Page、Cluster、VisBuffer、ClusterCull、HWRasterize 描述如何映射到本地源码。
- 文章提到的 UE NaniteBuild / 数据导出 / runtime pass 链路，哪些是简化实现保留的，哪些是完整 UE5 才有的。

不重度关注：

- 不把文章当成完整 UE5 Nanite 源码说明。
- 不逐字搬运文章内容。
- 不只看文章结论，关键资源流仍要用本地代码和 RenderDoc 验证。

阶段学习中的使用方式：

```text
每进入一个项目阶段：
1. 先读 BattleFire 对应页，明确这个阶段在做什么。
2. 再看 038 最终工程中对应模块的关键源码和 shader。
3. 必要时回看 006-037 对应编号目录，解释该功能的演化过程。
4. 再用 RenderDoc 或程序输出找证据。
5. 最后压缩成 1 分钟面试表达。
```

学习方法口径，不用于面试：

```text
内部学习时，可以把 BattleFire 的手搓 Nanite 文章当作项目主线，因为它直接对应本地 006-038 的阶段实现。但它不是面试表达原文；真正面试时只讲 Nanite 架构、数据流和可泛化实现理解。
```

### Journey_to_Nanite.pdf

用途：理解 Nanite 为什么出现。

重点关注：

- 传统 LOD 和高模资产管线的痛点。
- Virtualized Geometry 的设计动机。
- Nanite 想把“几何细节管理”从人工资产制作转成系统自动处理。

### Karis_Nanite_SIGGRAPH_Advances_2021_final.pdf

用途：核心技术主资料。

重点关注：

- Cluster / Cluster Group。
- Hierarchy traversal。
- LOD selection / screen-space error。
- Software rasterization vs hardware rasterization。
- Visibility Buffer。
- Streaming 和 page-based 数据组织。

### Nanite - Multiresolution structures for interactive visualization of very large 3D datasets.pdf

用途：多分辨率结构背景。

重点关注：

- 为什么大规模几何需要多分辨率层级。
- 先粗后细、按需展开的思想来源。

### Quadric Error Metrics.pdf

用途：理解误差度量的思想。

重点关注：

- 离线简化需要衡量误差。
- 运行时 LOD 判断依赖离线记录的误差信息。
- 不要求推导完整矩阵公式。

### Nanite+GPU+Driven+Materials.pdf

用途：后期进阶材料。

重点关注：

- Nanite 几何可见性结果如何进入材质阶段。
- GPU-driven material pipeline 与 Visibility Buffer 的关系。

## 3.5 阶段 0 | PDF 框架认知 | Nanite 知识体系地图

模块定位：

```text
在进入项目代码前，先建立 Nanite 的整体知识坐标系。
```

必须真正懂：

- Nanite 解决的是高精度几何资产在实时渲染中的细节管理问题。
- Nanite 可以分成离线构建和运行时渲染两个大阶段。
- 离线阶段负责生成可被运行时快速选择的数据结构。
- 运行时阶段负责根据相机和屏幕误差选择可见 Cluster 并完成绘制。
- Visibility Buffer 是 Nanite 几何阶段和后续材质/可视化阶段之间的关键中间结果。

阶段 0 观看/阅读顺序：

```text
0. GAMES104 第 22 节：GPU驱动的几何管线 - Nanite
   目标：先用中文课程建立 GPU-driven geometry pipeline 和 Nanite 的整体位置。
   读法/看法：只抓主线，不逐字记笔记。

1. BattleFire 图形学宝典：使用D3D手搓Nanite
   目标：建立本地 DX12 实践工程和 Nanite 概念之间的阶段映射。
   读法/看法：阶段 0 只浏览总目录和当前可访问页，后续每个项目阶段再精读对应页。

2. nanite-for-educators-and-students-2-b01ced77f058.pdf
   目标：建立最粗的概念。
   读法：只读整体介绍、适用场景、传统 LOD 对比。

3. Journey_to_Nanite.pdf
   目标：理解为什么需要 Nanite。
   读法：重点看动机、传统几何管线痛点、Virtualized Geometry 的提出。

4. Karis_Nanite_SIGGRAPH_Advances_2021_final.pdf
   目标：建立技术主干。
   读法：重点找 Cluster、Hierarchy、Culling、Rasterization、Visibility Buffer、Streaming。

5. Quadric Error Metrics.pdf
   目标：知道误差度量从哪里来。
   读法：只理解“简化需要误差度量”，不推公式。

6. Nanite - Multiresolution structures for interactive visualization of very large 3D datasets.pdf
   目标：理解多分辨率层级思想背景。
   读法：只看多分辨率结构和按需细化思想。

7. Nanite+GPU+Driven+Materials.pdf
   目标：知道 VisBuffer 之后还有材质解析。
   读法：放到后期，只先建立位置感。
```

阶段 0 知识体系图：

```text
问题背景
   ->
传统 LOD / 手工资产层级成本高
高模直接实时渲染成本高
   ->
Nanite 目标
   ->
自动管理几何细节
按屏幕可见性选择需要的 Cluster
   ->
离线构建
   ->
Cluster
Cluster Group
Hierarchy / BVH
Page / Streaming Data
Error Metrics
   ->
运行时选择
   ->
View / Projection
Screen-space Error
Node Culling
Cluster Culling
LOD Selection
   ->
光栅化
   ->
Software Rasterization
Hardware Rasterization
ExecuteIndirect / GPU-driven draw
   ->
Visibility Buffer
   ->
记录每个像素看到的 Cluster 和深度
   ->
Material / Visualization
   ->
最终屏幕输出
```

阶段 0 和本地实践工程的连接：

```text
PDF 中的 Cluster
   -> 对应项目中的 ClusterPageData / packedCluster

PDF 中的 Hierarchy
   -> 对应项目中的 mitsuba.bvh / HierarchyBuffer

PDF 中的 runtime traversal
   -> 对应项目中的 NodeAndClusterCull.hlsl

PDF 中的 cluster culling
   -> 对应项目中的 ClusterCull.hlsl

PDF 中的 hardware rasterization
   -> 对应项目中的 HWRasterize.hlsl

PDF 中的 Visibility Buffer
   -> 对应项目中的 VisBuffer64
```

源码定位：

- 阶段 0 不深读源码，只建立映射关系。
- 对照文件：
- `038实现虚幻的LOD自动切换逻辑/App.cpp`
- `038实现虚幻的LOD自动切换逻辑/Nanite.cpp`
- `038实现虚幻的LOD自动切换逻辑/Res/Shader/NodeAndClusterCull.hlsl`
- `038实现虚幻的LOD自动切换逻辑/Res/Shader/ClusterCull.hlsl`
- `038实现虚幻的LOD自动切换逻辑/Res/Shader/HWRasterize.hlsl`
- `038实现虚幻的LOD自动切换逻辑/Res/Shader/Visualization.hlsl`

RenderDoc 验证：

- 阶段 0 不要求正式抓帧分析。
- 只需抓一帧确认最终工程存在这条 pass 链：

```text
RasterClear
-> NodeAndClusterCull
-> ClusterCull
-> HWRasterize
-> Visualization
-> SwapChain
```

面试表达：

```text
我会先把 Nanite 分成离线构建和运行时渲染两部分理解。离线阶段把高模切成 Cluster，构建 Hierarchy，并打包成 Page 数据；运行时根据相机和屏幕误差遍历 Hierarchy，选择当前需要的可见 Cluster，再通过硬件或软件光栅写入 Visibility Buffer，最后进入材质解析或可视化阶段。这条链路的核心是用层级结构和屏幕误差控制几何细节，而不是简单做距离 LOD 切换。
```

坑点与项目应对：

- 坑点：一开始直接看代码，导致每个 buffer 都像凭空出现。
- 应对：先用 PDF 建立概念地图，再把 PDF 概念映射到项目资源和 pass。

- 坑点：把 Nanite 简化成“自动 LOD”。
- 应对：强调 Nanite 是离线构建多分辨率 Cluster 数据，加运行时可见性与屏幕误差驱动选择。

- 坑点：只讲几何选择，不讲 VisBuffer 和材质阶段。
- 应对：阶段 0 先建立 VisBuffer 在几何和材质/可视化之间的位置。

## 4. 项目阶段路线

### 代码讲解方式

后续每个阶段都按“双视角”理解：

```text
学习阶段视角：
   006-037 告诉我们功能是如何逐步加上去的。

最终工程视角：
   038 告诉我们这些功能在完整运行时主链路里最终长什么样。
```

因此每阶段看代码时默认：

```text
1. 先用该阶段目录理解演化动机。
2. 再以 038 最终工程为代码讲解和调试基准。
3. RenderDoc 证据优先来自 038 的最终 pass 链。
4. 只有解释“为什么会演化到这里”时，才回看 006-037 的阶段目录。
```

阶段交付物中的“项目源码位置”也要同时包含：

```text
演化位置：006-037 中该功能首次出现或被逐步搭建的位置。
最终位置：038 中该功能在完整链路里的实际实现位置。
```

### 阶段 1 | 006-008 | BVH / Hierarchy 基础

模块定位：

```text
为运行时“从粗到细选择 Cluster”建立层级结构基础。
```

必须真正懂：

- 为什么不能每帧遍历所有 Cluster。
- BVH/Hierarchy 的作用是先粗筛，再决定是否继续深入。
- `HierarchyBuffer` 本质上是运行时选择的目录结构。

项目实现做到了什么：

- `006` 开始有基础 Nanite 数据读取和工程框架。
- `007单线程遍历BVH的所有节点` 跑通 BVH 遍历。
- `008通过数据画出NaniteMesh的BVH树` 把层级结构可视化出来。

源码定位：

- 演化位置：`007单线程遍历BVH的所有节点/Nanite.cpp`
- 演化位置：`008通过数据画出NaniteMesh的BVH树/Nanite.cpp`
- 最终位置：`038实现虚幻的LOD自动切换逻辑/Nanite.cpp`
- 最终位置：`038实现虚幻的LOD自动切换逻辑/Res/Shader/NodeAndClusterCull.hlsl`

RenderDoc 验证：

- 优先用 `038` 抓帧或已有抓帧确认 `NodeAndClusterCull` 读取层级相关资源。
- `006-008` 的价值是解释 BVH 从 CPU 打印、遍历和可视化阶段如何演化到最终 GPU 遍历。

面试表达：

```text
Nanite 需要层级结构，因为高模被拆成大量 Cluster 后，运行时不能直接遍历所有最细粒度数据。Hierarchy 允许系统先判断大范围是否值得继续展开，只有必要时才进入更细节点。
```

坑点与项目应对：

- 坑点：把 BVH 只理解成传统碰撞/射线加速结构。
- 应对：在 Nanite 语境里，BVH / Hierarchy 更重要的用途是 runtime selection，用于逐层筛选候选 Cluster。

### 阶段 2 | 009-010 | 叶子节点与分页数据加载

模块定位：

```text
把层级树和实际可绘制数据连接起来。
```

必须真正懂：

- 叶子节点通常指向真正的 Cluster 数据。
- 层级结构本身不是几何正文，它更像目录。
- Page/ClusterPageData 承担实际几何数据存储。

项目实现做到了什么：

- `009打印出BVH叶子节点的信息` 查看叶子节点。
- `010打印出加载完内存分页数据的BVH叶子节点` 连接分页数据和叶子节点。

源码定位：

- `009打印出BVH叶子节点的信息/Nanite.cpp`
- `010打印出加载完内存分页数据的BVH叶子节点/Nanite.cpp`
- 后续对照 `038实现虚幻的LOD自动切换逻辑/Nanite.cpp`

RenderDoc 验证：

- 抓初始化后一帧，看 `HierarchyBuffer` 和 `ClusterPageData` 是否作为 GPU 资源存在。
- 在 Pipeline State 中确认后续 pass 能绑定这些资源。

面试表达：

```text
Hierarchy 负责决定访问路径，ClusterPageData 负责存放真正的 Cluster 几何数据。运行时先查层级，再根据 pageIndex 和 clusterIndex 找到实际要画的 Cluster。
```

坑点与项目应对：

- 坑点：以为 BVH 节点里直接塞了所有顶点和索引。
- 应对：节点更多保存引用、误差、包围信息，真正几何数据在 ClusterPageData 中。

### 阶段 3 | 011-015 | Nanite 最小 DX12 渲染框架

模块定位：

```text
为后续 Nanite pass 搭建运行时 GPU 管线。
```

必须真正懂：

- Nanite 运行时不是单个 shader，而是一串 pass。
- 需要可视化 buffer、ClusterPageData、SwapChain、硬件光栅 pass、VisBuffer64 等资源。
- 本阶段搭建的是后续所有模块的最小运行容器。

项目实现做到了什么：

- `011初始化VisualizeBuffer和ClusterPageData`
- `012加入SwapChainPass`
- `013初始化HardwareRasterizationPass`
- `014InitVisBuffer64`
- `015搭建完毕虚幻流Nanite最小系系统`

源码定位：

- `011初始化VisualizeBuffer和ClusterPageData/Nanite.cpp`
- `012加入SwapChainPass/SwapChain.cpp`
- `013初始化HardwareRasterizationPass/HardwareRasterization.cpp`
- `014InitVisBuffer64/Nanite.cpp`
- `015搭建完毕虚幻流Nanite最小系系统/App.cpp`

RenderDoc 验证：

- 抓一帧，在 Event Browser 中确认出现 SwapChain / Visualization / Rasterize 相关事件。
- 在 Resource Inspector 里确认 `VisualizeBuffer` 和 `VisBuffer64` 的格式和尺寸。

面试表达：

```text
这个阶段不是 Nanite 算法本身，而是把后续算法需要的 DX12 资源和 pass 框架搭起来，包括中间可见性 buffer、可视化输出和交换链显示。
```

坑点与项目应对：

- 坑点：把初始化阶段误认为核心算法。
- 应对：说明初始化阶段的价值是准备 GPU 资源和 pass 框架，核心选择逻辑在后续 NodeAndClusterCull / ClusterCull。

### 阶段 4 | 016-017 | 按层遍历与 MipLevel

模块定位：

```text
开始把层级结构用于运行时分层选择。
```

必须真正懂：

- Nanite 不是一次性全展开，而是按层推进。
- MipLevel 可以作为理解“粗细层级”的调试入口。
- 按层遍历是后面自动 LOD 判断的基础。

项目实现做到了什么：

- `016按层遍历NaniteMesh`
- `017打印出所有叶子节点的MipLevel`

源码定位：

- `016按层遍历NaniteMesh/Nanite.cpp`
- `017打印出所有叶子节点的MipLevel/Nanite.cpp`
- 后续对照 `038实现虚幻的LOD自动切换逻辑/App.cpp`

RenderDoc 验证：

- 抓帧看是否有多轮 dispatch 或层级遍历相关 pass。
- 对照 CPU 日志输出确认当前层级/mip 信息。

面试表达：

```text
按层遍历的意义是把 Nanite 的选择过程拆成从粗到细的多轮处理。后面自动 LOD 只是把手动或打印式的层级观察，变成基于屏幕误差的自动判断。
```

坑点与项目应对：

- 坑点：把 MipLevel 当成传统贴图 mip。
- 应对：在几何层级语境里，它更多是用于理解几何粗细和调试 LOD 选择。

### 阶段 5 | 018 | 硬件光栅化第一个三角形

模块定位：

```text
验证从 Cluster 数据到 GPU 绘制的最小闭环。
```

必须真正懂：

- 筛选出 Cluster 后，还要能真正把三角形画出来。
- 硬件光栅化阶段读取顶点/索引数据并写入输出目标。
- 先画一个三角形，是为了证明渲染链路跑通。

项目实现做到了什么：

- `018使用硬件光栅化渲染第一个三角形`

源码定位：

- `018使用硬件光栅化渲染第一个三角形/HardwareRasterization.cpp`
- `018使用硬件光栅化渲染第一个三角形/Res/Shader/HWRasterize.hlsl`

RenderDoc 验证：

- 抓 HWRasterize draw event。
- 在 Mesh Viewer 或 Pipeline State 中确认 VS/PS、primitive topology、输出目标。

面试表达：

```text
这一阶段证明项目已经具备从 GPU 数据读取几何并进入硬件光栅管线的能力。后面多 Cluster 和 ExecuteIndirect 都建立在这个最小绘制闭环上。
```

坑点与项目应对：

- 坑点：以为能画一个三角形就等于 Nanite 完成。
- 应对：说明这只是硬件光栅最小验证，还没有完成 Cluster 选择、可见性剔除和 VisBuffer 写入。

### 阶段 6 | 019-022 | ClusterPageData 与 Cluster 读取渲染

模块定位：

```text
把离线打包的 Cluster 几何数据接入运行时绘制。
```

必须真正懂：

- Cluster 是 Nanite 的基本可绘制几何单元。
- ClusterPageData 存放 Cluster 的索引、顶点、包围信息、误差信息等。
- 运行时通过 `pageIndex + clusterIndex` 找到具体 Cluster。

项目实现做到了什么：

- `019NaniteMesh内存格式以及导出代码`
- `020打印出MipLevel为10的叶子节点`
- `021输出硬件光栅化的启动参数`
- `022调试完成对Cluster数据的读取和渲染`

源码定位：

- `019NaniteMesh内存格式以及导出代码/Res/Data/NaniteEncode.cpp`
- `022调试完成对Cluster数据的读取和渲染/Res/Shader/HWRasterize.hlsl`
- `038实现虚幻的LOD自动切换逻辑/Res/Shader/HWRasterize.hlsl`

RenderDoc 验证：

- 在 HWRasterize 中查看 `ClusterPageData` SRV 是否绑定。
- 检查 VS 中 `VisibleIndex -> packedCluster -> pageIndex/clusterIndex -> vertex/index data` 的读取路径。

面试表达：

```text
ClusterPageData 是运行时真正的几何正文。Hierarchy 只负责选择，HWRasterize 通过 pageIndex 和 clusterIndex 从 ClusterPageData 中找到顶点和索引数据完成绘制。
```

坑点与项目应对：

- 坑点：把 Cluster 理解成普通 mesh draw call。
- 应对：Cluster 是更细粒度的 Nanite 几何单元，运行时由层级选择和可见性剔除动态决定是否绘制。

### 阶段 7 | 023-025 | VisBuffer64 与多 Cluster

模块定位：

```text
建立 Nanite 可见性缓冲，而不是直接输出颜色。
```

必须真正懂：

- `VisBuffer64` 不是颜色图。
- 它每个像素记录深度和可见 Cluster ID。
- 多个 Cluster 竞争同一个像素时，需要通过原子操作保留最前面的记录。

项目实现做到了什么：

- `023标记VisBuffer64`
- `024完成VisBuffer64的可视化`
- `025支持多个Cluster的渲染`

源码定位：

- `023标记VisBuffer64/Res/Shader/HWRasterize.hlsl`
- `024完成VisBuffer64的可视化/Res/Shader/Visualization.hlsl`
- `025支持多个Cluster的渲染/Res/Shader/HWRasterize.hlsl`
- `038实现虚幻的LOD自动切换逻辑/Nanite.cpp`

RenderDoc 验证：

- 在 RasterClear 后查看 `VisBuffer64` 初始化。
- 在 HWRasterize 后查看 `VisBuffer64` 被写入，在 Visualization 后查看 `VisualizeBuffer` 变成彩色调试结果。

面试表达：

```text
VisBuffer64 是 64 位 Visibility Buffer，高 32 位存 depth，低 32 位存 Cluster 标识。它让 Nanite 先解决“每个像素看见谁”，后续再做可视化或材质解析。
```

坑点与项目应对：

- 坑点：以为 VisBuffer64 是最终颜色 buffer。
- 应对：调试 Visualization pass 读取 VisBuffer64 的 Cluster ID 生成调试颜色，说明 VisBuffer64 是中间可见性结果。

### 阶段 8 | 026-030 | LOD、深度与 UE 矩阵对齐

模块定位：

```text
把手动层级切换和真实相机空间判断接起来。
```

必须真正懂：

- LOD 判断依赖相机、投影矩阵、屏幕空间误差。
- 深度测试/深度排序影响像素最终可见结果。
- 对齐 UE 风格的 View/Projection 是为了让简化实现更接近真实 Nanite 语境。

项目实现做到了什么：

- `026手动切换当前显示的MipLevel`
- `027在每一帧开始的位置重置VisBuffer64`
- `028添加深度测试`
- `029改为虚幻中的投影矩阵`
- `030迭代到虚幻的ViewMatrix的变换流程`

源码定位：

- `026手动切换当前显示的MipLevel/App.cpp`
- `027在每一帧开始的位置重置VisBuffer64/Res/Shader/RasterClear.hlsl`
- `028添加深度测试/Res/Shader/HWRasterize.hlsl`
- `029改为虚幻中的投影矩阵/App.cpp`
- `030迭代到虚幻的ViewMatrix的变换流程/App.cpp`

RenderDoc 验证：

- 抓帧对比手动切换 MipLevel 前后的可视化结果。
- 查看 HWRasterize 后 VisBuffer64 的深度写入是否参与最终选择。

面试表达：

```text
Nanite 的 LOD 选择不是简单距离开关，而是和相机投影、屏幕空间误差相关。工程实现上可以先用手动层级切换调试几何粗细，再逐步切到更接近 UE 风格的 View/Projection 流程。
```

坑点与项目应对：

- 坑点：把 LOD 判断说成纯距离判断。
- 应对：说明距离只是影响因素，真正目标是屏幕空间误差是否可见。

### 阶段 9 | 031-034 | 并发、VisitNode 与分层 BVH 剔除

模块定位：

```text
把层级遍历变成更接近运行时的 GPU 分层筛选。
```

必须真正懂：

- `VisitNode` 的核心逻辑是决定继续展开还是输出 Cluster。
- 多 pass 分层遍历模拟 Nanite 从粗到细的 runtime selection。
- Buffer 中的 offset/count 用于把本轮结果传给下一轮。

项目实现做到了什么：

- `031并发提速到满帧率解决燃眉之急`
- `032提炼出StoreCluster和VisitNode函数`
- `033在按层对BVH进行遍历的时候输出Cluster`
- `034多pass分层完成bvh的剔除`

源码定位：

- `032提炼出StoreCluster和VisitNode函数/Res/Shader/NodeAndClusterCull.hlsl`
- `034多pass分层完成bvh的剔除/Res/Shader/NodeAndClusterCull.hlsl`
- `038实现虚幻的LOD自动切换逻辑/Res/Shader/NodeAndClusterCull.hlsl`

RenderDoc 验证：

- 在 Event Browser 中查看多次 `NodeAndClusterCull_x`。
- 查看每一轮输入 WorkArgs 和输出 WorkArgs 的 offset/count 变化。

面试表达：

```text
NodeAndClusterCull 的本质是层级选择。每一轮读取当前要处理的节点，判断是否继续展开；如果需要展开，就写入下一轮节点列表；如果停止，就输出候选 Cluster。
```

坑点与项目应对：

- 坑点：以为 NodeAndClusterCull 是最终绘制。
- 应对：说明它只产出候选列表，不直接画模型，真正绘制在 HWRasterize。

### 阶段 10 | 035-038 | ClusterCull、硬件光栅内存与自动 LOD

模块定位：

```text
完成从自动层级选择到可见 Cluster 绘制的运行时主链路。
```

必须真正懂：

- NodeAndClusterCull 输出候选 Cluster，不代表都应该画。
- ClusterCull 进一步筛选当前真正可见的 Cluster。
- HWRasterize 读取 VisibleClustersSWHW 并写入 VisBuffer64。
- 自动 LOD 依赖相机、投影、误差阈值和层级结构。

项目实现做到了什么：

- `035构建新的硬件光栅化内存`
- `036插入ClusterCull的渲染节点`
- `037新的ClusterPageData数据结构`
- `038实现虚幻的LOD自动切换逻辑`

源码定位：

- `038实现虚幻的LOD自动切换逻辑/App.cpp`
- `038实现虚幻的LOD自动切换逻辑/NodeAndClusterCull.cpp`
- `038实现虚幻的LOD自动切换逻辑/ClusterCull.cpp`
- `038实现虚幻的LOD自动切换逻辑/HardwareRasterization.cpp`
- `038实现虚幻的LOD自动切换逻辑/Res/Shader/NodeAndClusterCull.hlsl`
- `038实现虚幻的LOD自动切换逻辑/Res/Shader/ClusterCull.hlsl`
- `038实现虚幻的LOD自动切换逻辑/Res/Shader/HWRasterize.hlsl`

RenderDoc 验证：

- 抓一帧确认事件顺序：`RasterClear -> NodeAndClusterCull_0..3 -> ClusterCull -> HWRasterize -> Visualization`。
- 在 `ClusterCull` 后查看 `VisibleClustersSWHW`，在 `HWRasterize` 后查看 `VisBuffer64`。

面试表达：

```text
完整运行时链路通常会先清空帧级可见性资源，再分层遍历 Hierarchy 生成候选 Cluster，然后通过 ClusterCull 得到当前真正需要绘制的 Cluster，最后由光栅化阶段写入 Visibility Buffer。这个过程把“选择哪些几何”和“每个像素最终看到谁”拆成了清晰的 GPU-driven 数据流。
```

坑点与项目应对：

- 坑点：把候选 Cluster 和可见 Cluster 混为一谈。
- 应对：`NodeAndClusterCull` 和 `ClusterCull` 是两个不同阶段，前者负责层级选择，后者负责可见 Cluster 输出。

## 5. 每阶段交付物

每完成一个阶段，都要产出这 4 个结果：

```text
1. 一张小架构图
说明该模块在 Nanite 总管线中的位置。

2. 一段 1 分钟面试表达
不用术语堆砌，能讲清为什么存在、输入输出是什么。

3. 一次 RenderDoc 证据
指出哪个 pass、哪个资源、验证了什么。

4. 一个追问清单
列出 3-5 个面试官可能追问的问题和回答方向。
```

## 6. 整体模拟面试清单

### 基础架构

- Nanite 解决了传统 LOD 的什么问题？
- Nanite 为什么被称为 virtualized geometry？
- Nanite 的离线构建和运行时渲染分别做什么？
- 简化实现和 UE5 完整 Nanite 有哪些差异？

### 数据结构

- Cluster 是什么？
- Cluster Group 是什么？
- Hierarchy / BVH 在 Nanite 中解决什么问题？
- Page / ClusterPageData 为什么存在？
- 为什么运行时通过 `pageIndex + clusterIndex` 找 Cluster？

### 离线构建

- 高模资产如何变成 Cluster？
- 为什么要记录误差？
- QEM 在这里提供了什么思想？
- 多分辨率结构和 Nanite Hierarchy 有什么关系？

### 运行时选择

- NodeAndClusterCull 做什么？
- 如何判断一个节点是否继续展开？
- 屏幕空间误差为什么比纯距离判断更合理？
- 候选 Cluster 和可见 Cluster 有什么区别？
- ClusterCull 为什么不能省略？

### 光栅化与 VisBuffer

- HWRasterize 的输入输出是什么？
- 为什么用 ExecuteIndirect？
- VisBuffer64 存了什么？
- 为什么不是直接输出颜色？
- 为什么要用 `InterlockedMin`？
- VisualizationPass 在调试链路中做什么？

### RenderDoc 讲解

- 如何在 RenderDoc 中证明一帧 pass 顺序？
- 如何证明 `VisBuffer64` 被清空和写入？
- 如何证明 `VisibleClustersSWHW` 是 ClusterCull 的输出？
- 如何证明 HWRasterize 读取了 ClusterPageData？

### 工程取舍

- 简化实现通常会省略哪些完整 Nanite 模块？
- 和真实 UE5 Nanite 相比缺少哪些部分？
- Nanite 适合哪些资产？
- Nanite 不适合或需要注意哪些场景？
- Software Rasterizer 和 Hardware Rasterizer 为什么都可能需要？

## 7. 推荐推进节奏

每个阶段建议按这个节奏走：

```text
第 1 步：看阶段目标和总管线位置
第 2 步：先定位 038 最终工程中的对应代码，不扫全文件
第 3 步：必要时回看早期阶段目录，理解该功能如何演化
第 4 步：用 RenderDoc 抓一帧验证 038 最终资源流
第 5 步：整理 1 分钟面试表达
第 6 步：回答该阶段坑点追问
```

每阶段完成标准：

```text
能画图
能说清输入输出
能指出项目源码位置
能用 RenderDoc 指一个证据
能回答 3 个追问
```

## 8. 本计划的使用方式

本文件只定义总学习路线和阶段完成标准，不记录当前进度。

```text
当前阶段、当前任务和下一步记录在：
learning_notes/LEARNING_STATE.md
```

日常学习入口：

```text
1. 读取 learning_notes/AI_CONTEXT_CARD.md
2. 读取 learning_notes/LEARNING_STATE.md
3. 读取当前阶段的 learning_notes/stage_xx_*.md
4. 只读取本文件中当前阶段的小段
5. 以 038 最终工程作为代码讲解和调试主线
```

阶段推进仍遵循本文件第 4 节的路线：

```text
阶段 0 -> 阶段 1 -> ... -> 阶段 10
```

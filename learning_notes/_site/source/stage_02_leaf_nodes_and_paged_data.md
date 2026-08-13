# 阶段 2 - 009-010 | 叶子节点与分页数据加载

状态：已完成讲解、代码证据归档、二进制复算与图示化自检；RenderDoc 实帧验证待完成。

本阶段的重点不是重新学习如何构建 BVH，而是回答阶段 1 留下的关键问题：

```text
Hierarchy 遍历停止之后，GPU 到底怎样找到真正的顶点和索引？
```

---

## 结论卡

### 一句话结论

```text
Hierarchy 是“决策目录”，ClusterPageData 是“几何正文”。

Hierarchy 的叶子 child 不直接存顶点和索引，而是用
ChildStartReference + NumChildren 指向某个 Page 内一段连续的 Cluster。
```

### 输入

```text
离线：
Cluster、Cluster Group、Cluster Group Part、Page、Hierarchy

运行时：
HierarchyBuffer
ClusterPageData
Model/View/Projection、相机参数与 LOD 误差阈值
```

### 输出

```text
NodeAndClusterCull：
候选 Cluster 地址 uint2(pageIndex, clusterIndex)

ClusterCull：
通过当前 LOD 阈值的 VisibleClustersSWHW 候选子集

HWRasterize：
根据可见 Cluster 地址读取顶点和索引并执行光栅化
```

### 最重要的地址关系

```cpp
ChildStartReference = (pageIndex << 8) | localClusterOffset;

pageIndex          = ChildStartReference >> 8;
localClusterOffset = ChildStartReference & 0xFF;
clusterCount       = NumChildren;
```

因此，一个叶子 child 表示的不是必然只有一个 Cluster，而通常是：

```text
Page pageIndex 中，从 localClusterOffset 开始的 clusterCount 个 Cluster。
```

---

## 复习导航

这篇文档内容较长，复习时不要每次都从头逐字阅读。根据目的选择路线：

```text
30 秒唤醒记忆：
结论卡 -> 全局思维导图 -> 最终心智模型

5 分钟快速复习：
全局思维导图 -> ChildStartReference 双重语义
-> 91 的来源 -> 三层偏移基准图 -> 运行时接力图

完整复习：
按正文顺序阅读，并亲手重算 Page 6 / Cluster 72

面试前复习：
易错点 -> 1 分钟表达 -> 常见追问

RenderDoc 调试前：
运行时接力图 -> 地址公式 -> RenderDoc 验证清单
```

### 全局思维导图

```mermaid
flowchart TB
    ROOT["Nanite 阶段 2<br/>Hierarchy 找谁<br/>ClusterPageData 提供画什么"]

    ROOT --> H["Hierarchy 决策目录"]
    H --> H1["4 个 child slot"]
    H --> H2["Bounds / LOD Error"]
    H --> H3["ChildStartReference 双重语义"]

    ROOT --> L["叶子连接"]
    L --> L1["pageIndex = ref >> 8"]
    L --> L2["clusterOffset = ref & 0xFF"]
    L --> L3["clusterCount = NumChildren"]

    ROOT --> P["ClusterPageData 几何正文"]
    P --> P1["PageOffset 表"]
    P --> P2["ClusterDataOffset 表"]
    P --> P3["Bounds / Error / Position / Index"]

    ROOT --> R["运行时"]
    R --> R1["NodeAndClusterCull<br/>生成候选地址"]
    R --> R2["ClusterCull<br/>读取元数据并筛选"]
    R --> R3["HWRasterize<br/>读取顶点和索引"]

    ROOT --> B["事实边界"]
    B --> B1["当前工程整文件上传"]
    B --> B2["不能等同完整 Streaming"]
    B --> B3["Misc2 在 038 中被定制复用"]
```

### 复习时必须能回答的五个问题

```text
1. Hierarchy 为什么不直接保存完整顶点和索引？
2. ChildStartReference 在叶子和非叶子情况下分别表示什么？
3. 1608 和 NumChildren=20 为什么得到 Page 6、Cluster 72 至 91？
4. PageOffset、ClusterDataOffset、IndexDataOffset 分别相对哪里？
5. NodeAndClusterCull、ClusterCull、HWRasterize 各自读取什么、输出什么？
```

如果这五个问题有任意一个答不顺，就按问题所在章节复习，不必重读全文。

---

## 模块定位

整个 Nanite 教学链路可以先压缩成下面这张图：

```text
                      离线构建
                         |
          +--------------+--------------+
          |                             |
          v                             v
  mitsuba.bvh                    mitsuba.nanitemesh
  HierarchyBuffer                ClusterPageData
  “去哪里、是否继续”              “真正画什么”
          |                             ^
          |  叶子引用                   |
          +---- page + cluster range ---+
                         |
                         v
                      运行时 GPU
```

这张图展开成离线与运行时的接力关系如下：

```mermaid
flowchart LR
    M["原始网格"] --> C["Cluster / Group"]
    C --> A["AssignClustersToPages"]
    A --> GP["Cluster Group Part"]
    GP --> BH["回填 Hierarchy 叶子引用"]
    GP --> NM["写出 mitsuba.nanitemesh"]
    BH --> BVH["写出 mitsuba.bvh"]

    BVH --> HB["HierarchyBuffer"]
    NM --> CPD["ClusterPageData"]

    HB --> NC["NodeAndClusterCull"]
    NC --> CAND["候选地址<br/>uint2(page, cluster)"]
    CAND --> CC["ClusterCull"]
    CPD --> CC
    CC --> VIS["VisibleClustersSWHW"]
    VIS --> HR["HWRasterize"]
    CPD --> HR
    HR --> TRI["读取 Position / Index<br/>光栅化三角形"]
```

阶段 1 解决的是：

```text
从根开始，应该继续访问哪个 Hierarchy child？
```

阶段 2 解决的是：

```text
当遍历决定停在一个叶子 child 时，
怎样把它转换成可访问的 ClusterPageData 地址？
```

后续阶段才会继续解决：

```text
这个 Cluster 是否真的可见？
在完整架构中它应该走硬件还是软件光栅？（038 当前只有硬件路径）
怎样把结果写入 Visibility Buffer？
```

---

## 为什么需要分页数据

### Hierarchy 不适合直接保存几何正文

Hierarchy 在运行时会被高频、随机地读取。它最需要的是：

```text
体积小
字段固定
能够快速判断可见性
能够快速判断 LOD
能够快速找到 child
```

顶点和索引的特点却相反：

```text
数据量大
不同 Cluster 的顶点数和索引数不完全相同
只有确定 Cluster 候选或可见以后才需要读取
```

如果把完整几何塞进 Hierarchy：

```text
遍历树时会搬运大量暂时用不到的数据；
Hierarchy 节点大小不再固定；
几何数据难以按块组织、上传和管理；
目录信息与正文数据紧密耦合。
```

所以这里采用两层间接寻址：

```text
第一层：Hierarchy 决定“要访问哪些 Cluster 地址”
第二层：ClusterPageData 根据地址找到“Cluster 的真实数据”
```

### 类比：图书目录和仓库货架

可以同时用两个类比理解。

图书类比：

```text
Hierarchy child       = 目录条目
ChildStartReference   = 卷号 + 本卷起始页
NumChildren           = 连续阅读多少个条目
ClusterPageData       = 正文
```

仓库类比：

```text
pageIndex             = 第几个货架
localClusterOffset    = 货架上的第几个箱子
NumChildren           = 连续取多少个箱子
Cluster 内部偏移表     = 箱子里各类物品的位置清单
```

核心不是类比本身，而是两次“先定位容器，再定位容器内对象”：

```text
Hierarchy -> Page -> Cluster -> 字段/顶点/索引
```

---

## 先分清五个概念

### 1. Cluster

Cluster 是一小块可以独立裁剪、独立选择并独立光栅化的几何。

当前教学工程为每个 Cluster 导出的核心内容包括：

```text
索引数据起始偏移
索引数量
LOD 包围球
LOD Error
Edge Length
顶点位置
索引
```

### 2. Cluster Group

Cluster Group 是离线构建阶段形成的逻辑分组。Hierarchy 的叶子 child 通常对应一个 Group 或 Group 的一部分，而不是直接对应单个三角形。

### 3. Cluster Group Part

当一个 Group 被放入 Page 后，教学导出器通过 `FClusterGroupPart` 记录：

```text
HierarchyNodeIndex
HierarchyChildIndex
PageIndex
PageClusterOffset
Clusters
```

它是连接下面两套结构的桥梁：

```text
Hierarchy 中的某个 child
            <->
某个 Page 内的一段连续 Cluster
```

### 4. Page

Page 是多个 Cluster 的容器。它不是 Cluster，也不是 Hierarchy 节点。

```text
一个 Page 可以有很多 Cluster；
一个叶子 child 可以引用 Page 内一段 Cluster；
多个叶子 child 也可能引用同一个 Page 的不同区间。
```

### 5. Hierarchy Node 与 child slice

当前数据结构是 4 叉层级。一个 packed Hierarchy Node 内有 4 个 child slot，也可以把每个 slot 理解为一个 `FHierarchyNodeSlice`。

因此代码中的 `bLeaf` 更准确地说是在描述：

```text
这个 child slot 是继续指向下级 Hierarchy Node，
还是已经指向 Cluster 数据。
```

不要把“一个 packed node”与“它内部的某个 child slot”混为一谈。

---

## ChildStartReference 的双重语义

同一个字段根据 `bLeaf` 有两种解释：

```text
非叶子 child：
ChildStartReference = 下一级 Hierarchy Node 的索引

叶子 child：
ChildStartReference = pageIndex:localClusterOffset 的 packed 地址
```

图示如下：

```text
Hierarchy child
      |
      +-- bLeaf == false
      |       |
      |       +--> ChildStartReference 解释为 child node index
      |               |
      |               +--> 继续遍历 HierarchyBuffer
      |
      +-- bLeaf == true
              |
              +--> ChildStartReference 解释为 page:cluster
                      |
                      +--> 生成 Cluster 候选地址
```

把“同一个字段、两种类型”画成分流图：

```mermaid
flowchart TD
    S["读取一个 Hierarchy child slot"] --> Q{"bLeaf?"}
    Q -->|"false"| N["ChildStartReference<br/>解释为下级 NodeIndex"]
    N --> T["回到 HierarchyBuffer<br/>继续遍历"]
    Q -->|"true"| P["ChildStartReference<br/>解释为 packed page:cluster"]
    P --> D["pageIndex = ref >> 8<br/>localClusterOffset = ref &amp; 0xFF"]
    D --> E["结合 NumChildren<br/>展开连续 Cluster 地址"]
```

这里必须先知道 `bLeaf`，再解释 `ChildStartReference`。不能脱离上下文直接把这个整数当成 NodeIndex 或 Page 地址。

`009/010` 的调试 Shader 正是在验证这个分岔：

```hlsl
Node.bLeaf = Misc2 != 0xFFFFFFFFu;

uint pageIndex   = ChildStartReference >> 8;
uint clusterIndex = ChildStartReference & 0xFF;
```

[代码证据] `009打印出BVH叶子节点的信息/Res/Shader/ClusterSelection.hlsl:53-60,86-91`

[代码证据] `010打印出加载完内存分页数据的BVH叶子节点/Res/Shader/ClusterSelection.hlsl:53-60,84-90`

---

## 91 是怎么来的

本地 `mitsuba.bvh` 中有这样一个真实叶子 child：

```text
ChildStartReference = 1608
NumChildren         = 20
```

第一步，拆出 Page：

```text
1608 >> 8
= floor(1608 / 256)
= 6
```

第二步，拆出 Page 内起始 Cluster：

```text
1608 & 0xFF
= 1608 % 256
= 72
```

第三步，展开 20 个连续 Cluster。

程序循环采用左闭右开区间：

```text
[72, 72 + 20)
= [72, 92)
```

写成人更习惯的闭区间：

```text
72, 73, ..., 91
```

所以：

```text
最后一个 clusterIndex
= 起始下标 + 数量 - 1
= 72 + 20 - 1
= 91
```

这里的 `91` 不是文件里额外存储的字段，也不是 Page 6 的最后一个 Cluster。它只是这一段连续区间的末尾。

本地数据中 Page 6 实际有 116 个 Cluster，因此 Cluster 92 仍然存在，只是不属于这个叶子 child 所引用的 `[72, 92)` 区间。

[代码证据] `038实现虚幻的LOD自动切换逻辑/Res/Shader/NodeAndClusterCull.hlsl:58-65`

[代码证据] 对本地 `038实现虚幻的LOD自动切换逻辑/Res/Data/mitsuba.bvh` 和 `mitsuba.nanitemesh` 的二进制解析结果。

---

## 离线构建的整体过程

### 总流程

```text
原始网格
   |
   v
切分 Cluster
   |
   v
构建 LOD、Cluster Group
   |
   v
AssignClustersToPages
   |
   +--> 生成 Page 和 Cluster Group Part
   |
   v
BuildHierarchies
   |
   +--> 生成 Resources.HierarchyNodes
   |
   v
用 Group Part 的 PageIndex / PageClusterOffset
回填 Hierarchy 叶子 child
   |
   +--> mitsuba.bvh
   |
   +--> mitsuba.nanitemesh
```

### 回填叶子引用

教学导出器先复制一份 Hierarchy：

```cpp
TArray<FPackedHierarchyNode> clonedBVHData(Resources.HierarchyNodes);
```

随后遍历 `GroupParts`，把离线分配 Page 后得到的地址写回相应的 Hierarchy child：

```cpp
clonedBVHData[HierarchyNodeIndex]
    .Misc1[HierarchyChildIndex]
    .ChildStartReference =
        (PageIndex << 8) | PageClusterOffset;
```

同时把这一段包含的 Cluster 数量写入 `Misc2` 的低位：

```cpp
Misc2 = (MipLevel << NANITE_MAX_CLUSTERS_PER_GROUP_BITS)
      | clusterNum;
```

[代码证据] `038实现虚幻的LOD自动切换逻辑/Res/Data/NaniteEncode.cpp:4650-4656,4704-4707`

### 关于 Misc2 的重要边界

在原始 packed 字段命名和 Shader 解包逻辑中，`Misc2` 可以被拆成：

```text
NumChildren
NumPages
StartPageIndex
```

但是当前 `038` 教学导出器对它做了定制复用：

```text
低 9 位：clusterNum，Shader 中仍读为 NumChildren
更高位：MipLevel，手动 LOD 分支会借 NumPages 位置读取它
```

所以在当前最终教学工程里：

```text
定位 ClusterPageData 的 pageIndex 和起始 clusterIndex
主要来自 ChildStartReference；

这一段的 clusterCount
来自 NumChildren；

不能仅凭当前工程的 Misc2，
继续推导完整 UE Nanite 的 Page Residency 或 Streaming 状态。
```

这是教学工程与完整 UE Nanite 实现之间必须保留的边界。

---

## ClusterPageData 的离线文件布局

下面描述的是当前项目 `mitsuba.nanitemesh` 的实际格式，不把它泛化成所有 UE 版本的完整 Nanite 磁盘格式。

### 总体布局

```text
ClusterPageData
|
+-- uint32 PageCount
|
+-- uint32 PageOffset[PageCount]
|
+-- Page 0
|    |
|    +-- uint32 ClusterCountOnPage
|    +-- uint32 ClusterDataOffset[ClusterCountOnPage]
|    +-- Cluster payload 0
|    +-- Cluster payload 1
|    +-- ...
|
+-- Page 1
|    +-- ...
|
+-- ...
```

### 单个 Page 的布局

```text
pageBase
|
+-- +0                          ClusterCountOnPage
|
+-- +4                          ClusterDataOffset[0]
+-- +8                          ClusterDataOffset[1]
+-- ...
|
+-- +4 + 4 * ClusterCount       Cluster payload 区起点
     |
     +-- Cluster 0 数据
     +-- Cluster 1 数据
     +-- ...
```

`ClusterDataOffset[i]` 不是相对整个文件，也不是相对 `pageBase`，而是相对该 Page 的 Cluster payload 区起点。

所以 Shader 使用：

```hlsl
clusterBase =
    pageBase
  + 4
  + clusterCountOnPage * 4
  + clusterDataOffset;
```

### 单个 Cluster payload 的布局

```text
clusterBase
|
+-- +0    uint32 IndexDataOffset
|
+-- +4    uint32 IndexCount
|
+-- +8    float4 LODBounds
|          xyz = 包围球中心
|          w   = 包围球半径
|
+-- +24   uint32 LODErrorAndEdgeLength
|          低 16 位 = FP16 LODError
|          高 16 位 = FP16 EdgeLength
|
+-- +28   float3 Position[NumVerts]
|
+-- +IndexDataOffset
           uint32 Index[IndexCount]
```

当前格式没有单独写出 `NumVerts`，但由布局可以得到：

```text
NumVerts = (IndexDataOffset - 28) / 12
```

原因是：

```text
Cluster 固定头部为 28 字节；
每个 float3 Position 为 12 字节；
IndexDataOffset 指向位置数组之后的索引数据。
```

[代码证据] `038实现虚幻的LOD自动切换逻辑/Res/Data/NaniteEncode.cpp:4661-4681,4709-4719,4728-4777`

---

## 两级偏移表为什么这样设计

从 `(pageIndex, clusterIndex)` 到 Cluster 数据要经过两次查表：

```text
第一级：PageOffset[pageIndex]
        找到 Page

第二级：ClusterDataOffset[clusterIndex]
        找到 Page 内的 Cluster
```

公式如下：

```text
pageBase =
    ClusterPageData.Load(4 + pageIndex * 4)

clusterCount =
    ClusterPageData.Load(pageBase)

clusterDataOffset =
    ClusterPageData.Load(pageBase + 4 + clusterIndex * 4)

clusterBase =
    pageBase + 4 + clusterCount * 4 + clusterDataOffset
```

这样组织有几个直接好处：

```text
Page 的大小可以不同；
Cluster 的大小也可以不同；
地址仍然可以通过固定次数的 Load 得到；
Hierarchy 只需要保存紧凑的 page + cluster 引用；
几何正文与层级决策结构可以分别构建和上传。
```

这里不是链表查找。它是两次数组索引，适合 GPU 随机访问。

### 三层偏移基准图

最容易复习混乱的是“这些 Offset 到底相对谁”。用一张图固定下来：

```mermaid
flowchart LR
    B["ClusterPageData 起点<br/>BufferBase = 0"]
    P["Page 起点<br/>pageBase"]
    T["Page payload 区起点<br/>pageBase + 4 + 4 * clusterCount"]
    C["Cluster 起点<br/>clusterBase"]
    V["Position 起点<br/>clusterBase + 28"]
    I["Index 起点<br/>clusterBase + IndexDataOffset"]

    B -->|"PageOffset[pageIndex]<br/>相对 Buffer 起点"| P
    P -->|"跳过 ClusterCount<br/>和 ClusterOffset 表"| T
    T -->|"ClusterDataOffset[clusterIndex]<br/>相对 payload 区起点"| C
    C -->|"+28"| V
    C -->|"IndexDataOffset<br/>相对 Cluster 起点"| I
```

对应的基准地址速查表：

| 字段 | 从哪里读取 | 偏移相对谁 | 最终定位 |
|---|---|---|---|
| `PageOffset[pageIndex]` | Buffer 头部 Page 表 | `ClusterPageData` 起点 | `pageBase` |
| `ClusterDataOffset[clusterIndex]` | 当前 Page 的 Cluster 表 | 当前 Page 的 payload 区起点 | `clusterBase` |
| `IndexDataOffset` | 当前 Cluster 的 `+0` 字段 | 当前 `clusterBase` | Index 数组起点 |
| 固定值 `28` | 当前格式约定 | 当前 `clusterBase` | Position 数组起点 |

记忆句：

```text
PageOffset 从整本书数；
ClusterDataOffset 从本章正文数；
IndexDataOffset 从当前条目数。
```

---

## 用 Page 6 / Cluster 72 验算地址

本地 `038` 数据的解析结果是：

```text
PageCount                 = 10
PageOffset[6]             = 1,482,404
Page 6 ClusterCount       = 116
ClusterDataOffset[72]     = 185,748
```

代入公式：

```text
clusterBase
= 1,482,404
 + 4
 + 116 * 4
 + 185,748
= 1,668,620
```

Cluster 72 的头部继续给出：

```text
IndexDataOffset = 1,036
IndexCount      = 378
```

所以：

```text
顶点位置起点 = 1,668,620 + 28
             = 1,668,648

索引数据起点 = 1,668,620 + 1,036
             = 1,669,656

NumVerts      = (1,036 - 28) / 12
             = 84
```

这个例子把整条寻址链闭合起来了：

```text
Hierarchy 里的 1608
 -> Page 6，起始 Cluster 72
 -> PageOffset[6]
 -> ClusterDataOffset[72]
 -> Cluster 72 的元数据、顶点和索引
```

[代码证据] 本地 `mitsuba.nanitemesh` 二进制解析结果；地址公式与 `GetClusterinfo` 一致。

---

## 运行时加载

当前教学工程在初始化时一次性读取两个文件：

```text
mitsuba.bvh
    -> GPU Buffer: Nanite.HierarchyBuffer

mitsuba.nanitemesh
    -> GPU Buffer: Nanite.ClusterPageData
```

对应代码：

```cpp
LoadFileContent("Res/Data/mitsuba.bvh", fileSize);
UploadDataToGPUBuffer(...);

LoadFileContent("Res/Data/mitsuba.nanitemesh", fileSize);
UploadDataToGPUBuffer(...);
```

[代码证据] `038实现虚幻的LOD自动切换逻辑/Nanite.cpp:5-23`

### 不要误解成完整 Streaming

Page 是适合分块组织和管理数据的基础，但当前教学工程的行为是：

```text
启动时把整个 mitsuba.nanitemesh 读入内存并上传到 GPU。
```

因此当前已经实现的是：

```text
离线 Page 组织
Page/Cluster 两级寻址
GPU 按地址读取
```

当前代码没有证明已经实现完整 UE Nanite 的：

```text
按需磁盘 IO
Page 请求队列
Residency 管理
缺页处理
Page 安装与回收
Streaming Fixup
```

它们是“分页数据组织”可以继续支持的能力，不是当前代码已经完成的能力。

---

## 运行时获取 Cluster 的完整链路

```text
HierarchyBuffer
      |
      | NodeAndClusterCull
      | 遍历、LOD 误差判断
      v
叶子 child
      |
      | 拆 ChildStartReference
      | 根据 NumChildren 展开连续范围
      v
MainAndPostNodeAndClusterBatches
uint2(pageIndex, clusterIndex)
      |
      | ClusterCull
      | GetClusterinfo
      | 当前只做 Cluster 级 LOD 阈值判断
      v
VisibleClustersSWHW
uint2(pageIndex, clusterIndex)
      |
      | HWRasterize
      | 再次 GetClusterinfo
      | 读取 index 和 position
      v
真正的三角形光栅化
```

### 一条 Cluster 地址经过了什么

| 阶段 | 主要输入 | 从 `ClusterPageData` 读取什么 | 主要输出 | 此时还没有做什么 |
|---|---|---|---|---|
| `NodeAndClusterCull` | `HierarchyBuffer` | 不依赖 Cluster payload | 候选 `(pageIndex, clusterIndex)` | 没有读取真实顶点和索引 |
| `ClusterCull` | 候选地址、`ClusterPageData` | Cluster 头部中的 Bounds、Error、EdgeLength 等 | 通过 LOD 阈值的 Cluster 地址 | 没有视锥/HZB/背面锥，也没有复制完整几何 |
| `HWRasterize` | 可见地址、`ClusterPageData` | Index 和 Position | 光栅化所需顶点、可见性结果 | 不再重新遍历 Hierarchy |

地址列表始终保存紧凑的 `uint2(pageIndex, clusterIndex)`。Cluster 数据没有在每个 Pass 之间整块复制，而是由消费者使用同一逻辑地址重新定位。

### 第一步：Hierarchy child 展开成候选 Cluster

`NodeAndClusterCull::StoreCluster`：

```hlsl
uint clusterCount = inHierarchyNodeSlice.NumChildren;
uint pageIndex = inHierarchyNodeSlice.ChildStartReference >> 8;
uint localClusterOffset =
    inHierarchyNodeSlice.ChildStartReference & 0xFFu;
uint localClusterPageIndexEnd =
    localClusterOffset + clusterCount;

for (uint localClusterPageIndex = localClusterOffset;
     localClusterPageIndex < localClusterPageIndexEnd;
     localClusterPageIndex++)
{
    OutMainAndPostNodeAndClusterBatches.Store2(
        inClusterOffset * 8u,
        uint2(pageIndex, localClusterPageIndex));
    inClusterOffset++;
}
```

输出的 `uint2` 是 Cluster 的逻辑地址，不是 Cluster 几何本身：

```text
x = pageIndex
y = page 内的 clusterIndex
```

[代码证据] `038实现虚幻的LOD自动切换逻辑/Res/Shader/NodeAndClusterCull.hlsl:57-66`

### 第二步：ClusterCull 读取元数据并筛选

`ClusterCull` 绑定：

```text
t0 = MainAndPostNodeAndClusterBatches
t1 = ClusterPageData
u2 = OutVisibleClustersSWHW
```

它先读取候选地址：

```hlsl
uint2 packedCluster = MainAndPostNodeAndClusterBatches.Load2(i * 8);
uint pageIndex       = packedCluster.x;
uint clusterIndex    = packedCluster.y;
```

再通过 `GetClusterinfo(pageIndex, clusterIndex)` 取得：

```text
BaseAddress
IndexDataOffset
IndexCount
LODBounds
LODError
EdgeLength
```

通过当前唯一生效的 `projectionScales.x > LODError * lodScale` 判断后，仍然只把紧凑地址写入列表：

```hlsl
OutVisibleClustersSWHW.Store2(
    visibleClusterCount * 8,
    packedCluster);
```

[代码证据] `038实现虚幻的LOD自动切换逻辑/Res/Shader/ClusterCull.hlsl:15-19,54-70,237-261`

这里的 `VisibleClustersSWHW` 是目标导向命名。HW/SW 两个条件分支当前只有注释，且都写入同一列表；Shader 也没有实现视锥、HZB、背面锥或实例剔除。因此本阶段把它称为“通过 LOD 阈值的候选子集”，不把它外推为完整 UE 的最终可见集合。

### 第三步：HWRasterize 才读取真实顶点和索引

`HWRasterize` 绑定：

```text
t0 = ClusterPageData
t1 = VisibleClustersSWHW
```

它从可见列表取得 `(pageIndex, clusterIndex)`，再次调用 `GetClusterinfo`，然后：

```hlsl
currentVertexIndex =
    ClusterPageData.Load(clusterBase + IndexDataOffset + ...);

positionMS =
    ClusterPageData.Load3(clusterBase + 28 + currentVertexIndex * 12);
```

因此可以清楚地看到：

```text
Hierarchy 遍历阶段没有读取全部顶点；
ClusterCull 主要读取 Cluster 元数据；
确定参与光栅化后，HWRasterize 才读取索引和顶点。
```

[代码证据] `038实现虚幻的LOD自动切换逻辑/Res/Shader/HWRasterize.hlsl:17-18,29-44,52-62`

---

## CPU 与 GPU 的职责分工

```text
离线 CPU / 导出器
|
+-- 构建 Cluster、Group、Hierarchy
+-- 将 Cluster 分配到 Page
+-- 回填叶子 child 的 page:cluster 引用
+-- 写出 Page 表、Cluster 表和 payload

初始化 CPU
|
+-- 读取 mitsuba.bvh
+-- 读取 mitsuba.nanitemesh
+-- 上传为 GPU Buffer

运行时 GPU
|
+-- 遍历 Hierarchy
+-- 生成候选 (pageIndex, clusterIndex)
+-- 查 Cluster 元数据并裁剪
+-- 读取可见 Cluster 的顶点和索引
+-- 光栅化
```

最关键的设计思想是：

```text
离线阶段把复杂关系整理成可以直接索引的数组和偏移；
运行时只做位运算、定长 Load、简单循环和裁剪判断。
```

---

## 项目实现：009、010、038 的演进关系

### 009：证明叶子引用可以被识别和拆解

`009` 的 `ClusterSelection.hlsl`：

```text
读取 HierarchyBuffer；
判断 bLeaf；
把 ChildStartReference 拆成 pageIndex 和 clusterIndex；
把结果写入调试 Buffer。
```

它回答的是：

```text
叶子 child 里确实保存了可以解释为 page:cluster 的引用。
```

### 010：把 Page 数据概念接入学习过程

`010` 目录中出现：

```text
mitsuba.bvh
mitsuba.nanitemesh
```

其调试 Shader 会针对叶子输出：

```text
NumChildren
pageIndex
clusterIndex
```

但 `010/Nanite.cpp` 当前只初始化了 `HierarchyBuffer`，没有看到完整的 `ClusterPageData` 上传和消费链路。

所以对 `010` 最准确的定位是：

```text
它是“叶子引用连接分页数据”这一概念的过渡步骤，
不是最终完整运行时实现。
```

### 038：完整代码讲解主线

`038` 才把链路闭合：

```text
Nanite.cpp
    上传 HierarchyBuffer 和 ClusterPageData

NodeAndClusterCull.hlsl
    叶子引用 -> 候选 Cluster 地址

ClusterCull.hlsl
    地址 -> Cluster 元数据 -> 可见 Cluster

HWRasterize.hlsl
    地址 -> 顶点/索引 -> 光栅化

NaniteEncode.cpp
    离线写出两个文件并回填叶子地址
```

因此后续解释以 `038` 为代码真相，`009/010` 只用于观察概念怎样一步步出现。

---

## HierarchyBuffer 与 ClusterPageData 的关系

| 对比项 | HierarchyBuffer | ClusterPageData |
|---|---|---|
| 核心职责 | 决定访问路径和 LOD 层级 | 保存 Cluster 元数据与真实几何 |
| 主要内容 | Bounds、Error、Child 引用、叶子状态 | Page 表、Cluster 表、Bounds、Error、Position、Index |
| 数据粒度 | Hierarchy child slice | Page / Cluster |
| 运行时首次使用 | NodeAndClusterCull | ClusterCull |
| 是否直接保存完整顶点 | 否 | 是 |
| 是否直接保存完整索引 | 否 | 是 |
| 两者连接键 | `ChildStartReference + NumChildren` | `(pageIndex, clusterIndex)` |

它们不是互相替代的两份数据，而是上下游关系：

```text
HierarchyBuffer 缩小搜索范围；
ClusterPageData 提供被选中对象的实际内容。
```

---

## 易错点

### 易错 1：把叶子 child 当成单个 Cluster

错误：

```text
一个叶子 = 一个 Cluster
```

当前实现：

```text
一个叶子 child = Page 内从 localClusterOffset 开始的 NumChildren 个 Cluster
```

### 易错 2：把 localClusterOffset 当成全局 Cluster ID

`ChildStartReference` 低 8 位只表示：

```text
这个 Page 内的起始 Cluster 下标。
```

必须和 `pageIndex` 一起才有完整含义。

### 易错 3：把数量 20 写成区间终点 92

循环是：

```text
[72, 72 + 20)
```

所以最后一个有效下标是 91，不是 92。

### 易错 4：把 PageOffset 与 ClusterDataOffset 混为一谈

```text
PageOffset：相对整个 ClusterPageData 文件起点
ClusterDataOffset：相对当前 Page 的 payload 区起点
IndexDataOffset：相对当前 Cluster 起点
```

它们的基准地址不同。

### 易错 5：以为 ClusterCull 已经读取所有顶点

`ClusterCull` 的 `GetClusterinfo` 只读取头部元数据。真实 Position 和 Index 是光栅阶段按需读取。

### 易错 6：看到 Page 就宣称完整 Streaming 已实现

当前教学工程一次性上传整个文件。Page 组织是 Streaming 的基础之一，但不等于已经实现 Page Residency 与按需 IO。

### 易错 7：把当前 Misc2 定制格式泛化到完整 UE

当前导出器把高位用于 `MipLevel`。学习时必须区分：

```text
项目中实际写入的内容
完整 UE Nanite 中字段的原始设计意图
```

---

## 自检记录

本轮自检同时检查了代码、文件布局、算术和结论边界。下面的“通过”只表示当前教学工程内能够相互印证，不代表自动扩展为所有 UE 版本的完整实现。

| 检查项 | 自检结果 | 依据 |
|---|---|---|
| `FClusterGroupPart` 是否确实连接 Hierarchy child 与 Page | 通过 | 结构中包含 `PageIndex`、`HierarchyNodeIndex`、`HierarchyChildIndex`、`PageClusterOffset` 和 `Clusters` |
| 叶子引用是否确实按高位 Page、低 8 位 Cluster 拆分 | 通过 | `009/010` 调试 Shader、`038::StoreCluster` 与导出器写法相互一致 |
| `1608 -> Page 6 / Cluster 72` 是否算对 | 通过 | `1608 >> 8 = 6`，`1608 & 0xFF = 72` |
| `72-91` 是否存在 off-by-one | 通过 | `NumChildren=20` 对应半开区间 `[72,92)`，最后一个下标为 91 |
| Page 6 是否容得下该区间 | 通过 | 本地文件中 Page 6 的 `ClusterCount=116`，所以 72 至 91 均合法 |
| Cluster 72 的地址公式是否与文件相符 | 通过 | 手算和二进制解析都得到 `clusterBase=1,668,620` |
| `IndexDataOffset=1036` 是否能推出 84 个顶点 | 通过 | 当前格式固定头部 28 字节，`(1036-28)/12=84` |
| `ClusterCull` 与 `HWRasterize` 的寻址公式是否一致 | 通过 | 两个 Shader 的 `GetClusterinfo` 使用相同的 Page/Cluster 两级查表 |
| `010` 是否完整上传并消费 `ClusterPageData` | 否 | `010/Nanite.cpp` 只初始化 `HierarchyBuffer`，因此文档将它定位为过渡步骤 |
| `038` 是否上传两个 Buffer | 通过 | `038/Nanite.cpp` 分别加载 `.bvh` 与 `.nanitemesh` |
| 当前工程是否能证明完整 Streaming | 否 | 当前代码启动时整文件上传，没有发现请求、缺页、Residency 与回收链路 |
| 当前 `Misc2` 是否保持完整 UE 原始语义 | 否 | 教学导出器将其写为 `MipLevel << 9 \| clusterNum`，文档已单独标明边界 |

### 本地数据复算摘要

```text
mitsuba.bvh 文件大小           = 4,368 bytes
packed Hierarchy Node 大小     = 208 bytes
当前 Node 数量                 = 4,368 / 208 = 21

Node 2 / Child 0：
ChildStartReference            = 1,608
NumChildren                    = 20
pageIndex                      = 6
localClusterOffset             = 72
引用区间                       = [72, 92) = 72 至 91

mitsuba.nanitemesh：
PageCount                      = 10
PageOffset[6]                  = 1,482,404
Page 6 ClusterCount            = 116
ClusterDataOffset[72]          = 185,748
Cluster 72 Base                = 1,668,620
IndexDataOffset                = 1,036
IndexCount                     = 378
NumVerts                       = 84
```

### 仍未完成的验证

[待验证] 使用 RenderDoc 在真实帧中核对 `HierarchyBuffer -> MainAndPostNodeAndClusterBatches -> VisibleClustersSWHW -> HWRasterize` 的资源绑定和数据变化。

[待验证] 将教学格式与 UE 5.5 完整 Nanite Streaming、Page Residency 和 Fixup 流程逐字段对照。

[待验证] BattleFire 相关文章只有在取得正文并与代码交叉验证后，才加入文章证据。

---

## RenderDoc 验证清单

以下是下一次抓帧需要完成的验证，目前没有把未抓到的结果写成事实。

### 1. 验证初始化资源

在 Resource Inspector 中确认：

```text
Nanite.HierarchyBuffer
Nanite.ClusterPageData
```

[待验证] 两个 Buffer 的实际大小、首地址内容是否与本地文件一致。

### 2. 验证 NodeAndClusterCull 输出

检查 `OutMainAndPostNodeAndClusterBatches`：

```text
前半部分应能按 uint2 解读为：
(pageIndex, clusterIndex)
```

[待验证] 找到对应叶子 child 后，确认是否能观察到 Page 6 的 Cluster 72 至 91。

### 3. 验证 ClusterCull 绑定

Pipeline State 中确认：

```text
t0 = MainAndPostNodeAndClusterBatches
t1 = ClusterPageData
u2 = OutVisibleClustersSWHW
```

[待验证] 对一个候选 Cluster 手算 `clusterBase`，与 Shader Debug/Buffer Viewer 中的读取地址对上。

### 4. 验证 HWRasterize

确认：

```text
t0 = ClusterPageData
t1 = VisibleClustersSWHW
```

[待验证] 选择一个可见 Cluster，核对它的 `IndexCount`、首个 Index 和首个 Position。

---

## 证据索引

### 离线构建

[代码证据] `038实现虚幻的LOD自动切换逻辑/Res/Data/NaniteEncode.cpp:4643-4656`

证明顺序为：

```text
AssignClustersToPages -> BuildHierarchies -> 导出 bvh/nanitemesh
```

[代码证据] `038实现虚幻的LOD自动切换逻辑/Res/Data/NaniteEncode.cpp:4704-4707`

证明叶子地址的写法及 `Misc2` 的教学化复用。

[代码证据] `038实现虚幻的LOD自动切换逻辑/Res/Data/NaniteEncode.cpp:4728-4777`

证明 Page 表、Cluster 偏移表和 Cluster payload 的写出顺序。

### 运行时加载

[代码证据] `038实现虚幻的LOD自动切换逻辑/Nanite.cpp:5-23`

证明两个文件被上传为 `Nanite.HierarchyBuffer` 与 `Nanite.ClusterPageData`。

### 运行时寻址与消费

[代码证据] `038实现虚幻的LOD自动切换逻辑/Res/Shader/NodeAndClusterCull.hlsl:57-66`

证明叶子引用被展开为连续的 `(pageIndex, clusterIndex)`。

[代码证据] `038实现虚幻的LOD自动切换逻辑/Res/Shader/ClusterCull.hlsl:54-70,237-261`

证明 Cluster 元数据寻址、单线程 LOD 阈值过滤和地址输出；不证明完整可见性剔除或 HW/SW 分类。

[代码证据] `038实现虚幻的LOD自动切换逻辑/Res/Shader/HWRasterize.hlsl:29-44,52-62`

证明可见 Cluster 的索引与顶点读取。

### 本地数据事实

[代码证据] 当前 `038/Res/Data/mitsuba.bvh` 为 4368 字节，即 21 个 208 字节的 packed Hierarchy Node；这是当前模型的数据量，不是固定格式上限。

[代码证据] 当前 `038/Res/Data/mitsuba.nanitemesh` 的 `PageCount = 10`；Page 6 有 116 个 Cluster。

[代码证据] 当前叶子样例 `ChildStartReference = 1608`、`NumChildren = 20` 对应 Page 6 的 Cluster 72 至 91。

### 尚未作为直接证据的内容

[待验证] BattleFire 相关文章正文当前没有纳入本阶段直接证据，后续只有在取得可引用正文并和代码交叉验证后再补入。

[待验证] 完整 UE 5.5 Nanite Streaming 的 Residency、Fixup、请求与回收流程不由当前教学工程直接证明，需要单独结合 UE 源码、RenderDoc 和可靠资料学习。

---

## 面试表达

### 10 秒版本

```text
Nanite 的 Hierarchy 是决策目录，ClusterPageData 是分页存放的几何正文。叶子 child 用压缩的 pageIndex、页内 clusterOffset 和 clusterCount 指向一段 Cluster，运行时先遍历层级，再按这个地址读取 Cluster 元数据和几何。
```

### 1 分钟版本

```text
Nanite 不会把完整顶点和索引直接放进 Hierarchy，因为层级遍历需要的是紧凑的包围体、LOD 误差和 child 引用。离线阶段先把 Cluster 分配进 Page，再把叶子 child 的 ChildStartReference 编码成 pageIndex 和页内 clusterOffset，并用 NumChildren 表示连续 Cluster 的数量。

运行时 NodeAndClusterCull 遍历 Hierarchy，遇到叶子后把这段范围展开成 uint2(pageIndex, clusterIndex) 候选列表。ClusterCull 通过 ClusterPageData 的 Page 偏移表和 Cluster 偏移表读取 Bounds、LOD Error 等元数据，留下通过当前 LOD 阈值的子集。光栅阶段再根据同一地址读取索引和顶点。这样目录、筛选元数据和大体积几何正文被解耦，GPU 不需要在层级遍历时读取所有几何。
```

### 3 分钟版本

```text
Hierarchy 与 ClusterPageData 解决的是两个不同问题。Hierarchy 负责搜索和决策，它的 child slot 保存包围体、误差以及 ChildStartReference。这个字段有双重语义：非叶子时是下一级 Hierarchy Node 索引，叶子时是 pageIndex 与页内 clusterOffset 的 packed 地址。NumChildren 则表示从这个起点连续取多少个 Cluster，所以叶子不是必然等于单个 Cluster。

离线构建时，网格先被切成 Cluster，再形成 LOD 与 Cluster Group。AssignClustersToPages 把 Cluster Group Part 放入 Page，得到 PageIndex 和 PageClusterOffset；导出器随后把这两个值回填到对应 Hierarchy child，并分别写出 HierarchyBuffer 和 ClusterPageData。ClusterPageData 顶部是 PageCount 与 PageOffset 表；每个 Page 内有 ClusterCount、ClusterDataOffset 表和变长的 Cluster payload；payload 里保存索引偏移、索引数、LOD 包围球、LOD Error、Edge Length、顶点和索引。

运行时先遍历 Hierarchy。叶子引用会被拆成 pageIndex 和 localClusterOffset，再按 NumChildren 展开成候选 uint2 地址。ClusterCull 经过 PageOffset 和 ClusterDataOffset 两级查表找到 Cluster 头部，在 038 中只做 LOD Error 阈值判断。输出列表仍只保留紧凑地址，HWRasterize 最后才读取真实顶点和索引。

这种设计的核心收益是把高频访问的小型决策数据与低频访问的大型几何数据解耦。Page 组织也为更完整的 Streaming 与 Residency 管理提供了数据基础，但是否真正实现按需加载，还要看运行时有没有 Page 请求、驻留和缺页处理；仅仅有 Page 格式并不等于 Streaming 已完成。
```

---

## 常见追问

### 1. 叶子节点一定等于最终绘制 Cluster 吗？

不一定。叶子 child 只是 Hierarchy 不再继续向下遍历的位置。它可以引用 Page 内一段 Cluster，这些 Cluster 还要经过 Cluster 级裁剪，最后才会进入可见列表。

### 2. 为什么不在 Hierarchy 中直接存顶点和索引？

因为 Hierarchy 要被高频遍历，应该尽量紧凑。顶点和索引体积大、长度可变，而且很多候选最终不会绘制。分离后可以先读取少量决策数据，确定需要时再读取几何。

### 3. `pageIndex + clusterIndex` 解决了什么问题？

它为变长的分页几何提供了紧凑、稳定的逻辑地址。Page 表先定位容器，Cluster 表再定位容器内对象。

### 4. 为什么还需要 `NumChildren`？

`ChildStartReference` 只给出这段 Cluster 的起点。`NumChildren` 告诉运行时从这个起点连续展开多少个 Cluster。

### 5. 叶子引用会跨 Page 吗？

当前代码把一个 `FClusterGroupPart` 的 `PageIndex`、`PageClusterOffset` 和 `Clusters.Num()` 一起写入一个叶子 child，运行时固定 `pageIndex` 并递增页内下标。因此当前实现要求这一段 Cluster 位于同一 Page 内；如果 Group 跨 Page，离线阶段需要把它拆成不同的 Group Part。

[推理] 这一结论来自导出器的 Group Part 回填方式和运行时固定 Page 的展开循环；当前笔记没有把它扩展为所有 UE 版本的通用结论。

### 6. Page 与 Streaming 是什么关系？

Page 是 Streaming 友好的组织单位，但 Page 格式本身只代表数据被分块。只有运行时实现请求、加载、驻留、缺页和回收，才构成完整 Streaming。

### 7. 为什么 ClusterCull 和 HWRasterize 都调用 `GetClusterinfo`？

两者需要同一地址下的不同数据。ClusterCull 需要 Bounds 和 Error 做判断；HWRasterize 需要 BaseAddress、IndexDataOffset 和 IndexCount 读取几何。可见列表只保存地址，因此后者需要重新寻址。

### 8. 为什么偏移不用绝对 GPU 地址？

文件内相对偏移更适合离线序列化和整体上传。Buffer 放到哪块 GPU 内存都不影响文件内部关系，Shader 只需以 Buffer 起点为基准计算。

---

## 小测

### 题 1

已知：

```text
ChildStartReference = 1608
NumChildren = 20
```

请回答：

```text
pageIndex 是多少？
localClusterOffset 是多少？
半开区间是什么？
最后一个 Cluster 下标是多少？
```

答案：

```text
pageIndex = 6
localClusterOffset = 72
半开区间 = [72, 92)
最后一个下标 = 91
```

### 题 2

已知：

```text
pageBase = 1000
clusterCountOnPage = 10
clusterDataOffset[3] = 200
```

求 Cluster 3 的 `clusterBase`：

```text
1000 + 4 + 10 * 4 + 200 = 1244
```

### 题 3

如果 `IndexDataOffset = 628`，当前格式下有多少个顶点？

```text
NumVerts = (628 - 28) / 12 = 50
```

### 题 4

下面说法是否正确？

```text
“当前工程已经把数据分成 Page，所以已经完整实现 Nanite Streaming。”
```

答案：不正确。当前工程有分页组织和 GPU 寻址，但运行时仍一次性上传整个 `mitsuba.nanitemesh`，不能据此证明按需 IO、Residency 和缺页处理已经实现。

---

## 本阶段最终心智模型

```text
Hierarchy 不是几何仓库，而是可见性与 LOD 的导航系统。

叶子不是“几何就存放在这里”，而是“导航到这里后，
请去 ClusterPageData 的某个 Page，从某个 Cluster 开始取一段数据”。

ClusterPageData 也不是一块无结构的顶点数组，
而是 Page 表 -> Cluster 表 -> Cluster payload 的两级索引结构。

运行时先用小而紧凑的数据做决定，
再用紧凑地址找到元数据，
最后只为真正需要光栅化的 Cluster 读取顶点和索引。
```

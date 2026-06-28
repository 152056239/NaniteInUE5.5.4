# 阶段 1 - 006-008 | BVH / Hierarchy 基础

状态：已归档首版。代码讲解主线以 `038实现虚幻的LOD自动切换逻辑` 为准；`006-008` 只作为功能演化对照。

## 结论卡

```text
Nanite 的 BVH / Hierarchy 不是最终几何正文，而是运行时选择 Cluster 的层级目录。

038 工程中：
Res/Data/mitsuba.bvh
   -> 加载成 Nanite.HierarchyBuffer
   -> 绑定给 NodeAndClusterCull.hlsl
   -> 按 node index + child index 解包为 FHierarchyNodeSlice
   -> 根据 LODBounds / MaxParentLODError 判断是否继续访问
   -> internal child 写入下一层 node 队列
   -> leaf child 输出一段 cluster(pageIndex, clusterIndex)
```

阶段 1 要真正建立的不是“BVH 是树”这么一句话，而是下面这条链：

```text
UE Nanite Build 后的数据
   -> Nanite::FResources::HierarchyNodes
   -> FPackedHierarchyNode 顺序写出
   -> 038/Res/Data/mitsuba.bvh
   -> InitHierarchyBuffer 上传 GPU
   -> NodeAndClusterCull 分层遍历
   -> 输出候选 Cluster
```

## 模块位置

阶段 1 位于 Nanite 运行时渲染的最前段，是后续自动 LOD、ClusterCull 和硬件光栅化的基础。

```text
Offline / UE Nanite Build
   ->
HierarchyNodes / ClusterPageData
   ->
038 运行时加载:
   mitsuba.bvh          -> Nanite.HierarchyBuffer
   mitsuba.nanitemesh   -> Nanite.ClusterPageData
   ->
RasterClear
   ->
NodeAndClusterCull    <- 阶段 1 重点
   ->
ClusterCull
   ->
HWRasterize
   ->
VisBuffer64
   ->
Visualization / SwapChain
```

`HierarchyBuffer` 更像“目录”。它告诉运行时：

```text
当前这个 child 覆盖哪片空间？
当前层级误差是否还能接受？
如果要继续细分，下一个 node index 是谁？
如果已经到叶子，对应的是哪个 page 里的哪一段 Cluster？
```

真正的顶点、索引和 Cluster 几何正文不在 `mitsuba.bvh`，而在 `mitsuba.nanitemesh` / `ClusterPageData`。

## 为什么需要它

高模被 Nanite 切成大量 Cluster 后，最笨的运行时选择方式是：

```text
for each cluster:
    判断可见性
    判断 LOD 是否合适
    合适就输出/绘制
```

这个做法的问题是：Cluster 数越多，每帧全扫的成本越不可接受。Nanite 的思路是把选择问题改成层级问题：

```text
先看粗层级的一大片几何是否需要展开；
只有需要更多细节时，才进入更细 child；
如果不需要继续展开，就停在当前层级或输出当前 leaf 覆盖的 Cluster。
```

因此 BVH / Hierarchy 的作用是：

```text
把“遍历所有 Cluster”
变成
“从根节点开始，只沿着必要分支从粗到细访问”。
```

这也是为什么 Nanite 不能只理解成自动 LOD。自动 LOD 是结果，背后的关键是离线构建出可被运行时快速选择的 Cluster 层级结构。

## 输入

038 最终工程中，本阶段的关键输入是：

```text
038实现虚幻的LOD自动切换逻辑/Res/Data/mitsuba.bvh
038实现虚幻的LOD自动切换逻辑/Res/Data/mitsuba.nanitemesh
```

本阶段主要看 `mitsuba.bvh`。

```text
mitsuba.bvh
   -> Hierarchy / BVH 目录数据
   -> 被加载为 Nanite.HierarchyBuffer

mitsuba.nanitemesh
   -> ClusterPageData / 几何正文
   -> 阶段 2 之后重点展开
```

## 输出

阶段 1 的输出不是颜色，也不是最终绘制三角形，而是运行时选择出的中间工作数据：

```text
下一层待访问 node 队列
候选 Cluster 列表
QueueState 中的 cluster 写入偏移 / 总数
```

在 038 里，`NodeAndClusterCull` 会把结果写入：

```text
OutResult
QueueState
OutMainAndPostNodeAndClusterBatches
```

后续 `ClusterCull` 和 `HWRasterize` 会继续消费这些候选 Cluster。

## mitsuba.bvh 是怎么来的

`mitsuba.bvh` 不是 038 工程自己从 mesh 重新 Build 出来的。它来自 UE5.5.4 已经 Build 好的 Nanite 数据。

导出入口在：

```text
038实现虚幻的LOD自动切换逻辑/Res/Data/AssetDefinition_StaticMesh.cpp
```

链路是：

```text
UE 编辑器中选中 StaticMesh
   ->
执行菜单项 Report Info
   ->
ExecuteReportMeshInfo
   ->
StaticMesh->GetRenderData()
   ->
RenderData->NaniteResourcesPtr
   ->
DumpNaniteMesh(RenderData->NaniteResourcesPtr.Get())
   ->
遍历 Nanite::FResources::HierarchyNodes
   ->
逐个 fwrite FPackedHierarchyNode
```

关键代码：

```cpp
static void DumpNaniteMesh(Nanite::FResources* inNaniteMesh)
{
    uint32 hierarchyNodesNum = inNaniteMesh->HierarchyNodes.Num();
    FILE* pFile = fopen(".../Res/Data/HierarchyBuffer.data", "wb");

    for(uint32 i = 0; i < hierarchyNodesNum; i++)
    {
        const Nanite::FPackedHierarchyNode& packedHierarchyNode =
            inNaniteMesh->HierarchyNodes[i];
        fwrite(&packedHierarchyNode, 1, sizeof(packedHierarchyNode), pFile);
    }
}
```

归档理解：

```text
UE 导出时的语义名：HierarchyBuffer.data
038 工程中的文件名：mitsuba.bvh

mitsuba.bvh = Nanite::FResources::HierarchyNodes 的二进制导出结果。
```

## mitsuba.bvh 文件结构

本地文件：

```text
038实现虚幻的LOD自动切换逻辑/Res/Data/mitsuba.bvh
文件大小：4368 bytes
```

038 shader 中定义：

```hlsl
#define NANITE_MAX_BVH_NODE_FANOUT_BITS 2
#define NANITE_MAX_BVH_NODE_FANOUT      (1 << NANITE_MAX_BVH_NODE_FANOUT_BITS)
#define HIERARCHY_NODE_SLICE_SIZE       ((4 + 4 + 4 + 1) * 4 * NANITE_MAX_BVH_NODE_FANOUT)
```

计算：

```text
NANITE_MAX_BVH_NODE_FANOUT = 1 << 2 = 4
HIERARCHY_NODE_SLICE_SIZE = (4 + 4 + 4 + 1) * 4 * 4 = 208 bytes
4368 / 208 = 21
```

所以本地 `mitsuba.bvh` 是：

```text
21 个 FPackedHierarchyNode 顺序排列
每个 node 208 bytes
每个 node 有 4 个 child slice
```

整体排布：

```text
mitsuba.bvh
|
|-- node 0   208 bytes
|-- node 1   208 bytes
|-- node 2   208 bytes
|-- ...
|-- node 20  208 bytes
```

一个 node 内部不是简单的 `child0 全字段 / child1 全字段` 线性结构，而是更接近 GPU 友好的 packed layout：

```text
node base
|
|-- RawData0[child 0] 16 bytes
|-- RawData0[child 1] 16 bytes
|-- RawData0[child 2] 16 bytes
|-- RawData0[child 3] 16 bytes
|
|-- RawData1[child 0] 16 bytes
|-- RawData1[child 1] 16 bytes
|-- RawData1[child 2] 16 bytes
|-- RawData1[child 3] 16 bytes
|
|-- RawData2[child 0] 16 bytes
|-- RawData2[child 1] 16 bytes
|-- RawData2[child 2] 16 bytes
|-- RawData2[child 3] 16 bytes
|
|-- RawData3[child 0] 4 bytes
|-- RawData3[child 1] 4 bytes
|-- RawData3[child 2] 4 bytes
|-- RawData3[child 3] 4 bytes
```

也就是：

```text
64 bytes  RawData0 group
64 bytes  RawData1 group
64 bytes  RawData2 group
16 bytes  RawData3 group
--------------------------------
208 bytes per hierarchy node
```

## child slice 解包结构

运行时不是在 C++ 中直接解释 `mitsuba.bvh`，而是在 HLSL 里从 `ByteAddressBuffer` 手动解包。

入口：

```hlsl
ByteAddressBuffer HierarchyBuffer : register(t0);
```

解包后的语义结构：

```hlsl
struct FHierarchyNodeSlice
{
    float4 LODBounds;
    float3 BoxBoundsCenter;
    float3 BoxBoundsExtent;
    float  MinLODError;
    float  MaxParentLODError;
    uint   ChildStartReference;
    uint   NumChildren;
    uint   StartPageIndex;
    uint   NumPages;
    bool   bEnabled;
    bool   bLoaded;
    bool   bLeaf;
};
```

字段分组理解：

| 字段 | 作用 | 阶段 1 要会说的话 |
|---|---|---|
| `LODBounds` | LOD bounding sphere | 用于估算屏幕投影尺度和 LOD 误差 |
| `BoxBoundsCenter` / `BoxBoundsExtent` | 空间包围盒 | 说明 child 覆盖哪片空间 |
| `MinLODError` / `MaxParentLODError` | 层级误差 | 支撑是否继续展开的判断 |
| `ChildStartReference` | 跳转/Cluster 引用 | internal 时是 node index；leaf 时编码 page + local cluster offset |
| `NumChildren` | 子项数量 | leaf 时通常可理解为 cluster count |
| `StartPageIndex` / `NumPages` | 分页信息 | 与 streaming/page 相关，阶段 2 继续展开 |
| `bEnabled` | child 是否有效 | `Misc2 != 0` |
| `bLoaded` | child 引用是否加载 | `ChildStartReference != 0xffffffff` |
| `bLeaf` | 是否 leaf cluster group | `Misc2 != 0xffffffff` |

## RawData 到字段的映射

`GetHierarchyNodeSlice` 根据 `NodeIndex` 和 `ChildIndex` 找到一个 child slice：

```hlsl
FHierarchyNodeSlice GetHierarchyNodeSlice(ByteAddressBuffer InputBuffer, uint NodeIndex, uint ChildIndex)
{
    const uint BaseAddress = NodeIndex * HIERARCHY_NODE_SLICE_SIZE;

    const uint4 RawData0 = InputBuffer.Load4(BaseAddress + 16 * ChildIndex);
    const uint4 RawData1 = InputBuffer.Load4(BaseAddress + (NANITE_MAX_BVH_NODE_FANOUT * 16) + 16 * ChildIndex);
    const uint4 RawData2 = InputBuffer.Load4(BaseAddress + (NANITE_MAX_BVH_NODE_FANOUT * 32) + 16 * ChildIndex);
    const uint  RawData3 = InputBuffer.Load( BaseAddress + (NANITE_MAX_BVH_NODE_FANOUT * 48) +  4 * ChildIndex);

    return UnpackHierarchyNodeSlice(RawData0, RawData1, RawData2, RawData3);
}
```

映射关系：

```text
RawData0
   -> LODBounds

RawData1.xyz
   -> BoxBoundsCenter

RawData1.w
   -> MinLODError + MaxParentLODError，两个 half float 打包在一个 uint 中

RawData2.xyz
   -> BoxBoundsExtent

RawData2.w
   -> ChildStartReference

RawData3 / Misc2
   -> NumChildren / NumPages / StartPageIndex / leaf/internal/empty 信息
```

一句话：

```text
GetHierarchyNodeSlice(HierarchyBuffer, nodeIndex, childIndex)
就是从 mitsuba.bvh 里取出某个 node 的某个 child，并把 packed uint 数据翻译成有语义的 FHierarchyNodeSlice。
```

## Misc2 位域

UE 导出端和 shader 端对 `Misc2` 的解码一致：

```cpp
NumChildren    = BitFieldExtractU32(Misc2, 9, 0);
NumPages       = BitFieldExtractU32(Misc2, 5, 9);
StartPageIndex = BitFieldExtractU32(Misc2, 16, 9 + 5);
```

位布局：

```text
Misc2 uint32
┌──────────────┬────────────────┬──────────────┬──────────────┐
│ unused/high  │ StartPageIndex │ NumPages     │ NumChildren  │
│ bits 30-31   │ bits 14-29     │ bits 9-13    │ bits 0-8     │
└──────────────┴────────────────┴──────────────┴──────────────┘
```

在本地 `mitsuba.bvh` 中可按下面规则理解：

```text
Misc2 == 0xffffffff
   -> internal child，ChildStartReference 指向下一个 hierarchy node index

Misc2 == 0
   -> disabled / empty child

其它 Misc2
   -> leaf cluster group，Misc2 中包含 NumChildren / NumPages / StartPageIndex
```

注意：

```text
bEnabled = Misc2 != 0
bLeaf    = Misc2 != 0xffffffff
```

所以 internal child 也是 enabled，但不是 leaf。调试时不要只看 `bEnabled`，要结合 `bLeaf` 和 `ChildStartReference`。

## ChildStartReference 的两种解释

`ChildStartReference` 是阶段 1 最重要的字段。

```hlsl
uint ChildStartReference; // Can be node (index) or cluster (page:cluster)
```

### internal child

当：

```text
Misc2 == 0xffffffff
bLeaf == false
```

解释为：

```text
ChildStartReference = 下一个 hierarchy node index
```

运行时会把这个 index 写入下一层待访问 node 队列。

### leaf child

当：

```text
Misc2 不是 0xffffffff，也不是 0
bLeaf == true
```

解释为：

```text
ChildStartReference 高位 -> pageIndex
ChildStartReference 低 8 位 -> localClusterOffset
NumChildren -> clusterCount
```

代码：

```hlsl
uint clusterCount        = inHierarchyNodeSlice.NumChildren;
uint pageIndex           = inHierarchyNodeSlice.ChildStartReference >> 8;
uint localClusterOffset  = inHierarchyNodeSlice.ChildStartReference & 0xFFu;
```

例子：

```text
ChildStartReference = 1608
NumChildren = 20

pageIndex = 1608 >> 8 = 6
localClusterOffset = 1608 & 0xff = 72
cluster range = page 6, cluster 72-91
```

因此一个 leaf child 通常不是一个 Cluster，而是一段 Cluster 范围。

## 本地 mitsuba.bvh 的树形关系

本地 `mitsuba.bvh` 解出来有 21 个 node。粗略树形关系如下：

```text
node 0
├── node 1
│   ├── node 2
│   ├── node 3
│   ├── node 4
│   └── node 5
│       ├── node 6
│       ├── node 7
│       ├── node 8
│       └── node 9
├── node 10
│   ├── node 11
│   │   ├── node 12
│   │   ├── node 13
│   │   ├── node 14
│   │   └── node 15
│   └── node 16
│       └── node 17
├── node 18
│   └── node 19
└── node 20
```

例子：

```text
node 0 child 0: ChildStartReference = 1
node 0 child 1: ChildStartReference = 10
node 0 child 2: ChildStartReference = 18
node 0 child 3: ChildStartReference = 20
```

这些 child 的 `Misc2 == 0xffffffff`，所以它们是 internal child，`ChildStartReference` 应解释为 node index。

另一个例子：

```text
node 2 child 0:
ChildStartReference = 1608
Misc2 = 0x00000014
NumChildren = 20
```

因为 `Misc2` 不是 `0xffffffff`，所以它是 leaf cluster group：

```text
pageIndex = 1608 >> 8 = 6
localClusterOffset = 1608 & 0xff = 72
clusterCount = 20
输出 page 6 的 cluster 72-91
```

## 038 运行时如何使用它

### 1. 加载

```text
038实现虚幻的LOD自动切换逻辑/Nanite.cpp
```

```cpp
D3DResource* InitHierarchyBuffer(D3D12Context& inContext)
{
    D3DResource* resourceWrapper = inContext.InitBufferResource(_4MB);
    resourceWrapper->mResource->SetName(L"Nanite.HierarchyBuffer");
    unsigned char* fileContent = LoadFileContent("Res/Data/mitsuba.bvh", fileSize);
    inContext.UploadDataToGPUBuffer(resourceWrapper, fileContent, fileSize);
    return resourceWrapper;
}
```

### 2. 绑定到 NodeAndClusterCull

```text
038实现虚幻的LOD自动切换逻辑/App.cpp
```

```cpp
sHierarchyBuffer = InitHierarchyBuffer(mD3D12Context);
InitNodeAndClusterCullPass(
    mD3D12Context,
    sQueueState,
    sHierarchyBuffer,
    sMainAndPostNodeAndClusterBatches
);
```

```text
038实现虚幻的LOD自动切换逻辑/NodeAndClusterCull.cpp
```

```cpp
inContext.CreateRWByteAddressBufferUAV(
    descriptorHandle,
    inHierarchyBuffer->mResource,
    DXGI_FORMAT_R32_TYPELESS
);
```

### 3. 每帧分层执行

```cpp
ExecuteRasterClearPass(...);

for (int i = 0; i < 4; i++)
{
    ExecuteNodeAndClusterCullPass(...);
}

ExecuteClusterCullPass(...);
ExecuteHWRasterizePass(...);
ExecuteVisualizationPass(...);
```

038 用多 pass 分层遍历：

```text
第 0 层 pass：从 root work arg 开始
第 1 层 pass：消费上一轮输出的 node 队列
第 2 层 pass：继续消费下一层 node 队列
第 3 层 pass：继续输出候选 cluster
```

这比在一个 shader 中无限 while 遍历整棵树更容易教学和调试。

### 4. Shader 中访问 4 个 child

```hlsl
for(uint i = 0; i < currentArgCount; i++)
{
    uint currentNodeIndex = OutMainAndPostNodeAndClusterBatches.Load(...);

    FHierarchyNodeSlice s0 = GetHierarchyNodeSlice(HierarchyBuffer, currentNodeIndex, 0u);
    totalClusterCount += VisitBVHNode(s0, ...);

    FHierarchyNodeSlice s1 = GetHierarchyNodeSlice(HierarchyBuffer, currentNodeIndex, 1u);
    totalClusterCount += VisitBVHNode(s1, ...);

    FHierarchyNodeSlice s2 = GetHierarchyNodeSlice(HierarchyBuffer, currentNodeIndex, 2u);
    totalClusterCount += VisitBVHNode(s2, ...);

    FHierarchyNodeSlice s3 = GetHierarchyNodeSlice(HierarchyBuffer, currentNodeIndex, 3u);
    totalClusterCount += VisitBVHNode(s3, ...);
}
```

### 5. VisitBVHNode 的决策

```hlsl
bool bShouldVisitChild = ShouldVisitChild(inHierarchyNodeSlice);

if(bShouldVisitChild &&
   !inHierarchyNodeSlice.bLeaf &&
   inHierarchyNodeSlice.ChildStartReference != 0u)
{
    // internal child:
    // ChildStartReference 是下一个 hierarchy node index
    OutMainAndPostNodeAndClusterBatches.Store(..., inHierarchyNodeSlice.ChildStartReference);
}
else
{
    if(bShouldVisitChild)
    {
        // leaf child:
        // ChildStartReference 编码 page + local cluster offset
        StoreCluster(inClusterOffset, inHierarchyNodeSlice);
    }
}
```

这就是阶段 1 的运行时核心。

## ShouldVisitChild 的位置

阶段 1 不要求推完整屏幕误差公式，但要知道它在整体架构中负责什么。

```hlsl
bool ShouldVisitChild(FHierarchyNodeSlice inHierarchyNodeSlice)
{
    float3 boundingSphere = inHierarchyNodeSlice.LODBounds.xyz;
    float4 boundingSpherePositionWS = mul(ModelMatrix, float4(boundingSphere, 1.0f));
    boundingSpherePositionWS = float4(boundingSpherePositionWS.xyz - Nanite_ViewOrigin.xyz, 1.0f);

    float2 projectionScales = GetProjectionScales(
        float4(boundingSpherePositionWS.xyz, inHierarchyNodeSlice.LODBounds.w)
    );

    float lodScale = Nanite_ViewOrigin.w;
    float threshold = lodScale * inHierarchyNodeSlice.MaxParentLODError;

    return projectionScales.x <= threshold;
}
```

概念解释：

```text
LODBounds 提供当前 child 的 bounding sphere；
GetProjectionScales 估计它在屏幕上的投影尺度；
MaxParentLODError 提供该层级的误差信息；
lodScale 来自视角 / 调试参数；
最终判断这个 child 是否值得继续处理。
```

这说明 Nanite 的 LOD 不是简单按距离切换，而是把层级误差和屏幕投影关联起来。

## 与 006-008 的关系

虽然代码讲解以 038 为主，但阶段编号仍叫 `006-008`，因为早期工程的学习目标是一步步认识这个数据结构：

```text
006
   -> 把 hierarchy 数据加载成 GPU buffer

007
   -> 目标是单线程遍历 BVH 所有节点

008
   -> 通过数据画出 NaniteMesh 的 BVH 树

038
   -> 把同一类 hierarchy 数据接入 NodeAndClusterCull，参与最终自动 LOD
```

归档理解：

```text
006-008 是“看懂树长什么样”；
038 是“这棵树如何参与最终运行时选择”。
```

## 证据

| 证据 | 位置 | 说明 |
|---|---|---|
| [代码证据] UE 导出 `HierarchyNodes` | `038.../Res/Data/AssetDefinition_StaticMesh.cpp` | `DumpNaniteMesh` 遍历 `Nanite::FResources::HierarchyNodes` 并 `fwrite` `FPackedHierarchyNode` |
| [代码证据] 038 加载 BVH | `038.../Nanite.cpp` | `InitHierarchyBuffer` 加载 `Res/Data/mitsuba.bvh` 并命名为 `Nanite.HierarchyBuffer` |
| [代码证据] BVH 绑定给 NodeAndClusterCull | `038.../App.cpp` / `NodeAndClusterCull.cpp` | `InitNodeAndClusterCullPass` 接收 `sHierarchyBuffer`，shader 侧为 `HierarchyBuffer:t0` |
| [代码证据] node fanout 为 4 | `038.../Res/Shader/NodeAndClusterCull.hlsl` | `NANITE_MAX_BVH_NODE_FANOUT_BITS = 2`，所以 fanout 为 4 |
| [代码证据] node 大小为 208 bytes | `NodeAndClusterCull.hlsl` | `HIERARCHY_NODE_SLICE_SIZE = 208` |
| [代码证据] 本地文件有 21 个 node | 文件大小计算 | `4368 / 208 = 21` |
| [代码证据] child 解包 | `GetHierarchyNodeSlice` / `UnpackHierarchyNodeSlice` | 从 `ByteAddressBuffer` 读取 raw data 并转成 `FHierarchyNodeSlice` |
| [代码证据] internal/leaf 决策 | `VisitBVHNode` | internal child 写入 node 队列，leaf child 调 `StoreCluster` |
| [文章证据] BattleFire 2-4 页 | BattleFire 文章 | 描述 NaniteMesh 对应 BVH、BVH node 有 4 个 child、child 可能指向 node 或 Cluster |

## 调试抓手

调试 038 时优先沿这条线看：

```text
1. Nanite.cpp
   InitHierarchyBuffer
   确认 mitsuba.bvh 文件大小和上传 buffer

2. App.cpp
   InitNodeAndClusterCullPass
   确认 sHierarchyBuffer 被传入

3. RasterClear.hlsl
   WorkArg0 / WorkArg1 初始化
   确认第一轮 node 队列如何种下 root work

4. NodeAndClusterCull.hlsl
   GetHierarchyNodeSlice
   UnpackHierarchyNodeSlice
   ShouldVisitChild
   VisitBVHNode
   StoreCluster

5. RenderDoc
   看 NodeAndClusterCull_0 / 1 / 2 / 3
   看 HierarchyBuffer / OutMainAndPostNodeAndClusterBatches / QueueState
```

关键观察变量：

```text
currentNodeIndex
ChildIndex
Misc2
bLeaf
ChildStartReference
NumChildren
QueueState[0].mClusterWriteOffset
OutMainAndPostNodeAndClusterBatches
```

## 易错点

### 1. 把 `mitsuba.bvh` 当成几何数据

错。`mitsuba.bvh` 是 hierarchy 目录；几何正文在 `mitsuba.nanitemesh`。

### 2. 把 `ChildStartReference` 固定理解为 node index

错。它必须结合 `bLeaf / Misc2` 判断：

```text
internal child -> node index
leaf child     -> pageIndex + localClusterOffset
```

### 3. 以为一个 leaf child 只对应一个 Cluster

错。`NumChildren` 表示这个 leaf child 覆盖多少个 Cluster。`StoreCluster` 会输出一段 cluster range。

### 4. 只看 `bEnabled`

不够。internal child 的 `bEnabled` 也为 true。区分 internal 和 leaf 要看：

```text
bLeaf = Misc2 != 0xffffffff
```

### 5. 把阶段 1 当成完整自动 LOD

阶段 1 只建立 hierarchy 数据结构和遍历基础。完整自动 LOD 还要结合：

```text
ShouldVisitChild
多 pass 分层遍历
ClusterCull
HWRasterize
VisBuffer64
```

## 面试表达

### 10 秒

```text
038 工程里的 mitsuba.bvh 是 UE Nanite Build 后导出的 HierarchyNodes。它被加载成 HierarchyBuffer，NodeAndClusterCull 按 node index 和 child index 解包 child slice，从粗到细决定继续访问 node 还是输出 Cluster。
```

### 1 分钟

```text
Nanite 的 BVH / Hierarchy 是运行时选择 Cluster 的目录结构。038 工程中，mitsuba.bvh 来自 UE5.5.4 中 Nanite::FResources::HierarchyNodes 的二进制导出；本地文件大小是 4368 字节，每个 packed hierarchy node 是 208 字节，所以共有 21 个 node。每个 node 有 4 个 child slice，shader 通过 GetHierarchyNodeSlice(HierarchyBuffer, nodeIndex, childIndex) 从 ByteAddressBuffer 解包出 FHierarchyNodeSlice。这个 slice 里有 LODBounds、误差、ChildStartReference、NumChildren、NumPages 和 bLeaf。internal child 时 ChildStartReference 是下一个 node index；leaf child 时它编码 pageIndex 和 local cluster offset，NumChildren 表示输出多少个 Cluster。这样运行时就不需要遍历所有 Cluster，而是通过 NodeAndClusterCull 从粗到细选择当前需要的候选 Cluster。
```

### 3 分钟

```text
我会把 Nanite 的 Hierarchy 理解成带有空间包围和误差信息的 Cluster 层级目录。它不是最终顶点和索引数据，而是运行时选择几何细节的导航结构。

在 038 教学工程中，这个结构对应 Res/Data/mitsuba.bvh。它不是项目自己从模型重新构建的，而是从 UE5.5.4 已经 Build 好的 Nanite 数据里导出来的。导出代码在 AssetDefinition_StaticMesh.cpp 中，通过选中 StaticMesh 后执行 Report Info，拿到 RenderData->NaniteResourcesPtr，然后遍历 Nanite::FResources::HierarchyNodes，把每个 FPackedHierarchyNode 直接 fwrite 出来。038 运行时通过 InitHierarchyBuffer 把 mitsuba.bvh 上传成 Nanite.HierarchyBuffer。

文件结构上，mitsuba.bvh 是 21 个 packed hierarchy node 顺序排列。每个 node 是 208 字节，每个 node 有 4 个 child slice。shader 中 GetHierarchyNodeSlice 根据 node index 和 child index 计算偏移，从 ByteAddressBuffer 读取 RawData0、RawData1、RawData2 和 RawData3，再解包成 FHierarchyNodeSlice。RawData0 对应 LODBounds，RawData1 包含 BoxBoundsCenter 和误差，RawData2 包含 BoxBoundsExtent 和 ChildStartReference，RawData3 也就是 Misc2 里打包了 NumChildren、NumPages 和 StartPageIndex。

运行时最关键的是 ChildStartReference 的双重含义。如果当前 child 是 internal child，ChildStartReference 就是下一个 hierarchy node index，会被写入下一层待访问 node 队列；如果当前 child 是 leaf child，ChildStartReference 会被拆成 pageIndex 和 localClusterOffset，再结合 NumChildren 输出一段候选 Cluster。NodeAndClusterCull 每帧分多次 pass 消费当前 node 队列、访问每个 node 的 4 个 child，并根据 ShouldVisitChild 的误差判断决定继续展开还是输出 Cluster。后面的 ClusterCull 和 HWRasterize 再消费这些候选 Cluster。
```

## 常见追问

1. `mitsuba.bvh` 是项目自己 Build 出来的吗？

```text
不是。它来自 UE5.5.4 已经 Build 好的 Nanite::FResources::HierarchyNodes。038 工程只是把导出的 packed hierarchy 数据加载到 GPU 使用。
```

2. 为什么 `mitsuba.bvh` 是 21 个 node？

```text
本地文件大小是 4368 bytes；shader 中一个 hierarchy node 是 208 bytes；4368 / 208 = 21。
```

3. 一个 node 为什么是 4 叉？

```text
shader 中 NANITE_MAX_BVH_NODE_FANOUT_BITS = 2，所以 fanout = 1 << 2 = 4。每个 packed hierarchy node 有 4 个 child slice。
```

4. `ChildStartReference` 到底是什么？

```text
它有双重含义。internal child 中它是下一个 node index；leaf child 中它编码 pageIndex 和 localClusterOffset。
```

5. 怎么判断 internal child 和 leaf child？

```text
本地数据中 Misc2 == 0xffffffff 表示 internal child；Misc2 == 0 表示 empty child；其它值表示 leaf cluster group。shader 中 bLeaf = Misc2 != 0xffffffff。
```

6. leaf child 为什么可能输出多个 Cluster？

```text
因为 leaf child 表示一段 Cluster group。ChildStartReference 给出 page 和起始 cluster offset，NumChildren 给出 clusterCount。
```

7. `HierarchyBuffer` 和 `ClusterPageData` 的区别是什么？

```text
HierarchyBuffer 是目录，回答从哪里继续访问或输出哪个 cluster range；ClusterPageData 是几何正文，保存真正的 Cluster 顶点/索引/编码数据。
```

8. 为什么 038 要执行 4 次 `ExecuteNodeAndClusterCullPass`？

```text
038 采用多 pass 分层遍历。每一轮消费当前 node 队列，产生下一层 node 队列和候选 Cluster。执行多次才能从 root 向下展开多层。
```

## 小测

1. `mitsuba.bvh` 是从 UE 的哪个对象/字段导出的？
2. 为什么可以从 `4368 bytes` 推出本地 BVH 有 21 个 node？
3. 一个 hierarchy node 内部为什么是 4 个 child slice？
4. `RawData0 / RawData1 / RawData2 / RawData3` 分别主要对应哪些语义？
5. `Misc2 == 0xffffffff`、`Misc2 == 0`、其它 `Misc2` 分别表示什么？
6. 为什么 `ChildStartReference` 不能单独解释，必须结合 `bLeaf / Misc2`？
7. leaf child 的 `ChildStartReference = 1608`、`NumChildren = 20` 时，输出的 page 和 cluster 范围是什么？
8. `HierarchyBuffer` 为什么不是最终几何正文？
9. `ShouldVisitChild` 在整体自动 LOD 中承担什么职责？
10. 006-008 和 038 在阶段 1 学习中的关系是什么？

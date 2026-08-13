# 阶段 6 - 019-022 | ClusterPageData、二级寻址与 Vertex Pulling

状态：已完成代码证据与专业讲解；RenderDoc 实帧验证待完成。

## 本阶段结论卡

019-022 把离线导出的 `.nanitemesh` 真正接到 Vertex Shader：先用 `pageIndex` 找 Page，再用 `clusterIndex` 找 Cluster，最后按索引读取 `float3` 顶点位置。

但历史能力必须准确分层：

- 019 定义并导出项目自定义 Page / Cluster 格式；
- 020 证明 leaf reference 能解成 page 与 cluster offset；
- 021 尝试构造 RasterBin / Draw 参数，但写入逻辑仍是实验性占位；
- 022 只绘制固定的 Page 0 / Cluster 0，并用固定 384 顶点上限驱动 VS；
- 022 的 PS 仍为空，因此它证明的是 **真实 Cluster vertex pulling 与硬件光栅输入通路**，不是 VisBuffer 可见结果；
- 038 才使用新 28 字节 Cluster header、可见 Cluster 列表和 `ExecuteIndirect`。

一句话心智模型：

```text
(pageIndex, clusterIndex)
        ↓ 二级表寻址
clusterBase + header
        ↓
SV_VertexID → index → position
        ↓
Model / translated-world / View / Projection
        ↓
hardware rasterization
```

## 1. Hierarchy 与 ClusterPageData 的交接契约

Hierarchy 不直接保存三角形，它只在 leaf 中提供一个几何范围引用：

```text
ChildStartReference = (pageIndex << 8) | clusterOffset
NumChildren         = 该 leaf/group part 的 cluster 数量
```

这来自项目导出代码：

`019NaniteMesh内存格式以及导出代码/Res/Data/NaniteEncode.cpp:4703-4706`

运行时解码：

```hlsl
pageIndex     = ChildStartReference >> 8;
clusterOffset = ChildStartReference & 0xFFu;
```

然后把范围展开为：

```text
(pageIndex, clusterOffset + 0)
(pageIndex, clusterOffset + 1)
...
(pageIndex, clusterOffset + NumChildren - 1)
```

这是阶段 2 的“叶子映射”在运行时的消费端。详细二进制实测见 [阶段 2](stage_02_leaf_nodes_and_paged_data.md)。

## 2. 019 的 `.nanitemesh` 文件布局

项目不是直接复制 UE 内部 ClusterPageData，而是导出一套便于教学的自定义格式。

### 2.1 文件顶层

```text
byte 0: uint32 PageCount
byte 4: uint32 PageOffsets[PageCount]
         ↓
       Page 0
       Page 1
       ...
```

顶层地址公式：

```text
pageBase = Load(4 + pageIndex × 4)
```

### 2.2 每个 Page

```text
pageBase + 0: uint32 ClusterCount
pageBase + 4: uint32 ClusterDataOffsets[ClusterCount]
pageBase + 4 + ClusterCount×4: ClusterData payload area
```

Cluster 地址公式：

```text
clusterDataOffset = Load(pageBase + 4 + clusterIndex × 4)

clusterBase = pageBase
            + 4
            + ClusterCount × 4
            + clusterDataOffset
```

注意 `clusterDataOffset` 相对于 **当前 Page 的 payload area**，不是文件绝对偏移。把相对地址误当绝对地址，是二进制解析中最常见的错误之一。

## 3. Cluster header 的版本演化

### 3.1 019-036 的旧 header：8 字节

019 导出代码 `NaniteEncode.cpp:4713-4718, 4753-4769` 写入：

```text
clusterBase + 0: uint32 IndexDataOffset
clusterBase + 4: uint32 IndexCount
clusterBase + 8: float3 Positions[]
clusterBase + IndexDataOffset: uint32 Indices[]
```

其中：

```text
IndexDataOffset = 8 + NumVerts × 12
```

所以顶点数量可由旧格式反推：

```text
NumVerts = (IndexDataOffset - 8) / 12
```

### 3.2 037-038 的新 header：28 字节

最终导出代码 `038.../NaniteEncode.cpp:4711-4719, 4755-4778` 增加 LOD 数据：

```text
clusterBase +  0: uint32 IndexDataOffset
clusterBase +  4: uint32 IndexCount
clusterBase +  8: float4 LODBounds
clusterBase + 24: half LODError | half EdgeLength
clusterBase + 28: float3 Positions[]
clusterBase + IndexDataOffset: uint32 Indices[]
```

新的偏移公式：

```text
IndexDataOffset = 28 + NumVerts × 12
NumVerts        = (IndexDataOffset - 28) / 12
```

这一差异非常重要。用 022 的 `+8` 解析 038 文件，会把 `LODBounds` 的字节误读成位置；用 038 的 `+28` 解析旧文件，则会跳过真实顶点。格式缺少魔数和版本号，因此文件与 shader 必须来自同一演化目录。

## 4. 为什么是 Page → Cluster 的二级表

二级表把三个问题分开：

```text
PageOffsets          → Page 在文件/Buffer 中的位置
ClusterDataOffsets   → 变长 Cluster 在 Page 中的位置
IndexDataOffset      → 变长 positions 与 indices 的分界
```

Cluster 的顶点数和索引数不同，所以 payload 是变长的。偏移表让 shader 能随机访问任意 Cluster，而不必从 Page 开头逐个扫描。

原始 Nanite 还会用固定大小流送页、根页、Group Part、压缩几何和驻留管理解决大规模数据问题。本项目文件可一次性加载，位置和索引使用未压缩的 `float3` / `uint32`，所以它是“分页寻址教学格式”，不是完整 UE 内存/磁盘编码复刻。

## 5. 019 离线导出如何构造地址

`019.../NaniteEncode.cpp:4681-4722` 同时维护：

- `pageDataOffsets`：每页相对文件起点的位置；
- `pageClusterDataOffsets`：每页每个 Cluster 相对 payload area 的位置；
- `clusterIndexDataOffsets`：每个 Cluster 内 indices 相对 cluster base 的位置；
- `pageDataOffset`：整个文件的累计字节位置；
- `clusterDataOffset`：当前 Page payload 内的累计字节位置。

切换 Page 时会把当前 offsets 数组收束、清零 page-local 累计值，再开始下一 Page。

这种写法的专业检查点是：

1. 所有 offset 的基准必须写清楚；
2. 文件实际写出顺序必须与预计算顺序完全一致；
3. 所有计数和乘法必须检查溢出；
4. `PageCount`、Page index、Cluster index 都必须做范围验证；
5. 格式需要 magic、version、endianness 和总字节数，当前文件尚未提供。

## 6. 020：从 leaf reference 到 Page/Cluster 范围

`020.../ClusterSelection.hlsl:150-169` 扫描 hierarchy slots，找到一个目标层级匹配项后解码：

```text
pageIndex     = childRef >> 8
clusterOffset = childRef & 0xFF
clusterCount  = NumChildren
```

这一步的意义是验证两套文件之间的外键：

```text
mitsuba.bvh 的 leaf reference
               ↓
mitsuba.nanitemesh 的 Page / Cluster
```

但 020 只保留最后一个匹配项，不能代表该 MipLevel 的所有 Cluster。

## 7. 021：间接参数的早期实验不能当最终实现

021 增加 `OutRasterBinMeta` 和 `OutRasterBinData`，意图把选中的 page、cluster offset 和 count 交给光栅阶段。

实际代码 `021.../ClusterSelection.hlsl:173-178` 有明显实验性质：

- `OutRasterBinMeta.Store(0, ...)` 固定写 offset 0；
- 循环中的 `OutRasterBinData.Store(0, ...)` 也反复写 offset 0；
- 循环变量没有用于生成不同 Cluster 记录；
- 仍只使用 `xxxx` 中最后一个匹配 leaf。

所以 021 的正确定位是“确定需要 GPU 生成光栅启动元数据”，不是“多 Cluster 参数已经正确输出”。025-026 才逐步形成一项一个 `uint2(pageIndex, clusterIndex)` 的候选表。

## 8. 022 的 Vertex Shader 二级寻址

代码入口：`022调试完成对Cluster数据的读取和渲染/Res/Shader/HWRasterize.hlsl:17-42`。

022 先硬编码：

```hlsl
uint pageIndex = 0;
uint clusterIndex = 0;
```

随后执行旧格式寻址：

```hlsl
pageBase = ClusterPageData.Load(4 + pageIndex * 4);
clusterCount = ClusterPageData.Load(pageBase);
clusterOffset = ClusterPageData.Load(pageBase + 4 + clusterIndex * 4);
clusterBase = pageBase + 4 + clusterCount * 4 + clusterOffset;

indexDataOffset = Load(clusterBase + 0);
indexCount      = Load(clusterBase + 4);
index           = Load(clusterBase + indexDataOffset + VertexID * 4);
position        = asfloat(Load3(clusterBase + 8 + index * 12));
```

最后只在 `VertexID < indexCount` 时做 MVP 变换。

### 8.1 这就是 Vertex Pulling

Input Assembler 不知道顶点布局，也没有 Vertex Buffer。VS 主动执行：

```text
逻辑顶点序号
  → 索引地址
    → 顶点索引
      → 位置地址
        → float3 position
```

这种方式非常适合变长 Cluster 和 GPU 可见列表，因为同一个 Draw 可以让不同 instance 访问不同 Cluster。

## 9. 为什么 022 固定画 384 个“顶点”

`022.../HardwareRasterization.cpp:186-188` 执行：

```cpp
DrawInstanced(384, 1, 0, 0);
```

依据是：

```text
每 Cluster 最多 128 triangles
Triangle List 每个 triangle 需要 3 indices
128 × 3 = 384
```

真实 Cluster 可能少于 384 个索引。当前方案用固定上限，让 VS 对超过 `IndexCount` 的顶点输出默认位置，以避免每 Cluster 生成不同 VertexCount。

这是一种简化，但并不自动安全。

## 10. 一个贯穿 022-038 的越界读取风险

022 与 038 的 shader 都在判断 `VertexID < IndexCount` **之前**执行索引和位置读取。

038 的顺序尤其清楚：

`038.../Res/Shader/HWRasterize.hlsl:59-65`

```hlsl
index = Load(indexBase + VertexID * 4);
position = Load3(positionBase + index * 12);

if (VertexID < IndexCount) {
    ...
}
```

当 Cluster 的 `IndexCount < 384` 时，超出范围的 invocation 已经先读取了不属于该 Cluster 的字节。之后再把位置设成裁剪值不能撤销越界读。

安全逻辑应先判断：

```hlsl
VSOut Out = MakeCulledOutput();
if (VertexID >= clusterInfo.IndexCount)
    return Out;

uint index = Load(...);
if (index >= NumVerts)
    return Out; // 或记录数据错误
float3 position = Load3(...);
```

当前 header 没直接存 `NumVerts`，虽可从 `IndexDataOffset` 反推，但更稳健的格式应显式保存或在导入时验证所有索引。

这不是理论洁癖：错误索引可能读取下一个 Cluster、Page 尾部或 Buffer 未定义区域，造成设备移除、随机几何或难以复现的 GPU 错误。

## 11. 从单 Cluster 到多 Cluster

022 的输入是固定 `(0,0)`。025-026 增加候选 Buffer，使 `SV_InstanceID` 参与寻址：

```hlsl
packedCluster = VisibleList.Load2(VisibleIndex * 8);
pageIndex     = packedCluster.x;
clusterIndex  = packedCluster.y;
```

此时 Draw 参数可写成：

```text
VertexCountPerInstance = 384
InstanceCount          = visibleClusterCount
StartVertexLocation    = 0
StartInstanceLocation  = 0
```

对应关系：

```text
SV_InstanceID → 第几个可见 Cluster
SV_VertexID   → Cluster 内第几个索引槽位
```

这让一个 Draw/ExecuteIndirect 覆盖多个 Cluster，是 GPU-driven batching 的关键。

## 12. 038 的最终读取契约

038 的 `GetClusterInfo` 同时被 `ClusterCull.hlsl` 和 `HWRasterize.hlsl` 使用：

```text
ClusterPageData t0/t1
    ↓
GetClusterInfo(pageIndex, clusterIndex)
    ├─ BaseAddress
    ├─ IndexDataOffset
    ├─ IndexCount
    ├─ LODBounds
    ├─ LODError
    └─ EdgeLength
```

Cull 阶段可以使用 Bounds / Error，Raster 阶段使用 Index / Position。这体现了同一 Cluster header 同时服务“是否要画”和“如何画”。

HWRasterize 的 C++ 侧创建只有一个 DRAW 参数的 Command Signature，`ByteStride = 16`；执行时：

```cpp
ExecuteIndirect(commandSignature, 1, drawArgs, 0, nullptr, 0);
```

也就是说只执行一个 `D3D12_DRAW_ARGUMENTS`，由它的 `InstanceCount` 批量驱动可见 Cluster。

## 13. 项目实测样本如何用于验证

阶段 2 已对最终 `mitsuba.nanitemesh` 做过二进制实测：Page 6 / Cluster 72 是一个可复核样本，包含 126 个三角形、378 个索引和 84 个顶点。

它适合做本阶段验收，因为：

```text
IndexCount = 378 < 384
```

正好能检验最后 6 个 VS invocation 是否在边界判断前越界读取。RenderDoc 的 shader debugging、GPU validation 或人为添加错误计数 UAV 都可用于确认。

不要把该样本数值当成全局格式常量；它只是当前文件中的一个具体 Cluster。

## 14. 与完整 Nanite 数据系统的边界

完整 Nanite 的内存表示会做量化、bit packing、Cluster 自定义顶点格式、紧凑三角形编码和随机访问；磁盘表示还会使用另一套更适合压缩与流送的编码，并在流入时转码。固定页用于控制碎片，Hierarchy 元数据支持超越当前驻留 cut 的请求。

本项目只实现：

- 一个自定义 `PageOffsets` 文件；
- 变长 Page 与 Cluster；
- 未压缩 `float3` positions；
- 未压缩 `uint32` indices；
- 一次性上传固定 Buffer；
- 简化的 leaf `(page, cluster)` 引用。

没有实现：

- 128 KiB 等生产流送页约束；
- root page 常驻策略；
- GPU page request / CPU 异步 IO；
- 安装、驱逐和引用修补；
- 压缩与 GPU transcode；
- 材质/属性完整编码；
- 对缺页时有效 DAG cut 的维护。

因此面试中应说“复刻了分页随机寻址和 Cluster vertex pulling 的核心教学概念”，不应说“复刻了 UE Nanite 的完整 ClusterPageData 格式”。

## 15. RenderDoc 与二进制验证任务

### 15.1 022 单 Cluster

1. 定位 `DrawInstanced(384,1)`；
2. 确认无 Vertex Buffer，VS 从 `ClusterPageData` 读取；
3. 用 Buffer Viewer 按 `uint32` 检查：
   - `PageCount`；
   - `PageOffsets[0]`；
   - Page 0 `ClusterCount`；
   - `ClusterDataOffsets[0]`；
4. 手算 `clusterBase`，与 VS 实际 Load 地址一致；
5. 在 Mesh Viewer 检查前几个 VS Out；
6. 记录 PS 无输出，不能把图像可见性作为 022 的验收条件。

### 15.2 038 多 Cluster

1. 检查 `VisibleClustersSWHW` 每项为 8 字节 `uint2`；
2. 检查 DrawArgs 前 16 字节；
3. 选择 Page 6 / Cluster 72，验证：
   - `IndexCount = 378`；
   - `IndexDataOffset = 1036`；
   - `NumVerts = (1036 - 28) / 12 = 84`；
4. 抽查一个 index 小于 84；
5. 检查 VertexID 378..383 的 shader 行为，确认是否发生提前读取；
6. 检查 `ClusterPageData` 与可见列表的 SRV/UAV descriptor 类型是否和 HLSL 一致。

建议截图：

```text
stage06_01_page_table.png
stage06_02_cluster_header.png
stage06_03_vertex_pulling_vs.png
stage06_04_visible_cluster_uint2.png
stage06_05_indirect_draw_args.png
stage06_06_out_of_range_invocations.png
```

## 16. 高频误区纠正

### 误区 1：Page index 就是文件字节地址

错误。它先索引 `PageOffsets`，得到的值才是 page base。

### 误区 2：Cluster offset 是文件绝对偏移

错误。它相对 Page payload area，需要加上 page header 和 offset table。

### 误区 3：022 已经由 Cull 选择任意 Cluster

错误。022 硬编码 Page 0 / Cluster 0。

### 误区 4：固定画 384，if 判断后就不会越界

错误。当前 shader 在 if 之前已经读取 index 和 position。

### 误区 5：项目 `.nanitemesh` 就是 UE 原生 ClusterPageData

错误。它是为本工程导出的、版本未标记的教学格式。

### 误区 6：Page 等于一次 Draw

错误。Page 是存储/寻址单元；Draw instance 对应可见 Cluster。同一 Page 可以贡献多个 Cluster，多个 Page 的 Cluster 也可以进入同一个间接 Draw。

## 17. 面试表达

### 10 秒版

```text
019-022 建立了自定义 ClusterPageData 的二级偏移表，VS 通过 pageIndex 找 Page、clusterIndex 找变长 Cluster，再用 SV_VertexID 拉取 index 和 float3 position。022 仍固定 Page0/Cluster0 且 PS 无输出；038 才用可见列表和 ExecuteIndirect 批量驱动 Cluster。
```

### 1 分钟版

```text
这个阶段把 Hierarchy 的逻辑 leaf reference 接到了真实几何。文件顶层先保存 PageCount 和 PageOffsets，每页再保存 ClusterCount 和 ClusterDataOffsets，因此 shader 能通过 pageIndex、clusterIndex 两级寻址到 clusterBase。019 的旧 Cluster header 只有 IndexDataOffset 和 IndexCount，位置从 +8 开始；038 新格式加入 LODBounds、LODError 和 EdgeLength，位置从 +28 开始。022 用 DrawInstanced(384,1) 固定读取 Page0/Cluster0，SV_VertexID 先读索引再读位置，这是 vertex pulling，但 PS 仍没有 VisBuffer 输出。最终版本由 SV_InstanceID 索引可见 Cluster 列表、由 ExecuteIndirect 的 InstanceCount 批量绘制。当前代码还存在边界判断晚于 Buffer Load 的风险，这是我会优先修的健壮性问题。
```

## 18. 常见追问与参考回答

### Q1：为什么 Cluster 要用偏移表？

因为每个 Cluster 的顶点与索引数量不同，payload 是变长的。偏移表提供 O(1) 随机寻址，无需扫描前面的 Cluster。

### Q2：`IndexDataOffset` 为什么有价值？

它标明 positions 区域的结束和 indices 区域的开始，也能结合 header size 反推顶点数。

### Q3：为什么一个 Cluster 用一个 instance？

这样 `SV_InstanceID` 可以直接映射到可见 Cluster 表，而 `SV_VertexID` 在该 Cluster 内遍历最多 384 个索引槽位，一个 Draw 就能覆盖大量 Cluster。

### Q4：CPU 为什么不直接遍历可见 Cluster 发 Draw？

GPU Cull 已经知道可见数量；若读回 CPU 会产生同步。写入 `D3D12_DRAW_ARGUMENTS` 后直接 `ExecuteIndirect`，能保持 GPU-driven 链路。

### Q5：如何让格式更可靠？

增加 magic/version/total size、页与 Cluster 范围校验、显式 NumVerts、溢出检查、文件 hash，并为 exporter 与 shader 建立共享格式定义和自动解析测试。

## 19. 自测题

1. 写出 `clusterBase` 的完整地址公式。
2. 解释 `clusterDataOffset` 的相对基准。
3. 比较旧 8 字节 header 与新 28 字节 header。
4. 用 `IndexDataOffset` 推导新格式 `NumVerts`。
5. 解释 `SV_InstanceID` 与 `SV_VertexID` 的二维索引关系。
6. 指出 038 shader 越界风险的确切执行顺序。
7. 说明为什么 021 还不是正确多 Cluster 输出。

## 20. 延伸资料

- [阶段 2：叶子节点与分页数据](stage_02_leaf_nodes_and_paged_data.md)
- [阶段 5：第一个硬件光栅三角形](stage_05_first_hardware_raster_triangle.md)
- [阶段 7：VisBuffer64 与多 Cluster](stage_07_visbuffer64_and_multi_cluster.md)
- [Epic：Nanite Virtualized Geometry](https://dev.epicgames.com/documentation/en-us/unreal-engine/nanite-virtualized-geometry-in-unreal-engine)
- [Epic：Nanite Technical Details](https://dev.epicgames.com/documentation/en-us/unreal-engine/nanite-technical-details)
- [Brian Karis：Nanite—A Deep Dive（SIGGRAPH 2021 PDF）](https://advances.realtimerendering.com/s2021/Karis_Nanite_SIGGRAPH_Advances_2021_final.pdf)

下一阶段关注“真实三角形已经进入光栅器以后，如何把每像素最近几何压进 `VisBuffer64`”。

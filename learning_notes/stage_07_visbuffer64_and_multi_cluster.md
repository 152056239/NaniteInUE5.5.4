# 阶段 7 - 023-025 | VisBuffer64、可视化与多 Cluster

状态：已完成代码证据与专业讲解；RenderDoc 实帧验证待完成。

## 本阶段结论卡

023-025 把阶段 6 的“真实 Cluster 能进入硬件光栅器”扩展成三件事：

1. Pixel Shader 把几何身份写入 `VisBuffer64`；
2. Compute Shader 把内部身份解码成可观察的 Cluster 调试色；
3. 一个 `ExecuteIndirect` 通过 `InstanceCount` 绘制多个 Cluster。

但这个阶段还没有正确的深度可见性：023/025 对同一像素使用普通 UAV 赋值，多个片元竞争时是数据竞争；没有每帧 Clear，也没有保存 triangle/instance identity。028 才加入深度 + 原子最小值。

一句话心智模型：

```text
visibleCluster[SV_InstanceID]
        ↓ page + cluster
ClusterPageData + SV_VertexID
        ↓ triangle coverage
PS 写 geometry ID
        ↓
VisBuffer64 → Visualization hash color → SwapChain
```

## 1. Visibility Buffer 解决什么问题

传统 forward/deferred 几何 Pass 往往在光栅时直接运行材质 shader，写颜色或 GBuffer。Visibility Buffer 把工作拆成：

```text
阶段 A：确定每像素由哪个几何图元可见
阶段 B：根据几何身份重新读取属性并做材质求值
```

好处是把可见性与材质解耦：几何光栅阶段不需要不断切换复杂材质，只写紧凑身份；真正可见的像素再做材质工作。

当前项目只实现调试子集：阶段 B 不做材质解析，只把 Cluster ID 哈希成颜色。因此它能解释 Visibility Buffer 的数据流，但不是完整 Nanite material resolve。

## 2. 为什么选择 64 位像素

最终 038 将一个像素组织成：

```text
63                              32 31                         0
+--------------------------------+----------------------------+
| asuint(depth)                  | packed geometry ID         |
+--------------------------------+----------------------------+
```

一次 64 位原子比较即可同时选出最近深度并保留 winner 的几何身份。

DX12 资源由 `Nanite.cpp` 创建为：

```text
DXGI_FORMAT_R32G32_UINT
```

HLSL 通过：

```hlsl
RWTexture2D<uint64_t>
```

访问同一个 64 位 texel。RenderDoc 中常以两个 32 位 channel 展示，因此必须明确哪个是高位、哪个是低位，不能把资源查看器的 `x/y` 显示顺序直接当成逻辑打包顺序。

## 3. 023：第一次写 VisBuffer 的真实格式

代码入口：`023标记VisBuffer64/Res/Shader/HWRasterize.hlsl:46-53`。

VS 对固定 Page 0 / Cluster 0 设置：

```hlsl
packedId = (pageIndex + 1) << 8 | (clusterIndex + 1);
```

PS 执行：

```hlsl
VisBuffer64[screenCoord] = uint64_t(packedId) << 32
                         | 0x00000000FFFFFFFF;
```

所以 023 的布局是：

```text
高 32 位 → packed Page/Cluster ID
低 32 位 → 固定 0xFFFFFFFF
```

它和 028/038 的最终布局正好不同。最终版把 **depth 放高位、ID 放低位**，以便对整个 64 位值执行 `InterlockedMin`。

因此解析历史帧时必须先确认版本：

| 版本 | 高 32 位 | 低 32 位 | 写入方式 |
|---|---|---|---|
| 023-026 | Page/Cluster ID | `0xFFFFFFFF` | 普通赋值 |
| 028-038 | `asuint(depth)` | Page/Cluster ID | `InterlockedMin` |

用最终解码器解释 023 数据会得到完全错误的结论。

## 4. 几何 ID 为什么加一

项目编码：

```text
packedId = ((pageIndex + 1) << 8) | (clusterIndex + 1)
```

这样 `packedId == 0` 可以保留给背景/空像素，而合法 Page 0 / Cluster 0 不会被误认为空值。

解码逻辑是：

```text
pageIndex    = (packedId >> 8) - 1
clusterIndex = (packedId & 0xFF) - 1
```

但低 8 位意味着一个隐含约束：

```text
clusterIndex + 1 必须 <= 255
```

否则 cluster bits 会溢出并污染 page 部分。当前 Page 内偏移设计本身也用低 8 位编码 cluster offset，适合当前样本；扩展格式时必须显式验证上限。

## 5. 023 的普通 UAV 写为何不等于可见性选择

多个三角形可能覆盖同一像素。023 的 PS 使用普通赋值：

```hlsl
VisBuffer64[screenCoord] = value;
```

这没有定义“近的赢”或“远的赢”。并行片元同时写同一地址时，最终值依赖执行时序，是数据竞争。

即使只有单 Cluster，也可能有：

- 模型自身重叠；
- 前后表面覆盖同一像素；
- 相邻三角形边界产生相同 pixel coverage；
- 背面剔除设置与 winding 不匹配。

因此 023 只能验证“某些被光栅的像素会收到 ID”，不能验证最终可见面正确。

## 6. 024 的证据缺口必须如实记录

学习计划将 024 标记为“完成 VisBuffer64 的可视化”，但当前仓库顶层不存在 `024...` 演化目录。不能引用一个不存在的历史文件做代码证据。

可核对的事实是：

- 023 的 `Visualization.hlsl` 仍是空函数，C++ Dispatch 也被注释；
- 025 的 `Visualization.hlsl` 已经具有解码和颜色写入；
- 因此“可视化在 023 与 025 之间完成”可以确认，具体 024 的中间源码在当前 checkout 中不可审计。

这也是专业文档维护的一条规则：历史目录名和学习计划不是源码证据；缺文件时必须标记证据缺口，不能自行补造过程。

## 7. 025 的可视化 Pass

`025支持多个Cluster的渲染/Res/Shader/Visualization.hlsl` 执行三步。

### 7.1 读取历史布局

025 使用：

```hlsl
packedData = (uint)pixelValue >> 32;
```

其意图是取高 32 位的几何 ID。由于 cast 与 shift 的精确结合方式可读性差，专业写法应使用清晰的 64 位移位再截断：

```hlsl
uint packedData = uint(pixelValue >> 32);
```

这样避免先截断低 32 位后再右移的歧义。

### 7.2 ID 转调试色

`MurmurMix` 对 cluster index 做整数混合，取三个 byte 作为 RGB，再执行：

```text
Result = Result × 0.8 + 0.2
```

把颜色整体抬亮，便于区分相邻 Cluster。

这不是材质色，也不是法线/LOD 颜色。它只回答：

> 相邻像素最终记录的是不是同一个 Cluster ID？

### 7.3 单线程全屏循环

025 `Visualization.hlsl` 是 `[numthreads(1,1,1)]`，内部循环 `1399 × 479`；C++ 只 `Dispatch(1,1,1)`。

它和 027 的早期 Clear 一样，是串行正确性原型。最终 038 改为 `[numthreads(8,8,1)]`，按像素并行执行。

## 8. 025：多个 Cluster 如何进入一个 Draw

`025.../ClusterSelection.hlsl:155-189` 找到目标层级的所有 leaf 后，向 Buffer 追加：

```hlsl
OutMainAndPostNodeAndClusterBatches.Store2(
    clusterOffset * 8,
    uint2(pageIndex, localClusterIndex));
```

每项 8 字节：

```text
uint2.x = pageIndex
uint2.y = clusterIndex within page
```

随后写 DrawArgs：

```text
uint4(384, totalClusterCount, 0, 0)
```

C++ `HardwareRasterization.cpp:172-180` 创建 `D3D12_INDIRECT_ARGUMENT_TYPE_DRAW` Command Signature，stride 为 16 字节；`HardwareRasterization.cpp:202` 调用 `ExecuteIndirect`。

这形成真正的 GPU-driven 接力：

```text
Compute Cull/Selection
    ├─ 写 visible cluster uint2 list
    └─ 写 D3D12_DRAW_ARGUMENTS
                 ↓ 不读回 CPU
ExecuteIndirect
                 ↓
SV_InstanceID 索引 uint2 list
```

## 9. `SV_InstanceID` 与 `SV_VertexID` 的二维映射

025 HWRaster VS：

```hlsl
uint2 packedCluster = list.Load2(SV_InstanceID * 8);
```

然后：

```text
SV_InstanceID
    → 第几个可见 Cluster
    → (pageIndex, clusterIndex)

SV_VertexID
    → 该 Cluster 的第几个 index entry
    → vertex index
    → position
```

如果 `InstanceCount = N`，固定功能管线逻辑上运行 N 份 384 顶点实例。实际每 Cluster 的 `IndexCount` 可以更小；当前 shader 存在阶段 6 已记录的边界判断晚于 Load 的越界风险。

## 10. 多 Cluster 不等于最终可见 Cluster

025 的列表更准确地说是“目标 Mip 的绘制 Cluster 列表”。它尚未执行：

- Frustum culling；
- HZB occlusion；
- backface cone culling；
- instance culling；
- Cluster 屏幕误差二次过滤；
- HW/SW raster bin 分类。

而且由于 PS 没有原子深度，`VisBuffer64` 的 winner 也不可靠。

因此不能把变量名 `MainAndPostNodeAndClusterBatches` 或“多个 Cluster”外推成完整 Nanite 可见性系统。

## 11. 最终 038 VisBuffer 的精确格式

最终 `HWRasterize.hlsl:74-83` 写：

```hlsl
uint uintz = asuint(In.Position.z);
uint packedId = ((pageIndex + 1) << 8) | (clusterIndex + 1);
uint64_t value = (uint64_t(uintz) << 32) | packedId;
InterlockedMin(VisBuffer64[screenCoord], value);
```

最终 `RasterClear.hlsl:25` 初始化：

```text
0xFFFFFFFF00000000
```

最终 `Visualization.hlsl:30-38`：

```text
读取低 32 位
packedData == 0 → 背景黑
否则解码 Page/Cluster
按 clusterIndex 生成调试色
```

当前低 32 位不包含：

- triangle ID；
- instance ID；
- material ID；
- view ID；
- barycentric coordinates。

这意味着当前结果足以区分 Cluster，却不足以独立完成每像素材质属性恢复。

## 12. 为什么完整 Visibility Buffer 需要 Triangle / Instance

若要在后续材质 Pass 中恢复像素属性，通常至少需要定位：

```text
哪个实例
  → 哪个 Cluster / triangle
    → 三个 vertex indices
      → 三个 positions / UV / normal
        → 屏幕空间重建 barycentrics
          → 插值属性并计算材质
```

只有 Page/Cluster 还不知道 Cluster 内是哪一个三角形覆盖该像素。当前项目不做材质解析，所以省略了这部分。

原始 SIGGRAPH 2021 演讲把 visibility 结果概括为 depth、instance identity 和 triangle identity，并在后续阶段重新加载三角形与属性。本项目只是保留了这一架构思想的调试切片。

## 13. 原子操作解决什么、不解决什么

`InterlockedMin` 解决：

- 多个不透明片元对同一像素的并发 winner 选择；
- depth 与 ID 的一致原子更新；
- 相同 depth 时由 ID 提供确定 tie-break。

它不解决：

- 透明排序与 blending；
- MSAA sample 级身份；
- alpha-masked material 的 coverage；
- depth NaN/负值/映射错误；
- 缺少 triangle/instance identity；
- UAV 越界或 ID 位数溢出；
- 64 位原子硬件能力与性能差异。

## 14. 尺寸不一致对可视化的影响

最终 `VisBuffer64` 是 `1400 × 480`，`VisualizationBuffer` 是 `1399 × 479`。038 `Visualization.hlsl` 使用后者尺寸做边界：

```hlsl
if (DispatchThreadID.xy >= uint2(1399,479)) return;
```

所以最后一列和最后一行 VisBuffer 不会写入 VisualizationBuffer。这避免了对小纹理越界，却让调试图少一圈像素。

正确方案应统一资源尺寸并从常量/资源查询，而不是在不同 shader 中分别硬编码。

## 15. RenderDoc 验证任务

仓库目前没有可打开的 `.rdc`，以下是待执行验收。

### 15.1 023 历史写入

1. 定位 HWRasterize Draw；
2. 检查 PS UAV 为 `R32G32_UINT`；
3. 选择一个被覆盖像素；
4. 验证高 32 位为 `(page+1)<<8 | (cluster+1)`；
5. 验证低 32 位为 `0xFFFFFFFF`；
6. 明确记录这是普通写，不具备深度正确性。

### 15.2 025 多 Cluster

1. 查看 DrawArgs 的 `InstanceCount`；
2. 在候选 Buffer 中检查前 5 个 `uint2`；
3. 在 Mesh Viewer 切换 instance，确认 page/cluster 与位置变化；
4. 检查 Visualization 的单线程 Dispatch；
5. 验证颜色只由 cluster index 决定。

### 15.3 038 最终格式

1. RasterClear 后检查 `FFFFFFFF:00000000`；
2. HWRaster 后选一个遮挡像素；
3. 解码高 32 位 float depth、低 32 位 Page/Cluster；
4. 用 Pixel History / shader debug 核对最小 depth winner；
5. Visualization 后确认背景为黑，非空 Cluster 颜色稳定；
6. 检查最后一行/列未可视化的尺寸差异。

建议截图：

```text
stage07_01_023_packed_layout.png
stage07_02_indirect_args.png
stage07_03_visible_cluster_list.png
stage07_04_instance_mesh_view.png
stage07_05_038_atomic_winner.png
stage07_06_visualization_bounds.png
```

## 16. 高频误区纠正

### 误区 1：023 已经正确解决遮挡

错误。它是无原子的普通 UAV 写，winner 未定义。

### 误区 2：023 与 038 的 64 位布局相同

错误。023 的 ID 在高位；038 的 depth 在高位。

### 误区 3：025 的彩色结果是材质

错误。它只是对 Cluster index 做整数 hash 的调试色。

### 误区 4：`ExecuteIndirect` 表示 CPU 完全不参与渲染

错误。CPU 仍创建资源、录制 Pass、绑定管线并提交命令；只是可见数量不需要 CPU 读回，也不由 CPU 逐 Cluster 发 Draw。

### 误区 5：VisBuffer 有 Page/Cluster 就足够恢复完整材质

错误。还缺 instance/triangle 等定位信息和材质/属性数据。

### 误区 6：学习计划中的 024 可以当源码证据

错误。当前仓库没有 024 目录，只能按 023 与 025 的可见差异描述演化。

## 17. 面试表达

### 10 秒版

```text
023-025 把 Cluster 光栅结果写进 64 位 VisBuffer，再用 compute shader 按 Cluster ID 生成调试色，并由 GPU 写的 InstanceCount 通过 ExecuteIndirect 一次绘制多个 Cluster；这一阶段仍是无深度的普通 UAV 写，028 才加入原子最近片元竞争。
```

### 1 分钟版

```text
这个阶段建立 Visibility Buffer 的最小数据接力。023 在 PS 中写入 Page/Cluster ID，但历史布局是 ID 在高 32 位、低位固定 FFFFFFFF，而且是普通 UAV 赋值，所以有遮挡时存在竞争，不能叫正确可见性。025 的 Compute Shader 解码 ID，用 Murmur hash 给 Cluster 着色；同时 ClusterSelection 输出 uint2(pageIndex, clusterIndex) 列表和 16 字节 D3D12_DRAW_ARGUMENTS，HWRaster 用 ExecuteIndirect，SV_InstanceID 选择 Cluster，SV_VertexID 选择 Cluster 内索引。最终 038 才改成高位 depth、低位 ID，用 InterlockedMin 保留最近片元。当前 ID 没有 triangle 或 instance，调试可视化也不是材质解析。
```

## 18. 常见追问与参考回答

### Q1：Visibility Buffer 为什么能减少材质浪费？

它先以简单 shader 决定每像素可见几何，复杂材质只对 winner 求值，避免对被遮挡片元反复运行材质并减少光栅阶段的材质切换。

### Q2：为什么 depth 与 ID 必须一次原子更新？

如果 depth 和 ID 分开写，可能出现 depth 来自片元 A、ID 来自片元 B 的撕裂组合。64 位原子比较保证 winner 的两部分一致。

### Q3：`InstanceCount` 从哪里来？

上游 compute 根据选中的 leaf 展开 Cluster 并累计数量，写入 DrawArgs 的第二个 `uint`；`ExecuteIndirect` 直接消费它。

### Q4：为什么颜色只 hash cluster，不 hash page？

这是当前调试选择，不保证跨 Page 唯一；相同页内 cluster index 在不同 Page 可能显示相同颜色。更好的调试色应 hash 完整 packed ID。

### Q5：透明几何能直接用原子最小解决吗？

不能。透明需要多层、排序或专门 OIT 结构，单 winner Visibility Buffer 只适合不透明可见面。

### Q6：如何升级为材质解析？

扩展可见性 identity 以定位 instance 和 triangle，保留/加载属性与材质表，在 resolve pass 中重建 barycentrics、插值 UV/normal 并写 GBuffer。

## 19. 自测题

1. 分别画出 023 与 038 的 64 位布局。
2. 解释普通 UAV 写在重叠像素上的竞争。
3. 写出 Page/Cluster 加一编码和减一解码。
4. 解释 `SV_InstanceID × 8` 的地址含义。
5. 说明为何 `ExecuteIndirect` 不需要 CPU 读回 cluster count。
6. 找出 025 可视化的性能瓶颈。
7. 列出做完整 material resolve 还缺少的三类信息。

## 20. 延伸资料

- [阶段 6：ClusterPageData 与 Vertex Pulling](stage_06_cluster_page_data_rendering.md)
- [阶段 8：手动 LOD、原子深度与矩阵](stage_08_lod_depth_and_ue_matrices.md)
- [Epic：Nanite Technical Details](https://dev.epicgames.com/documentation/en-us/unreal-engine/nanite-technical-details)
- [Brian Karis：Nanite—A Deep Dive（SIGGRAPH 2021 PDF）](https://advances.realtimerendering.com/s2021/Karis_Nanite_SIGGRAPH_Advances_2021_final.pdf)

下一阶段为 Visibility Buffer 加入每帧中性清空、原子深度竞争和相机相对坐标。

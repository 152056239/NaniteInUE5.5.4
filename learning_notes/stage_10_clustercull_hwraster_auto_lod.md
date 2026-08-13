# 阶段 10 - 035-038 | ClusterCull、最终 PageData、HWRaster 与自动 LOD 边界

状态：已完成代码证据与专业讲解；已记录阻断正确性的缺陷，运行时与 RenderDoc 实帧验证待完成。

## 本阶段结论卡

035-038 把教学项目的尾部数据链连接起来：层级 Pass 累积候选 Cluster，`ClusterCull` 读取 Cluster 自身 Bounds/Error 做第二次阈值过滤，更新间接 Draw 的 `InstanceCount`；HWRaster 再从最终 28 字节 Cluster header 拉取几何，以 64 位原子值写 `VisBuffer64`。

从静态代码可以确认：

- GPU Buffer 间的数据接力结构存在；
- Node 与 Cluster 两级都有投影尺度/误差比较；
- ClusterCull 会压紧输出并改写 DrawArgs；
- HWRaster 使用 `ExecuteIndirect`；
- Pixel Shader 使用 `InterlockedMin` 写 depth + Page/Cluster ID。

但不能把 038 直接宣布为“自动 LOD 已正确完成”，因为至少存在五项阻断性问题：

1. NodeAndClusterCull 的 64 lane 没有工作索引，重复执行并并发写同一地址；
2. 多个只读 `ByteAddressBuffer` 的 SRV 槽位实际创建了 UAV descriptor；
3. W/S 修改 CPU 相机，但不会独立触发 GPU 常量上传；
4. 层级 predicate 为 false 时没有输出父级代理，可能破坏有效 LOD cut；
5. HWRaster 在 `VertexID < IndexCount` 判断前已读取 index/position，存在越界访问。

因此专业结论是：

> 038 是“自动 LOD 数据流和阈值公式已接入的教学原型”，不是已经通过运行时证据验证的完整、正确、可扩展 Nanite 实现。

## 1. 035-038 的功能演化

| 目录 | 关键变化 | 准确定位 |
|---|---|---|
| `035构建新的硬件光栅化内存` | 增加 8 字节 QueueState；WorkArgs 同时保存 DrawArgs 和 next node range；Cluster 跨层累计 | 建立 Cull → indirect draw 的共享内存契约 |
| `036插入ClusterCull的渲染节点` | 新增 `VisibleClustersSWHW` 与 ClusterCull Pass | 把层级候选与光栅输入分开 |
| `037新的ClusterPageData数据结构` | Cluster header 加入 LODBounds、LODError、EdgeLength，8B 变 28B | 让 ClusterCull 有 Cluster 级误差数据可读 |
| `038实现虚幻的LOD自动切换逻辑` | Node pass 使用 `ShouldVisitChild`，manual macro 关闭；线程组从 1 改成 64；保留相机移动 | 自动判断接入，但同时引入无工作映射的 64-lane 竞态 |

特别注意最后一项：`037 → 038` 对 `NodeAndClusterCull.hlsl` 的关键差异之一只是：

```diff
- [numthreads(1,1,1)]
+ [numthreads(64,1,1)]
```

`MainCS` 没有增加 thread ID。线程数量增加本身不是并行算法，反而让串行逻辑出现 64 份竞争执行。

## 2. 最终帧的数据流

`038.../App.cpp:262-285` 的逻辑顺序：

```text
RasterClear
  ├─ VisBuffer64 = max-depth sentinel
  ├─ QueueState = 0
  └─ WorkArgs[0/1] 初始化

NodeAndClusterCull_0..3
  ├─ current WorkArgs → next WorkArgs
  ├─ Hierarchy predicate
  └─ MainAndPostNodeAndClusterBatches 候选列表

ClusterCull
  ├─ 候选列表 + ClusterPageData metadata
  ├─ Cluster LODError threshold
  ├─ VisibleClustersSWHW
  └─ WorkArg.InstanceCount = visible count

HWRasterize
  ├─ ExecuteIndirect(WorkArg)
  ├─ VisibleClustersSWHW[SV_InstanceID]
  ├─ ClusterPageData index/position
  └─ InterlockedMin(VisBuffer64)

Visualization
  → Page/Cluster debug color

SwapChain
  → Present
```

这条链说明“GPU 生成的数据可以驱动下游”，但多个 Pass 内部各自 `SubmitCommandList()` 并等待 fence。它不是 CPU 一帧一次提交的生产调度，也没有充分重叠 CPU/GPU 工作。

## 3. 035：QueueState 与 DrawArgs 如何贯通

QueueState：

```text
uint mTotalClusterCount
uint mClusterWriteOffset
```

每轮 Node Pass 从 `mClusterWriteOffset` 继续追加候选，最后：

```hlsl
QueueState.mTotalClusterCount = clusterOffset;
QueueState.mClusterWriteOffset = clusterOffset;
OutResult.Store4(0, uint4(384, clusterOffset, 0, 0));
```

所以每轮输出 WorkArg 的前 16 字节都可被解释为：

```text
D3D12_DRAW_ARGUMENTS {
    VertexCountPerInstance = 384,
    InstanceCount          = currentCandidateCount,
    StartVertexLocation    = 0,
    StartInstanceLocation  = 0
}
```

ClusterCull 后只覆盖 byte offset 4：

```hlsl
WorkArg.Store(4, visibleClusterCount);
```

即只把 `InstanceCount` 从候选数改为过滤后数量，保留 384 和两个 0。这是一种简洁的 in-place GPU 参数更新。

## 4. 为什么要在 Hierarchy Cull 后再做 ClusterCull

两级数据粒度不同：

```text
Hierarchy node/slot
    → 粗粒度空间与父级误差
    → 决定继续访问还是产生一批 Cluster 候选

Cluster header
    → 单 Cluster LODBounds / LODError / EdgeLength
    → 对候选做更细粒度判断与光栅路径分类
```

分两级可以避免一开始就为全部 Cluster 读取 metadata，也给实例/节点级和 Cluster 级可见性测试各自的优化空间。

不过当前项目的 `ClusterCull` 只做一个 LOD threshold。变量名包含 `Cull`，不代表已经包含完整 visibility tests。

## 5. 037 的 28 字节 Cluster header

最终 exporter 写：

```text
offset +0  uint32 IndexDataOffset
offset +4  uint32 IndexCount
offset +8  float4 LODBounds
offset +24 uint16 LODError | uint16 EdgeLength
offset +28 float3 Positions[]
...        uint32 Indices[]
```

`LODBounds` 是包围球：xyz 为 center，w 为 radius。`LODError` 与 `EdgeLength` 各用 half float 保存，组合进一个 `uint32`。

shader 解码：

```hlsl
LODError  = f16tof32(packed);
EdgeLength = f16tof32(packed >> 16);
```

两个重要不变量：

1. `IndexDataOffset = 28 + NumVerts × 12`；
2. exporter、ClusterCull 与 HWRaster 必须对 header size 和字段 offset 完全一致。

项目文件无 magic/version，混用 036 shader 与 037 文件会静默误读，因此格式版本化是高优先级可持续性工作。

## 6. ClusterCull 的逐步执行

代码入口：`038.../Res/Shader/ClusterCull.hlsl:235-262`。

### 6.1 读取候选数量

```hlsl
clusterCount = WorkArg.Load2(0).y;
```

即读取 DrawArgs 的第二个 `uint`。

### 6.2 串行读取每个候选

shader 是：

```hlsl
[numthreads(1,1,1)]
```

一个线程循环 `i < clusterCount`，每项从 candidate list 读取 `uint2(page, cluster)`，然后通过两级 Page 表获取 Cluster header。

这避免并发 compaction 难题，适合正确性原型；候选很多时性能会线性增长且无法占满 GPU。

### 6.3 变换 Cluster Bounds

```text
cluster.LODBounds.center
    → ModelMatrix
    → subtract Nanite_ViewOrigin
    → translated-world sphere
```

再调用与 Node Pass 相近的 `GetProjectionScales`。

### 6.4 唯一生效的保留条件

```hlsl
if (projectionScales.x > clusterInfo.LODError * lodScale)
```

满足时把同一个 `uint2` 压紧写入 `OutVisibleClustersSWHW[visibleCount]` 并递增计数。

当前没有额外生效的：

- Frustum test；
- HZB occlusion test；
- backface cone test；
- instance visibility；
- material/bin rejection。

所以更准确的输出名是“通过项目 Cluster LOD threshold 的列表”，而不是完整意义的“可见 Cluster”。

## 7. EdgeLength 分支为什么不等于 HW/SW 分类

代码还比较：

```hlsl
projectionScales.x < abs(EdgeLength) * lodScaleHW
```

if/else 内只有注释：

```hlsl
// hw
// sw
```

无论进入哪边，随后都把候选写到同一个 `OutVisibleClustersSWHW`。

因此静态代码只能证明：

- 有一个预留的 EdgeLength 阈值；
- 作者意图在这里做硬件/软件路径分类；
- 当前没有两个 bin、两个计数或两个执行路径；
- `VisibleClustersSWHW` 名称是目标设计，不是已实现能力。

最终工程只有 `HWRasterize` Pass，没有 SoftwareRasterize Pass。

## 8. ClusterCull 的描述符契约缺陷

HLSL 与 Root Signature：

```text
t0 MainAndPostNodeAndClusterBatches → SRV
t1 ClusterPageData                  → SRV
u0 WorkArg                          → UAV
u1 QueueState                       → UAV
u2 OutVisibleClustersSWHW           → UAV
```

但 `ClusterCull.cpp:70-80` 对 t0/t1 调用的是 `CreateRWByteAddressBufferUAV`。这与 Root Signature 的 SRV range 不一致。

同类问题也存在于 HWRaster 的 t0/t1 绑定。修复原则：

```text
ByteAddressBuffer   → raw buffer SRV descriptor
RWByteAddressBuffer → raw buffer UAV descriptor
```

并让资源状态与用途匹配。没有 Debug Layer 零错误证据前，不能把 Pass 绑定写成已验证正确。

## 9. HWRaster 的间接执行契约

`HardwareRasterization.cpp:171-180` 创建一个只含 DRAW 参数的 Command Signature：

```text
ArgumentType = DRAW
ByteStride   = 16
```

`HardwareRasterization.cpp:202`：

```cpp
ExecuteIndirect(signature, 1, drawArgs, 0, nullptr, 0);
```

这里的 `1` 是“最多执行一个 indirect command”，不是只画一个 Cluster。这个 command 的 `InstanceCount` 可以是 N，所以一个 command 画 N 个 Cluster instances。

`GENERIC_READ` 状态包含 indirect-argument 读取所需的读状态组合；同时 WorkArg 在 ClusterCull 后从 UAV 转回 Generic Read，才能供 ExecuteIndirect 消费。

## 10. HWRaster 的最终 Vertex Pulling

VS 对每个 instance：

```text
VisibleClustersSWHW[SV_InstanceID]
    → pageIndex, clusterIndex
    → GetClusterInfo
    → indexDataOffset, indexCount, bounds/error
```

对每个 logical vertex：

```text
indexAddress = clusterBase + IndexDataOffset + SV_VertexID × 4
vertexIndex  = Load(indexAddress)
position     = Load3(clusterBase + 28 + vertexIndex × 12)
```

坐标链：

```text
positionMS
  → ModelMatrix
  → subtract ViewOrigin
  → rotation-only ViewMatrix
  → ProjectionMatrix
  → SV_Position
```

PS 再把普通 Z depth 和 Page/Cluster ID 打包，执行 `InterlockedMin`。

## 11. HWRaster 的越界读取必须优先修复

当前代码先执行：

```hlsl
vertexIndex = Load(indexBase + VertexID*4);
position    = Load3(positionBase + vertexIndex*12);
```

之后才：

```hlsl
if (VertexID < IndexCount) { ... }
```

而每个 instance 固定发 384 个 vertex invocation。只要 `IndexCount < 384`，多余 invocation 就会越过当前 Cluster 的 indices。

阶段 2 实测 Page 6 / Cluster 72 的 `IndexCount = 378`，所以至少最后 6 个 invocation 会在判断前进行非法语义读取。

修复顺序必须是：

```hlsl
initialize culled VSOut
if (VertexID >= IndexCount) return
load vertex index
validate vertex index / NumVerts
load position
transform
```

这是 P0 正确性问题，不应以“最终位置不输出”掩盖提前发生的越界 Load。

## 12. Node predicate 与 Cluster predicate 的关系

当前有两道不同阈值：

```text
Node ShouldVisitChild:
projectionScales.x <= MaxParentLODError × lodScale

Cluster keep:
projectionScales.x > LODError × lodScale
```

一个使用父级最大误差，一个使用 Cluster 自身误差。概念上，两道条件应共同产生一个无裂缝、不过细、也不缺失的有效 cut。

但当前实现存在需要实证的问题：

- Node false 分支不输出代理；
- 两个不等号与 `GetProjectionScales` 返回量的物理方向尚未用帧数据验证；
- `MinLODError` 解包了却没进入最终条件；
- `USE_MANUAL_LOD_LEVEL=0` 时手动 Mip 值不参与 Node leaf 输出；
- Cluster filter 可能再次丢弃 Node 阶段已选的几何。

因此“公式存在”不等于“LOD cut 正确”。必须验证覆盖完整性、近细远粗趋势与相邻组无裂缝。

## 13. 手动 Mip UI 在 038 中的真实作用

038 仍保留方向键修改 `GlobalConstants_Misc0.x` 并设置 `sIsManualMipLevelChanged`。

但是 `NodeAndClusterCull.hlsl`：

```hlsl
#define USE_MANUAL_LOD_LEVEL 0
```

自动分支不会用 `Misc0.x` 筛选 leaf；ClusterCull 也不读取这个值做过滤。

所以最终 038 中方向键的 Mip 数值本身对自动选择基本不生效，但方向键会触发常量上传。这会产生一个迷惑现象：

```text
先按 W/S → CPU 相机变了，GPU 未更新
再按 Up/Down → 因 manual flag 上传整块常量
             → 相机变化突然在 GPU 生效
```

用户可能误以为是 Mip 切换导致画面变化，实际是相机常量被延迟上传。

## 14. 相机自动 LOD 的 dirty-state 缺陷

`App::RenderOneFrame` 每帧根据 W/S 修改：

```text
sGlobalConstants.mCameraPositionWS.xyz
```

但上传代码被包在：

```cpp
if (sIsManualMipLevelChanged) { UpdateCPUGPUBuffer(...); }
```

W/S 路径不设置该 flag。

正确修复可以是：

```text
viewConstantsDirty |= cameraMoved
viewConstantsDirty |= projectionChanged
viewConstantsDirty |= debugModeChanged

if (viewConstantsDirty)
    upload per-view constants
```

更成熟的 DX12 方案是每帧从 upload ring buffer 分配对齐常量区，避免覆盖 GPU 尚在读取的数据。

## 15. 当前“自动 LOD”最小可验收定义

只有同时满足以下条件，才能把行为升级为已验证：

1. W/S 每帧确实更新 GPU 的 ViewOrigin；
2. Node/Cluster predicate 的输入值随距离变化；
3. 候选与过滤后 Cluster 数呈合理变化；
4. 近处选择更高细节、远处选择更粗代理；
5. 几何覆盖无空洞、无重复层级叠加、无明显裂缝；
6. 相同相机与资产多帧结果稳定；
7. D3D12 Debug Layer / GPU validation 无绑定、越界、Barrier 错误；
8. `.rdc` 能复核事件、常量、Buffer 和 DrawArgs。

当前仓库没有达到这组证据闭环，所以状态仍是部分验证。

## 16. 生产级 Cluster Cull 还应包含什么

完整系统通常要把“LOD 适合”与“当前可见”分开考虑：

```text
Instance / primitive visibility
    ├─ frustum
    ├─ distance / flags
    └─ previous-frame occlusion context

Hierarchy / Cluster LOD
    ├─ projected error
    ├─ resident data cut
    └─ crack-free dependencies

Cluster visibility
    ├─ frustum
    ├─ HZB occlusion
    ├─ backface cone（在适用时）
    └─ HW/SW raster classification
```

项目 `ClusterCull` 只有一条 error threshold，不应把这些缺失路径包装成隐含能力。

## 17. 与完整 UE 5.5.4 Nanite 的边界

当前项目实现/展示：

- 自定义 Hierarchy 与 PageData；
- 两级误差阈值原型；
- GPU candidate/filtered list；
- GPU 改写 DrawArgs；
- VS/PS 硬件光栅；
- 64 位 VisBuffer 原子竞争；
- Cluster 调试色。

当前没有实现或未证明：

- 实例级 GPU culling；
- Frustum / HZB two-pass occlusion；
- 软件光栅和 HW/SW bin；
- streaming requests、residency 与 page pool；
- 完整 DAG cut 和无裂缝依赖；
- instance/triangle visibility identity；
- material resolve / GBuffer；
- deformable/programmable raster 等版本化路径；
- 生产调度与跨平台能力检测；
- 完整 UE 5.5.4 数据格式。

原始演讲和 Epic 文档用于校准“完整架构为什么存在这些模块”；项目源码用于证明“当前教学原型到底写了哪些模块”。两类证据不能互相代替。

## 18. 修复优先级建议

### P0：先让结果可信

1. 把 NodeAndClusterCull 暂时恢复 `[numthreads(1,1,1)]` 作为串行基线，或正确使用 thread ID；
2. 为 t0/t1 创建 raw SRV，修复所有 Root Signature/descriptor 类型不匹配；
3. 把 HWRaster 的 IndexCount 判断移到任何 Buffer Load 之前；
4. 相机移动独立设置常量 dirty；
5. 明确并修复 Node false 分支的代理几何输出；
6. 给 candidate/node/visible buffers 添加容量检查。

### P1：建立自动验证

1. 为 `.bvh` / `.nanitemesh` 加 magic/version/size；
2. CPU 参考解析器验证所有 offset、index 和 bounds；
3. 保存固定相机位置的 golden counts；
4. Debug Layer + GPU validation 零错误；
5. 保存可打开的 `.rdc` 与解码记录。

### P2：再做性能和完整性

1. Node/Cluster Cull 并行 compaction；
2. DispatchIndirect 与动态层数；
3. 减少每 Pass Submit/Wait；
4. 加 Frustum/HZB；
5. 实现真正 HW/SW bin 与软件光栅；
6. 扩展 visibility identity 与 material resolve；
7. 最后再考虑 streaming/residency。

这个顺序符合专业工程原则：先有可复现的正确性基线，再增加并行与功能。

## 19. RenderDoc / PIX 完整验收清单

仓库当前只有：

```text
038实现虚幻的LOD自动切换逻辑/_renderdoc_test/Nanite38_thumb.png
```

没有可打开的 `.rdc`。缩略图只能证明曾有画面，不能证明 Pass 内数据正确。

### 19.1 帧级顺序

记录事件号：

```text
RasterClear
NodeAndClusterCull_0
NodeAndClusterCull_1
NodeAndClusterCull_2
NodeAndClusterCull_3
ClusterCull
HWRasterize
Visualization
SwapChain
```

### 19.2 计数闭环

对同一帧记录：

| 指标 | 值 |
|---|---:|
| Node level 0 current/next | 待测 |
| Node level 1 current/next | 待测 |
| Node level 2 current/next | 待测 |
| Node level 3 current/next | 待测 |
| candidate Cluster count | 待测 |
| ClusterCull output count | 待测 |
| ExecuteIndirect InstanceCount | 待测 |

必须满足：

```text
output count <= candidate count
InstanceCount == output count
```

### 19.3 单 Cluster 地址闭环

从 `VisibleClustersSWHW[k]` 取 `(page,cluster)`：

1. 手算 pageBase；
2. 手算 clusterBase；
3. 解码 28 字节 header；
4. 抽查 index 与 position；
5. 在 Mesh Viewer 对照该 instance 的 VS Out。

### 19.4 LOD 行为闭环

在至少三个相机距离捕获：

| 距离 | GPU ViewOrigin | candidate | filtered | triangles/VS invocations | 画面 |
|---:|---|---:|---:|---:|---|
| 近 | 待测 | 待测 | 待测 | 待测 | 待测 |
| 中 | 待测 | 待测 | 待测 | 待测 | 待测 |
| 远 | 待测 | 待测 | 待测 | 待测 | 待测 |

同时保存每个样本的 `projectionScales.x`、node error、cluster error 和谓词结果。

### 19.5 稳定性与安全

1. 对固定相机连续抓多帧，Buffer 结果必须确定；
2. 开启 GPU validation 检查 descriptor mismatch；
3. 用 Page 6 / Cluster 72 验证 378..383 invocation；
4. 对空列表确认 `InstanceCount = 0`；
5. 对最大候选压力测试容量边界；
6. 检查 VisBuffer 解码出的 Page/Cluster 均合法。

建议产物：

```text
stage10_auto_lod_near.rdc
stage10_auto_lod_mid.rdc
stage10_auto_lod_far.rdc
stage10_counts.md
stage10_descriptor_validation.txt
stage10_address_recompute.md
```

## 20. 高频误区纠正

### 误区 1：目录叫“实现自动 LOD”，就代表功能已验证

错误。目录名表达目标；正确性由常量更新、谓词、输出 cut、稳定性和实帧共同证明。

### 误区 2：`VisibleClustersSWHW` 说明软件光栅已实现

错误。EdgeLength 分支为空，只有同一列表与 HWRaster Pass。

### 误区 3：ClusterCull 已经做完整可见性剔除

错误。当前只有 `projectionScales.x > LODError × lodScale`。

### 误区 4：间接绘制等于整帧 CPU 零提交

错误。CPU 仍录制并提交各 Pass；间接绘制只避免读回可见数量和逐 Cluster Draw。

### 误区 5：改变方向键是在最终自动模式中切换 Mip

不准确。manual macro 为 0；方向键主要会触发整块常量上传，可能顺带让之前的相机变化生效。

### 误区 6：输出位置被裁掉就不会发生越界读取

错误。读取发生在 `if` 之前。

### 误区 7：画面缩略图足以证明算法正确

错误。必须保存 `.rdc` 并核对事件、常量、Buffer、地址、计数与像素值。

## 21. 面试表达

### 10 秒版

```text
035-038 串起了 Hierarchy 候选、Cluster LOD threshold、GPU 改写 DrawArgs、ExecuteIndirect vertex pulling 和 64 位 VisBuffer；但 64-lane Node Pass、SRV/UAV 绑定、相机上传和越界读取仍有缺陷，所以我把它定义为自动 LOD 数据流原型，而非完整正确的 UE Nanite。
```

### 1 分钟版

```text
最终阶段先让四轮 NodeAndClusterCull 把 leaf 展开成 uint2 的 Page/Cluster 候选，并把候选数写入 D3D12_DRAW_ARGUMENTS。ClusterCull 是单线程参考实现，它读取 037 新增的 28 字节 Cluster header，用 LODBounds 和 LODError 做 projectionScales.x > error×lodScale 判断，把通过项压紧到 VisibleClustersSWHW，并原地更新 InstanceCount。HWRaster 随后 ExecuteIndirect，每个 instance 拉取一个 Cluster 的索引与位置，PS 用 InterlockedMin 写 depth+ID。静态链路完整，但当前 038 不能直接宣称自动 LOD正确：Node shader 64 个 lane 没用线程 ID、SRV 槽位创建 UAV descriptor、W/S 不触发常量上传、停止展开时没有父代理输出，VS 还在边界判断前读取索引。我会先修这些 P0 问题并建立串行基线和三距离 RenderDoc 计数闭环，再优化并行。
```

### 3 分钟展开结构

1. 讲 035 QueueState / WorkArgs 内存契约；
2. 讲 036 candidate → filtered list 的阶段分离；
3. 讲 037 28B header 让 Cluster error 可用；
4. 推导 ClusterCull 唯一生效 predicate；
5. 解释 EdgeLength 分支为何不是 HW/SW 实现；
6. 讲 ExecuteIndirect 的一个 command、多 instances；
7. 讲 HWRaster address chain 与原子 VisBuffer；
8. 主动指出五项 P0 缺陷和完整 UE 边界；
9. 给出可执行的实帧验收方案。

## 22. 常见追问与参考回答

### Q1：Hierarchy Cull 和 ClusterCull 为什么都判断 LOD？

前者以 node/group 级数据决定层级推进并减少候选范围，后者用单 Cluster metadata 做细粒度过滤或路径分类。两者应共同产生有效 cut，而不是互相独立随意丢弃。

### Q2：为什么 ClusterCull 先用单线程？

它提供容易验证的 compaction 参考：输出顺序确定、offset 简单。并行版应先与它逐项对比，再用原子或 prefix sum 扩展。

### Q3：`ExecuteIndirect` 如何接收过滤后数量？

ClusterCull 把 visible count 写到 WorkArg byte 4，也就是 `D3D12_DRAW_ARGUMENTS.InstanceCount`。HWRaster 不读回 CPU，直接用同一 Buffer 执行。

### Q4：如何实现真正 HW/SW 分类？

需要至少两个输出 bin/计数与各自参数：大三角形进入硬件 Draw，微小三角形进入 compute software raster；两条路径最终以一致的深度/ID 编码竞争同一 Visibility Buffer。

### Q5：为什么格式版本化重要？

037 把 position 起点从 +8 改成 +28；没有 version 时，错误 shader 仍可能读到“合法字节”并产生随机几何，问题难以诊断。

### Q6：自动 LOD 如何证明不是距离偶然变化？

同时记录 GPU 常量、投影尺度、误差阈值、node/cluster count、DrawArgs 和画面；控制除相机距离外的变量，并用多帧/多距离重复验证。

### Q7：与完整 UE 最大的差距是什么？

不只是性能，而是完整性：实例/遮挡可见性、HW/SW 双路径、有效 DAG/streaming cut、完整 visibility identity、材质解析和生产调度都未实现。

## 23. 自测题

1. 画出 candidate list → ClusterCull → filtered list → DrawArgs → HWRaster。
2. 写出 ClusterCull 的唯一保留谓词。
3. 说明 WorkArg byte 4 为什么就是 InstanceCount。
4. 比较 036 旧 header 与 037 新 header。
5. 解释 EdgeLength if/else 为什么没有功能效果。
6. 列出 038 阻断“自动 LOD 已正确”结论的五项问题。
7. 设计近/中/远三帧的数值验收表。
8. 说明一个 indirect command 如何绘制 N 个 Cluster。
9. 按 P0/P1/P2 给出你的修复顺序。

## 24. 延伸资料

- [阶段 6：ClusterPageData 与 Vertex Pulling](stage_06_cluster_page_data_rendering.md)
- [阶段 7：VisBuffer64 与多 Cluster](stage_07_visbuffer64_and_multi_cluster.md)
- [阶段 8：手动 LOD、原子深度与矩阵](stage_08_lod_depth_and_ue_matrices.md)
- [阶段 9：分层 WorkArgs 与 BVH 并发](stage_09_visitnode_layered_bvh_culling.md)
- [DX12 Nanite 框架总览](DX12_NANITE_FRAMEWORK.md)
- [内容范围与证据规则](CONTENT_SCOPE.md)
- [Epic：Nanite Virtualized Geometry](https://dev.epicgames.com/documentation/en-us/unreal-engine/nanite-virtualized-geometry-in-unreal-engine)
- [Epic：Nanite Technical Details](https://dev.epicgames.com/documentation/en-us/unreal-engine/nanite-technical-details)
- [Epic：Unreal Engine 5.5 Release Notes](https://dev.epicgames.com/documentation/en-us/unreal-engine/unreal-engine-5-5-release-notes)
- [Brian Karis：Nanite—A Deep Dive（SIGGRAPH 2021 PDF）](https://advances.realtimerendering.com/s2021/Karis_Nanite_SIGGRAPH_Advances_2021_final.pdf)

到这里，阶段 0-10 的主学习链已经闭环；下一步不是继续堆概念，而是按 P0 修复、保存 `.rdc`、回填三距离计数，让“结构理解”升级为“可复现证据”。

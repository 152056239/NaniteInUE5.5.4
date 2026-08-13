# 阶段 5 - 018 | 硬件光栅化第一个三角形

状态：已完成代码证据与专业讲解；RenderDoc 实帧验证待完成。

## 本阶段结论卡

018 验证了一个最小的 **无 Vertex Buffer、由 `SV_VertexID` 生成顶点、进入固定功能硬件光栅器** 的图形管线通路。

它没有把三角形写进 RTV，也没有写入 `VisBuffer64`。因此准确表述是：

> 018 建立并调用了第一个硬件光栅 Draw，验证 VS 变换、图元装配和无附件图形 PSO 的执行契约；它不是可见画面闭环，也还没有读取 Nanite Cluster 几何。

这个阶段最重要的专业能力，是能区分“Draw 被提交”“光栅器产生片元”“片元被保存到可观察目标”三件不同的事。

## 1. 为什么先画硬编码三角形

如果直接把 Hierarchy、分页地址、Cluster vertex pulling、间接绘制和 Visibility Buffer 一次性接入，画面错误时无法判断问题来自哪里。

018 暂时隔离数据系统，只验证图形管线：

```text
SV_VertexID
    ↓
VS 中生成 3 个位置
    ↓ Model / View / Projection
固定功能 Triangle Setup / Rasterization
    ↓
PS 被调用，但不写任何目标
```

这是典型的“最小契约测试”：每次只证明一段通路成立，再逐步替换输入与输出。

## 2. C++ 侧建立的图形管线

代码入口：`018使用硬件光栅化渲染第一个三角形/HardwareRasterization.cpp`。

### 2.1 Shader Model 与阶段

`HardwareRasterization.cpp:9-11` 编译：

```text
MainVS → vs_6_6
MainPS → ps_6_6
```

虽然 shader 使用 Shader Model 6.6，但当前逻辑只依赖普通 VS/PS 和 64 位资源路径的后续准备。不能仅凭版本号把它描述成 Mesh Shader 或 Nanite 完整硬件路径。

### 2.2 Root Signature

018 的根参数只有两项：

```text
root parameter 0 → b0 GlobalConstants
root parameter 1 → descriptor table（t0..t6 + u0）
```

但本次 VS 的三个位置是硬编码的，PS 也没有使用 UAV。因此 descriptor table 主要是为后续 ClusterPageData 和 VisBuffer 接入预留契约。

### 2.3 没有 Input Layout，也没有 Vertex Buffer

`HardwareRasterization.cpp:123-128` 把 Input Layout 设为 0 elements。执行时也没有调用 `IASetVertexBuffers`。

顶点来源完全是系统值：

```text
SV_VertexID = 0, 1, 2
```

这和后续 vertex pulling 的思想一致：VS 根据一个整数索引主动从 Buffer 获取顶点，而不是让 Input Assembler 按固定 Vertex Buffer Layout 自动取数。

不过 018 还没有真正“pull”资源；它只是根据 `VertexID` 在 shader 中选择常量位置。

### 2.4 无颜色附件、无硬件深度

`HardwareRasterization.cpp:129-167` 的关键 PSO 状态是：

```text
PrimitiveTopologyType = TRIANGLE
CullMode              = BACK
FrontCounterClockwise = true
DepthClipEnable       = true
DepthEnable           = false
NumRenderTargets      = 0
RTVFormat             = UNKNOWN
DSVFormat             = UNKNOWN
```

因此它既不写 RTV，也不写 DSV。后期 Visibility Buffer 路径会在 Pixel Shader 中写 UAV，所以不需要传统颜色附件；但 018 的 PS 目前连 UAV 写入也没有。

## 3. Shader 如何生成三角形

代码入口：`018.../Res/Shader/HWRasterize.hlsl:16-41`。

VS 硬编码三个模型空间点：

```text
v0 = (-0.5, -0.5, 0, 1)
v1 = ( 0.5, -0.5, 0, 1)
v2 = ( 0.0,  0.5, 0, 1)
```

然后通过 `SV_VertexID` 选择位置，并做：

```hlsl
positionWS = mul(ModelMatrix, positionMS);
positionVS = mul(ViewMatrix, positionWS);
Out.Position = mul(ProjectionMatrix, positionVS);
```

最后 `MainPS` 返回 `void`，函数体为空。

### 3.1 这验证了什么

- Draw 的 3 个顶点能触发 VS；
- 无 Vertex Buffer 的系统值输入可工作；
- Model / View / Projection 常量可以进入 VS；
- 输出 `SV_Position` 可以进入固定功能图元装配和光栅阶段；
- 无 RTV / DSV 的 Graphics PSO 可以被用于后续 UAV raster 方案。

### 3.2 这没有验证什么

- 没有验证 `ClusterPageData` 地址计算；
- 没有验证索引与顶点读取；
- 没有验证 `VisBuffer64` 写入；
- 没有验证多个 Cluster；
- 没有验证间接绘制参数；
- 没有验证最终屏幕颜色。

## 4. Draw 调用的精确含义

`HardwareRasterization.cpp:169-190` 绑定 viewport、scissor、Root Signature、PSO、常量缓冲和 descriptor table，最后执行：

```cpp
DrawInstanced(3, 1, 0, 0);
```

参数解释：

| 参数 | 值 | 含义 |
|---|---:|---|
| VertexCountPerInstance | 3 | 一个三角形的三个顶点 |
| InstanceCount | 1 | 只运行一个实例 |
| StartVertexLocation | 0 | `SV_VertexID` 从 0 开始 |
| StartInstanceLocation | 0 | `SV_InstanceID` 从 0 开始 |

这一阶段由 CPU 决定 Draw 的规模。后期 038 改为：

```text
GPU Cull 写 D3D12_DRAW_ARGUMENTS
          ↓
ExecuteIndirect
          ↓
VertexCountPerInstance = 384
InstanceCount = visible cluster count
```

这才是 GPU-driven 的关键转变：CPU 不再逐 Cluster 发 Draw，也不需要读回可见数量。

## 5. “硬件光栅化”到底硬件做了什么

即使顶点来自 shader，传统硬件光栅器仍负责：

- 三角形装配；
- 背面剔除；
- 裁剪与 viewport 变换；
- 覆盖测试与 fragment 生成；
- 插值 `VSOut`；
- 调用 Pixel Shader。

所以“vertex pulling”不等于“软件光栅化”。判断路径要看谁负责 triangle setup 和 coverage：

```text
VS 拉取顶点 + 固定功能 rasterizer → 硬件光栅路径
Compute shader 自己做投影、包围盒和像素覆盖 → 软件光栅路径
```

本项目最终 038 只保留 VS/PS 硬件路径，没有实现完整 Nanite 的硬件/软件双路径选择。

## 6. 为什么 PS 可以不返回颜色

传统教程通常写：

```hlsl
float4 MainPS(...) : SV_Target0
```

但 Visibility Buffer 路径关注的是向 UAV 写入压缩 ID，而不是输出材质颜色到 RTV。因此可以创建 `NumRenderTargets = 0` 的管线，让 PS 只执行副作用写入。

018 只是把管线状态提前搭好，PS 还没有副作用；023 才开始标记 `VisBuffer64`，028 又加入深度打包和原子竞争。

因此不能说“PS 返回 void 所以三角形没有被光栅化”；更准确地说：

> 光栅化可能产生了 PS invocation，但没有任何持久输出，无法从目标资源证明结果。

## 7. 为什么 `VisBuffer64` 的 Barrier 仍不能证明写入

018 在 Draw 前把 `VisBuffer64` 从 `GENERIC_READ` 转到 `UNORDERED_ACCESS`，Draw 后再转回去。

Barrier 只说明 C++ 预期这段 Pass 可能写 UAV；它不会自动产生写入。必须同时满足：

1. shader 声明正确的 UAV；
2. descriptor 指向正确资源；
3. Root Signature 可见；
4. shader 执行写操作；
5. 坐标和格式合法。

018 的第 4 条不成立，所以资源状态转换只是预备动作。

## 8. 从 018 到 038 的演化

| 版本 | 顶点来源 | Draw 规模 | 像素输出 |
|---|---|---|---|
| 018 | VS 硬编码 3 点 | `DrawInstanced(3,1)` | 无 |
| 022 | 固定 Page 0 / Cluster 0，从 PageData 拉取 | `DrawInstanced(384,1)` | 无 |
| 023 | 同上 | 固定 384 | 写几何标识 |
| 025-026 | `SV_InstanceID` 索引多个候选 Cluster | GPU/间接参数开始成形 | 多 Cluster ID |
| 028 | 多 Cluster vertex pulling | 间接绘制 | `[depth bits | ID]` + `InterlockedMin` |
| 038 | `VisibleClustersSWHW` + 新 Cluster header | `ExecuteIndirect` | 原子 Visibility Buffer |

专业学习顺序不是“重复画三角形”，而是每一版只增加一个不变量：

```text
管线能执行
  → 数据能取出
    → 多 Cluster 能索引
      → 像素能标识
        → 深度能竞争
          → 可见数能由 GPU 驱动
```

## 9. 与完整 UE Nanite 的边界

完整 Nanite 会根据 Cluster 大小和平台能力选择硬件或软件光栅路径，并将可见性结果用于后续材质求值。项目 018-038 主要展示：

- VS/PS 硬件光栅；
- `ByteAddressBuffer` vertex pulling；
- 64 位原子 VisBuffer；
- 一个简化的 Cluster ID 编码。

项目没有证明或实现：

- software rasterizer；
- 小三角形路径选择；
- Mesh Shader / Primitive Shader 生产分支；
- 完整 instance/triangle ID 编码；
- 材质分类与 GBuffer 输出；
- 完整 UE 5.5.4 平台兼容矩阵。

阅读 Epic 文档和原始演讲时，应把它们作为完整架构口径；阅读本项目时，以代码实际存在的 VS/PS 路径为准。

## 10. RenderDoc 验证任务

仓库没有 `.rdc`，以下是待执行验收。

### 10.1 018 历史版本

1. 在 Event Browser 定位 `HWRasterize`；
2. 选中 `DrawInstanced(3,1,0,0)`；
3. Pipeline State 检查：
   - topology 为 Triangle List；
   - Vertex Input 没有 Vertex Buffer；
   - VS/PS 为 `HWRasterize.hlsl`；
   - RTV / DSV 均未绑定；
   - Depth Test disabled；
4. Mesh Viewer 检查 VS Out 的三个 clip-space 坐标；
5. Pixel History 预计不能看到该 Draw 对颜色目标或 VisBuffer 的有效写入。

### 10.2 038 最终版本对照

1. 选中 `ExecuteIndirect`；
2. 查看参数 Buffer 的四个 `uint`；
3. 验证 `VertexCountPerInstance == 384`；
4. 验证 `InstanceCount` 等于 Cull 输出的可见 Cluster 数；
5. 查看 VS 输入中 `SV_InstanceID` 是否映射到正确的 `(pageIndex, clusterIndex)`；
6. 检查 PS 的 UAV 为 `R32G32_UINT` VisBuffer；
7. 确认 PSO 的 `DepthEnable == false`，深度竞争来自原子写而不是 DSV。

建议截图：

```text
stage05_01_draw3_pipeline.png
stage05_02_no_vertex_buffer.png
stage05_03_vs_output_triangle.png
stage05_04_no_attachments.png
stage05_05_038_execute_indirect.png
```

## 11. 高频误区纠正

### 误区 1：018 已经在屏幕上画出三角形

代码不能支持这个结论。PS 无输出，PSO 无 RTV，VisBuffer 也没有写入。

### 误区 2：没有 Vertex Buffer 就不是硬件光栅

错误。顶点可由 VS 根据系统值主动读取/生成；固定功能硬件仍可负责三角形装配与 coverage。

### 误区 3：Shader Model 6.6 等于 Mesh Shader

错误。shader profile 明确是 `vs_6_6` 和 `ps_6_6`，不是 `ms_6_x`。

### 误区 4：Draw 以后切换了 UAV 状态，所以 UAV 一定被写

错误。Barrier 不产生 shader 副作用。

### 误区 5：一个三角形跑通就等于 Nanite 跑通

错误。Nanite 的关键还包括 Cluster 数据、层级 LOD、GPU 可见列表、间接绘制、Visibility Buffer 和更完整的流送/材质系统。

## 12. 面试表达

### 10 秒版

```text
018 用 SV_VertexID 在 VS 中生成三个点，通过 DrawInstanced(3,1) 验证了无 Vertex Buffer 的硬件光栅通路；但 PS 无输出、PSO 无 RTV/DSV，所以它只是管线契约测试，不是可见 Nanite 结果。
```

### 1 分钟版

```text
我会把 018 定义为最小硬件光栅管线验证。C++ 创建了 VS/PS Graphics PSO，Input Layout 为空，DrawInstanced 发出三个顶点；VS 根据 SV_VertexID 生成三角形并经过 Model、View、Projection 变换，固定功能硬件负责装配、裁剪和 coverage。这个版本的 Pixel Shader 是空的，NumRenderTargets 为 0，也没有对 VisBuffer64 做 UAV 写入，所以不能说屏幕结果已经闭环。它的价值在于把后续复杂问题隔离：022 再接 ClusterPageData，025 接多 Cluster，028 接原子深度，038 才由 GPU Cull 生成 ExecuteIndirect 参数。
```

## 13. 常见追问与参考回答

### Q1：为什么 Nanite 硬件路径常用 vertex pulling？

因为可见 Cluster 列表和 Cluster 内压缩/变长布局更适合通过索引在 shader 中主动寻址，不必为大量 Cluster 建立传统独立 Vertex Buffer / Draw Call。

### Q2：`SV_VertexID` 和 `SV_InstanceID` 后续分别做什么？

`SV_InstanceID` 选择第几个可见 Cluster；`SV_VertexID` 选择该 Cluster 内第几个索引条目。二者组合得到实际顶点。

### Q3：无 RTV 的 PS 有什么用途？

它可以通过 UAV 原子操作写 Visibility Buffer，或执行其他具有副作用的像素级工作。018 尚未加入副作用。

### Q4：为什么最大每 Cluster 画 384 个顶点？

项目遵循每 Cluster 最多 128 个三角形的上限，Triangle List 需要 `128 × 3 = 384` 个索引位置。后续仍要用真实 `IndexCount` 做安全边界控制。

### Q5：如何证明三角形真的经过光栅阶段？

RenderDoc 中看 VS Out 和 PS invocation 计数可以提供证据；要证明结果持久化，还必须看到正确目标的写入或像素历史。

## 14. 自测题

1. 写出 018 的四个 Draw 参数及其系统值影响。
2. 解释 Input Layout 为空时顶点从哪里来。
3. 找出证明 018 不写 RTV/DSV 的 PSO 字段。
4. 解释为什么 PS 返回 `void` 仍可能被调用。
5. 比较 `DrawInstanced(3,1)` 与 038 `ExecuteIndirect` 的控制权差异。
6. 说出“Draw 提交”和“像素结果可观察”之间还需满足哪些条件。

## 15. 延伸资料

- [阶段 3：最小 DX12 运行时](stage_03_minimal_dx12_runtime.md)
- [阶段 6：ClusterPageData 与 vertex pulling](stage_06_cluster_page_data_rendering.md)
- [阶段 7：VisBuffer64 与多 Cluster](stage_07_visbuffer64_and_multi_cluster.md)
- [Epic：Nanite Technical Details](https://dev.epicgames.com/documentation/en-us/unreal-engine/nanite-technical-details)
- [Brian Karis：Nanite—A Deep Dive（SIGGRAPH 2021 PDF）](https://advances.realtimerendering.com/s2021/Karis_Nanite_SIGGRAPH_Advances_2021_final.pdf)

下一阶段把 VS 中的三个常量点替换为 `ClusterPageData` 的真实索引和位置。

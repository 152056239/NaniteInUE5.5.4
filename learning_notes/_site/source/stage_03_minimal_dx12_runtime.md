# 阶段 3 - 011-015 | Nanite 最小 DX12 运行时

状态：已完成代码证据与专业讲解；RenderDoc 实帧验证待完成。

## 本阶段结论卡

这一阶段完成的是 **Nanite 教学工程的运行容器和 Pass 契约**，不是 Nanite 算法本身，也不是已经能输出正确 Nanite 图像的成品渲染器。

读完后应能准确回答四件事：

1. `App::Init` 如何建立 DX12 设备、交换链、命令系统、同步对象和描述符堆；
2. `HierarchyBuffer`、`ClusterPageData`、`VisBuffer64`、`VisualizeBuffer` 分别承担什么职责；
3. Root Signature、Descriptor、PSO、Resource Barrier、Fence 各自解决什么问题；
4. 011-015 到底已经做了什么，哪些执行入口仍是占位或被注释。

一句话心智模型：

```text
离线数据 + DX12 资源
        ↓
Pass 的绑定契约与可执行管线
        ↓
每帧记录 ClusterSelection → HWRasterize → Visualization → SwapChain
        ↓
提交命令、等待 GPU、Present
```

## 1. 为什么 Nanite 需要一套运行时框架

Nanite 不是“调用一个 shader 就结束”的功能。即使只保留本项目的教学子集，也至少存在四类工作：

```text
Hierarchy 读取与候选选择
    → Cluster 几何读取与硬件光栅
        → VisBuffer 解码和可视化
            → 交换链显示
```

每个箭头都隐含资源状态、描述符绑定、前后写读依赖和 GPU 同步。没有这一层，后续阶段的算法即使 HLSL 写对，也没有可靠的执行环境。

完整 UE 5.5.4 会用渲染图、引擎资源抽象、平台后端和更复杂的调度管理这些工作；本项目则直接使用 D3D12 API，把关键契约暴露出来，适合学习底层机制。两者的抽象层次不同，不能把本项目的函数组织当成 UE 源码的一比一复刻。

## 2. 011-015 的演化路径

| 目录 | 新增能力 | 专业判断 |
|---|---|---|
| `011初始化VisualizeBuffer和ClusterPageData` | 上传 ClusterPageData，创建可视化纹理 | 建立“几何正文”和“调试输出”资源 |
| `012加入SwapChainPass` | 把 `VisualizeBuffer` 采样到 back buffer | 建立最终显示通路 |
| `013初始化HardwareRasterizationPass` | 创建 HWRaster Root Signature / PSO | 只建立图形管线契约，尚未证明几何正确 |
| `014InitVisBuffer64` | 创建 `R32G32_UINT` 可见性纹理 | 为 64 位像素竞争值预留中间目标 |
| `015搭建完毕虚幻流Nanite最小系系统` | 串起四个 Pass 的 Init / Execute 入口 | 是“系统骨架完整”，不是“算法功能完整” |

这里最重要的阅读习惯是：**目录名是作者的演化意图，真实能力必须由执行代码确认。**

## 3. `App::Init` 的四层职责

### 3.1 设备与交换链

`015.../App.cpp:33-63` 枚举硬件适配器并要求 `D3D_FEATURE_LEVEL_12_1`；软件适配器会被跳过。随后创建 Direct Command Queue。

`015.../App.cpp:71-85` 创建三缓冲交换链：

```text
BufferCount = 3
Format      = R8G8B8A8_UNORM
SampleCount = 1
SwapEffect  = FLIP_DISCARD
```

`015.../App.cpp:90-145` 又为三个 back buffer 分别创建 `D24_UNORM_S8_UINT` 深度资源和 RTV / DSV 描述符。

注意：这些 DSV 属于交换链显示路径。后期 `HWRasterize` 的 Nanite 可见性竞争并没有绑定这个 DSV；它在 `VisBuffer64` 中自行做原子深度竞争。两套“深度”概念不能混为一谈。

### 3.2 命令记录与同步

`015.../App.cpp:150-155` 创建：

- `ID3D12CommandAllocator`：管理命令记录所需内存；
- `ID3D12GraphicsCommandList`：记录 Barrier、Dispatch、Draw 等 GPU 命令；
- `ID3D12Fence` 与事件：判断 GPU 是否已经执行到某个提交点。

三者的职责要严格区分：

```text
CommandList 记录“要做什么”
CommandQueue 决定“提交到哪条 GPU 队列”
Fence 回答“GPU 做到哪里了”
```

Resource Barrier 不是 Fence。Barrier 解决同一队列内资源访问与状态转换的顺序；Fence 解决 CPU/GPU 或队列之间的完成时序。

本项目许多 Pass 的 `Execute...` 最后会调用 `SubmitCommandList()` 并等待，这让教学调试简单，却会增加 CPU/GPU 同步和命令提交开销。完整引擎一般会尽量批处理和异步调度，不能把“一 Pass 一提交”理解成高性能设计目标。

### 3.3 全局资源堆和常量缓冲

`015.../App.cpp:156-167` 创建 10,000 个槽位的 shader-visible `CBV_SRV_UAV` 描述符堆，并创建 4 MiB 的 CPU/GPU 可见全局常量缓冲。

这里要建立两个概念：

- **Descriptor Heap** 保存“资源视图”的数组；shader 通过 Root Signature 指定的表访问这些槽位；
- **Constant Buffer** 保存每帧或每视图参数，如 Model / View / Projection，以及后期加入的相机位置和 LOD 参数。

4 MiB 和 10,000 个槽位是教学工程的固定容量选择，不是 Nanite 的格式常量。工程当前也缺少完整的容量预算和越界保护，扩展场景前必须补上资源尺寸校验。

### 3.4 Nanite 中间资源与 Pass 初始化

`015.../App.cpp:168-180` 创建五项核心资源并初始化四个 Pass：

```text
HierarchyBuffer
ClusterPageData
VisualizeBuffer
VisBuffer64
ClusterSelectionArgs1

ClusterSelection
HWRasterize
Visualization
SwapChain
```

初始化阶段最后在 `App.cpp:181` 提交命令，目的是让前面记录的上传和状态转换真正进入 GPU 队列。

更完整的调用树、Root Signature 与 PSO 汇总见 [DX12_NANITE_FRAMEWORK.md](DX12_NANITE_FRAMEWORK.md#appinit-全局调用理解流程)。

## 4. 四类核心资源的职责

| 资源 | 015 中的形式 | 生产者 | 消费者 | 语义 |
|---|---|---|---|---|
| `HierarchyBuffer` | 4 MiB Buffer，加载 `mitsuba.bvh` | 离线导出 | ClusterSelection | 层级元数据、子引用、Bounds、误差信息 |
| `ClusterPageData` | 4 MiB Buffer，加载 `mitsuba.nanitemesh` | 离线导出 | HWRasterize / Cull | 页表和 Cluster 几何正文 |
| `VisBuffer64` | `R32G32_UINT` UAV Texture | RasterClear / Rasterize | Visualization | 每像素深度与几何标识的竞争结果 |
| `VisualizeBuffer` | `R32G32B32A32_FLOAT` UAV Texture | Visualization | SwapChain | 把内部 ID 转成可显示颜色 |
| `ClusterSelectionArgs1` | 4 MiB Buffer | ClusterSelection | 后期 HWRasterize | 候选、计数或间接绘制参数的演化载体 |

### 4.1 Hierarchy 与 PageData 为什么分开

Hierarchy 是“选择索引”，ClusterPageData 是“几何正文”：

```text
Hierarchy leaf
    └─ ChildStartReference → pageIndex + clusterOffset
                                  ↓
                            ClusterPageData
                                  ├─ header
                                  ├─ positions
                                  └─ indices
```

这也解释了为什么完整 Nanite 能让小型层级元数据常驻，而按需管理更大的几何页。当前项目把两个文件一次性放入固定 4 MiB Buffer，**没有实现运行时流送、驻留反馈、页安装或驱逐**。

### 4.2 两张纹理为什么分开

`VisBuffer64` 是算法数据，不适合直接当颜色展示；`VisualizeBuffer` 是调试显示结果：

```text
VisBuffer64: [depth bits | compact geometry ID]
                 ↓ decode/colorize
VisualizeBuffer: float4 debug color
                 ↓ sample
SwapChain back buffer
```

这种分离符合 Visibility Buffer 的基本思想：先确定每像素可见几何，再在后续阶段解释它。完整 Nanite 还会基于可见性结果进行材质求值并接入延迟渲染；本项目只做调试颜色，不等于完整材质管线。

## 5. 一个需要立即记录的尺寸问题

`015.../Nanite.cpp:25-53` 创建的 `VisualizeBuffer` 是 `1399 × 479`；`Nanite.cpp:55-83` 创建的 `VisBuffer64` 是 `1400 × 480`。

这不是概念设计，而是当前代码的尺寸不一致。后续 shader 和 viewport 大量硬编码 `1400 × 480`，因此边界线程可能访问超出 `VisualizeBuffer` 有效范围的位置。

专业修复方向应是：

1. 统一从窗口尺寸创建两张纹理；
2. 把尺寸写入常量缓冲或通过 `GetDimensions` 获取；
3. 每个 compute shader 做 `DispatchThreadID < dimensions` 边界判断；
4. resize 时重建资源和描述符。

在修复前，文档只能说“框架建立了两张中间纹理”，不能说它们的全屏访问已经可靠。

## 6. Root Signature、Descriptor 与 PSO 的专业区分

### 6.1 Root Signature 是绑定契约

它规定 shader 能看到哪些根参数：

```text
b0                 → GlobalConstants
descriptor table   → t0/t1... 与 u0/u1...
```

Root Signature 不保存具体业务数据，只规定数据如何绑定。

### 6.2 Descriptor 是具体资源视图

同一个 `ID3D12Resource` 可以用不同视图解释，例如 SRV 只读、UAV 可随机写。描述符的类型、格式、寄存器和实际 shader 声明必须一致。

本阶段历史代码存在值得警惕的契约问题：例如 `ClusterSelection.hlsl` 将 Hierarchy 声明为 `ByteAddressBuffer`（SRV），而 C++ 初始化处使用了创建 UAV 的辅助函数。学习时应把这识别为历史实现的绑定不严谨，不能照抄成最佳实践。最终工程的 Pass 绑定汇总见 [DX12_NANITE_FRAMEWORK.md](DX12_NANITE_FRAMEWORK.md#pass-契约映射)。

### 6.3 PSO 是可执行管线配置

Compute PSO 至少绑定 CS 和 Root Signature；Graphics PSO 还包括 VS/PS、拓扑类型、光栅状态、深度状态、RTV/DSV 格式等。

因此：

```text
Root Signature 正确 ≠ PSO 正确
PSO 创建成功 ≠ 资源绑定正确
Draw/Dispatch 被记录 ≠ shader 输出正确
```

必须继续用 Debug Layer、PIX/RenderDoc 和资源内容验证。

## 7. `RenderOneFrame` 的真实执行顺序

`015.../App.cpp:183-195` 表面上串起了完整顺序：

```text
ExecuteClusterSelectionPass
    → ExecuteHWRasterizePass
        → ExecuteVisualizationPass
            → BeginRenderToSwapChain
                → ExecuteSwapChainPass
            → EndRenderToSwapChain
```

但代码核对后必须加三条限定：

1. `ClusterSelection` 确实执行 `Dispatch(1,1,1)`，主要用于调试层级数据；
2. 015 的 `HardwareRasterization.cpp` 中 `ExecuteIndirect` 仍被注释；
3. 015 的 `Visualization.cpp:101` 中 `Dispatch(175,60,1)` 仍被注释。

因此 015 的正确结论是：**资源、Pass、状态转换和调用顺序已经搭好，但光栅与可视化算法尚未形成有效输出闭环。**

交换链 Pass 的 `DrawInstanced(3,1)` 会画全屏三角形并采样 `VisualizeBuffer`；如果上游没有有效写入，它只能显示未定义、旧值或清空值，不能证明 Nanite 几何已经被渲染。

## 8. 与 038 最终工程的对应关系

到 038，框架中的同一槽位被补成了更完整的教学流水线：

| 015 骨架 | 038 最终职责 |
|---|---|
| ClusterSelection | `NodeAndClusterCull` 多 Pass 层级遍历 |
| 预留候选/参数 Buffer | `VisibleClustersSWHW` 与 `DrawArgs` |
| HWRasterize 占位 | `ExecuteIndirect` + Cluster vertex pulling |
| VisBuffer64 | RasterClear 后以 64 位 `InterlockedMin` 竞争 |
| Visualization 占位 | 解码几何 ID 为调试颜色 |
| SwapChain | 采样可视化纹理并 Present |

038 仍然是教学子集：没有软件光栅路径、两遍 HZB 遮挡剔除、实例系统、材质求值、运行时几何流送等完整 UE 能力。范围边界见 [CONTENT_SCOPE.md](CONTENT_SCOPE.md)。

## 9. RenderDoc / PIX 验证任务

仓库当前没有可复核的 `.rdc` 抓帧，因此以下属于待执行验证，不写成既成事实。

### 9.1 初始化验证

1. 开启 D3D12 Debug Layer，确认 Root Signature、描述符和 Barrier 无错误；
2. 检查交换链为 3 buffers、`R8G8B8A8_UNORM`；
3. 检查 `HierarchyBuffer` 与 `ClusterPageData` 的实际上传字节数没有超过 4 MiB；
4. 检查 `VisBuffer64` 为 `1400 × 480, R32G32_UINT`；
5. 检查 `VisualizeBuffer` 的 `1399 × 479`，记录它与 dispatch 范围的不一致。

### 9.2 015 历史帧验证

在 Event Browser 中寻找：

```text
ClusterSelection
HWRasterize
Visualization
SwapChain
```

然后分别确认：

- `ClusterSelection` 有一个 `Dispatch(1,1,1)`；
- HWRasterize 事件内没有生效的 Draw / ExecuteIndirect；
- Visualization 事件内没有生效的 Dispatch；
- SwapChain 有 `DrawInstanced(3,1)`；
- 不能仅凭最后一项就判断 Nanite 渲染成功。

### 9.3 038 对照验证

在最终工程中应继续确认：

- 每个 Cull pass 的输入输出 Buffer；
- HWRasterize 的间接参数内容；
- `SV_InstanceID` 对应的 `(pageIndex, clusterIndex)`；
- RasterClear → Rasterize → Visualization 之间的 Barrier；
- Present 前 back buffer 状态是否回到 `PRESENT`。

建议截图命名：

```text
stage03_01_frame_events.png
stage03_02_resource_formats.png
stage03_03_hwraster_bindings.png
stage03_04_barriers_and_present.png
```

## 10. 高频误区纠正

### 误区 1：有 `HWRasterize` 事件，就代表画出了几何

错误。Event marker 只能证明进入了代码范围，还要确认事件内存在有效 Draw / ExecuteIndirect、shader 有输出、目标资源绑定正确。

### 误区 2：Barrier 就是等待 GPU

错误。Barrier 约束资源访问顺序与状态；Fence 才用于完成通知与跨处理器同步。

### 误区 3：创建 DSV 就代表 Nanite 使用硬件深度测试

错误。后期 HWRasterize PSO 的 `DepthEnable` 为 `FALSE`，Nanite 教学路径通过 `VisBuffer64` 原子值自行竞争。

### 误区 4：固定 4 MiB Buffer 是 Nanite 页大小

错误。它只是本项目的资源容量。完整 Nanite 的运行时页、根页、流送页及编码都更复杂。

### 误区 5：011-015 已经是完整 Nanite

错误。它只是把后续算法所需的运行时插槽建立起来。

## 11. 面试表达

### 10 秒版

```text
011-015 搭建了一个原生 DX12 的 Nanite 教学运行容器：加载 Hierarchy 和 ClusterPageData，建立 VisBuffer、可视化、交换链以及各 Pass 的绑定与同步契约；此时上游光栅和可视化调用仍有占位，不能称为完整 Nanite 输出。
```

### 1 分钟版

```text
这个阶段的重点不是 LOD 算法，而是 DX12 执行基础。App::Init 创建 FL12_1 设备、三缓冲交换链、命令列表、Fence、全局描述符堆和常量缓冲，然后上传 Hierarchy 与 ClusterPageData，并创建 VisBuffer64 和 VisualizeBuffer。每帧的逻辑顺序已经是选择、光栅、可视化、交换链，但 015 中 ExecuteIndirect 和 Visualization Dispatch 仍被注释，所以它证明的是资源与 Pass 契约已经搭好，而不是 Nanite 算法已经完整工作。后续 038 才把这些插槽补成多 Pass Cull、GPU 间接绘制和原子可见性竞争。
```

### 3 分钟展开结构

1. 先解释设备、队列、命令列表、Fence 的职责边界；
2. 再解释 Hierarchy 是选择索引、PageData 是几何正文；
3. 说明 VisBuffer64 与 VisualizeBuffer 的数据/显示分离；
4. 解释 Root Signature、Descriptor、PSO、Barrier 的不同；
5. 主动指出 015 未执行光栅/可视化、纹理尺寸不一致等证据；
6. 最后说明 038 的补全，以及与完整 UE Nanite 的功能边界。

## 12. 常见追问与参考回答

### Q1：为什么 Nanite 要多个 Pass？

因为层级选择、Cluster 筛选、光栅可见性、可视化/材质求值的数据结构和执行模型不同。拆成 Pass 后可以让上游 GPU 输出直接驱动下游，并在阶段边界建立明确的资源读写契约。

### Q2：`VisBuffer64` 与 `VisualizeBuffer` 有什么区别？

前者是每像素可见性数据，后者是把内部 ID 解码成颜色后的调试图。一个服务算法，一个服务人类观察。

### Q3：Root Signature 和 PSO 哪个决定绑定？

Root Signature 定义 shader 可见的绑定接口；PSO 引用 Root Signature 并固定 shader 与图形/计算状态。实际资源则通过根参数和描述符表在录制命令时绑定。

### Q4：为什么每个 Pass 内提交不理想？

频繁提交和等待会降低 CPU/GPU 并行度并增加同步成本。教学工程这样做有利于定位阶段结果；生产渲染器会合并命令、减少阻塞并由调度系统管理依赖。

### Q5：015 最有价值的成果是什么？

不是图像，而是稳定的“资源—绑定—执行顺序”骨架。后续功能可以逐项替换占位逻辑，而不必反复重建底层框架。

## 13. 自测题

1. 画出 `HierarchyBuffer → Cull → ClusterPageData → HWRasterize → VisBuffer64 → VisualizeBuffer → SwapChain` 的数据流。
2. 解释为什么 `ResourceBarrier` 不能代替 `Fence`。
3. 从 015 代码中找出两个未真正执行的核心调用。
4. 说明固定 4 MiB Buffer 在大模型上可能产生什么风险。
5. 说明 `1399 × 479` 与 `1400 × 480` 不一致可能造成什么后果。
6. 用一句话区分 Root Signature、Descriptor 和 PSO。

## 14. 延伸资料

- [阶段 2：叶子节点与分页数据](stage_02_leaf_nodes_and_paged_data.md)
- [阶段 4：按层遍历与 MipLevel](stage_04_layer_traversal_and_miplevel.md)
- [DX12 Nanite 框架总览](DX12_NANITE_FRAMEWORK.md)
- [Epic：Nanite Virtualized Geometry](https://dev.epicgames.com/documentation/en-us/unreal-engine/nanite-virtualized-geometry-in-unreal-engine)
- [Epic：Nanite Technical Details](https://dev.epicgames.com/documentation/en-us/unreal-engine/nanite-technical-details)
- [Brian Karis：Nanite—A Deep Dive（SIGGRAPH 2021 PDF）](https://advances.realtimerendering.com/s2021/Karis_Nanite_SIGGRAPH_Advances_2021_final.pdf)

下一阶段开始研究：Hierarchy 如何从“可读取的数据”变成“可推进的工作队列”。

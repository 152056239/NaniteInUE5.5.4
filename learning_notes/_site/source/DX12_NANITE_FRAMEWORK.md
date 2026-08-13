# DX12 / Nanite Framework Flow

这个文档用于补齐 DX12 基础认知：DX12 不是 Nanite 算法的一部分，而是 Nanite 运行时把数据、shader、pass 和 GPU 硬件串起来的执行底座。

阅读目标不是背 API，而是建立三层映射：

```text
Nanite 数据流
   -> DX12 资源 / descriptor / pipeline / command
   -> GPU 硬件上的实际执行
```

后续看任何代码或 RenderDoc 抓帧时，都按这个顺序问：

```text
这个 pass 要解决什么 Nanite 问题？
它读哪些 GPU resource，写哪些 GPU resource？
这些 resource 以 SRV / UAV / RTV / DSV / CBV 的哪种 view 绑定？
它是 compute dispatch、graphics draw，还是 indirect draw？
它和前后 pass 之间靠哪些 barrier / fence / present 边界衔接？
```

## 总体判断

从引擎架构角度看，DX12 的价值不是“帮你画三角形”，而是把 GPU 工作显式化：

```text
CPU 负责组织数据、录制命令、声明资源状态和绑定关系。
GPU 负责按命令流异步执行 compute / graphics 工作。
Nanite 负责定义哪些几何数据该被选择、剔除、光栅化，并写入 Visibility Buffer。
```

所以学习时不要把 DX12 和 Nanite 混成一件事：

- DX12 解决“如何让 GPU 正确执行这些工作”。
- Nanite 解决“应该选择哪些几何、如何控制细节、如何输出可见性”。
- GPU 硬件解决“这些命令最终如何在线程组、SIMD、缓存、光栅单元和内存系统里跑起来”。

## 类比模型

类比只用于建立直觉，不能替代真实概念。

| DX12 / GPU 概念 | 类比 | 真实含义 | 在 Nanite 流程中的位置 |
|---|---|---|---|
| Adapter / Device | 工厂和机器型号 | 选择物理 GPU，创建设备对象，查询能力 | 决定能用哪些 D3D12 功能、shader model、资源格式 |
| Resource | 仓库里的货物 | GPU buffer / texture 的真实内存对象 | `HierarchyBuffer`、`ClusterPageData`、`VisBuffer64`、`VisibleClustersSWHW` |
| Descriptor | 货物地址标签 | 资源视图，告诉 shader 以什么方式访问 resource | SRV 读 hierarchy / cluster 数据，UAV 写 work queue / VisBuffer |
| Descriptor Heap | 标签货架 | 一批 CPU/GPU 可见 descriptor 的连续存储 | 全局 CBV/SRV/UAV heap 承载每个 pass 的资源表 |
| Root Signature | 插座布局 | 定义 shader 可见的 root 参数、descriptor table、CBV/SRV/UAV 入口 | 每个 pass 声明自己需要哪些常量和资源 |
| Pipeline State Object | 机器调试参数 | 固化 shader、raster state、blend/depth state、输入布局等 | Compute PSO 跑 culling，Graphics PSO 跑 HWRasterize / SwapChain |
| Command List | 工作单 | CPU 录制 GPU 命令，录制时不会立即执行 | `SetPipelineState`、`Dispatch`、`ExecuteIndirect`、`ResourceBarrier` |
| Command Queue | 生产线 | GPU 消费已经关闭的 command list | 把一串 Nanite pass 提交给 GPU |
| Resource Barrier | 交通灯和交接单 | 声明资源使用状态变化，并处理必要的 GPU 访问顺序和可见性 | UAV 写完后转回可读，SwapChain back buffer 在 render/present 间转换 |
| Fence | 完工回执 | CPU 等 GPU 完成某个提交点 | 学习工程里常用于每个 pass 后等待，方便调试 |
| Swap Chain | 展示窗口 | 把最终 back buffer 交给窗口系统显示 | `VisualizationBuffer` 画到 back buffer 后 `Present` |

关键区别：

```text
Resource 是真实内存。
Descriptor 是访问这块内存的视图。
Root Signature 是 shader 能看到哪些入口的契约。
PSO 是这次工作使用哪套 shader 和固定功能状态。
Command List 是把这些对象串起来的命令记录。
```

## DX12 帧循环

一个 Nanite frame 可以分成初始化期和每帧执行期。

### 初始化期

```text
1. 创建 DXGI Factory，枚举 Adapter。
2. 创建 ID3D12Device。
3. 创建 CommandQueue / CommandAllocator / GraphicsCommandList。
4. 创建 Fence 和 FenceEvent。
5. 创建 SwapChain、RTV heap、DSV heap。
6. 创建全局 CBV/SRV/UAV descriptor heap。
7. 创建 Global Constant Buffer，写入 view / projection / model / camera / LOD 参数。
8. 创建 Nanite runtime resources：
   HierarchyBuffer
   ClusterPageData
   QueueState
   WorkArgs
   MainAndPostNodeAndClusterBatches
   VisibleClustersSWHW
   VisBuffer64
   VisualizeBuffer
9. 初始化每个 pass：
   编译 shader
   创建 root signature
   创建 PSO
   创建 descriptor views
   必要时创建 command signature
10. 提交初始化命令，等待资源上传完成。
```

架构意义：

```text
初始化期不是 Nanite 算法选择本身。
它是在给运行时 pass 准备 GPU 可访问的数据、访问视图和执行状态。
```

### `App::Init` 全局调用理解流程

代码讲解以最终工程的 `App.cpp::App::Init` 为入口。不要只记住“创建 Device、创建资源、初始化 Pass”三个结论；要沿每个调用继续追到内部实现，并确认它最终为哪一个运行时 Pass 服务。

统一按下面五个问题阅读每次调用：

```text
1. 调用发生在 CPU 还是 GPU？
2. 创建或修改了哪个 DX12 对象？
3. Resource、Descriptor、Root Signature、PSO 分别在哪里建立？
4. 初始化阶段有没有向 Command List 录制 Barrier / Copy？
5. 这个结果在 RenderOneFrame 的哪个 Pass 中被消费？
```

完整调用树：

```text
App::Init(width, height)
|
+-- A. 建立 DX12 基础环境
|   +-- D3D12GetDebugInterface -> EnableDebugLayer
|   +-- CreateDXGIFactory2
|   +-- EnumAdapters1 -> GetDesc1 -> D3D12CreateDevice(能力探测)
|   +-- D3D12CreateDevice(创建正式 Device)
|   +-- QueryInterface(ID3D12Device2)
|   +-- CreateCommandQueue
|   +-- CheckFeatureSupport(D3D12_OPTIONS19)
|
+-- B. 建立窗口输出资源
|   +-- CreateSwapChain
|   +-- CreateCommittedResource x3 -> Depth Buffer
|   +-- CreateDescriptorHeap -> RTV Heap / DSV Heap
|   +-- GetBuffer x3 -> CreateRenderTargetView
|   +-- CreateDepthStencilView x3
|
+-- C. 建立命令提交和同步系统
|   +-- CreateCommandAllocator
|   +-- CreateCommandList
|   +-- CreateFence
|   +-- CreateEvent
|
+-- D. 建立全局 Shader 资源入口
|   +-- CreateDescriptorHeap(CBV_SRV_UAV, shader visible)
|   +-- CreateCPUGPUBufferObject -> Global Constant Buffer
|   +-- SetProjectionMatrix / SetViewMatrix / SetModelMatrix
|   +-- SetMisc0 / SetCameraPositionWS / SetCameraViewDirectionWS
|   +-- UpdateCPUGPUBuffer -> Map / memcpy / Unmap
|
+-- E. 建立 Nanite 运行时 Resource
|   +-- InitHierarchyBuffer
|   +-- InitNaniteMeshBuffer
|   +-- InitVisualizeBuffer
|   +-- InitVisBuffer64
|   +-- InitRasterBinMeta / InitRasterBinData
|   +-- InitQueueState
|   +-- InitMainAndPostNodeAndClusterBatches
|   +-- InitVisbleClusters
|   +-- InitBufferResource x2 -> WorkArgs ping-pong buffer
|
+-- F. 建立每个 Pass 的执行契约
|   +-- InitRasterClearPass
|   +-- InitNodeAndClusterCullPass
|   +-- InitClusterCullPass
|   +-- InitHWRasterizePass
|   +-- InitVisualizationPass
|   +-- InitSwapChainPass
|
+-- G. 提交初始化命令
    +-- SubmitCommandList
        +-- EndCommandList
        |   +-- Close
        |   +-- ExecuteCommandLists
        |   +-- Signal Fence
        +-- WaitForCommandListCompletion
        +-- Reset CommandAllocator / CommandList
```

#### A. DX12 基础对象调用链

| `App::Init` 调用 | 内部具体行为 | 得到的对象 | 为什么后面需要 |
|---|---|---|---|
| `D3D12GetDebugInterface` | 获取 Debug Controller 并启用 Debug Layer | DX12 验证层 | 检查资源状态、描述符和命令错误 |
| `CreateDXGIFactory2` | 创建 DXGI 对象工厂 | `IDXGIFactory4` | 枚举 GPU、创建 SwapChain |
| `EnumAdapters1` | 遍历 Adapter，跳过 Software Adapter | `IDXGIAdapter1` | 选择真实硬件 GPU |
| 第一次 `D3D12CreateDevice` | `ppDevice=nullptr`，只探测 Feature Level 12.1 | 能力判断结果 | 筛掉不支持的 Adapter |
| 第二次 `D3D12CreateDevice` | 真正创建 D3D12 Device | `ID3D12Device` | 后续所有 DX12 对象的工厂 |
| `CreateCommandQueue` | 零初始化描述等价于创建 DIRECT Queue | `ID3D12CommandQueue` | 同时承载 Compute、Graphics、Copy 命令 |
| `CheckFeatureSupport` | 查询 Options19 并保存结果 | 能力结构体 | 当前代码保存但尚未继续使用 |

这里仍然只有 CPU 在创建和查询对象，没有任何 Shader 开始执行。

#### B. SwapChain、RTV 和 DSV 调用链

```text
CreateSwapChain
   -> 3 个 R8G8B8A8_UNORM Back Buffer
   -> Flip Discard
   -> 最终由 Present 交给窗口系统

CreateCommittedResource x3
   -> D24_UNORM_S8_UINT Depth Texture
   -> 初始状态 DEPTH_READ

CreateDescriptorHeap(RTV / DSV)
   -> GetBuffer + CreateRenderTargetView
   -> CreateDepthStencilView
```

Resource 是 Back Buffer / Depth Texture 的真实显存；RTV 和 DSV 是输出合并阶段访问这些资源的 CPU Descriptor。SwapChain 的三个 Back Buffer 由 DXGI 创建，应用只取得引用并为它们建立 RTV。

每帧由 `D3D12SwapChain::BeginRenderToSwapChain` 完成：

```text
Back Buffer: PRESENT -> RENDER_TARGET
Depth Buffer: DEPTH_READ -> DEPTH_WRITE
OMSetRenderTargets
设置 Viewport / Scissor
清理 Color / Depth
```

`EndRenderToSwapChain` 再把状态转回 `PRESENT` 和 `DEPTH_READ`。

#### C. Command List 和 Fence 调用链

`CreateCommandList` 返回时 Command List 已经处于打开状态。因此 `App::Init` 后半段的数据上传和全屏三角形拷贝会先记录进这条命令流，而不是立刻执行。

```text
CommandAllocator = 命令记录的底层内存
CommandList      = CPU 录制 Barrier / Copy / Dispatch / Draw 的工作单
CommandQueue     = GPU 消费已关闭 Command List 的执行队列
Fence            = CPU 判断 GPU 是否完成某次提交的时间点
```

`SubmitCommandList` 的内部顺序必须整体理解：

```text
mFenceValue++
-> CommandList.Close
-> CommandQueue.ExecuteCommandLists
-> CommandQueue.Signal(Fence, FenceValue)
-> CPU WaitForCommandListCompletion
-> 释放已经用完的临时 Upload Buffer
-> CommandAllocator.Reset
-> CommandList.Reset
-> SetDescriptorHeaps(GlobalResourceHeap)
```

这套实现每次提交都会等待 GPU，适合教学和逐 Pass 调试；生产引擎一般会批量录制和异步推进，减少 CPU/GPU 串行等待。

#### D. GlobalConstants 内部调用链

```text
CreateCPUGPUBufferObject(_4MB)
   -> CreateCommittedResource
   -> HeapType = UPLOAD
   -> InitialState = GENERIC_READ
   -> CPU 可 Map，GPU 可作为 Root CBV 读取
```

各 Setter 不是独立 GPU 操作，只是在 CPU 端填写 `GlobalConstants`：

| Setter | 写入内容 | 后续消费者 |
|---|---|---|
| `SetProjectionMatrix` | 水平 FOV、宽高比、Near/Far 对应的透视矩阵 | Cull Shader 和 HWRasterize VS |
| `SetViewMatrix` | 去掉平移后的观察旋转矩阵 | HWRasterize VS |
| `SetModelMatrix` | 模型空间到世界空间变换 | Cull Shader 和 HWRasterize VS |
| `SetMisc0` | 手动 LOD 调试参数 | 手动 LOD 路径；自动模式下不作为核心决策 |
| `SetCameraPositionWS` | `xyz=ViewOrigin`，`w=lodScale` | Hierarchy / Cluster LOD 判断 |
| `SetCameraViewDirectionWS` | `xyz=ViewForward`，`w=lodScaleHW` | 投影尺度和 HW/SW 路径判断 |

`UpdateCPUGPUBuffer` 最终只是 `Map -> memcpy -> Unmap`。因为资源位于 UPLOAD Heap，这一步不需要 Copy Command，也不需要单独提交 Command List。

#### E. Nanite Resource 函数内部链路

`InitBufferResource` 是多数 Nanite Buffer 的底层创建函数：

```text
InitBufferResource(size)
   -> CreateCommittedResource
   -> HeapType = DEFAULT
   -> Dimension = BUFFER
   -> Layout = ROW_MAJOR
   -> Flags = ALLOW_UNORDERED_ACCESS
   -> 返回 D3DResource(Resource + 当前 State)
```

DEFAULT Heap 适合 GPU 访问，但 CPU 不能直接写。带文件数据的资源继续调用：

```text
LoadFileContent
-> UploadDataToGPUBuffer
   -> 创建临时 UPLOAD Buffer
   -> Map / memcpy / Unmap
   -> 目标 Buffer: COMMON -> COPY_DEST
   -> CopyBufferRegion
   -> 目标 Buffer: COPY_DEST -> COMMON
   -> AddUploadBuffer，等 Fence 完成后释放
```

每个资源函数的具体结果：

| 初始化函数 | 资源具体形式 | 初始数据 | RenderOneFrame 消费者 |
|---|---|---|---|
| `InitHierarchyBuffer` | 4 MB DEFAULT Buffer | `mitsuba.bvh` | `NodeAndClusterCull` 的 `t0` |
| `InitNaniteMeshBuffer` | 4 MB DEFAULT Buffer | `mitsuba.nanitemesh` | `ClusterCull t1`、`HWRasterize t0` |
| `InitVisualizeBuffer` | `1399x479 R32G32B32A32_FLOAT` UAV Texture | 无 | `Visualization u0` 写，`SwapChain t0` 读 |
| `InitVisBuffer64` | `1400x480 R32G32_UINT` UAV Texture | 每帧清理 | `RasterClear u0`、`HWRasterize u0`、`Visualization t0` |
| `InitQueueState` | 8 Byte DEFAULT Buffer | 每帧清零 | Cull Pass 的计数和写偏移 |
| `InitMainAndPostNodeAndClusterBatches` | 4 MB DEFAULT Buffer | 运行时生成 | 节点队列、候选 Cluster 列表 |
| `InitVisbleClusters` | 4 MB DEFAULT Buffer | 运行时生成 | `ClusterCull u2` 写，`HWRasterize t1` 读 |
| `InitRasterBinMeta/Data` | 两个 4 MB DEFAULT Buffer | 无 | 当前最终流程没有消费者 |
| `InitBufferResource` x2 | 两个 4 MB DEFAULT Buffer | RasterClear 初始化 | 四轮 Hierarchy 遍历的输入输出乒乓 Buffer |

`WorkArgs` 不只是普通临时 Buffer。它同时跨越三个阶段：

```text
RasterClear:
   初始化 WorkArgs[0] / WorkArgs[1] 的遍历入口和空 Draw Args

NodeAndClusterCull:
   从 offset 20 读取当前层节点 offset/count
   向另一块 WorkArgs 写下一层 offset/count
   在 offset 0 写 D3D12_DRAW_ARGUMENTS

ClusterCull:
   把 offset 4 的 InstanceCount 改成通过当前 LOD 阈值的 Cluster 数

HWRasterize:
   ExecuteIndirect 从 offset 0 读取 D3D12_DRAW_ARGUMENTS
```

因此它体现了 GPU-driven 的关键闭环：前面的 Compute Shader 生成后续 Graphics Pass 的绘制参数，CPU 不需要读回可见 Cluster 数量。

#### F. Pass 初始化函数内部链路

所有 `InitXxxPass` 都遵循同一个模板：

```text
CreateShaderFromFileSM6
   -> 初始化 DXC Utils / Compiler / IncludeHandler
   -> 加载 HLSL
   -> 指定 Entry 和 Shader Model
   -> 编译为 Shader Bytecode

构造 D3D12_ROOT_SIGNATURE_DESC
   -> Root CBV
   -> Descriptor Ranges
   -> Descriptor Table
   -> 必要时 Static Sampler
   -> CreateRootSignature

构造 Compute / Graphics PSO Desc
   -> 绑定 Root Signature 和 Shader Bytecode
   -> Graphics Pass 再补 Raster / Depth / Blend / RT Format
   -> CreateComputePipelineState 或 CreateGraphicsPipelineState

AllocResourceBlock
   -> 从全局 Shader-visible Heap 分配 32 个 Descriptor 的区域
   -> 创建 SRV / UAV
```

各 Pass 的具体初始化契约：

| 初始化函数 | Shader / PSO | Root 资源契约 | 初始化结果如何被执行 |
|---|---|---|---|
| `InitRasterClearPass` | `RasterClear.hlsl MainCS cs_6_0`，Compute PSO | `b0`；`u0=VisBuffer64`、`u1=QueueState`、`u2/u3=WorkArgs` | `ExecuteRasterClearPass -> Dispatch(175,60,1)` |
| `InitNodeAndClusterCullPass` | `NodeAndClusterCull.hlsl MainCS cs_6_0`，Compute PSO | `b0`；`t0=Hierarchy`、`t1=CurrentArgs`、`u0=NextArgs`、`u1=QueueState`、`u2=Batches` | 每层执行前动态改写 Current/Next WorkArgs Descriptor |
| `InitClusterCullPass` | `ClusterCull.hlsl MainCS cs_6_0`，Compute PSO | `b0`；`t0=Batches`、`t1=ClusterPageData`、`u0=WorkArgs`、`u1=QueueState`、`u2=VisibleClusters` | `ExecuteClusterCullPass -> Dispatch(1,1,1)` |
| `InitHWRasterizePass` | `MainVS/MainPS vs_6_6/ps_6_6`，Graphics PSO | `b0`；声明 `t0-t6`，当前只使用 `t0=ClusterPageData`、`t1=VisibleClusters`；`u0=VisBuffer64` | 创建 DRAW Command Signature；运行时 `ExecuteIndirect` |
| `InitVisualizationPass` | `Visualization.hlsl MainCS cs_6_0`，Compute PSO | Root Signature 声明 `b0`、`t0-t2`、`u0`；Shader 当前只使用 `t0=VisBuffer64`、`u0=VisualizeBuffer` | `Dispatch(175,60,1)` 生成调试颜色 |
| `InitSwapChainPass` | `SwapChainPresent.hlsl MainVS/MainPS`，Graphics PSO | `t0=VisualizeBuffer`、`s0=LinearClamp` | `DrawInstanced(3,1,0,0)` 输出到 Back Buffer |

`InitHWRasterizePass` 的第四个形参名仍叫 `inMainAndPostNodeAndClusterBatches`，但 `App::Init` 实际传入的是 `sVisibleClustersSWHW`，HLSL 的 `t1` 也声明为 `VisibleClustersSWHW`。这里应按真实数据流理解，形参名只是历史重构后没有同步更新。

`InitHWRasterizePass` 额外创建 `D3D12CommandSignature`：

```text
ArgumentType = DRAW
ByteStride   = 16 Byte
对应结构     = D3D12_DRAW_ARGUMENTS
```

`InitSwapChainPass` 额外调用内部 `CreateBufferObject`：

```text
创建 DEFAULT Heap 全屏三角形 Vertex Buffer
-> 创建临时 UPLOAD Buffer
-> Map / memcpy
-> CopyBufferRegion 录入当前 Command List
-> 转换到 VERTEX_AND_CONSTANT_BUFFER
-> 建立 D3D12_VERTEX_BUFFER_VIEW
```

三个顶点组成覆盖屏幕的超大全屏三角形，Pixel Shader 采样 `VisualizeBuffer`，把结果写入 SwapChain RTV。

#### G. 初始化与运行时的交接

`App::Init` 最后一次 `SubmitCommandList` 真正需要 GPU 执行的主要是资源上传和顶点拷贝。Root Signature、PSO、Descriptor、Command Signature 是 CPU/驱动侧已经创建好的对象。

初始化完成后的交接关系：

| Init 阶段准备 | RenderOneFrame 使用 |
|---|---|
| Device / Queue / CommandList / Fence | 所有 Pass 的命令录制、提交和等待 |
| GlobalConstants Root CBV | Cull 和 HWRasterize 读取相机、矩阵、LOD 参数 |
| HierarchyBuffer | NodeAndClusterCull 层级遍历 |
| ClusterPageData | ClusterCull 判断和 HWRasterize 顶点拉取 |
| QueueState / WorkArgs / Batches | GPU 端节点队列、候选列表和间接参数传递 |
| VisibleClustersSWHW | ClusterCull 输出到 HWRasterize 输入 |
| VisBuffer64 | RasterClear 清理、HWRasterize 写、Visualization 读 |
| VisualizeBuffer | Visualization 写、SwapChain 读 |
| 各 Pass Root Signature / PSO / Descriptor | Execute 函数直接绑定，不再重复创建 |
| Command Signature | HWRasterize 用 GPU 生成的参数触发间接绘制 |

最终要形成一条连续因果链：

```text
App::Init 创建数据和执行契约
-> RenderOneFrame 绑定这些对象并录制命令
-> Command Queue 让 GPU 执行
-> 前一个 Pass 的 Resource 输出成为下一个 Pass 的输入
-> ExecuteIndirect 让 GPU 筛选结果直接驱动绘制
-> VisBuffer64 转为可视化纹理并 Present
```

代码阅读时还要区分“设计契约”和“当前实现细节”：Shader 中声明为 `ByteAddressBuffer` / `Texture2D` 的只读输入，Root Signature 对应 SRV Range；当前部分初始化代码却调用了 UAV 创建函数。严谨实现应保证 HLSL 寄存器、Root Signature Range 和实际 Descriptor 类型三者一致。固定 `1400x480`、未初始化的 descriptor block offset、未使用的 RasterBin 资源等，也属于实践工程需要单独识别的实现问题，不能当成 DX12 或 Nanite 的通用规则。

### 每帧执行期

当前实践工程的主链路可以理解为：

```text
CPU 可修改相机 / 常量
   （038 当前只有手动 Mip 标志触发上传；W/S 移动本身不会上传）
   ->
RasterClear
   清空 VisBuffer64 和工作队列
   ->
NodeAndClusterCull
   多轮分层遍历 Hierarchy，输出候选 Cluster / 工作参数
   ->
ClusterCull
   单线程按 LOD Error 阈值过滤候选；尚无完整可见性剔除或 HW/SW 分类
   ->
HWRasterize
   根据 GPU 生成的 draw args 执行硬件光栅，写 VisBuffer64
   ->
Visualization
   读取 VisBuffer64，生成可显示的调试颜色图
   ->
SwapChain
   把 VisualizationBuffer 画到 back buffer
   ->
Present
```

对应到 DX12 命令形态：

| Nanite pass | DX12 命令形态 | 主要硬件路径 | 主要输入 | 主要输出 |
|---|---|---|---|---|
| `RasterClear` | Compute `Dispatch` | Compute units | `VisBuffer64`、work args | 清空后的 `VisBuffer64` / work args |
| `NodeAndClusterCull` | Compute `Dispatch` | Compute units | `HierarchyBuffer`、queue/work args、view constants | 候选节点 / 候选 Cluster / indirect args |
| `ClusterCull` | Compute `Dispatch(1,1,1)` | Compute unit | 候选 Cluster、`ClusterPageData`、view constants | 通过 LOD 阈值的 `VisibleClustersSWHW` 地址列表 |
| `HWRasterize` | Graphics `ExecuteIndirect` | IA/VS/rasterizer/PS + UAV write | draw args、`ClusterPageData`、visible cluster buffer | `VisBuffer64` |
| `Visualization` | Compute `Dispatch` | Compute units | `VisBuffer64` | `VisualizeBuffer` |
| `SwapChain` | Graphics `DrawInstanced` | Graphics pipeline | `VisualizeBuffer` | back buffer |

注意当前实践工程为了调试清晰，多个 pass 内部会提交 command list 并等待 fence。生产引擎通常会尽量把更多 pass 录进一条或少数几条 command list，减少 CPU/GPU 同步等待；但资源状态、pass 依赖和数据流判断方式不变。

## Nanite 到 DX12 的映射

### 数据结构映射

| Nanite 概念 | DX12 载体 | Shader 访问方式 | 说明 |
|---|---|---|---|
| Hierarchy / BVH | Buffer resource | SRV / raw buffer 读取 | 用于运行时层级遍历和 LOD 决策 |
| ClusterPageData | Buffer resource | SRV / raw buffer 读取 | 存放 cluster 几何数据、索引、顶点、边界等 |
| WorkArgs | Buffer resource | UAV 写、SRV/indirect 参数读 | pass 间传递工作数量、offset、draw 参数 |
| QueueState | Buffer resource | UAV 写读 | 管理运行时队列状态 |
| VisibleClustersSWHW | Buffer resource | UAV 写，后续 SRV 读 | 038 中是单一 LOD 过滤列表，尚未真正分离 SW/HW |
| VisBuffer64 | `R32G32_UINT` Texture2D / UAV | UAV 写读 | 038 高 32 位为 `asuint(z)`，低 32 位为 Page/Cluster；不含 Triangle ID |
| VisualizeBuffer | Texture2D / UAV/SRV | UAV 写，SwapChain pass 读 | 调试显示用的颜色结果 |
| GlobalConstants | Upload buffer / CBV | Root CBV | view/projection/model/camera/LOD 参数 |

### Pass 契约映射

每个 pass 都可以拆成同一套 DX12 契约：

```text
Init pass:
   shader bytecode
   root signature
   descriptor table
   PSO
   resource views

Execute pass:
   resource barriers
   bind root signature
   bind PSO
   bind CBV / descriptor table
   Dispatch / Draw / ExecuteIndirect
   resource barriers
```

用这个模板看 Nanite pass，会比逐行追 API 更稳定。

## GPU 硬件执行流程

### CPU 侧发生了什么

CPU 不直接执行 shader。CPU 做的是：

```text
准备常量和资源
创建或更新 descriptor
把命令录进 command list
关闭 command list
提交到 command queue
必要时通过 fence 等 GPU 完成
```

`Dispatch`、`DrawInstanced`、`ExecuteIndirect` 在 CPU 侧只是命令记录。真正执行发生在 GPU 消费 command queue 之后。

### GPU 前端发生了什么

GPU command processor 从 command queue 取命令，大致做这些事：

```text
解析 command list
切换 root signature / PSO
设置 descriptor heap 和 root descriptor table
根据 Dispatch / Draw / ExecuteIndirect 生成硬件工作
把工作分发给 compute units 或 graphics pipeline
```

`ExecuteIndirect` 的关键是：draw 参数不由 CPU 逐个生成，而是来自 GPU buffer。Nanite 这种 GPU-driven 几何管线依赖这一点，因为前面 culling pass 的结果可以直接驱动后面的绘制。

### Compute pass 在硬件上怎么跑

`RasterClear`、`NodeAndClusterCull`、`ClusterCull`、`Visualization` 都属于 compute 路径。

硬件层面可以理解为：

```text
Dispatch 产生 thread groups
thread group 被调度到 compute units
线程以 wave / warp 形式在 SIMD lanes 上执行
shader 通过 descriptor 访问 SRV / UAV
读取数据经过 L1 / L2 / VRAM
UAV 写入 work queue、visible list、VisBuffer 或 visualize buffer
```

在 Nanite 中，compute pass 适合做这些事：

- 层级遍历：大量节点判断并行执行。
- Cluster 筛选：大量 cluster 的 bounds / error / visibility 判断并行执行。
- 参数生成：把可见结果写成后续 indirect draw 可消费的数据。
- 可视化转换：把可见性 buffer 转成颜色 buffer。

这是生产级算法适合采用的并行模型，不是对 038 当前 shader 并发正确性的结论。038 的 `NodeAndClusterCull` 没有使用线程 ID，`ClusterCull` 也明确是单线程循环；两者的实现限制见阶段 9 和阶段 10。

### Graphics pass 在硬件上怎么跑

`HWRasterize` 和 `SwapChain` 属于 graphics 路径，但它们的目的不同：

```text
HWRasterize:
   目标是把可见 Cluster 变成像素级可见性记录，写 VisBuffer64。

SwapChain:
   目标是把已经生成的显示图画到 back buffer，交给 Present。
```

`HWRasterize` 的硬件路径可以理解为：

```text
ExecuteIndirect 读取 GPU 生成的 draw args
   ->
Input Assembler / vertex stage 启动绘制
   ->
Vertex Shader 根据 cluster id 读取 ClusterPageData
   ->
Primitive assembly 组装三角形
   ->
Rasterizer 生成像素覆盖
   ->
Pixel Shader 计算或打包像素可见性信息
   ->
UAV 写入 VisBuffer64
```

这和传统 forward/deferred pass 的差异在于：

```text
传统渲染经常输出颜色或 GBuffer。
Nanite 几何阶段优先输出 Visibility Buffer。
Visibility Buffer 先回答“这个像素看到哪个几何元素”，后续再做 visualization 或 material resolve。
```

### 内存和同步

Nanite 的性能瓶颈经常不只是 ALU，而是数据组织和内存访问：

- `HierarchyBuffer` 需要适合层级遍历，避免无意义的大范围随机读取。
- `ClusterPageData` 要让 shader 能快速定位 cluster 的顶点和索引。
- `VisibleClustersSWHW` 和 work args 属于 pass 间通信资源，写读顺序必须明确。
- `VisBuffer64` 是全屏像素级 UAV，写入量和分辨率强相关。

同步要分两类：

| 同步类型 | 解决的问题 | 例子 |
|---|---|---|
| Resource barrier | GPU 命令之间资源使用状态和访问顺序 | UAV 写完后切回 `GENERIC_READ`，back buffer 在 `RENDER_TARGET` 和 `PRESENT` 间切换 |
| Fence | CPU 和 GPU 之间的完成点 | CPU 等待当前 command list 执行完成后 reset allocator 或释放 upload buffer |

常见错误是把 fence 当成 barrier，或者把 barrier 当成 CPU 等待。它们不是一类东西。

```text
Barrier 主要约束 GPU 命令流里的资源使用。
Fence 主要让 CPU 知道 GPU 是否已经执行到某个提交点。
```

## RenderDoc 观察方式

抓帧时不要只看最终图。按这个顺序看：

```text
1. Event Browser
   确认 pass 顺序：
   RasterClear -> NodeAndClusterCull -> ClusterCull -> HWRasterize -> Visualization -> SwapChain

2. Pipeline State
   看当前 event 是 compute 还是 graphics。
   看绑定的 shader、root signature、descriptor table、UAV/SRV。

3. Resource Inspector
   看 pass 前后的关键 resource 是否发生变化。

4. Buffer / Texture Viewer
   看 VisBuffer64、VisibleClustersSWHW、VisualizeBuffer 是否符合预期。

5. Mesh Viewer
   对 HWRasterize 这类 graphics pass，确认顶点输出和三角形组装是否合理。
```

抓帧判断的核心不是“看到一个事件名”，而是证明输入、输出和消费者关系成立：

```text
NodeAndClusterCull 写出的候选结果
   -> ClusterCull 读取并进一步筛选
   -> HWRasterize 消费 draw args / cluster 数据
   -> VisBuffer64 被写入
   -> Visualization 读取 VisBuffer64
   -> SwapChain 显示 VisualizeBuffer
```

## 常见误区

### 误区 1：Command list 录制时 shader 已经执行

不对。录制只是 CPU 写命令。shader 在 command list 被关闭、提交，并由 GPU 调度后才执行。

### 误区 2：Descriptor 就是资源

不对。resource 是真实 GPU 内存，descriptor 是访问 resource 的视图。一个 resource 可以有不同 descriptor，例如同一个 texture 可以作为 SRV 读，也可以作为 UAV 写，前提是创建时允许对应用途。

### 误区 3：Root signature 存数据

不准确。root signature 定义绑定布局。真正的数据在 resource 里，或者通过 root CBV/descriptor table 指向 resource。

### 误区 4：Barrier 是可有可无的样板代码

不对。DX12 是显式 API。资源从读到写、从写到读、从 render target 到 present，都需要正确声明状态变化。缺 barrier 可能表现为随机错误、旧数据、驱动调试层报错或 GPU hang。

### 误区 5：Fence 和 ResourceBarrier 是一回事

不对。barrier 管 GPU 内部资源使用顺序；fence 管 CPU 观察 GPU 完成进度。

### 误区 6：Compute pass 一定比 graphics pass 更高级

不对。Nanite 同时使用 compute 和 graphics，是因为两类硬件适合的任务不同。层级选择、列表生成、清屏、可视化转换适合 compute；大批量三角形覆盖和硬件光栅适合 graphics pipeline。

### 误区 7：VisBuffer64 是最终颜色

不对。VisBuffer64 是可见性结果，不是最终颜色。它先记录每个像素看到的几何身份和深度，再由后续 pass 转成可视化或材质结果。

## 内部代码定位

这一节只用于学习和调试定位，不用于面试表达。

| 主题 | 内部定位 |
|---|---|
| DX12 上下文对象 | `038实现虚幻的LOD自动切换逻辑/D3D12Context.h` |
| 命令提交和 fence 等待 | `038实现虚幻的LOD自动切换逻辑/D3D12Context.cpp` |
| 每帧 Nanite pass 顺序 | `038实现虚幻的LOD自动切换逻辑/App.cpp` |
| RasterClear compute pass | `038实现虚幻的LOD自动切换逻辑/RasterClear.cpp` |
| NodeAndClusterCull compute pass | `038实现虚幻的LOD自动切换逻辑/NodeAndClusterCull.cpp` |
| ClusterCull compute pass | `038实现虚幻的LOD自动切换逻辑/ClusterCull.cpp` |
| HWRasterize graphics pass / ExecuteIndirect | `038实现虚幻的LOD自动切换逻辑/HardwareRasterization.cpp` |
| Visualization compute pass | `038实现虚幻的LOD自动切换逻辑/Visualization.cpp` |
| SwapChain present path | `038实现虚幻的LOD自动切换逻辑/SwapChain.cpp` |

内部阅读顺序：

```text
1. D3D12Context.h
   先看 device / queue / allocator / command list / fence / descriptor heap 有哪些成员。

2. D3D12Context.cpp
   看 SubmitCommandList、WaitForCommandListCompletion、InitResourceBarrier。

3. App.cpp
   看 Init 中资源和 pass 初始化顺序，再看 RenderOneFrame 中每帧 pass 顺序。

4. RasterClear.cpp / NodeAndClusterCull.cpp / ClusterCull.cpp / HardwareRasterization.cpp
   用同一个模板看：Init pass 准备什么，Execute pass 绑定什么，Dispatch/Draw 输出什么。

5. RenderDoc
   用事件顺序和资源变化验证代码推断。
```

## 面试表达

这一节是对外表达口径，只保留可泛化的架构、数据流和工程理解。

### 10 秒版

```text
我会把 DX12 理解成 Nanite 运行时的显式执行层：CPU 录制资源绑定、barrier 和 dispatch/draw 命令，GPU 根据这些命令执行层级剔除、Cluster 筛选、硬件光栅，并把结果写入 Visibility Buffer。
```

### 1 分钟版

```text
Nanite 的运行时不是一个单独 shader，而是一串 GPU pass。DX12 在这里负责把资源、descriptor、root signature、pipeline state 和 command list 显式组织起来。CPU 负责准备并上传相机常量，录制清空、层级遍历、Cluster 筛选、光栅和后续解析命令；GPU 侧先用 compute pass 处理 Hierarchy 和 Cluster 列表，再用 graphics pass 把筛选结果光栅化到 Visibility Buffer。Resource barrier 保证 GPU 资源读写顺序，fence 让 CPU 观察提交完成。038 当前存在 W/S 修改 CPU 相机却不立即上传常量的限制，而且多个 pass 分别提交并等待，不能把它描述成生产引擎的一次提交模型。
```

### 3 分钟版

```text
我会从三层理解这条链路。第一层是 Nanite 数据流：离线阶段准备 Cluster、Hierarchy 和分页几何数据，运行时根据相机和屏幕空间误差遍历 Hierarchy，输出候选 Cluster，再经过 Cluster 级筛选，最后把可见几何写入 Visibility Buffer。第二层是 DX12 执行模型：这些数据都落在 GPU resource 中，通过 SRV、UAV、CBV 等 descriptor 绑定给 shader；每个 pass 有自己的 root signature 和 PSO；CPU 录制 command list，通过 Dispatch、Draw 或 ExecuteIndirect 触发 GPU 工作，并用 barrier 表达资源读写状态变化。第三层是 GPU 硬件：compute units 适合并行做节点遍历、Cluster 剔除和列表生成；graphics pipeline 适合让硬件 rasterizer 处理三角形覆盖；最终 Visibility Buffer 先记录像素看到的几何身份和深度，后续再进入材质解析或调试可视化。这样看，DX12 不是算法本身，而是把 Nanite 的 GPU-driven 几何管线可靠送上硬件执行的接口层。
```

## 学习使用方式

当前阶段如果遇到这些问题，就读本文对应小节：

| 问题 | 读哪节 |
|---|---|
| 不知道 command list / queue / fence 是什么 | `类比模型`、`DX12 帧循环` |
| 看不懂 descriptor heap、SRV、UAV、CBV | `类比模型`、`Nanite 到 DX12 的映射` |
| 不知道为什么 pass 前后要 barrier | `内存和同步`、`常见误区` |
| 不知道 compute 和 graphics pass 怎么分工 | `GPU 硬件执行流程` |
| 看 RenderDoc 不知道看什么 | `RenderDoc 观察方式` |
| 要把代码讲成架构语言 | `面试表达` |

不要每次学习都整篇重读。日常只把它当 DX12 / GPU 执行词典：当前讲到哪个 pass，就查对应概念。

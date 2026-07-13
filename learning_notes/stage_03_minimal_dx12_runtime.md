# 阶段 3 - 011-015 | Nanite 最小 DX12 渲染框架

状态：待讲解。

## 模块定位

```text
为后续 Nanite pass 搭建运行时 GPU 管线。
```

## 为什么需要它

Nanite 运行时不是单个 shader，而是一串资源和 pass 组成的管线。后续的层级遍历、Cluster 筛选、光栅化和可视化，都需要 DX12 资源、descriptor、root signature、pipeline state、swap chain 和中间 buffer 支撑。

## 输入

```text
DX12 设备和窗口框架
ClusterPageData
VisualizeBuffer
VisBuffer64
SwapChain
```

## 输出

```text
可以承载后续 Nanite pass 的最小运行容器
```

## 项目实现

```text
011初始化VisualizeBuffer和ClusterPageData/Nanite.cpp
012加入SwapChainPass/SwapChain.cpp
013初始化HardwareRasterizationPass/HardwareRasterization.cpp
014InitVisBuffer64/Nanite.cpp
015搭建完毕虚幻流Nanite最小系系统/App.cpp
```

## 全局理解入口

本阶段先建立最小运行容器，但代码讲解仍以最终工程的 `App::Init` 为主线。完整的函数调用树、辅助函数内部实现、资源格式、Pass Root Signature / PSO 契约，以及它们和 `RenderOneFrame` 的交接关系，统一归档在：

[DX12_NANITE_FRAMEWORK.md - `App::Init` 全局调用理解流程](DX12_NANITE_FRAMEWORK.md#appinit-全局调用理解流程)

本阶段阅读该流程时，重点不是一次记住所有后期 Cull 逻辑，而是先看懂下面四层：

```text
App::Init
   -> DX12 Device / SwapChain / Command / Fence
   -> GlobalConstants 和 Nanite Resource
   -> Root Signature / Descriptor / PSO
   -> Submit 初始化上传命令
```

## 小架构图

```text
App::Init
   |
   +-> D3D12Context
   |   +-> Device / Queue
   |   +-> Allocator / CommandList
   |   +-> Fence / DescriptorHeap
   |   +-> Global Constant Buffer
   |
   +-> Nanite Resources
   |   +-> ClusterPageData
   |   +-> VisBuffer64
   |   +-> VisualizeBuffer
   |
   +-> Pass Contracts
       +-> HardwareRasterization Root Signature / PSO
       +-> Visualization Root Signature / PSO
       +-> SwapChain Root Signature / PSO / Fullscreen Triangle

App::Init 最终 Submit
   -> 上传资源可供 GPU 读取
   -> RenderOneFrame 只需绑定并执行
```

## RenderDoc 验证

待补充：

```text
抓一帧，在 Event Browser 中确认出现 SwapChain / Visualization / Rasterize 相关事件。
在 Resource Inspector 中确认 VisualizeBuffer 和 VisBuffer64 的格式与尺寸。
```

## 1 分钟面试表达

```text
这个阶段不是 Nanite 算法本身，而是把后续算法需要的 DX12 资源和 pass 框架搭起来，包括中间可见性 buffer、可视化输出和交换链显示。它的意义是让后续的 NodeAndClusterCull、ClusterCull 和 HWRasterize 有地方运行、有资源可读写、有结果可以显示。
```

## 常见追问

1. 为什么说 011-015 不是核心算法？
2. `VisualizeBuffer` 和 `VisBuffer64` 有什么区别？
3. SwapChainPass 在运行时框架里负责什么？
4. HardwareRasterizationPass 初始化阶段准备了哪些东西？
5. 为什么 Nanite 运行时需要多个 pass？

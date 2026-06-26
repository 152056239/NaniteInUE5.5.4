# 阶段 5 - 018 | 硬件光栅化第一个三角形

状态：待讲解。

## 模块定位

```text
验证从 Cluster 数据到 GPU 绘制的最小闭环。
```

## 为什么需要它

筛选出 Cluster 只是前半段，最终还要把三角形画出来。先画一个三角形，是为了证明硬件光栅化链路、shader、pipeline state 和输出目标都能正常工作。

## 输入

```text
最小三角形数据
HardwareRasterizationPass
HWRasterize.hlsl
```

## 输出

```text
屏幕或中间目标上的第一个硬件光栅化结果
```

## 项目实现

```text
018使用硬件光栅化渲染第一个三角形/HardwareRasterization.cpp
018使用硬件光栅化渲染第一个三角形/Res/Shader/HWRasterize.hlsl
```

## 小架构图

```text
Draw call / minimal geometry
   ->
HWRasterize VS / PS
   ->
Render target / output buffer
```

## RenderDoc 验证

待补充：

```text
抓 HWRasterize draw event。
在 Mesh Viewer 或 Pipeline State 中确认 VS/PS、primitive topology 和输出目标。
```

## 1 分钟面试表达

```text
这一阶段证明项目已经具备从 GPU 数据读取几何并进入硬件光栅管线的能力。它还不是 Nanite 完整运行时，只是一个最小绘制闭环。后面的多 Cluster 渲染、ClusterPageData 读取和 ExecuteIndirect 都建立在这个硬件光栅化基础上。
```

## 常见追问

1. 为什么画一个三角形还不算 Nanite 完成？
2. 这个阶段验证了 DX12 管线中的哪些部分？
3. HWRasterize 的输入输出是什么？
4. 后续 Cluster 渲染和这个最小三角形有什么关系？
5. RenderDoc 中 Mesh Viewer 可以证明什么？

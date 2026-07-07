# 阶段 8 - 026-030 | LOD、深度与 UE 矩阵对齐

状态：待讲解。

## 模块定位

```text
把手动层级切换和真实相机空间判断接起来。
```

## 为什么需要它

Nanite 的 LOD 选择不应该只是距离开关，而是和相机、投影矩阵、屏幕空间误差相关。深度测试决定同一像素多个几何候选中谁最终可见。对齐 UE 风格的 View/Projection 流程，是为了让运行时判断更接近真实 Nanite 语境。

## 输入

```text
MipLevel / LOD 调试参数
camera
view matrix
projection matrix
depth
```

## 输出

```text
更接近真实相机空间判断的 LOD 与深度可见性结果
```

## 项目实现

```text
026手动切换当前显示的MipLevel/App.cpp
027在每一帧开始的位置重置VisBuffer64/Res/Shader/RasterClear.hlsl
028添加深度测试/Res/Shader/HWRasterize.hlsl
029改为虚幻中的投影矩阵/App.cpp
030迭代到虚幻的ViewMatrix的变换流程/App.cpp
```

## 小架构图

```text
Camera / View / Projection
   |
   v
screen-space position / error
   |
   v
LOD selection + depth test
   |
   v
VisBuffer64
```

## RenderDoc 验证

待补充：

```text
抓帧对比手动切换 MipLevel 前后的可视化结果。
查看 HWRasterize 后 VisBuffer64 的深度写入是否参与最终选择。
```

## 1 分钟面试表达

```text
Nanite 的 LOD 选择不是简单距离开关，而是和相机投影、屏幕空间误差相关。工程实现上通常会先用手动层级切换调试几何粗细，再逐步加入每帧清空 Visibility Buffer、深度测试，以及更接近引擎运行时的 View/Projection 流程。这样后续自动 LOD 判断才有正确的空间基础。
```

## 常见追问

1. 为什么屏幕空间误差比纯距离判断更合理？
2. 手动 MipLevel 调试有什么价值？
3. 每帧为什么要重置 VisBuffer64？
4. 深度测试如何影响最终可见结果？
5. 对齐 UE View/Projection 的意义是什么？

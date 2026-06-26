# 阶段 7 - 023-025 | VisBuffer64 与多 Cluster

状态：待讲解。

## 模块定位

```text
建立 Nanite 可见性缓冲，而不是直接输出颜色。
```

## 为什么需要它

Nanite 先解决“每个像素看见哪个几何单元”，再进入后续材质或可视化阶段。多个 Cluster 竞争同一个像素时，需要通过深度比较和原子操作保留最前面的记录。

## 输入

```text
多个 Cluster 的光栅化结果
depth
cluster id / visible id
```

## 输出

```text
VisBuffer64
```

它不是最终颜色 buffer，而是中间可见性结果。

## 项目实现

```text
023标记VisBuffer64/Res/Shader/HWRasterize.hlsl
024完成VisBuffer64的可视化/Res/Shader/Visualization.hlsl
025支持多个Cluster的渲染/Res/Shader/HWRasterize.hlsl
038实现虚幻的LOD自动切换逻辑/Nanite.cpp
```

## 小架构图

```text
HWRasterize
   |
   | depth + cluster id
   v
VisBuffer64
   |
   v
Visualization / Material Resolve
```

## RenderDoc 验证

待补充：

```text
在 RasterClear 后查看 VisBuffer64 初始化。
在 HWRasterize 后查看 VisBuffer64 被写入。
在 Visualization 后查看 VisualizeBuffer 变成彩色调试结果。
```

## 1 分钟面试表达

```text
VisBuffer64 是 64 位 Visibility Buffer，高 32 位可以存 depth，低 32 位可以存 Cluster 标识。它让 Nanite 先解决每个像素最终看见谁，而不是直接输出颜色。本项目中 VisualizationPass 会读取 VisBuffer64 的 Cluster ID 生成调试颜色，这正好说明 VisBuffer64 是几何可见性阶段和后续显示或材质阶段之间的中间结果。
```

## 常见追问

1. 为什么 VisBuffer64 不是最终颜色 buffer？
2. 64 位里通常可以存哪些信息？
3. 为什么多个 Cluster 竞争同一像素时需要原子操作？
4. `InterlockedMin` 在这里解决什么问题？
5. VisualizationPass 读取 VisBuffer64 后做了什么？

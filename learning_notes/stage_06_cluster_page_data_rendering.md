# 阶段 6 - 019-022 | ClusterPageData 与 Cluster 读取渲染

状态：待讲解。

## 模块定位

```text
把离线打包的 Cluster 几何数据接入运行时绘制。
```

## 为什么需要它

Nanite 的基本可绘制单元是 Cluster。运行时不能只知道层级选择结果，还必须能根据 `pageIndex + clusterIndex` 找到 Cluster 的顶点、索引、包围信息和误差信息。

## 输入

```text
ClusterPageData
packedCluster
pageIndex / clusterIndex
HWRasterize
```

## 输出

```text
从 ClusterPageData 中读取 Cluster 并完成绘制
```

## 项目实现

```text
019NaniteMesh内存格式以及导出代码/Res/Data/NaniteEncode.cpp
022调试完成对Cluster数据的读取和渲染/Res/Shader/HWRasterize.hlsl
038实现虚幻的LOD自动切换逻辑/Res/Shader/HWRasterize.hlsl
```

相关阶段：

```text
020打印出MipLevel为10的叶子节点
021输出硬件光栅化的启动参数
```

## 小架构图

```text
Visible Cluster Ref
   |
   v
pageIndex + clusterIndex
   |
   v
ClusterPageData
   |
   +-> vertices
   +-> indices
   +-> bounds / metadata
   |
   v
HWRasterize
```

## RenderDoc 验证

待补充：

```text
在 HWRasterize 中查看 ClusterPageData SRV 是否绑定。
检查 VS 中 VisibleIndex -> packedCluster -> pageIndex/clusterIndex -> vertex/index data 的读取路径。
```

## 1 分钟面试表达

```text
ClusterPageData 是运行时真正的几何正文。Hierarchy 负责选择路径，HWRasterize 则通过 pageIndex 和 clusterIndex 从 ClusterPageData 中找到顶点和索引数据完成绘制。本项目 019-022 阶段的关键是把离线导出的 NaniteMesh 内存格式和实际 GPU 绘制连接起来。
```

## 常见追问

1. Cluster 和普通 mesh draw call 有什么区别？
2. `pageIndex + clusterIndex` 为什么重要？
3. `NaniteEncode.cpp` 在这个阶段提供了什么价值？
4. HWRasterize 如何根据可见 Cluster 找到具体三角形？
5. ClusterPageData 中除了顶点索引还可能包含什么？

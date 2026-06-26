# 阶段 2 - 009-010 | 叶子节点与分页数据加载

状态：待讲解。

## 模块定位

```text
把层级树和实际可绘制数据连接起来。
```

## 为什么需要它

`Hierarchy / BVH` 本身不是几何正文，它更像目录。叶子节点或停止展开的节点需要能指向真实的 Cluster 数据，而这些数据通常存放在 Page 或 `ClusterPageData` 中。

## 输入

```text
Hierarchy / BVH 节点
Page / ClusterPageData
```

## 输出

```text
节点到实际 Cluster 几何数据的引用关系
```

## 项目实现

```text
009打印出BVH叶子节点的信息/Nanite.cpp
010打印出加载完内存分页数据的BVH叶子节点/Nanite.cpp
```

后续对照：

```text
038实现虚幻的LOD自动切换逻辑/Nanite.cpp
```

## 小架构图

```text
Hierarchy Node
   |
   | pageIndex / clusterIndex / range
   v
ClusterPageData
   |
   v
vertex / index / bounds / error data
```

## RenderDoc 验证

待补充：

```text
抓初始化后一帧，看 HierarchyBuffer 和 ClusterPageData 是否作为 GPU 资源存在。
在 Pipeline State 中确认后续 pass 能绑定这些资源。
```

## 1 分钟面试表达

```text
Hierarchy 负责决定访问路径，ClusterPageData 负责存放真正的 Cluster 几何数据。运行时先查层级，再根据节点里记录的 pageIndex、clusterIndex 或相关引用找到实际要画的 Cluster。本项目 009-010 阶段的价值就是把“层级树”与“分页几何数据”接起来，避免误以为 BVH 节点里直接存了所有顶点和索引。
```

## 常见追问

1. 叶子节点一定等于最终绘制 Cluster 吗？
2. 为什么 BVH 节点不直接存完整顶点和索引？
3. `pageIndex + clusterIndex` 解决了什么问题？
4. Page 或 ClusterPageData 和 streaming 有什么关系？
5. 这一阶段如何为 HWRasterize 铺路？

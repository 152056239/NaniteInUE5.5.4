# 阶段 1 - 006-008 | BVH / Hierarchy 基础

状态：待讲解。

## 模块定位

```text
为运行时“从粗到细选择 Cluster”建立层级结构基础。
```

## 为什么需要它

高模被切成大量 Cluster 后，运行时不能每帧暴力遍历所有 Cluster。`Hierarchy / BVH` 的作用是先在粗层级判断一大片几何是否需要继续展开，再决定是否进入更细节点。

## 输入

```text
离线生成的 NaniteMesh / BVH / Hierarchy 数据
```

## 输出

```text
可被运行时遍历的层级结构理解
```

本阶段更偏 CPU 侧观察和可视化，不是最终 GPU pass。

## 项目实现

```text
006
007单线程遍历BVH的所有节点/Nanite.cpp
008通过数据画出NaniteMesh的BVH树/Nanite.cpp
```

后续对照：

```text
038实现虚幻的LOD自动切换逻辑/Res/Shader/NodeAndClusterCull.hlsl
```

## 小架构图

```text
ClusterPageData
   ^
   |
Hierarchy / BVH
   |
运行时从根节点开始
   |
粗节点判断
   |
继续展开或停止
```

## RenderDoc 验证

待补充：

```text
本阶段如果可运行，抓帧看是否存在层级数据读取相关 buffer。
重点不是最终画面，而是确认项目开始把 BVH 当成可遍历数据结构。
```

## 1 分钟面试表达

```text
Nanite 需要层级结构，因为高模被拆成大量 Cluster 后，运行时不能直接遍历所有最细粒度数据。Hierarchy 允许系统先判断大范围是否值得继续展开，只有必要时才进入更细节点。本项目的 006-008 阶段主要是把 BVH 数据读出来、遍历出来，并尝试可视化层级结构，为后续 GPU 上的 NodeAndClusterCull 做概念铺垫。
```

## 常见追问

1. Nanite 中的 BVH 和传统碰撞 BVH 有什么不同？
2. 为什么运行时不能直接遍历所有 Cluster？
3. `HierarchyBuffer` 为什么更像目录而不是几何正文？
4. 008 阶段的 BVH 可视化证明了什么？
5. 这一阶段和后面的 `NodeAndClusterCull` 有什么关系？

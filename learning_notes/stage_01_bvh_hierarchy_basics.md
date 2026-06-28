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

本阶段从学习编号上对应 `006-008`，但代码讲解主线以 `038` 最终工程为准。`006-008` 用来说明 BVH / Hierarchy 是如何从 CPU 侧观察、遍历和可视化逐步演化出来的。

## 项目实现

最终代码主线：

```text
038实现虚幻的LOD自动切换逻辑/Nanite.cpp
038实现虚幻的LOD自动切换逻辑/Res/Shader/NodeAndClusterCull.hlsl
```

演化对照：

```text
006
007单线程遍历BVH的所有节点/Nanite.cpp
008通过数据画出NaniteMesh的BVH树/Nanite.cpp
```

讲解顺序：

```text
先解释 038 中 HierarchyBuffer / NodeAndClusterCull 在最终链路里的位置；
再回看 006-008，说明为什么最初要先打印、遍历和可视化 BVH。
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
优先用 038 抓帧确认 NodeAndClusterCull 相关事件和层级数据读取。
006-008 的证据用于说明 BVH 从 CPU 侧解析、遍历、可视化逐步演化。
```

## 1 分钟面试表达

```text
Nanite 需要层级结构，因为高模被拆成大量 Cluster 后，运行时不能直接遍历所有最细粒度数据。Hierarchy 允许系统先判断大范围是否值得继续展开，只有必要时才进入更细节点。讲代码时我会以 038 最终工程里的 HierarchyBuffer 和 NodeAndClusterCull 为主线，再用 006-008 说明这个 BVH 结构最初是如何被读出来、遍历出来并可视化验证的。
```

## 常见追问

1. Nanite 中的 BVH 和传统碰撞 BVH 有什么不同？
2. 为什么运行时不能直接遍历所有 Cluster？
3. `HierarchyBuffer` 为什么更像目录而不是几何正文？
4. 008 阶段的 BVH 可视化证明了什么？
5. 这一阶段和后面的 `NodeAndClusterCull` 有什么关系？
6. 为什么阶段 1 仍看 006-008，但代码讲解要优先回到 038？

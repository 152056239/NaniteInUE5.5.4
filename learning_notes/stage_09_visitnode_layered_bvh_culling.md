# 阶段 9 - 031-034 | 并发、VisitNode 与分层 BVH 剔除

状态：待讲解。

## 模块定位

```text
把层级遍历变成更接近运行时的 GPU 分层筛选。
```

## 为什么需要它

Nanite 的层级选择需要从粗到细不断判断节点是否继续展开。`VisitNode` 的核心逻辑就是决定：当前节点要继续展开，还是停止并输出候选 Cluster。

## 输入

```text
当前轮待访问节点列表
HierarchyBuffer
camera / projection / error threshold
WorkArgs / offset / count
```

## 输出

```text
下一轮待访问节点列表
候选 Cluster 列表
```

## 项目实现

```text
031并发提速到满帧率解决燃眉之急
032提炼出StoreCluster和VisitNode函数/Res/Shader/NodeAndClusterCull.hlsl
033在按层对BVH进行遍历的时候输出Cluster/Res/Data/NaniteEncode.cpp
034多pass分层完成bvh的剔除/Res/Shader/NodeAndClusterCull.hlsl
038实现虚幻的LOD自动切换逻辑/Res/Shader/NodeAndClusterCull.hlsl
```

## 小架构图

```text
Input Nodes for pass N
   |
   v
VisitNode
   |
   +-> continue: write child nodes to pass N+1
   |
   +-> stop: StoreCluster
```

## RenderDoc 验证

待补充：

```text
在 Event Browser 中查看多次 NodeAndClusterCull_x。
查看每一轮输入 WorkArgs 和输出 WorkArgs 的 offset/count 变化。
```

## 1 分钟面试表达

```text
NodeAndClusterCull 的本质是层级选择。每一轮读取当前要处理的节点，VisitNode 判断是否继续展开。如果需要展开，就写入下一轮节点列表；如果停止，就通过 StoreCluster 输出候选 Cluster。本项目 031-034 阶段把原来偏 CPU 或调试式的遍历，推进成更接近 Nanite 运行时的 GPU 分层筛选流程。
```

## 常见追问

1. `VisitNode` 的核心判断是什么？
2. `StoreCluster` 和 `VisitNode` 为什么要拆出来？
3. 多 pass 分层遍历如何传递下一轮工作？
4. WorkArgs 的 offset/count 有什么作用？
5. NodeAndClusterCull 为什么不是最终绘制？

# 阶段 10 - 035-038 | ClusterCull、硬件光栅内存与自动 LOD

状态：待讲解。

## 模块定位

```text
完成从自动层级选择到可见 Cluster 绘制的运行时主链路。
```

## 为什么需要它

`NodeAndClusterCull` 输出候选 Cluster，但候选不等于真正可见。`ClusterCull` 需要进一步筛选当前视角下真正要交给光栅化的 Cluster。随后 `HWRasterize` 读取 `VisibleClustersSWHW` 并写入 `VisBuffer64`。

## 输入

```text
NodeAndClusterCull 输出的候选 Cluster
ClusterPageData
camera / view / projection
自动 LOD 参数和误差信息
```

## 输出

```text
VisibleClustersSWHW
VisBuffer64
Visualization / final debug output
```

## 项目实现

```text
035构建新的硬件光栅化内存
036插入ClusterCull的渲染节点
037新的ClusterPageData数据结构
038实现虚幻的LOD自动切换逻辑/App.cpp
038实现虚幻的LOD自动切换逻辑/NodeAndClusterCull.cpp
038实现虚幻的LOD自动切换逻辑/ClusterCull.cpp
038实现虚幻的LOD自动切换逻辑/HardwareRasterization.cpp
038实现虚幻的LOD自动切换逻辑/Res/Shader/NodeAndClusterCull.hlsl
038实现虚幻的LOD自动切换逻辑/Res/Shader/ClusterCull.hlsl
038实现虚幻的LOD自动切换逻辑/Res/Shader/HWRasterize.hlsl
```

## 小架构图

```text
RasterClear
   ->
NodeAndClusterCull_0..N
   ->
candidate clusters
   ->
ClusterCull
   ->
VisibleClustersSWHW
   ->
HWRasterize
   ->
VisBuffer64
   ->
Visualization
```

## RenderDoc 验证

待补充：

```text
抓一帧确认事件顺序：
RasterClear -> NodeAndClusterCull_0..3 -> ClusterCull -> HWRasterize -> Visualization

在 ClusterCull 后查看 VisibleClustersSWHW。
在 HWRasterize 后查看 VisBuffer64。
```

已有抓帧：

```text
038实现虚幻的LOD自动切换逻辑/_renderdoc_test/Nanite38_keyevent_frame643.rdc
```

## 1 分钟面试表达

```text
038 阶段把前面的模块串成一条完整运行时链路：先清空帧资源，再分层遍历 Hierarchy 生成候选 Cluster，然后 ClusterCull 得到可见 Cluster，最后 HWRasterize 读取 VisibleClustersSWHW 和 ClusterPageData，把几何可见性结果写入 VisBuffer64，并通过 Visualization 显示调试结果。自动 LOD 依赖相机、投影、误差阈值和层级结构，而不是简单距离切换。
```

## 常见追问

1. 候选 Cluster 和可见 Cluster 有什么区别？
2. ClusterCull 为什么不能省略？
3. HWRasterize 从哪里读取要画的 Cluster？
4. `VisibleClustersSWHW` 在主链路中的位置是什么？
5. 自动 LOD 的判断依赖哪些输入？
6. 本教学工程和完整 UE5 Nanite 相比少了哪些部分？

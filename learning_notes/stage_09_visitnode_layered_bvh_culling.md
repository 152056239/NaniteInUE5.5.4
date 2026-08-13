# 阶段 9 - 031-034 | 分层 WorkArgs、VisitNode 与 BVH 并发

状态：已完成代码证据与专业讲解；已记录并发和绑定缺陷，RenderDoc 实帧验证待完成。

## 本阶段结论卡

031-034 把早期单 Dispatch 内的层序循环拆成固定四轮 `NodeAndClusterCull` Pass，并用两个 WorkArgs Buffer 进行 ping-pong：本轮读取 current node range，下一轮读取本轮产生的 next node range；遇到 leaf 时把 `(pageIndex, clusterIndex)` 追加到候选区。

这套 **分层数据结构和 Pass 接力思想已经建立**，但 038 最终 shader 的并行实现并不正确：

1. `[numthreads(64,1,1)]` 却没有任何 thread ID 参数；
2. 64 个 lane 全部重复遍历同一个 current range；
3. 输出 offset 不是原子分配，多个 lane 写同一地址；
4. C++ 用 UAV descriptor 填入 Root Signature 声明的 SRV 槽位，存在描述符类型契约不匹配；
5. 当 `ShouldVisitChild` 为 false 时，当前实现不会输出父级代理，也不会继续子级，可能形成几何空洞；
6. CPU 固定执行四层，不按实际层级深度或 next count 动态停止。

因此本阶段应学会的不是“已经完成高性能 GPU BVH”，而是：

> 如何设计 current/next work queue，以及把单线程参考算法正确改写成并行算法时必须满足哪些不变量。

## 1. 为什么把一个 while 循环拆成多 Pass

016 的 shader 在一个线程里执行完整 `while(true)`。它容易验证，但不能扩展。

分层多 Pass 的目标是：

```text
Pass 0: root nodes
    → next nodes + clusters
Pass 1: next nodes
    → next-next nodes + clusters
Pass 2: ...
```

这样每一层的工作数可以成为下一次 Dispatch 的输入，也为“一个线程处理一个 node”或“一个 wave 处理一组 node”提供并行边界。

理想 GPU-driven 形式还会让 GPU 写入下一次 `DispatchIndirect` 参数，CPU 只录制固定的阶段图而不读取计数。当前项目只做到 Buffer 接力，C++ 仍固定发四次 `Dispatch(1,1,1)`。

## 2. 038 每帧的四轮 ping-pong

`038.../App.cpp:262-277`：

```text
RasterClear 初始化 WorkArgs[0] / WorkArgs[1]

input = 0, output = 1
for level in 0..3:
    Cull(level, WorkArgs[input], WorkArgs[output], SharedBatches)
    swap(input, output)

ClusterCull(last output)
HWRasterize(last output)
```

两块 WorkArgs 交替承担输入和输出：

| Level | CurrentIndirectArgs | OutResult |
|---:|---|---|
| 0 | WorkArgs[0] | WorkArgs[1] |
| 1 | WorkArgs[1] | WorkArgs[0] |
| 2 | WorkArgs[0] | WorkArgs[1] |
| 3 | WorkArgs[1] | WorkArgs[0] |

Ping-pong 的意义是避免同一 Pass 在同一区域同时读写 current 与 next 参数，降低资源别名和覆盖风险。

## 3. WorkArgs 的项目自定义布局

`RasterClear.hlsl` 初始化每块 WorkArg：

```hlsl
Store4(0,  uint4(0,0,0,0));
Store4(16, uint4(0,0,1,0));
```

`NodeAndClusterCull.hlsl` 使用 `dataOffset = 20`：

```text
byte  0..15 → D3D12_DRAW_ARGUMENTS
byte 16     → 未由本 pass 作为 start 使用
byte 20     → currentStartIndexDataOffset
byte 24     → currentArgCount
byte 28..   → 预留/覆盖区
```

因此初始根队列是：

```text
currentStart = Load(20) = 0
currentCount = Load(24) = 1
```

每轮结束又写：

```hlsl
OutResult.Store4(0, uint4(384, clusterOffset, 0, 0));
OutResult.Store4(20, uint4(nextStart, nextCount, 0, 0));
```

即同一 Buffer 同时携带：

- 当前累计 Cluster 数对应的 DrawArgs；
- 下一层节点范围。

这种布局能工作，但可读性和可维护性差。生产代码应定义共享 C++/HLSL 结构、静态断言 offset，并把 draw、dispatch、queue metadata 的职责明确分开。

## 4. SharedBatches Buffer 的两个地址区域

`OutMainAndPostNodeAndClusterBatches` 同时保存 Cluster 和 Node：

```text
byte 0 ...
    visible/candidate Cluster entries
    每项 uint2(pageIndex, clusterIndex)，8 字节

byte 8192 ...
    hierarchy node indices
    每项 uint32，4 字节
```

代码中：

```hlsl
// Cluster
Store2(clusterOffset * 8, uint2(page, cluster));

// Node
Store(nodeOffset * 4 + 1024 * 8, childNodeIndex);
Load(2048 * 4 + nodeIndex * 4);
```

`1024 × 8` 与 `2048 × 4` 都是 8192 字节。

这意味着隐含容量是：

- Cluster 区最多预留 1024 项，之后会撞上 Node 区；
- Node 区在 4 MiB Buffer 余下空间中增长；
- 当前 shader 没有检查 `clusterOffset < 1024`；
- node offset 也没有检查 Buffer 上限。

对样本数据可能够用，但没有容量保护就不能称为通用实现。

## 5. QueueState 的职责

结构：

```hlsl
struct FQueueState {
    uint mTotalClusterCount;
    uint mClusterWriteOffset;
};
```

RasterClear 在每帧把两者清 0。每个层级 Pass 从：

```hlsl
clusterOffset = QueueState[0].mClusterWriteOffset;
```

继续追加 Cluster，结束后把新的累计值写回。

理想语义：

```text
level 0 发现 N0 个 cluster
level 1 从 N0 开始追加 N1 个
...
最终 clusterOffset = ΣNi
```

但当前 64 lane 同时读取相同起点并写相同地址，QueueState 不是原子计数器，不能提供并行唯一分配。

## 6. `GetHierarchyNodeSlice` 的 208 字节 SoA 读取

对 node `N`、child slot `C`：

```text
base = N × 208

RawData0 = Load4(base + 16×C)
RawData1 = Load4(base + 64  + 16×C)
RawData2 = Load4(base + 128 + 16×C)
RawData3 = Load (base + 192 + 4×C)
```

所以一个 child slice 是 3 次 16 字节读取 + 1 次 4 字节读取，逻辑字段合计 52 字节；四个 child 的相同字段类型在内存中连续，是 SoA 组织。

`UnpackHierarchyNodeSlice` 得到：

- `LODBounds`；
- Box center / extent；
- half-packed `MinLODError` 与 `MaxParentLODError`；
- `ChildStartReference`；
- `NumChildren`；
- 页字段；
- enabled / loaded / leaf 判定。

阶段 1 已完成偏移复算，这里重点是它如何进入访问决策。

## 7. `GetProjectionScales` 在算什么

输入是 translated-world 空间的 bounding sphere：

```text
center = sphere.xyz
radius = sphere.w
```

函数使用：

```text
distance to sphere center
view-forward projection zVS
perpendicular distance xVS
tangent point distance
sin/cos tangent angle
near/far tangent depths
```

返回两个由球体相对相机位置推导的尺度量。代码还把 near plane 硬编码为 `10.0f`，与 App 当前 `SetProjectionMatrix(..., 10, 1000)` 对应。

这里有几个边界：

- `distanceToSphereCenter == 0` 时存在除零风险；
- 相机在球内时 tangent distance 被 clamp 为 0，但 `sinTheta` 仍可能大于 1；
- near plane 硬编码，修改投影常量时容易失配；
- 函数名叫 ProjectionScales，但返回值不是直接可读的像素半径；
- 正交分支仅通过 `ProjectionMatrix[3][3]` 返回 `(1,1)`，并非完整正交误差计算。

所以文档不应对返回值做超出代码的数学命名，应以“项目用于阈值比较的球体投影尺度量”描述。

## 8. `ShouldVisitChild` 的精确谓词

`NodeAndClusterCull.hlsl:140-152`：

```text
sphere center:
    local → ModelMatrix → world
    world - Nanite_ViewOrigin → translated world

projectionScales = GetProjectionScales(sphere)
threshold        = Nanite_ViewOrigin.w × MaxParentLODError

return projectionScales.x <= threshold
```

专业文档必须写出原谓词，避免只说“误差大就展开”而忽略代码方向。

从完整 Nanite 概念看，运行时应在父代理误差对当前视图不可接受时继续细化；但这个项目函数的尺度定义和不等号需要通过可控相机距离、误差值和输出集合实帧验证，才能确认它是否呈现预期的近细远粗方向。

当前相机上传还有阶段 10 记录的 dirty-state 缺陷，所以仅凭静态公式不能宣布自动 LOD 行为已正确。

## 9. `VisitBVHNode` 的两个输出分支

### 9.1 非叶子：追加下一层 node

条件：

```hlsl
bShouldVisitChild
&& !bLeaf
&& ChildStartReference != 0
```

动作：

```text
在 node 区写 child node index
nextArgCount++
nodeOffset++
```

### 9.2 叶子：展开 Cluster

当不是上述内部节点分支，且 `bShouldVisitChild` 为 true：

- 手动模式：额外要求目标 Mip 匹配；
- 自动模式：直接 `StoreCluster`。

`StoreCluster` 解包 Page/Cluster 起点，追加 `NumChildren` 个 `uint2`。

### 9.3 当前 false 分支的结构性问题

若 `bShouldVisitChild == false`：

```text
不追加 child node
不 StoreCluster
直接 return 0
```

在正确层级 LOD cut 中，“停止向下”通常需要保留某个可绘制父级代理，否则该空间区域会消失。当前 Hierarchy slot 的数据组织是否允许直接输出父 Cluster，需要结合 exporter 的父子代理映射验证；但静态代码可以确认：**false 分支当前没有任何几何输出。**

所以它不能被直接描述成完整无洞层级切割。

## 10. 每轮如何计算 next range

当前输入：

```text
currentStart
currentCount
```

本轮把新 node 追加在当前 range 之后：

```text
currentWorkIndirectNodeOffset = currentStart + currentCount
```

每发现一个内部 child 就递增 node offset。结束时：

```text
nextStart = currentStart + currentCount
nextCount = finalNodeOffset - currentStart - currentCount
```

这相当于在 node 区做 append-only breadth-first ranges：

```text
[current range][next range][later ranges...]
```

对串行参考实现，这个公式清晰可复算。对并行实现，`finalNodeOffset` 必须由原子或 prefix sum 安全产生。

## 11. 当前 64 lane 并发缺陷

shader 声明：

```hlsl
[numthreads(64,1,1)]
void MainCS()
```

但函数没有：

- `SV_DispatchThreadID`；
- `SV_GroupThreadID`；
- `SV_GroupIndex`；
- wave lane index。

C++ `Dispatch(1,1,1)` 会启动一个 64-thread group。每个线程都：

1. 读取相同 currentStart/currentCount；
2. 从相同 QueueState clusterOffset 开始；
3. 完整执行 `for (i < currentArgCount)`；
4. 向相同 cluster/node 地址写相同或竞争数据；
5. 写相同 QueueState 与 OutResult。

即使某次执行因为所有 lane 写入相同值而“看起来正常”，D3D/HLSL 并发语义仍不保证这种数据竞争可靠，也没有产生有效 64 倍并行。

目录 `031并发提速到满帧率解决燃眉之急` 是历史命名，不是 038 并发正确性的证明。

## 12. 描述符类型契约问题

HLSL 声明：

```text
HierarchyBuffer      : ByteAddressBuffer       register(t0)
CurrentIndirectArgs  : ByteAddressBuffer       register(t1)
OutResult            : RWByteAddressBuffer     register(u0)
QueueState           : RWStructuredBuffer      register(u1)
Batches              : RWByteAddressBuffer     register(u2)
```

Root Signature 前两个 range 也声明为 SRV，后三个为 UAV。

但是 C++ `NodeAndClusterCull.cpp:70-79, 94-99` 对 Hierarchy 与 Current WorkArgs 调用了创建 **UAV** 的辅助函数，再把这些 descriptor 放进预期 SRV 的表位置。

这不是命名小问题，而是实际绑定类型不一致。D3D12 Debug Layer 应报告或帮助定位该错误；正确修复是为只读 ByteAddressBuffer 创建 raw SRV，并确保 descriptor range、shader register、资源状态三者一致。

在此修复并运行验证前，不能把最终 pass 写成已稳定执行的事实。

## 13. 固定四轮的局限

App 固定循环 4 次，没有读取 `nextCount` 决定是否结束。

可能结果：

- 层级浅于 4：后续 Pass 处理 count 0，浪费提交；
- 层级深于 4：尚未到达所需 leaf，遍历被截断；
- 不同资产深度变化：固定值失去通用性；
- 每轮单独 Submit/Wait：同步开销随层数增加。

更好的方向：

- GPU 写 `DispatchIndirect` group count；
- 固定最大轮数但 count=0 时零 group dispatch；
- persistent kernel / work graph（需考虑平台支持）；
- CPU 只录制依赖，不做计数读回。

无论采用哪种方案，都要有最大深度和工作量保护，避免坏数据导致无限推进。

## 14. 正确并行版本的两种基本设计

### 14.1 原子 append

每个线程唯一处理一个 node：

```text
globalThreadId >= currentCount → return
node = currentStart + globalThreadId

对 4 个 child：
    若输出 node：atomicAdd(nextNodeCount, 1) 得到唯一 slot
    若输出 K clusters：atomicAdd(clusterCount, K) 得到连续 K slots
```

优点：实现直接。缺点：大量原子可能成为热点，输出顺序不稳定。

### 14.2 Wave/group prefix sum

每个 lane 先计算自己要输出多少 node / cluster，再做 wave 或 group scan：

```text
local offset = exclusive prefix sum(local count)
group total  = reduction(local count)
group base   = one atomicAdd(global counter, group total)
final slot   = group base + local offset
```

优点：大幅减少全局原子。缺点：实现和边界处理更复杂，需要共享内存与同步。

生产方案往往混合两者，并按 wave/coherence 组织四个 child。

## 15. 并行遍历必须维持的六个不变量

1. **唯一消费**：当前 range 每个 node 只被一个逻辑 worker 处理；
2. **唯一输出**：每条 next-node / cluster 记录有唯一地址；
3. **容量安全**：写入前验证 node/cluster 区上限；
4. **计数一致**：输出计数等于实际写入条数；
5. **Pass 可见性**：下一 Pass 读取前，UAV 写已完成并正确转换/排序；
6. **有效 cut**：停止展开时仍有几何表示覆盖该区域。

性能优化不能破坏这些正确性条件。

## 16. 与完整 Nanite 的边界

当前项目层级 Pass 只展示：

- 208 字节 node 解包；
- 4-way child 访问；
- 球体投影尺度与 error threshold；
- current/next range；
- leaf 到 Page/Cluster 候选；
- 固定轮数的 Buffer ping-pong。

没有实现或未证明：

- 正确并行 work distribution；
- instance hierarchy；
- frustum culling；
- HZB / two-pass occlusion；
- streaming residency cut 和 page request；
- crack-free DAG group dependency；
- persistent culling；
- production queue compaction；
- 完整 UE 5.5.4 的 shader permutation。

原始 SIGGRAPH 架构强调按屏幕误差寻找 view-dependent cut，并让常驻层级元数据能超越当前 streaming cut 发请求；本项目只复刻了非常小的一段层级选择链路。

## 17. RenderDoc / GPU 验证任务

### 17.1 Pass 顺序和 ping-pong

1. 确认每帧有 `NodeAndClusterCull_0..3`；
2. 记录每层输入/输出 WorkArgs 资源名；
3. 按 offset 20/24 解码 currentStart/currentCount；
4. 验证下一层输入等于上一层输出；
5. 对 count=0 的层确认仍有 Dispatch(1,1,1)。

### 17.2 Node / Cluster 区

1. 以 byte 8192 为分界查看 SharedBatches；
2. 前区按 `uint2` 解码 Cluster；
3. 后区按 `uint` 解码 node index；
4. 验证所有 node index < 21；
5. 验证 cluster entries 不超过 1024，且 Page/Cluster 在文件范围内。

### 17.3 并发缺陷复现

1. 用 GPU shader debugging 查看多个 lane 的执行；
2. 确认所有 lane 的 `currentStart/currentCount` 相同；
3. 确认写地址相同；
4. 运行多帧比较 QueueState / candidate bytes 是否稳定；
5. 把 shader 暂改为 `[numthreads(1,1,1)]` 作为参考结果，对比 64 lane 版本。

### 17.4 绑定验证

1. 开启 D3D12 Debug Layer / GPU validation；
2. 查看 t0/t1 descriptor 实际类型；
3. 确认是否报告 UAV descriptor 被放入 SRV range；
4. 修为 raw SRV 后再次抓帧比较。

### 17.5 LOD cut 完整性

1. 记录每个 child 的 `projectionScales.x`、threshold 和布尔结果；
2. 寻找 `false` 分支覆盖的空间区域；
3. 确认是否有父代理 Cluster 被其他路径输出；
4. 若没有，捕获画面空洞作为缺陷证据。

建议截图：

```text
stage09_01_ping_pong_args.png
stage09_02_node_cluster_regions.png
stage09_03_64_lane_same_work.png
stage09_04_descriptor_mismatch.png
stage09_05_lod_false_branch.png
stage09_06_single_thread_reference.png
```

## 18. 高频误区纠正

### 误区 1：声明 64 threads 就已经并行提速

错误。必须让每个 lane 消费唯一工作并写唯一输出；当前所有 lane 重复相同循环。

### 误区 2：多个 lane 写相同值就没有数据竞争

错误。未同步的并发写仍是竞态，且未来任何局部差异都会放大成非确定错误。

### 误区 3：停止访问 child 就自然选择了父 LOD

错误。代码必须显式输出父代理或其他覆盖几何；当前 false 分支没有输出。

### 误区 4：Root Signature 是 SRV，放入 UAV descriptor 也能自动转成只读

错误。Descriptor 类型必须与 range 和 shader 访问契约一致。

### 误区 5：四个 Pass 足够所有资产

错误。四层只是当前样本假设，资产层级深度需要数据驱动或有明确上限。

### 误区 6：候选 Cluster 已经是最终屏幕可见集合

错误。它们仍需 ClusterCull，且完整系统还需视锥、遮挡等可见性条件。

## 19. 面试表达

### 10 秒版

```text
031-034 把单线程层序循环拆成 current/next WorkArgs 的四轮 ping-pong Pass，内部节点追加到 node 区，leaf 展开为 Page/Cluster 候选；但 038 声明 64 线程却没用线程 ID，所有 lane 重复写同一地址，所以结构可学习、并行实现不正确。
```

### 1 分钟版

```text
这一阶段的核心是 GPU 工作队列。两块 WorkArgs 交替保存当前与下一层的 start/count，SharedBatches 前 8192 字节按 uint2 保存 Cluster，后半从 byte 8192 起按 uint 保存 node index；QueueState 让 Cluster 输出跨层累计。VisitBVHNode 用 LODBounds、ViewOrigin、ViewForward 和 MaxParentLODError 计算是否继续访问，内部节点进入下一层，leaf 展开成 Page/Cluster。当前最终 shader 仍有严重边界：numthreads 是 64，却完全没用 thread ID，所以每个 lane 都跑完整循环并写相同 offset；输出不是原子分配，SRV 槽位还创建了 UAV descriptor，false 分支也没有父代理输出。我会先以单线程作为正确性基线，再用原子 append 或 wave prefix sum 实现唯一工作映射和容量保护。
```

## 20. 常见追问与参考回答

### Q1：为什么要 ping-pong 两块参数 Buffer？

它让本轮输入和下轮输出分离，避免同一 Pass 覆盖仍在读取的 current metadata，也让 Pass 依赖和调试更清楚。

### Q2：为什么 node 与 cluster 放不同区域？

它们元素宽度和消费阶段不同：node 是后续层级工作的 `uint`，Cluster 是下游 Cull/Raster 使用的 `uint2`。地址分区避免类型混读，但需要严格容量边界。

### Q3：原子 append 和 prefix sum 怎么选？

小工作量或原型可用原子 append；大规模输出更适合 wave/group prefix sum，以每组一次全局原子换取更高吞吐。应先证明正确性再优化。

### Q4：如何动态终止层级 Pass？

让 GPU 写下一轮 DispatchIndirect 参数；next count 为 0 时 group count 为 0。CPU 可以录制固定最大轮数而不读回计数。

### Q5：如何验证 LOD predicate 方向正确？

用固定 Bounds/Error，改变相机距离，记录 predicate、输出 node/cluster 数和画面；确认近处向更细层推进、远处选择较粗代理，并检查不存在空洞。

### Q6：为什么完整 Nanite 还需要 streaming cut？

目标细节可能尚未驻留。遍历必须在已加载数据上保持有效几何 cut，同时对更细页发请求，不能简单访问缺失 child。

## 21. 自测题

1. 画出四轮 WorkArgs[0]/[1] 的输入输出交替。
2. 写出 WorkArg offset 0、20、24 的含义。
3. 解释 SharedBatches byte 8192 分界。
4. 证明当前 64 lane 会重复同一工作。
5. 写出一个原子 append 的安全伪代码。
6. 说明 `ShouldVisitChild == false` 为什么可能造成空洞。
7. 找出 t0/t1 的 descriptor 类型不匹配。
8. 列出并行队列必须保持的六个不变量。

## 22. 延伸资料

- [阶段 4：按层遍历与 MipLevel](stage_04_layer_traversal_and_miplevel.md)
- [阶段 8：手动 LOD、原子深度与矩阵](stage_08_lod_depth_and_ue_matrices.md)
- [阶段 10：ClusterCull、HWRaster 与自动 LOD](stage_10_clustercull_hwraster_auto_lod.md)
- [Hierarchy 内存布局图解](hierarchy-memory-layout.html)
- [Epic：Nanite Technical Details](https://dev.epicgames.com/documentation/en-us/unreal-engine/nanite-technical-details)
- [Brian Karis：Nanite—A Deep Dive（SIGGRAPH 2021 PDF）](https://advances.realtimerendering.com/s2021/Karis_Nanite_SIGGRAPH_Advances_2021_final.pdf)

下一阶段研究候选 Cluster 的第二次阈值筛选、最终 28 字节 Cluster header、间接硬件光栅和“自动 LOD”结论的真实边界。

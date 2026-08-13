# 阶段 8 - 026-030 | 手动几何层级、原子深度与 UE 风格矩阵

状态：已完成代码证据与专业讲解；RenderDoc 实帧验证待完成。

## 本阶段结论卡

026-030 完成了从“能绘制多个 Cluster”到“能切换几何层级、每帧重建可见性、按深度选择最近片元、使用相机相对坐标”的过渡。

但标题中的三个词都要精确限定：

1. 026 是 **手动全局 MipLevel 调试**，不是自动 LOD；
2. 028 的“深度测试”是 `VisBuffer64` 上的 64 位 `InterlockedMin`，不是固定功能 DSV depth test；
3. 029-030 是向 UE translated-world / view uniform 思路靠拢的教学实现，不等于 UE 5.5.4 完整投影、逆 Z、大世界坐标和 `FNaniteView` 代码。

一句话心智模型：

```text
手动 Mip 值 → leaf/Cluster 集合
相机与矩阵 → clip position 与像素 depth
每帧 clear → 64 位 [depth bits | geometry ID]
多个片元 InterlockedMin → 最近几何标识
```

## 1. 026：先把 LOD 选择变成可控实验

自动 LOD 同时依赖构建误差、相机位置、投影尺度、分辨率、层级关系和数据驻留。一次性打开所有条件，结果很难解释。

026 先让用户用上下方向键从固定列表中选择：

```cpp
{0, 1, 2, 3, 4, 5, 6, 7, 8, 10}
```

代码位置：`026手动切换当前显示的MipLevel/App.cpp:253-270`。

选择值写入：

```text
GlobalConstants_Misc0.x
```

然后 `sIsManualMipLevelChanged` 置为 true。下一帧 `RenderOneFrame` 才把 CPU 侧常量上传到 GPU。

这个设计把问题拆成两步：

```text
按键改变 CPU 状态
        ↓
帧边界统一上传 GPU 常量
```

它适合调试，但状态变量名称过窄：后期相机移动也需要上传常量，却仍只检查 `sIsManualMipLevelChanged`，最终形成阶段 10 已记录的相机更新缺陷。

## 2. 手动层级筛选的 GPU 数据流

`026.../Res/Shader/ClusterSelection.hlsl:153-189` 遍历固定的 21 个 Hierarchy node、每个 4 个槽位。若：

```hlsl
GlobalConstants_Misc0.x == hierarchyNodeSlice.NumPages
```

就把该 leaf 对应的 Cluster 范围展开到 `OutMainAndPostNodeAndClusterBatches`：

```text
ChildStartReference
    ├─ high 24 bits → pageIndex
    └─ low  8 bits → localClusterOffset

NumChildren → cluster count
```

输出每项是：

```text
uint2(pageIndex, clusterIndex)
```

同时累计 `totalClusterCount`，最终写：

```hlsl
OutResult.Store4(0, uint4(384, totalClusterCount, 0, 0));
```

这 16 字节就是 Draw 参数：

| 字段 | 值 |
|---|---:|
| `VertexCountPerInstance` | 384 |
| `InstanceCount` | `totalClusterCount` |
| `StartVertexLocation` | 0 |
| `StartInstanceLocation` | 0 |

因此按键不直接控制 Draw，而是改变 GPU 筛选条件，筛选结果再决定 instance 数量。

## 3. 为什么这还不是自动 LOD

026 对整个模型使用一个全局整数，并扫描所有 84 个槽位。它没有计算：

- Cluster 或 node 的屏幕投影大小；
- `MaxParentLODError` / `MinLODError`；
- 相机到 Bounds 的几何关系；
- 当前屏幕分辨率对应的像素误差；
- Frustum 或 HZB 可见性；
- 数据是否驻留。

完整 Nanite 的目标是形成 view-dependent hierarchy/DAG cut：同一物体近处可以更细，远处可以更粗。手动全局 Mip 只用于回答：

> 这一级的叶子引用、Cluster 列表、间接参数和绘制结果是否一致？

它是一种可控对照实验，而不是最终决策算法。

## 4. 本项目 `MipLevel` 字段的特殊边界

026 shader 读取的字段仍命名为 `NumPages`，但从 019 自定义 exporter 起，bits 9..13 已被重写为 `Groups[...].MipLevel`。

因此 026 的比较只对本项目自定义 `.bvh` 格式成立。对 UE 原始 `FPackedHierarchyNode` 数据，`NumPages` 有页数量语义，不能直接用作 Mip。

完整解释见 [阶段 4](stage_04_layer_traversal_and_miplevel.md#5-misc2-位域必须分两种语境理解)。

## 5. 027：为什么每帧必须重置 VisBuffer64

Visibility Buffer 保存上一帧每个像素的几何竞争结果。如果新一帧不清空：

- 上一帧可见、这一帧已经离开的几何仍可能残留；
- 相机移动或 Mip 切换会产生拖影与鬼影；
- 当前帧的 `InterlockedMin` 会与旧深度比较，而不是从空状态开始；
- 调试颜色无法代表当前帧。

因此 `RenderOneFrame` 顺序改为：

```text
RasterClear
    → ClusterSelection
        → HWRasterize
            → Visualization
                → SwapChain
```

`027.../App.cpp:212-224` 在选择和光栅之前调用 `ExecuteRasterClearPass`。

### 5.1 027 的清空实现只是正确性原型

027 shader：

```hlsl
[numthreads(1,1,1)]
for x in [0,1400)
    for y in [0,480)
        VisBuffer64[x,y] = 0;
```

也就是说一个 GPU 线程串行写 672,000 个像素。它功能直观，却完全没有发挥 GPU 并行能力。

最终 038 改成 `[numthreads(8,8,1)]` 并 `Dispatch(175,60,1)`，每个线程负责一个像素，还加了边界判断。这才是合理的全屏 compute clear 结构。

## 6. 028：从“清 0”改成原子最小值的中性元

028 的 Pixel Shader 把深度和几何 ID 打包为 64 位整数：

```text
bits 63..32 → asuint(depth)
bits 31..0  → geometry ID
```

然后：

```hlsl
InterlockedMin(VisBuffer64[screenCoord], packedValue);
```

如果使用普通 Z，较小 depth 代表更近，那么需要让每个真实片元都能替换初值。初值应是“大于所有合法打包深度”的值。

所以 028 的 `RasterClear.hlsl:7` 从 0 改为：

```text
0xFFFFFFFF00000000
```

高 32 位是最大 `uint`，低 32 位清零。任何正常 `[0,1]` 非负有限深度的 bit pattern 都更小，可以成为第一个 winner。

若仍清 0，`InterlockedMin(0, positivePackedDepth)` 永远保留 0，所有真实片元都会输。

## 7. 为什么 `asuint(floatDepth)` 可以参与整数比较

对于非负、有限的 IEEE-754 float，bit pattern 随数值单调增加。因此当 depth 保证在 `[0,1]` 时：

```text
depthA < depthB
    ⇒ asuint(depthA) < asuint(depthB)
```

把 depth 放在高 32 位后，64 位无符号 `min` 会优先比较深度；深度 bit 完全相同时，再比较低 32 位 geometry ID，形成确定性的 tie-breaker。

这个技巧有严格前提：

- depth 非负且不是 NaN；
- depth 映射方向与比较操作一致；
- packed ID 不溢出低 32 位；
- 纹理/硬件支持 64 位原子；
- clear sentinel 与比较方向匹配。

如果改为 reversed-Z，近处数值更大，通常需要改为 `InterlockedMax` 或改变编码，clear 值也必须随之改变。不能只换投影矩阵而保留全部深度逻辑。

## 8. 这不是固定功能硬件深度测试

`028.../HardwareRasterization.cpp` 以及最终 038 的 HWRaster PSO 都是：

```text
DepthEnable     = FALSE
DepthWriteMask  = ZERO
DepthFunc       = ALWAYS
DSVFormat       = UNKNOWN
NumRenderTargets = 0
```

因此目录名“添加深度测试”更准确地应理解为：

> 在 Pixel Shader 中，把多个片元对同一 VisBuffer 像素的竞争变成原子深度选择。

它与传统 DSV 的差别：

| 方面 | 固定功能 DSV | 本项目 VisBuffer 原子竞争 |
|---|---|---|
| 存储 | Depth Texture | `R32G32_UINT` UAV |
| 比较位置 | 固定功能深度单元 | Pixel Shader `InterlockedMin` |
| 输出 | 深度/模板 | 深度 bits + geometry ID |
| PSO | DepthEnable=true | DepthEnable=false |
| 目的 | 可见性/early-Z | 同时选最近几何并保存身份 |

这种打包让 Visibility Buffer 在一次竞争中同时得到“谁最近”和“它是谁”。

## 9. 当前 geometry ID 编码的边界

028 写入：

```hlsl
geometryID = (pageIndex + 1) << 8 | (clusterIndex + 1);
```

加 1 用于让 0 可代表背景/无几何。但当前布局隐含：

- cluster 部分只使用低 8 位；
- `clusterIndex + 1` 若超过 255 会污染 page bits；
- 没有 triangle ID、instance ID、view ID；
- 注释中的完整 `PrimitiveAttributesPacked` 名称远大于实际写入内容。

所以它只够当前样本的调试着色，不是完整 Nanite Visibility Buffer 编码。原始架构需要至少能从像素结果恢复实例和三角形，以便后续加载顶点/属性并做材质求值。

## 10. 029：自定义投影矩阵实际是什么

`029改为虚幻中的投影矩阵/D3D12Context.cpp:23-41` 不再调用 DirectXMath 的透视函数，而是手工写入矩阵：

```text
m00 = 2 near / nearPlaneWidth
m11 = 2 near / nearPlaneHeight
m22 = far / (far - near)
m23 = near × far / (near - far)
m32 = 1
```

在项目当前的矩阵/乘法约定下，这是一个左手系、有限 far plane、D3D `[0,1]` 深度范围的普通 Z 透视形式：near 映射到约 0，far 映射到约 1。

这正好匹配 `InterlockedMin`：更近的合法深度 bit 更小。

### 10.1 为什么不能直接称为“UE 完整投影矩阵”

目录名表达的是对齐 UE 计算思路的演化方向，但项目只实现了一个简化矩阵构造器。完整 UE 的投影视图体系还要考虑：

- 平台 RHI 与 shader matrix convention；
- reversed-Z / infinite-far 等引擎配置；
- temporal jitter；
- view rect 与 dynamic resolution；
- stereo / multi-view；
- clip-space 修正；
- pre-view translation 与 large world coordinates。

因此专业表述应是“项目自定义的 UE 风格透视矩阵尝试，当前实际为普通 Z 有限远平面”，不能仅凭目录名宣称与 UE 5.5.4 完全一致。

## 11. 030：为什么把 View 平移拆出来

世界坐标很大时，直接在 float View 矩阵里混入巨大平移会损失低位精度。引擎常用 camera-relative / translated-world 思路：

```text
translatedWorldPosition = worldPosition - viewOrigin
viewPosition            = viewRotation × translatedWorldPosition
```

这样送入 GPU 运算的位置更靠近原点。

030 做了两项变化。

### 11.1 CPU：ViewMatrix 只保留旋转部分

`030.../D3D12Context.cpp:42-48` 保存 View Matrix 前把：

```text
_14 = 0
_24 = 0
_34 = 0
```

即移除已转置矩阵中的平移分量。

### 11.2 Shader：显式注入 ViewOrigin

`030.../HWRasterize.hlsl:43-49` 拷贝 ModelMatrix，把三个平移元素设成 `-Nanite_ViewOrigin`，再乘 View 与 Projection。

这表达了“先消除相机世界位置，再做视图旋转”的意图。

最终 038 改得更清楚：

```hlsl
positionWS = mul(ModelMatrix, positionMS);
positionWS.xyz -= Nanite_ViewOrigin.xyz;
positionVS = mul(ViewMatrix, positionWS);
```

后者不会直接覆盖 ModelMatrix 的原始平移，语义更接近：

```text
local → world → translated world → view → clip
```

## 12. `Nanite_ViewOrigin.w` 与 `ViewForward.w` 的项目复用

最终 038 除 xyz 外还把两个 w 分量用作 LOD scale：

```cpp
lodScale   = 0.5 × ProjectionMatrix[5] × viewportHeight / 1
lodScaleHW = 0.5 × ProjectionMatrix[5] × viewportHeight / 32

Nanite_ViewOrigin.w  = lodScale
Nanite_ViewForward.w = lodScaleHW
```

这是项目为了减少常量字段而做的打包，不代表 `FNaniteView` 的标准字段语义。阅读 shader 时要按当前项目的 C++ 写入点追踪，不能只凭变量名猜测。

这些 projection scale 在 031 以后用于屏幕误差判断；026-030 的主要任务只是把相机空间基础和调试层级建立起来。

## 13. 每帧顺序中的资源不变量

从 028 起，一个正确帧至少要满足：

```text
帧开始：VisBuffer64 全部为 sentinel
    ↓
ClusterSelection 写 visible list / draw args
    ↓ Barrier / submit
HWRasterize 对同像素执行 atomic min
    ↓
帧结束：每个有覆盖像素保存最小 packed value
    ↓
Visualization 只读并解码 winner
```

如果顺序或同步错误，常见症状包括：

- 清空发生在光栅以后：画面全背景；
- 未清空：上一帧残留；
- DrawArgs 未对下游可见：实例数为旧值；
- VisBuffer 在 UAV 写之间无正确顺序：竞争结果不稳定；
- Visualization 在写完成前读取：颜色随机或延迟一帧。

当前工程通过每 Pass `SubmitCommandList()` 强制串行，正确性较直观但性能代价高。重构成单次提交时必须保留 Barrier 和 UAV ordering。

## 14. 027 与 038 Clear 的性能演化

| 版本 | Thread Group | Dispatch | 每线程工作 | 结论 |
|---|---|---|---|---|
| 027 | `1×1×1` | `1×1×1` | 嵌套循环写 672,000 像素 | 正确性原型，严重串行 |
| 028-030 | 仍是单线程循环 | `1×1×1` | 清为 max-depth sentinel | 语义修正，性能未修 |
| 038 | `8×8×1` | `175×60×1` | 一个线程一个像素 | 覆盖 1400×480，结构合理 |

038 还在 `(0,0)` 线程重置 QueueState 和两个 WorkArg。这个写法依赖同一 Dispatch 的全局执行和后续 Pass 只在 Dispatch 完成后消费；命令级 Barrier/提交提供了 Pass 间顺序。

## 15. 最终工程仍存在的相机上传缺陷

038 `RenderOneFrame` 会在 CPU 侧根据 W/S 修改 `sGlobalConstants.mCameraPositionWS.xyz`，但只有 `sIsManualMipLevelChanged` 为 true 时才调用 `UpdateCPUGPUBuffer`。

结果是：

```text
CPU 相机位置变化
    ≠ GPU 立即收到新常量
```

除非同时触发 Mip 按键，W/S 可能不会更新 GPU 看到的 ViewOrigin。这一问题已在 [阶段 10](stage_10_clustercull_hwraster_auto_lod.md) 详细记录。

专业修复应把 dirty 状态改为通用 per-view constants dirty，或每帧把小型 View 常量写入 ring buffer；不能让“相机是否上传”依赖“手动 Mip 是否变化”。

## 16. 与完整 UE Nanite 的边界

本阶段复刻的是几个基础思想：

- 用手动层级切换建立 LOD 对照；
- 每帧重置 visibility target；
- 把深度与几何身份打包后原子竞争；
- 用 view-relative coordinates 降低大坐标平移问题；
- 从投影矩阵和 viewport 推导 LOD scale。

没有实现或未证明：

- 完整 UE `FViewMatrices` / `FNaniteView` 布局；
- production reversed-Z 的一致配置；
- temporal jitter、multi-view、view rect；
- HZB 两遍遮挡；
- 每像素 instance + triangle 标识；
- material resolve；
- 软件光栅的同一 VisBuffer 竞争；
- 全面 64 位原子硬件兼容处理。

所以面试表述应以“概念和数据流复现”为主，不应说“矩阵已完全与 UE 对齐”。

## 17. RenderDoc / PIX 验证任务

仓库当前没有 `.rdc`，下面是本阶段的实际验收清单。

### 17.1 手动 Mip 对照

1. 抓取两个不同 Mip 值的帧；
2. 在 Constant Buffer 中确认 `Misc0.x` 确实不同；
3. 记录匹配 leaf 数、visible cluster 数和 Draw `InstanceCount`；
4. 比较画面轮廓和三角形数量；
5. 不用“看起来更细”代替数值证据。

### 17.2 Clear 验证

1. 在 RasterClear 后查看原始 `R32G32_UINT`；
2. 高 32 位应为 `0xFFFFFFFF`，低 32 位应为 `0`；
3. 最终 038 Dispatch 应为 `175 × 60 × 1`，group size 为 `8 × 8 × 1`；
4. 确认边界判断覆盖未来非 8 整除尺寸；
5. 检查 QueueState / WorkArg 的重置值。

### 17.3 原子深度验证

选择一个有遮挡的像素：

1. 列出参与竞争的几个 fragment depth；
2. 比较它们的 `asuint(depth)`；
3. 确认最终高 32 位为最小深度 bit；
4. 解码低 32 位 page / cluster；
5. 在 Mesh Viewer 中验证 winner 对应的几何确实位于最前。

### 17.4 矩阵验证

1. 记录 near=10、far=1000、FOV=90、aspect；
2. 在 VS debugging 中检查一个顶点的 MS、WS、translated WS、VS、CS；
3. 验证 near 约映射到 0、far 约映射到 1；
4. 验证 ViewMatrix 的平移部分被清零；
5. 验证 `Nanite_ViewOrigin.xyz` 被单独减去；
6. 按 W/S 后确认 GPU 常量是否变化，复现当前 dirty-state 缺陷。

建议截图：

```text
stage08_01_two_manual_mips.png
stage08_02_clear_sentinel.png
stage08_03_atomic_pixel_history.png
stage08_04_projection_constants.png
stage08_05_translated_world_vs.png
stage08_06_camera_upload_bug.png
```

## 18. 高频误区纠正

### 误区 1：026 已经是屏幕误差自动 LOD

错误。它是全局整数匹配和固定范围扫描。

### 误区 2：027 清 0 可以直接配合 `InterlockedMin`

错误。0 是无符号最小值，真实非负深度无法替换它；028 才改成最大深度 sentinel。

### 误区 3：028 使用了硬件 DSV 深度测试

错误。HWRaster PSO 关闭深度，PS 写 UAV 并做 64 位原子最小。

### 误区 4：float 的 bit pattern 在任何情况下都能直接排序

错误。这里依赖非负有限 depth；负数、NaN 或不同映射会破坏简单的无符号排序关系。

### 误区 5：029 的矩阵就是 UE 5.5.4 完整矩阵

错误。代码实际是普通 Z、有限 far 的简化透视形式，未覆盖 UE 完整 View 系统。

### 误区 6：CPU 修改相机变量后 GPU 自动看见

错误。必须发生 upload/copy，且需要正确同步；当前最终工程的 W/S 更新没有独立触发上传。

## 19. 面试表达

### 10 秒版

```text
026-030 先用全局 Mip 做层级调试，再每帧清空 VisBuffer，把普通 Z depth 放在 64 位高位、geometry ID 放低位，用 InterlockedMin 选最近片元；同时把相机平移从 ViewMatrix 拆成 ViewOrigin，建立 translated-world 坐标基础。
```

### 1 分钟版

```text
这个阶段把多 Cluster 绘制接到了相机和可见性语境。026 用按键修改 Misc0.x，shader 扫描本项目自定义 Mip 位段并生成 uint2 的 Cluster 列表和 D3D12_DRAW_ARGUMENTS，这只是调试选择器。027 增加每帧 Clear，028 把 Clear 值改成 0xFFFFFFFF00000000，并在 PS 中把 asuint(depth) 放高 32 位、geometry ID 放低 32 位，使用 InterlockedMin 做每像素最近片元竞争；HWRaster PSO 的 DepthEnable 其实是 false，所以不是 DSV 深度测试。029 手工建立普通 Z 透视矩阵，030 把 View 平移拆成 Nanite_ViewOrigin，最终 038 采用 worldPosition 减 ViewOrigin 后再乘 View rotation。它复现了核心数据流，但不等于完整 UE 5.5.4 View/Nanite 管线。
```

### 3 分钟展开结构

1. 说明为什么先做手动 Mip 对照；
2. 解释 leaf range 如何生成 visible list 和 DrawArgs；
3. 解释清空值必须是原子 min 的中性元；
4. 推导 64 位 packed value 的排序；
5. 区分 UAV 原子深度与 DSV hardware depth；
6. 说明普通 Z 矩阵与 reversed-Z 逻辑不能混用；
7. 解释 translated-world 坐标和当前相机上传 bug；
8. 最后说明完整 UE 的范围边界。

## 20. 常见追问与参考回答

### Q1：为什么 VisBuffer 要每帧清空？

因为它保存上一个帧的 winner；当前帧几何、相机和层级都可能变化。原子竞争必须从中性元开始，旧值不能参与当前帧。

### Q2：为什么 depth 放高 32 位？

64 位整数先比较高位。这样 `InterlockedMin` 优先选择更小 depth；只有 depth 完全相同时才由低位 ID 决定稳定顺序。

### Q3：为什么不用 DSV？

项目希望一次原子操作同时保存深度和几何身份，并让未来硬件/软件光栅共享同一目标。代价是需要 64 位原子支持和严格编码。

### Q4：手动 Mip 有什么工程价值？

它能隔离自动误差判断：如果特定层级的数据、计数和绘制都正确，而自动模式错误，问题更可能在投影误差或遍历条件，不在 PageData。

### Q5：translated-world 为什么改善精度？

大世界绝对坐标的 float 有效低位较少。先减去相机原点，把参与视图运算的值缩小到相机附近，可保留更多局部细节精度。

### Q6：换成 reversed-Z 时要改什么？

必须作为一个完整契约调整：投影矩阵、近远深度关系、比较方向、clear sentinel、可视化解码、Cull/HZB 比较以及测试样本都要同步更新。

## 21. 自测题

1. 写出 026 的 DrawArgs 四个字段。
2. 解释为什么 026 的 `MipLevel` 只适用于本项目自定义 exporter。
3. 证明清 0 无法配合非负 depth 的 `InterlockedMin`。
4. 解释相同深度时低 32 位 ID 如何影响 winner。
5. 从 029 矩阵推导 near/far 的 NDC z。
6. 对比固定功能 DSV 与 UAV 原子竞争。
7. 写出 local → world → translated world → view → clip 的顺序。
8. 解释最终工程 W/S 相机为何可能不生效。

## 22. 延伸资料

- [阶段 4：按层遍历与 MipLevel](stage_04_layer_traversal_and_miplevel.md)
- [阶段 7：VisBuffer64 与多 Cluster](stage_07_visbuffer64_and_multi_cluster.md)
- [阶段 9：VisitNode 与分层 BVH Cull](stage_09_visitnode_layered_bvh_culling.md)
- [阶段 10：ClusterCull、HWRaster 与自动 LOD](stage_10_clustercull_hwraster_auto_lod.md)
- [Epic：Nanite Technical Details](https://dev.epicgames.com/documentation/en-us/unreal-engine/nanite-technical-details)
- [Brian Karis：Nanite—A Deep Dive（SIGGRAPH 2021 PDF）](https://advances.realtimerendering.com/s2021/Karis_Nanite_SIGGRAPH_Advances_2021_final.pdf)

下一阶段把手动全扫描升级为按层、多 Pass 的 Hierarchy 遍历，并把投影误差真正接入访问条件。

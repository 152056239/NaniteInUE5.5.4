# 内容范围、证据等级与维护规则

状态：已建立治理基线；内容证据持续补充

这份说明用于回答三个问题：页面写的是哪个系统、结论由什么证据支持、哪些内容仍不能当成已验证事实。它是站点内容可靠性的维护基线，不替代各阶段的技术讲解。

## 三层内容必须分开

| 标签 | 含义 | 可以采用的证据 |
|---|---|---|
| **038 项目事实** | 仓库中 `038实现虚幻的LOD自动切换逻辑` 当前代码和资源实际做了什么 | 当前 C++ / HLSL、二进制解析、程序输出、可打开的 RenderDoc 捕获 |
| **UE 5.5.4 对照** | 完整 Unreal Engine 5.5.4 Nanite 的概念或实现 | UE 5.5.4 源码、Epic 5.5 文档/发布说明、对应版本的官方演讲 |
| **通用概念** | GPU-driven、BVH、LOD、可见性缓冲等不绑定单一实现的知识 | 论文、课程、官方演讲与经过验证的推导 |

没有标签的项目路径、资源格式、线程布局和位打包描述，默认只能解释为 **038 项目事实**，不能外推成完整 UE Nanite 的固定实现。完整 UE 的内部结构可能随版本变化；涉及常量、CVar、字段布局或算法分支时，必须注明版本和来源。

## 证据状态

| 状态 | 判定标准 | 写作要求 |
|---|---|---|
| **已验证** | 当前仓库代码/二进制可复算，或有可访问的一手版本化来源 | 给出文件、符号、偏移、计算过程或官方链接 |
| **部分验证** | 主结论有代码支持，但仍缺运行帧、跨版本源码或边界样本 | 明确写出已验证部分和缺口，不使用“完整实现”“完全一致” |
| **待验证** | 只有计划、推断、缩略图或二手描述 | 使用“计划”“推断”“待捕获”等措辞，不列入完成项 |
| **已知限制** | 当前实现与目标架构存在可定位差异 | 说明影响范围；不要把未来设计写成当前能力 |

RenderDoc 证据只有在 `.rdc` 文件实际存在、能打开，并记录了帧号、事件、资源和关键字段时才算“已验证”。PNG 缩略图只能证明曾产生过画面，不能替代事件级捕获。

## 当前可信边界

截至本仓库当前版本：

- 阶段 1 的 Hierarchy 大小、节点偏移和 `RawData` 字段布局可由代码与二进制复算。
- 阶段 2 的自定义 `.nanitemesh` 页偏移、Page 6 / Cluster 72 地址推导可复算；这个文件格式不是完整 UE Nanite 的通用磁盘格式。
- 阶段 3-10 已完成代码证据讲解，所有 RenderDoc 清单仍属于待执行验收，不能用页面篇幅或目录名替代运行时证据。
- `015` 已建立资源和 Pass 契约，但 HWRaster 的间接绘制与 Visualization Dispatch 当时仍被注释；`018` 的 PS 无输出、PSO 无 RTV/DSV，因此两者不能列为已产生正确 Nanite 可见结果。
- `019-036` 的 Cluster header 为 8 字节，`037-038` 扩展为 28 字节；两版文件和 shader 不可混用。最终 HWRaster 还存在先读取 index/position、后判断 `VertexID < IndexCount` 的越界风险。
- `ClusterCull.hlsl` 当前是单线程串行扫描候选项，只执行基于投影尺度与 `LODError` 的阈值判断；视锥、HZB、背面锥和实例剔除不属于当前项目的已实现事实。
- `NodeAndClusterCull.hlsl` 当前声明 64 线程但没有使用任何 thread ID，所有 lane 会重复同一循环并竞争相同输出地址；其 t0/t1 只读槽位和 `ClusterCull` / `HWRasterize` 的对应槽位还存在 SRV range 与 UAV descriptor 不匹配。
- 当前项目只有硬件光栅路径；软件光栅分支仍是占位概念。
- 当前可见性缓冲存储 Page/Cluster 标识与深度比较值，不存储 Triangle ID；写入使用 `InterlockedMin`。
- 仓库目前只有 RenderDoc 缩略图，没有可复核的 `.rdc` 捕获，因此所有阶段的逐事件验证仍待完成。
- W/S 会改变 CPU 侧相机，但 GPU 常量更新仍受手动 Mip 状态条件控制；“只移动相机即可持续自动切换 LOD”目前不能列为已验证能力。

## 官方对照入口

- [Epic：Nanite Virtualized Geometry](https://dev.epicgames.com/documentation/en-us/unreal-engine/nanite-virtualized-geometry-in-unreal-engine)
- [Epic：Nanite Technical Details](https://dev.epicgames.com/documentation/en-us/unreal-engine/nanite-technical-details)
- [Epic：Unreal Engine 5.5 Release Notes](https://dev.epicgames.com/documentation/en-us/unreal-engine/unreal-engine-5-5-release-notes)
- [SIGGRAPH 2021：Nanite — A Deep Dive](https://advances.realtimerendering.com/s2021/Karis_Nanite_SIGGRAPH_Advances_2021_final.pdf)

对照官方资料时仍需注意发布日期和引擎版本；概念文档不能自动证明当前仓库已经实现相同功能。

## 站点维护闭环

修改内容后，在 `learning_notes` 目录执行：

```bash
python -m pip install -r requirements.txt
python build_site.py
python check_site.py
```

`build_site.py` 会验证 Markdown 是否进入目录清单，先在临时目录完成构建，再替换 `_site`。`check_site.py` 会检查预期页面、发布后的 Markdown 源文件、本地链接和 HTML 锚点。三张专题 HTML 的源码位于 `site_extras/`，不得只改 `_site/` 中的生成副本。

# Nanite Learning Notes

这个目录用于归档 Nanite 面试学习过程中的阶段讲解、项目映射、RenderDoc 证据和面试表达。内容明确区分“038 项目事实”“UE 5.5.4 对照”和“通用概念”；判定规则见 [CONTENT_SCOPE.md](CONTENT_SCOPE.md)。

学习主计划来自仓库根目录的 `Nanite_Interview_Learning_Plan.md`。这里的文件不是替代主计划，而是把每次实际讲解后的内容沉淀下来，方便复习、提交和追踪进度。

## 文档架构

这个目录分成四类文件，各自职责不同，不能混用：

| 文件 | 职责 | 读取频率 |
|---|---|---|
| [AI_CONTEXT_CARD.md](AI_CONTEXT_CARD.md) | AI 日常协作短规则，保持稳定 | 每次学习前读 |
| [LEARNING_STATE.md](LEARNING_STATE.md) | 当前阶段、当前任务、下一步 | 每次学习前读 |
| [CONTENT_SCOPE.md](CONTENT_SCOPE.md) | 内容边界、证据等级、已知限制与维护规则 | 校对或新增内容时读 |
| [AI_LEARNING_PROTOCOL.md](AI_LEARNING_PROTOCOL.md) | 完整协作协议和设计说明 | 只有改规则时读 |
| [DX12_NANITE_FRAMEWORK.md](DX12_NANITE_FRAMEWORK.md) | DX12 框架、Nanite pass 和 GPU 硬件流程的支撑解释 | 讲到 DX12 / GPU 执行细节时按需读 |
| `stage_xx_*.md` | 每个阶段的讲解、证据、面试表达、追问 | 学到对应阶段时读写 |

根目录文件职责：

| 文件 | 职责 |
|---|---|
| `Nanite_Interview_Learning_Plan.md` | 总学习路线、阶段划分、阶段目标 |
| `038实现虚幻的LOD自动切换逻辑` | 代码讲解、调试和 RenderDoc 验证的最终工程基准 |
| `006-037` 工程目录 | 功能演化过程和阶段对照 |
| PDF / BattleFire / GAMES104 | 理论、文章主线和外部资料 |

当前进度不要写在 README。当前走到哪一步，只看 [LEARNING_STATE.md](LEARNING_STATE.md)。

## 日常入口

每次恢复学习时，默认只读：

```text
1. learning_notes/AI_CONTEXT_CARD.md
2. learning_notes/LEARNING_STATE.md
3. 当前阶段 stage_xx_*.md
```

如果当前问题涉及 DX12 resource、descriptor、barrier、command list、GPU 硬件执行或 RenderDoc pass 解释，再按需读取：

```text
learning_notes/DX12_NANITE_FRAMEWORK.md
```

只有当学习规则本身需要调整时，才读：

```text
learning_notes/AI_LEARNING_PROTOCOL.md
```

## 学习路线

整体推进顺序来自主计划，不在 README 中记录“当前进度”：

| 阶段 | 主题 | 归档文件 |
|---|---|---|
| 阶段 0 | GPU-driven 几何管线与 Nanite 知识体系地图 | [stage_00_gpu_driven_nanite_map.md](stage_00_gpu_driven_nanite_map.md) |
| 阶段 1 | `006-008` BVH / Hierarchy 基础 | [stage_01_bvh_hierarchy_basics.md](stage_01_bvh_hierarchy_basics.md) |
| 阶段 2 | `009-010` 叶子节点与分页数据加载 | [stage_02_leaf_nodes_and_paged_data.md](stage_02_leaf_nodes_and_paged_data.md) |
| 阶段 3 | `011-015` Nanite 最小 DX12 渲染框架 | [stage_03_minimal_dx12_runtime.md](stage_03_minimal_dx12_runtime.md) |
| 阶段 4 | `016-017` 按层遍历与 MipLevel | [stage_04_layer_traversal_and_miplevel.md](stage_04_layer_traversal_and_miplevel.md) |
| 阶段 5 | `018` 硬件光栅化第一个三角形 | [stage_05_first_hardware_raster_triangle.md](stage_05_first_hardware_raster_triangle.md) |
| 阶段 6 | `019-022` ClusterPageData 与 Cluster 读取渲染 | [stage_06_cluster_page_data_rendering.md](stage_06_cluster_page_data_rendering.md) |
| 阶段 7 | `023-025` VisBuffer64 与多 Cluster | [stage_07_visbuffer64_and_multi_cluster.md](stage_07_visbuffer64_and_multi_cluster.md) |
| 阶段 8 | `026-030` LOD、深度与 UE 矩阵对齐 | [stage_08_lod_depth_and_ue_matrices.md](stage_08_lod_depth_and_ue_matrices.md) |
| 阶段 9 | `031-034` VisitNode 与分层 BVH 剔除 | [stage_09_visitnode_layered_bvh_culling.md](stage_09_visitnode_layered_bvh_culling.md) |
| 阶段 10 | `035-038` ClusterCull、硬件光栅内存与自动 LOD | [stage_10_clustercull_hwraster_auto_lod.md](stage_10_clustercull_hwraster_auto_lod.md) |

代码讲解主线：

```text
阶段编号按 006-038 的学习路线推进。
实际代码解释优先基于 038 最终工程。
006-037 只作为“功能如何演化到 038”的对照材料。
```

口径边界：

```text
内部讲解：可以出现 038、阶段编号、目录名、BattleFire、具体文件路径。
面试表达：不出现这些学习脚手架，只讲 Nanite 架构、数据流和可泛化实现理解。
```

## 每阶段推进闭环

每个阶段按同一套结构学习和归档：

```text
1. 阶段定位：它在 Nanite 总管线中的位置
2. 问题动机：为什么需要这个模块
3. 数据流：输入是什么，输出是什么，谁消费输出
4. 项目映射：038 最终实现在哪里，006-037 演化位置在哪里
5. 证据验证：优先用 038 代码 / RenderDoc，再用文章、PDF 和早期目录补背景
6. 面试表达：10 秒版、1 分钟版、3 分钟版
7. 追问清单：3-5 个常见追问和回答方向
8. 归档提交：更新 stage_xx.md 并本地 git commit
```

## 资料使用架构

资料按优先级使用，避免到处抓一把：

```text
L0 学习归档
   -> stage_xx.md / 主计划

L1 项目主线
   -> BattleFire 图形学宝典 / 038 最终工程 / 006-037 演化对照

L2 工程证据
   -> C++ / HLSL / RenderDoc / 程序输出

L3 理论背景
   -> GAMES104 / Karis / Journey / QEM / 其他 PDF
```

原则：

```text
先读归档，再读 BattleFire 和 038 代码；只有要解释演化时才读 006-037，只有概念边界不清楚时才查 PDF。
```

## 网站构建与校验

`*.md` 和 `site_extras/*.html` 是站点源码，`_site/` 是可独立部署的生成结果。不要只手工修改 `_site/`：下一次构建会覆盖这些改动。

建议使用 Python 3.9 或更高版本的隔离环境，并安装锁定版本的依赖：

```bash
cd learning_notes
python -m venv .venv
source .venv/bin/activate                 # Windows: .venv\Scripts\Activate.ps1
python -m pip install -r requirements.txt
python build_site.py
python check_site.py
```

构建器会先在临时目录生成全部页面，成功后才替换 `_site/`。它同时发布 `source/*.md`，因此部署 `_site/` 后“查看源 .md”链接仍然有效。Windows 可运行 `./serve.ps1`，其他平台可运行：

```bash
python -m http.server 8000 --directory _site
```

然后打开 `http://localhost:8000/`。提交内容修改前，至少确保 `build_site.py` 与 `check_site.py` 均成功。

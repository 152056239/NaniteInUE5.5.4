# Nanite Learning Notes

这个目录用于归档 Nanite 面试学习过程中的阶段讲解、项目映射、RenderDoc 证据和面试表达。

学习主计划来自仓库根目录的 `Nanite_Interview_Learning_Plan.md`。这里的文件不是替代主计划，而是把每次实际讲解后的内容沉淀下来，方便复习、提交和追踪进度。

## AI 协作入口

日常学习默认先读短卡：

[AI_CONTEXT_CARD.md](AI_CONTEXT_CARD.md)

当前进度和下一步单独记录在：

[LEARNING_STATE.md](LEARNING_STATE.md)

只有需要调整学习规则、重构流程或解释完整协作方式时，才读完整协议：

[AI_LEARNING_PROTOCOL.md](AI_LEARNING_PROTOCOL.md)

核心原则：

```text
先读归档
只读当前阶段必要材料
讲解标注证据等级
小测驱动补洞
讲完写入 stage_xx.md
每阶段本地提交一次
```

## 归档规则

每个阶段固定产出一份 Markdown：

```text
模块在总管线的位置
-> 为什么需要它
-> 输入是什么
-> 输出是什么
-> 项目实现在哪里
-> RenderDoc 如何验证
-> 面试如何表达
-> 常见追问和项目应对
```

每次学习后更新对应阶段文件。阶段完成时，至少补齐这 4 个交付物：

```text
1. 一张小架构图
2. 一段 1 分钟面试表达
3. 一次 RenderDoc 证据
4. 一个追问清单
```

## 阶段文件

| 阶段 | 文件 | 状态 |
|---|---|---|
| 阶段 0 | [stage_00_gpu_driven_nanite_map.md](stage_00_gpu_driven_nanite_map.md) | 已建立首版 |
| 阶段 1 | [stage_01_bvh_hierarchy_basics.md](stage_01_bvh_hierarchy_basics.md) | 待讲解 |
| 阶段 2 | [stage_02_leaf_nodes_and_paged_data.md](stage_02_leaf_nodes_and_paged_data.md) | 待讲解 |
| 阶段 3 | [stage_03_minimal_dx12_runtime.md](stage_03_minimal_dx12_runtime.md) | 待讲解 |
| 阶段 4 | [stage_04_layer_traversal_and_miplevel.md](stage_04_layer_traversal_and_miplevel.md) | 待讲解 |
| 阶段 5 | [stage_05_first_hardware_raster_triangle.md](stage_05_first_hardware_raster_triangle.md) | 待讲解 |
| 阶段 6 | [stage_06_cluster_page_data_rendering.md](stage_06_cluster_page_data_rendering.md) | 待讲解 |
| 阶段 7 | [stage_07_visbuffer64_and_multi_cluster.md](stage_07_visbuffer64_and_multi_cluster.md) | 待讲解 |
| 阶段 8 | [stage_08_lod_depth_and_ue_matrices.md](stage_08_lod_depth_and_ue_matrices.md) | 待讲解 |
| 阶段 9 | [stage_09_visitnode_layered_bvh_culling.md](stage_09_visitnode_layered_bvh_culling.md) | 待讲解 |
| 阶段 10 | [stage_10_clustercull_hwraster_auto_lod.md](stage_10_clustercull_hwraster_auto_lod.md) | 待讲解 |

## 当前学习入口

当前从阶段 0 开始：

```text
GAMES104 第 22 节
-> PDF 框架认知
-> Nanite 知识体系地图
-> 项目资源和 pass 映射
```

阶段 0 完成后进入阶段 1：`006-008 | BVH / Hierarchy 基础`。

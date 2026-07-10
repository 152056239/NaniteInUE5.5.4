# Learning State

这个文件只记录当前学习进度和下一步。它可以频繁更新。

稳定规则不要写在这里，写入 `AI_CONTEXT_CARD.md` 或 `AI_LEARNING_PROTOCOL.md`。

## 当前状态

```text
当前阶段：阶段 1 - 006-008 | BVH / Hierarchy 基础
当前任务：精读 BattleFire 2-4 页中的 BVH / Hierarchy 片段，并以 038 最终工程代码为主线讲解
支撑阅读：如果 DX12 / GPU 执行链路不清，先读 learning_notes/DX12_NANITE_FRAMEWORK.md 的相关小节
下一阶段：阶段 2 - 009-010 | 叶子节点与分页数据加载
```

## 下一步

```text
1. 读取 learning_notes/stage_01_bvh_hierarchy_basics.md。
2. 读取 Nanite_Interview_Learning_Plan.md 中阶段 1 小段。
3. 如遇到 resource / descriptor / command list / GPU pass 执行问题，查 learning_notes/DX12_NANITE_FRAMEWORK.md 对应小节。
4. 精读 BattleFire 2-4 页里和 BVH / Hierarchy 相关的片段。
5. 代码证据优先读取 038 最终工程中的 1-3 个关键代码 / Shader 文件；006-008 只做演化对照。
6. 按“位置、为什么、输入、输出、项目实现、证据、面试表达、小测”推进阶段 1。
```

## 使用说明

日常恢复上下文时读取：

```text
1. learning_notes/AI_CONTEXT_CARD.md
2. learning_notes/LEARNING_STATE.md
3. 当前阶段 stage_xx.md
```

提交历史用 git 查询，不手写在状态文件中：

```text
git log --oneline -5
```

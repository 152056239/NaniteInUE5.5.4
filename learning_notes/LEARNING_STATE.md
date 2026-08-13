# Learning State

这个文件只记录当前学习进度和下一步。它可以频繁更新。

稳定规则不要写在这里，写入 `AI_CONTEXT_CARD.md` 或 `AI_LEARNING_PROTOCOL.md`。

## 当前状态

```text
当前阶段：阶段 2 - 009-010 | 叶子节点与分页数据加载（证据收口）
当前任务：代码与二进制复算已完成；补采可打开的 RenderDoc .rdc，核对真实帧资源绑定和数据变化
支撑阅读：如果 DX12 / GPU 执行链路不清，先读 learning_notes/DX12_NANITE_FRAMEWORK.md 的相关小节
下一阶段：阶段 3 - 011-015 | Nanite 最小 DX12 运行时
```

## 下一步

```text
1. 读取 learning_notes/stage_02_leaf_nodes_and_paged_data.md 的结论卡、自检结果和 RenderDoc 清单。
2. 在 Windows/DX12 环境生成并保留可打开的 `.rdc`，不要用缩略图替代捕获文件。
3. 核对 `HierarchyBuffer -> MainAndPostNodeAndClusterBatches -> VisibleClustersSWHW -> HWRasterize` 的绑定和关键值。
4. 将帧号、事件名、资源名、关键字段和截图位置回填阶段 2；验证完成后再更新状态。
5. 随后进入阶段 3，读取 learning_notes/stage_03_minimal_dx12_runtime.md。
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

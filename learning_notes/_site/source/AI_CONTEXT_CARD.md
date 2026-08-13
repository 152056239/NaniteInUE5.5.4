# AI Context Card

日常学习只读这张短卡和 `LEARNING_STATE.md`；只有修改学习规则时才读 `AI_LEARNING_PROTOCOL.md`。

## 目标

按 `Nanite_Interview_Learning_Plan.md` 辅助学习 Nanite，做到省 token、不降智、证据清楚、可归档复习。

## 默认读取顺序

```text
1. 当前阶段的 learning_notes/stage_xx_*.md
2. Nanite_Interview_Learning_Plan.md 中当前阶段小段
3. BattleFire 文章中当前阶段相关片段
4. 当前阶段 1-3 个关键源码 / Shader 文件
5. 必要时只查一个 PDF 概念
```

不要每次读完整协议，不要整篇读 PDF，不要扫完整工程目录。

如果当前讲解涉及 DX12 resource、descriptor、root signature、PSO、barrier、fence、command list、RenderDoc pass 或 GPU 硬件执行，按需读取：

```text
learning_notes/DX12_NANITE_FRAMEWORK.md
```

这份文档是 DX12 / GPU 执行词典，不是阶段进度文件；只读当前问题相关小节。

代码讲解主线：

```text
阶段按 006-038 的学习编号推进；
整体代码解释优先基于 038实现虚幻的LOD自动切换逻辑；
早期 006-037 只作为功能演化和差异对照。
```

面试表达口径：

```text
面试表达不出现 038、006-037、阶段编号、BattleFire、教学工程、目录名。
这些词只用于内部讲解、代码定位和学习记录。
面试表达只讲 Nanite 架构、数据流、输入输出、工程取舍和可泛化实现理解。
```

当前阶段和下一步记录在：

```text
learning_notes/LEARNING_STATE.md
```

## 资料优先级

```text
L0 学习归档：stage_xx.md / 主计划
L1 项目主线：BattleFire 文章 / 038 最终工程 / 006-037 演化对照
L2 工程证据：源码 / Shader / RenderDoc / 程序输出
L3 理论背景：GAMES104 / Karis / Journey / QEM / 其他 PDF
```

## 每阶段输出结构

```text
模块位置
为什么需要
输入
输出
项目实现
证据
面试表达
常见追问
小测
```

## 证据等级

```text
[代码证据] 本地源码可见
[RenderDoc证据] 抓帧可见
[文章证据] BattleFire 文章描述
[PDF证据] PDF / 课程支持
[推理] 基于上下文推断
[待验证] 需要后续代码或抓帧确认
```

## 阶段完成标准

```text
更新对应 stage_xx.md
写入结论卡
写入 10 秒 / 1 分钟 / 3 分钟面试表达
记录证据和易错点
本地 git commit
```

## 常用口令

```text
继续阶段 1，按上下文卡来
给我阶段 1 小测
我回答阶段 1 小测：...
把阶段 1 归档并提交
用代码证据验证 ...
用 RenderDoc 证据验证 ...
```

# AI Assisted Nanite Learning Protocol

这个文件定义后续学习 Nanite 计划时，AI 和学习者之间的协作方式。目标是：

```text
省 token
不降智
证据清楚
能沉淀
能复习
能面试表达
```

日常学习不要默认读取本文全文。默认入口是短卡：

```text
learning_notes/AI_CONTEXT_CARD.md
```

只有在调整学习规则、重构协作流程、或短卡不足以解释冲突时，才读取本文全文。

## 1. 总原则

每次只处理一个阶段、一个问题、一个证据窗口。

```text
原始资料很大
   ->
每阶段只取相关片段
   ->
讲解时标注证据来源
   ->
小测暴露理解漏洞
   ->
修正后沉淀到 stage_xx.md
   ->
下次只读归档结论
```

不要一次性重读所有 PDF、所有网页、所有源码。优先读已经归档的阶段笔记，只在不够时再打开原始材料。

## 2. 资料优先级

### L0 - 学习归档

```text
learning_notes/stage_xx_*.md
learning_notes/README.md
Nanite_Interview_Learning_Plan.md
```

用途：

```text
下次对话的最小上下文。
优先读取。
如果归档已经能回答，就不要重新读大资料。
```

### L1 - 项目主线

```text
BattleFire 图形学宝典：使用D3D手搓Nanite
本地 006-038 阶段工程
```

用途：

```text
解释这个仓库为什么这样分阶段。
对齐每个阶段的代码、资源和 pass。
```

### L2 - 工程证据

```text
关键 C++ 文件
关键 HLSL 文件
RenderDoc 抓帧
程序输出
```

用途：

```text
验证输入、输出、buffer、pass 顺序、资源绑定。
```

### L3 - 理论背景

```text
GAMES104
Karis_Nanite_SIGGRAPH_Advances_2021_final.pdf
Journey_to_Nanite.pdf
Quadric Error Metrics.pdf
Nanite - Multiresolution structures...
Nanite+GPU+Driven+Materials.pdf
```

用途：

```text
补设计动机、论文术语、面试权威表达。
只查当前概念，不整篇摘要。
```

## 3. 每阶段固定流程

每个阶段最多三轮。

### 第 1 轮：建立理解

AI 做：

```text
1. 读取本阶段 stage_xx.md
2. 读取主计划中对应阶段的小段
3. 读取 BattleFire 对应页的相关片段
4. 读取本地 1-3 个关键源码文件
5. 必要时读取一个 PDF 概念
6. 给出阶段讲解和小测
```

输出结构：

```text
模块在总管线的位置
为什么需要它
输入是什么
输出是什么
项目实现在哪里
RenderDoc 如何验证
面试如何表达
常见追问
小测
```

### 第 2 轮：纠错深化

学习者做：

```text
回答小测。
哪里不懂就短问。
```

AI 做：

```text
1. 判断回答是否准确
2. 标出误区
3. 只补漏洞，不重复已掌握内容
4. 必要时补代码或 RenderDoc 证据
```

### 第 3 轮：归档提交

AI 做：

```text
1. 更新对应 stage_xx.md
2. 写入阶段结论卡
3. 写入 10 秒 / 1 分钟 / 3 分钟面试表达
4. 写入 RenderDoc 或代码证据
5. git commit
```

## 4. 阶段结论卡模板

每个阶段完成时，`stage_xx.md` 至少要补齐：

```text
## 本阶段结论卡

一句话：
输入：
输出：
核心资源：
核心 pass：
项目文件：
RenderDoc 证据：
UE5 完整 Nanite 差异：
面试 10 秒版：
面试 1 分钟版：
面试 3 分钟版：
常见追问：
我当前容易错的点：
```

这张卡是以后复习和恢复上下文的最小单元。

## 5. 证据等级

AI 讲解关键结论时，应尽量标注来源：

```text
[代码证据]       本地源码里能看到
[RenderDoc证据]  抓帧里能看到
[文章证据]       BattleFire 文章里这么描述
[PDF证据]        Karis / Journey / QEM 等资料支持
[推理]           根据上下文推出来，但还没直接验证
[待验证]         当前不能确定，后续用代码或 RenderDoc 查
```

示例：

```text
HierarchyBuffer 更像目录，不是几何正文。

[文章证据] BattleFire 文章描述 leaf child 会指向若干 Cluster，并能解码分页和 Cluster 范围。
[代码证据] 后续看 010 / 038 的 Nanite.cpp，确认节点如何关联 ClusterPageData。
[推理] 因此 BVH 节点主要保存引用、包围和误差信息，而不是完整顶点索引。
```

## 6. Token 节省规则

### 规则 1：一轮只学一个阶段

不要把阶段 0-10 混在一轮里讲。

### 规则 2：先读归档

每次先读 `learning_notes/stage_xx_*.md`，只有不够时再读文章、源码、PDF。

### 规则 3：只读关键文件

例如阶段 1 只读：

```text
007单线程遍历BVH的所有节点/Nanite.cpp
008通过数据画出NaniteMesh的BVH树/Nanite.cpp
必要时对照 038/Res/Shader/NodeAndClusterCull.hlsl
```

不要扫完整目录。

### 规则 4：PDF 只查概念

例如只查：

```text
Cluster Group
screen-space error
Visibility Buffer
Software Rasterizer
```

不要整篇摘要。

### 规则 5：网页只抽当前阶段片段

BattleFire 文章一次只读当前阶段相关页，不把 1-9 页全文放进上下文。

### 规则 6：讲完就归档

最终结论写入 `stage_xx.md`，下次直接读归档。

### 规则 7：小测驱动补洞

AI 不重复讲学习者已经会的内容，只针对小测答案里的漏洞补充。

### 规则 8：每阶段一个提交

阶段完成后本地提交一次：

```text
git commit -m "Document stage X ..."
```

## 7. 学习者推荐口令

### 继续某阶段

```text
继续阶段 1，按省 token 协议来
```

### 只解释一个概念

```text
解释 BVH child 和 leaf child，按证据等级讲
```

### 做小测

```text
给我阶段 1 小测
```

### 批改回答

```text
我回答阶段 1 小测：
1. ...
2. ...
```

### 归档并提交

```text
把阶段 1 归档并提交
```

### 查证据

```text
用代码证据验证 HierarchyBuffer 和 ClusterPageData 的关系
```

```text
用 RenderDoc 证据验证 038 的 pass 顺序
```

## 8. AI 每次应该怎么做

当学习者说“继续阶段 X”时，AI 默认执行：

```text
1. 读 learning_notes/stage_xx_*.md
2. 读 Nanite_Interview_Learning_Plan.md 中对应阶段
3. 只读本阶段必要的 BattleFire 片段
4. 只读本阶段关键源码
5. 给出结构化讲解
6. 给出小测
7. 等学习者回答后再补洞
```

当学习者说“归档并提交”时，AI 默认执行：

```text
1. 更新对应 stage_xx.md
2. git diff 自检
3. git commit
4. 回报提交 hash
```

## 9. 当前下一步

当前最优下一步：

```text
1. 读取 BattleFire 文章 1-9 页标题，建立文章页码 -> 本地阶段编号映射。
2. 把映射写入 stage_00。
3. 提交映射。
4. 进入阶段 1：006-008 | BVH / Hierarchy 基础。
```

阶段 1 需要读取的最小材料：

```text
learning_notes/stage_01_bvh_hierarchy_basics.md
Nanite_Interview_Learning_Plan.md 中阶段 1 小段
BattleFire 的 BVH 数据相关片段
007单线程遍历BVH的所有节点/Nanite.cpp
008通过数据画出NaniteMesh的BVH树/Nanite.cpp
必要时对照 038实现虚幻的LOD自动切换逻辑/Res/Shader/NodeAndClusterCull.hlsl
```

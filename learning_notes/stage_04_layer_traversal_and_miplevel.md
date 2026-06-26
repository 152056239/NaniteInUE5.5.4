# 阶段 4 - 016-017 | 按层遍历与 MipLevel

状态：待讲解。

## 模块定位

```text
开始把层级结构用于运行时分层选择。
```

## 为什么需要它

Nanite 不是一次性把层级全部展开，而是从粗到细逐步推进。`MipLevel` 在本项目中可以作为理解几何粗细层级的调试入口，为后续自动 LOD 判断打基础。

## 输入

```text
NaniteMesh / Hierarchy
层级节点的 MipLevel 或粗细信息
```

## 输出

```text
按层观察或遍历 NaniteMesh 的能力
```

## 项目实现

```text
016按层遍历NaniteMesh/Nanite.cpp
017打印出所有叶子节点的MipLevel/Nanite.cpp
```

后续对照：

```text
038实现虚幻的LOD自动切换逻辑/App.cpp
```

## 小架构图

```text
Root
 |
Level 0 粗层
 |
Level 1
 |
Level N 细层 / leaf
```

## RenderDoc 验证

待补充：

```text
抓帧看是否有多轮 dispatch 或层级遍历相关 pass。
对照 CPU 日志输出确认当前层级或 MipLevel 信息。
```

## 1 分钟面试表达

```text
按层遍历的意义是把 Nanite 的选择过程拆成从粗到细的多轮处理。后面自动 LOD 只是把手动或打印式的层级观察，变成基于相机、投影和屏幕误差的自动判断。本项目 016-017 阶段用 MipLevel 帮助观察层级粗细，但这里的 MipLevel 不应该简单理解成贴图 mip。
```

## 常见追问

1. 为什么 Nanite 要从粗到细选择？
2. 本项目的 MipLevel 和贴图 mip 有什么区别？
3. 按层遍历和自动 LOD 的关系是什么？
4. 为什么不能直接选择最细层？
5. 016-017 阶段和 031-034 的 GPU 分层遍历有什么关系？

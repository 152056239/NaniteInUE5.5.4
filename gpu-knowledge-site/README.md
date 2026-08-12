# GPU 架构知识地图（渲染 + AI）

一套关于 GPU 架构的静态网页笔记，从图形渲染和 AI 计算两个视角打通硬件底层。
所有页面都是自包含 HTML（内联 CSS，无外部依赖、无构建步骤），双击即可打开。

## 目录结构

```
gpu-knowledge-site/
├── index.html                # 全局总入口：GPU 架构知识地图（渲染 + AI）
├── thread-architecture.html  # GPU Compute 线程架构手册（SM / Warp / Occupancy）
├── register.html             # GPU Register 寄存器详解
├── shared-memory.html        # GPU Shared Memory 详解（Bank / 冲突 / AoS→SoA）
├── cache-l1l2.html           # GPU L1/L2 Cache 详解
├── vram-bandwidth.html       # GPU VRAM 显存带宽详解
└── host-network.html         # GPU Host 互联详解（PCIe / NVLink / NVSwitch）
```

## 页面说明

| 文件 | 主题 | 关键词 |
|---|---|---|
| `index.html` | 全系列总目录与知识地图 | 渲染管线、AI 计算映射、GPU 代际演进、内存层级金字塔 |
| `thread-architecture.html` | 线程架构 | SM 调度、Warp、Register、Occupancy、D3D12/HLSL、Turing 基准 |
| `register.html` | 寄存器 | 64K×32bit/SM、操作数与线程状态、Spill |
| `shared-memory.html` | 共享内存 | 32 Banks × 32bit、冲突公式 gcd(S,32)、广播、AoS→SoA、Padding |
| `cache-l1l2.html` | L1/L2 缓存 | L1 与 Shared 统一池、L2 全芯片共享、缓存线、预取、DCC |
| `vram-bandwidth.html` | 显存带宽 | GDDR6X/HBM2e/HBM3、容量与带宽、格式选型 |
| `host-network.html` | 主机与互联 | PCIe、NVLink/NVSwitch、GPU Direct/RDMA、AllReduce、通信计算重叠 |

## 阅读方式

**直接打开：** 双击 `index.html`，从总地图进入，点击内存金字塔的「深读 →」跳到对应专题页。

**本地预览（可选）：** 若想要带热重载的本地服务器，

```bash
# Python
python -m http.server 8000

# 或 Node
npx serve .
```

然后浏览器访问 `http://localhost:8000`。

## 导航关系

- `index.html` 是全局入口，内存金字塔区块链接到全部 6 个专题页
- 各专题页底部「延伸阅读 / 相关专题」区块可互跳，并返回 `index.html` 总目录
- 建议阅读顺序：`index` → `thread-architecture` → `register` → `shared-memory` → `cache-l1l2` → `vram-bandwidth` → `host-network`

## 技术说明

- 纯静态 HTML，每页样式内联，无 JS 框架依赖
- 文件名采用英文短名，避免 URL 中文编码问题
- 基准架构为 NVIDIA Turing，并多代对比（Fermi → Hopper → Vera Rubin）

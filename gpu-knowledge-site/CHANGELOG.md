# 变更记录

## Unreleased

- 新增「数值格式与精度」专题（`precision-formats.html`），覆盖 FP32/FP16/BF16/FP8 E4M3/E5M2、INT8/INT4、NF4、FP4 E2M1 的位分布、偏置值、数值范围、相对精度与 GPU 架构代际。
- 明确三处易错边界：INT4 自 Turing（SM7.5）起即有 Tensor Core 硬件单元（区别于 LLM 权重的软件反量化）；NF4 是分位数量化而非严格“对数间隔”；FP4 E2M1 最大幅值为 ±6 而非 ±3。
- 首页专题入口、README 页面表与 `ai-kernels.html` 深入阅读链接同步更新。

## 2.0.0 — 2026-08-13

### 技术正确性

- 修正 Turing 最大常驻 Warp、Occupancy 计算、寄存器 Spill/Local Memory、HLSL→DXIL→目标 ISA 的编译边界。
- 修正 NVIDIA 全局内存合并事务、L1/Shared 演进、L2 persisting access 适用代际与“提示而非锁定”的语义。
- 修正 Shared Memory Bank/吞吐的过度固定结论、D3D12 groupshared 上限和跨代容量口径。
- 统一 PCIe/NVLink/NVSwitch 的单向/双向、每 link/每 GPU 口径，修正 RTX 4090 PCIe 代际和 Ring AllReduce 示例。
- 修正 A100/H100/B200 的形态、容量与带宽口径，删除缺少配置的 Token/s、压缩率和训练加速倍数。
- 修正 RDNA 2 LDS Bank、Ray Accelerator、Wave32 与 Occupancy/发散的过度推论。

### 内容完整性

- 新增同步/内存模型/虚拟内存、图形光追、AI Kernel、编译与性能实验、现代跨厂商架构、UE 5.5.4 Nanite 六个专题。
- 首页增加全部专题入口与统一阅读顺序。
- Nanite 内容区分 Epic 公开架构、本地 UE 5.5.4 版本事实和仓库教学原型。

### 可持续性

- 新增页面/事实单一注册表、全站移动导航、复核状态、适用范围和关键事实提示。
- 新增内容政策、贡献流程、保留权利许可、变更记录和 robots 配置。
- 新增零依赖静态检查与 GitHub Actions 门禁，覆盖页面注册、元数据、重复 ID、本地链接、锚点和事实引用。
- 事实门禁进一步校验页面可见值与注册值一致，并检查主要 HTML 结构标签的闭合与嵌套。
- 增强跳转正文、键盘 Tab、外链安全属性和 reduced-motion 支持。

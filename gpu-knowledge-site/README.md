# GPU 架构知识地图

一套以“可验证、可维护、显式版本边界”为原则的 GPU 架构静态知识站，覆盖实时图形、通用计算、AI、内存系统、多 GPU 互连、编译分析与 UE 5.5.4 Nanite。

当前内容版本：`2.0.0`
最后全站技术复核：`2026-08-13`

## 当前范围

- 15 个 HTML 页面：1 个总地图 + 14 个专题。
- 以 D3D12/HLSL、CUDA、PC/数据中心 GPU 为主，AMD、Intel、Apple 的差异显式标注。
- 产品数字绑定完整 SKU、方向/聚合口径、官方来源和复核日期；不把营销倍数当通用结论。
- 纯静态站点，无第三方运行时依赖；共享 `styles.css`、`site-data.js` 和 `site.js`。
- 不承诺每种移动 GPU、OpenGL/OpenCL、每代 ISA 或所有 UE 内部实现均已覆盖；未覆盖项不能从相近架构外推。

## 页面目录

| 页面 | 内容 |
|---|---|
| `index.html` | 全站入口、工作负载地图、代际、术语、纠错和专题导航 |
| `thread-architecture.html` | ThreadGroup、Warp/Wave、发散、调度与 Occupancy |
| `register.html` | GPR、活跃区间、目标 ISA、Local Memory 与 Spill |
| `shared-memory.html` | Shared/LDS、Bank、冲突、Tiling 与容量约束 |
| `cache-l1l2.html` | L1/L2、sector、合并访问与 persisting access |
| `vram-bandwidth.html` | GDDR/HBM、带宽账本、纹理与模型内存 |
| `host-network.html` | PCIe、NVLink/NVSwitch、C2C、RDMA 与 Collective |
| `memory-model.html` | Barrier、可见性、作用域、虚拟内存、驻留与迁移 |
| `graphics-raytracing.html` | 光栅、Quad、Early-Z、BLAS/TLAS 与 DXR |
| `ai-kernels.html` | GEMM、Attention、KV Cache、低精度与量化 |
| `precision-formats.html` | FP32/FP16/BF16/FP8/INT8/INT4/NF4/FP4 的位分布、范围、精度与架构支持 |
| `compiler-profiling.html` | DXIL/PTX/SPIR-V、目标 ISA、Profiler 和性能实验 |
| `gcn-rdna.html` | AMD GCN / RDNA 2 的执行与内存组织 |
| `modern-architectures.html` | NVIDIA / AMD / Intel / Apple 的现代能力映射 |
| `nanite-gpu-workflow.html` | UE 5.5.4 语境下的 Nanite 数据与 GPU Pass |

## 本地阅读

直接打开 `index.html` 即可阅读。使用本地 HTTP 服务能获得更接近部署环境的 URL 行为：

```bash
cd gpu-knowledge-site
python3 -m http.server 8000
```

然后访问 `http://localhost:8000/`。

## 自动检查

```bash
python3 gpu-knowledge-site/check_site.py
```

检查内容包括：

- 页面注册表与实际 HTML 是否一致；
- 必需元数据、共享 CSS/JS、`main` 与页面标题；
- 重复 ID、本地链接和页内锚点；
- `data-fact` 是否存在于统一事实注册表、是否被页面使用、可见数字是否与注册值一致；
- 事实来源、复核日期与页面复核日期格式；
- 关键结构标签的闭合/嵌套、外链安全属性、超过 100% 的内联宽度和少量已知错误模式。

可选的外链探测会受防爬、区域网络和限流影响，只把明确的 404/410 视为失败：

```bash
python3 gpu-knowledge-site/check_site.py --external
```

仓库根目录的 GitHub Actions 工作流会在站点文件变更时运行离线检查；也可手动触发，并在每月 1 日定时探测外部引用。外链探测只把明确的 404/410 视为失败，网络阻断和限流保留为警告。

## 单一事实源

`site-data.js` 同时提供：

- 全站页面注册表与移动导航；
- 内容版本和全站复核日期；
- 少量跨页面、高风险、应保持一致的架构/产品事实。

HTML 通过 `data-fact="事实 ID"` 引用注册事实。浏览器显示适用范围和复核日期，`check_site.py` 验证引用完整性以及页面可见值与注册值一致。正文解释仍保留在各页面；事实注册表不是百科数据库，不收录所有数字。

## 内容维护

修改前先阅读：

- `CONTENT_POLICY.md`：证据等级、数字口径、版本与复核政策；
- `CONTRIBUTING.md`：新增页面、事实和运行检查的流程；
- `CHANGELOG.md`：面向读者的内容版本变化。

稳定规范至少每 6 个月抽查；当前产品、软件工具、驱动/API 能力和“最新架构”至少每季度复核，重大版本发布后提前复核。只在实际核查相关来源与结论后更新 `last-reviewed`，不能把批量改日期当作技术复核。

## 部署注意

- 上线后再按真实域名生成 canonical URL 和 `sitemap.xml`；本仓库不猜测部署域名。
- 建议服务器发送 CSP、`X-Content-Type-Options: nosniff`、`Referrer-Policy` 等响应头。
- `robots.txt` 允许索引；若部署为内部站点，应在服务器/身份层覆盖，而不是只依赖 robots。
- 外部官方文档可能更新或重定向，季度复核时运行 `--external` 并人工确认内容仍支持对应结论。

## 许可

除非单独标注，站点原创内容采用仓库内 `LICENSE.md` 的保留权利条款。引用、产品名和链接内容归各自权利人所有。

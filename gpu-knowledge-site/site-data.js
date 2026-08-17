/* Single source of truth for page navigation and reviewed architecture facts.
 * Keep this file valid JSON after the `window.GPU_SITE_DATA =` prefix so
 * check_site.py can parse the same data used by the browser. */
window.GPU_SITE_DATA = {
  "site": {
    "title": "GPU 架构知识地图",
    "scope": "以 PC/数据中心 GPU、D3D12/HLSL 与 CUDA 为主；跨厂商结论会显式标注适用范围",
    "lastReviewed": "2026-08-13",
    "contentVersion": "2.0.0"
  },
  "layers": [
    {"id":"L0","title":"入口与总览","desc":"从一条工作负载看整颗 GPU 的端到端路径","tag":"总地图"},
    {"id":"L1","title":"应用与工作负载","desc":"渲染、AI、数值格式与 Nanite 工作流","tag":"应用"},
    {"id":"L2","title":"编程模型与同步","desc":"Dispatch / ThreadGroup / Warp / Lane 与同步语义","tag":"编程模型"},
    {"id":"L3","title":"编译栈与性能方法","desc":"DXIL/PTX/SPIR-V、Profiler 与可证伪实验","tag":"编译与方法"},
    {"id":"L4","title":"执行组织与跨厂商","desc":"SM / CU / Xe-core 及跨厂商执行单元","tag":"执行"},
    {"id":"L5","title":"存储层级","desc":"寄存器 → Shared → L1/L2 → VRAM","tag":"存储"},
    {"id":"L6","title":"系统与互连","desc":"主机、PCIe/NVLink 与多 GPU 系统","tag":"系统"}
  ],
  "pages": [
    {"file":"index.html","title":"知识地图","group":"入口","layer":"L0","status":"reviewed"},
    {"file":"thread-architecture.html","title":"线程与 Occupancy","group":"执行与存储","layer":"L2","status":"reviewed"},
    {"file":"register.html","title":"寄存器与 Spill","group":"执行与存储","layer":"L5","status":"reviewed"},
    {"file":"shared-memory.html","title":"Shared Memory / LDS","group":"执行与存储","layer":"L5","status":"reviewed"},
    {"file":"cache-l1l2.html","title":"L1 / L2 Cache","group":"执行与存储","layer":"L5","status":"reviewed"},
    {"file":"vram-bandwidth.html","title":"VRAM 与带宽","group":"执行与存储","layer":"L5","status":"reviewed"},
    {"file":"host-network.html","title":"主机与多 GPU 互连","group":"系统","layer":"L6","status":"reviewed"},
    {"file":"memory-model.html","title":"同步、内存模型与虚拟内存","group":"系统","layer":"L2","status":"reviewed"},
    {"file":"graphics-raytracing.html","title":"图形流水线与光追","group":"图形与 AI","layer":"L1","status":"reviewed"},
    {"file":"ai-kernels.html","title":"AI Kernel、精度与量化","group":"图形与 AI","layer":"L1","status":"reviewed"},
    {"file":"precision-formats.html","title":"数值格式与精度","group":"图形与 AI","layer":"L1","status":"reviewed"},
    {"file":"compiler-profiling.html","title":"编译栈与性能实验","group":"方法","layer":"L3","status":"reviewed"},
    {"file":"nanite-gpu-workflow.html","title":"Nanite GPU 工作流","group":"方法","layer":"L1","status":"reviewed"},
    {"file":"gcn-rdna.html","title":"AMD GCN / RDNA 2","group":"跨厂商","layer":"L4","status":"reviewed"},
    {"file":"modern-architectures.html","title":"现代 NVIDIA / AMD / Intel / Apple","group":"跨厂商","layer":"L4","status":"reviewed"}
  ],
  "facts": {
    "nvidia.cc75.max_warps_sm": {"value":32,"unit":"warps/SM","scope":"NVIDIA Compute Capability 7.5","source":"https://docs.nvidia.com/cuda/cuda-programming-guide/05-appendices/compute-capabilities.html","verified":"2026-08-13"},
    "nvidia.cc75.max_blocks_sm": {"value":16,"unit":"blocks/SM","scope":"NVIDIA Compute Capability 7.5","source":"https://docs.nvidia.com/cuda/cuda-c-programming-guide/05-appendices/compute-capabilities.html","verified":"2026-08-17"},
    "nvidia.cc75.max_shared_sm": {"value":64,"unit":"KiB/SM","scope":"NVIDIA Compute Capability 7.5","source":"https://docs.nvidia.com/cuda/cuda-programming-guide/05-appendices/compute-capabilities.html","verified":"2026-08-13"},
    "nvidia.cc80.max_warps_sm": {"value":64,"unit":"warps/SM","scope":"NVIDIA Compute Capability 8.0","source":"https://docs.nvidia.com/cuda/cuda-programming-guide/05-appendices/compute-capabilities.html","verified":"2026-08-13"},
    "nvidia.cc80.max_blocks_sm": {"value":32,"unit":"blocks/SM","scope":"NVIDIA Compute Capability 8.0","source":"https://docs.nvidia.com/cuda/cuda-c-programming-guide/05-appendices/compute-capabilities.html","verified":"2026-08-17"},
    "nvidia.cc80.max_shared_sm": {"value":164,"unit":"KiB/SM","scope":"NVIDIA Compute Capability 8.0","source":"https://docs.nvidia.com/cuda/cuda-programming-guide/05-appendices/compute-capabilities.html","verified":"2026-08-13"},
    "nvidia.cc86.max_warps_sm": {"value":48,"unit":"warps/SM","scope":"NVIDIA Compute Capability 8.6","source":"https://docs.nvidia.com/cuda/cuda-programming-guide/05-appendices/compute-capabilities.html","verified":"2026-08-13"},
    "nvidia.cc86.max_blocks_sm": {"value":16,"unit":"blocks/SM","scope":"NVIDIA Compute Capability 8.6","source":"https://docs.nvidia.com/cuda/cuda-c-programming-guide/05-appendices/compute-capabilities.html","verified":"2026-08-17"},
    "nvidia.cc86.max_shared_sm": {"value":100,"unit":"KiB/SM","scope":"NVIDIA Compute Capability 8.6","source":"https://docs.nvidia.com/cuda/cuda-programming-guide/05-appendices/compute-capabilities.html","verified":"2026-08-13"},
    "nvidia.cc89.max_warps_sm": {"value":48,"unit":"warps/SM","scope":"NVIDIA Compute Capability 8.9","source":"https://docs.nvidia.com/cuda/cuda-programming-guide/05-appendices/compute-capabilities.html","verified":"2026-08-13"},
    "nvidia.cc89.max_blocks_sm": {"value":24,"unit":"blocks/SM","scope":"NVIDIA Compute Capability 8.9","source":"https://docs.nvidia.com/cuda/cuda-c-programming-guide/05-appendices/compute-capabilities.html","verified":"2026-08-17"},
    "nvidia.cc89.max_shared_sm": {"value":100,"unit":"KiB/SM","scope":"NVIDIA Compute Capability 8.9","source":"https://docs.nvidia.com/cuda/cuda-programming-guide/05-appendices/compute-capabilities.html","verified":"2026-08-13"},
    "nvidia.cc90.max_warps_sm": {"value":64,"unit":"warps/SM","scope":"NVIDIA Compute Capability 9.0","source":"https://docs.nvidia.com/cuda/cuda-programming-guide/05-appendices/compute-capabilities.html","verified":"2026-08-13"},
    "nvidia.cc90.max_blocks_sm": {"value":32,"unit":"blocks/SM","scope":"NVIDIA Compute Capability 9.0","source":"https://docs.nvidia.com/cuda/cuda-c-programming-guide/05-appendices/compute-capabilities.html","verified":"2026-08-17"},
    "nvidia.cc90.max_shared_sm": {"value":228,"unit":"KiB/SM","scope":"NVIDIA Compute Capability 9.0","source":"https://docs.nvidia.com/cuda/cuda-programming-guide/05-appendices/compute-capabilities.html","verified":"2026-08-13"},
    "nvidia.cc100.max_warps_sm": {"value":64,"unit":"warps/SM","scope":"NVIDIA Compute Capability 10.0","source":"https://docs.nvidia.com/cuda/cuda-programming-guide/05-appendices/compute-capabilities.html","verified":"2026-08-13"},
    "nvidia.cc100.max_blocks_sm": {"value":32,"unit":"blocks/SM","scope":"NVIDIA Compute Capability 10.x","source":"https://docs.nvidia.com/cuda/cuda-c-programming-guide/05-appendices/compute-capabilities.html","verified":"2026-08-17"},
    "nvidia.cc100.max_shared_sm": {"value":228,"unit":"KiB/SM","scope":"NVIDIA Compute Capability 10.x","source":"https://docs.nvidia.com/cuda/cuda-programming-guide/05-appendices/compute-capabilities.html","verified":"2026-08-13"},
    "nvidia.cc12x.max_warps_sm": {"value":48,"unit":"warps/SM","scope":"NVIDIA Compute Capability 12.x","source":"https://docs.nvidia.com/cuda/cuda-programming-guide/05-appendices/compute-capabilities.html","verified":"2026-08-13"},
    "nvidia.cc12x.max_blocks_sm": {"value":32,"unit":"blocks/SM","scope":"NVIDIA Compute Capability 12.x","source":"https://docs.nvidia.com/cuda/cuda-c-programming-guide/05-appendices/compute-capabilities.html","verified":"2026-08-17"},
    "nvidia.cc12x.max_shared_sm": {"value":100,"unit":"KiB/SM","scope":"NVIDIA Compute Capability 12.x","source":"https://docs.nvidia.com/cuda/cuda-programming-guide/05-appendices/compute-capabilities.html","verified":"2026-08-13"},
    "nvidia.cc6plus.coalescing_unit": {"value":32,"unit":"bytes/transaction","scope":"Typical global-memory coalescing for Compute Capability 6.0+","source":"https://docs.nvidia.com/cuda/cuda-c-best-practices-guide/index.html#coalesced-access-to-global-memory","verified":"2026-08-13"},
    "nvidia.l2_persisting.min_cc": {"value":"8.0","unit":"compute capability","scope":"CUDA persisting L2 access policy","source":"https://docs.nvidia.com/cuda/cuda-programming-guide/04-special-topics/l2-cache-control.html","verified":"2026-08-13"},
    "nvidia.h100.nvlink_bidir": {"value":900,"unit":"GB/s/GPU bidirectional aggregate","scope":"H100 SXM","source":"https://www.nvidia.com/en-us/data-center/h100/","verified":"2026-08-13"},
    "nvidia.b200.memory": {"value":180,"unit":"GB HBM3e/GPU","scope":"Current HGX B200 configuration","source":"https://docs.nvidia.com/enterprise-reference-architectures/hgx-ai-factory/latest/components.html","verified":"2026-08-13"},
    "nvidia.rtx4090.pcie": {"value":"4.0","unit":"PCIe generation","scope":"GeForce RTX 4090","source":"https://www.nvidia.com/en-us/geforce/graphics-cards/40-series/rtx-4090/","verified":"2026-08-13"},
    "hlsl.groupshared.max": {"value":32,"unit":"KiB/thread-group","scope":"HLSL compute shader groupshared","source":"https://learn.microsoft.com/en-us/windows/win32/direct3dhlsl/sm5-attributes-groupshared","verified":"2026-08-13"},
    "amd.rdna2.lds_banks": {"value":64,"unit":"banks/CU","scope":"AMD RDNA 2 LDS","source":"https://rocm.docs.amd.com/projects/HIP/en/develop/understand/hardware_implementation.html","verified":"2026-08-13"}
  }
};

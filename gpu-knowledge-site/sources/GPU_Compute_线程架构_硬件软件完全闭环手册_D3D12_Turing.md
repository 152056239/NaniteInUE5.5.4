<!-- 正文源：本文件是 thread-architecture.html 的 <main> 正文唯一真源，由 sync_md_to_html.py 渲染后注入页面外壳。
     标题用 Markdown（带 {#id} 锚点与侧边栏一致），正文段落/列表/代码用 Markdown，
     图表/卡片/表格/引用块等依赖 CSS 结构的组件用原始 HTML 原样保留。 -->

<section class="hero" id="top">
<h1>GPU Compute 线程架构手册</h1>
<div class="meta">
  <span class="badge badge-blue">D3D12</span>
  <span class="badge badge-green">NVIDIA Turing</span>
  <span class="badge badge-blue">SM 6.0+</span>
  <span class="badge badge-green">多代架构寄存器对比</span>
</div>
<blockquote class="note">
  <strong>定位：</strong>先讲 HLSL 能依赖的程序语义，再讲 NVIDIA Turing 的实际执行方式。这样写 Shader 时不会把“正确性规则”和“性能实现细节”混在一起。<br>
  <strong>核订范围：</strong>系统值与 API 限制依据 Microsoft 文档；Turing 常量与调度依据 NVIDIA 官方指南。文末列出逐项来源。不同 GPU、驱动和 Shader Model 可能采用不同 Wave 大小与资源限制，不能把 Turing 常量当成 D3D12 通用保证。
</blockquote>
</section>

## 先读：一张图讲清四个系统值 {#sec-start}

<blockquote class="important"><strong>先不要想 SM、Warp、Lane。</strong>把这四个名字背下来就够了——它们就是你作为"一条线程"的四种身份。写 Shader 时先算对坐标，后面再学怎么跑得快。</blockquote>

### 一、建直觉：图像分块处理

最自然的场景：你要对一张 1024×768 的图像做处理。每次 16×16 像素编成一个"工作组"，组内每个线程处理一个像素：

<div class="gpu-diagram">
  <div class="gpu-diagram-title">整张图 = 64×48 个 Tile（每组 16×16 线程）</div>

  <div class="tile-demo">
    <div class="tile-outer">
      <div class="tile-outer-label">Dispatch(64, 48, 1) — 水平 64 列 Tile × 垂直 48 行 Tile</div>
      <div class="tile-row"><div class="tile-cell">(0,0)</div><div class="tile-cell">(1,0)</div><div class="tile-cell">(2,0)</div><div class="tile-cell col-dim">...</div><div class="tile-cell highlight">(21,0)</div><div class="tile-cell col-dim">...</div><div class="tile-cell">(63,0)</div></div>
      <div class="tile-row"><div class="tile-cell">(0,1)</div><div class="tile-cell">(1,1)</div><div class="tile-cell">(2,1)</div><div class="tile-cell col-dim">...</div><div class="tile-cell">(21,1)</div><div class="tile-cell col-dim">...</div><div class="tile-cell">(63,1)</div></div>
      <div class="tile-row"><div class="tile-cell col-dim">⋮</div><div class="tile-cell col-dim">⋮</div><div class="tile-cell col-dim">⋮</div><div class="tile-cell col-dim">...</div><div class="tile-cell col-dim">⋮</div><div class="tile-cell col-dim">...</div><div class="tile-cell col-dim">⋮</div></div>
      <div class="tile-row"><div class="tile-cell">(0,13)</div><div class="tile-cell">(1,13)</div><div class="tile-cell">(2,13)</div><div class="tile-cell col-dim">...</div><div class="tile-cell highlight" style="background:rgba(71,123,59,.18);border-color:rgba(71,123,59,.5);color:var(--green)">(21,13)</div><div class="tile-cell col-dim">...</div><div class="tile-cell">(63,13)</div></div>
      <div class="tile-row"><div class="tile-cell col-dim">⋮</div><div class="tile-cell col-dim">⋮</div><div class="tile-cell col-dim">⋮</div><div class="tile-cell col-dim">...</div><div class="tile-cell col-dim">⋮</div><div class="tile-cell col-dim">...</div><div class="tile-cell col-dim">⋮</div></div>
      <div class="tile-row"><div class="tile-cell">(0,47)</div><div class="tile-cell">(1,47)</div><div class="tile-cell">(2,47)</div><div class="tile-cell col-dim">...</div><div class="tile-cell">(21,47)</div><div class="tile-cell col-dim">...</div><div class="tile-cell">(63,47)</div></div>
    </div>

    <div class="tile-interior-wrap">
      <span class="tile-arrow">↘</span>
      <div class="tile-interior">
        <div class="tile-interior-label">Tile (21,13) 内部 — 16×16 个线程，每个负责 1 像素</div>
        <div class="pixel-row"><div class="pixel-cell ghost"></div><div class="pixel-cell col-head">0</div><div class="pixel-cell col-head">1</div><div class="pixel-cell col-head">...</div><div class="pixel-cell col-head">6</div><div class="pixel-cell col-head">...</div><div class="pixel-cell col-head">15</div></div>
        <div class="pixel-row"><div class="pixel-cell row-head">0</div><div class="pixel-cell">0</div><div class="pixel-cell">1</div><div class="pixel-cell" style="opacity:.3">..</div><div class="pixel-cell">6</div><div class="pixel-cell" style="opacity:.3">..</div><div class="pixel-cell">15</div></div>
        <div class="pixel-row"><div class="pixel-cell row-head">1</div><div class="pixel-cell">16</div><div class="pixel-cell">17</div><div class="pixel-cell" style="opacity:.3">..</div><div class="pixel-cell">22</div><div class="pixel-cell" style="opacity:.3">..</div><div class="pixel-cell">31</div></div>
        <div class="pixel-row"><div class="pixel-cell row-head" style="opacity:.3">⋮</div><div class="pixel-cell" style="opacity:.3">⋮</div><div class="pixel-cell" style="opacity:.3">⋮</div><div class="pixel-cell" style="opacity:.3">...</div><div class="pixel-cell" style="opacity:.3">⋮</div><div class="pixel-cell" style="opacity:.3">...</div><div class="pixel-cell" style="opacity:.3">⋮</div></div>
        <div class="pixel-row"><div class="pixel-cell row-head">10</div><div class="pixel-cell">160</div><div class="pixel-cell">161</div><div class="pixel-cell" style="opacity:.3">..</div><div class="pixel-cell you">166</div><div class="pixel-cell" style="opacity:.3">..</div><div class="pixel-cell">175</div></div>
        <div class="pixel-row"><div class="pixel-cell row-head" style="opacity:.3">⋮</div><div class="pixel-cell" style="opacity:.3">⋮</div><div class="pixel-cell" style="opacity:.3">⋮</div><div class="pixel-cell" style="opacity:.3">...</div><div class="pixel-cell" style="opacity:.3">⋮</div><div class="pixel-cell" style="opacity:.3">...</div><div class="pixel-cell" style="opacity:.3">⋮</div></div>
        <div class="pixel-row"><div class="pixel-cell row-head">15</div><div class="pixel-cell">240</div><div class="pixel-cell">241</div><div class="pixel-cell" style="opacity:.3">..</div><div class="pixel-cell">246</div><div class="pixel-cell" style="opacity:.3">..</div><div class="pixel-cell">255</div></div>
      </div>
    </div>

    <div class="coord-legend">
      <div class="coord-item"><div class="val c1">(21,13)</div><div class="lbl">GroupID<br>第 21 列 13 行 Tile</div></div>
      <div class="coord-item"><div class="val c2">(6,10)</div><div class="lbl">GroupThreadID<br>Tile 内第 6 列 10 行</div></div>
      <div class="coord-item"><div class="val c3">166</div><div class="lbl">GroupIndex<br>Tile 内第 166 号<br>= 10×16 + 6</div></div>
      <div class="coord-item"><div class="val c4">(342,218)</div><div class="lbl">DispatchThreadID<br>全局第 342 列 218 行<br>= 21×16+6, 13×16+10</div></div>
    </div>
  </div>
</div>

<p style="margin-top:16px;"><strong>看清关系就是小学除法：</strong></p>
<div class="table-wrap"><table>
<thead><tr><th style="width:25%">系统值</th><th style="width:50%">怎么来的</th><th style="width:25%">上例的值</th></tr></thead>
<tbody>
<tr><td><code>DispatchThreadID</code></td><td><strong>系统直接给</strong>，不用算。就是你作为线程的"全局身份证号"</td><td>(342,218)</td></tr>
<tr><td><code>GroupID</code></td><td>DispatchThreadID <strong>÷</strong> 16 的<strong>商</strong>。342÷16=21 列, 218÷16=13 行</td><td>(21,13)</td></tr>
<tr><td><code>GroupThreadID</code></td><td>DispatchThreadID <strong>%</strong> 16 的<strong>余数</strong>。342%16=6, 218%16=10</td><td>(6,10)</td></tr>
<tr><td><code>GroupIndex</code></td><td>GroupThreadID.y × 16 + GroupThreadID.x = 10×16+6</td><td>166</td></tr>
</tbody>
</table></div>

### 二、四种身份各管什么

<blockquote class="note">这四个值没有一个是多余的——不同的任务用不同的身份，不需要用到某个值时不声明它。</blockquote>

<div class="two-col-demo">
  <div class="col"><div class="card"><div class="card-title"><span class="badge badge-blue">身份 1</span> 访问全局资源</div>
<pre><code>Texture2D&lt;float&gt; DepthTex    : register(t0);
RWBuffer&lt;uint&gt;   VisibleList : register(u0);

[numthreads(64, 1, 1)]
void CSCulling(uint3 tid : SV_DispatchThreadID)
{
    if (tid.x >= TotalObjects) return;
    if (FrustumTest(boxes[tid.x]))
    {
        uint slot;
        InterlockedAdd(counter[0], 1, slot);
        VisibleList[slot] = tid.x;
    }
}

// 每个线程处理第 tid.x 号物体
// 只用 DispatchThreadID 就够了</code></pre>
</div></div>
  <div class="col"><div class="card"><div class="card-title"><span class="badge badge-green">身份 2+3+4</span> Tile内协作</div>
<pre><code>groupshared float Shared[256]; // 16×16

[numthreads(16, 16, 1)]
void CSDownsample(
    uint3 tid  : SV_DispatchThreadID, // 读输入
    uint3 gid  : SV_GroupID,         // 写输出位置
    uint3 ltid : SV_GroupThreadID,   // 2D邻居判断
    uint  gi   : SV_GroupIndex)      // 索引groupshared
{
    Shared[gi] = Input[tid.xy];       // gi=0..255
    GroupMemoryBarrierWithGroupSync();

    if (ltid.x &lt; 4 &amp;&amp; ltid.y &lt; 4) {  // 前4×4线程干活
        float avg = ...;
        Output[gid.xy * 4 + ltid.xy] = avg;
    }
}</code></pre>
</div></div>
</div>

<div class="card" style="margin-top:16px;">
<div class="card-title"><span class="badge badge-blue">拆解</span> Output[gid.xy * 4 + ltid.xy] 是怎么算出输出坐标的</div>
<p style="margin:8px 0;">每 16×16 输入 Tile，4 倍降采样后变成 4×4 输出像素：</p>

<div style="display:flex;align-items:center;justify-content:center;gap:16px;flex-wrap:wrap;padding:14px;border:1px solid var(--border);border-radius:var(--radius);background:var(--bg);margin:12px 0;">
  <div style="text-align:center;font-family:'SF Mono','Cascadia Code','Consolas',monospace;font-size:12px;line-height:1.8;">
    <div style="color:var(--accent);margin-bottom:6px;">输入 Tile (21,13)  16×16</div>
    <span style="color:var(--green);">█ █ █ █</span> · · · · · · · · · · · ·<br>
    <span style="color:var(--green);">█ █ █ █</span> · · · · · · · · · · · ·<br>
    <span style="color:var(--green);">█ █ █ █</span> · · · · · · · · · · · ·<br>
    <span style="color:var(--green);">█ █ █ █</span> · · · · · · · · · · · ·<br>
    · · · · · · · · · · · · · · · ·<br>
    · · · · · · · · · · · · · · · ·
  </div>
  <span style="font-size:24px;color:var(--accent);font-weight:900;">→ 4倍 →</span>
  <div style="text-align:center;font-family:'SF Mono','Cascadia Code','Consolas',monospace;font-size:12px;line-height:1.8;">
    <div style="color:var(--accent2);margin-bottom:6px;">输出图  坐标 (84..87, 52..55)</div>
    <span style="color:var(--green);">█ █ █ █</span><br>
    <span style="color:var(--green);">█ █ █ █</span><br>
    <span style="color:var(--green);">█ █ █ █</span><br>
    <span style="color:var(--green);">█ █ █ █</span>
  </div>
</div>

<div class="table-wrap"><table>
<thead><tr><th>部分</th><th>值</th><th>含义</th></tr></thead>
<tbody>
<tr><td><code>gid.xy</code></td><td>(21, 13)</td><td>你是哪个 Tile</td></tr>
<tr><td><code>gid.xy * 4</code></td><td>(84, 52)</td><td>4×4 输出区域在输出图上的<strong>起始位置</strong></td></tr>
<tr><td><code>ltid.xy</code></td><td>(0,0) ∼ (3,3)</td><td>只有前 4×4 线程写，ltid 做区域内偏移</td></tr>
<tr><td><strong>完整坐标</strong></td><td><strong>(84..87, 52..55)</strong></td><td>输出图中你这个线程写的像素</td></tr>
</tbody></table></div>

<p><code>gid × 4</code> 算的是"你在输出图里的片区从哪开始"，<code>ltid</code> 是"片区内你负责第几个像素"。乘 4 是因为输入 16×16 缩成输出 4×4——降采样倍率 = 16 ÷ 4 = 4，所以输出坐标 = GroupID × 倍率。</p>
</div>

<div class="table-wrap" style="margin-top:16px;">
<table><thead><tr><th>你用哪个</th><th>做什么事</th><th>为什么别的做不到</th></tr></thead>
<tbody>
<tr><td><code>DispatchThreadID</code></td><td>读写 Buffer[tid] / Texture[tid.xy]</td><td>全局唯一——每个线程处理不同数据，必须有全局唯一坐标</td></tr>
<tr><td><code>GroupIndex</code></td><td>读写 groupshared[gi]</td><td>groupshared 是 1D 数组，需要 0-based 序号；DispatchThreadID 值太大无法做下标</td></tr>
<tr><td><code>GroupThreadID</code></td><td>判断 Tile 内位置：left&lt;4、top&lt;4、邻居等</td><td>你需要"在 Tile 内的第几行第几列"这个信息，而不是全局坐标</td></tr>
<tr><td><code>GroupID</code></td><td>输出到 Tile 对应的位置：gid*16+ltid 等</td><td>每个 Tile 写入输出图的不同区域，GroupID 就是区域的起点编号</td></tr>
</tbody></table></div>

### 三、GLSL 等价写法

<pre><code>// HLSL                    →  GLSL
SV_DispatchThreadID.xyz    →  gl_GlobalInvocationID.xyz
SV_GroupID.xyz             →  gl_WorkGroupID.xyz
SV_GroupThreadID.xyz       →  gl_LocalInvocationID.xyz
SV_GroupIndex              →  gl_LocalInvocationIndex
                             (同样 x 最快：y * Nx * Nz + z * Nx + x)</code></pre>

## 0. 整体总览架构链 {#sec0}

### 0.1 硬件层级（从上至下） {#sec0-1}

<div class="diagram-struct">
  <div class="ds-outer" style="border-color:var(--accent)">
    <span class="ds-outer-title">GPU 芯片硬件层级</span>
    <div class="ds-row">
      <div class="ds-block ds-block-accent" style="text-align:center;flex:1">
        <span class="ds-block-title">GPC (Graphics Processing Cluster) × N</span>
        <span class="ds-block-detail">GPU 芯片顶层分组 · 包含多个 TPC</span>
      </div>
    </div>
    <div class="ds-row">
      <div class="ds-block ds-block-func" style="text-align:center;flex:1">
        <span class="ds-block-title">TPC (Texture Processing Cluster) × M</span>
        <span class="ds-block-detail">每组 TPC 包含 1~2 个 SM</span>
      </div>
    </div>
    <div class="ds-row">
      <div class="ds-block ds-block-highlight" style="text-align:center;flex:1">
        <span class="ds-block-title" style="font-size:.85em;color:var(--yellow)">SM (Streaming Multiprocessor) — Turing 的主要并行执行单元</span>
        <span class="ds-block-detail">
          • CUDA Core / FP32 计算单元<br>
          • 寄存器堆 (64K × 32bit 寄存器池)<br>
          • L1 Cache / Shared Memory (96KB 统一片上缓存，可配置分割)<br>
          • 4× Warp 调度器 (选择就绪 Warp 发射指令)
        </span>
      </div>
    </div>
    <div class="ds-row">
      <div class="ds-block" style="text-align:center;flex:1;background:#f5f7f6">
        <span class="ds-block-title">ROP、光栅化硬件</span>
      </div>
    </div>
    <div class="ds-row">
      <div class="ds-block ds-block-accent" style="text-align:center;flex:1">
        <span class="ds-block-title">L2 Cache（全 GPU 全局共享）</span>
      </div>
    </div>
    <div class="ds-row">
      <div class="ds-block ds-block-highlight" style="text-align:center;flex:1">
        <span class="ds-block-title">VRAM 显存</span>
        <span class="ds-block-detail">UAV / SRV / CBV 资源</span>
      </div>
    </div>
  </div>
</div>

<!-- DIAGRAM 1: GPU-CPU 异构系统架构图 -->
<div class="gpu-diagram">
  <div class="gpu-diagram-title">GPU-CPU 异构系统架构</div>
  <div class="gpu-arch-hetero">
    <div class="gpu-arch-cpu">
      <div class="gpu-arch-label">CPU (主机)</div>
      <div class="cpu-cores">
        <div class="cpu-core">Core 0</div><div class="cpu-core">Core 1</div><div class="cpu-core">Core 2</div>
        <div class="cpu-core">Core 3</div><div class="cpu-core">Core 4</div><div class="cpu-core">Core N</div>
      </div>
      <div class="cpu-memctrl">内存控制器</div>
      <div class="cpu-dram">系统内存 (System DRAM)</div>
    </div>
    <div class="gpu-arch-pcie">
      <div class="pcie-arrow-up">&#9650;</div><div class="pcie-line"></div>
      <div class="pcie-label">PCIe / NVLink</div>
      <div class="pcie-line"></div><div class="pcie-arrow-down">&#9660;</div>
    </div>
    <div class="gpu-arch-gpu">
      <div class="gpu-arch-label">GPU (设备)</div>
      <div class="gpu-gpc-row">
        <div class="gpu-gpc"><div class="gpu-gpc-label">GPC 0</div>
          <div class="gpu-sm-box"><span class="gpu-sm-name">SM 0</span><span class="gpu-sm-details">寄存器堆 · L1/Shared · CUDA Cores</span></div>
          <div class="gpu-sm-box"><span class="gpu-sm-name">SM 1</span><span class="gpu-sm-details">寄存器堆 · L1/Shared · CUDA Cores</span></div>
        </div>
        <div class="gpu-gpc"><div class="gpu-gpc-label">GPC 1</div>
          <div class="gpu-sm-box"><span class="gpu-sm-name">SM 2</span><span class="gpu-sm-details">寄存器堆 · L1/Shared · CUDA Cores</span></div>
          <div class="gpu-sm-box"><span class="gpu-sm-name">SM 3</span><span class="gpu-sm-details">寄存器堆 · L1/Shared · CUDA Cores</span></div>
        </div>
      </div>
      <div class="gpu-l2">L2 Cache (全 GPU 共享)</div>
      <div class="gpu-vram">设备内存 (GPU DRAM / VRAM)</div>
    </div>
  </div>
</div>

### 0.2 两套层级不要混用 {#sec0-2}

<div class="diagram-flow">
  <div class="df-col df-col-right">
    <span class="df-col-title">HLSL 程序语义（决定正确性）</span>
    <div style="font-size:.85em;line-height:1.7">
      <strong>Dispatch / Grid</strong><br>
      <span style="padding-left:1em">└─ <strong>ThreadGroup</strong> × N &nbsp;← [numthreads()] 定义组大小</span><br>
      <span style="padding-left:2em">└─ <strong>Thread</strong> × M &nbsp;← 系统值定义线程坐标</span>
    </div>
  </div>
  <div class="df-col df-col-left">
    <span class="df-col-title">NVIDIA Turing 执行模型（用于性能分析）</span>
    <div style="font-size:.85em;line-height:1.7">
      <strong>GPU</strong><br>
      <span style="padding-left:1em">└─ <strong>SM</strong></span><br>
      <span style="padding-left:2em">└─ <strong>Warp</strong> × K &nbsp;← 每个 Warp 32 Lane</span>
    </div>
  </div>
</div>

ThreadGroup 是共享内存和组内同步的程序作用域；Wave/Warp 是硬件协同执行一批 Lane 的作用域。它们有关联，但不是同一概念。

### 0.3 可以依赖什么 {#sec0-3}

<div class="table-wrap">
<table>
<thead><tr><th>层级</th><th>可以依赖的结论</th><th>不可假设</th></tr></thead>
<tbody>
<tr><td>HLSL/D3D12</td><td>组内可用 <code>groupshared</code> 和组屏障；不同组没有执行顺序保证</td><td>不同组会同时执行，或按 GroupID 顺序执行</td></tr>
<tr><td>HLSL Wave</td><td>独立 Compute Shader 中，对 Wave Intrinsics 可见的 Lane 来自同一 ThreadGroup</td><td>Wave 大小恒为 32；Lane ID 等于 <code>SV_GroupIndex % 32</code></td></tr>
<tr><td>NVIDIA Turing</td><td>一个 Thread Block 的线程驻留在同一个 SM；SM 把连续展平线程划入 32 线程 Warp</td><td>这套映射是所有 D3D12 GPU 的统一硬件结构</td></tr>
<tr><td>性能</td><td>寄存器、共享内存、Block管理槽、线程/Warp槽四大独立硬约束共同决定 Occupancy；Warp是调度执行单元，Occupancy用Warp利用率衡量</td><td>所有瓶颈最终都表现为"能入场的Warp少了"；带宽、缓存、原子竞争、负载不均等同样可能主导性能</td></tr>
</tbody>
</table>
</div>

## 1. NVIDIA Turing 硬件常量 {#sec1}

<blockquote class="note">本节仅适用于 Compute Capability 7.5（Turing）。D3D12/HLSL 本身不保证这些数值。</blockquote>

<div class="table-wrap">
<table>
<thead><tr><th>参数</th><th>Turing 数值</th><th>备注</th></tr></thead>
<tbody>
<tr><td><strong>1 SM 最大常驻 Warp</strong></td><td><strong>32 个</strong></td><td>即最多 1024 个常驻线程；原文的 64 是 Volta 数值</td></tr>
<tr><td><strong>1 Warp 线程数</strong></td><td><strong>32 Thread</strong></td><td>NVIDIA 硬件常量；HLSL 通用代码仍用 <code>WaveGetLaneCount()</code></td></tr>
<tr><td><strong>1 SM 寄存器池</strong></td><td><strong>65536 个 32bit 寄存器</strong></td><td>Turing 全系列（TU102/TU104/TU106）</td></tr>
<tr><td><strong>1 SM 片上统一缓存</strong></td><td><strong>96 KB 总计</strong></td><td>L1 + Shared Memory 统一架构</td></tr>
<tr><td><strong>1 SM Shared Memory 容量</strong></td><td><strong>最多 64 KB</strong></td><td>支持 64KB Shared + 32KB L1，或 32KB Shared + 64KB L1</td></tr>
<tr><td><strong>1 SM 最大常驻 Thread Block</strong></td><td><strong>16 个</strong></td><td>Occupancy 计算不可漏掉此约束</td></tr>
<tr><td><strong>Turing SM Warp 调度器</strong></td><td><strong>4 个 / SM</strong></td><td>每个调度器负责一组静态分配的 Warp；不是“同一周期只有 4 个 Warp 处于活跃状态”</td></tr>
</tbody>
</table>
</div>

### 1.x 多代架构寄存器规格对比 {#sec1b}

<blockquote class="note">从 Kepler 到 Hopper，所有 SM 统一配备 <strong>65536 个 32 位寄存器 (256KB)</strong>。这是所有占用率计算的基础常量。</blockquote>

<div class="table-wrap">
<table>
<thead><tr><th>架构</th><th>CC</th><th>32位寄存器数</th><th>总容量</th><th>SM 最大 Warp</th><th>最大寄存器 / 线程</th></tr></thead>
<tbody>
<tr><td>Tesla</td><td>1.x</td><td>8,192</td><td>32 KB</td><td>32</td><td>—</td></tr>
<tr><td>Fermi GF100</td><td>2.0</td><td>32,768</td><td>128 KB</td><td>48</td><td>63</td></tr>
<tr><td>Kepler GK110</td><td>3.5</td><td>65,536</td><td>256 KB</td><td>64</td><td>255</td></tr>
<tr><td>Maxwell</td><td>5.x</td><td>65,536</td><td>256 KB</td><td>64</td><td>255</td></tr>
<tr><td>Pascal</td><td>6.x</td><td>65,536</td><td>256 KB</td><td>64</td><td>255</td></tr>
<tr><td>Turing TU102</td><td>7.5</td><td>65,536</td><td>256 KB</td><td data-fact="nvidia.cc75.max_warps_sm">32</td><td>255</td></tr>
<tr><td>Ampere A100</td><td>8.0</td><td>65,536</td><td>256 KB</td><td>64</td><td>255</td></tr>
<tr><td>Ampere GA10x (RTX 30)</td><td>8.6</td><td>65,536</td><td>256 KB</td><td>48</td><td>255</td></tr>
<tr><td>Hopper H100</td><td>9.0</td><td>65,536</td><td>256 KB</td><td>64</td><td>255</td></tr>
</tbody></table></div>

<blockquote class="note"><strong>关键发现：</strong>表中这些代际从 Kepler 起每 SM 均列出 65536 个 32 位寄存器，但最大常驻 Warp 数并不相同；Turing 的上限是 32 而非 64。单线程 255 个寄存器是这些 Compute Capability 表中的架构上限，实际可用量还受编译器分配粒度、ABI、launch bounds 与其他资源共同约束；不从某条机器指令的字段宽度反推全部原因。</blockquote>

### 1.y 数据类型与寄存器占用映射 {#sec1c}

<div class="table-wrap">
<table>
<thead><tr><th>数据类型</th><th>位宽</th><th>占用 GPR 数</th><th>说明</th></tr></thead>
<tbody>
<tr><td><code>float</code></td><td>32-bit</td><td>1</td><td>基础标量</td></tr>
<tr><td><code>int / uint</code></td><td>32-bit</td><td>1</td><td>与 float 相同</td></tr>
<tr><td><code>bool</code></td><td>语言相关</td><td>实现相关</td><td>可能使用 predicate，也可能物化为 GPR</td></tr>
<tr><td><code>half / int16</code></td><td>16-bit</td><td>实现相关</td><td>目标 ISA 与编译器允许时可打包</td></tr>
<tr><td><code>double / int64</code></td><td>64-bit</td><td>2</td><td>连续两个寄存器拼接</td></tr>
<tr><td><code>float2 / int2</code></td><td>64-bit</td><td>2</td><td>两个标量分量</td></tr>
<tr><td><code>float4 / int4</code></td><td>128-bit</td><td>4</td><td>分量拆到四个独立寄存器</td></tr>
<tr><td><code>int8 / byte</code></td><td>8-bit</td><td>实现相关</td><td>向量化/打包、解包与累加方式共同决定 GPR</td></tr>
</tbody></table></div>

<blockquote class="note"><strong>工程启示：</strong>源类型只能用于初步估算。优先选择满足数值要求的数据类型，再用目标驱动生成的 ISA 与 profiler 确认是否真的减少 GPR；不要为了某个静态寄存器数字无条件把向量拆成标量或降低精度。</blockquote>

#### 谓词寄存器（Predicate Register）

<blockquote class="important">目标 ISA 可能提供独立 predicate/condition 状态，但源语言布尔值并不保证都不占 GPR。条件跨较长 live range、参与算术或写入内存时可能物化为通用寄存器；以最终 ISA 为准。</blockquote>

<blockquote class="important">
<strong>D3D12 groupshared 与 Turing 物理容量是两件事</strong><br>
&bull; 当前 DXIL 验证规则对 Compute Shader 的 <code>groupshared</code> 固定上限为 <span data-fact="hlsl.groupshared.max">32KB/组</span>。<br>
&bull; Turing 物理 Shared Memory 容量是 <span data-fact="nvidia.cc75.max_shared_sm">64KB/SM</span>；CUDA 允许在满足条件时让单个 block 使用更大容量。<br>
&bull; 因而 D3D12 Shader 既受 32KB/组限制，也受 GPU 上多个常驻组共同竞争的每 SM 物理容量限制。
</blockquote>

<blockquote class="note">
<strong>术语修正</strong><br>
&bull; NVIDIA 文档和性能工具中的 <strong>active/resident warp</strong> 通常指已经驻留在 SM、具备执行上下文的 Warp。<br>
&bull; <strong>eligible warp</strong> 是当前具备发射条件的 Warp；<strong>issued warp</strong> 是本周期实际被调度器选中的 Warp。不要把 active 简化成“正在 ALU 上执行且最多 4 个”。
</blockquote>

## 2. HLSL 线程模型与 Turing 执行模型 {#sec2}

<div class="card">
<div class="card-title"><span class="badge badge-blue">架构关系图</span></div>
<div class="diagram-struct">
  <div class="ds-outer" style="border-color:var(--accent)">
    <span class="ds-outer-title">CPU API 层 — Grid = Dispatch(X,Y,Z)</span>
    <span class="ds-block-detail" style="display:block;text-align:center">Dispatch 参数是 ThreadGroup 数量（非线程数！）</span>
    <div class="ds-row">
      <div class="ds-block ds-block-func" style="text-align:center;flex:1">
        <span class="ds-block-title">ThreadGroup [numthreads(128,1,1)]</span>
        <span class="ds-block-detail">组内协作单位</span>
      </div>
    </div>
    <div class="ds-row">
      <div class="ds-block ds-block-func" style="text-align:center;flex:1">
        <span class="ds-block-title">ThreadGroup [numthreads(128,1,1)]</span>
        <span class="ds-block-detail">组内协作单位</span>
      </div>
    </div>
    <div class="ds-row">
      <div class="ds-block" style="text-align:center;flex:1;background:#f5f7f6">
        <span class="ds-block-detail">... 每个 ThreadGroup 完整分配到一个 SM</span>
      </div>
    </div>
  </div>
  <div style="text-align:center;padding:8px;color:var(--accent);font-weight:700;font-size:.82em">▼ 硬件自动切分 ▼</div>
  <div class="ds-outer" style="border-color:var(--green)">
    <span class="ds-outer-title">SM 硬件内部</span>
    <div class="ds-row">
      <div class="ds-block ds-block-highlight" style="text-align:center;flex:1">
        <span class="ds-block-title">ThreadGroup → Warp 0 (32 Thread)</span>
      </div>
    </div>
    <div class="ds-row">
      <div class="ds-block ds-block-highlight" style="text-align:center;flex:1">
        <span class="ds-block-title">+ Warp 1 (32 Thread)</span>
      </div>
    </div>
    <div class="ds-row">
      <div class="ds-block" style="text-align:center;flex:1;background:#f5f7f6">
        <span class="ds-block-detail">Warp 调度器向当前可执行的一组 Lane 发射指令（SIMT）</span>
      </div>
    </div>
  </div>
</div>
</div>

### 2.1 Grid（线程网格） {#sec2-1}

**所属层**：CPU API 层（D3D12 Command List）

- **定义**：一次 `ID3D12GraphicsCommandList::Dispatch(X, Y, Z)` 提交的**整批计算任务**
- **单位**：**ThreadGroup 数量**（不是线程数量！）
- **计算公式**：<code>Grid线程块总数 = DispatchX &times; DispatchY &times; DispatchZ</code>
- **系统值**：Grid 无直接系统值；通过 `SV_GroupID` 反推线程块在 Grid 中的位置
- **硬件映射**：Grid 无对应单一硬件；全部 ThreadGroup 被 GPU 全局调度器分发到整张 GPU 各空闲 SM

<blockquote class="warning"><strong>最重大误区：</strong><code>Dispatch(X, Y, Z)</code> 的参数是<strong>线程块（ThreadGroup）的数量</strong>，<strong>不是逻辑线程数量</strong>。<br><br>
正确公式：<code>总逻辑线程数 = DispatchX &times; DispatchY &times; DispatchZ &times; numthreads.x &times; numthreads.y &times; numthreads.z</code></blockquote>

<!-- DIAGRAM 2: 线程块网格 -->
<div class="gpu-diagram">
  <div class="gpu-diagram-title">线程块网格 — Grid of Thread Blocks</div>
  <div class="threadgrid-container">
    <div style="font-family:'SF Mono','Cascadia Code','Consolas',monospace;font-size:13px;margin-bottom:14px;color:var(--accent);font-weight:700">
      Grid = Dispatch( X, Y, Z )
    </div>
    <div class="threadgrid-grid">
      <div class="threadgrid-tb"><span class="threadgrid-tb-label">TB[0,0]</span><div class="threadgrid-arrows">→ → → →</div><div class="threadgrid-arrows">→ → → →</div></div>
      <div class="threadgrid-tb"><span class="threadgrid-tb-label">TB[1,0]</span><div class="threadgrid-arrows">→ → → →</div><div class="threadgrid-arrows">→ → → →</div></div>
      <div class="threadgrid-tb"><span class="threadgrid-tb-label">TB[2,0]</span><div class="threadgrid-arrows">→ → → →</div><div class="threadgrid-arrows">→ → → →</div></div>
      <div class="threadgrid-tb"><span class="threadgrid-tb-label">TB[3,0]</span><div class="threadgrid-arrows">→ → → →</div><div class="threadgrid-arrows">→ → → →</div></div>
      <div class="threadgrid-tb"><span class="threadgrid-tb-label">TB[0,1]</span><div class="threadgrid-arrows">→ → → →</div><div class="threadgrid-arrows">→ → → →</div></div>
      <div class="threadgrid-tb"><span class="threadgrid-tb-label">TB[1,1]</span><div class="threadgrid-arrows">→ → → →</div><div class="threadgrid-arrows">→ → → →</div></div>
      <div class="threadgrid-tb"><span class="threadgrid-tb-label">TB[2,1]</span><div class="threadgrid-arrows">→ → → →</div><div class="threadgrid-arrows">→ → → →</div></div>
      <div class="threadgrid-tb"><span class="threadgrid-tb-label">TB[3,1]</span><div class="threadgrid-arrows">→ → → →</div><div class="threadgrid-arrows">→ → → →</div></div>
      <div class="threadgrid-tb"><span class="threadgrid-tb-label">TB[0,2]</span><div class="threadgrid-arrows">→ → → →</div><div class="threadgrid-arrows">→ → → →</div></div>
      <div class="threadgrid-tb"><span class="threadgrid-tb-label">TB[1,2]</span><div class="threadgrid-arrows">→ → → →</div><div class="threadgrid-arrows">→ → → →</div></div>
      <div class="threadgrid-tb"><span class="threadgrid-tb-label">TB[2,2]</span><div class="threadgrid-arrows">→ → → →</div><div class="threadgrid-arrows">→ → → →</div></div>
      <div class="threadgrid-tb"><span class="threadgrid-tb-label">TB[3,2]</span><div class="threadgrid-arrows">→ → → →</div><div class="threadgrid-arrows">→ → → →</div></div>
    </div>
    <div class="gpu-diagram-note">每个线程块包含 <strong>numthreads</strong> 个逻辑线程（箭头代表线程）</div>
  </div>
</div>

### 2.2 ThreadGroup（线程块 / 线程组） {#sec2-2}

**所属层**：Shader 逻辑层（HLSL Compute Shader）

- **定义**：软件层面的**资源分配单位**，是 Work Distributor 向 SM 分发的原子单元。**Block 不是硬件执行实体**——SM 调度器只调度 Warp，不调度 Block。
- **Shader 声明**：`[numthreads(Nx, Ny, Nz)]` —— 声明单个线程块内部有多少逻辑线程

<blockquote class="warning"><strong>Block ≠ Warp，两者是不同层级的概念：</strong>
<ul style="margin:6px 0 0 0">
<li><strong>Block（线程块）</strong>：软件层面的<strong>资源分配单位</strong>，是「一捆线程 + 配套共享内存 + 同步屏障」的打包单元，必须整个放进一个 SM，不能拆分。</li>
<li><strong>Warp（线程束）</strong>：SM 硬件层面的<strong>最小执行调度单位</strong>，是 SM 调度器直接派发指令的对象，固定 32 线程一组同步执行。</li>
<li>Block 没有「硬件运算部件」，它只是 SM 里的一个登记租户；真正干活的是 Block 入场后被硬件拆出来的 Warp。</li>
</ul>
</blockquote>

#### 系统值

<div class="table-wrap">
<table>
<thead><tr><th>系统值</th><th>含义</th><th>维度</th></tr></thead>
<tbody>
<tr><td><code>SV_GroupID</code></td><td>当前线程块在 Grid 中的三维编号</td><td>Grid</td></tr>
<tr><td><code>SV_GroupThreadID</code></td><td>线程在本线程块内部的局部线程 ID</td><td>ThreadGroup</td></tr>
<tr><td><code>SV_GroupIndex</code></td><td>块内一维扁平索引</td><td>ThreadGroup</td></tr>
<tr><td><code>SV_DispatchThreadID</code></td><td>Dispatch 内唯一的三维线程坐标</td><td>Grid</td></tr>
</tbody>
</table>
</div>

#### 全局ID 映射公式

<pre><code>// 三维坐标关系：总是成立
uint3 GlobalThreadID = SV_GroupID * uint3(Nx, Ny, Nz) + SV_GroupThreadID;

// 只有 Dispatch(groupCountX, 1, 1) 时，下式才是一维全局索引：
uint FlatGlobalID1D = SV_GroupID.x * (Nx * Ny * Nz) + SV_GroupIndex;

// 三维 Dispatch 若要把整个 Grid 展平，必须知道 Dispatch 的组数：
uint flatGroup = SV_GroupID.x
               + SV_GroupID.y * GroupCountX
               + SV_GroupID.z * GroupCountX * GroupCountY;
uint FlatGlobalID3D = flatGroup * (Nx * Ny * Nz) + SV_GroupIndex;</code></pre>

#### ThreadGroup 作用域与 Turing 实现

<div class="table-wrap">
<table>
<thead><tr><th>规则</th><th>说明</th></tr></thead>
<tbody>
<tr><td>单 SM 驻留（NVIDIA）</td><td>一个 Block 必须<strong>整个分配到同一个 SM</strong>，绝对不能拆分到多个 SM；SM 上可同时驻留多个 Block（Turing 上限 16）</td></tr>
<tr><td>组间隔离</td><td>不同线程块的 groupshared <strong>完全隔离</strong>，不可互相访问</td></tr>
<tr><td>组间关系</td><td>同一次普通 Dispatch 的不同组没有执行顺序和普通组屏障；跨组数据交换需要设备可见资源、原子操作及正确的 pass/API 同步设计</td></tr>
<tr><td>groupshared 作用域</td><td>每个 ThreadGroup 有独立实例，生命周期限于该组</td></tr>
</tbody>
</table>
</div>

<!-- DIAGRAM 3: 线程块 SM 调度图 -->
<div class="gpu-diagram">
  <div class="gpu-diagram-title">线程块 SM 调度 — Work Distributor</div>
  <div class="sched-container">
    <div class="sched-sm-row">
      <div class="sched-sm"><span class="sched-sm-title">SM 0</span>
        <div class="sched-sm-tb sched-sm-tb-a">TB 0 (active)</div>
        <div class="sched-sm-tb sched-sm-tb-b">TB 4 (active)</div>
        <div class="sched-sm-tb sched-sm-tb-c">TB 8 (active)</div>
      </div>
      <div class="sched-sm"><span class="sched-sm-title">SM 1</span>
        <div class="sched-sm-tb sched-sm-tb-b">TB 1 (active)</div>
        <div class="sched-sm-tb sched-sm-tb-a">TB 5 (active)</div>
        <div class="sched-sm-tb sched-sm-tb-c">TB 9 (active)</div>
      </div>
      <div class="sched-sm"><span class="sched-sm-title">SM 2</span>
        <div class="sched-sm-tb sched-sm-tb-c">TB 2 (active)</div>
        <div class="sched-sm-tb sched-sm-tb-b">TB 6 (active)</div>
        <div class="sched-sm-tb sched-sm-tb-a">TB 10 (active)</div>
      </div>
      <div class="sched-sm"><span class="sched-sm-title">SM 3</span>
        <div class="sched-sm-tb sched-sm-tb-a">TB 3 (active)</div>
        <div class="sched-sm-tb sched-sm-tb-c">TB 7 (active)</div>
        <div class="sched-sm-tb sched-sm-tb-b">TB 11 (active)</div>
      </div>
    </div>
    <div class="sched-desc">
      <span class="sched-desc-arrow">&#8595;</span>
      <span class="sched-desc-text">Grid 中的所有 ThreadGroup 被 <strong style="color:var(--accent)">Work Distributor</strong> 分发到空闲 SM</span>
    </div>
    <div class="sched-queue">
      <span class="sched-queue-label">排队等待调度</span><span class="sched-queue-symbol">···</span>
      <div class="sched-queue-tb"></div><div class="sched-queue-tb"></div><div class="sched-queue-tb"></div>
      <div class="sched-queue-tb"></div><div class="sched-queue-tb"></div>
      <span class="sched-queue-symbol">···</span><span class="sched-queue-label">剩余线程块</span>
    </div>
    <div class="gpu-diagram-note gpu-diagram-note-accent">
      每个 SM 可同时驻留多个 ThreadGroup · 分配顺序不保证 · 跨组依赖必须显式设计和同步
    </div>
  </div>
</div>

<blockquote class="warning"><strong>范围说明：</strong>CUDA Thread Block Cluster 是 Hopper（Compute Capability 9.0+）的 CUDA 特性，不属于 Turing，也不是普通 D3D12 Compute Shader 的 ThreadGroup 模型，因此从主链路移除。</blockquote>

#### Block 大小与 16 Block/SM 上限的关系

`[numthreads(Nx, Ny, Nz)]` 是开发者自定义的，只要满足 <code>Nx&times;Ny&times;Nz &le; 1024</code>（且各维 &le; 1024），可以是 32、64、128、256、512、1024 等任意值。**16 Block/SM 是固定的硬件上限**（同步屏障单元 + 块状态表条目各 16 个），与 Block 大小无关——无论 Block 是 32 线程还是 256 线程，SM 最多都只能同时登记 16 个 Block。Block 大小只改变它在另外三个约束（线程/Warp 槽、寄存器、Shared Memory）下的消耗量。

#### 工程上为什么几乎不用 32 线程的小 Block

虽然 32 线程的 Block 能凑够 16 个、看似把 Block 槽位用满了，但实际性能很差，原因有三个：

1. **Occupancy 反而更低**：16 个 32 线程 Block 只有 16 个 Warp，占用率 50%；而 8 个 128 线程 Block 有 32 个 Warp，占用率 100%。隐藏显存延迟的能力差很多。
2. **调度与同步开销高**：每个 Block 都有独立的同步屏障、状态管理开销，16 个小 Block 的管理成本远高于 8 个中等 Block。
3. **共享内存利用率低**：如果用共享内存，每个 Block 都要分配独立的空间，小 Block 会产生更多内存碎片和边界浪费。

<blockquote class="note">工程界通用的最优区间是 <strong>64 / 128 / 256 线程 / Block</strong>，兼顾占用率、调度效率和共享内存利用率。</blockquote>

#### 线程数与驻留上限对照表

<div class="table-wrap">
<table>
<thead><tr><th>单 Block 总线程数</th><th>线程/Warp 槽算出的最大 Block 数</th><th>Block 硬上限</th><th>最终最大 Block 数</th><th>对应总 Warp 数</th><th>Occupancy（Warp 维度）</th><th>真实瓶颈项</th></tr></thead>
<tbody>
<tr><td>32</td><td>1024 &divide; 32 = 32</td><td>16</td><td>16</td><td>16</td><td>50%</td><td>Block 数量硬上限</td></tr>
<tr><td>64</td><td>1024 &divide; 64 = 16</td><td>16</td><td>16</td><td>32</td><td>100%</td><td>两者刚好持平</td></tr>
<tr><td>128</td><td>1024 &divide; 128 = 8</td><td>16</td><td>8</td><td>32</td><td>100%</td><td>线程/Warp 槽约束</td></tr>
<tr><td>256</td><td>1024 &divide; 256 = 4</td><td>16</td><td>4</td><td>32</td><td>100%</td><td>线程/Warp 槽约束</td></tr>
<tr><td>512</td><td>1024 &divide; 512 = 2</td><td>16</td><td>2</td><td>32</td><td>100%</td><td>线程/Warp 槽约束</td></tr>
<tr><td>1024</td><td>1024 &divide; 1024 = 1</td><td>16</td><td>1</td><td>32</td><td>100%</td><td>线程/Warp 槽约束</td></tr>
</tbody>
</table>
</div>

<blockquote class="note"><strong>单位与口径说明：</strong>表中「线程/Warp 槽算出的最大 Block 数」写的是 <code>1024 &divide; 线程数</code>，它的本质就是「线程/Warp 槽」约束——1024 线程/SM 与 32 Warp/SM 是<strong>同一 lane 槽容量的两种单位</strong>。因为表里的线程数都是 32 的整数倍，所以 <code>1024 &divide; 线程数</code> 恰好等于 <code>32 &divide; Warp数</code>，结果一致。若线程数不是 32 的整数倍（如 100），必须先用 <code>ceil(线程数/32)</code> 得到 Warp 数再算，直接用 1024 除以线程数会得到错误的乐观值。</blockquote>

### 2.3 Warp（NVIDIA）与 Wave（HLSL） {#sec2-3}

**所属层**：协同执行与 Wave Intrinsics 层。NVIDIA Turing 的 Warp 固定为 32 Lane；HLSL 的 Wave 大小是设备/驱动属性，Shader Model 6.6 还允许 Compute Shader 用 `[WaveSize(N)]` 请求受支持的大小。

- **Turing 划分**：SM 将线程块按展平线程 ID 连续递增地划入 Warp，第一个 Warp 包含线程 0..31。
- **Turing 公式**：`WarpPerGroup = ceil(GroupThreadCount / 32)`。
- **可移植 HLSL**：用 `WaveGetLaneCount()` 和 `WaveGetLaneIndex()`，不要硬编码 32。

<blockquote class="note">例：<code>[numthreads(64, 1, 1)]</code> &rarr; 2 个 Warp（Thread 0-31, Thread 32-63）<br>
例：<code>[numthreads(100, 1, 1)]</code> &rarr; 4 个 Warp（0-31, 32-63, 64-95, 96-99 + 28 masked lanes）</blockquote>

#### SIMT 与 Independent Thread Scheduling

- Warp 调度器向当前执行同一路径的活跃 Lane 发射共同指令，各 Lane 在自己的寄存器数据上运算。
- Turing 继承 Volta 的 Independent Thread Scheduling，不能再用“32 条 Lane 永远共享一个程序计数器”解释同步正确性。
- 即便如此，同一 Warp 内走不同分支仍会降低某些指令期间的活跃 Lane 比例，形成发散成本。

#### Masked Lane（屏蔽通道）

当以下情况发生时，Warp 内部分 Lane 被硬件 Mask（屏蔽），**占用硬件资源但不产出有效工作**：

<div class="table-wrap">
<table>
<thead><tr><th>触发条件</th><th>示例</th></tr></thead>
<tbody>
<tr><td>ThreadGroup 线程数不是 32 整数倍</td><td><code>numthreads(1,1,1)</code> &rarr; 1 有效，31 masked</td></tr>
<tr><td>越界线程提前 return</td><td><code>if (tid.x >= TotalCount) return;</code></td></tr>
<tr><td>Warp Divergence 分支 mask</td><td>if/else 执行时 mask 对方分支</td></tr>
</tbody>
</table>
</div>

<blockquote class="warning"><strong>低利用率示例：</strong>在 Turing 上，<code>[numthreads(1,1,1)]</code> 的每组只有 1 个有效 Lane，单个 Warp 的 Lane 利用率仅 1/32。它通常低效，但不是语义错误；极少量工作、调试或特殊算法中不能写成“绝对禁止”。</blockquote>

### 2.4 Thread（逻辑线程） {#sec2-4}

**所属层**：最小工作单元

<ul>
<li><strong>定义</strong>：一次独立工作项的软件抽象（1 个 Nanite Cluster / 1 个像素 / 1 个粒子）</li>
<li><strong>硬件关联</strong>：
  <ul>
    <li>编译器为每个 Thread 的活跃值分配寄存器；压力过高时可能溢出到 local memory</li>
    <li>Thread 本身没有独立 ALU；Thread 是 Warp 内的一条 Lane</li>
    <li>1 Thread = 1 Lane</li>
  </ul>
</li>
<li><strong>系统值</strong>：<code>SV_DispatchThreadID</code> 是 Dispatch 内唯一的三维坐标，<code>SV_GroupThreadID</code> 是组内唯一的三维坐标</li>
</ul>

## 3. Turing 资源约束与 Occupancy {#sec3}

<blockquote class="important"><strong>Occupancy</strong> 是“实际可常驻 Warp 数 / 架构最大常驻 Warp 数”。对 Turing，分母是 <strong>32</strong>，不是 64。</blockquote>

### 3.1 变量速查表（中文含义） {#sec3-1}

以下变量在后续所有公式和案例中统一使用，先过一遍再往下看。

<div class="table-wrap"><table>
<thead><tr><th>变量名</th><th>中文含义</th><th>来源 / 谁决定</th><th>示例值</th></tr></thead>
<tbody>
<tr><td><strong>ThreadsPerGroup</strong></td><td>每组线程总数</td><td>Shader 中 <code>[numthreads(Nx,Ny,Nz)]</code> 声明，即 Nx×Ny×Nz</td><td>128</td></tr>
<tr><td><strong>WarpsPerGroup</strong></td><td>每组包含几个 Warp</td><td>由 ThreadsPerGroup 推导：ceil(总数÷32)</td><td>4</td></tr>
<tr><td><strong>RegPerThread</strong></td><td>单线程占用几个物理寄存器</td><td>由厂商目标后端最终代码/分析器或 profiler 报告；DXIL 本身不足以给出该值</td><td>32（示例）</td></tr>
<tr><td><strong>RegistersAllocatedPerGroup</strong></td><td>一整组实际分配的寄存器总数</td><td>由 RegPerThread 和 ThreadsPerGroup 推导，加上硬件分配粒度的影响</td><td>4096</td></tr>
<tr><td><strong>SharedPerGroup</strong></td><td>每组手动声明的 groupshared 字节数</td><td>Shader 中 <code>groupshared</code> 数组大小决定；D3D12 上限 32768</td><td>16384 (16KB)</td></tr>
<tr><td><strong>GroupsByBlockLimit</strong></td><td>受 Block 管理槽约束：SM 最多能放几个组</td><td>Turing 硬件上限：16 个 Block/SM（同步屏障单元 + 块状态表条目各 16 个）</td><td>16</td></tr>
<tr><td><strong>GroupsByWarps</strong></td><td>受线程/Warp 槽约束：SM 最多能放几个组</td><td>Turing 硬件上限 32 Warp/SM，即 SM 最大线程数 1024（32&times;32）。两者是同一 lane 槽的两种单位，不是两个独立约束；计算必须用 Warp 粒度——残量 Warp 也占满一个 32-lane 槽</td><td>8</td></tr>
<tr><td><strong>GroupsByRegisters</strong></td><td>受寄存器约束：SM 最多能放几个组</td><td>SM 寄存器池 65536 &divide; 每组分配的寄存器数</td><td>16</td></tr>
<tr><td><strong>GroupsByShared</strong></td><td>受共享内存约束：SM 最多能放几个组</td><td>SM Shared 池 64KB &divide; 每组 Shared 字节数；未使用 groupshared 时此项不约束</td><td>4</td></tr>
<tr><td><strong>ResidentGroups</strong></td><td>真正能同时驻留 SM 的组数</td><td>取以上四个约束的最小值 &rarr; 这就是瓶颈所在</td><td>4</td></tr>
<tr><td><strong>ResidentWarps</strong></td><td>真正能同时驻留 SM 的 Warp 数</td><td>ResidentGroups &times; WarpsPerGroup（不会超过 32，因为 GroupsByWarps 已约束）</td><td>16</td></tr>
<tr><td><strong>Occupancy</strong></td><td>SM 占用率</td><td>ResidentWarps &divide; 32（Turing 最大常驻 Warp 数 = 32）。Occupancy 衡量的是 Warp 调度槽的利用率——Warp 是 SM 调度器直接派发指令的对象，Warp 越多隐藏延迟能力越强</td><td>50%</td></tr>
</tbody>
</table></div>

### 3.2 四大独立硬约束统一框架 {#sec3-2}

Block 入场 SM 时会同时消耗多类**完全独立**的 SM 硬件资源。任一资源不够，新 Block 就无法入场。独立约束共 4 类：**Block 管理槽（16 个）、线程/Warp 槽（1024 线程 = 32 Warp）、寄存器（65536 GPR）、Shared Memory（64KB）**。注意：Block 和 Warp 是不同层级的概念——Block 是资源分配/入场单位，Warp 是执行调度单位。SM 调度器**只调度 Warp，不调度 Block**；但 Block 是 Warp 的"容器"，没有空 Block 槽新 Warp 就进不来。

**澄清一个易混点：**这里的 16 Block/SM 是**单个 SM 上同时驻留（resident）的 Block 数上限**，不是整个 Grid 的 Block 总数。Grid 的 Block 总数由 `Dispatch(X,Y,Z)` 决定（可能几十万甚至几百万个），超过 SM 驻留上限的部分在 Work Distributor 的队列里排队等待。**Block 大小由 `[numthreads]` 决定，Block 总数由 Grid 决定**，两者不要混淆。

<blockquote class="warning"><strong>关于「1024 线程/SM」与「32 Warp/SM」的关系：</strong>SM 最大线程数确为 1024，SM 最大 Warp 数确为 32，且 32 Warp &times; 32 Lane = 1024 线程——两者是<strong>同一个 lane 槽容量的两种计数单位，不是两个独立约束</strong>。所以计算时二选一即可，且<strong>必须用 Warp 粒度</strong>：残量 Warp（线程数非 32 倍数）也占满一个 32-lane 槽，直接用线程数除法（<code>floor(1024/ThreadsPerGroup)</code>）在非 32 倍数时会算出错误的乐观值。</blockquote>

<pre><code>第0步：从 Shader 声明推导基础量
  ThreadsPerGroup = Nx × Ny × Nz               ← [numthreads] 声明   单位：线程/组
  WarpsPerGroup   = ceil(ThreadsPerGroup / 32)  ← Turing 32线程/Warp  单位：Warp/组

第1步：四大独立硬约束，各自能塞「多少组」——四个商的单位统一是「组/SM」
  分子 = SM 该类资源总量，分母 = 每组消耗量
  GroupsByBlockLimit  = 16                                 ← 16 块/SM     ÷ 1 组      = 组/SM
  GroupsByWarps       = floor( 32 / WarpsPerGroup )       ← 32 Warp/SM   ÷ Warp/组   = 组/SM
  GroupsByRegisters   = floor( 65536 / RegistersPerGroup ) ← 65536 GPR/SM ÷ GPR/组    = 组/SM
  GroupsByShared      = (SharedPerGroup == 0)
                      ? INF                                ← 未用 groupshared 则不约束
                      : floor( 65536 / SharedPerGroup )    ← 64KB/SM      ÷ B/组      = 组/SM

第2步：取最小值 → 真正能同时驻留的组数（单位：组/SM）
  ResidentGroups = min( GroupsByBlockLimit,
                        GroupsByWarps,
                        GroupsByRegisters,
                        GroupsByShared )        ← 四个「组/SM」取 min，仍是「组/SM」

第3步：换算 Warp 数与 Occupancy（单位逐级转换）
  ResidentWarps = ResidentGroups × WarpsPerGroup
                = (组/SM) × (Warp/组) = Warp/SM
  Occupancy     = ResidentWarps / 32
                = (Warp/SM) ÷ (32 Warp/SM) = 无单位比率（即百分比）</code></pre>

<!-- 单位换算流程图 -->
<div class="gpu-diagram">
  <div class="gpu-diagram-title">Occupancy 单位换算流程图 — 单位如何逐级转换</div>
  <div class="diagram-struct">

    <div class="ds-outer" style="border-color:var(--accent)">
      <span class="ds-outer-title">第 0 步 · 基础量（换算起点）</span>
      <div class="ds-row">
        <div class="ds-block">
          <span class="ds-block-title">ThreadsPerGroup</span>
          <span class="ds-block-detail">= Nx × Ny × Nz<br><span class="ds-badge accent">线程/组</span></span>
        </div>
        <div class="ds-block" style="background:#f0f7f6">
          <span class="ds-block-title">ceil( ÷ 32 )</span>
          <span class="ds-block-detail">每 Warp 固定 32 线程<br>残量也算一个 Warp</span>
        </div>
        <div class="ds-block ds-block-func">
          <span class="ds-block-title">WarpsPerGroup</span>
          <span class="ds-block-detail"><span class="ds-badge purple">Warp/组</span></span>
        </div>
      </div>
    </div>

    <div style="text-align:center;color:var(--accent);font-weight:900;padding:6px 0">▼ 第 1 步</div>

    <div class="ds-outer" style="border-color:var(--green)">
      <span class="ds-outer-title">第 1 步 · 四大独立硬约束 → 各自算出「组/SM」</span>
      <div class="ds-row">
        <div class="ds-block">
          <span class="ds-block-title">GroupsByBlockLimit</span>
          <span class="ds-block-detail">16 块/SM ÷ 1 组<br><span class="ds-badge accent">= 组/SM</span></span>
        </div>
        <div class="ds-block">
          <span class="ds-block-title">GroupsByWarps</span>
          <span class="ds-block-detail">32 Warp/SM ÷ Warp/组<br><span class="ds-badge accent">= 组/SM</span></span>
        </div>
        <div class="ds-block">
          <span class="ds-block-title">GroupsByRegisters</span>
          <span class="ds-block-detail">65536 GPR/SM ÷ GPR/组<br><span class="ds-badge accent">= 组/SM</span></span>
        </div>
        <div class="ds-block">
          <span class="ds-block-title">GroupsByShared</span>
          <span class="ds-block-detail">64KB/SM ÷ B/组<br><span class="ds-badge accent">= 组/SM</span></span>
        </div>
      </div>
    </div>

    <div style="text-align:center;color:var(--accent);font-weight:900;padding:6px 0">▼ 第 2 步</div>

    <div class="ds-outer" style="border-color:var(--yellow)">
      <span class="ds-outer-title">第 2 步 · 取最紧约束 → 真正能同时驻留的组数</span>
      <div class="ds-row">
        <div class="ds-block ds-block-highlight">
          <span class="ds-block-title">ResidentGroups = min( 四个「组/SM」 )</span>
          <span class="ds-block-detail"><span class="ds-badge yellow">组/SM</span><br>单位没变——四个同单位取最小值</span>
        </div>
      </div>
    </div>

    <div style="text-align:center;color:var(--accent);font-weight:900;padding:6px 0">▼ 第 3 步</div>

    <div class="ds-outer" style="border-color:var(--green)">
      <span class="ds-outer-title">第 3 步 · 换算为 Warp 数，再算 Occupancy</span>
      <div class="ds-row">
        <div class="ds-block">
          <span class="ds-block-title">ResidentWarps</span>
          <span class="ds-block-detail">= ResidentGroups × WarpsPerGroup<br>= 组/SM × Warp/组<br><span class="ds-badge accent">= Warp/SM</span></span>
        </div>
        <div class="ds-block" style="background:#f0f7f6">
          <span class="ds-block-title">÷ 32（SM 最大 Warp 数）</span>
          <span class="ds-block-detail">即 32 Warp/SM</span>
        </div>
        <div class="ds-block ds-block-func">
          <span class="ds-block-title">Occupancy</span>
          <span class="ds-block-detail">= Warp/SM ÷ Warp/SM<br><span class="ds-badge purple">无单位（百分比）</span></span>
        </div>
      </div>
    </div>

  </div>
  <div class="gpu-diagram-note gpu-diagram-note-accent">
    核心：第 1 步四个商的单位全是「组/SM」，所以第 2 步才能直接 min 比较大小；第 3 步乘「Warp/组」把单位约成「Warp/SM」，最后除以 32 Warp/SM，单位相消得到纯比率。
  </div>
</div>

**为什么 Occupancy 用 Warp 来衡量？**因为 Occupancy 的物理意义是"Warp 调度槽的利用率"——Warp 才是 SM 调度器直接派发指令的硬件单元。SM 有 4 个 Warp 调度器，每个周期从就绪 Warp 中挑选派发指令。驻留的 Warp 越多，调度器越容易找到就绪的 Warp 来隐藏访存延迟，计算单元越不容易空转。Block 槽、寄存器、Shared Memory 都是"入场门票"——它们不足的最终后果都是"能入场的 Block 少了 → 能拆出的 Warp 少了 → 调度器手里的 Warp 不够 → 延迟隐藏能力下降"。所以最终统一折算成 Warp 利用率（Occupancy）来衡量。

<div class="table-wrap"><table>
<thead><tr><th>约束维度</th><th>硬件本质</th><th>Turing 单 SM 上限</th><th>为什么卡住</th><th>优化方向</th></tr></thead>
<tbody>
<tr><td>Block 管理槽</td><td>同步屏障单元 + 块状态表条目</td><td>16 个 Block/SM</td><td>即使每组极小（1 Warp、零 shared），SM 也不能登记超过 16 个 Block</td><td>增大每组线程数，把多个小 Block 合并成大 Block，摊薄 Block 槽开销</td></tr>
<tr><td>线程/Warp 槽</td><td>lane 执行槽（每 Warp 固定 32 lane）</td><td>1024 线程/SM = 32 Warp/SM</td><td>SM 最大线程数 1024 与最大 Warp 数 32 是同一 lane 槽的两种单位；残量 Warp（线程数非32倍数）也占满一个完整 32-lane 槽</td><td>组大小设为 32 的整数倍以消除残量 Warp；调整组大小平衡 Warp 数和 Block 槽</td></tr>
<tr><td>寄存器</td><td>物理寄存器文件</td><td>65536 个 GPR/SM（256KB）</td><td>最常遇到的瓶颈：变量太多把寄存器撑满。硬件按 Warp 粒度分配，有分配粒度，手算只能近似</td><td>减少活跃局部变量、拆分大结构体、缩短变量生命周期、用 <code>reduce</code> 寄存器压力</td></tr>
<tr><td>Shared Memory</td><td>片上共享存储（与 L1 统一）</td><td>64 KB/SM</td><td>多组共用同一块片上 SRAM；D3D12 单组还有 32KB 额外上限</td><td>减小 groupshared 数组、用 L1 cacheable 读取替代、或拆分 Tile 分批处理</td></tr>
</tbody>
</table></div>

<blockquote class="note">精确值以目标 GPU 上编译后的 Shader 和 PIX/Nsight 实测为准。手算用于建立上限直觉和快速定位瓶颈。</blockquote>

### 3.x Warp 寄存器分配完整生命周期 {#sec3-x}

#### 核心原则

<div class="table-wrap"><table>
<thead><tr><th>#</th><th>原则</th><th>说明</th></tr></thead>
<tbody>
<tr><td>1</td><td><strong>编译期定用量</strong></td><td>编译器 (DXC / FXC) 在编译期确定每个线程的寄存器数</td></tr>
<tr><td>2</td><td><strong>运行期静态独占</strong></td><td>Warp 驻留 SM 期间，寄存器不增减、不共享、不回收</td></tr>
<tr><td>3</td><td><strong>以 Warp 为单位预留</strong></td><td>寄存器不是按线程分配，而是以整个 Warp 为单位向 SM 批量申请</td></tr>
<tr><td>4</td><td><strong>Block 级批量调度</strong></td><td>实际调度中，按整个 Block 一次性预留所有 Warp 的寄存器</td></tr>
</tbody></table></div>

#### 分配公式

<div class="card">
<div class="card-title"><span class="badge badge-green">Warp 寄存器计算公式</span></div>
<pre><code>单 Warp 寄存器占用  = 单线程寄存器数 × 32 lane        // 单位：GPR/Warp
单 Block 寄存器占用 = Warp/Block × 单 Warp 占用      // 单位：GPR/Block
最大驻留 Warp (寄存器约束) = floor(65536 GPR/SM ÷ 单 Warp 占用)   // 单位：Warp/SM</code></pre>
</div>

#### 完整生命周期（5 阶段）

<ol class="step-flow">
<li><span class="step-num sm">1</span><strong>编译期</strong> — 编译器分析变量生命周期，复用寄存器。输出：单线程 N 个 GPR。</li>
<li><span class="step-num sm">2</span><strong>启动期</strong> — 驱动核算：单 Warp = 32×N；单 Block = Block内Warp数 × 单Warp。</li>
<li><span class="step-num sm">3</span><strong>调度期</strong> — Work Distributor 分配 Block 到 SM。SM 校验资源（寄存器 + SMEM + 槽位）是否满足。</li>
<li><span class="step-num sm">4</span><strong>运行期</strong> — 寄存器独占不变。Warp 调度器在就绪 Warp 间轮转，切换只需改指针（零周期）。</li>
<li><span class="step-num sm">5</span><strong>退役期</strong> — Block 内全部 Warp 完成 → SM 一次性释放该 Block 的所有寄存器 + SMEM。</li>
</ol>

### 3.y 不同寄存器用量的 Occupancy 影响 {#sec3-y}

<div class="table-wrap">
<table>
<thead><tr><th>单线程寄存器</th><th>单 Warp (×32)</th><th>寄存器约束 Warp</th><th>Occupancy (Turing)</th></tr></thead>
<tbody>
<tr><td>4</td><td>128</td><td>512 → 截断为 32</td><td><span class="badge badge-green">100%</span></td></tr>
<tr><td>10</td><td>320</td><td>204 → 截断为 32</td><td><span class="badge badge-green">100%</span></td></tr>
<tr><td>32</td><td>1,024</td><td>64 → 截断为 32</td><td><span class="badge badge-green">100%</span></td></tr>
<tr><td>40</td><td>1,280</td><td>51 → 截断为 32</td><td><span class="badge badge-green">≤100%</span></td></tr>
<tr><td>64</td><td>2,048</td><td>32</td><td><span class="badge badge-green">≤100%</span></td></tr>
<tr><td>100</td><td>3,200</td><td>20</td><td><span class="badge badge-yellow">≤62.5%</span></td></tr>
<tr><td>128</td><td>4,096</td><td>16</td><td><span class="badge badge-red">≤50%</span></td></tr>
<tr><td>200</td><td>6,400</td><td>10</td><td><span class="badge badge-red">≤31.3%</span></td></tr>
</tbody></table></div>

<blockquote class="note"><strong>解读：</strong>上述只是寄存器总量除法给出的上界；实际还要按 block/warp 的寄存器分配粒度向上取整，并与 Block管理槽、线程/Warp槽、寄存器、shared-memory 四大独立硬约束取最小值。注意「1024 线程/SM」与「32 Warp/SM」是同一 lane 槽的两种单位——32 Warp &times; 32 Lane = 1024 线程，不是两个独立约束。Turing 最大 32 warps，因此 64 regs/thread 的寄存器理论上界仍是 100%，旧版 50% 已修正。</blockquote>

### 3.3 两个完整案例对比 {#sec3-4}

<div class="card"><div class="card-title"><span class="badge badge-green">案例 A</span> groupshared = 8KB，无瓶颈 → Occupancy 100%</div>
<pre><code>// [numthreads(128, 1, 1)]  ·  RegPerThread = 32  ·  SharedPerGroup = 8KB

ThreadsPerGroup = 128
WarpsPerGroup   = 4           (128÷32=4，无残量Warp)

第1步——四大独立硬约束各自算：
GroupsByBlockLimit  = 16                                     ← Block管理槽
GroupsByWarps       = floor(32 / 4)                         = 8  ← 线程/Warp槽
GroupsByRegisters   = floor(65536 / (128×32))                = 16 ← 寄存器池（忽略分配粒度）
GroupsByShared      = floor(65536 / 8192)                   = 8  ← Shared池

第2步——取最小值：
ResidentGroups = min(16, 8, 16, 8) = 8

第3步——换算：
ResidentWarps  = 8 × 4 = 32 Warp
Occupancy      = 32 / 32 = 100%

→ 四大约束全部充足，线程/Warp槽打满，SM达到此配置的资源驻留上限。</code></pre></div>

<div class="card"><div class="card-title"><span class="badge badge-red">案例 B</span> groupshared = 16KB，Shared 成为瓶颈 → Occupancy 仅 50%</div>
<pre><code>// [numthreads(128, 1, 1)]  ·  RegPerThread = 32  ·  SharedPerGroup = 16KB

ThreadsPerGroup = 128          ← 来源：[numthreads(128,1,1)]，开发者自定义
WarpsPerGroup   = 4            ← 128÷32=4，后续所有×4均源于此
RegPerThread    = 32           ← 来源：DXC编译产物，取决于局部变量数量
SharedPerGroup  = 16384 Byte   ← 来源：Shader手写groupshared数组，16×1024

第1步——四大独立硬约束各自算：
GroupsByBlockLimit  = 16                                          ← Block管理槽
GroupsByWarps       = floor(32 / 4)                             = 8  ← 线程/Warp槽
GroupsByRegisters   = floor(65536 / (128×32))                   = 16 ← 寄存器池
GroupsByShared      = floor(65536 / 16384)                      = 4  ← Shared池，最紧！

第2步——取最小值：
ResidentGroups = min(16, 8, 16, 4) = 4   ← 卡在Shared Memory

第3步——换算：
ResidentWarps  = 4组 × 4 Warp/组 = 16 Warp
Occupancy      = 16 ÷ 32 = 50%

→ 寄存器和Warp槽都有余量，但16KB groupshared限制了驻留数，线程/Warp槽只用了一半。</code></pre></div>

<blockquote class="warning"><strong>瓶颈定位结论：</strong>案例 B 的寄存器（16组余量）和 Warp 调度槽（8组余量）均有余量，但 Shared Memory 只允许 4 组同时驻留。如果 Shader 已经计算密集、设备内存访问很少，应优先砍掉或缩小 groupshared 来释放并行度。</blockquote>

### 3.4 直接套用的通用公式（四大独立硬约束） {#sec3-5}

<pre><code>// ═══ 输入：你的 Shader 参数 ═══
ThreadsPerGroup = Nx × Ny × Nz           // [numthreads] 声明的每组线程总数
RegPerThread    = ?                       // 从最终目标 ISA/厂商分析器或 profiler 取得
SharedPerGroup  = ?                       // Shader 中 groupshared 数组的字节数，0 表示未使用

// ═══ 输出：Occupancy ═══
WarpsPerGroup    = ceil(ThreadsPerGroup / 32)     // 残量Warp也算一个

// 四大独立硬约束，分别算能放几组
GroupsByBlockLimit = 16                           // Block管理槽：同步屏障+状态表
GroupsByWarps      = floor(32 / WarpsPerGroup)    // 线程/Warp槽：1024线程/SM = 32 Warp/SM（同一约束）
GroupsByRegisters  = floor(65536 / (ThreadsPerGroup × RegPerThread))  // 寄存器池（手算近似）
GroupsByShared     = (SharedPerGroup == 0)
                   ? 9999                         // 未使用则不约束（返回大数，min会自动忽略）
                   : floor(65536 / SharedPerGroup) // Shared池：64KB/SM

// 取最紧的约束
ResidentGroups = min(GroupsByBlockLimit, GroupsByWarps,
                     GroupsByRegisters, GroupsByShared)
ResidentWarps  = ResidentGroups × WarpsPerGroup   // GroupsByWarps已保证 ≤32，无需再min
Occupancy      = ResidentWarps / 32               // Turing最大常驻Warp = 32</code></pre>

## 4. 内存与资源层级 {#sec4}

<!-- DIAGRAM 6: 内存层级金字塔 -->
<div class="gpu-diagram">
  <div class="gpu-diagram-title">GPU 内存层级 — Memory Hierarchy Pyramid</div>
  <div class="mempyr-container">
    <div class="mempyr-layer mempyr-l1 mempyr-reg">
      <div class="mempyr-info"><span class="mempyr-name">Register 寄存器</span><span class="mempyr-desc">每 Thread 的值 · SM 片上</span><span class="mempyr-latency">最低延迟层级</span></div>
      <span class="mempyr-size">64K × 32-bit / SM</span>
    </div>
    <div class="mempyr-layer mempyr-l2 mempyr-shared">
      <div class="mempyr-info"><span class="mempyr-name">groupshared 共享内存</span><span class="mempyr-desc">每 ThreadGroup 独立实例 · 显式同步</span><span class="mempyr-latency">低延迟，可能有 Bank Conflict</span></div>
      <span class="mempyr-size">HLSL &le; 32 KB / 组</span>
    </div>
    <div class="mempyr-layer mempyr-l3 mempyr-l1cache">
      <div class="mempyr-info"><span class="mempyr-name">L1 / Texture Cache</span><span class="mempyr-desc">Turing 与 Shared Memory 共用 96KB 物理池</span><span class="mempyr-latency">硬件管理</span></div>
      <span class="mempyr-size">32 KB 或 64 KB L1</span>
    </div>
    <div class="mempyr-layer mempyr-l4 mempyr-l2cache">
      <div class="mempyr-info"><span class="mempyr-name">L2 Cache</span><span class="mempyr-desc">全 GPU 共享 · GPU 芯片片上</span><span class="mempyr-latency">容量与延迟依芯片而变</span></div>
      <span class="mempyr-size">具体型号决定</span>
    </div>
    <div class="mempyr-layer mempyr-l5 mempyr-vram">
      <div class="mempyr-info"><span class="mempyr-name">设备可见资源内存</span><span class="mempyr-desc">SRV / UAV / CBV，经缓存层级访问</span><span class="mempyr-latency">最高延迟层级</span></div>
      <span class="mempyr-size">堆类型与设备决定</span>
    </div>
  </div>
  <div class="gpu-diagram-note">图中只表达相对层级；精确 cycle 数受指令、访问模式、缓存命中、竞争和具体 GPU 影响，D3D12 规范不承诺固定延迟。</div>
</div>

### 4.1 层级表

<div class="table-wrap">
<table>
<thead><tr><th>层级</th><th>类型</th><th>可见范围</th><th>管理者</th><th>关键约束</th></tr></thead>
<tbody>
<tr><td>1</td><td><span class="badge badge-green">Register</span></td><td>单 Thread 的值</td><td>编译器/硬件</td><td>活跃值多会增加寄存器压力；并非“0 延迟”</td></tr>
<tr><td>2</td><td><span class="badge badge-blue">groupshared</span></td><td>单 ThreadGroup</td><td>Shader 显式索引和同步</td><td>32KB/组；Bank Conflict；影响常驻组数</td></tr>
<tr><td>3</td><td><span class="badge badge-yellow">L1 / Texture</span></td><td>硬件局部缓存</td><td>硬件/驱动</td><td>是否命中及缓存策略不是 HLSL 语义保证</td></tr>
<tr><td>4</td><td><span class="badge badge-yellow">L2</span></td><td>GPU 范围缓存</td><td>硬件</td><td>容量、带宽和命中率依 GPU 而变</td></tr>
<tr><td>5</td><td><span class="badge badge-red">资源内存</span></td><td>设备可见</td><td>D3D12 资源/堆 + 硬件</td><td>全局地址不代表自动跨线程同步；仍需原子与 barrier</td></tr>
</tbody>
</table>
</div>

### 4.2 内存访问链路

<div class="diagram-struct">
  <div class="ds-outer" style="border-color:var(--accent)">
    <span class="ds-outer-title">HLSL 可见对象</span>
    <div class="ds-row">
      <div class="ds-block ds-block-func" style="text-align:center;flex:1">
        <span class="ds-block-title">局部值</span>
        <span class="ds-block-detail">通常寄存器；编译器也可能重算或 spill</span>
      </div>
    </div>
    <div class="ds-row">
      <div class="ds-block ds-block-accent" style="text-align:center;flex:1">
        <span class="ds-block-title">groupshared</span>
        <span class="ds-block-detail">组内共享；按数据依赖选择组内 barrier</span>
      </div>
    </div>
    <div class="ds-row">
      <div class="ds-block ds-block-highlight" style="text-align:center;flex:1">
        <span class="ds-block-title">SRV / UAV / CBV</span>
        <span class="ds-block-detail">设备资源；L1/L2 是透明硬件实现层</span>
      </div>
    </div>
  </div>
</div>

### 4.3 各内存的 D3D12/HLSL 对应

<div class="table-wrap">
<table>
<thead><tr><th>硬件内存</th><th>HLSL 声明 / 语义</th><th>D3D12 资源</th></tr></thead>
<tbody>
<tr><td>Register</td><td>局部变量</td><td>（编译器自动管理）</td></tr>
<tr><td>groupshared</td><td><code>groupshared uint data[256];</code></td><td>（Shader 内部声明）</td></tr>
<tr><td>资源读取</td><td><code>StructuredBuffer&lt;T&gt;</code>, <code>ByteAddressBuffer</code></td><td>SRV 描述符</td></tr>
<tr><td>资源读写</td><td><code>RWStructuredBuffer&lt;T&gt;</code>, <code>RWByteAddressBuffer</code></td><td>UAV 描述符</td></tr>
<tr><td>常量数据</td><td><code>cbuffer MyCB : register(b0)</code></td><td>CBV 或根常量</td></tr>
<tr><td>纹理读取</td><td><code>Texture2D&lt;float4&gt;</code></td><td>SRV 描述符</td></tr>
</tbody>
</table>
</div>

### 4.4 groupshared 使用场景与决策指南 {#sec4-4}

#### 前置核心特性

<div class="table-wrap"><table><thead><tr><th>特性</th><th>含义</th></tr></thead><tbody>
<tr><td><strong>位置</strong></td><td>SM 片上、程序显式管理的存储；访问代价通常低于片外内存，但受 Bank Conflict、同步、占用率和架构影响</td></tr>
<tr><td><strong>作用域</strong></td><td>仅同一个 ThreadGroup 内所有线程可读可写，跨 Block 完全隔离</td></tr>
<tr><td><strong>生命周期</strong></td><td>Block 全部线程执行完毕直接销毁；持久化必须手动写入 UAV 资源</td></tr>
<tr><td><strong>分配规则</strong></td><td>按整块 Block 占用 SM 共享内存池；占用量直接影响常驻 Block/Warp 数</td></tr>
<tr><td><strong>D3D12 硬上限</strong></td><td>单组 groupshared ≤ 32768 Byte (32 KB)；SM 物理池更大（Turing 64 KB），允许同时驻留多组</td></tr>
</tbody></table></div>

#### 一、推荐使用 groupshared 的五类场景

<div class="card"><div class="card-title"><span class="badge badge-green">场景 1</span> 组内多线程重复读取同一块设备内存数据</div>
<p><strong>问题：</strong>Block 内上百条线程反复访问 SRV/UAV 同一数组区域，每条线程都走设备内存链路，带宽和延迟高。</p>
<p><strong>做法：</strong>少量线程一次性把数据批量加载进 <code>groupshared</code>；<code>GroupMemoryBarrierWithGroupSync()</code> 后全组直接从片上读取，一次设备访问全组复用。</p>
<p><strong>典型：</strong>高斯模糊、纹理下采样、卷积滤波。</p></div>

<div class="card"><div class="card-title"><span class="badge badge-blue">场景 2</span> 线程组内并行归约（求和 / 最大 / 最小）</div>
<p>Block 内 128 线程统计一组数据总和或极值：各线程可把局部结果写入 groupshared 后逐层合并，也可先用 Wave intrinsic 再跨 Wave 汇总。没有 groupshared 不代表“只能写回显存并串行处理”；最佳路径取决于 Wave 大小、组规模、同步和目标 GPU。</p>
<p><strong>典型：</strong>遮挡统计、粒子总量求和、包围盒极值、Mipmap 生成。</p></div>

<div class="card"><div class="card-title"><span class="badge badge-yellow">场景 3</span> 线程间临时互相传递数据（同 Block 内数据交换）</div>
<p>同 Block 不同 Warp 需要交换计算中间值：只能走 groupshared + 组屏障。不同线程的私有寄存器互相隔离，不能直接读写对方寄存器。</p>
<p><strong>典型：</strong>排序算法、BVH 局部节点重组、矩阵转置。</p></div>

<div class="card"><div class="card-title"><span class="badge badge-red">场景 4</span> 拆分超大单次设备 IO，做分块 Tile 计算</div>
<p>大图或大规模数据集一次性加载超出寄存器上限 → 拆分成 Tile，分批载入 groupshared 处理。</p>
<p><strong>典型：</strong>Nanite 集群剔除、光照 Tile 分片、粒子网格重排。</p></div>

<div class="card"><div class="card-title"><span class="badge badge-green">场景 5</span> 统一缓存分支判定条件，减少全局重复读取</div>
<p>同一 Block 内大量线程依赖同一个全局判定值做分支：把判定载入 groupshared，全组共用一份值，减少设备内存反复读取。</p></div>

#### 二、不推荐 / 禁用 groupshared 的场景

<div class="table-wrap"><table><thead><tr><th>场景</th><th>原因</th><th>后果</th></tr></thead><tbody>
<tr><td><strong>单线程独立运算，组内无数据共享</strong></td><td>线程全程独立计算，不和本组其他线程交互</td><td>白白占用 SM Shared 配额，减少常驻 Block/Warp，降低 Occupancy</td></tr>
<tr><td><strong>单组 shared 过大，成为 SM 瓶颈</strong></td><td>例如本页 Occupancy 案例中进一步增大每组用量时</td><td>寄存器有余，但 shared 限制并行驻留</td></tr>
<tr><td><strong>需要跨 Block / 跨 SM 交换数据</strong></td><td>shared 仅限本组 Block，不同 Block 即使同一个 SM 也无法互访</td><td>跨 Block 通信只能用 UAV 等设备资源 + 原子操作 + 正确的 pass/同步设计</td></tr>
<tr><td><strong>需要长久保存数据</strong></td><td>Block 执行结束 shared 直接清空，不保留任何内容</td><td>持久数据必须从 shared 拷贝到 UAV 资源</td></tr>
</tbody></table></div>

#### 三、工程决策口诀

1. 同 Block 多线程**重复读同一份设备数据** → 开 shared
2. 同 Block 线程需要**互相传值、合并统计** → 开 shared
3. 线程各算各的，互不通信、不重复读资源 → 不用 shared
4. 开 shared 后 Occupancy 暴跌，且 Shader 计算密集、设备访问很少 → 删掉 shared

#### 四、代价权衡框架

<div class="table-wrap"><table><thead><tr><th>用 shared 的收益</th><th>用 shared 的代价</th></tr></thead><tbody>
<tr><td>大幅降低设备内存读写次数</td><td>占用 SM Shared 配额，减少可驻留 Block 数</td></tr>
<tr><td>减少内存延迟</td><td>降低 Occupancy，减少可供调度器切换的备选 Warp</td></tr>
<tr><td>替代昂贵的原子操作</td><td>如果组太大或 shared 太大，可能反而成为瓶颈</td></tr>
</tbody></table></div>

**取舍原则：**

- 设备 IO 繁重 → 牺牲 Occupancy 开 shared，收益通常更高
- 算术计算繁重、几乎无设备读写 → 优先舍弃 shared，拉高常驻 Warp 打满算力
- 无法判断时：用 PIX / Nsight 对比两种版本的 GPU 耗时、吞吐和 Occupancy

#### 五、D3D12 硬性红线

<blockquote class="important">单个 ThreadGroup 的 groupshared 总大小 ≤ <strong>32768 字节 (32 KB)</strong>，超过直接编译报错。<br>硬件 SM 虽然整体拥有 64 KB 共享内存池，D3D12 对单组做了限制；多组可以共同占满 SM 物理池（Turing 上 2×32 KB = 满分）。</blockquote>

<blockquote class="note" style="border-left-color:var(--accent);background:rgba(8,127,123,.05);margin-top:16px;">
<strong>深入阅读：</strong><a href="./shared-memory.html" target="_blank" rel="noopener">GPU Shared Memory 详解 →</a>—— Bank 架构（32 Banks × 32bit）、冲突公式 gcd(S,32)、广播机制、AoS→SoA、二维数组 Padding 等工程优化方案。
</blockquote>

### 4.5 寄存器溢出（Register Spill）与编译限制 {#sec4-5}

<blockquote class="warning"><strong>Spill 是需要测量的候选瓶颈，不是唯一优先级。</strong>local-memory 访问可能命中缓存，也可能增加 DRAM 流量；降低 spill 还可能牺牲 occupancy、增加重算或拆分 pass。以目标 GPU 的实际耗时和动态内存流量判断。</blockquote>

#### 编译与运行边界

<div class="table-wrap"><table>
<thead><tr><th>场景</th><th>说明</th></tr></thead>
<tbody>
<tr><td><strong>目标代码生成</strong></td><td>后端根据 live range、目标 ISA、launch bounds/寄存器约束等决定物理 GPR、重算与 <strong>local-memory placement</strong>。255 是所列 NVIDIA Compute Capability 的最大可分配寄存器数，不是“源码超过 255 个值就必然报错”的规则。</td></tr>
<tr><td><strong>运行时驻留</strong></td><td>运行时依据编译后的每 block 寄存器、shared memory、thread/warp 与 block 槽决定驻留数；不会为了达到某个计划 Warp 数动态 spill。若一个 block 的编译后资源需求无法在 SM 上容纳，启动才会资源失败。</td></tr>
</tbody></table></div>

#### Local Memory 的本质

<div class="table-wrap"><table>
<thead><tr><th>属性</th><th>说明</th></tr></thead>
<tbody>
<tr><td><strong>地址空间</strong></td><td>线程私有的逻辑地址空间，物理后备位于设备内存</td></tr>
<tr><td><strong>访问代价</strong></td><td>取决于 L1/L2 命中、合并、依赖和可隐藏延迟，不使用固定周期数</td></tr>
<tr><td><strong>缓存路径</strong></td><td>可经 L1 / L2；必须用动态 local load/store 和 DRAM bytes 判断实际代价</td></tr>
</tbody></table></div>

#### 触发溢出的典型代码

<pre><code>// 危险：局部大数组
float4 PSMain(PSInput input) : SV_TARGET
{
    float arr[64];                    // 大局部数组；动态索引常导致 local-memory placement
    for (int i = 0; i &lt; 64; i++)
        arr[i] = sin(input.uv.x * i);
    float sum = 0;
    for (int i = 0; i &lt; 64; i++) sum += arr[i];
    return float4(sum, sum, sum, 1);
}</code></pre>

#### 避免溢出的手段

- **重写局部大数组** — 常量索引的小对象更易标量化；若数据本来是全局输入，再考虑 `StructuredBuffer` / `ByteAddressBuffer`，不要为了“避免 spill”盲目增加设备内存访问
- **Compute Shader 中评估 groupshared** — 适合组内复用，但占用 Shared 配额、需要显式同步，且不是寄存器的通用替代品
- **评估拆分复杂 Shader** — Kernel/Pass fission 可缩短 live range，也会增加中间资源、调度和带宽成本
- **控制循环展开** — 过度展开会增加临时变量，推高寄存器压力

<blockquote class="important"><strong>常见误区纠正：</strong>寄存器不够 <em>不会</em> 自动用 Shared Memory。Shared Memory 是独立的片上 SRAM，必须手动用 <code>groupshared</code> 声明，不会自动充当寄存器溢出的目标。溢出降级的目标是 <strong>Local Memory (显存)</strong>。</blockquote>

## 5. Warp 发散（Divergence）完整机制 {#sec5}

<!-- DIAGRAM 4: Warp 发散示意图 -->
<div class="gpu-diagram">
  <div class="gpu-diagram-title">Warp 发散 — SIMT Divergence 示意图</div>
  <div class="warp-container">
    <div class="warp-label">1 Warp = 32 Lane (Thread)</div>
    <div>
      <div class="warp-bars-labels"><span class="warp-bars-group-label warp-group-active">活跃 Lane (if 分支)</span><span class="warp-bars-group-label warp-group-masked">被屏蔽 Lane (Masked)</span></div>
      <div class="warp-bars-row">
        <div class="warp-bar warp-bar-active"></div><div class="warp-bar warp-bar-active"></div><div class="warp-bar warp-bar-active"></div><div class="warp-bar warp-bar-active"></div>
        <div class="warp-bar warp-bar-active"></div><div class="warp-bar warp-bar-active"></div><div class="warp-bar warp-bar-active"></div><div class="warp-bar warp-bar-active"></div>
        <div class="warp-bar warp-bar-active"></div><div class="warp-bar warp-bar-active"></div><div class="warp-bar warp-bar-active"></div><div class="warp-bar warp-bar-active"></div>
        <div class="warp-bar warp-bar-active"></div><div class="warp-bar warp-bar-active"></div><div class="warp-bar warp-bar-active"></div><div class="warp-bar warp-bar-active"></div>
        <div class="warp-bar warp-bar-masked"></div><div class="warp-bar warp-bar-masked"></div><div class="warp-bar warp-bar-masked"></div><div class="warp-bar warp-bar-masked"></div>
        <div class="warp-bar warp-bar-masked"></div><div class="warp-bar warp-bar-masked"></div><div class="warp-bar warp-bar-masked"></div><div class="warp-bar warp-bar-masked"></div>
        <div class="warp-bar warp-bar-masked"></div><div class="warp-bar warp-bar-masked"></div><div class="warp-bar warp-bar-masked"></div><div class="warp-bar warp-bar-masked"></div>
        <div class="warp-bar warp-bar-masked"></div><div class="warp-bar warp-bar-masked"></div><div class="warp-bar warp-bar-masked"></div><div class="warp-bar warp-bar-masked"></div>
      </div>
      <div class="warp-thread-indices">
        <span class="warp-tidx">0</span><span class="warp-tidx">1</span><span class="warp-tidx">2</span><span class="warp-tidx">3</span>
        <span class="warp-tidx">4</span><span class="warp-tidx">5</span><span class="warp-tidx">6</span><span class="warp-tidx">7</span>
        <span class="warp-tidx">8</span><span class="warp-tidx">9</span><span class="warp-tidx">10</span><span class="warp-tidx">11</span>
        <span class="warp-tidx">12</span><span class="warp-tidx">13</span><span class="warp-tidx">14</span><span class="warp-tidx">15</span>
        <span class="warp-tidx">16</span><span class="warp-tidx">17</span><span class="warp-tidx">18</span><span class="warp-tidx">19</span>
        <span class="warp-tidx">20</span><span class="warp-tidx">21</span><span class="warp-tidx">22</span><span class="warp-tidx">23</span>
        <span class="warp-tidx">24</span><span class="warp-tidx">25</span><span class="warp-tidx">26</span><span class="warp-tidx">27</span>
        <span class="warp-tidx">28</span><span class="warp-tidx">29</span><span class="warp-tidx">30</span><span class="warp-tidx">31</span>
      </div>
    </div>
    <div class="warp-flow-arrows"><span>&#8595;</span><span>&#8595;</span><span>&#8595;</span></div>
    <div class="warp-flow">
      <div class="warp-step warp-step-if">
        <span class="warp-step-num">1</span>
        <span class="warp-step-title">if 路径执行</span>
        <span class="warp-step-desc">Lane 0..15 执行 if 路径<br>其余 Lane 在该路径上不活跃</span>
      </div>
      <div class="warp-step warp-step-else">
        <span class="warp-step-num">2</span>
        <span class="warp-step-title">else 路径执行</span>
        <span class="warp-step-desc">Lane 16..31 执行 else 路径<br>前一步的 Lane 在该路径上不活跃</span>
      </div>
      <div class="warp-step warp-step-total">
        <span class="warp-step-num">3</span>
        <span class="warp-step-title">总耗时</span>
        <span class="warp-step-desc">Warp 需要覆盖两条被采用的路径，部分指令只有部分 Lane 产出有效结果</span>
        <span class="warp-step-warn">成本通常上升，但不能写成固定的精确加法公式</span>
      </div>
    </div>
  </div>
</div>

### 5.1 产生条件

<blockquote class="important"><strong>同一个 Wave/Warp 内的活跃 Lane 采用不同控制流路径。</strong>分支可能被编译为跳转、谓词化或其他指令序列，所以最终成本要看编译结果与目标 GPU。</blockquote>

<pre><code>// 发散示例
if (WaveGetLaneIndex() < WaveGetLaneCount() / 2) {
    result = heavy_computation_A();
} else {
    result = heavy_computation_B();
}</code></pre>

### 5.2 性能上发生了什么

1. 对某条路径发射指令时，只有采用该路径的 Lane 参与并产生有效结果。
2. 如果另一组 Lane 采用另一条路径，Warp 还需要执行那条被采用的路径。
3. 路径越长、活跃 Lane 比例越低，浪费通常越明显；短分支可能被谓词化，不能仅凭源码中的 `if` 判断代价。

### 5.3 不会产生发散的情况

<div class="table-wrap">
<table>
<thead><tr><th>情况</th><th>结论</th><th>原因</th></tr></thead>
<tbody>
<tr><td>不同 Warp 采用不同分支</td><td><span class="badge badge-green">无“同 Warp 发散”</span></td><td>每个 Warp 可独立选择下一条待发射指令</td></tr>
<tr><td>整个 Warp 进入同一分支</td><td><span class="badge badge-green">Lane 利用率完整</span></td><td>该路径上没有因控制流而关闭的 Lane</td></tr>
<tr><td><code>if (uniform_condition)</code></td><td><span class="badge badge-green">通常不发散</span></td><td>条件对 Wave 中所有活跃 Lane 相同</td></tr>
</tbody>
</table>
</div>

### 5.4 常见优化方向

<div class="card">
<div class="card-title"><span class="badge badge-green">方向一</span> 提高相邻工作的相似性</div>
<p>在明确知道目标平台线程到 Warp 的映射时，可把走同一路径的数据尽量集中。要同时评估排序成本与内存访问局部性，不能一概称为“最优解”。</p>
</div>
<div class="card">
<div class="card-title"><span class="badge badge-blue">方向二</span> 用 Wave 协作减少重复工作</div>
<p>投票、归约和前缀计数可以减少原子操作或 <code>groupshared</code> 往返，但并不会自动消除任意分支。§6 给出一个完整的紧凑输出示例。</p>
</div>
<div class="card">
<div class="card-title"><span class="badge badge-yellow">方向三</span> 比较分支与无分支版本</div>
<pre><code>// 分支版本
float result = (condition) ? valueA : valueB;

// 无分支候选；可能同时计算 A/B，语义和成本未必更好
float result = lerp(valueB, valueA, float(condition));</code></pre>
<p>编译器可能已经把短分支谓词化。用算术替代后还要注意 NaN、异常值以及两侧表达式是否都会被求值，必须以反汇编和测量为准。</p>
</div>

### 5.5 Pixel Shader 中的 Warp Divergence

Pixel Shader 同样按 Wave 执行，但它没有 Compute Shader 的显式 ThreadGroup：

- 在 NVIDIA Turing 上一个 Warp 有 32 Lane，但 Lane 可能对应像素调用、2x2 Quad 的 helper lane 等，不能简单写成“32 个可见像素”。
- 光栅化 tile 不是隐式 ThreadGroup；Pixel Shader 没有 `groupshared` 和组屏障。
- `discard`/`clip()`、覆盖率、三角形边缘及材质分支都可能降低活跃 Lane 比例。

<blockquote class="note" style="margin-top:20px;"><strong>GroupIndex 不是 Lane ID：</strong><code>SV_GroupIndex</code> 描述 ThreadGroup 内的位置；<code>WaveGetLaneIndex()</code> 描述当前 Wave 内的位置。两者属于不同层级，HLSL 可移植代码不能拿 <code>GroupIndex % 32</code> 冒充 Lane ID。针对 NVIDIA Turing 做性能分析时，官方 CUDA 模型确实把连续展平线程放进 32 线程 Warp，但正确性代码仍应使用 Wave Intrinsics 查询 Lane。</blockquote>

## 6. Wave Intrinsics（Shader Model 6.0+） {#sec6}

<blockquote class="note">Wave Intrinsics 是 HLSL 对“协同执行的一组 Lane”提供的可移植接口。NVIDIA 把本机执行组称为 Warp，但不要把 HLSL Wave 在所有设备上都写死为 32 Lane。</blockquote>

### 6.1 基础查询

<div class="table-wrap">
<table>
<thead><tr><th>内置函数</th><th>返回值</th><th>说明</th></tr></thead>
<tbody>
<tr><td><code>WaveGetLaneCount()</code></td><td><code>uint</code></td><td>当前架构/实现采用的 Wave Lane 总数；Turing 为 32，通用 HLSL 不应假定固定值</td></tr>
<tr><td><code>WaveGetLaneIndex()</code></td><td><code>uint</code></td><td>当前 Lane 在 Wave 中的索引，范围是 0..<code>WaveGetLaneCount()-1</code></td></tr>
<tr><td><code>WaveIsFirstLane()</code></td><td><code>bool</code></td><td>当前 Lane 是否为<strong>索引最小的活跃 Lane</strong>，不保证一定是 Lane 0</td></tr>
</tbody>
</table>
</div>

### 6.2 数据共享

<div class="table-wrap">
<table>
<thead><tr><th>内置函数</th><th>说明</th></tr></thead>
<tbody>
<tr><td><code>WaveReadLaneAt(value, laneIndex)</code></td><td>读取指定 Lane 的 value</td></tr>
<tr><td><code>WaveReadLaneFirst(value)</code></td><td>读取第一条活跃 Lane 的 value</td></tr>
</tbody>
</table>
</div>

<pre><code>// 活跃 Lane 读取“索引最小的活跃 Lane”的 localValue
uint baseValue = WaveReadLaneFirst(localValue);</code></pre>

### 6.3 跨 Lane 归约（Reduction）

<blockquote class="note">Wave 归约通常能省去显式 <code>groupshared</code> 和组屏障，但 HLSL 不保证它一定编译成“单条机器指令”或固定延迟。收益应在目标 GPU 上测量。</blockquote>

<div class="table-wrap">
<table>
<thead><tr><th>内置函数</th><th>操作</th></tr></thead>
<tbody>
<tr><td><code>WaveActiveSum(val)</code></td><td>求和</td></tr>
<tr><td><code>WaveActiveMin(val)</code></td><td>最小值</td></tr>
<tr><td><code>WaveActiveMax(val)</code></td><td>最大值</td></tr>
<tr><td><code>WaveActiveProduct(val)</code></td><td>乘积</td></tr>
<tr><td><code>WaveActiveBitAnd(val)</code></td><td>位与</td></tr>
<tr><td><code>WaveActiveBitOr(val)</code></td><td>位或</td></tr>
<tr><td><code>WaveActiveBitXor(val)</code></td><td>位异或</td></tr>
<tr><td><code>WaveActiveAllEqual(val)</code></td><td>所有 Lane 值相同？</td></tr>
</tbody>
</table>
</div>

### 6.4 前缀和（Prefix Sum）

<div class="table-wrap">
<table>
<thead><tr><th>内置函数</th><th>说明</th></tr></thead>
<tbody>
<tr><td><code>WavePrefixSum(val)</code></td><td>当前 Lane 之前所有 Lane 的 val 之和（不含自己）</td></tr>
<tr><td><code>WavePrefixCountBits(mask)</code></td><td>当前 Lane 之前 mask 中置位的 Lane 数量</td></tr>
<tr><td><code>WavePrefixProduct(val)</code></td><td>当前 Lane 之前所有 Lane 的 val 乘积</td></tr>
</tbody>
</table>
</div>

<pre><code>// 示例：每个 Wave 只做一次全局原子加，然后紧凑写出 emit=true 的元素
bool emit = ShouldEmit(value);
uint emitCount = WaveActiveCountBits(emit);
uint waveBase = 0;

if (WaveIsFirstLane())
{
    InterlockedAdd(OutputCount[0], emitCount, waveBase);
}

waveBase = WaveReadLaneFirst(waveBase);
uint localOffset = WavePrefixCountBits(emit);

if (emit)
{
    Output[waveBase + localOffset] = value;
}</code></pre>

### 6.5 投票（Ballot / Vote）

<div class="table-wrap">
<table>
<thead><tr><th>内置函数</th><th>说明</th></tr></thead>
<tbody>
<tr><td><code>WaveActiveBallot(cond)</code></td><td>返回 uint4 (128bit) 位掩码，每位对应一个 Lane</td></tr>
<tr><td><code>WaveActiveAnyTrue(cond)</code></td><td>是否有任一 Lane 的 cond 为 true</td></tr>
<tr><td><code>WaveActiveAllTrue(cond)</code></td><td>是否所有 Lane 的 cond 都为 true</td></tr>
<tr><td><code>WaveActiveCountBits(cond)</code></td><td>统计 cond 为 true 的 Lane 数量</td></tr>
</tbody>
</table>
</div>

### 6.6 Wave 大小与可移植性

<div class="table-wrap">
<table>
<thead><tr><th>场景</th><th>正确做法</th></tr></thead>
<tbody>
<tr><td>通用 Shader Model 6.x</td><td>运行时用 <code>WaveGetLaneCount()</code>；应用可查询设备报告的 Wave lane 范围</td></tr>
<tr><td>NVIDIA Turing 专用优化</td><td>可以基于 32-Lane Warp 分析性能，但应明确目标平台</td></tr>
<tr><td>Shader Model 6.6 Compute</td><td>可用 <code>[WaveSize(N)]</code> 指定 Shader 兼容的受支持 Wave 大小；若设备不支持，PSO 验证失败</td></tr>
</tbody>
</table>
</div>

<pre><code>// 跨厂商安全写法：使用 WaveGetLaneCount() 动态适配
uint laneCount = WaveGetLaneCount();

// 仅当算法确实要求并且目标设备支持时：
[WaveSize(32)]
[numthreads(128, 1, 1)]
void CSMain(...) { /* ... */ }</code></pre>

<blockquote class="important">多数 Wave 操作针对当前活跃 Lane。提前 <code>return</code>、控制流发散、helper lane 和不完整 Wave 都会影响参与集合；不要默认 Lane 0 一定活跃，也不要默认整个 ThreadGroup 在同一个 Wave 中。</blockquote>

## 7. D3D12 API 完整映射 {#sec7}

### 7.1 Compute Shader 系统值

<div class="table-wrap">
<table>
<thead><tr><th>系统值</th><th>维度</th><th>语义</th><th>所属层级</th></tr></thead>
<tbody>
<tr><td><code>SV_DispatchThreadID</code></td><td><code>uint3</code></td><td>Dispatch 内的三维线程坐标</td><td>Thread（Grid维度）</td></tr>
<tr><td><code>SV_GroupID</code></td><td><code>uint3</code></td><td>线程块在 Grid 中的三维编号</td><td>ThreadGroup（Grid维度）</td></tr>
<tr><td><code>SV_GroupThreadID</code></td><td><code>uint3</code></td><td>线程在线程块内部的局部 ID</td><td>Thread（ThreadGroup维度）</td></tr>
<tr><td><code>SV_GroupIndex</code></td><td><code>uint</code></td><td>块内一维扁平索引，x 最快；与 Lane ID 不是同一语义</td><td>Thread（ThreadGroup维度）</td></tr>
</tbody>
</table>
</div>

### 7.2 C++ 侧资源状态与依赖

<pre><code>// 资源此前作为 SRV 读取，现在要作为 UAV 写入：先做状态转换
D3D12_RESOURCE_BARRIER barrier = {};
barrier.Type  = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
barrier.Transition.pResource   = uavResource;
barrier.Transition.StateBefore = D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE;
barrier.Transition.StateAfter  = D3D12_RESOURCE_STATE_UNORDERED_ACCESS;
barrier.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
cmdList->ResourceBarrier(1, &barrier);

// 绑定并记录 Dispatch
cmdList->SetPipelineState(computePSO);
cmdList->SetComputeRootSignature(rootSig);
cmdList->SetComputeRootConstantBufferView(0, cbvAddress);
cmdList->SetComputeRootDescriptorTable(1, srvGpuHandle);
cmdList->SetComputeRootDescriptorTable(2, uavGpuHandle);
cmdList->Dispatch(groupCountX, groupCountY, groupCountZ);

// 情况 A：后续把同一资源作为 SRV 读取，用状态转换表达依赖
barrier.Transition.StateBefore = D3D12_RESOURCE_STATE_UNORDERED_ACCESS;
barrier.Transition.StateAfter  = D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE;
cmdList->ResourceBarrier(1, &barrier);

// 情况 B：资源继续保持 UAV 状态，且后续 Dispatch 依赖前面的 UAV 访问，
// 则在两个 Dispatch 之间插入 UAV barrier：
D3D12_RESOURCE_BARRIER uavBarrier = {};
uavBarrier.Type = D3D12_RESOURCE_BARRIER_TYPE_UAV;
uavBarrier.UAV.pResource = uavResource;
cmdList->ResourceBarrier(1, &uavBarrier);</code></pre>

<blockquote class="note">不需要把 UAV barrier 和同一资源的后续状态转换机械地叠加。先确定后续用法和真实数据依赖，再选择对应 barrier；无依赖的 Dispatch 保留并行机会。</blockquote>

### 7.3 Shader 侧标准模板

<pre><code>// 输入
StructuredBuffer&lt;MyInput&gt;   InputBuffer   : register(t0);
cbuffer DispatchParams      : register(b0) { uint TotalCount; };

// 输出
RWStructuredBuffer&lt;MyOutput&gt; OutputBuffer : register(u0);

// ThreadGroup 声明
[numthreads(64, 1, 1)]
void CSMain(uint3 tid : SV_DispatchThreadID)
{
    // Dispatch 数量向上取整时，防止最后一组越界
    if (tid.x >= TotalCount) return;

    // === 业务逻辑 ===
    MyInput  input  = InputBuffer[tid.x];
    MyOutput output = Process(input);
    OutputBuffer[tid.x] = output;
}</code></pre>

### 7.4 ThreadGroup 内同步

<pre><code>groupshared uint sharedData[64];

[numthreads(64, 1, 1)]
void CSMain(uint3 gid : SV_GroupID, uint3 gtid : SV_GroupThreadID)
{
    sharedData[gtid.x] = someValue;              // 写入 groupshared

    GroupMemoryBarrierWithGroupSync();           // 组内同步！

    uint neighborValue = sharedData[(gtid.x + 1) % 64];  // 安全读取
}</code></pre>

<blockquote class="note"><code>GroupMemoryBarrierWithGroupSync()</code> 等待组内线程都到达调用点，并完成此前的组共享内存访问。该调用位于线程组内发散分支时，行为未定义；因此所有未退出且需要参与的线程必须以一致控制流到达屏障。</blockquote>

## 8. Compute Pass 完整执行流程 {#sec8}

<blockquote class="important">硬件-软件全链路时序</blockquote>

<div class="gpu-diagram">
  <div class="gpu-diagram-title">Compute Pass 完整执行流程 — CPU → GPU 全链路</div>
  
  <div class="exec-flow">
    <div class="exec-phase" style="--phase-color:var(--accent)">
      <div class="exec-phase-head"><span class="badge badge-blue">CPU 录制</span> C++ Command List</div>
      <div class="exec-phase-body"><ol style="margin:0;padding-left:18px;font-size:13px;">
        <li>资源 Barrier (GENERIC_READ → UAV)</li>
        <li>绑定 PSO + RootSignature</li>
        <li>设置 CBV / 描述符表</li>
        <li><code>Dispatch(X,Y,Z)</code> — 录制命令，CPU 不执行 Shader</li>
      </ol></div>
    </div>
    <span class="exec-arrow">▼ Submit ▼</span>
    <div class="exec-phase" style="--phase-color:var(--green)">
      <div class="exec-phase-head"><span class="badge badge-green">GPU 执行</span> 硬件调度</div>
      <div class="exec-phase-body"><ol start="5" style="margin:0;padding-left:18px;font-size:13px;">
        <li>Command Queue 提交后 GPU 取得 Dispatch</li>
        <li>Work Distributor 将 ThreadGroup 分发到各 SM</li>
        <li>每个 SM: 分配寄存器+groupshared → Warp 切分 → 入调度队列</li>
        <li>Warp 调度器轮转: 选就绪 Warp → 遇显存等待则挂起 → 切其他 Warp</li>
        <li>无依赖的后续 GPU 工作可能重叠</li>
      </ol></div>
    </div>
    <span class="exec-arrow">▼ Continue ▼</span>
    <div class="exec-phase" style="--phase-color:var(--accent2)">
      <div class="exec-phase-head"><span class="badge badge-yellow">同步</span> Barrier / 状态转换</div>
      <div class="exec-phase-body"><p style="margin:0;font-size:13px;">执行必要的 UAV barrier 或资源状态转换，建立数据依赖，后续 Pass 才可安全读取结果。</p></div>
    </div>
  </div>
  <div class="gpu-diagram-note" style="border-color:rgba(183,67,61,.25);background:rgba(183,67,61,.04);">
    <strong>两种"顺序"不要混淆：</strong>CPU 录制/提交命令不会等待 Shader 完成；相邻 Dispatch 不构成隐式屏障——没有 UAV barrier 时可以并行执行。只要后续工作读取前一 Dispatch 的输出，必须用状态转换或 barrier 表达依赖。
  </div>
</div>

<blockquote class="important"><strong>两种“顺序”不要混淆：</strong>CPU 录制/提交命令通常不会等待 Shader 完成；GPU 上相邻 Dispatch 也不应被理解为天然的全局完成屏障。Microsoft 明确说明，相邻 Compute Dispatch 在没有相应 UAV barrier 时可以并行执行。只要后续工作读取前一 Dispatch 的写入结果，就必须用正确的资源状态转换、UAV barrier 或更高层同步表达依赖。</blockquote>

## 9. 工程规范与调优原则 {#sec9}

### 9.1 numthreads 选型

<div class="table-wrap">
<table>
<thead><tr><th>原则</th><th>说明</th></tr></thead>
<tbody>
<tr><td><strong>从 Wave 整数倍开始测试</strong></td><td>Turing 上常从 64/128/256 线程候选开始，避免最后一个 Warp 大量空 Lane；这是性能建议，不是正确性要求</td></tr>
<tr><td><strong>让算法结构决定维度</strong></td><td>图像 tile 常用 2D，线性列表常用 1D；维度本身不改变线程总量和调度语义</td></tr>
<tr><td><strong>&le; 1024 总线程</strong></td><td>D3D12 硬性上限</td></tr>
<tr><td><strong>同时测资源压力</strong></td><td>组越大不一定越快；寄存器、groupshared、同步次数和每组工作不均都会改变结果</td></tr>
<tr><td><strong>测试多个候选</strong></td><td>以目标 GPU 上的 GPU 时间、吞吐、Wave 利用率、缓存和占用率数据决定最终值</td></tr>
</tbody>
</table>
</div>

### 9.2 Dispatch ThreadGroup 数量计算

<pre><code>#define DIV_UP(a, b) (((a) + (b) - 1) / (b))

uint32_t totalWorkItems = clusterCount;
uint32_t threadsPerGroup = 64;
uint32_t groupCount = DIV_UP(totalWorkItems, threadsPerGroup);

cmdList->Dispatch(groupCount, 1, 1);</code></pre>

### 9.3 向上取整 Dispatch 时做越界判断

<pre><code>[numthreads(64, 1, 1)]
void CSMain(uint3 tid : SV_DispatchThreadID)
{
    if (tid.x >= TotalCount) return;
    // ...
}</code></pre>

当工作数量不是组大小的整数倍时，最后一组会包含超出数据范围的线程，必须阻止它们访问越界资源。若 Dispatch 尺寸本来就与有效域完全匹配，则无需凭空增加检查。

### 9.4 降低寄存器压力

<div class="table-wrap">
<table>
<thead><tr><th>候选方法</th><th>注意事项</th></tr></thead>
<tbody>
<tr><td>缩短大临时值的活跃区间</td><td>比单纯减少源码变量数更接近真实寄存器压力</td></tr>
<tr><td>避免不必要地同时保留多个大结构体/数组</td><td>最终是否减少寄存器由编译器生成代码决定</td></tr>
<tr><td>检查循环展开与函数内联结果</td><td>内联/展开既可能优化，也可能增加活跃值和代码体积</td></tr>
<tr><td>能用 Wave 交换时比较 <code>WaveReadLaneAt()</code></td><td>可能减少 groupshared 和 barrier，但不保证减少寄存器</td></tr>
</tbody>
</table>
</div>

<blockquote class="important"><strong>阈值效应：</strong>寄存器按硬件粒度分配，多一个源码变量不等于 Occupancy 立刻下降。只有编译后的分配跨过某个资源阈值时，常驻组/Warp 数才会阶梯式变化。</blockquote>

### 9.5 内存访问模式优化

#### 合并访问（Coalesced Access）

<pre><code>// 常见好模式：相邻 Lane 访问相邻元素
Output[tid.x] = value;     // 合并为少量显存事务

// 跨步访问可能增加内存事务；具体代价取决于元素大小、stride 和缓存行
Output[tid.x * STRIDE] = value;</code></pre>

#### 避免 Bank Conflict（groupshared）

<pre><code>// Turing Shared Memory 有 32 个 Bank，连续 32-bit 字映射到连续 Bank。
groupshared uint data[64];

uint a = data[SV_GroupIndex];       // 相邻 Lane 通常落在不同 Bank
uint b = data[SV_GroupIndex * 2];   // 一个 Warp 中可能形成 2-way conflict
uint c = data[0];                   // 同一地址可走 broadcast，不应写成普通 conflict</code></pre>

Bank Conflict 指同一事务中多个 Lane 访问同一 Bank 的不同地址，需要拆分服务。padding 是否有效要结合真实索引公式计算。

### 9.6 原子操作优化

<pre><code>// 大量线程 InterlockedAdd 同一个地址，可能形成热点
InterlockedAdd(counter, 1);

// 常见优化：先做 Wave 或 ThreadGroup 归约/前缀计数，
// 再由每个 Wave/Group 做一次原子操作。完整可用示例见 §6.4。</code></pre>

### 9.7 负载均衡

1D、2D、3D 只是坐标表达，单纯把 2D Dispatch 展平成 1D 不会自动解决负载不均。真正要看的是每个 ThreadGroup 的工作量分布、是否存在少数长尾组，以及数据布局是否允许用队列、压缩列表或更细粒度工作分配改善平衡。

## 10. 可以直接依赖的结论 {#sec10}

<div class="table-wrap">
<table>
<thead><tr><th>#</th><th>结论</th></tr></thead>
<tbody>
<tr><td>1</td><td><code>Dispatch(X,Y,Z)</code> 的三个参数是 ThreadGroup 数量，不是线程数量。</td></tr>
<tr><td>2</td><td><code>SV_DispatchThreadID = SV_GroupID * numthreads + SV_GroupThreadID</code>，按三个分量分别计算。</td></tr>
<tr><td>3</td><td><code>SV_GroupIndex</code> 在每个组内从 0 重新开始；x 是展平公式中变化最快的一维。</td></tr>
<tr><td>4</td><td><code>SV_GroupIndex</code> 与 <code>WaveGetLaneIndex()</code> 不是同一语义，正确性代码不可互相代替。</td></tr>
<tr><td>5</td><td><code>groupshared</code> 是每组独立实例；组屏障只同步当前 ThreadGroup。</td></tr>
<tr><td>6</td><td>普通 Dispatch 的不同 ThreadGroup 没有执行顺序保证，不能直接等待彼此。</td></tr>
<tr><td>7</td><td>HLSL Wave 大小应查询；NVIDIA Turing 的具体 Warp 大小是 32。</td></tr>
<tr><td>8</td><td>Turing 最多常驻 32 Warp/SM（=1024 Thread/SM，同一 lane 槽）、16 Block/SM，Occupancy 还受寄存器和 Shared Memory 限制。</td></tr>
<tr><td>9</td><td>控制流发散是同一 Wave/Warp 内 Lane 采用不同路径；具体成本取决于生成指令与路径长度。</td></tr>
<tr><td>10</td><td>相邻 Dispatch 不构成隐式全局完成屏障；有数据依赖时必须使用正确的资源状态与 barrier。</td></tr>
</tbody>
</table>
</div>

## 11. Compute Shader 限制速查 {#sec11}

<div class="table-wrap">
<table>
<thead><tr><th>限制项</th><th>值</th><th>来源</th></tr></thead>
<tbody>
<tr><td><code>numthreads</code> 总线程数</td><td>x&times;y&times;z &le; 1024</td><td><a href="https://learn.microsoft.com/en-us/windows/win32/direct3dhlsl/sm5-attributes-numthreads">Microsoft numthreads</a></td></tr>
<tr><td><code>numthreads</code> 各维</td><td>x &le; 1024，y &le; 1024，z &le; 64；同时受总数 1024 限制</td><td><a href="https://microsoft.github.io/DirectX-Specs/d3d/archive/D3D11_3_FunctionalSpec.htm">D3D11.3 Functional Spec</a></td></tr>
<tr><td><code>Dispatch</code> 各维组数</td><td>&le; 65535</td><td><a href="https://learn.microsoft.com/en-us/windows/win32/api/d3d12/ns-d3d12-d3d12_dispatch_arguments">D3D12_DISPATCH_ARGUMENTS</a></td></tr>
<tr><td>传统 Compute <code>groupshared</code></td><td>&le; 32768 bytes/组</td><td><a href="https://microsoft.github.io/hlsl-specs/proposals/0049-variable-groupshared-memory/">HLSL Variable Group Shared Memory proposal</a></td></tr>
<tr><td>Wave Intrinsics</td><td>Shader Model 6.0+；大小由实现报告</td><td><a href="https://learn.microsoft.com/en-us/windows/win32/direct3dhlsl/wavegetlanecount">WaveGetLaneCount</a></td></tr>
<tr><td><code>[WaveSize(N)]</code></td><td>Compute Shader，Shader Model 6.6+</td><td><a href="https://microsoft.github.io/DirectX-Specs/d3d/HLSL_SM_6_6_WaveSize.html">HLSL Wave Size</a></td></tr>
</tbody>
</table>
</div>

## 12. 常见错误对照表 {#sec12}

<div class="table-wrap">
<table>
<thead><tr><th>错误认知</th><th>正确结论</th></tr></thead>
<tbody>
<tr><td><code>Dispatch(X,Y,Z)</code> 是逻辑线程数量</td><td><strong>Dispatch 是 ThreadGroup（线程块）的数量</strong></td></tr>
<tr><td><code>SV_GroupIndex</code> 是硬件 Lane ID</td><td>它是组内展平索引；Lane 用 <code>WaveGetLaneIndex()</code></td></tr>
<tr><td><code>SV_GroupIndex</code> 在整个 Dispatch 唯一</td><td>每个 ThreadGroup 都从 0 重新开始</td></tr>
<tr><td>GLSL/Vulkan 没有等价 built-in</td><td>有 <code>gl_LocalInvocationIndex</code>，公式与 HLSL 展平规则一致</td></tr>
<tr><td>访问全局 Buffer 必须显式加 <code>SV_GroupID</code></td><td>每线程唯一元素通常直接用 <code>SV_DispatchThreadID</code>；地址是否唯一由算法决定</td></tr>
<tr><td>不同 Warp 分支不同会发生 Divergence</td><td>发散指同一 Wave/Warp 内 Lane 采用不同路径</td></tr>
<tr><td>Turing 一个 SM 可常驻 64 Warp</td><td>NVIDIA 官方值是 <strong>32 Warp/SM</strong></td></tr>
<tr><td>Turing Warp 永远共享单一程序计数器</td><td>Turing 支持 Independent Thread Scheduling；不能依赖旧式隐式锁步同步</td></tr>
<tr><td>Occupancy 越高越快</td><td>它只反映常驻 Warp 比例，不是最终性能分数</td></tr>
<tr><td>同一命令列表的 Dispatch 自动逐个完成</td><td>相邻 Dispatch 可重叠；依赖必须用 barrier/状态转换表达</td></tr>
</tbody>
</table>
</div>

## 13. 快速参考卡 {#sec13}

### numthreads 候选（Turing 1D 示例）

<div class="diagram-struct">
  <div class="ds-outer" style="border-color:var(--accent)">
    <span class="ds-outer-title">numthreads 候选（Turing 1D 示例）</span>
    <div class="ds-row">
      <div class="ds-block" style="text-align:center;flex:1">
        <span class="ds-block-title" style="color:var(--accent)">[numthreads(32, 1, 1)]</span>
        <span class="ds-block-detail">→ 1 Warp/组</span>
      </div>
      <div class="ds-block" style="text-align:center;flex:1">
        <span class="ds-block-title" style="color:var(--accent)">[numthreads(64, 1, 1)]</span>
        <span class="ds-block-detail">→ 2 Warp/组</span>
      </div>
    </div>
    <div class="ds-row">
      <div class="ds-block" style="text-align:center;flex:1">
        <span class="ds-block-title" style="color:var(--accent)">[numthreads(128, 1, 1)]</span>
        <span class="ds-block-detail">→ 4 Warp/组</span>
      </div>
      <div class="ds-block" style="text-align:center;flex:1">
        <span class="ds-block-title" style="color:var(--accent)">[numthreads(256, 1, 1)]</span>
        <span class="ds-block-detail">→ 8 Warp/组</span>
      </div>
    </div>
  </div>
  <div style="padding:10px 16px;font-size:.82em;color:var(--text-muted);line-height:1.6">
    这些只是测试候选，不是从小到大的性能排名。<br>
    2D 图像算法可测试 [numthreads(8,8,1)]、[numthreads(16,8,1)] 等自然 tile。
  </div>
</div>

### Occupancy 快速诊断

<div class="table-wrap">
<table>
<thead><tr><th>症状</th><th>可能原因</th><th>工具检查</th></tr></thead>
<tbody>
<tr><td>GPU 时间高</td><td>先确定是带宽、执行单元、延迟还是同步受限</td><td>PIX Timing Capture；NVIDIA 可用 Nsight Graphics GPU Trace</td></tr>
<tr><td>Occupancy 低</td><td>检查线程/组、寄存器、groupshared 与 block 上限中谁先卡住</td><td>编译统计 + 目标 GPU 性能计数器</td></tr>
<tr><td>活跃 Lane 比例低</td><td>分支、提前退出、不完整 Wave 或工作量不均</td><td>Wave/branch 指标与 Shader 热点</td></tr>
<tr><td>访存吞吐低或事务多</td><td>访问不连续、对齐、缓存命中差或过量重复读取</td><td>缓存/内存吞吐与事务指标</td></tr>
</tbody>
</table>
</div>

### 关键公式速查

<div class="card">
<pre><code>ThreadsPerGroup = Nx &times; Ny &times; Nz                        // 线程/组
DispatchID3D    = GroupID3D * uint3(Nx, Ny, Nz) + GroupThreadID3D
GroupIndex      = localZ * Nx * Ny + localY * Nx + localX

// 仅一维任务：
GroupCountX     = ceil(TotalWorkItems / ThreadsPerGroup)      // 组

// Turing（四大独立硬约束取最小 → 组/SM）：
WarpsPerGroup   = ceil(ThreadsPerGroup / 32)                  // Warp/组
ResidentGroups  = min( Block槽16, 线程/Warp槽32(=1024线程),
                       寄存器池65536 GPR, Shared池64KB )       // 组/SM
Occupancy       = ResidentGroups &times; WarpsPerGroup / 32
                = (组/SM &times; Warp/组) &divide; 32 Warp/SM = 无单位比率</code></pre>
</div>

## 14. 官方依据与修订记录 {#sec14}

以下来源均为 API/语言规范或硬件厂商官方文档。正文中的“规范保证”与“Turing 实现”按这些来源分开表述。

<div class="table-wrap">
<table>
<thead><tr><th>修订主题</th><th>采用的依据</th><th>支持的关键结论</th></tr></thead>
<tbody>
<tr><td>四个 HLSL 系统值</td><td><a href="https://learn.microsoft.com/en-us/windows/win32/direct3dhlsl/sv-groupindex" target="_blank" rel="noopener">Microsoft: SV_GroupIndex</a>；<a href="https://learn.microsoft.com/en-us/windows/win32/direct3dhlsl/dx-graphics-hlsl-semantics" target="_blank" rel="noopener">HLSL Semantics</a></td><td><code>SV_GroupIndex</code> 展平公式、取值范围，以及各系统值的语义</td></tr>
<tr><td>ThreadGroup 与 Dispatch 限制</td><td><a href="https://learn.microsoft.com/en-us/windows/win32/direct3dhlsl/sm5-attributes-numthreads" target="_blank" rel="noopener">Microsoft: numthreads</a>；<a href="https://microsoft.github.io/DirectX-Specs/d3d/archive/D3D11_3_FunctionalSpec.htm" target="_blank" rel="noopener">D3D11.3 Functional Specification</a></td><td>总线程 1024、x/y/z 上限、Dispatch 每维 65535、TGSM 32KB</td></tr>
<tr><td>GLSL/Vulkan 等价语义</td><td><a href="https://github.khronos.org/Vulkan-Site/glsl/latest/chapters/builtins.html" target="_blank" rel="noopener">Khronos GLSL Built-In Variables</a></td><td><code>gl_LocalInvocationIndex</code> 存在且使用同样的 x-fastest 展平公式</td></tr>
<tr><td>Turing 常量与 Occupancy</td><td><a href="https://docs.nvidia.com/cuda/turing-tuning-guide/index.html" target="_blank" rel="noopener">NVIDIA Turing Tuning Guide</a></td><td>32 Warp/SM、64K 寄存器、16 Block/SM、64KB Shared/SM、96KB L1/Shared、4 个 Warp Scheduler</td></tr>
<tr><td>Block 到 SM、Warp 划分与发散</td><td><a href="https://docs.nvidia.com/cuda/cuda-programming-guide/01-introduction/programming-model.html" target="_blank" rel="noopener">NVIDIA CUDA Programming Guide: Programming Model</a></td><td>一个 block 的线程在单个 SM 上执行；连续展平线程划入 32 线程 Warp；同 Warp 分支发散</td></tr>
<tr><td>Turing 独立线程调度</td><td><a href="https://docs.nvidia.com/cuda/turing-tuning-guide/index.html#independent-thread-scheduling" target="_blank" rel="noopener">NVIDIA: Independent Thread Scheduling</a></td><td>不能依赖旧架构的隐式 Warp 锁步和内存可见性假设</td></tr>
<tr><td>Wave 大小与 Lane</td><td><a href="https://learn.microsoft.com/en-us/windows/win32/direct3dhlsl/wavegetlanecount" target="_blank" rel="noopener">Microsoft: WaveGetLaneCount</a>；<a href="https://microsoft.github.io/DirectX-Specs/d3d/HLSL_SM_6_6_WaveSize.html" target="_blank" rel="noopener">Shader Model 6.6 WaveSize</a></td><td>Wave 大小由实现报告；SM 6.6 Compute 可指定受支持大小</td></tr>
<tr><td>组内同步</td><td><a href="https://learn.microsoft.com/en-us/windows/win32/direct3dhlsl/groupmemorybarrierwithgroupsync" target="_blank" rel="noopener">Microsoft: GroupMemoryBarrierWithGroupSync</a></td><td>等待组内线程与共享访问；发散分支内调用行为未定义</td></tr>
<tr><td>Dispatch 间同步</td><td><a href="https://learn.microsoft.com/en-us/windows/win32/api/d3d12/ns-d3d12-d3d12_resource_uav_barrier" target="_blank" rel="noopener">Microsoft: D3D12 UAV Barrier</a>；<a href="https://learn.microsoft.com/en-us/windows/ai/directml/dml-barriers" target="_blank" rel="noopener">Microsoft: Adjacent Dispatches and Barriers</a></td><td>UAV barrier 的完成顺序语义；相邻 Dispatch 可重叠，依赖必须显式同步</td></tr>
<tr><td>D3D12/NVIDIA 性能工具</td><td><a href="https://docs.nvidia.com/nsight-graphics/UserGuide/shader-profiler.html" target="_blank" rel="noopener">Nsight Graphics Shader Profiler</a>；<a href="https://developer.nvidia.com/nsight-compute" target="_blank" rel="noopener">Nsight Compute scope</a></td><td>Nsight Graphics 支持 D3D12/HLSL；Nsight Compute 的定位是 CUDA/OptiX profiler</td></tr>
</tbody>
</table>
</div>

<blockquote class="note"><strong>本次主要修正：</strong>Turing 64→32 Warp/SM；补齐 Occupancy 的<strong>四大独立硬约束</strong>（Block管理槽 16 个、线程/Warp槽 1024线程=32Warp、寄存器 65536、Shared Memory 64KB）——其中「1024 线程/SM」与「32 Warp/SM」是<strong>同一 lane 槽容量的两种单位，不是两个独立约束</strong>，计算必须用 Warp 粒度（残量 Warp 也占满 32-lane 槽）；修正三维全局展平公式；区分 GroupIndex 与 Lane ID；移除 D3D12/Turing 主链路中不适用的 CUDA Hopper Cluster；修正 Independent Thread Scheduling、Pixel Shader、Wave、Barrier、Bank Conflict、工具范围及固定延迟数字等错误或过度绝对化表述。</blockquote>
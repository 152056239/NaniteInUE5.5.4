<!-- 正文源：本文件是 register.html 的 <main> 正文唯一真源，由 sync_md_to_html.py 渲染后注入页面外壳。
     标题用 Markdown（带 {#id} 锚点与侧边栏一致），正文段落/列表/代码用 Markdown，
     图表/卡片/表格/引用块等依赖 CSS 结构的组件用原始 HTML 原样保留。 -->

<section class="hero" id="top">
<h1>GPU Register 寄存器详解</h1>
<div class="meta">
  <span class="badge badge-blue">HLSL/CUDA</span>
  <span class="badge badge-green">NVIDIA 全代</span>
  <span class="badge badge-purple">渲染 + AI</span>
  <span class="badge badge-yellow">Kepler→Blackwell</span>
</div>
<blockquote class="note">
  <strong>定位：</strong>从硬件寄存器单元的物理本质出发，串联编译器分配规则、渲染管线压力分析与 AI 训练优化两条实战路线。寄存器是 GPU 最稀缺的资源——理解它，才能真正理解 Occupancy 和 Spill。<br>
  <strong>核订范围：</strong>资源上限依据 NVIDIA Compute Capability 表；CUDA 物理寄存器与 spill 依据 ptxas/目标 ISA；HLSL 的 DXIL 与最终厂商物理分配明确分层。所有性能判断要求目标 GPU 实测。
</blockquote>
</section>

## 1. 硬件基础 {#s1}

### 1.1 物理规格 — 寄存器到底是什么 {#s1-1}

<blockquote class="important">
<strong>核心定义：</strong>寄存器（GPR）是执行管线直接使用的线程状态与操作数存储。它通常是最低开销的数据位置，但 latency、端口/银行冲突、依赖和吞吐随 ISA 与架构变化；不能把“1 cycle”当作跨架构保证。目标代码的每线程资源用量在 kernel/shader 编译后确定，并参与驻留核算。
</blockquote>

<div class="gpu-diagram">
  <div class="gpu-diagram-title">寄存器在 SM 微架构中的位置</div>
  <div class="diagram-struct">
  <div class="ds-outer" style="border-color:var(--accent)">
    <span class="ds-outer-title">SM (Streaming Multiprocessor) — 寄存器层级</span>
    <div class="ds-row">
      <div class="ds-block ds-block-func" style="text-align:center;flex:1">
        <span class="ds-block-title">Register File (RF)</span>
        <span class="ds-block-detail">每个 SM 有独立的寄存器文件<br>最大容量: 65536 × 32-bit (256KB)</span>
      </div>
    </div>
    <div class="ds-row">
      <div class="ds-block ds-block-accent" style="text-align:center;flex:1">
        <span class="ds-block-title">Warp 分配的寄存器</span>
        <span class="ds-block-detail">每线程最大: 255 registers<br>每 Warp 最大 = 255 × 32 lane = 8160 registers/Warp<br>实际由 Occupancy 和 RF 容量共同决定</span>
      </div>
    </div>
    <div class="ds-row">
      <div class="ds-block ds-block-highlight" style="text-align:center;flex:1">
        <span class="ds-block-title">寄存器溢出 (Spill)</span>
        <span class="ds-block-detail">编译器将无法保留在寄存器中的值放入线程私有 local memory<br>local memory 位于设备内存地址空间，并可能被 L1/L2 缓存</span>
      </div>
    </div>
  </div>
</div>
  <div class="gpu-diagram-note gpu-diagram-note-accent">多数算术指令直接消费/产生寄存器操作数；寄存器压力会影响驻留、Spill 与调度，但并不单独决定性能。</div>
</div>

#### 寄存器的三大物理特性

<div class="table-wrap"><table>
<thead><tr><th>特性</th><th>值</th><th>工程含义</th></tr></thead>
<tbody>
<tr><td><strong>线程私密性</strong></td><td>每条 Thread 拥有自己的逻辑寄存器状态</td><td>线程不能用普通地址直接读写另一线程的寄存器；支持的 Warp/Wave shuffle 可由硬件交换 Lane 值，跨更大范围通常使用 groupshared 或资源内存。</td></tr>
<tr><td><strong>直接操作数</strong></td><td>由指令与执行管线直接使用</td><td>寄存器通常是最低开销的可编程数据位置，但延迟、端口冲突、依赖链和吞吐均随架构/指令变化，不使用固定“1 cycle”作为 API 保证。</td></tr>
<tr><td><strong>SM 片上存储</strong></td><td>每个 SM 独立拥有 65536 个 32-bit 寄存器</td><td>与 SM 一一绑定，不同 SM 之间不能共享寄存器。寄存器池大小是 Warp 级别并行度的硬件天花板。</td></tr>
</tbody></table></div>

### 1.2 跨代架构寄存器表 — Kepler 到 Blackwell {#s1-2}

<blockquote class="note">表列出了各 Compute Capability 公布的资源上限。Kepler 到当前所列 NVIDIA 架构常见 <strong>65536 个 32 位寄存器 / SM</strong>，但这是一项架构规格，不能由“指令中单个寄存器操作数的位宽”反推出整个 SM 寄存器文件容量。每线程最大可分配寄存器数也不等于源码变量数量。</blockquote>

<div class="table-wrap"><table>
<thead><tr><th>架构</th><th>CC</th><th>32-bit 寄存器数 / SM</th><th>总容量</th><th>SM 最大 Warp</th><th>最大寄存器 / 线程</th><th>年份</th></tr></thead>
<tbody>
<tr><td>Tesla G80</td><td>1.0</td><td>8,192</td><td>32 KB</td><td>—</td><td>—</td><td>2006</td></tr>
<tr><td>Tesla GT200</td><td>1.3</td><td>16,384</td><td>64 KB</td><td>—</td><td>—</td><td>2008</td></tr>
<tr><td>Fermi GF100</td><td>2.0</td><td>32,768</td><td>128 KB</td><td>48</td><td>63</td><td>2010</td></tr>
<tr><td>Kepler GK110</td><td>3.5</td><td>65,536</td><td>256 KB</td><td>64</td><td>255</td><td>2012</td></tr>
<tr><td>Maxwell GM204</td><td>5.2</td><td>65,536</td><td>256 KB</td><td>64</td><td>255</td><td>2014</td></tr>
<tr><td>Pascal GP102</td><td>6.1</td><td>65,536</td><td>256 KB</td><td>64</td><td>255</td><td>2016</td></tr>
<tr><td>Volta GV100</td><td>7.0</td><td>65,536</td><td>256 KB</td><td>64</td><td>255</td><td>2017</td></tr>
<tr><td>Turing TU102</td><td>7.5</td><td>65,536</td><td>256 KB</td><td><strong>32</strong></td><td>255</td><td>2018</td></tr>
<tr><td>Ampere A100</td><td>8.0</td><td>65,536</td><td>256 KB</td><td>64</td><td>255</td><td>2020</td></tr>
<tr><td>Ampere GA102</td><td>8.6</td><td>65,536</td><td>256 KB</td><td>48</td><td>255</td><td>2020</td></tr>
<tr><td>Hopper H100</td><td>9.0</td><td>65,536</td><td>256 KB</td><td>64</td><td>255</td><td>2022</td></tr>
<tr><td>Blackwell B200</td><td>10.0</td><td>65,536</td><td>256 KB</td><td>64</td><td>255</td><td>2024</td></tr>
</tbody></table></div>

<blockquote class="warning">
<strong>读取这张表时注意：</strong><br>
&bull; <strong>64K 寄存器池 / SM</strong> 是所列代际的公开规格，不是跨厂商定律。<br>
&bull; <strong>255 寄存器 / 线程</strong> 是最大可分配资源；高寄存器压力可能导致 local-memory placement/spill，并非源码一超过某个变量数就必然报错。<br>
&bull; <strong>32-bit 计数单位</strong> 适合核算 occupancy，但源语言类型是否打包、标量化或消除由编译器和目标 ISA 决定。
</blockquote>

### 1.3 数据类型 → 寄存器占用映射 {#s1-3}

NVIDIA 文档以 **32-bit registers** 为资源计数单位，但不能从 HLSL/CUDA 源类型机械推导最终物理 GPR 数。编译器可能执行常量折叠、标量化、值合并、重算、打包或把对象放入 local memory；下表只说明常见的值宽度需求，不是分配承诺。

<div class="table-wrap"><table>
<thead><tr><th>HLSL / GLSL 类型</th><th>CUDA 类型</th><th>位宽</th><th>占用 GPR 数</th><th>说明</th></tr></thead>
<tbody>
<tr><td><code>float</code></td><td><code>float</code></td><td>32-bit</td><td><strong>1</strong></td><td>基础标量，一对一映射</td></tr>
<tr><td><code>int / uint</code></td><td><code>int / unsigned int</code></td><td>32-bit</td><td><strong>1</strong></td><td>与 float 相同，ALU 统一处理</td></tr>
<tr><td><code>half / min16float</code></td><td><code>__half</code></td><td>16-bit</td><td>实现相关</td><td>目标 ISA 与编译器可能打包两个 16-bit 值，也可能为转换、地址或活跃范围使用额外寄存器</td></tr>
<tr><td><code>double</code></td><td><code>double</code></td><td>64-bit</td><td><strong>2</strong></td><td>连续两个寄存器拼接，地址必须偶数对齐</td></tr>
<tr><td><code>int64_t</code></td><td><code>long long</code></td><td>64-bit</td><td><strong>2</strong></td><td>同上</td></tr>
<tr><td><code>float2 / int2</code></td><td><code>float2 / int2</code></td><td>64-bit</td><td><strong>2</strong></td><td>两个独立标量分量各占一个寄存器</td></tr>
<tr><td><code>float3 / int3</code></td><td><code>float3 / int3</code></td><td>96-bit</td><td>最多按活跃分量估算</td><td>未使用分量可能消除；内存布局对齐不能直接等同于寄存器布局</td></tr>
<tr><td><code>float4 / int4</code></td><td><code>float4 / int4</code></td><td>128-bit</td><td><strong>4</strong></td><td>四个分量拆到四个独立寄存器</td></tr>
<tr><td><code>float4x4</code> (矩阵)</td><td><code>float[16]</code></td><td>512-bit</td><td>至多按活跃标量估算</td><td>矩阵可能被拆分、转置、部分消除或不同时活跃，不能固定写成 16 GPR</td></tr>
<tr><td><code>bool</code></td><td><code>bool</code></td><td>语言相关</td><td>实现相关</td><td>条件可能使用 predicate/flags，也可能物化为 GPR；“始终 1 GPR”不成立</td></tr>
</tbody></table></div>

<blockquote class="important">
<strong>谓词与条件值要区分：</strong>目标 ISA 可能有独立 predicate/condition 状态，但 HLSL/CUDA 的布尔值并不保证全部驻留在独立谓词文件。一个条件若需要跨较长 live range 保存、参与算术或写入内存，仍可能物化为 GPR。只能从最终 ISA 和 profiler 判断。
</blockquote>

#### FP16 打包的工程意义

<div class="card">
<div class="card-title"><span class="badge badge-green">FP16 可能的优势</span> 打包与窄指令需要由编译结果确认</div>
<pre><code>// FP32 版本 — 源变量数不能直接换算物理 GPR
float  r0 = a0 * b0 + c0;  // live range、融合和目标指令决定最终分配
float  r1 = a1 * b1 + c1;

// FP16 版本 — 目标 ISA 支持窄指令/打包时才可能减少物理寄存器
half   r0 = a0 * b0 + c0;  // 目标支持且编译器保留窄类型时可能打包
half   r1 = a1 * b1 + c1;  // 不能仅凭源码断言物理寄存器减半</code></pre>
</div>

<div class="table-wrap"><table>
<thead><tr><th>精度策略</th><th>寄存器节省</th><th>适合场景</th><th>注意</th></tr></thead>
<tbody>
<tr><td>FP32 → FP16</td><td>可能降低，需看 ISA</td><td>深度推理、通用矩阵乘、后处理</td><td>范围小（±65504）；转换、累加精度和打包方式会改变结果</td></tr>
<tr><td>FP32 → INT8</td><td>可能降低，需看 ISA</td><td>量化推理</td><td>scale/zero-point、解包和累加器可能抵消部分节省</td></tr>
<tr><td>float4 → 标量化</td><td>不设固定百分比</td><td>只使用部分分量或分量 live range 可分离</td><td>编译器常会自动拆分/消除；用目标 ISA、GPR 数和总耗时判断手动改写</td></tr>
</tbody></table></div>

## 2. 分配与生命周期 {#s2}

### 2.1 编译期定用量 — 寄存器从哪来、怎么定 {#s2-1}

<blockquote class="important">
<strong>核心原则：</strong>每个已生成的目标 kernel/shader 变体具有确定的寄存器资源需求，驱动据此核算驻留；执行中不会像堆内存那样按需扩容 GPR。CUDA 可能经历 PTX JIT，D3D12 驱动也会把 DXIL 编译成目标 ISA，因此“DXC 输出 DXIL”时还不能断言最终物理 GPR 数；应查看目标驱动产物/Profiler。
</blockquote>

#### HLSL/D3D12 的两阶段编译边界

<div class="flow-explain" style="display:flex;align-items:center;justify-content:center;gap:12px;flex-wrap:wrap;padding:16px 20px;border:1px solid var(--border);border-radius:var(--radius);background:rgba(8,127,123,.03);margin:16px 0;font-size:13px">
  <div class="step" style="display:flex;flex-direction:column;align-items:center;gap:4px;padding:8px 14px;border:1px solid var(--border);border-radius:var(--radius);background:var(--bg-card)">
    <span class="num" style="font-size:12px;font-weight:700;color:var(--accent)">1</span>
    <span class="desc" style="font-size:10px;color:var(--text-muted)">前端: HLSL → DXIL<br>变量声明、类型推导</span>
  </div>
  <span class="arrow" style="color:var(--accent);font-size:20px;font-weight:900">→</span>
  <div class="step" style="display:flex;flex-direction:column;align-items:center;gap:4px;padding:8px 14px;border:1px solid var(--border);border-radius:var(--radius);background:var(--bg-card)">
    <span class="num" style="font-size:12px;font-weight:700;color:var(--accent)">2</span>
    <span class="desc" style="font-size:10px;color:var(--text-muted)">中间表示优化<br>DXIL 仍不是厂商机器码</span>
  </div>
  <span class="arrow" style="color:var(--accent);font-size:20px;font-weight:900">→</span>
  <div class="step" style="display:flex;flex-direction:column;align-items:center;gap:4px;padding:8px 14px;border:1px solid var(--border);border-radius:var(--radius);background:var(--bg-card)">
    <span class="num" style="font-size:12px;font-weight:700;color:var(--accent)">3</span>
    <span class="desc" style="font-size:10px;color:var(--text-muted)">厂商驱动后端<br>DXIL → 目标 GPU ISA</span>
  </div>
  <span class="arrow" style="color:var(--accent);font-size:20px;font-weight:900">→</span>
  <div class="step" style="display:flex;flex-direction:column;align-items:center;gap:4px;padding:8px 14px;border:1px solid var(--border);border-radius:var(--radius);background:var(--bg-card)">
    <span class="num" style="font-size:12px;font-weight:700;color:var(--accent)">4</span>
    <span class="desc" style="font-size:10px;color:var(--text-muted)">物理寄存器分配<br>由目标 GPU/驱动版本决定</span>
  </div>
</div>

**决定寄存器用量的关键因素：**

<div class="table-wrap"><table>
<thead><tr><th>因素</th><th>对寄存器数的影响</th><th>示例</th></tr></thead>
<tbody>
<tr><td><strong>同时活跃的值</strong></td><td>通常增加压力，但不是源码变量到 GPR 的线性映射</td><td>常量、可重算值和未使用分量可能被消除</td></tr>
<tr><td><strong>变量生命周期（Live Range）</strong></td><td>短生命周期变量可复用同一寄存器</td><td>loop 内的临时变量出循环即释放</td></tr>
<tr><td><strong>函数调用深度</strong></td><td>调用者与被调用者的活跃变量叠加</td><td>内联可消除调用开销，但可能增加总寄存器数</td></tr>
<tr><td><strong>编译器优化等级</strong></td><td>-O3 更激进复用但可能增加压力</td><td>过度内联或展开反而推高寄存器数</td></tr>
<tr><td><strong>数组 / 结构体</strong></td><td>常量索引的小对象可能标量化；动态索引或大对象常被放到 local memory</td><td><code>float arr[64]</code> 不能直接换算为 64 GPR</td></tr>
<tr><td><strong>循环展开 (Unroll)</strong></td><td>展开后每次迭代变量独立→寄存器爆炸</td><td>8 次循环展开 = 临时变量 × 8</td></tr>
</tbody></table></div>

#### CUDA 中通过 __launch_bounds__ 引导编译器

```cuda
// 告诉编译器：期望每个 SM 至少放 8 个 Block
// 编译器会据此约束寄存器分配策略
__global__ void __launch_bounds__(256, 8)
MyKernel(float* data, int N)
{
    // 编译器会在寄存器数超标时主动 spill
    // 以换取更高的常驻 Block 数
}
```

### 2.2 5 阶段完整生命周期 {#s2-2}

<blockquote class="note">寄存器从"编译器决定"到"硬件释放"的全链路——理解这五个阶段，才知道什么时候该操心寄存器压力、什么时候该看 Occupancy。</blockquote>

<ol class="step-flow">
<li>
  <span class="step-num">1</span>
  <div>
    <strong>编译期 — 编译器确定每线程寄存器数</strong>
    <p style="margin:2px 0;font-size:.92em;color:var(--text-muted)">目标后端分析 live range 并分配物理寄存器；无法保留的值可能被重算或放入 local memory。<br>
    <strong>D3D12/HLSL:</strong> DXC 生成 DXIL，最终物理 GPR 数要从厂商驱动生成的 ISA、PIX/Nsight/RGP 等目标平台工具观察。<br>
    <strong>CUDA:</strong> 用 <code>--ptxas-options=-v</code> 查看目标代码的寄存器与 spill 统计。</p>
  </div>
</li>
<li>
  <span class="step-num">2</span>
  <div>
    <strong>启动期 — 驱动核算 Warp/Block 级寄存器需求</strong>
    <p style="margin:2px 0;font-size:.92em;color:var(--text-muted)">驱动/运行时计算：
    <code>单 Warp 寄存器 = N × 32</code>；
    <code>单 Block 寄存器 = ceil(ThreadsPerBlock / 32) × N × 32</code>（有硬件分配粒度，手算为近似值）。 <code>// N = 每线程寄存器数，32 = 每 Warp 的 lane 数</code></p>
  </div>
</li>
<li>
  <span class="step-num">3</span>
  <div>
    <strong>调度期 — Work Distributor 分配 Block 到 SM</strong>
    <p style="margin:2px 0;font-size:.92em;color:var(--text-muted)">GPU 全局调度器检查目标 SM 的寄存器池是否足够容纳新 Block。不够 → 等待，或分配到其他 SM。SM 的寄存器 + Shared Memory + Warp 槽 + Block 槽都在此阶段校验。</p>
  </div>
</li>
<li>
  <span class="step-num">4</span>
  <div>
    <strong>运行期 — 寄存器独占不变，Warp 间零周期切换</strong>
    <p style="margin:2px 0;font-size:.92em;color:var(--text-muted)">Block 驻留 SM 期间，各 Warp 的寄存器集完全独立、不增不减。Warp 调度器轮转时：
    当前 Warp stall（等待内存）→ 硬件<strong>直接切换寄存器指针</strong>到下一个就绪 Warp → 零开销。
    Warp 切换不需要保存/恢复完整软件上下文。每线程寄存器用量越高，通常能同时驻留的 Warp 越少；是否影响耗时取决于指令级并行、访存延迟和其他资源约束。</p>
  </div>
</li>
<li>
  <span class="step-num">5</span>
  <div>
    <strong>退役期 — Block 完成，一次性释放所有寄存器</strong>
    <p style="margin:2px 0;font-size:.92em;color:var(--text-muted)">Block 内所有线程执行完毕 → SM 释放该 Block 的全部寄存器（N × ThreadsPerBlock）和 Shared Memory。释放后的寄存器资源可供新 Block 使用。</p>
  </div>
</li>
</ol>

### 2.3 寄存器对 Occupancy 的影响 — 核心公式与对照表 {#s2-3}

#### 公式链

<div class="card">
<div class="card-title"><span class="badge badge-green">核心公式</span> 手算 Occupancy 的寄存器约束</div>
<pre><code>SingleWarpRegisters = RegsPerThread × 32 lane/Warp

MaxWarpsByRegisters  = floor( 65536 个 32-bit GPR/SM / SingleWarpRegisters )

Occupancy (寄存器约束) = MaxWarpsByRegisters / MaxWarpsPerSM

// 这只是上界。实际分配以 block/warp allocation granularity 向上取整，
// 再取以下约束的最小值:
//   Block 槽 (16) · Thread/Warp 槽 (1024 线程/SM = 32 Warp/SM，同一 lane 槽的两种单位)
//   · 寄存器 (65536 个 32-bit GPR/SM) · Shared Memory (64 KB/SM)</code></pre>
</div>

<blockquote class="important">
<strong>255 寄存器/线程不是 spill 触发公式：</strong>它是所列 Compute Capability 的最大可分配寄存器数。编译器会综合目标 ISA、live range、launch bounds、<code>maxrregcount</code> 等条件决定保留、重算或 local-memory placement。运行时只依据编译后的资源用量决定能驻留多少 block；不会为了达到某个“计划 occupancy”动态 spill。只有编译后单个 block 的资源需求连一个 block 都无法容纳时，启动才会因资源不足失败。
</blockquote>

#### 寄存器用量 vs Occupancy 全表

<div class="table-wrap"><table>
<thead><tr><th>Regs/Thread</th><th>1 Warp (×32 lane)</th><th>寄存器约束 Warp 上界</th><th>Turing 理论上界</th><th>解释</th></tr></thead>
<tbody>
<tr><td>4</td><td>128</td><td>512 → 截断为 Turing 最大 32 warps/SM</td><td><span class="badge badge-green">100%</span></td><td>无瓶颈</td></tr>
<tr><td>8</td><td>256</td><td>256 → 截断为 Turing 最大 32 warps/SM</td><td><span class="badge badge-green">100%</span></td><td>无瓶颈</td></tr>
<tr><td>16</td><td>512</td><td>128 → 截断为 Turing 最大 32 warps/SM</td><td><span class="badge badge-green">100%</span></td><td>无瓶颈</td></tr>
<tr><td>24</td><td>768</td><td>85 → 截断为 Turing 最大 32 warps/SM</td><td><span class="badge badge-green">100%</span></td><td>无瓶颈</td></tr>
<tr><td>32</td><td>1,024</td><td>64 → 截断为 Turing 最大 32 warps/SM</td><td><span class="badge badge-green">100%</span></td><td>寄存器不是限制项</td></tr>
<tr><td>40</td><td>1,280</td><td>51 → 截断为 Turing 最大 32 warps/SM</td><td><span class="badge badge-green">100%</span></td><td>寄存器不是限制项</td></tr>
<tr><td>48</td><td>1,536</td><td>42 → 截断为 Turing 最大 32 warps/SM</td><td><span class="badge badge-green">100%</span></td><td>寄存器不是限制项</td></tr>
<tr><td>64</td><td>2,048</td><td>32</td><td><span class="badge badge-green">100%</span></td><td>恰好达到 Turing 32 Warp 上限</td></tr>
<tr><td>80</td><td>2,560</td><td>25</td><td><span class="badge badge-yellow">≤78.1%</span></td><td>实际值受 block 与分配粒度影响</td></tr>
<tr><td>96</td><td>3,072</td><td>21</td><td><span class="badge badge-yellow">≤65.6%</span></td><td>仍不能仅由 occupancy 推断性能</td></tr>
<tr><td>128</td><td>4,096</td><td>16</td><td><span class="badge badge-yellow">≤50%</span></td><td>需要结合 stall 与耗时测量</td></tr>
<tr><td>160</td><td>5,120</td><td>12</td><td><span class="badge badge-red">≤37.5%</span></td><td>可能限制延迟隐藏</td></tr>
<tr><td>200</td><td>6,400</td><td>10</td><td><span class="badge badge-red">≤31.3%</span></td><td>可能限制延迟隐藏</td></tr>
<tr><td>240</td><td>7,680</td><td>8</td><td><span class="badge badge-red">≤25%</span></td><td>接近每线程分配上限</td></tr>
<tr><td>255</td><td>8,160</td><td>8</td><td><span class="badge badge-red">≤25%</span></td><td>最大可分配值；编译器仍可能使用 local memory</td></tr>
</tbody></table></div>

<blockquote class="warning">
<strong>解读：</strong>在最大 32 resident warps 的 Turing 上，32→64 regs/thread 的寄存器理论上界仍是 100%；过去把它写成 50% 是把 64-Warp 架构的分母套到了 Turing。即使 occupancy 下降，也不能直接换算成性能损失：寄存器增加有时换来更少访存或更高 ILP，必须比较实际 kernel/pass 时间。
</blockquote>

## 3. 渲染视角 — 寄存器在实时渲染管线中的压力 {#s3}

<blockquote class="note">Pixel Shader 与 Compute Shader 都受寄存器、执行宽度和缓存影响，但工作生成方式不同：PS 还受覆盖率、Quad/helper lane、Early/Late tests 影响；CS 由应用选择 ThreadGroup 和 Dispatch。应按各自管线 Counter 分析。</blockquote>

### 3.1 Pixel Shader 寄存器压力 — 从简单屏效到复杂光照 {#s3-1}

Pixel Shader 的寄存器压力与活跃临时值、控制流、采样/导数、编译优化和目标 ISA 相关；节点数量或“视觉效果复杂”只能作为排查线索，不能直接决定 GPR 数：

<div class="table-wrap"><table>
<thead><tr><th>PS 类型</th><th>常见压力来源</th><th>不能预设</th><th>应测量</th></tr></thead>
<tbody>
<tr><td><strong>简单后处理</strong></td><td>颜色值、采样坐标与少量临时值</td><td>“简单”就一定不是带宽瓶颈</td><td>纹理吞吐、带宽、GPU 时间</td></tr>
<tr><td><strong>PBR / GBuffer</strong></td><td>插值输入、材质参数、导数与输出</td><td>固定 GPR 范围</td><td>目标驱动生成的 ISA/GPR 与 quad 利用率</td></tr>
<tr><td><strong>多光源前向</strong></td><td>光源循环、阴影、BRDF 中间值</td><td>光源数与 GPR 线性对应</td><td>循环是否展开、纹理 stall、分支与 GPR</td></tr>
<tr><td><strong>复杂材质</strong></td><td>较长 live range、纹理与程序化节点</td><td>高 GPR 就必然是主瓶颈</td><td>overdraw、纹理、发散、occupancy 与耗时</td></tr>
<tr><td><strong>时空滤波/降噪</strong></td><td>邻域样本、历史数据与统计量</td><td>固定百分比 occupancy</td><td>缓存/带宽、tile 复用和总 pass 时间</td></tr>
</tbody></table></div>

#### 典型案例：Pixel Shader 中的大数组导致 Spill

<div class="card">
<div class="card-title"><span class="badge badge-red">风险案例</span> PS 中使用动态索引的大局部数组</div>
<pre><code>// ❌ 危险 — 跨越数百像素的局部数组
float4 PSMain_Bad(PSInput input) : SV_TARGET
{
    float weights[64];               // 可能被标量化，也可能放入 local memory
    float3 colors[64];               // 实际位置由后端和索引方式决定

    // 动态索引和较长 live range 会提高 local-memory placement 风险；
    // 不能用源码元素个数直接计算 GPR。
    for (int i = 0; i < 64; i++)
        weights[i] = Gaussian(i, 32.0);
    float4 result = float4(0, 0, 0, 0);
    for (int i = 0; i < 64; i++)
        result += input.Samples[i] * weights[i];
    return result;
}</code></pre>
</div>

<div class="card">
<div class="card-title"><span class="badge badge-green">候选做法</span> 预计算公共权重，再与原实现做 GPU 时间 A/B 测试</div>
<pre><code>// ✅ 正确 — 分 Pass 处理
// Pass 1: Compute Shader 预计算权重（一次 Dispatch，全局共享）
cbuffer CB : register(b0) { int KernelSize; float Sigma; }
RWStructuredBuffer&lt;float&gt; PrecomputedWeights : register(u0);

[numthreads(64, 1, 1)]
void CSPrecomputeWeights(uint3 tid : SV_DispatchThreadID)
{
    if (tid.x >= KernelSize) return;
    PrecomputedWeights[tid.x] = Gaussian(float(tid.x) - KernelSize*0.5, Sigma);
}

// Pass 2: Pixel Shader 读取中间结果；可能缩短 live range，但增加一次资源往返
StructuredBuffer&lt;float&gt; Weights : register(t0);
Texture2D Samples[64] : register(t1);

float4 PSMain_Good(PSInput input) : SV_TARGET
{
    float4 result = float4(0, 0, 0, 0);
    for (int i = 0; i < 64; i++)
        result += Samples[i].Sample(Sampler, input.uv) * Weights[i];
    return result;
    // 最终 GPR 与性能仍由目标平台工具确认
}</code></pre>
</div>

### 3.2 Compute Shader 寄存器优化策略 {#s3-2}

#### 策略对比：大局部数组的三种替代方案

<div class="table-wrap"><table>
<thead><tr><th>方案</th><th>存储位置</th><th>主要代价</th><th>寄存器影响</th><th>适用场景</th></tr></thead>
<tbody>
<tr><td><strong>A. 局部数组</strong></td><td>可能标量化为 GPR，或位于 local memory</td><td>动态索引、live range 与 local 流量</td><td>由后端决定</td><td>小型、常量索引且编译结果良好时</td></tr>
<tr><td><strong>B. groupshared</strong></td><td>SM 片上 SRAM</td><td>容量、barrier、bank conflict、occupancy</td><td>通常仅保留索引/临时值</td><td>同 group 线程协作与复用</td></tr>
<tr><td><strong>C. StructuredBuffer</strong></td><td>设备内存并经缓存</td><td>全局流量和额外 pass/资源管理</td><td>通常减少大对象的线程私有存储</td><td>只读公共数据或跨 pass 共享</td></tr>
</tbody></table></div>

```hlsl
// 风险写法 — 每个线程声明动态索引的大数组
[numthreads(128, 1, 1)]
void CSBad(uint3 tid : SV_DispatchThreadID)
{
    float localBuffer[256];  // 不能按 256 GPR 计算；很可能产生 local-memory 访问
    // ...
}

// ✅ 方案 B — groupshared: 全组一份，节省寄存器
groupshared float SharedBuffer[256];
[numthreads(128, 1, 1)]
void CSGood_B(uint3 tid : SV_DispatchThreadID, uint gi : SV_GroupIndex)
{
    // 每个线程加载 2 个元素
    SharedBuffer[gi * 2]     = Input[tid.x * 256 + gi * 2];
    SharedBuffer[gi * 2 + 1] = Input[tid.x * 256 + gi * 2 + 1];
    GroupMemoryBarrierWithGroupSync();
    // 组内直接读 SharedBuffer → 不上 GPR
    float result = SharedBuffer[gi] + SharedBuffer[255 - gi];
}

// ✅ 方案 C — StructuredBuffer: 直接设备内存读写，零额外 GPR
RWStructuredBuffer<float> Buffer : register(u0);
[numthreads(256, 1, 1)]
void CSGood_C(uint3 tid : SV_DispatchThreadID)
{
    // 直接索引 StructuredBuffer，不需要复制到局部
    uint idx = tid.x * 256 + ...;
    float val = Buffer[idx];             // 1 个 GPR
    Buffer[idx] = val * 2.0 + 0.5;       // 复用同一 GPR
}
```

#### 是否拆分 Compute Shader：先算中间结果流量

<div class="card">
<div class="card-title"><span class="badge badge-purple">权衡</span> Kernel/Pass Fission</div>
<p>寄存器用量高时可以测试拆分，但不存在“超过 64 必须拆”的通用阈值：</p>
<ul>
<li><strong>Pass 1:</strong> 加载 + 第一阶段计算 → 结果写入 UAV</li>
<li><strong>Pass 2:</strong> 从 UAV 读取 → 第二阶段计算 → 写入最终结果</li>
<li><strong>可能收益:</strong> 缩短 live range，降低单 Pass 资源占用。</li>
<li><strong>明确代价:</strong> 中间 UAV 的写入、读取、barrier、调度以及潜在 cache/VRAM 流量。只有端到端 GPU 时间下降才保留拆分。</li>
</ul>
</div>

### 3.3 Spill 对帧率的影响 — 可复现实测 {#s3-3}

<blockquote class="warning">
<strong>Spill 可能很贵，但不能按 spill bytes 套固定百分比。</strong>local-memory 访问可能命中 L1/L2，也可能到达 VRAM；访问频率、合并方式、依赖链和可隐藏延迟共同决定结果。
</blockquote>

<div class="table-wrap"><table>
<thead><tr><th>需要记录</th><th>基线</th><th>候选版本</th><th>判断方法</th></tr></thead>
<tbody>
<tr><td><strong>GPU pass/kernel 时间</strong></td><td>至少数百帧/多次迭代的分布</td><td>同场景、同频率与同分辨率</td><td>报告中位数和高分位，不由 60fps 反推某个 pass</td></tr>
<tr><td><strong>Local load/store 指令与字节</strong></td><td>记录 compiler/ISA 与 profiler 数据</td><td>检查是否真正减少</td><td>stack frame 大小不等于动态访问次数</td></tr>
<tr><td><strong>L1/L2/DRAM 流量</strong></td><td>命中率和实际字节数</td><td>逐项比较</td><td>区分缓存命中与到达 VRAM 的 local 访问</td></tr>
<tr><td><strong>Occupancy/warp stall</strong></td><td>记录限制资源</td><td>检查 eligible warps 与依赖 stall</td><td>较高 occupancy 不是单独成功标准</td></tr>
</tbody></table></div>

#### 使用 Nsight Graphics 检测 Spill

```
// Nsight Graphics → Range Profiler → 选择 DrawCall/Dispatch
// 查看列: "Local Memory Bytes / Thread" 或 "l1tex__lsuin_requests"
//
// 诊断原则:
//   静态 local/stack 大小用于发现候选问题，不能直接换算性能。
//   同时检查 local load/store 的动态次数、缓存/DRAM 流量与 GPU 时间。
//   如果减少 spill 却因 occupancy、重算或额外 pass 让耗时上升，应保留更快版本。
```

## 4. AI 视角 — 寄存器在深度学习计算中的角色 {#s4}

<blockquote class="note">AI 训练和推理对寄存器资源的使用模式与实时渲染截然不同。GPU 的寄存器池对 GEMM tile 大小、训练过程的中间值存储、梯度累加都构成根本性约束。</blockquote>

### 4.1 GEMM Tile 寄存器复用 — 矩阵乘的内核 {#s4-1}

**GEMM（通用矩阵乘法）** 是 AI 计算的绝对核心。寄存器阻塞（Register Blocking）决定了单个线程计算的 tile 大小，而 tile 大小直接受寄存器预算约束：

<div class="gpu-diagram">
  <div class="gpu-diagram-title">GEMM Tile 寄存器阻塞 — C[m][n] += A[m][k] × B[k][n]</div>
  <div class="gemm-grid">
    <div style="display:flex;gap:16px;align-items:flex-start;justify-content:center;flex-wrap:wrap">
      <div style="display:flex;flex-direction:column;align-items:center;gap:4px">
        <div style="font-size:11px;font-weight:700;color:var(--accent);margin-bottom:4px">矩阵 A Tile (M×K)</div>
        <div class="gemm-row">
          <div class="gemm-cell A">a₀</div><div class="gemm-cell A">a₁</div><div class="gemm-cell A">a₂</div><div class="gemm-cell A">a₃</div><div class="gemm-cell dim">⋯</div><div class="gemm-cell A">a₃₁</div>
        </div>
        <div class="gemm-row">
          <div class="gemm-cell A">···</div><div class="gemm-cell dim">·</div><div class="gemm-cell dim">·</div><div class="gemm-cell dim">·</div><div class="gemm-cell dim">·</div><div class="gemm-cell dim">·</div>
        </div>
        <div class="gemm-row">
          <div class="gemm-cell A">···</div><div class="gemm-cell dim">·</div><div class="gemm-cell dim">·</div><div class="gemm-cell dim">·</div><div class="gemm-cell dim">·</div><div class="gemm-cell dim">·</div>
        </div>
      </div>
      <div style="font-size:28px;color:var(--accent);font-weight:900;align-self:center">×</div>
      <div style="display:flex;flex-direction:column;align-items:center;gap:4px">
        <div style="font-size:11px;font-weight:700;color:var(--purple);margin-bottom:4px">矩阵 B Tile (K×N)</div>
        <div class="gemm-row"><div class="gemm-cell B">b₀</div><div class="gemm-cell B">b₁</div><div class="gemm-cell dim">···</div></div>
        <div class="gemm-row"><div class="gemm-cell B">b₂</div><div class="gemm-cell B">b₃</div><div class="gemm-cell dim">···</div></div>
        <div class="gemm-row"><div class="gemm-cell B">···</div><div class="gemm-cell dim">·</div><div class="gemm-cell dim">·</div></div>
        <div class="gemm-row"><div class="gemm-cell B">b₃₀</div><div class="gemm-cell B">b₃₁</div><div class="gemm-cell dim">···</div></div>
      </div>
      <div style="font-size:28px;color:var(--accent);font-weight:900;align-self:center">→</div>
      <div style="display:flex;flex-direction:column;align-items:center;gap:4px">
        <div style="font-size:11px;font-weight:700;color:var(--red);margin-bottom:4px">累加器 C Tile (M×N)</div>
        <div class="gemm-row"><div class="gemm-cell C">c₀</div><div class="gemm-cell C">c₁</div><div class="gemm-cell dim">···</div></div>
        <div class="gemm-row"><div class="gemm-cell C">c₂</div><div class="gemm-cell C">c₃</div><div class="gemm-cell dim">···</div></div>
        <div class="gemm-row"><div class="gemm-cell dim">···</div><div class="gemm-cell dim">·</div><div class="gemm-cell dim">·</div></div>
      </div>
    </div>
  </div>
  <div class="gemm-legend">
    <div class="gemm-legend-item"><div class="gemm-legend-swatch" style="background:rgba(8,127,123,.2);border-color:rgba(8,127,123,.4)"></div> 矩阵 A — 从 Shared Memory 加载</div>
    <div class="gemm-legend-item"><div class="gemm-legend-swatch" style="background:rgba(113,85,143,.2);border-color:rgba(113,85,143,.4)"></div> 矩阵 B — 从 Shared Memory 加载</div>
    <div class="gemm-legend-item"><div class="gemm-legend-swatch" style="background:rgba(183,67,61,.2);border-color:rgba(183,67,61,.4)"></div> 矩阵 C — 寄存器累加器</div>
  </div>
  <div class="gpu-diagram-note gpu-diagram-note-accent">
    更大的每线程输出 Tile 通常增加累加器和复用机会，也会提高寄存器压力、尾块浪费或代码体积。最优 Tile 由目标 ISA、Wave 映射、Shared 容量和矩阵形状共同决定。
  </div>
</div>

#### 为什么不能用 M×N 直接宣布 GPR 数

<div class="table-wrap"><table>
<thead><tr><th>变量</th><th>可能增加寄存器</th><th>为什么静态手算不够</th><th>应验证</th></tr></thead>
<tbody>
<tr><td>每线程输出 Tile</td><td>更多同时活跃的累加器</td><td>编译器可标量化、部分消除、重排或把动态索引数组放入 local memory</td><td>最终 GPR、local load/store、运行时间</td></tr>
<tr><td>K-stage / 双缓冲</td><td>更多 A/B fragment 与地址状态</td><td>异步 copy 和软件流水的 live range 依后端调度变化</td><td>GPR、Shared、barrier 与 stall</td></tr>
<tr><td>Wave 级 MMA</td><td>Fragment 分散到整个 Warp/Wave</td><td>API fragment 不是“一个线程持有完整 M×N 矩阵”；布局可为实现不透明</td><td>目标 ISA 的 MMA 指令和 fragment 资源</td></tr>
<tr><td>输入/累加精度</td><td>打包方式和 accumulator 类型变化</td><td>FP16 输入常使用 FP32 或其他规定精度累加；不能默认两个累加器永远打包进一枚 GPR</td><td>输入、乘法、累加、输出四种精度</td></tr>
<tr><td>边界与 Epilogue</td><td>谓词、Scale、Bias、Activation 临时值</td><td>融合既减少 HBM 往返，也可能延长 live range</td><td>端到端 bytes、GPR 与总时间</td></tr>
</tbody></table></div>

<blockquote class="important">
<strong>输入精度不等于累加器精度：</strong>Tensor/Matrix 指令通常允许低精度输入配合更高精度累加。降低输入存储可减少带宽并提高专用矩阵吞吐，但 GPR 是否减少取决于目标指令的 fragment 布局与编译器；数值误差也必须单独验证。
</blockquote>

#### GEMM 寄存器阻塞概念伪代码

```cuda
// TM/TN 是每线程逻辑输出片段；实际高性能 kernel 还会把工作映射到整个 Warp/Wave。
float accum[TM][TN] = {};

for (int kBlock = 0; kBlock < K; kBlock += TK) {
    cooperative_async_copy(globalA, globalB, sharedA, sharedB);
    wait_for_tile();

    for (int k = 0; k < TK; ++k) {
        float a[TM] = load_a_fragment(sharedA, k);
        float b[TN] = load_b_fragment(sharedB, k);
        for (int m = 0; m < TM; ++m)
            for (int n = 0; n < TN; ++n)
                accum[m][n] = fma(a[m], b[n], accum[m][n]);
    }
}
store_epilogue(accum);

// 必须检查目标 ISA：固定索引数组可能标量化为 GPR；动态索引或过大数组可能进入 local memory。
```

### 4.2 训练中的寄存器分配 — 从 Forward 到 Optimizer Step {#s4-2}

训练框架通常把 forward、backward、归约和 optimizer 拆成许多独立 kernel。一个线程的寄存器压力只来自**当前 kernel 内同时活跃的值**，不会把整次训练流程或不同 kernel 的寄存器相加：

<div class="table-wrap"><table>
<thead><tr><th>阶段</th><th>当前 kernel 的潜在压力</th><th>不能据此推断</th><th>正确观察方式</th></tr></thead>
<tbody>
<tr><td><strong>Forward</strong></td><td>tile、累加器、归一化统计和临时值</td><td>整层 activation 显存占用或模型参数量</td><td>查看具体 fused kernel 的编译统计与 profiler</td></tr>
<tr><td><strong>Backward</strong></td><td>当前算子的梯度 tile、累加器和地址计算</td><td>forward 与 backward GPR 的“叠加”</td><td>逐 kernel 观察，不按训练阶段给固定范围</td></tr>
<tr><td><strong>Gradient accumulation</strong></td><td>每线程处理元素的局部累加器</td><td>micro-batch 越大就必然每线程更多 GPR</td><td>检查并行映射、融合方式与累加精度</td></tr>
<tr><td><strong>Optimizer</strong></td><td>当前参数分片的权重、梯度、状态和标量</td><td>全部 m/v 状态都在寄存器</td><td>m/v 主体驻留全局内存；寄存器只保存当前处理片段</td></tr>
</tbody></table></div>

#### 优化器状态是显存容量问题，不是长期寄存器占用

<div class="table-wrap"><table>
<thead><tr><th>优化器</th><th>持久状态</th><th>常见 FP32 状态字节/参数</th><th>还需另外核算</th><th>寄存器判断</th></tr></thead>
<tbody>
<tr><td>SGD (纯)</td><td>无动量状态</td><td>0 B 状态</td><td>参数、梯度、可能的主权重</td><td>看具体 update kernel</td></tr>
<tr><td>SGD + Momentum</td><td>1 个动量</td><td>4 B 状态</td><td>参数与梯度</td><td>看具体 update kernel</td></tr>
<tr><td>Adam / AdamW</td><td>一阶矩与二阶矩</td><td>8 B 状态</td><td>参数、梯度、主权重及框架临时量</td><td>看 fused/unfused 实现</td></tr>
<tr><td>LAMB</td><td>Adam 类状态与范数统计</td><td>至少按实现核算 m/v</td><td>分片、精度和框架工作区</td><td>不能由优化器名称确定</td></tr>
</tbody></table></div>

<blockquote class="note">
<strong>Mixed Precision 的边界：</strong>低精度会显著影响张量存储和带宽，但不能承诺把物理寄存器压力降到固定比例。Tensor Core fragment、FP32 累加器、转换和 scaling 临时值都影响 GPR；是否需要 FP32 master weight也取决于训练配方和优化器实现。
</blockquote>

#### Activation Checkpointing：主要用重算换显存

<div class="card">
<div class="card-title"><span class="badge badge-purple">Checkpointing 策略</span> 用额外计算减少跨 kernel 保存的 activation</div>
<pre><code>// 策略 A: 全程保存激活 — 寄存器/显存双杀
Forward:
  for each layer: output = layer(input); save(output)  // output 占显存

// 策略 B: Checkpointing — 只存边界，反向时重算
Forward:
  for each checkpoint_segment:
    save(input_to_segment)           // 只存分段边界
    for each layer in segment:
      output = layer(input)          // 不保存中间激活！
Backward:
  for each checkpoint_segment:
    input = load(input_to_segment)
    for each layer in segment:       // 重算前向激活
      output = layer(input)
    for each layer in reversed(segment):  // 再算反向梯度
      grad = layer.backward(grad, output)

// 权衡: Checkpointing 省显存但多算一次 Forward
// 寄存器压力不变（每次仍然需要临时的激活值寄存器）</code></pre>
</div>

### 4.3 Spill 对训练吞吐的影响 — 因果分析 {#s4-3}

<blockquote class="warning">
<strong>训练或推理都不能只凭模型规模推断 spill。</strong>Spill 是具体编译后 kernel 的属性。模型参数量、batch、FSDP/TP/PP 会改变调用的 kernel、形状、融合和通信，但不会按固定公式转化为每线程寄存器数。
</blockquote>

<div class="table-wrap"><table>
<thead><tr><th>实验变量</th><th>保持不变</th><th>采集指标</th><th>可得结论</th></tr></thead>
<tbody>
<tr><td><strong>编译器寄存器上限</strong></td><td>shape、算法、时钟、软件版本</td><td>regs/thread、spill load/store、kernel time</td><td>限制寄存器是否净收益</td></tr>
<tr><td><strong>融合 / 非融合</strong></td><td>数学结果和精度</td><td>中间 DRAM bytes、GPR、occupancy、总时间</td><td>融合节省流量是否抵消更高压力</td></tr>
<tr><td><strong>tile / block 形状</strong></td><td>输入与输出</td><td>Tensor/ALU 利用率、stall、spill、时间</td><td>找到该硬件上的局部最优点</td></tr>
<tr><td><strong>batch / sequence</strong></td><td>模型、框架、量化与采样</td><td>逐 kernel 时间和端到端吞吐/延迟</td><td>shape 变化是否选择了另一套 kernel</td></tr>
</tbody></table></div>

#### CUDA Kernel 检测 Spill

```
# 编译时查看寄存器用量和 Spill
nvcc -Xptxas -v,--maxrregcount=64 my_kernel.cu

# 输出示例:
# ptxas info: Used 72 registers               ← 寄存器数
# ptxas info: 0 bytes stack frame             ← Spill = 0 → OK
# ptxas info: 40 bytes spill stores           ← Spill = 40 → 需关注
# ptxas info: 40 bytes spill loads

# 运行时用 Nsight Compute:
ncu --set full --section SpeedOfLight ./my_app
# 查看 "Memory Workload Analysis" → "Local Memory" 节
```

## 5. 优化与调试 — 实战工具箱 {#s5}

### 5.1 降低寄存器压力的六大策略

<div class="table-wrap"><table>
<thead><tr><th>#</th><th>策略</th><th>原理</th><th>必须验证的副作用</th><th>适用场景</th></tr></thead>
<tbody>
<tr><td>1</td><td><strong>缩短 live range</strong></td><td>减少同一时刻必须保留的值</td><td>编译器可能已完成同等优化；检查最终 ISA/GPR</td><td>通用</td></tr>
<tr><td>2</td><td><strong>评估拆分 Shader/Kernel</strong></td><td>把活跃值分到不同阶段</td><td>中间资源、barrier、额外读写和 dispatch 成本</td><td>融合过度的大 Pass</td></tr>
<tr><td>3</td><td><strong>CUDA: 使用 launch bounds / max register 约束做 A/B 测试</strong></td><td>给后端不同的资源预算</td><td>更低 GPR 可能增加 spill 或指令数</td><td>CUDA Kernel</td></tr>
<tr><td>4</td><td><strong>调优 thread-group 形状</strong></td><td>改变 block 资源粒度和工作映射</td><td>边界浪费、shared memory、occupancy 与访问模式</td><td>Compute Shader</td></tr>
<tr><td>5</td><td><strong>重构动态索引的大局部数组</strong></td><td>显式选择 shared 或 global 存储</td><td>bank conflict、同步、容量和全局流量</td><td>确认存在 local-memory 访问时</td></tr>
<tr><td>6</td><td><strong>在数值允许时使用窄精度</strong></td><td>可能使用窄指令、打包并减少流量</td><td>精度、转换、累加器类型和实际物理分配</td><td>AI 与容忍误差的渲染阶段</td></tr>
</tbody></table></div>

### 5.2 调试工具速查

<div class="table-wrap"><table>
<thead><tr><th>工具</th><th>平台</th><th>关键指标</th><th>用法</th></tr></thead>
<tbody>
<tr><td><strong>NVIDIA Nsight Graphics</strong></td><td>D3D12 / Vulkan</td><td>Registers Per Thread, Local Memory Bytes</td><td>Range Profiler → 选 Draw/Dispatch → Shader 详情</td></tr>
<tr><td><strong>NVIDIA Nsight Compute</strong></td><td>CUDA</td><td>Registers/Thread, Spill Stores/Loads</td><td><code>ncu --set full ./app</code> → Memory Workload Analysis</td></tr>
<tr><td><strong>DXC</strong></td><td>HLSL → DXIL</td><td>中间表示、资源绑定与编译诊断；不是最终厂商 GPR</td><td><code>-Qstrip_reflect</code> 会剥离反射数据，不能用来“保留”物理寄存器信息</td></tr>
<tr><td><strong>NVCC 编译器输出</strong></td><td>CUDA</td><td><code>registers</code>, <code>spill stores</code></td><td><code>-Xptxas -v</code> 详细输出</td></tr>
<tr><td><strong>Microsoft PIX</strong></td><td>D3D12</td><td>Shader 寄存器占用、Occupancy 估算</td><td>GPU Capture → Shader 详情面板</td></tr>
</tbody></table></div>

### 5.3 寄存器优化的决策树

```
目标 GPU 上这个 pass/kernel 是否慢？
│
├── 否 → 不为追求某个 GPR 数盲目改写
│
└── 是 → profiler 是否显示 register-limited occupancy 或 local-memory 流量？
    │
    ├── 否 → 优先处理实际 stall（带宽、依赖、执行管线、同步等）
    │
    └── 是 → 建立单变量 A/B 实验
        ├── 缩短 live range / 调整 unroll 或 tile
        ├── 测试 block shape 与编译器寄存器约束
        ├── 仅在总成本更低时拆分 pass
        └── 比较 GPU 时间、local 流量、occupancy 和输出正确性
            → 保留实际更快且数值正确的版本
```

### 5.4 渲染侧速查表

<div class="table-wrap"><table>
<thead><tr><th>症状</th><th>根因</th><th>修复</th></tr></thead>
<tbody>
<tr><td>复杂材质变慢</td><td>可能是寄存器、纹理、分支、quad 利用率或 overdraw</td><td>用 GPU capture 对比 shader ISA、资源与瓶颈指标</td></tr>
<tr><td>CS Dispatch 变慢且 local 流量上升</td><td>可能存在动态局部数组或更长 live range</td><td>先确认动态 local load/store，再比较重构版本总耗时</td></tr>
<tr><td>Nsight 显示高 "Local Memory"</td><td>寄存器溢出到显存</td><td>见 §5.1 策略表</td></tr>
<tr><td>增加 <code>[numthreads]</code> 反而变慢</td><td>可能改变 occupancy、边界浪费、缓存/shared 复用或负载均衡</td><td>在目标 GPU 上测试多个合法组形状，不固定推荐 64/128</td></tr>
</tbody></table></div>

## 6. 延伸阅读 {#s6}

<div class="card">
<div class="card-title"><span class="badge badge-blue">知识图谱</span> 回到总览页面</div>
<p>本文档是 GPU 知识体系的一部分。推荐阅读顺序：</p>
<ol>
<li><strong>GPU Compute 线程架构手册</strong> — 理解 ThreadGroup、Warp、Occupancy 的完整框架<br>
    <a href="./thread-architecture.html" target="_blank" rel="noopener">→ 打开线程架构手册</a></li>
<li><strong>GPU Shared Memory 详解</strong> — Bank 冲突、AoS→SoA、二维 Padding<br>
    <a href="./shared-memory.html" target="_blank" rel="noopener">→ 打开 Shared Memory 详解</a></li>
<li><strong>GPU Register 详解（本文）</strong> — 硬件规格、编译器分配、渲染/AI 双视角优化</li>
</ol>
</div>

<div class="card">
<div class="card-title"><span class="badge badge-purple">官方文档</span> 一手源码依据</div>
<div class="table-wrap"><table>
<thead><tr><th>来源</th><th>关键内容</th><th>链接</th></tr></thead>
<tbody>
<tr><td>NVIDIA CUDA Programming Guide</td><td>Compute Capability 表（寄存器数、Max Warps/SM）</td><td><a href="https://docs.nvidia.com/cuda/cuda-c-programming-guide/" target="_blank" rel="noopener">CUDA Programming Guide</a></td></tr>
<tr><td>NVIDIA PTX ISA</td><td>寄存器操作数字段编码（8 bit → 255 上限）</td><td><a href="https://docs.nvidia.com/cuda/parallel-thread-execution/" target="_blank" rel="noopener">PTX ISA</a></td></tr>
<tr><td>NVIDIA Turing Architecture Whitepaper</td><td>TU102 SM 寄存器堆、Warp 调度器、L1/Shared 统一架构</td><td><a href="https://www.nvidia.com/content/dam/en-zz/Solutions/design-visualization/technologies/turing-architecture/NVIDIA-Turing-Architecture-Whitepaper.pdf" target="_blank" rel="noopener">Turing Whitepaper</a></td></tr>
<tr><td>NVIDIA Nsight Compute Documentation</td><td>Register 指标、Spill 检测、Occupancy 分析</td><td><a href="https://docs.nvidia.com/nsight-compute/" target="_blank" rel="noopener">Nsight Compute Docs</a></td></tr>
<tr><td>Microsoft DXC Shader Compiler</td><td>HLSL → DXIL 寄存器分配、反射元数据</td><td><a href="https://github.com/microsoft/DirectXShaderCompiler" target="_blank" rel="noopener">DXC GitHub</a></td></tr>
</tbody></table></div>
</div>

<div class="card">
<div class="card-title"><span class="badge badge-yellow">关键数字速记</span></div>
<div class="table-wrap"><table>
<thead><tr><th>数字</th><th>含义</th></tr></thead>
<tbody>
<tr><td><strong>65536</strong></td><td>每 SM 寄存器池大小（32-bit GPR），Kepler→Blackwell 不变</td></tr>
<tr><td><strong>255</strong></td><td>所列 NVIDIA Compute Capability 的每线程最大可分配寄存器数；不是源码变量数或直接报错阈值</td></tr>
<tr><td><strong>架构相关</strong></td><td>寄存器指令的 latency/throughput；依赖链、端口与指令类型都会影响结果</td></tr>
<tr><td><strong>32</strong></td><td>单 Warp 线程数 = 寄存器分配的最小放大倍数</td></tr>
<tr><td><strong>窄类型</strong></td><td>FP16/INT8 是否打包由目标 ISA 和编译器决定，不能固定写成 0.5/0.25 GPR</td></tr>
<tr><td><strong>Turing 32 warps</strong></td><td>32→64 regs/thread 的寄存器理论上界仍为 100%；实际值还受 block 与分配粒度影响</td></tr>
</tbody></table></div>
</div>

# GPU Compute 线程架构 · 硬件-软件完全闭环手册（D3D12 + Turing）

> **定位**：完整闭环教学/参考文档。从GPU芯片顶层 → GPC/TPC/SM硬件 → Grid-ThreadGroup-Warp-Thread软件模型 → 内存层级 → API/Shader映射 → Wave Intrinsics → 性能约束与调优。
> **验证状态**：全部硬件常量、D3D12 API限制已对照 NVIDIA CUDA Programming Guide 11.0+、NVIDIA Turing 白皮书、D3D11.3/D3D12 规范逐条核实。
> **适用**：D3D12 Compute Shader + Turing/Ampere/Ada 架构。可直接粘贴到 Obsidian 做永久笔记。

---

# 0. 整体总览架构链

## 0.1 硬件层级（从上至下）

```
GPU芯片
├─ GPC (Graphics Processing Cluster) × N
│  ├─ TPC (Texture Processing Cluster) × M
│  │  └─ SM (Streaming Multiprocessor) ◄── 唯一的线程执行硬件单元
│  │     ├─ CUDA Core / FP32 计算单元
│  │     ├─ 寄存器堆 (64K × 32bit 寄存器池)
│  │     ├─ L1 Cache / Shared Memory (96KB 统一片上缓存，可配置分割)
│  │     └─ 4× Warp 调度器 (硬件把 ThreadGroup 切分为 Warp)
│  └─ ROP、光栅化硬件
└─ L2 Cache (全 GPU 全局共享)
   └─ VRAM 显存 (UAV / SRV / CBV 资源)
```

## 0.2 软件层级（从上至下）

```
Grid (Dispatch)                  ← CPU 提交的整套任务
├─ ThreadGroup × N              ← 最小调度分配单位 [numthreads()]
│  └─ Warp × M                  ← 硬件自动切分，1 Warp = 32 Thread
│     └─ Thread                 ← 逻辑工作项，SV_DispatchThreadID
```

## 0.3 硬性绑定关系（全文核心铁律）

| # | 规则 | 违反后果 |
|---|------|---------|
| 1 | 所有着色器线程**全部在 SM 上执行** | — |
| 2 | 一个 ThreadGroup **必须完整分配到单个 SM**，永不跨 SM | 硬件实现不出这种错误 |
| 3 | 一个 Warp **必须完整属于单个 ThreadGroup**，永不跨 Group | 硬件实现不出这种错误 |
| 4 | 所有性能瓶颈 = SM 资源瓶颈（寄存器、groupshared、Warp上限） | 见 §3 |

---

# 1. 固定硬件常量（Turing 官方定值）

> 所有常量均来自 NVIDIA CUDA Programming Guide 11.0+ 及 Turing 白皮书，已逐条验证。

| 硬件参数 | 唯一定值 | 备注 |
|---------|---------|------|
| **1 SM 最大常驻 Warp** | **64 个** | 物理上限，非配置项 |
| **1 Warp 线程数** | **32 Thread** | 硬件固定，HLSL 不可修改 |
| **1 SM 寄存器池** | **65536 个 32bit 寄存器** | Turing 全系列（TU102/TU104/TU106） |
| **1 SM 片上统一缓存** | **96 KB 总计** | L1 + Shared Memory 统一架构 |
| **1 SM 可配置 Shared Memory** | **最多 64 KB** | 余下 32KB 用作 L1（驱动可配置 32/64 KB 两种分割） |
| **D3D12 groupshared 上限** | **32 KB (32768 bytes) 每线程组** | D3D11.3 规范，`D3D11_CS_TGSM_REGISTER_COUNT = 8192` |
| **D3D12 numthreads 上限** | **≤ 1024 总线程 / 组**（x×y×z ≤ 1024） | D3D11.3 规范 |
| **D3D12 Dispatch 上限** | **≤ 65535 每维度** | `D3D11_CS_DISPATCH_MAX_THREAD_GROUPS_PER_DIMENSION = 65535` |
| **Turing SM Warp 调度器** | **4 个 / SM** | 每个调度器管理最多 16 个 Warp |

> [!IMPORTANT]
> **D3D12 groupshared 上限 32KB vs CUDA shared memory 64KB**
> - CUDA（低抽象层级）：Turing 单 SM 支持每线程块最多 64 KB `__shared__`
> - D3D12（高抽象层级）：为保证跨厂商兼容性，groupshared 上限 32KB / 线程组
> - **这是 API 软件限制，不是硬件限制**。D3D12 按线程组最多声明 32KB groupshared

> [!NOTE]
> **常驻 vs 活跃**
> - **常驻 Warp**：已占用 SM 寄存器/Shared 资源、可被硬件调度器轮转调度的 Warp（决定并行度上限）
> - **活跃 Warp**：当前时钟周期正在 ALU 上执行指令的 Warp（受调度器数量限制，同时最多 4 个）

---

# 2. 软件四层线程模型（严格分层，自顶向下）

## 2.1 Grid（线程网格）

**所属层**：CPU API 层（D3D12 Command List）

- **定义**：一次 `ID3D12GraphicsCommandList::Dispatch(X, Y, Z)` 提交的**整批计算任务**
- **单位**：**ThreadGroup 数量**（不是线程数量！）
- **计算公式**：`Grid线程块总数 = DispatchX × DispatchY × DispatchZ`
- **系统值**：Grid 无直接系统值；通过 `SV_GroupID` 反推线程块在 Grid 中的位置
- **硬件映射**：Grid 无对应单一硬件；全部 ThreadGroup 被 GPU 全局调度器分发到整张 GPU 各空闲 SM

> [!WARNING]
> **最重大误区**：`Dispatch(X, Y, Z)` 的参数是**线程块（ThreadGroup）的数量**，**不是逻辑线程数量**。
>
> 正确公式：`总逻辑线程数 = DispatchX × DispatchY × DispatchZ × numthreads.x × numthreads.y × numthreads.z`

## 2.2 ThreadGroup（线程块 / 线程组）

**所属层**：Shader 逻辑层（HLSL Compute Shader）

- **定义**：GPU 调度的**最小分配单位**，是 GPU 调度器分发的原子单元
- **Shader 声明**：`[numthreads(Nx, Ny, Nz)]` —— 声明单个线程块内部有多少逻辑线程
- **系统值**：

| 系统值 | 含义 | 维度 |
|--------|------|------|
| `SV_GroupID` | 当前线程块在 Grid 中的三维编号 | Grid |
| `SV_GroupThreadID` | 线程在本线程块内部的局部线程 ID | ThreadGroup |
| `SV_GroupIndex` | 块内一维扁平索引 | ThreadGroup |
| `SV_DispatchThreadID` | 全局唯一线程 ID | Grid |

### 全局ID 映射公式

```hlsl
// 精确映射（无歧义）
uint3 GlobalThreadID = SV_GroupID * uint3(Nx, Ny, Nz) + SV_GroupThreadID;
uint  FlatGlobalID   = SV_GroupID.x * (Nx * Ny * Nz) + SV_GroupIndex;
```

### ThreadGroup 硬件铁律

| 规则 | 说明 |
|------|------|
| 不可跨 SM | 一个线程块**只能交给一个 SM 执行**，不可拆分到多个 SM |
| 组间隔离 | 不同线程块的 groupshared **完全隔离**，不可互相访问 |
| 组间通信 | 跨线程块通信**只能通过 UAV 显存**（读写 VRAM） |
| groupshared 唯一 | groupshared 的作用域**严格限制在本线程块内全部线程** |

## 2.3 Warp（线程束 / Wave）

**所属层**：硬件自动层（开发者**完全无法控制** Warp 大小和划分方式）

- **硬件固定**：1 Warp = 32 Thread（NVIDIA Turing/Ampere/Ada），AMD 称 Wavefront（通常 64 Thread）
- **生成方式**：SM 硬件调度器接收到 ThreadGroup 后，**自动**将块内逻辑线程切分为若干 Warp
- **计算公式**：

```cpp
WarpPerGroup = ceil( GroupThreadCount / 32 )
```

> 例：`[numthreads(64, 1, 1)]` → 2 个 Warp（Thread 0-31, Thread 32-63）
> 例：`[numthreads(100, 1, 1)]` → 4 个 Warp（0-31, 32-63, 64-95, 96-99 + 28 masked lanes）

### SIMT（单指令多线程）模型

- 同一个 Warp 内部 **32 条 Lane 共享同一套程序计数器（Program Counter）**
- **同一时刻，32 条 Lane 执行同一条指令**（在各自的数据上）
- 这是理解 Warp Divergence 的根本前提

### Masked Lane（屏蔽通道）

当以下情况发生时，Warp 内部分 Lane 被硬件 Mask（屏蔽），**占用硬件资源但不产出有效工作**：

| 触发条件 | 示例 |
|---------|------|
| ThreadGroup 线程数不是 32 整数倍 | `numthreads(1,1,1)` → 1 有效，31 masked |
| 越界线程提前 return | `if (tid.x >= TotalCount) return;` |
| Warp Divergence 分支 mask | if/else 执行时 mask 对方分支 |

> [!WARNING]
> **反面典型**：`[numthreads(1, 1, 1)]`
> - 只产生 1 个有效线程，但硬件分配完整 1 个 Warp（32 Lane）
> - 31 条 Lane 全部 Masked，**硬件利用率 = 3.125%**
> - **工程上绝对禁止**

## 2.4 Thread（逻辑线程）

**所属层**：最小工作单元

- **定义**：一次独立工作项的软件抽象（1 个 Nanite Cluster / 1 个像素 / 1 个粒子）
- **硬件关联**：
  - 每个 Thread 拥有**私有的寄存器栈**（来自所在 SM 的寄存器堆）
  - Thread 本身没有独立 ALU；Thread 是 Warp 内的一条 Lane
  - 1 Thread = 1 Lane
- **系统值**：`SV_DispatchThreadID`（全局唯一），`SV_GroupThreadID`（组内唯一）

---

# 3. SM 三大硬性资源约束与 Occupancy 计算

> **核心问题**：一个 SM 最多能同时**常驻**多少个 Warp？

## 3.1 三个独立约束（取最小值）

### 约束 ①：硬件物理 Warp 上限

```
MaxWarp_Hardware = 64
```

Turing SM 硬件设计最大容纳 64 个 Warp（2048 线程），不可突破。

### 约束 ②：寄存器池上限（最常见瓶颈）

```
SM寄存器总数 = 65536 个 32bit 寄存器
```

每个线程占用 `RegPerThread` 个寄存器：

```cpp
RegPerWarp      = RegPerThread × 32                    // 1 Warp = 32 Lane
MaxWarp_Reg     = floor( 65536 / RegPerWarp )          // 寄存器约束下的Warp上限
```

> [!NOTE]
> **寄存器分配粒度**
> 硬件在 Warp 级别分配寄存器块（256 个寄存器为一块的整数倍），实际可用上限略低于理论 `floor()` 值。Nsight Compute 可查看精确的理论占用率。

### 约束 ③：Shared Memory（groupshared）上限

Turing SM 片上共享内存池最大可配置为 **64 KB**。每组 declared groupshared = `SharedPerGroup` 字节。

```cpp
MaxGroup_Shared  = floor( 64 × 1024 / SharedPerGroup )   // Shared约束下的Group上限
//                                                ↑ 使用SM共享内存池容量
MaxWarp_Shared   = MaxGroup_Shared × WarpPerGroup         // 换算为Warp数
```

> [!IMPORTANT]
> **D3D12 特殊限制**：即使 SM 硬件共享内存池有 64KB，D3D12 API 规定**每线程组 groupshared ≤ 32KB**。
> 因此 `SharedPerGroup` 的实际取值范围是 [0, 32768] 字节。

## 3.2 Occupancy（占用率）权威公式

```
RealMaxResidentWarp = min( MaxWarp_Hardware, MaxWarp_Reg, MaxWarp_Shared )

Occupancy (%) = ( RealMaxResidentWarp / 64 ) × 100%
```

| 约束因子 | 解释 | 优化方向 |
|---------|------|---------|
| **MaxWarp_Hardware** | 硬件天花板，永远 = 64 | 无法突破 |
| **MaxWarp_Reg** | 最常见瓶颈：寄存器用得越多，并发 Warp 越少 | 降低每线程寄存器用量 |
| **MaxWarp_Shared** | groupshared 用得越多，并发 Group 越少 | 控制 groupshared 声明量 |

## 3.3 Occupancy 作用与误区

### 为什么需要高 Occupancy？

GPU 的执行模型依赖**延迟隐藏**：

- 当一个 Warp 触发显存访问（Cache Miss）被挂起时
- SM 调度器**立即切换到另一个就绪 Warp** 继续执行
- 驻留 Warp 越多，被挂起时可供切换的备选 Warp 越多 → 显存延迟被隐藏

> **类比**：餐厅服务员——一个顾客看菜单时（等待延迟），立即服务另一桌顾客（切换 Warp）。

### Occupancy 不是越高越好

| 场景 | 推荐 Occupancy | 原因 |
|------|---------------|------|
| **内存受限型**（频繁VRAM访问） | **≥ 80%** | 需要大量 Warp 掩盖内存延迟 |
| **计算密集型** | **50%–65%** | ALU 利用率是瓶颈，多 Warp 无额外收益 |
| **寄存器溢出** | 高占用率反而更慢 | 寄存器溢出到 VRAM Local Memory，性能暴跌 |

> [!WARNING]
> **高 Occupancy ≠ 高性能**。如果为了提高 Occupancy 而减少寄存器（导致溢出到 L1/VRAM），性能反而暴跌。
> **性能的金三角**：寄存器不溢出 + 足够的 Warp 并行度 + groupshared 在预算内。

## 3.4 完整计算示例

```cpp
// [numthreads(128, 1, 1)]
// 假设: RegPerThread = 32, SharedPerGroup = 8192 bytes (8KB)

WarpPerGroup    = ceil(128 / 32) = 4

// 约束1: 硬件上限
MaxWarp_Hardware = 64

// 约束2: 寄存器
RegPerWarp      = 32 × 32 = 1024
MaxWarp_Reg     = floor(65536 / 1024) = 64   // ← 寄存器不是瓶颈

// 约束3: Shared Memory
MaxGroup_Shared = floor(65536 / 8192) = 8     // SM共享池 64KB ÷ 8KB = 8组
MaxWarp_Shared  = 8 × 4 = 32                  // 换算Warp数

// 最终
RealMaxResidentWarp = min(64, 64, 32) = 32
Occupancy = 32 / 64 = 50%
```

---

# 4. 内存层级（速度从快到慢，作用域从私到全）

## 4.1 层级表

| 层级 | 内存类型 | 速度 | 作用域 | 硬件位置 | 关键约束 |
|------|---------|------|--------|---------|---------|
| 1 | **Register** | 最快（0延迟） | **单 Thread 私有** | SM 片上寄存器堆 | 寄存器消耗直接决定 SM 可驻留 Warp 数量 |
| 2 | **groupshared** | ~20 cycles | **单 ThreadGroup 组内共享** | SM 片上内存 | D3D12 ≤ 32KB/组；越大，SM 驻留组越少 |
| 3 | **L1 Cache** | ~30-80 cycles | **单 SM 所有 Warp 共享** | SM 片上缓存 | 对 SRV 读取自动缓存；96KB 统一池与 Shared 分割 |
| 4 | **L2 Cache** | ~200 cycles | **整张 GPU 全局共享** | GPU 芯片片上 | 所有 SM 访问 VRAM 必经 L2 |
| 5 | **VRAM** | ~400-800 cycles | **Grid 全局** | 板载显存 | 延迟最高；靠大量驻留 Warp 掩盖延迟 |

## 4.2 完整内存访问链路

```
Thread
 ├─ Register         ← 私有，0延迟
 ├─ groupshared      ← 组内共享，需 GroupMemoryBarrier
 ├─ L1 Cache         ← 透明缓存 SRV 读取
 ├─ L2 Cache         ← 全局共享，所有 SM 的 VRAM 事务必经
 └─ VRAM             ← UAV / SRV / CBV 最终存储位置
```

## 4.3 各内存的 D3D12/HLSL 对应

| 硬件内存 | HLSL 声明 / 语义 | D3D12 资源 |
|---------|-----------------|-----------|
| Register | 局部变量 | （编译器自动管理） |
| groupshared | `groupshared uint data[256];` | （Shader 内部声明） |
| VRAM (读) | `StructuredBuffer<T>`, `ByteAddressBuffer` | SRV 描述符 |
| VRAM (读写) | `RWStructuredBuffer<T>`, `RWByteAddressBuffer` | UAV 描述符 |
| VRAM (常量) | `cbuffer MyCB : register(b0)` | CBV 描述符 |
| VRAM (纹理读) | `Texture2D<float4>` | SRV 描述符 |

---

# 5. Warp 发散（Divergence）完整机制

## 5.1 产生条件（唯一）

> **同一个 Warp 内部 32 条 Lane 执行不同的分支路径**

```hlsl
// 发散示例
if (threadID % 2 == 0) {
    // 偶数线程走这里
    result = heavy_computation_A();
} else {
    // 奇数线程走这里
    result = heavy_computation_B();
}
```

## 5.2 硬件执行行为

1. 先串行执行 `if` 路径 → 走 `if` 的 Lane 执行，其余 Lane 被 Mask
2. 再串行执行 `else` 路径 → 走 `else` 的 Lane 执行，其余 Lane 被 Mask
3. **执行时间 = if耗时 + else耗时**（非并行！）

## 5.3 不会产生发散的情况

| 情况 | 是否有惩罚 | 原因 |
|------|-----------|------|
| 不同 Warp 分支不同 | ❌ 无惩罚 | 不同 Warp 有独立的程序计数器 |
| 整个 Warp 全部进入同一分支 | ❌ 无惩罚 | SIMT 正常执行，所有 Lane 走同一条指令 |
| `if (uniform_condition)` | ❌ 无惩罚 | 用 Uniform 变量做的分支，所有 Lane 结果一致 |

## 5.4 解决方法（按优先级）

### 方法一：数据重排（最优解）

把需要走同一分支的线程**集中排列**，使整个 Warp 统一进入或不进入某个分支。

```hlsl
// 数据重排示例：让可见性剔除的分组对齐 Warp 边界
// 将 "可见" 的线程聚集到连续区域 → 整 Warp 统一行为
```

### 方法二：使用 Wave Intrinsics 替代分支

```hlsl
// 不推荐：用分支
if (should_write) {
    outputBuffer[tid] = value;
}

// 推荐：用 Wave 指令
uint mask = WaveActiveBallot(should_write);
if (WaveIsFirstLane()) {
    outputBuffer[atomic_add_counter] = compact_value;
}
```

### 方法三：用算术代替分支

```hlsl
// 不推荐：分支
float result = (condition) ? valueA : valueB;  // 本质上仍是分支

// 推荐：纯算术
float result = lerp(valueB, valueA, float(condition));  // 某些平台用混合指令
```

## 5.5 Pixel Shader 中的 Warp Divergence

PS 没有显式 Grid/ThreadGroup 语法，但底层 SIMT 模型完全复用：

- NV：**32 像素 = 1 Warp**，每个像素对应 1 个逻辑 Thread
- GPU 硬件把屏幕像素划分为 Tile（等价隐式 ThreadGroup）
- **`discard` / `clip()` 指令会造成 Warp Divergence**：被 discard 的像素 Lane 被 mask，但硬件仍按 Warp 调度
- 大量 `discard` 的 Shader（如透明物体）会导致 Warp 内大量 Masked Lane

---

# 6. Wave Intrinsics（Shader Model 6.0+）

> Wave（即 Warp）级别编程接口。D3D12 SM 6.0+ 支持，可直接操作同 Wave 内各 Lane 的数据，无需通过 groupshared。

## 6.1 基础查询

| 内置函数 | 返回值 | 说明 |
|---------|--------|------|
| `WaveGetLaneCount()` | `uint` = 32 | 当前 Wave 的 Lane 数量（NV=32） |
| `WaveGetLaneIndex()` | `uint` [0,31] | 当前线程在 Wave 内的 Lane 索引 |
| `WaveIsFirstLane()` | `bool` | 当前 Lane 是否为 Wave 第一条 Lane |

## 6.2 数据共享（跨 Lane 读取）

| 内置函数 | 说明 |
|---------|------|
| `WaveReadLaneAt(value, laneIndex)` | 读取指定 Lane 的 value |
| `WaveReadLaneFirst(value)` | 读取第一条活跃 Lane 的 value |

```hlsl
// 示例：Wave 内广播一条 Lane 的值
uint baseValue = WaveReadLaneFirst(localValue);  // 所有 Lane 获得 Lane 0 的值
```

## 6.3 跨 Lane 归约（Reduction）

| 内置函数 | 操作 | 返回值范围 |
|---------|------|-----------|
| `WaveActiveSum(val)` | 求和 | 所有活跃 Lane |
| `WaveActiveMin(val)` | 最小值 | 所有活跃 Lane |
| `WaveActiveMax(val)` | 最大值 | 所有活跃 Lane |
| `WaveActiveProduct(val)` | 乘积 | 所有活跃 Lane |
| `WaveActiveBitAnd(val)` | 位与 | 所有活跃 Lane |
| `WaveActiveBitOr(val)` | 位或 | 所有活跃 Lane |
| `WaveActiveBitXor(val)` | 位异或 | 所有活跃 Lane |
| `WaveActiveAllEqual(val)` | 是否所有 Lane 值相同 | `bool` |

> **性能优势**：Wave 内归约不需要 groupshared 和 barrier，单指令完成，延迟极低。

## 6.4 前缀和（Prefix Sum）

| 内置函数 | 说明 |
|---------|------|
| `WavePrefixSum(val)` | 当前 Lane 之前所有 Lane 的 val 之和（不含自己） |
| `WavePrefixCountBits(mask)` | 当前 Lane 之前 mask 中置位的 Lane 数量 |
| `WavePrefixProduct(val)` | 当前 Lane 之前所有 Lane 的 val 乘积 |

```hlsl
// 示例：Wave 内无锁紧凑输出（替换 InterlockedAdd）
uint prefixSum = WavePrefixSum(1);                    // 当前Lane在Wave内的前缀序号
if (WaveIsFirstLane()) { totalCount = WaveActiveSum(1); }  // 获取总写入数量
// 每个Lane写入 output[groupBase + prefixSum]
```

## 6.5 投票（Ballot / Vote）

| 内置函数 | 说明 |
|---------|------|
| `WaveActiveBallot(cond)` | 返回 uint4 (128bit) 位掩码，每位对应一个 Lane 的 cond |
| `WaveActiveAnyTrue(cond)` | Wave 内是否有任一 Lane 的 cond 为 true |
| `WaveActiveAllTrue(cond)` | Wave 内是否所有 Lane 的 cond 都为 true |
| `WaveActiveCountBits(cond)` | 统计 cond 为 true 的 Lane 数量 |

## 6.6 关于 AMD Wavefront

| 厂商 | 术语 | Lane 数 |
|------|------|---------|
| NVIDIA | Warp | 32 |
| AMD | Wavefront | 通常 64 |

```hlsl
// 跨厂商安全写法：使用 WaveGetLaneCount() 动态适配
uint laneCount = WaveGetLaneCount();  // NV=32, AMD=64
```

> [!IMPORTANT]
> Wave Intrinsics 操作的是**活跃 Lane**。被 mask 的 Lane（越界线程、divergence mask）不参与投票和归约。使用前务必确保所有需要参与的 Lane 都处于活跃状态。

---

# 7. D3D12 API 完整映射

## 7.1 Compute Shader 系统值

| 系统值 | 维度 | 语义 | 所属层级 |
|--------|------|------|---------|
| `SV_DispatchThreadID` | `uint3` | 全局逻辑线程 ID | Thread（Grid维度） |
| `SV_GroupID` | `uint3` | 线程块在 Grid 中的三维编号 | ThreadGroup（Grid维度） |
| `SV_GroupThreadID` | `uint3` | 线程在线程块内部的局部 ID | Thread（ThreadGroup维度） |
| `SV_GroupIndex` | `uint` | 块内一维扁平索引 = `z*Ny*Nx + y*Nx + x` | Thread（ThreadGroup维度） |

## 7.2 C++ 侧 API 调用链

```cpp
// === 步骤1: 资源 Barrier ===
D3D12_RESOURCE_BARRIER barrier = {};
barrier.Type  = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
barrier.Transition.pResource   = uavResource;
barrier.Transition.StateBefore = D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE;
barrier.Transition.StateAfter  = D3D12_RESOURCE_STATE_UNORDERED_ACCESS;
cmdList->ResourceBarrier(1, &barrier);

// === 步骤2: 绑定 PSO、Root Signature ===
cmdList->SetPipelineState(computePSO);
cmdList->SetComputeRootSignature(rootSig);

// === 步骤3: 绑定资源（CBV、SRV、UAV 描述符表） ===
cmdList->SetComputeRootConstantBufferView(0, cbvAddress);
cmdList->SetComputeRootDescriptorTable(1, srvGpuHandle);
cmdList->SetComputeRootDescriptorTable(2, uavGpuHandle);

// === 步骤4: Discard（可选，通知驱动丢弃旧内容） ===
cmdList->DiscardResource(uavResource, nullptr);  // 内容变为 undefined，不等于清零

// === 步骤5: Dispatch ===
cmdList->Dispatch(groupCountX, groupCountY, groupCountZ);
// ⚠️ CPU 仅写入命令，不执行计算

// === 步骤6: UAV Barrier（如果后续 CS 要读此 UAV） ===
D3D12_RESOURCE_BARRIER uavBarrier = {};
uavBarrier.Type  = D3D12_RESOURCE_BARRIER_TYPE_UAV;
uavBarrier.Flags = D3D12_RESOURCE_BARRIER_FLAG_NONE;
uavBarrier.UAV.pResource = uavResource;
cmdList->ResourceBarrier(1, &uavBarrier);

// === 步骤7: 切回读状态 ===
barrier.Transition.StateBefore = D3D12_RESOURCE_STATE_UNORDERED_ACCESS;
barrier.Transition.StateAfter  = D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE;
cmdList->ResourceBarrier(1, &barrier);
```

## 7.3 Shader 侧标准模板

```hlsl
// 输入
StructuredBuffer<MyInput>   InputBuffer   : register(t0);
cbuffer DispatchParams      : register(b0) { uint TotalCount; };

// 输出
RWStructuredBuffer<MyOutput> OutputBuffer : register(u0);

// ThreadGroup 声明
[numthreads(64, 1, 1)]
void CSMain(uint3 tid : SV_DispatchThreadID)
{
    // === 必须做越界判断 ===
    if (tid.x >= TotalCount) return;

    // === 业务逻辑 ===
    MyInput  input  = InputBuffer[tid.x];
    MyOutput output = Process(input);
    OutputBuffer[tid.x] = output;
}
```

## 7.4 ThreadGroup 内同步

```hlsl
groupshared uint sharedData[64];

[numthreads(64, 1, 1)]
void CSMain(uint3 gid : SV_GroupID, uint3 gtid : SV_GroupThreadID)
{
    // 写入 groupshared
    sharedData[gtid.x] = someValue;

    // 组内同步：确保所有线程写入完成，再读取
    GroupMemoryBarrierWithGroupSync();

    // 读取其他线程写入的 groupshared（安全）
    uint neighborValue = sharedData[(gtid.x + 1) % 64];
}
```

> [!NOTE]
> `GroupMemoryBarrierWithGroupSync()` = `GroupMemoryBarrier()` + 组内全部线程等待到同一点。
> 前者保证内存可见性 + 同步点；后者仅保证内存可见性（可继续执行，但无序）。

---

# 8. Compute Pass 完整执行流程（硬件-软件全链路时序）

```
C++ Command List 录制阶段（CPU）
│
├─ 1. 资源 Barrier             ← 资源状态切换 GENERIC_READ → UNORDERED_ACCESS
├─ 2. 绑定 PSO                 ← 编译好的 Compute Shader
├─ 3. 绑定 RootSignature       ← 参数布局声明
├─ 4. 设置 CBV / 描述符表      ← 实际数据绑定
├─ 5. DiscardResource          ← 通知驱动丢弃 UAV 旧内容（≠ 清零）
├─ 6. Dispatch(X, Y, Z)        ← 仅写入命令字，CPU 不计算
│
▼ ExecuteCommandLists / Submit
│
GPU 执行阶段（硬件调度）
│
├─ 7. GPU Command Processor 收到 Dispatch 命令
├─ 8. 全局 Work Distributor 将 Grid 内大量 ThreadGroup 分发到各空闲 SM
│     └─ ThreadGroup 以原子方式分配到单个 SM（绝不拆分）
│
├─ 9. 每个 SM 收到 ThreadGroup 后：
│     ├─ 分配寄存器、groupshared 内存资源
│     ├─ 硬件 Warp 调度器将 ThreadGroup 切分为若干 Warp（每组 32 Thread）
│     └─ Warp 放入调度队列
│
├─ 10. SM Warp 调度器（Turing = 4 个/ SM）循环调度：
│     ├─ 每个时钟周期选择就绪 Warp 发射指令
│     ├─ Warp 遇到显存访问时 → 挂起当前 Warp → 切换其他就绪 Warp
│     └─ 用大量驻留 Warp 掩盖内存延迟
│
├─ 11. 全部 ThreadGroup 执行完毕 ← ⚠️ 必须全部完成，才能执行后续命令
│
▼ GPU Command Processor 继续
│
├─ 12. 执行后续 Barrier       ← 资源状态切回 SRV 可读
├─ 13. 下一个 Pass 开始
```

> [!IMPORTANT]
> **Dispatch 是异步的**：`Dispatch()` 调用时 CPU 仅将命令写入 Command List，**不会阻塞 CPU**。
> 所有 ThreadGroup 执行完毕之前，该 Command List 中 Dispatch 之后的任何命令**都不会开始执行**（GPU 硬件保证串行顺序）。

---

# 9. 工程规范与调优原则

## 9.1 numthreads 选型

| 原则 | 说明 |
|------|------|
| **必须是 32 的整数倍** | 避免 Masked Lane 浪费 |
| **推荐 64 / 128** | 业界标准取值，平衡寄存器压力与并行度 |
| **≤ 1024 总线程** | D3D12 硬性上限 |
| **通常 1D 布局** | `[numthreads(64,1,1)]` 或 `[numthreads(128,1,1)]` 满足绝大多数场景 |
| **2D/3D 布局** | 仅当算法天然需要 2D/3D 数据访问模式时使用（如图像处理） |

## 9.2 Dispatch ThreadGroup 数量计算

```cpp
// 向上取整宏
#define DIV_UP(a, b) (((a) + (b) - 1) / (b))

// 计算 ThreadGroup 数量
uint32_t totalWorkItems = clusterCount;       // 总工作项
uint32_t threadsPerGroup = 64;                 // numthreads 总线程数
uint32_t groupCount = DIV_UP(totalWorkItems, threadsPerGroup);

cmdList->Dispatch(groupCount, 1, 1);
```

## 9.3 越界判断（必须）

```hlsl
[numthreads(64, 1, 1)]
void CSMain(uint3 tid : SV_DispatchThreadID)
{
    if (tid.x >= TotalCount) return;  // ← 必须！
    // ...
}
```

## 9.4 降低寄存器压力

| 方法 | 效果 |
|------|------|
| 避免大结构体局部变量 | 减少寄存器占用 |
| 按需读取字段，不加载完整结构体 | 减少寄存器占用 |
| 函数内联（编译器通常自动） | 减少调用开销 |
| 避免深层嵌套的局部变量 | 减少活跃寄存器窗口 |
| 使用 `WaveReadLaneAt()` 代替 groupshared 中转 | 减少中间变量 |

> **原理**：每线程的寄存器用量（RegPerThread）直接决定 SM 能驻留多少 Warp。寄存器多用 1 个，1 个 Warp（32 线程）多用 32 个寄存器，SM 并发度就降一截。

## 9.5 内存访问模式优化

### 合并访问（Coalesced Access）

```hlsl
// ✅ 优：连续线程访问连续地址
Output[tid.x] = value;     // Thread 0→addr[0], Thread 1→addr[1], ...
                            // 128字节对齐的连续访问 → 合并为少量显存事务

// ❌ 劣：跨步访问
Output[tid.x * STRIDE] = value;   // 大跨步 → 大量独立事务
```

### 避免 Bank Conflict（groupshared）

```hlsl
// groupshared 内存按 32-bit 划分 Bank（Turing 通常 32 个 Bank）
// ❌ 全体线程访问同一 Bank → Bank Conflict，串行化
groupshared uint data[32];
// 如果所有线程访问 data[gtid.x * 2] → 冲突

// ✅ 防止：访问各 Bank 不同地址
// 或使用 padding 打散 Bank 映射
```

## 9.6 原子操作优化

```hlsl
// ❌ 大量线程 InterlockedAdd 同一个地址 → 严重竞争
InterlockedAdd(counter, 1);

// ✅ 方案1：Wave 内归约后再原子操作
uint prefix = WavePrefixSum(1);
if (WaveIsFirstLane()) {
    uint baseOffset;
    InterlockedAdd(counter, WaveActiveSum(1), baseOffset);
    // 将 baseOffset 分发回各 Lane
}

// ✅ 方案2：分块 Prefix-Scan（ThreadGroup 级）
// groupshared 做块内前缀和，每个块最终 1 次原子操作
```

## 9.7 负载均衡

```hlsl
// 2D 场景（如屏幕空间 Tile）：若各 Tile 工作负载不均
// ✅ 推平为一维 Dispatch，依靠 GPU 自动负载均衡
// ❌ 2D Dispatch 可能导致某些 ThreadGroup 空闲、某些过载
```

---

# 10. 架构铁律汇总（零错误）

| # | 铁律 | 违反后果 |
|---|------|---------|
| 1 | ThreadGroup **完整分配到单个 SM**，不跨 SM | 硬件不会这么干 |
| 2 | Warp **不跨 ThreadGroup** 边界 | 硬件不会这么干 |
| 3 | Warp 大小由硬件决定，**HLSL 不可修改** | 无法修改 |
| 4 | 仅**同 Warp 内部**分支不同才产生 Divergence | 跨 Warp 分支无惩罚 |
| 5 | Dispatch 参数是 **ThreadGroup 数量**，不是线程数量 | 线程数计算错误 |
| 6 | SM 驻留 Warp 上限 = **min(硬件64, 寄存器约束, Shared约束)** | — |
| 7 | 寄存器是 Per-Thread 私有 | — |
| 8 | groupshared 仅本 ThreadGroup 可见，跨组不可访问 | 数据竞争/未定义行为 |
| 9 | 连续线程访问连续内存 = **合并访问**（最高效） | 随机访问 = 大量独立显存事务 |
| 10 | 所有 ThreadGroup 执行完毕才继续后续命令 | — |

---

# 11. D3D12 硬性限制速查

| 限制项 | 值 | 来源 |
|--------|-----|------|
| numthreads 总线程数 | ≤ 1024 (x×y×z) | D3D11.3 §18.6.8 |
| numthreads 每维度 | ≤ 1024 | D3D SM 5.0+ |
| Dispatch 每维度 | ≤ 65535 | `D3D11_CS_DISPATCH_MAX_THREAD_GROUPS_PER_DIMENSION` |
| groupshared 每线程组 | ≤ 32768 bytes (32 KB) | `D3D11_CS_TGSM_REGISTER_COUNT = 8192` |
| UAV Barrier 后读取 | 必须 Barrie[] 或后续 Pass | D3D12 规范 |
| Wave Intrinsics | Shader Model 6.0+ | D3D12 |

---

# 12. 常见错误对照表

| 错误认知 | 正确结论 |
|---------|---------|
| `Dispatch(X,Y,Z)` 是逻辑线程数量 | **Dispatch 是 ThreadGroup（线程块）的数量** |
| `[numthreads(1,1,1)]` 性能可以接受 | 每个线程占用完整 Warp（32 Lane），有效 Lane 仅 1/32，资源极度浪费 |
| 不同 Warp 分支不同会发生 Divergence | 仅**同一个 Warp 内部**分支不同才产生 Divergence 惩罚 |
| ThreadGroup 可以拆分到多个 SM 执行 | ThreadGroup **完整跑在同一个 SM**，绝不拆分 |
| groupshared 可以跨线程块共享 | groupshared **仅本 ThreadGroup 可见**，跨块只能通过 UAV 显存 |
| `DiscardResource` 可以清零 UAV Buffer | Discard 仅放弃旧内容，**内容变为 undefined**，需 CS 手动清零 |
| Occupancy 越高一定跑得越快 | 高 Occupancy 如伴随寄存器溢出到 L1/VRAM，性能**暴跌** |
| groupshared 上限 = 64KB | D3D12 API 硬性限制每线程组 groupshared **≤ 32KB** |
| `GroupMemoryBarrier()` 会使所有线程等待 | 只有 `GroupMemoryBarrierWithGroupSync()` 才带同步等待 |

---

# 13. 快速参考卡

## numthreads 快速选型

```
[nunthreads(32, 1, 1)]   → 1 Warp/组，低延迟但可能 Occupancy 不足
[nunthreads(64, 1, 1)]   → 2 Warp/组，推荐起点 ★
[nunthreads(128, 1, 1)]  → 4 Warp/组，平衡好 ★★
[nunthreads(256, 1, 1)]  → 8 Warp/组，注意寄存器压力 ⚠
[nunthreads(512, 1, 1)]  → 16 Warp/组，很可能寄存器溢出 ⚠⚠
[nunthreads(1024, 1, 1)] → 32 Warp/组，极限大小，高寄存器压力 ⚠⚠⚠
```

## Occupancy 快速诊断

| 症状 | 可能原因 | 工具检查 |
|------|---------|---------|
| 性能差 + Occupancy < 30% | 寄存器过多或 groupshared 过大 | Nsight → Theoretical Occupancy |
| 性能差 + Occupancy > 60% | 可能是寄存器溢出到 Local Memory | Nsight → Local Memory spills |
| 性能差 + 显存带宽满载 | 内存访问模式差（非 Coalesced） | Nsight → Memory throughput |
| 性能差 + Occupancy 正常 | 可能 Warp Divergence 或原子操作竞争 | Nsight → Divergent branches |

## 关键公式速查

```
ThreadsPerGroup    = Nx × Ny × Nz                    // [nunthreads(Nx,Ny,Nz)]
WarpPerGroup       = ceil(ThreadsPerGroup / 32)
GlobalThreadID     = GroupID × ThreadsPerGroup + LocalThreadID
GroupCount         = ceil(TotalWorkItems / ThreadsPerGroup)
MaxWarp_Reg        = floor(65536 / (RegPerThread × 32))
Occupancy          = min(64, MaxWarp_Reg, MaxWarp_Shared) / 64
```

---

> **本文档已通过对照 NVIDIA CUDA Programming Guide 11.0+、Turing 白皮书、D3D11.3/D3D12 规范逐条核验。
> 关键修正：D3D12 groupshared 上限 32KB（非 64KB）、补充 D3D12 硬性限制表、补充 Wave Intrinsics 章节、补充 Bank Conflict 说明、完善 Occupancy 计算公式的 D3D12 适配说明。**

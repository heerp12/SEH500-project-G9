# SEH500 项目详解：K64F 通用 2D/3D 标量场监测节点

> 更新：2026-12-02 · 对应代码：`SEH500-project`（2026-11-25 版本）

---

## 一、整体在做什么

```
 ┌──────────────────────── K64F ─────────────────────────┐
 │ PIT1 定时到 → 采样器触发所有节点 → 虚拟驱动给出读数     │
 │      → 挑出有效节点 → IDW 插值成 2D 网格 / 3D 体素      │
 │      → 打包成帧（带 CRC）→ UART0 发出                   │
 │ UART0 收到命令 → 解析帧 → 执行（开始/停止/注入热点…）   │
 └──────────────────────────┬────────────────────────────┘
                            │ OpenSDA USB 虚拟串口 115200
 ┌────────────────────────── PC ─────────────────────────┐
 │ 后台线程收字节 → 解析帧 → 把分块拼回完整的场           │
 │      → render.py 画图 / verify.py 用 numpy 验算        │
 └───────────────────────────────────────────────────────┘
```

**核心思想：固件不绑定具体传感器。** 节点坐标、物理量、网格大小都写在 package 里；节点读数通过统一的“驱动接口”获取。现在接的是虚拟驱动，以后换成真实传感器，只需要替换驱动文件，其他代码不用改。

**作业要求对照**

| 要求 | 本项目 |
|---|---|
| ≥3 种外设 | 串口（收发都有，经 OpenSDA）、板载 RGB LED、板载按键 SW2/SW3 |
| ≥1 种中断 | UART0 接收、PIT 定时器、按键端口中断 |
| 100 行汇编，构成功能块 | `idw3d.S`：`idw3d_asm` + `idw_gather_asm`，共 101 条指令 |
| 不能基于示例代码 | 自定义协议、package、虚拟节点、IDW 均为自写 |

---

## 二、代码分层

```
source/
├─ SEH500-project.c   main：板级初始化 → app_init → 死循环 app_poll
├─ app/        业务层：状态机、把一轮采样结果变成帧
├─ protocol/   通信层：环形缓冲区、帧编解码、CRC、命令分发
├─ sensor/     数据来源层：驱动接口、虚拟驱动、场模型、随机数、采样器
├─ packages/   配置层：水质 2D、粮仓 3D 的全部参数
├─ idw/        计算层：C 版和汇编版 IDW
├─ hal/        硬件层：LED、按键、PIT、UART（只有这一层直接碰外设）
└─ util/       DWT 周期计数
host/          Python 上位机
packages/      两个 package 的 JSON（与 C 参数一致，给上位机用）
docs/          AI_USAGE.md、本文档
```

依赖方向是单向的：app 调用其他各层，各层再调用 hal；下层不会反过来调用上层。

---

## 三、启动流程

```
main()
 ├─ BOARD_InitBootPins()     UART0 引脚 PTB16/17（IDE 生成）
 ├─ BOARD_InitBootClocks()   内核 120 MHz，总线 60 MHz
 ├─ BOARD_InitBootPeripherals()
 └─ app_init()
     ├─ hal_led_init()       三色灯 GPIO，全灭
     ├─ hal_timer_init()     PIT 通道 0 每 1 ms 中断一次
     ├─ hal_button_init()    SW2/SW3 下降沿中断
     ├─ hal_uart_init()      UART0 115200，开接收中断
     ├─ perf_init()          打开 DWT 周期计数器
     ├─ rng_seed(0)          使用固定种子
     ├─ bind_package(粮仓)   默认用 3D package
     └─ 三色灯一起亮 150 ms（上电提示）
```

**故意不调用 `BOARD_InitDebugConsole()`**：SDK 的 PRINTF 默认也走 UART0，会和二进制协议抢同一个串口。

---

## 四、中断与主循环：中断只置标志，工作都在主循环里做

| 中断 | 优先级 | 做什么 |
|---|---|---|
| UART0_RX_TX | 1（最高） | 把 8 字节硬件 FIFO 读空，写进 1 KB 环形缓冲区；处理溢出（OR）标志 |
| PIT0 | 2 | `s_ms++`，系统毫秒计数 |
| PIT1 | 3 | 置 `s_sample_due = 1` |
| PORTA / PORTC | 4 | 按键消抖：距离上次有效按下 ≥50 ms 才算一次，置事件位 |

主循环 `app_poll()` 每一圈做五件事：

1. **收命令**：从环形缓冲区逐字节取出，交给帧解析器；完整帧交给 `cmd_handle()`，坏帧亮红灯
2. **按键**：SW2 切到下一个场景，SW3 在随机位置加一个热点
3. **采样定时到了**：上一轮还没做完就记一次 `sample_overruns`，否则 `sampler_start()`
4. **一轮采样完成**：发原始数据 → 逐个物理量做插值并发场 → 发 STATS，绿灯翻转
5. **红灯计时**：亮满 300 ms 熄灭

**为什么这样设计**：中断函数短，不会互相阻塞；所有状态只在主循环里修改，不存在竞争。中断和主循环之间只靠单字节 volatile 标志和“单生产者、单消费者”环形缓冲区通信；按键事件掩码在读取并清零时短暂关中断。

---

## 五、通信层

**1. 环形缓冲区 `ringbuf.c`**：只有中断写 `head`，只有主循环写 `tail`，所以不需要加锁；容量是 2 的幂，用 `& mask` 回绕；满了就丢新字节并计数。

**2. 帧格式**（多字节字段一律小端）
```
A5 5A | type | seq | len(2) | payload(≤256) | crc16(2)
```
CRC 用 CRC-16/CCITT-FALSE（多项式 0x1021，初值 0xFFFF），覆盖 type 到 payload 末尾，逐位实现（`crc16.c`）。标准校验值 `"123456789"` → 0x29B1，C 和 Python 两边都验证过。

**3. 解析器 `frame.c`**：逐字节运行的状态机
```
SYNC0 → SYNC1 → TYPE → SEQ → LEN_L → LEN_H → PAYLOAD → CRC_L → CRC_H
```
- CRC 边收边算，收完最后一个字节立刻比较
- `len > 256` 直接丢弃，计长度错误
- CRC 不对就丢弃计数，回到 SYNC0 重新找 `A5 5A`
- 在 SYNC1 又收到 `A5` 时留在 SYNC1，所以 `A5 A5 5A` 也能对齐
- 不依赖硬件，可以在 PC 上编译做测试

**4. 命令分发 `cmd.c`**
- `cmd_send()`：组帧 → 亮蓝灯 → 阻塞发送 → 灭蓝灯
- 按 type 分发，每个分支先检查 len；PING 原样回 token，GET_INFO 回 INFO，未知类型回 `ERR 0x01`，其余回 `ACK {命令类型, 状态}`
- 状态码：0 成功、1 长度错、2 参数错、3 忙（例如采样中切换 package）

**5. 帧类型**

| 方向 | 类型 |
|---|---|
| PC → K64F | 0x01 PING、0x02 GET_INFO、0x03 START、0x04 STOP、0x05 SET_PERIOD、0x06 ADD_HOTSPOT、0x07 CLEAR_HOTSPOTS、0x08 SET_SEED、0x09 SET_NOISE、0x0A SET_IDW_IMPL、0x0B SET_PACKAGE、0x0C SET_SCENE |
| K64F → PC | 0x81 PONG、0x82 INFO、0x90 ACK、0x91 RAW_SAMPLE、0x92 FIELD_HDR、0x93 FIELD_CHUNK、0x94 STATS、0x9F ERR |

---

## 六、一轮采样的完整过程（以粮仓为例：36 个节点，2048 个体素，周期 2 s）

1. **PIT1 中断**：置 `sample_due`
2. **`sampler_start()`**：对 36 个节点逐个 `drv->trigger(slot)`，状态设为 PENDING。先全部触发、再统一收结果，和真实传感器（如 HTU21D No-Hold 模式）的工作方式一致，总耗时只是一次转换的时间
3. **`sampler_poll()`**（主循环每圈调用）：对 PENDING 的节点调 `drv->poll()`；返回 0 记成功，返回负数或超时 100 ms 记失败，返回 1 下一圈再问；全部有结果后本轮结束
4. **`field_tx_send_raw()`**：每个物理量发一帧 RAW_SAMPLE，内容是每个节点的 `(slot, status, value)`（36 节点 = 218 字节，一帧装得下）
5. **`field_tx_send_field()`**（每个物理量各一次）：
   1. `idw_gather`：挑出 status = 0 的节点，打包成 `{x, y, z, v}`
   2. `idw3d_asm` 或 `idw_ref`：生成整个场，同时算 min、max、argmax、mean
   3. DWT 记录第 1、2 步的周期数
   4. 发 FIELD_HDR（59 字节：网格信息、周期数、统计量）
   5. 每 60 个 float（240 字节）一块发 FIELD_CHUNK，带 `field_id` 和块序号。粮仓 35 块约 8.5 KB，115200 下约 0.75 s
6. **`send_stats()`**：9 个计数器：轮数、读取次数、成功次数、CRC 错、长度错、UART 溢出、缓冲区丢字节、采样过载、运行时间

水质 package 有 3 个物理量 × 1089 格，约 13 KB，传输约 1.2 s，所以默认周期是 2 s。

---

## 七、虚拟传感器层

**驱动接口 `sensor_if.h`**：`init / trigger(slot) / poll(slot, float *out)`，out 是 n_ch 个 float。

**虚拟驱动 `sim_driver.c`**：`trigger` 记下时间；`poll` 没到模拟转换时间（2 ms）返回“忙”，然后按丢失概率随机失败，否则返回节点坐标处的真实值 + 高斯噪声，并限制在物理范围内。

**场模型 `sim_model.c`**
```
v(p,t) = base + grad·p + gain × Σ amp_h(t)·exp(−|p−c_h|² / 2σ_h²)  （再加噪声）
amp_h(t) = min(amp + rate × 已过分钟数, amp_max)
```
- 基线 + 线性梯度：粮仓越往上越凉，水质浊度越往下游越高
- 高斯热点振幅随时间增长，模拟霉变发热“越来越严重”
- `gain`：同一个热点对不同物理量影响不同。水质污染源：pH −0.4、浊度 +12、水温 +0.6
- 场景：每个 package 3 个（无热点 / 1 个 / 2 个）；SW2 或 SET_SCENE 加载，SW3 或 ADD_HOTSPOT 追加，最多 8 个，满了替换最老的

真实场已知，所以上位机能精确算插值误差和热点定位误差，这是虚拟节点的好处。

**随机数 `rng.c`**：xorshift32（三次移位异或，种子固定即可复现）+ Box-Muller（一次生成两个正态数，存一个下次用）。

---

## 八、package 机制

| | 水质 2D | 粮仓 3D |
|---|---|---|
| 区域 | 32 × 32 m 河段 | 6 × 6 × 2.8 m 粮仓 |
| 网格 | 33 × 33，步长 1 m | 16 × 16 × 8，步长 0.4 m |
| 节点 | 5 个（十字形） | 36 个（4 层 × 3×3 根电缆） |
| 物理量 | pH、浊度、水温 | 温度 |

两个 package 都编译进固件，用 SET_PACKAGE 运行时切换；`bind_package()` 会同时重新绑定虚拟驱动、场模型和采样器。上位机的 `packages/*.json` 与 C 参数完全一致。

---

## 九、IDW 算法和汇编实现

**算法（幂次 p = 2）**
```
对每个体素 p：w_i = 1 / d_i²，值 = Σ(w_i·v_i) / Σw_i
若 d_i² < 1e-6（体素正好在节点上），直接取该节点的值
```
用 d² 就**不需要开方**，内循环只有乘、加和一次除法。

**数据布局**（汇编直接按偏移读，头文件用 `_Static_assert` 固定）
- `idw_node_t {x, y, z, v}` 16 字节，一条 `vldmia r7!, {s0-s3}` 读完并自动后移
- `idw_grid_t`：nx/ny/nz 在 0/2/4，origin 在 8/12/16，step 在 20/24/28
- `idw_stats_t`：min 0、max 4、argmax 8、mean 12

**`idw3d_asm` 结构**（z、y、x 顺序，与体素存储顺序一致）
```
保存 r4-r11、lr；从栈上取第 5 个参数 st（AAPCS：前 4 个参数走 r0-r3）
n 为 0 直接返回
保存 s16-s29（AAPCS：s16-s31 由被调函数保存）
准备常量：EPS、1.0、0.0、±FLT_MAX、三个步长
z 循环 → y 循环 → x 循环：
  num = den = 0
  节点循环：
    vldmia 读节点 → 三个 vsub 求 dx/dy/dz
    vmul + 两个 vfma 求 d²
    vcmp + vmrs 把浮点比较结果复制到 CPU 标志 → bmi：d² < EPS 直接取节点值
    vdiv w = 1/d²；vfma num += w·v；vadd den += w
  值 = num / den
  vstmia 存输出（指针后移）；sum += 值；更新 max/argmax、min
  x += step_x（坐标靠累加，不用乘法）
写回统计：mean = sum / 体素数（vcvt 把整数转成浮点）
恢复寄存器，pop {…, pc} 返回
```

**可能被问到的细节**
- **0.0 为什么从整数寄存器搬？** VFP 立即数编码表示不了 0.0（1.0 可以），所以 `movs r12,#0` + `vmov s25, r12`
- **EPS 和 ±FLT_MAX 怎么加载？** `ldr r12, =常量` 从文字池读位模式再 vmov；`.ltorg` 放文字池
- **条件跳转**：浮点“小于”时 N=1，所以 `bmi` 判 d² < EPS；最大值只在“严格大于”时更新（`ble` 跳过）；NaN 不会被误判
- **`idw_gather_asm`**：`ldrsb r12, [r3], #1` 读状态字节（读完指针 +1），状态 0 就读 x/y/z 和该物理量的值打包写入；只用调用者保存的 s0-s3，不用 vpush

**C 参考版 `idw_ref.c`** 与汇编走完全相同的步骤（坐标也累加）。QEMU Cortex-M4 实测：2D 完全一致，3D 最大差 3e-6。

**计算量**：2048 体素 × 36 节点 ≈ 7.4 万次内循环，主要开销是 vdiv（约 14 周期），以上板 DWT 实测为准。

---

## 十、HAL 层细节

- **LED**：低电平点亮，`GPIO_PortClear` 点亮、`GPIO_PortSet` 熄灭
- **PIT**：直接写寄存器。`MCR.FRZ = 1` 调试暂停时定时器也停；`LDVAL = 周期 × 60000 − 1`；中断里写 1 清 `TFLG`；改周期 = 关通道 → 写 LDVAL → 开通道
- **UART**：SDK 默认配置（FIFO 开、接收水位 1），一有字节就进中断，读到 `RCFIFO == 0`；溢出标志靠“先读 S1、再读 D”清除。SDK 串口适配层只有在非阻塞模式才定义同名中断函数，本工程没开，不冲突
- **按键**：下降沿中断已由 `BOARD_InitButtonsPins()` 配好；中断里先清标志（写 1 清零），再做消抖判断

---

## 十一、上位机

| 文件 | 作用 |
|---|---|
| `protocol.py` | 与 C 对应的 CRC、组帧、解析器（坏帧时从帧头后两字节重新搜索）；payload 解成 dict |
| `link.py` | 后台线程读串口；FIELD_HDR 登记待拼装的场，FIELD_CHUNK 按序号存，收齐后 reshape 成 `(nz, ny, nx)` 的 numpy 数组；`command()` 发命令等 ACK |
| `receiver.py` | `ping`：往返延迟 p50/p95/p99；`--fault`：随机翻转比特测 CRC 检出率；`run`：打印每个场的摘要 |
| `render.py` | 2D 每个物理量一张热力图（失败节点画红点）；3D 过最大值体素画 XY/XZ/YZ 三切片；按键 s 场景、h 热点、c 清除、i 切 C/汇编 |
| `verify.py` | `idw`：numpy 重算场与板子对比，C 版和汇编版各跑一次给加速比；`hotspot`：噪声置 0、已知位置注入热点，测定位误差和 RMSE |

---

## 十二、资源与已知局限

**RAM**：场缓冲区 8 KB + 接收缓冲区 1 KB + 发送/解析缓冲区约 0.6 KB + 其他，约 10 KB（K64F 共 256 KB）。

**已知局限**
1. **发送阻塞**：一轮发送 0.75–1.2 s，期间主循环停在发送上；命令先存进环形缓冲区不会丢，但要等发完才处理。改进：中断或 DMA 发送
2. **解析器在长度字段损坏时可能多丢一帧**：坏帧本身仍会被 CRC 检出，不会误执行
3. **热点定位精度受节点间距限制**：IDW 的最大值偏向离热点最近的节点（粮仓水平间距 2 m），报告里可讨论
4. **尚未上板**：只做了交叉编译检查和模拟器测试

## 十三、验证情况

| 项目 | 方法 | 结果 |
|---|---|---|
| 固件编译 | arm-none-eabi-gcc，-Wall -Wextra | 0 错误 0 警告（未链接） |
| 汇编 vs C | QEMU mps2-an386 逐体素比对 | 2D 完全一致，3D 最大差 3e-6 |
| 帧编解码 | C ↔ Python 互相解析，30% 帧故意损坏 | 110 个坏帧全部检出 |
| C IDW vs numpy | 同一组节点数据 | 误差 ≤ 1.1e-5 |
| 上板指标 | receiver.py / verify.py | 待测 |




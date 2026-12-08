# SEH500 Project Explained: K64F Generic 2-D/3-D Scalar-Field Monitoring Node

> Updated 2026-12-02 · Code version: `SEH500-project` as of 2026-11-25

---

## 1. What the system does

```
 ┌──────────────────────── K64F ─────────────────────────┐
 │ PIT1 tick → sampler triggers every node → virtual      │
 │ driver returns readings → keep valid nodes → IDW to a  │
 │ 2-D grid / 3-D voxel field → CRC frames → UART0        │
 │ UART0 command in → frame parser → execute              │
 │ (start / stop / inject hot spot ...)                   │
 └──────────────────────────┬────────────────────────────┘
                            │ OpenSDA USB virtual COM, 115200
 ┌────────────────────────── PC ─────────────────────────┐
 │ reader thread → frame parser → reassemble chunks       │
 │      → render.py draws / verify.py checks with numpy   │
 └───────────────────────────────────────────────────────┘
```

**Key idea: the firmware is not tied to any sensor.** Node positions, quantities and grid size live in a *package*; readings come through one driver interface. Today the driver is virtual; a real sensor later means replacing one driver file and nothing else.

**Assignment requirements**

| Requirement | This project |
|---|---|
| ≥ 3 peripherals | Serial (transmit + receive via OpenSDA), on-board RGB LED, on-board buttons SW2/SW3 |
| ≥ 1 interrupt | UART0 RX, PIT timer, button port interrupts |
| 100 lines of assembly as a functional block | `idw3d.S`: `idw3d_asm` + `idw_gather_asm`, 101 instructions |
| Not based on example code | Own protocol, packages, virtual nodes and IDW |

---

## 2. Code layers

```
source/
├─ SEH500-project.c   main: board init → app_init → loop app_poll
├─ app/        application: state machine, turns a round into frames
├─ protocol/   link: ring buffer, frame codec, CRC, command dispatch
├─ sensor/     data source: driver interface, virtual driver, field model, RNG, sampler
├─ packages/   configuration: water 2-D and silo 3-D parameters
├─ idw/        computation: C and assembly IDW
├─ hal/        hardware: LED, buttons, PIT, UART (the only layer touching peripherals)
└─ util/       DWT cycle counter
host/          Python host
packages/      JSON of both packages (same values as the C tables, for the host)
docs/          AI_USAGE.md, this file
```

Dependencies go one way: app calls the other layers, they call hal; nothing calls upward.

---

## 3. Start-up

```
main()
 ├─ BOARD_InitBootPins()     UART0 pins PTB16/17 (IDE-generated)
 ├─ BOARD_InitBootClocks()   core 120 MHz, bus 60 MHz
 ├─ BOARD_InitBootPeripherals()
 └─ app_init()
     ├─ hal_led_init()       RGB LED GPIO, all off
     ├─ hal_timer_init()     PIT channel 0 interrupt every 1 ms
     ├─ hal_button_init()    SW2/SW3 falling-edge interrupts
     ├─ hal_uart_init()      UART0 115200, RX interrupt on
     ├─ perf_init()          start the DWT cycle counter
     ├─ rng_seed(0)          fixed seed
     ├─ bind_package(silo)   3-D package by default
     └─ all LEDs on for 150 ms (power-on sign)
```

**`BOARD_InitDebugConsole()` is deliberately not called**: the SDK PRINTF also uses UART0 and would clash with the binary protocol.

---

## 4. Interrupts and the main loop: ISRs only set flags

| Interrupt | Priority | Job |
|---|---|---|
| UART0_RX_TX | 1 (highest) | Drain the 8-byte hardware FIFO into a 1 KB ring buffer; handle the overrun (OR) flag |
| PIT0 | 2 | `s_ms++`, the millisecond clock |
| PIT1 | 3 | Set `s_sample_due = 1` |
| PORTA / PORTC | 4 | Debounce: a press counts only ≥ 50 ms after the last one; set an event bit |

`app_poll()` does five things per pass:

1. **Commands**: take bytes from the ring buffer into the frame parser; a complete frame goes to `cmd_handle()`, a bad one lights the red LED
2. **Buttons**: SW2 = next scene, SW3 = hot spot at a random position
3. **Sample tick**: if the previous round is still running, count a `sample_overrun`; else `sampler_start()`
4. **Round finished**: send raw data → interpolate and send each quantity's field → send STATS; toggle green LED
5. **Red LED timer**: off after 300 ms

**Why**: short ISRs never block each other, and all state is changed only in the main loop, so there are no races. ISRs and the loop share only single-byte volatile flags and a single-producer/single-consumer ring buffer; the button event mask is read-and-cleared with interrupts briefly disabled.

---

## 5. Link layer

**1. Ring buffer `ringbuf.c`**: only the ISR writes `head`, only the loop writes `tail`, so no locking; power-of-two size with `& mask` wrap-around; when full, the new byte is dropped and counted.

**2. Frame format** (all multi-byte fields little-endian)
```
A5 5A | type | seq | len(2) | payload(≤256) | crc16(2)
```
CRC-16/CCITT-FALSE (poly 0x1021, init 0xFFFF) over type … end of payload, bitwise (`crc16.c`). Check value `"123456789"` → 0x29B1, verified in C and Python.

**3. Parser `frame.c`**: byte-by-byte state machine
```
SYNC0 → SYNC1 → TYPE → SEQ → LEN_L → LEN_H → PAYLOAD → CRC_L → CRC_H
```
- CRC is updated as bytes arrive and compared on the last byte
- `len > 256` → dropped, length error counted
- bad CRC → dropped and counted, back to SYNC0 to hunt for `A5 5A`
- an extra `A5` in SYNC1 stays in SYNC1, so `A5 A5 5A` still syncs
- hardware-independent, so it also compiles on a PC for tests

**4. Command dispatch `cmd.c`**
- `cmd_send()`: encode → blue LED on → blocking send → blue LED off
- switch on type, length checked first; PING echoes the token, GET_INFO returns INFO, unknown types get `ERR 0x01`, everything else gets `ACK {command, status}`
- status: 0 OK, 1 bad length, 2 bad argument, 3 busy (e.g. changing package mid-round)

**5. Frame types**

| Direction | Types |
|---|---|
| PC → K64F | 0x01 PING, 0x02 GET_INFO, 0x03 START, 0x04 STOP, 0x05 SET_PERIOD, 0x06 ADD_HOTSPOT, 0x07 CLEAR_HOTSPOTS, 0x08 SET_SEED, 0x09 SET_NOISE, 0x0A SET_IDW_IMPL, 0x0B SET_PACKAGE, 0x0C SET_SCENE |
| K64F → PC | 0x81 PONG, 0x82 INFO, 0x90 ACK, 0x91 RAW_SAMPLE, 0x92 FIELD_HDR, 0x93 FIELD_CHUNK, 0x94 STATS, 0x9F ERR |

---

## 6. One sampling round (silo: 36 nodes, 2,048 voxels, 2 s period)

1. **PIT1 interrupt** sets `sample_due`
2. **`sampler_start()`** calls `drv->trigger(slot)` for all 36 nodes and marks them PENDING. Trigger-all-then-poll matches real sensors (e.g. HTU21D no-hold mode): the round costs one conversion time, not 36
3. **`sampler_poll()`** (every loop pass) calls `drv->poll()` on pending nodes: 0 = success, negative or 100 ms timeout = failed, 1 = ask again; the round ends when every node has a result
4. **`field_tx_send_raw()`**: one RAW_SAMPLE frame per quantity with `(slot, status, value)` per node (36 nodes = 218 bytes)
5. **`field_tx_send_field()`** per quantity:
   1. `idw_gather` keeps status-0 nodes as `{x, y, z, v}`
   2. `idw3d_asm` or `idw_ref` builds the field and its min, max, argmax, mean
   3. DWT counts the cycles of steps 1–2
   4. FIELD_HDR (59 bytes: grid, cycles, statistics)
   5. FIELD_CHUNKs of 60 floats (240 bytes) with `field_id` and chunk number; the silo field is 35 chunks, about 8.5 KB, about 0.75 s at 115200
6. **`send_stats()`**: 9 counters: rounds, reads attempted, reads OK, CRC errors, length errors, UART overruns, ring-buffer drops, sample overruns, uptime

The water package (3 quantities × 1,089 cells, about 13 KB) takes about 1.2 s to send, hence the 2 s default period.

---

## 7. Virtual sensor layer

**Driver interface `sensor_if.h`**: `init / trigger(slot) / poll(slot, float *out)`, out holds n_ch floats.

**Virtual driver `sim_driver.c`**: `trigger` stores the time; `poll` returns BUSY until the simulated conversion time (2 ms) has passed, then fails with the set drop-out probability, otherwise returns the true field at the node + Gaussian noise, clamped to the physical range.

**Field model `sim_model.c`**
```
v(p,t) = base + grad·p + gain × Σ amp_h(t)·exp(−|p−c_h|² / 2σ_h²)  (+ noise)
amp_h(t) = min(amp + rate × minutes since added, amp_max)
```
- baseline + linear gradient: the silo is cooler towards the top; turbidity rises downstream
- Gaussian hot spots grow over time, like spoilage heating up
- `gain`: one hot spot affects each quantity differently; water pollution: pH −0.4, turbidity +12, temperature +0.6
- scenes: 3 per package (none / one / two hot spots); SW2 or SET_SCENE loads one, SW3 or ADD_HOTSPOT adds one (max 8, oldest replaced)

Because the true field is known, the host can measure interpolation and localisation error exactly.

**RNG `rng.c`**: xorshift32 (three shift-XORs, reproducible from a seed) + Box–Muller (two normals per call, one kept for next time).

---

## 8. Packages

| | Water 2-D | Silo 3-D |
|---|---|---|
| Domain | 32 × 32 m river reach | 6 × 6 × 2.8 m bin |
| Grid | 33 × 33, 1 m | 16 × 16 × 8, 0.4 m |
| Nodes | 5 (cross pattern) | 36 (4 layers × 3×3 cables) |
| Quantities | pH, turbidity, temperature | temperature |

Both packages are compiled in and switched at run time with SET_PACKAGE; `bind_package()` rebinds the virtual driver, field model and sampler. The host's `packages/*.json` hold the same values.

---

## 9. IDW and the assembly

**Algorithm (power p = 2)**
```
for each voxel p:  w_i = 1 / d_i²,  value = Σ(w_i·v_i) / Σw_i
if d_i² < 1e-6 (voxel on a node) the voxel takes that node's value
```
Using d² means **no square root**; the inner loop is multiply, add and one divide.

**Data layout** (read by offset in assembly, pinned with `_Static_assert`)
- `idw_node_t {x, y, z, v}`, 16 bytes: one `vldmia r7!, {s0-s3}` loads it and advances
- `idw_grid_t`: nx/ny/nz at 0/2/4, origin at 8/12/16, step at 20/24/28
- `idw_stats_t`: min 0, max 4, argmax 8, mean 12

**`idw3d_asm` structure** (z, y, x order = voxel storage order)
```
push r4-r11, lr; load the 5th argument st from the stack (AAPCS: args 1-4 in r0-r3)
return at once if n == 0
vpush s16-s29 (AAPCS: callee saves s16-s31)
constants: EPS, 1.0, 0.0, ±FLT_MAX, the three steps
z loop → y loop → x loop:
  num = den = 0
  node loop:
    vldmia node → three vsub give dx, dy, dz
    vmul + two vfma give d²
    vcmp + vmrs copy the FP compare to the core flags → bmi: d² < EPS takes the node value
    vdiv w = 1/d²; vfma num += w·v; vadd den += w
  value = num / den
  vstmia to output (pointer advances); sum += value; update max/argmax, min
  x += step_x (coordinates accumulated, no multiply)
write stats: mean = sum / voxel count (vcvt converts the integer count)
restore registers, pop {…, pc}
```

**Details worth knowing for questions**
- **Why 0.0 comes from a core register**: the VFP immediate encoding cannot represent 0.0 (it can 1.0), so `movs r12,#0` + `vmov s25, r12`
- **Loading EPS and ±FLT_MAX**: `ldr r12, =constant` reads the bit pattern from the literal pool, then vmov; `.ltorg` places the pool
- **Branches**: an FP "less than" sets N, so `bmi` tests d² < EPS; max updates only on "strictly greater" (`ble` skips); NaN is never mistaken for greater or less
- **`idw_gather_asm`**: `ldrsb r12, [r3], #1` reads the status byte and advances; status 0 → load x/y/z and the chosen quantity's value and store them; it uses only caller-saved s0–s3, so no vpush

**C reference `idw_ref.c`** follows exactly the same steps (coordinates also accumulated). On a QEMU Cortex-M4: identical in 2-D, max difference 3e-6 in 3-D.

**Workload**: 2,048 voxels × 36 nodes ≈ 74,000 inner iterations, dominated by vdiv (about 14 cycles); to be measured with DWT on the board.

---

## 10. HAL details

- **LED**: active low; `GPIO_PortClear` on, `GPIO_PortSet` off
- **PIT**: register level. `MCR.FRZ = 1` stops timers while the debugger halts; `LDVAL = period × 60000 − 1`; write 1 to `TFLG` to clear; changing the period = disable, write LDVAL, enable
- **UART**: SDK default config (FIFO on, RX watermark 1), so a single byte raises the interrupt; the ISR reads until `RCFIFO == 0`; overrun cleared by reading S1 then D. The SDK UART adapter defines a handler of the same name only in non-blocking mode, which this project does not use
- **Buttons**: falling-edge interrupt set by `BOARD_InitButtonsPins()`; the ISR clears the flag (write 1) and then debounces

---

## 11. Host

| File | Role |
|---|---|
| `protocol.py` | CRC, encoder and parser matching the C side (after a bad frame it re-searches from two bytes past the sync); payloads decoded to dicts |
| `link.py` | reader thread; FIELD_HDR opens a pending field, FIELD_CHUNKs fill it by number, complete fields become `(nz, ny, nx)` numpy arrays; `command()` sends and waits for the ACK |
| `receiver.py` | `ping`: round-trip p50/p95/p99; `--fault`: random bit flips to test CRC detection; `run`: per-field summaries |
| `render.py` | 2-D: one heat map per quantity (failed nodes in red); 3-D: XY/XZ/YZ slices through the hottest voxel; keys s scene, h hot spot, c clear, i C/asm |
| `verify.py` | `idw`: numpy recomputation vs board, C and asm runs and speed-up; `hotspot`: zero noise, known hot spot, localisation error and RMSE |

---

## 12. Resources and known limits

**RAM**: 8 KB field buffer + 1 KB RX buffer + about 0.6 KB TX/parser buffers + small state, about 10 KB of 256 KB.

**Known limits**
1. **Blocking transmit**: sending a round takes 0.75–1.2 s and the loop waits; commands are buffered by the RX interrupt and handled afterwards. Fix: interrupt- or DMA-driven TX
2. **A corrupted length field can cost the parser one extra frame**; the bad frame itself is still rejected by CRC
3. **Localisation limited by node spacing**: the IDW maximum leans to the node nearest the hot spot (2 m horizontal spacing in the silo)
4. **Not yet run on the board**: only cross-compile checks and emulator tests so far

## 13. Verification so far

| Item | Method | Result |
|---|---|---|
| Firmware compile | arm-none-eabi-gcc, -Wall -Wextra | 0 errors, 0 warnings (not linked) |
| Assembly vs C | QEMU mps2-an386, voxel by voxel | identical 2-D, max diff 3e-6 3-D |
| Frame codec | C ↔ Python, 30% of frames corrupted | all 110 bad frames detected |
| C IDW vs numpy | same node data | error ≤ 1.1e-5 |
| On-board metrics | receiver.py / verify.py | to be measured |


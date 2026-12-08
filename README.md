# SEH500 – K64F generic 2-D / 3-D scalar-field monitoring node

FRDM-K64F firmware that samples a set of (currently virtual) sensor nodes, interpolates a
2-D field or a 3-D voxel field with Inverse Distance Weighting (C reference + hand-written
Cortex-M4F assembly) and streams it over the OpenSDA USB serial port to a Python host.

## Layout

```
SEH500-project/                MCUXpresso IDE project (repository root)
├─ board/ CMSIS/ component/ device/ drivers/ startup/ utilities/   SDK / Config Tools (do not edit)
├─ source/
│   ├─ SEH500-project.c        main(): board init + main loop
│   ├─ app/                    app_state (state machine), field_tx (RAW / FIELD frames)
│   ├─ hal/                    LED, buttons (PORT IRQ), PIT timer (IRQ), UART0 (RX IRQ)
│   ├─ protocol/               frame codec, CRC-16, ring buffer, command dispatcher
│   ├─ sensor/                 driver interface, virtual driver, field model, RNG, sampler
│   ├─ packages/               package_t definitions: water (2-D), silo (3-D)
│   ├─ idw/                    idw.h, idw_ref.c (C), idw3d.S (assembly)
│   └─ util/perf.h             DWT cycle counter
├─ packages/                   water.json, silo.json (same parameters, for the host)
├─ host/                       Python host: protocol, link, receiver, render, verify
└─ docs/AI_USAGE.md            GenAI usage log (required by the course)
```

`host/`, `packages/` and `docs/` contain no C files, so the IDE does not build them.

## Build and flash

1. Open the workspace in MCUXpresso IDE, select **SEH500-project**, *Build* (Debug).
2. Connect the FRDM-K64F (OpenSDA USB port) and *Debug* / *Run*.
   On power-up the RGB LED flashes white once.
3. Default package: silo (3-D). Build with `-DAPP_DEFAULT_PKG=1` for water, or switch at
   run time (`SET_PACKAGE`).

No extra SDK drivers are needed: PIT and DWT are programmed at register level, CRC is in software.

## Host

```
pip install -r host/requirements.txt
cd host
python receiver.py ping --count 1000            # link test: RTT statistics
python receiver.py ping --count 1000 --fault 0.1  # CRC detection with corrupted frames
python receiver.py run --pkg silo --rounds 10   # print field summaries
python render.py --pkg silo                      # live slices  (keys: s h c i q)
python render.py --pkg water                     # live heat maps
python verify.py idw --pkg silo                  # firmware vs numpy, C vs asm speed
python verify.py hotspot --pkg silo              # hot-spot localisation accuracy
```

## Board controls

| Input | Action |
|---|---|
| SW2 | next scene (0 = clean, 1 = one hot spot, 2 = two hot spots) |
| SW3 | inject a hot spot at a random position |
| LED green | toggles once per sampling round |
| LED blue | transmitting |
| LED red | error (bad frame received, or no valid node) for 300 ms |

## Protocol

See `source/protocol/frame.h` and the task document, section 4.4/4.5.
Additions to the agreed table: `0x0A SET_IDW_IMPL u8`, `0x0B SET_PACKAGE u16`,
`0x0C SET_SCENE u8`, `0x94 STATS` (9 × u32 counters, sent after every round), and
FIELD_HDR carries 18 extra bytes at the end (impl, n_valid, min, max, argmax, mean).

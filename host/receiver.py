"""
receiver.py - command-line tool for the K64F field monitor.

  python receiver.py ping   [--count 1000] [--fault 0.0]   round-trip latency / CRC test
  python receiver.py info
  python receiver.py run    [--pkg silo|water] [--period 2000] [--impl asm|c]
                            [--seed N] [--rounds 10] [--save log.npz]
  python receiver.py scene N | hotspot x y z amp sigma | clear | noise scale p_drop | stop

Port is auto-detected (OpenSDA); override with --port COM5.

AI notice: drafted with Claude (Anthropic) on 2026-11-25, reviewed by the team.
"""
import argparse
import random
import sys
import time

import numpy as np

import protocol as P
from link import Link

CPU_HZ = 120e6
PKG_IDS = {"water": 1, "silo": 2}


def do_ping(link, count, fault):
    link.fault_rate = 0.0
    rtts, lost, corrupted_sent, undetected = [], 0, 0, 0
    for i in range(count):
        token = random.getrandbits(32)
        frame = P.cmd_ping(token)
        bad = fault > 0 and random.random() < fault
        if bad:                                     # flip one random bit after the sync bytes
            b = bytearray(frame)
            b[random.randrange(2, len(b))] ^= 1 << random.randrange(8)
            frame = bytes(b)
            corrupted_sent += 1
        t0 = time.perf_counter()
        link.send(frame)
        r = link.wait_for(P.PONG, timeout=0.2 if bad else 0.5)
        if r is None:
            lost += (not bad)
            continue
        if bad:
            undetected += 1                         # firmware accepted a corrupted frame
            continue
        if r[1]["token"] != token:
            lost += 1
            continue
        rtts.append((r[0] - t0) * 1e3)
    a = np.array(rtts)
    print(f"PING x{count}: ok {len(a)}  lost {lost}  host CRC errors {link.parser.n_crc_err}")
    if len(a):
        print(f"  RTT ms  min {a.min():.2f}  mean {a.mean():.2f}  p50 {np.percentile(a,50):.2f}"
              f"  p95 {np.percentile(a,95):.2f}  p99 {np.percentile(a,99):.2f}  max {a.max():.2f}")
    if fault > 0:
        print(f"  fault injection: corrupted frames sent {corrupted_sent}, "
              f"accepted by firmware {undetected} -> detection rate "
              f"{100.0 * (1 - undetected / max(corrupted_sent, 1)):.2f} %")
    return a


def do_run(link, a):
    if a.pkg and link.command(P.cmd_set_package(PKG_IDS[a.pkg])) != 0:
        sys.exit("SET_PACKAGE failed")
    link.command(P.cmd_set_impl(1 if a.impl == "asm" else 0))
    link.command(P.cmd_set_period(a.period))
    if a.seed is not None:
        link.command(P.cmd_set_seed(a.seed))
    print("INFO", link.info())
    link.command(P.cmd(P.START))
    log = []
    try:
        while len(log) < a.rounds:
            hdr, arr = link.fields.get(timeout=a.period / 1000 + 5)
            k = np.unravel_index(hdr["argmax"], arr.shape)   # (z, y, x)
            pos = [hdr["origin"][i] + hdr["step"][i] * k[2 - i] for i in range(3)]
            print(f"field {hdr['field_id']:5d} ch{hdr['ch']} {'asm' if hdr['impl'] else 'C  '} "
                  f"nodes {hdr['n_valid']:2d}  min {hdr['min']:7.3f} max {hdr['max']:7.3f} "
                  f"mean {hdr['mean']:7.3f}  argmax at ({pos[0]:.1f}, {pos[1]:.1f}, {pos[2]:.1f})  "
                  f"gen {hdr['gen_cycles']} cyc = {hdr['gen_cycles'] / CPU_HZ * 1e3:.2f} ms")
            log.append((hdr, arr))
    finally:
        link.command(P.cmd(P.STOP))
    if link.stats:
        s = link.stats
        print("STATS", s, f"\n  sample success {100.0 * s['successes'] / max(s['attempts'], 1):.2f} %")
    if a.save:
        np.savez_compressed(a.save, fields=np.array([f for _, f in log], dtype=object),
                            headers=np.array([h for h, _ in log], dtype=object))
        print("saved", a.save)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("cmd")
    ap.add_argument("args", nargs="*", type=float)
    ap.add_argument("--port")
    ap.add_argument("--count", type=int, default=1000)
    ap.add_argument("--fault", type=float, default=0.0)
    ap.add_argument("--pkg", choices=PKG_IDS.keys())
    ap.add_argument("--period", type=int, default=2000)
    ap.add_argument("--impl", choices=["asm", "c"], default="asm")
    ap.add_argument("--seed", type=int)
    ap.add_argument("--rounds", type=int, default=10)
    ap.add_argument("--save")
    a = ap.parse_args()

    link = Link(a.port)
    time.sleep(0.2)
    try:
        if a.cmd == "ping":
            do_ping(link, a.count, a.fault)
        elif a.cmd == "info":
            print(link.info())
        elif a.cmd == "run":
            do_run(link, a)
        elif a.cmd == "scene":
            print("ACK", link.command(P.cmd_set_scene(int(a.args[0]))))
        elif a.cmd == "hotspot":
            print("ACK", link.command(P.cmd_add_hotspot(*a.args[:5])))
        elif a.cmd == "clear":
            print("ACK", link.command(P.cmd(P.CLEAR_HOTSPOTS)))
        elif a.cmd == "noise":
            print("ACK", link.command(P.cmd_set_noise(a.args[0], a.args[1])))
        elif a.cmd == "stop":
            print("ACK", link.command(P.cmd(P.STOP)))
        else:
            sys.exit(f"unknown command {a.cmd}")
    finally:
        link.close()


if __name__ == "__main__":
    main()

"""
protocol.py - frame codec for the K64F field-monitor link (docs section 4.4/4.5).

    | 0xA5 | 0x5A | type u8 | seq u8 | len u16 | payload | crc16 u16 |   (little-endian)

CRC-16/CCITT-FALSE over type..payload. Must match source/protocol/frame.c.

AI notice: drafted with Claude (Anthropic) on 2026-11-25, reviewed by the team.
"""
import struct

SYNC = b"\xA5\x5A"
MAX_PAYLOAD = 256

# host -> K64F
PING, GET_INFO, START, STOP, SET_PERIOD = 0x01, 0x02, 0x03, 0x04, 0x05
ADD_HOTSPOT, CLEAR_HOTSPOTS, SET_SEED, SET_NOISE = 0x06, 0x07, 0x08, 0x09
SET_IDW_IMPL, SET_PACKAGE, SET_SCENE = 0x0A, 0x0B, 0x0C
# K64F -> host
PONG, INFO, ACK, RAW_SAMPLE, FIELD_HDR, FIELD_CHUNK, STATS, ERR = (
    0x81, 0x82, 0x90, 0x91, 0x92, 0x93, 0x94, 0x9F)

NAMES = {v: k for k, v in globals().items() if k.isupper() and isinstance(v, int) and k not in ("MAX_PAYLOAD",)}


def crc16(data: bytes, crc: int = 0xFFFF) -> int:
    for b in data:
        crc ^= b << 8
        for _ in range(8):
            crc = ((crc << 1) ^ 0x1021) & 0xFFFF if crc & 0x8000 else (crc << 1) & 0xFFFF
    return crc


assert crc16(b"123456789") == 0x29B1  # standard check value, same as firmware


def encode(ftype: int, payload: bytes = b"", seq: int = 0) -> bytes:
    if len(payload) > MAX_PAYLOAD:
        raise ValueError("payload too long")
    body = struct.pack("<BBH", ftype, seq & 0xFF, len(payload)) + payload
    return SYNC + body + struct.pack("<H", crc16(body))


class Parser:
    """Byte-stream decoder; mirrors the firmware state machine (resyncs on errors)."""

    def __init__(self):
        self.buf = bytearray()
        self.n_ok = self.n_crc_err = self.n_len_err = 0

    def feed(self, data: bytes):
        """Yield (type, seq, payload) for each valid frame found in data."""
        self.buf += data
        while True:
            i = self.buf.find(SYNC)
            if i < 0:
                del self.buf[:-1]          # keep a possible trailing 0xA5
                return
            del self.buf[:i]
            if len(self.buf) < 6:
                return
            ftype, seq, ln = struct.unpack_from("<BBH", self.buf, 2)
            if ln > MAX_PAYLOAD:
                self.n_len_err += 1
                del self.buf[:2]
                continue
            if len(self.buf) < ln + 8:
                return
            body = bytes(self.buf[2:6 + ln])
            (crc,) = struct.unpack_from("<H", self.buf, 6 + ln)
            if crc != crc16(body):
                self.n_crc_err += 1
                del self.buf[:2]           # skip this sync, search again
                continue
            del self.buf[:ln + 8]
            self.n_ok += 1
            yield ftype, seq, body[4:]


# ---------------------------------------------------------------- payloads
def decode(ftype: int, p: bytes) -> dict:
    """Turn a K64F->host payload into a dict."""
    if ftype == PONG:
        return {"token": struct.unpack("<I", p)[0]}
    if ftype == INFO:
        pid, dim, nx, ny, nz, nn, nch = struct.unpack("<HBHHHBB", p)
        return dict(pkg_id=pid, dim=dim, nx=nx, ny=ny, nz=nz, n_nodes=nn, n_ch=nch)
    if ftype == ACK:
        return {"cmd": p[0], "status": p[1]}
    if ftype == ERR:
        return {"code": p[0]}
    if ftype == RAW_SAMPLE:
        ch, n = p[0], p[1]
        nodes = [struct.unpack_from("<BBf", p, 2 + 6 * i) for i in range(n)]
        return {"ch": ch, "nodes": [{"slot": s, "status": st, "value": v} for s, st, v in nodes]}
    if ftype == FIELD_HDR:
        f = struct.unpack_from("<HBBHHH3f3fBHI", p, 0)
        d = dict(field_id=f[0], ch=f[1], dim=f[2], nx=f[3], ny=f[4], nz=f[5],
                 origin=f[6:9], step=f[9:12], dtype=f[12], n_chunks=f[13], gen_cycles=f[14])
        if len(p) >= 59:
            impl, nv, mn, mx, am, mean = struct.unpack_from("<BBffIf", p, 41)
            d.update(impl=impl, n_valid=nv, min=mn, max=mx, argmax=am, mean=mean)
        return d
    if ftype == FIELD_CHUNK:
        fid, idx = struct.unpack_from("<HH", p)
        return {"field_id": fid, "chunk": idx, "data": p[4:]}
    if ftype == STATS:
        k = ["rounds", "attempts", "successes", "crc_err", "len_err", "uart_overruns",
             "rx_dropped", "sample_overruns", "uptime_ms"]
        return dict(zip(k, struct.unpack("<9I", p)))
    return {"raw": p}


# ---------------------------------------------------------------- commands
def cmd_ping(token): return encode(PING, struct.pack("<I", token))
def cmd_set_period(ms): return encode(SET_PERIOD, struct.pack("<H", ms))
def cmd_add_hotspot(x, y, z, amp, sigma): return encode(ADD_HOTSPOT, struct.pack("<5f", x, y, z, amp, sigma))
def cmd_set_seed(seed): return encode(SET_SEED, struct.pack("<I", seed))
def cmd_set_noise(scale, p_drop): return encode(SET_NOISE, struct.pack("<2f", scale, p_drop))
def cmd_set_impl(impl): return encode(SET_IDW_IMPL, bytes([impl]))
def cmd_set_package(pid): return encode(SET_PACKAGE, struct.pack("<H", pid))
def cmd_set_scene(s): return encode(SET_SCENE, bytes([s]))
def cmd(ftype): return encode(ftype)

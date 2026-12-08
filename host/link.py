"""
link.py - serial link to the K64F: background reader thread, frame queue,
field re-assembly (FIELD_HDR + FIELD_CHUNKs -> numpy array).

AI notice: drafted with Claude (Anthropic) on 2026-11-25, reviewed by the team.
"""
import queue
import threading
import time

import numpy as np
import serial
import serial.tools.list_ports

import protocol as P


def find_port():
    """Pick the OpenSDA / DAPLink virtual COM port if there is one."""
    for p in serial.tools.list_ports.comports():
        text = f"{p.description} {p.manufacturer} {p.hwid}".lower()
        if any(k in text for k in ("mbed", "daplink", "opensda", "cmsis-dap", "0d28")):
            return p.device
    ports = serial.tools.list_ports.comports()
    return ports[0].device if ports else None


class Link:
    def __init__(self, port=None, baud=115200, fault_rate=0.0):
        self.ser = serial.Serial(port or find_port(), baud, timeout=0.05)
        self.parser = P.Parser()
        self.frames = queue.Queue(maxsize=2000)  # (time, type, decoded dict); oldest dropped when full
        self.fault_rate = fault_rate         # probability of flipping a byte we SEND
        self._stop = False
        self._pending = {}                   # field_id -> (hdr, chunks dict)
        self.fields = queue.Queue()          # completed fields: (hdr, ndarray[nz,ny,nx])
        self.raw = {}                        # ch -> latest RAW_SAMPLE
        self.stats = None
        threading.Thread(target=self._reader, daemon=True).start()

    # ------------------------------------------------------------ io
    def send(self, frame: bytes):
        if self.fault_rate > 0:
            b = bytearray(frame)
            for i in range(len(b)):
                if np.random.rand() < self.fault_rate:
                    b[i] ^= 1 << np.random.randint(8)
            frame = bytes(b)
        self.ser.write(frame)

    def close(self):
        self._stop = True
        time.sleep(0.1)
        self.ser.close()

    def _reader(self):
        while not self._stop:
            data = self.ser.read(4096)
            if not data:
                continue
            now = time.perf_counter()
            for ftype, seq, payload in self.parser.feed(data):
                d = P.decode(ftype, payload)
                if ftype == P.FIELD_HDR:
                    self._pending[d["field_id"]] = (d, {})
                elif ftype == P.FIELD_CHUNK:
                    self._add_chunk(d)
                    continue                      # chunks are not queued individually
                elif ftype == P.RAW_SAMPLE:
                    self.raw[d["ch"]] = d
                elif ftype == P.STATS:
                    self.stats = d
                try:
                    self.frames.put_nowait((now, ftype, d))
                except queue.Full:
                    try:
                        self.frames.get_nowait()
                    except queue.Empty:
                        pass
                    self.frames.put_nowait((now, ftype, d))

    def _add_chunk(self, c):
        if c["field_id"] not in self._pending:
            return
        hdr, chunks = self._pending[c["field_id"]]
        chunks[c["chunk"]] = c["data"]
        if len(chunks) == hdr["n_chunks"]:
            del self._pending[c["field_id"]]
            data = b"".join(chunks[i] for i in range(hdr["n_chunks"]))
            arr = np.frombuffer(data, dtype="<f4").reshape(hdr["nz"], hdr["ny"], hdr["nx"])
            hdr["raw"] = {ch: self.raw.get(ch) for ch in self.raw}
            self.fields.put((hdr, arr))

    # ------------------------------------------------------------ helpers
    def wait_for(self, ftype, timeout=1.0, match=None):
        """Wait for a frame of a given type (others are dropped)."""
        end = time.perf_counter() + timeout
        while True:
            left = end - time.perf_counter()
            if left <= 0:
                return None
            try:
                t, ft, d = self.frames.get(timeout=left)
            except queue.Empty:
                return None
            if ft == ftype and (match is None or match(d)):
                return t, d

    def command(self, frame, timeout=1.0):
        """Send a command and wait for its ACK; returns status or None."""
        ftype = frame[2]
        self.send(frame)
        r = self.wait_for(P.ACK, timeout, lambda d: d["cmd"] == ftype)
        return None if r is None else r[1]["status"]

    def info(self):
        self.send(P.cmd(P.GET_INFO))
        r = self.wait_for(P.INFO)
        return r and r[1]

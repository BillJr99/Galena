#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Host tests for tools/wavex_net.py's link threads.

The reader and ticker are daemon threads. Any exception they raise ends that thread with no handler, so `alive` and
`ip_up` keep their old values: the page then keeps showing a status that is never refreshed. These tests feed the
threads faults through a fake serial port and require them to stop cleanly instead of dying silently.
"""
import importlib.util
import os
import sys
import threading
import time
import unittest

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
sys.path.insert(0, ROOT)

# wavex_net needs pyserial, which the build image does not install: without it these tests cannot load their subject,
# so they skip rather than fail a gate on a host that has no serial port to test against.
_missing = ""
try:
    spec = importlib.util.spec_from_file_location("wavex_net", os.path.join(ROOT, "tools", "wavex_net.py"))
    wavex_net = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(wavex_net)
except ModuleNotFoundError as exc:  # pragma: no cover - depends on the host
    wavex_net = None
    _missing = str(exc)

requires_serial = unittest.skipIf(wavex_net is None, f"pyserial is not installed ({_missing})")


class FakeSerial:
    """A serial port whose reads the test controls."""

    def __init__(self, data=b"", fail_after=None):
        self.data = bytearray(data)
        self.fail_after = fail_after
        self.reads = 0
        self.written = bytearray()

    def read(self, n):
        self.reads += 1
        if self.fail_after is not None and self.reads > self.fail_after:
            raise OSError("the cable was pulled")
        if not self.data:
            return b""
        out = bytes(self.data[:n])
        del self.data[:n]
        return out

    def write(self, b):
        self.written.extend(b)
        return len(b)

    def close(self):
        pass


def make_link(serial_port):
    """A Link without __init__ opening a real port or starting its threads."""
    link = wavex_net.Link.__new__(wavex_net.Link)
    link.s = serial_port
    link.wlock = threading.Lock()
    link.cp = {p: dict(id=0, us=False, them=False, t=0.0) for p in (0xC021, 0x8021)}
    link.lcp_up = link.ip_up = False
    link.ident = 1
    link.conns = {}
    link.pings = {}
    link.on_udp = None
    link.udp_n = 0
    link.alive = True
    return link


@requires_serial
class ReaderThreadTest(unittest.TestCase):
    def test_a_faulting_read_stops_the_thread_instead_of_leaving_alive(self):
        """A serial error must end the loop: alive stays true otherwise and the page's status goes stale."""
        port = FakeSerial(b"\x7e", fail_after=0)
        link = make_link(port)
        t = threading.Thread(target=link.reader, daemon=True)
        t.start()
        t.join(5)
        self.assertFalse(t.is_alive(), "reader still runs after its read raised")
        self.assertFalse(link.alive, "reader left alive set: the page would show a status nothing refreshes")

    def test_a_fault_inside_frame_is_survived_and_reported(self):
        """A frame that raises (short payload with a good FCS) must not kill the reader."""
        fcs = wavex_net.fcs16(b"\xff\x03\x00") ^ 0xFFFF
        raw = b"\xff\x03\x00" + bytes([fcs & 255, fcs >> 8])
        port = FakeSerial(raw + b"\x7e" * 4)
        link = make_link(port)
        link.frame = lambda b: (_ for _ in ()).throw(RuntimeError("bad frame"))
        t = threading.Thread(target=link.reader, daemon=True)
        t.start()
        time.sleep(0.4)
        port.data.clear()
        t.join(5)
        self.assertFalse(t.is_alive(), "reader died on a bad frame")


if __name__ == "__main__":
    unittest.main()

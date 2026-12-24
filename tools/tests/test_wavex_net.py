#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Host tests for tools/wavex_net.py.

The reader and ticker are daemon threads. An exception either raises ends that thread with no handler, so `alive`,
`lcp_up` and `ip_up` keep their old values: the page keeps showing a link nothing refreshes. These tests use a fake
serial port (pyserial is stubbed, so they run on any host) and feed the link real PPP frames.
"""
import importlib.util
import os
import struct
import sys
import threading
import time
import types
import unittest

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))

# wavex_net imports pyserial at module scope. Stub it so these tests do not depend on the host having it; the fake
# port below stands in for serial.Serial.
if "serial" not in sys.modules:
    stub = types.ModuleType("serial")

    class Serial:  # never instantiated here: make_link() injects the port
        def __init__(self, *a, **k):
            raise AssertionError("Link.__init__ must not be used by these tests")

    stub.Serial = Serial
    sys.modules["serial"] = stub

spec = importlib.util.spec_from_file_location("wavex_net", os.path.join(ROOT, "tools", "wavex_net.py"))
wavex_net = importlib.util.module_from_spec(spec)
spec.loader.exec_module(wavex_net)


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


def ppframe(proto: int, payload: bytes) -> bytes:
    """Address, control, protocol, payload and FCS, as frame() receives it after the reader un-escapes."""
    body = b"\xff\x03" + struct.pack("!H", proto) + payload
    crc = wavex_net.fcs16(body) ^ 0xFFFF
    return body + bytes([crc & 255, crc >> 8])


def on_wire(proto: int, payload: bytes) -> bytes:
    """ppframe() escaped between flags, the form serial.read() hands to reader()."""
    esc = ppframe(proto, payload)
    out = bytearray(b"\x7e")
    for c in esc:
        if c == 0x7E or c == 0x7D or c < 0x20:
            out += bytes([0x7D, c ^ 0x20])
        else:
            out.append(c)
    out.append(0x7E)
    return bytes(out)


def lcp_exchange() -> bytes:
    """A radio Configure-Request and our Ack of the link's own request, on the wire."""
    return on_wire(0xC021, struct.pack("!BBH", 1, 1, 4)) + on_wire(0xC021, struct.pack("!BBH", 2, 1, 4))


class ReaderThreadTest(unittest.TestCase):
    def test_a_faulting_read_stops_the_link_instead_of_leaving_it_up(self):
        port = FakeSerial(b"\x7e", fail_after=0)
        link = make_link(port)
        t = threading.Thread(target=link.reader, daemon=True)
        t.start()
        t.join(5)
        self.assertFalse(t.is_alive(), "reader still runs after its read raised")
        self.assertFalse(link.alive, "reader left alive set: the page would show a status nothing refreshes")

    def test_a_fault_clears_the_state_that_says_the_link_is_up(self):
        port = FakeSerial(b"\x7e", fail_after=0)
        link = make_link(port)
        link.lcp_up = link.ip_up = True
        t = threading.Thread(target=link.reader, daemon=True)
        t.start()
        t.join(5)
        self.assertFalse(link.ip_up, "a dead reader leaves ip_up true, so /api/status still says the link is up")
        self.assertFalse(link.lcp_up, "a dead reader leaves lcp_up true")

    def test_real_lcp_frames_bring_the_link_up(self):
        """Guards the whole point of reader(): a working frame path must still open LCP. A regression here (a deleted
        frame(), cp_req(), control() or down()) fails this rather than silently breaking the link."""
        link = make_link(FakeSerial())
        sent = []
        link.send = lambda proto, payload: sent.append((proto, payload))
        # 1. the radio's Configure-Request: the link answers it and records the id it used
        first = ppframe(0xC021, struct.pack("!BBH", 1, 1, 4))
        link.frame(first)
        self.assertTrue(link.cp[0xC021]['them'], "control() did not answer the radio's Configure-Request")
        our_id = link.cp[0xC021]['id']
        self.assertGreater(our_id, 0, "the link never sent its own Configure-Request (cp_req() gone?)")
        # 2. our Ack of the link's request: us=True, so both sides have agreed
        link.frame(ppframe(0xC021, struct.pack("!BBH", 2, our_id, 4)))
        self.assertTrue(link.cp[0xC021]['us'], "control() ignored our Ack")
        self.assertTrue(link.lcp_up, "LCP did not come up after a full exchange")


if __name__ == "__main__":
    unittest.main()

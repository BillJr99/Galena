# SPDX-License-Identifier: MIT
"""CHIRP driver for a Galena DM-32 channel-area image (file only).

The radio keeps its channels and zones in the data flash from 0xF80000 to 0xFB0000 (196,608
bytes). This driver opens and saves exactly that image. A save without an edit writes back the
same bytes, and every part of the image the driver does not model (spare bytes, receive talk
group lists, talk group names) is carried through untouched.

Zones are exposed as CHIRP banks. The same area is also readable and writable over the
DM-32's serial programming mode: ``sync_in`` reads it in one block and ``sync_out`` writes it
in the backup form's 4 KB pages, using the sequence in tools/dm32-backup.html.

Image layout (little-endian), see src/chans.h:
  sector 0     "WXC1", zone count u16, then 128 zone entries of 24 bytes
               (name 16, first member u16, member count u16, flags u8, spare 3)
  sectors 1-2  the member list: 4096 u16 record numbers
  sector 3 on   4000 records of 40 bytes; FF FF FF FF at rx Hz marks a free record

Record: name 14, rx Hz u32, tx Hz u32 (0 receive only), rx tone u16, tx tone u16,
flags byte 26 (bit 0 wide, bits 2-3 AM/SSB, bits 4-5 power, bit 6 left out of scans),
byte 27 digital mode (0 FM, 1 DMR, 2 NXDN, 3 P25, ...). When bit 7 of byte 28 is set
and the byte is not the erased 0xFF, bytes 22-25 and 35-39 hold settings for that
digital mode and are copied through untouched.
"""

import logging
import struct
import time

from chirp import chirp_common, directory, errors

LOG = logging.getLogger(__name__)

IMAGE_SIZE = 0x30000
MAGIC = b"WXC1"
ACK = 0x06
# Mode entry, from the companion app's Dm32Session.enterProgram: PSEARCH names the
# radio, PASSSTA reports the password state, SYSINFO, then 0x56 0 0 0 0x0A, then
# 0xFF x4, 0x0C and "PROGRAM", then 0x02, then an ACK exchange.
MODE_SEQUENCE = (("PSEARCH", 8), ("PASSSTA", 3), ("SYSINFO", 1))
MODE_WORD = bytes([0x56, 0, 0, 0, 0x0A])
PROGRAM_SEQUENCE = (b"\xff\xff\xff\xff\x0cPROGRAM", b"\x02", b"\x06")
RADIO_MODEL = "DP570UV"
READ_BLOCK = 0x52
WRITE_BLOCK = 0x57
BLOCK_HEADER = 6
# The app reads in 1,024-byte pages and writes in 4,096-byte pages.
READ_PAGE = 1024
WRITE_PAGE = 4096
CHANNEL_BASE = 0xF80000
ZONE_COUNT = 128
ZONE_ENTRY = 24
ZONE_TABLE = 16
MEMBER_COUNT = 4096
RECORD_COUNT = 4000


def _check_record(number):
    """Refuse a memory number outside the 4,000-record area."""
    try:
        n = int(number)
    except (TypeError, ValueError):
        raise errors.InvalidMemoryLocation(number)
    if n < 0 or n >= RECORD_COUNT:
        raise errors.InvalidMemoryLocation(number)
RECORD_SIZE = 40
RECORDS_BASE = 3 * 4096
FREE_RX = 0xFFFFFFFF

EDITABLE_MODES = ["FM", "NFM", "AM", "DMR"]
SHOWN_MODES = {2: "NXDN", 3: "P25", 4: "NXDN", 6: "DV", 7: "DV", 8: "DV"}

IMMUTABLE_FIELDS = [
    "freq", "duplex", "offset", "mode", "name", "power", "skip",
    "tmode", "rtone", "ctone", "dtcs", "rx_dtcs", "dtcs_polarity", "cross_mode",
]


def _decode_text(raw):
    out = []
    for c in raw:
        if c in (0, 0xFF):
            break
        out.append(chr(c) if 32 <= c < 127 else "?")
    return "".join(out)


def _encode_text(text, length):
    data = "".join(c if 32 <= ord(c) < 127 else "?" for c in text)[:length]
    return data.encode("ascii") + b"\x00" * (length - len(data))


def _packed_dcs(value):
    """The firmware's code: the VALUE of the octal number CHIRP lists.

    src/radio.c:556 keeps ``tone & 0x1FF`` (9 bits, 0 to 0777 octal) and
    src/ui.c:2688 prints it as three octal digits, so CHIRP code 237 is
    ``0o237 = 0x9F`` and the word is ``0x809F``. DCS 754 is ``0x81EC``.
    """
    try:
        return int("%03d" % int(value), 8)
    except ValueError:
        return None


def _tone_value(value):
    """A record tone word as (kind, payload, inverted) or None."""
    if value in (0, 0xFFFF):
        return None
    if value & 0x8000:
        # DCS is 0x8000 | (the value of the octal code); 0x4000 inverts.
        code = int("%03o" % (value & 0x1FF))
        return ("dtcs", code, bool(value & 0x4000))
    return ("tone", value / 10.0, False)


def _ctcss_word(hz):
    if not hz:
        return 0
    return int(round(float(hz) * 10))


def _dcs_word(code, inverted):
    if not code:
        return 0
    # CHIRP's DCS number is the octal number written in decimal; the
    # firmware stores its value (237 -> 0o237 = 0x9F).
    digits = _packed_dcs(int(code))
    if digits is None:
        return 0
    word = 0x8000 | digits
    # polarity is passed either as a bool or as the polarity character.
    if inverted is True or inverted == 1 or inverted == "R":
        word |= 0x4000
    return word


def _tx_hz(mem):
    """The transmit frequency a save would write."""
    if mem.duplex == "off":
        return 0
    if mem.duplex == "split":
        return int(mem.offset)
    if mem.duplex == "+":
        return int(mem.freq + mem.offset)
    if mem.duplex == "-":
        return int(mem.freq - mem.offset)
    return int(mem.freq)


def _in_us_band(hz):
    return 144000000 <= hz <= 148000000 or 420000000 <= hz <= 450000000


POWER_LEVELS = [
    chirp_common.PowerLevel("Low"),
    chirp_common.PowerLevel("Mid"),
    chirp_common.PowerLevel("High"),
]


class GalenaDM32BankModel(chirp_common.BankModel):
    """One CHIRP bank per radio zone."""

    def __init__(self, radio):
        self._radio = radio

    def get_num_mappings(self):
        return len(self._radio._zones)

    def get_mappings(self):
        return [chirp_common.Bank(self, i, z["name"])
                for i, z in enumerate(self._radio._zones)]

    def get_mapping_memories(self, bank):
        return [self._radio.get_memory(r)
                for r in self._radio._zones[bank.get_index()]["members"]]

    def get_memory_mappings(self, memory):
        # CHIRP's consumers expect the mapping objects themselves; the position in a
        # zone comes from get_mapping_index().
        return [bank for bank in self.get_mappings()
                if memory.number in self._radio._zones[bank.get_index()]["members"]]

    def add_memory_to_mapping(self, memory, bank, index=None):
        members = self._radio._zones[bank.get_index()]["members"]
        if memory.number in members:
            return
        total = sum(len(z["members"]) for z in self._radio._zones)
        if total >= MEMBER_COUNT:
            raise errors.RadioError(
                "the channel-area image holds %d zone memberships at most" % MEMBER_COUNT)
        _check_record(memory.number)
        if index is None:
            members.append(memory.number)
        else:
            members.insert(max(0, min(index, len(members))), memory.number)
        self._radio._zones_dirty = True

    def remove_memory_from_mapping(self, memory, bank):
        members = self._radio._zones[bank.get_index()]["members"]
        if memory.number in members:
            members.remove(memory.number)
            self._radio._zones_dirty = True

    def get_mapping_index(self, memory, mapping):
        return self._radio._zones[mapping.get_index()]["members"].index(memory.number)

    def set_mapping_index(self, memory, mapping, index):
        members = self._radio._zones[mapping.get_index()]["members"]
        members.remove(memory.number)
        members.insert(max(0, min(index, len(members))), memory.number)
        self._radio._zones_dirty = True


@directory.register
class GalenaDM32Radio(chirp_common.FileBackedRadio):
    """A Galena DM-32 channel-area image."""

    VENDOR = "Galena"
    MODEL = "DM-32"
    FILE_EXTENSION = "img"

    @classmethod
    def match_model(cls, filedata, filename):
        return len(filedata) == IMAGE_SIZE and filedata[:4] == MAGIC

    def __init__(self, pipe=None):
        chirp_common.Radio.__init__(self, None)
        self._image = None
        self._zones = []
        self._records = {}
        self._dirty = set()
        if isinstance(pipe, (str, bytes)):
            self.load(pipe)
        elif hasattr(pipe, "write"):
            # A serial object: the programming cable, not an image. CHIRP passes
            # the port in, then calls sync_in; the constructor does no I/O on it.
            self.pipe = pipe
        elif hasattr(pipe, "read"):
            self.load(pipe)

    # ---- features -------------------------------------------------------

    def get_features(self):
        rf = chirp_common.RadioFeatures()
        rf.has_bank = True
        rf.has_bank_names = False
        rf.has_name = True
        rf.valid_name_length = 14
        rf.valid_characters = chirp_common.CHARSET_ASCII
        rf.has_mode = True
        rf.valid_modes = EDITABLE_MODES + sorted(set(SHOWN_MODES.values()))
        rf.has_offset = True
        rf.valid_duplexes = ["", "+", "-", "split", "off"]
        rf.has_cross = True
        rf.has_ctone = True
        rf.has_rx_dtcs = True
        rf.valid_tmodes = ["", "Tone", "TSQL", "DTCS", "Cross"]
        rf.valid_cross_modes = [
            "Tone->Tone", "Tone->DTCS", "DTCS->Tone", "DTCS->DTCS",
            "->Tone", "Tone->", "->DTCS", "DTCS->",
        ]
        rf.valid_tones = tuple(chirp_common.TONES)
        rf.valid_dtcs_codes = tuple(chirp_common.ALL_DTCS_CODES)
        rf.has_dtcs_polarity = True
        rf.valid_dtcs_pols = ["NN", "NR", "RN", "RR"]
        rf.valid_power_levels = list(POWER_LEVELS)
        rf.valid_bands = [(144000000, 148000000), (420000000, 450000000)]
        rf.valid_skips = ["", "S"]
        rf.memory_bounds = (0, RECORD_COUNT - 1)
        rf.can_delete = True
        rf.has_settings = False
        rf.has_comment = False
        return rf

    def sync_in(self, limit_s=None):
        """Read the channel area from the radio over the cable."""
        if self.pipe is None:
            raise errors.RadioError("no serial port is set for the Galena DM-32")
        self._enter_programming()
        self._read_area(limit_s)

    def sync_out(self):
        """Write the changed pages of the area back to the radio over the cable."""
        if self.pipe is None:
            raise errors.RadioError("no serial port is set for the Galena DM-32")
        self._enter_programming()
        self._read_area(load=False)
        self._write_area()

    # ---- the cable ------------------------------------------------------

    def _enter_programming(self):
        """The app's hand-off, Dm32Session.enterProgram: drop, ask, pause.

        PSEARCH answers ACK and the 7-byte model, PASSSTA ACK and two zero bytes
        (0x50, a non-zero state word means a programming password), SYSINFO an
        ACK, then the mode word (its 11-byte answer is ignored), then
        FF FF FF FF 0C PROGRAM, then 02 (answered by eight 0xFF), then 06.
        """
        time.sleep(0.4)
        self._drop()
        time.sleep(0.2)
        search = self._command("PSEARCH", 8)
        if search[:1] != bytes([ACK]):
            raise errors.RadioError("no radio answered PSEARCH")
        model = search[1:8].decode("latin1")
        if model != RADIO_MODEL:
            raise errors.RadioError(
                "the radio is a %s, not a %s" % (model or "unknown", RADIO_MODEL))
        time.sleep(0.05)
        self._drop()
        passsta = self._command("PASSSTA", 3)
        if passsta != b"P\x00\x00":
            raise errors.RadioError(
                "unexpected PASSSTA reply %r (expected P 00 00)" % passsta)
        time.sleep(0.05)
        self._drop()
        if self._command("SYSINFO", 1)[:1] != bytes([ACK]):
            raise errors.RadioError("no system info answer")
        time.sleep(0.05)
        self._drop()
        self._write_raw(MODE_WORD)
        self._read_block(11)
        time.sleep(0.05)
        self._drop()
        self._write_raw(PROGRAM_SEQUENCE[0])
        self._read_ack()
        time.sleep(0.05)
        self._drop()
        self._write_raw(PROGRAM_SEQUENCE[1])
        self._read_block(8)
        time.sleep(0.05)
        self._write_raw(PROGRAM_SEQUENCE[2])
        self._read_ack()

    def _read_area(self, limit_s=None, load=True):
        """Read the area page by page, twice per page, with progress.

        Each 1,024-byte page is read twice and compared, up to three tries; a
        page that still differs stops the read with its address.
        """
        started = time.time()
        data = bytearray()
        total = IMAGE_SIZE // READ_PAGE
        for page, off in enumerate(range(0, IMAGE_SIZE, READ_PAGE)):
            if limit_s is not None and time.time() - started > limit_s:
                raise errors.RadioError("the read ran out of time")
            block = self._read_page(off)
            data += block
            self._report(page + 1, total, "read")
        if len(data) != IMAGE_SIZE:
            raise errors.RadioError(
                "the radio answered %d bytes, expected the %d-byte area"
                % (len(data), IMAGE_SIZE))
        if data[:4] != MAGIC:
            raise errors.RadioError("not a Galena DM-32 channel area")
        # The area on the radio, for the write to compare against. sync_in loads
        # it into the driver; sync_out keeps the caller's image.
        self._cable_area = bytes(data)
        if load:
            self.load(bytes(data))

    def _read_page(self, off):
        """One page, read twice and compared, up to three tries.

        A read that gets nothing is retried like the page's readBlock: the
        command is written again, up to three times, before the page is given up.
        """
        address = CHANNEL_BASE + off
        for try_no in range(1, 4):
            first = self._read_once(address, try_no)
            second = self._read_once(address, try_no)
            if first == second:
                return first
            self._report(try_no, 3, "retry at %06X" % address)
        raise errors.RadioError(
            "the page at %06X read differently twice" % address)

    def _read_once(self, address, try_no):
        """One read, retried three times if the radio answers nothing."""
        for attempt in range(1, 4):
            try:
                return self._transfer(READ_BLOCK, address, READ_PAGE)
            except errors.RadioError:
                if attempt == 3:
                    raise
                self._drop()
        raise errors.RadioError("the page at %06X got no answer" % address)

    def _write_area(self):
        """Write only the pages that differ, and read each one back.

        The radio is checked first: the model, the WXC1 magic and the same layout
        as the image. A page that does not read back stops the write with its
        address.
        """
        self._write_image()
        data = bytes(self._image)
        if len(data) != IMAGE_SIZE or data[:4] != MAGIC:
            raise errors.RadioError(
                "refusing to write: the image is not a %d-byte Galena DM-32 "
                "channel area" % IMAGE_SIZE)
        area = getattr(self, "_cable_area", None)
        if area is None or area[:4] != MAGIC:
            raise errors.RadioError(
                "refusing to write: the area just read was not a Galena DM-32 "
                "channel area")
        if len(area) != len(data):
            raise errors.RadioError(
                "refusing to write: the area read is %d bytes, the image is %d"
                % (len(area), len(data)))
        pages = len(data) // WRITE_PAGE
        for page, off in enumerate(range(0, len(data), WRITE_PAGE)):
            sector = data[off:off + WRITE_PAGE]
            current = bytes(area[off:off + WRITE_PAGE])
            if sector == current:
                continue
            address = CHANNEL_BASE + off
            try:
                self._transfer(WRITE_BLOCK, address, WRITE_PAGE, sector)
                read_back = self._read_back(address)
            except (errors.RadioError, OSError) as exc:
                raise errors.RadioError("page %d at %06X: %s" % (page, address, exc))
            if read_back != sector:
                raise errors.RadioError(
                    "page %d at %06X did not read back the same" % (page, address))
            self._report(page + 1, pages, "written")

    def _read_back(self, address):
        """Read a written 4 KB page back in the protocol's 1,024-byte reads."""
        out = bytearray()
        for off in range(0, WRITE_PAGE, READ_PAGE):
            out += self._transfer(READ_BLOCK, address + off, READ_PAGE)
        return bytes(out)

    def _transfer(self, command, address, length, payload=b""):
        """One block command, in the backup form's binary frame.

        The command byte, three little-endian address bytes and two little-endian
        length bytes; a write carries the page after them. A read's reply echoes W
        with the request's address and length, and both must match.
        """
        what = "write" if payload else "read"
        if address < CHANNEL_BASE or address + length > CHANNEL_BASE + IMAGE_SIZE:
            raise errors.RadioError(
                "refusing to %s %d bytes at %06X: outside the channel area"
                % (what, length, address))
        frame = bytes([command,
                       address & 0xFF, (address >> 8) & 0xFF, (address >> 16) & 0xFF,
                       length & 0xFF, (length >> 8) & 0xFF])
        try:
            self._write_raw(frame + payload)
            if payload:
                self._read_ack()
                return None
            head = self._read_block(BLOCK_HEADER)
            if head[:1] != bytes([WRITE_BLOCK]):
                raise errors.RadioError("the radio answered %r to a read" % head)
            replied_addr = head[1] | (head[2] << 8) | (head[3] << 16)
            replied_len = head[4] | (head[5] << 8)
            if replied_addr != address or replied_len != length:
                raise errors.RadioError(
                    "the radio answered for %06X/%d, asked for %06X/%d"
                    % (replied_addr, replied_len, address, length))
            return self._read_block(length)
        except OSError as exc:
            raise errors.RadioError(
                "the cable failed on the %s at %06X (%d bytes): %s"
                % (what, address, length, exc))

    def _read_block(self, length):
        out = bytearray()
        while len(out) < length:
            chunk = self.pipe.read(length - len(out))
            if not chunk:
                raise errors.RadioError(
                    "the cable stopped answering after %d of %d bytes"
                    % (len(out), length))
            out += chunk
        return bytes(out)

    def _drop(self):
        """Discard anything the radio has already said, as the app's link.drop()."""
        if hasattr(self.pipe, "drop"):
            self.pipe.drop()
            return
        # A plain serial object has no drop(): read what is already buffered.
        try:
            self.pipe.read(4096)
        except (OSError, ValueError):
            pass

    def _report(self, done, total, what):
        if self.status_fn is not None:
            status = chirp_common.Status()
            status.cur = done
            status.max = total
            status.msg = what
            self.status_fn(status)

    def _command(self, text, expect):
        """Send a text command and read its answer, dropping CR like the page."""
        self._write_raw(text.encode("latin1"))
        return self._read_block(expect).replace(b"\r", b"")

    def _write_raw(self, data):
        written = self.pipe.write(data)
        if written is None or written != len(data):
            raise OSError("the port accepted %r of %d bytes"
                          % (written, len(data)))

    def _read_ack(self):
        if self.pipe.read(1)[:1] != bytes([ACK]):
            raise errors.RadioError("the radio did not acknowledge the command")

    # ---- image in and out ----------------------------------------------

    def load(self, source):
        data = source if isinstance(source, bytes) else self._read(source)
        if len(data) != IMAGE_SIZE:
            raise errors.RadioError(
                "channel image is %d bytes, expected %d" % (len(data), IMAGE_SIZE))
        if data[:4] != MAGIC:
            raise errors.RadioError("not a Galena DM-32 channel image")
        self._image = bytearray(data)
        self._records = {}
        self._dirty = set()
        self._zones_dirty = False
        self._parse()

    def save(self, target):
        self._write_image()
        self._write(target, bytes(self._image))

    def _read(self, source):
        if hasattr(source, "read"):
            return source.read()
        with open(source, "rb") as f:
            return f.read()

    def _write(self, target, data):
        if hasattr(target, "write"):
            view = memoryview(data)
            while view:
                written = target.write(view)
                if not written:
                    raise OSError("the target accepted 0 of %d bytes" % len(view))
                view = view[written:]
            return
        with open(target, "wb") as f:
            f.write(data)

    def _parse(self):
        img = self._image
        count = min(struct.unpack_from("<H", img, 4)[0], ZONE_COUNT)
        zones = []
        for z in range(count):
            raw = bytes(img[ZONE_TABLE + ZONE_ENTRY * z:ZONE_TABLE + ZONE_ENTRY * (z + 1)])
            first, n, flags = struct.unpack_from("<HHB", raw, 16)
            if first >= MEMBER_COUNT or first + n > MEMBER_COUNT:
                n = 0
            members = []
            for i in range(n):
                rec = struct.unpack_from("<H", img, 4096 + 2 * (first + i))[0]
                if rec < RECORD_COUNT:
                    members.append(rec)
            zones.append({"name": _decode_text(raw[:16]), "raw": bytearray(raw),
                          "flags": flags, "members": members})
        self._zones = zones

    def _record_raw(self, rec):
        off = RECORDS_BASE + RECORD_SIZE * rec
        return bytes(self._image[off:off + RECORD_SIZE])

    def _record_in_use(self, raw):
        return struct.unpack_from("<I", raw, 14)[0] != FREE_RX

    @staticmethod
    def _is_wavex17(raw):
        """Bit 7 of byte 28 marks WaveX 1.7 settings; an erased 0xFF byte is not one."""
        return raw[28] != 0xFF and bool(raw[28] & 0x80)

    def _pending(self, rec):
        """A record staged by set_memory but not yet written to the image."""
        return rec in self._records and not self._record_in_use(self._record_raw(rec))

    def _decode(self, rec):
        cached = self._records.get(rec)
        if cached is not None:
            return cached
        raw = self._record_raw(rec)
        tone_rx = struct.unpack_from("<H", raw, 22)[0]
        tone_tx = struct.unpack_from("<H", raw, 24)[0]
        d = {
            "raw": bytearray(raw),
            "name": _decode_text(raw[:14]),
            "freq": struct.unpack_from("<I", raw, 14)[0],
            "tx": struct.unpack_from("<I", raw, 18)[0],
            "tone_rx": 0 if tone_rx == 0xFFFF else tone_rx,
            "tone_tx": 0 if tone_tx == 0xFFFF else tone_tx,
            "wide": raw[26] & 1,
            "am": (raw[26] >> 2) & 3,
            "power": (raw[26] >> 4) & 3,
            "skip": (raw[26] >> 6) & 1,
            "digital": raw[27] if raw[27] <= 8 else 0,
        }
        self._records[rec] = d
        return d

    def _editable(self, raw):
        # 1.7 records and other digital modes are read-only; SSB has no CHIRP mode here.
        if self._is_wavex17(raw):
            return False
        if raw[27] > 1:
            return False
        if raw[27] == 0 and ((raw[26] >> 2) & 3) == 2:
            return False
        return True

    def _write_image(self):
        img = self._image
        if self._zones_dirty:
            flat = [rec for zone in self._zones for rec in zone["members"]]
            if len(flat) > MEMBER_COUNT:
                raise errors.RadioError(
                    "the channel-area image holds %d zone memberships at most" % MEMBER_COUNT)
            for z, zone in enumerate(self._zones):
                entry = bytearray(zone["raw"])
                entry[0:16] = _encode_text(zone["name"], 16)
                first = sum(len(other["members"]) for other in self._zones[:z])
                struct.pack_into("<HH", entry, 16, first, len(zone["members"]))
                entry[20] = zone["flags"]
                img[ZONE_TABLE + ZONE_ENTRY * z:ZONE_TABLE + ZONE_ENTRY * (z + 1)] = entry
            struct.pack_into("<H", img, 4, len(self._zones))
            for i in range(MEMBER_COUNT):
                value = flat[i] if i < len(flat) else 0xFFFF
                struct.pack_into("<H", img, 4096 + 2 * i, value)
            self._zones_dirty = False

        for rec in sorted(self._dirty):
            d = self._records.get(rec)
            if d is None:
                continue
            raw = bytearray(d["raw"])
            raw[0:14] = _encode_text(d["name"], 14)
            struct.pack_into("<I", raw, 14, d["freq"])
            struct.pack_into("<I", raw, 18, d["tx"])
            # src/chans.h: byte 22 is the receive tone, byte 24 the transmit tone.
            struct.pack_into("<H", raw, 22, d["tone_rx"])
            struct.pack_into("<H", raw, 24, d["tone_tx"])
            # Keep the two bits this driver does not model: bit 7 (our P25
            # caller-name switch; WaveX 1.7 settings are byte 28) and bit 1
            # (the channel group).
            flags = raw[26] & 0x82
            flags |= d["wide"] & 1
            flags |= (d["am"] & 3) << 2
            flags |= (d["power"] & 3) << 4
            flags |= (d["skip"] & 1) << 6
            raw[26] = flags
            raw[27] = d["digital"]
            img[RECORDS_BASE + RECORD_SIZE * rec:RECORDS_BASE + RECORD_SIZE * (rec + 1)] = raw
        self._dirty = set()

    # ---- memories --------------------------------------------------------

    def get_memory(self, number):
        try:
            number = int(number)
        except (TypeError, ValueError):
            raise errors.InvalidMemoryLocation(number)
        if number < 0 or number >= RECORD_COUNT:
            raise errors.InvalidMemoryLocation(number)
        raw = self._record_raw(number)
        mem = chirp_common.Memory(number)
        if not self._record_in_use(raw) and not self._pending(number):
            mem.empty = True
            return mem
        d = self._decode(number)
        mem.name = d["name"]
        mem.freq = d["freq"]

        if d["tx"] == 0:
            mem.duplex = "off"
            mem.offset = 0
        elif d["tx"] == d["freq"]:
            mem.duplex = ""
            mem.offset = 0
        else:
            mem.duplex = "+" if d["tx"] > d["freq"] else "-"
            mem.offset = abs(d["tx"] - d["freq"])

        mem.mode, mem.immutable = self._mode_and_lock(number, d)
        if mem.immutable:
            # A read-only record shows what the file says; CHIRP's own
            # immutability rules would reject setting power and tones.
            return mem
        mem.power = self._power_label(d["power"])
        mem.skip = "S" if d["skip"] else ""
        # A WaveX 1.7 record keeps its digital settings in bytes 22-25; they
        # are not analog tones and the screen leaves them alone.
        if not self._is_wavex17(raw):
            _apply_tones(mem, _tone_value(d["tone_rx"]),
                         _tone_value(d["tone_tx"]))
        return mem

    def _mode_and_lock(self, rec, d):
        # A staged record's own bytes, not the erased image slot behind it.
        raw = d["raw"]
        if self._is_wavex17(raw):
            shown = SHOWN_MODES.get(d["digital"], "DV")
            return shown, list(IMMUTABLE_FIELDS)
        if d["digital"] == 1:
            return "DMR", []
        if d["digital"] > 1:
            return SHOWN_MODES.get(d["digital"], "DV"), list(IMMUTABLE_FIELDS)
        am = d["am"]
        if am == 1:
            return "AM", []
        if am == 2:
            return "USB", list(IMMUTABLE_FIELDS)
        if not self._editable(raw):
            return "FM", list(IMMUTABLE_FIELDS)
        return ("FM" if d["wide"] else "NFM"), []

    def _power_label(self, level):
        if not level or not 1 <= level <= len(POWER_LEVELS):
            return None
        return POWER_LEVELS[level - 1]

    def _power_index(self, level):
        if level is None:
            return 0
        for i, known in enumerate(POWER_LEVELS):
            if str(level) == str(known):
                return i + 1
        return 0

    def validate_memory(self, mem):
        problems = []
        try:
            number = int(getattr(mem, "number", 0))
        except (TypeError, ValueError):
            number = -1
        raw = self._record_raw(number) if 0 <= number < RECORD_COUNT else None
        exists = raw is not None and self._record_in_use(raw)
        if exists and not self._editable(raw):
            problems.append(chirp_common.ValidationError(
                "channel %d cannot be edited (digital mode settings)" % number))
        else:
            if len(mem.name) > 14:
                problems.append(chirp_common.ValidationError("name is longer than 14 characters"))
            if mem.mode not in EDITABLE_MODES:
                problems.append(chirp_common.ValidationError(
                    "mode %s is not one of %s" % (mem.mode, ", ".join(EDITABLE_MODES))))
            if mem.duplex != "off" and not _in_us_band(_tx_hz(mem)):
                problems.append(chirp_common.ValidationError(
                    "transmit %.6f MHz is outside the US amateur bands" %
                    (_tx_hz(mem) / 1e6)))
        return problems

    def set_memory(self, mem):
        number = int(mem.number)
        _check_record(number)
        raw = self._record_raw(number)
        exists = self._record_in_use(raw) or self._pending(number)
        guard = self._records[number]["raw"] if self._pending(number) else raw
        if exists and not self._editable(guard):
            raise errors.InvalidValueError(
                "channel %d cannot be edited (digital mode settings)" % number)
        # A deletion is handled before field validation: it writes none of the
        # fields being validated, so an out-of-band transmit cannot block it.
        if mem.empty:
            if exists:
                self._remove_from_zones(number)
                self._free_record(number)
            return

        problems = [p for p in self.validate_memory(mem)
                    if isinstance(p, chirp_common.ValidationError)]
        if problems:
            raise errors.InvalidValueError(str(problems[0]))

        if exists:
            rec = number
            d = self._decode(number)
        else:
            # `exists` is false, so this record is free by construction. Start from
            # zeroed defaults, not erased flash: an all-FF record carries the WaveX
            # marker and would come back read-only.
            rec = number
            mem.number = rec
            d = {"raw": bytearray(RECORD_SIZE), "name": "", "freq": 0, "tx": 0,
                 "tone_rx": 0, "tone_tx": 0, "wide": 0, "am": 0, "power": 0, "skip": 0,
                 "digital": 0}
            self._records[rec] = d

        d["name"] = mem.name
        d["freq"] = int(mem.freq)
        d["tx"] = _tx_hz(mem)
        d["tone_rx"], d["tone_tx"] = _tone_words_from_memory(mem)
        # Keep the bandwidth bit of an AM/DMR record that stays in its mode;
        # apply a default only for a new record or a mode change.
        prev_mode = None
        if exists:
            try:
                prev_mode, _ = self._mode_and_lock(number, d)
            except Exception:
                prev_mode = None
        if prev_mode != mem.mode:
            d["wide"] = 1 if mem.mode == "FM" else 0
        elif "wide" not in d:
            d["wide"] = 1 if mem.mode == "FM" else 0
        d["am"] = 1 if mem.mode == "AM" else 0
        d["digital"] = 1 if mem.mode == "DMR" else 0
        d["power"] = self._power_index(mem.power)
        d["skip"] = 1 if mem.skip == "S" else 0
        self._dirty.add(rec)

    def erase_memory(self, number):
        rec = int(number)
        _check_record(rec)
        if self._pending(rec):
            del self._records[rec]
            self._remove_from_zones(rec)
            self._dirty.add(rec)
            return
        raw = self._record_raw(rec)
        if self._record_in_use(raw):
            if not self._editable(raw):
                raise errors.InvalidValueError(
                    "channel %d cannot be edited (digital mode settings)" % rec)
            self._remove_from_zones(rec)
            self._free_record(rec)

    def _remove_from_zones(self, rec):
        for zone in self._zones:
            zone["members"] = [r for r in zone["members"] if r != rec]
        # The zone table and member list live outside the record area; without this
        # flag _write_image leaves the freed record listed on disk.
        self._zones_dirty = True

    def _free_record(self, rec):
        self._image[RECORDS_BASE + RECORD_SIZE * rec:RECORDS_BASE + RECORD_SIZE * (rec + 1)] = \
            b"\xFF" * RECORD_SIZE
        self._records.pop(rec, None)
        self._dirty.add(rec)

    def get_mapping_models(self):
        return [GalenaDM32BankModel(self)]


def _tone_spec(t):
    """A decoded record tone word (`_tone_value`'s tuple) as CHIRP's spec."""
    if t is None:
        return (None, None, None)
    kind, payload, inverted = t
    if kind == "dtcs":
        return ("DTCS", payload & 0x3FFF, "R" if inverted else "N")
    return ("Tone", payload, None)


def _spec_word(spec):
    mode, value, polarity = spec
    if not mode:
        return 0
    if mode == "Tone":
        return _ctcss_word(value)
    return _dcs_word(int(value), polarity == "R")


def _apply_tones(mem, rx, tx):
    """Set a Memory's tone fields with CHIRP's split-tone convention.

    `rtone` is the transmit CTCSS, `ctone` the receive CTCSS, `dtcs` the
    transmit DCS and `rx_dtcs` the receive DCS; `split_tone_decode` encodes
    that into the mode fields.
    """
    chirp_common.split_tone_decode(mem, _tone_spec(tx), _tone_spec(rx))


def _tone_words_from_memory(mem):
    """The record's rx/tx tone words from a Memory, through CHIRP's encoder."""
    tx, rx = chirp_common.split_tone_encode(mem)
    return _spec_word(rx), _spec_word(tx)

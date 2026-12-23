"""Generate one original 7.68-second arpeggio as four single-pattern modules."""
from math import sin, tau
from pathlib import Path
from struct import pack, pack_into
import sys

# C E G C, one note per 16 rows. At 125 BPM and six ticks per row,
# the pitch changes every 1.92 s. Loop one cycle of an 8-bit sine wave.
TITLE = b"gushchizm test"
WAVE = [round(96 * sin(tau * i / 32)) for i in range(32)]
PCM = pack("32b", *WAVE)


def mod():
    header = bytearray(1084)
    pack_into(">20s22sHBBHH", header, 0, TITLE, b"Sine", 16, 0, 64, 0, 16)
    header[950] = 1  # one order, pattern zero
    header[1080:] = b"M.K."
    pattern = bytearray(64 * 4 * 4)
    for row, period in zip(range(0, 64, 16), (428, 339, 285, 214)):
        # ProTracker pans channels 1 and 2 hard left and right.
        for channel in (0, 1):
            pack_into(">HBB", pattern, row * 16 + 4 * channel, period, 0x10, 0)
    return header + pattern + PCM


def xm():
    header = bytearray(336)
    pack_into("<17s20sB20sHI8H", header, 0, b"Extended Module: ", TITLE, 0x1A,
              b"gushchizm", 0x0104, 276, 1, 0, 2, 1, 1, 1, 6, 125)
    # Two channels. 0x83 writes note and instrument, 0x80 skips a channel.
    events = b"".join(bytes([0x83, note, 1]) + b"\x80" * 31 for note in (49, 53, 56, 61))
    pattern = pack("<IBHH", 9, 0, 64, len(events)) + events
    instrument = pack("<I22sBHI", 263, b"Sine", 0, 1, 40).ljust(263, b"\0")
    sample = pack("<III6B22s", 32, 0, 32, 64, 0, 1, 128, 0, 0, b"Sine")
    delta = pack("32b", WAVE[0], *(b - a for a, b in zip(WAVE, WAVE[1:])))
    return header + pattern + instrument + sample + delta


def s3m():
    # S3M pointers are in 16-byte paragraphs. Place the instrument at
    # paragraph 7, pattern at 12 and unsigned PCM at 17.
    data = bytearray(17 * 16)
    pack_into("<28sBB2x6H4s4B", data, 0, TITLE, 0x1A, 16, 2, 1, 1, 0,
              0x1320, 2, b"SCRM", 64, 6, 125, 64)
    data[65:96] = b"\xff" * 31  # only channel 0 enabled
    pack_into("<BBHH", data, 96, 0, 255, 7, 12)
    pack_into("<B13xHIIIB2xBI12x28s4s", data, 7 * 16, 1, 17, 32, 0, 32,
              64, 1, 8363, b"Sine", b"SCRS")
    events = b"".join(bytes([0x20, note, 1]) + bytes(16) for note in (0x40, 0x44, 0x47, 0x50))
    pack_into("<H", data, 12 * 16, len(events) + 2)
    data[194:194 + len(events)] = events
    return data + bytes(x + 128 for x in WAVE)


def it():
    # IT sample mode. The channel mask 0x03 supplies a note and sample.
    header = bytearray(192)
    pack_into("<4s26sBB8H6B", header, 0, b"IMPM", TITLE, 4, 16, 2, 0, 1, 1,
              0x0214, 0x0214, 9, 0, 128, 64, 6, 125, 128, 0)
    header[64:128] = bytes([32]) + bytes([160]) * 63
    header[128:] = bytes([64]) * 64
    events = b"".join(bytes([0x81, 3, note, 1]) + bytes(16) for note in (60, 64, 67, 72))
    pattern = pack("<HH4x", len(events), 64) + events
    sample_at = len(header) + 10  # two orders and two 32-bit file offsets
    pattern_at = sample_at + 80
    header += pack("<BBII", 0, 255, sample_at, pattern_at)
    sample = pack("<4s13xBBB26sBB7I4x", b"IMPS", 64, 0x11, 64, b"Sine", 1, 32,
                  32, 0, 32, 8363, 0, 0, pattern_at + len(pattern))
    return header + sample + pattern + PCM


if __name__ == "__main__":
    folder = Path(sys.argv[1])
    folder.mkdir(parents=True, exist_ok=True)
    for generate in (mod, xm, s3m, it):
        (folder / f"tone.{generate.__name__}").write_bytes(generate())

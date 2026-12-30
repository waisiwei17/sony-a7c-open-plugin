"""Synthetic ILCE-7C metadata adapted from Shooting Tools sim/exif.py."""
import struct


def exif(width, height, *, point=None, zone=None, reference=None, orient=1,
         model="ILCE-7C", order="<"):
    def pack(fmt, *values):
        return struct.pack(order + fmt, *values)

    def text(value):
        return (2, value.encode("utf-8") + b"\0")

    def short(*values):
        return 3, pack("H" * len(values), *values)

    def long(value):
        return 4, pack("I", value)

    def directory(fields, start):
        data = bytearray()
        header = bytearray(pack("H", len(fields)))
        base = start + 2 + 12 * len(fields) + 4
        for key, (kind, raw) in sorted(fields.items()):
            size = {2: 1, 3: 2, 4: 4, 7: 1}[kind]
            header += pack("HHI", key, kind, len(raw) // size)
            if len(raw) <= 4:
                header += raw.ljust(4, b"\0")
            else:
                header += pack("I", base + len(data))
                data += raw
                if len(data) % 2:
                    data.append(0)
        return bytes(header + bytes(4) + data)

    main = {0x10F: text("SONY"), 0x110: text(model), 0x112: short(orient), 0x8769: long(0)}
    ext = {0xA002: long(width), 0xA003: long(height)}
    maker = {}
    if point is not None:
        maker[0x2027] = short(*(reference or (width, height)), *point)
    if zone is not None:
        maker[0x2037] = short(*zone, 0x101)
    ext_start = 8 + len(directory(main, 8))
    main[0x8769] = long(ext_start)
    if maker:
        # The MakerNote may not be the last field in IFD Exif. Its offset is
        # resolved from a fixed-size placeholder and the final directory has
        # identical field lengths.
        prefix = b"SONY DSC \0\0\0"
        ext[0x927C] = (7, prefix + directory(maker, 12))
        trial = directory(ext, ext_start)
        offset = ext_start + trial.index(prefix)
        ext[0x927C] = (7, prefix + directory(maker, offset + 12))
    return (b"Exif\0\0" + (b"II" if order == "<" else b"MM") + pack("HI", 42, 8)
            + directory(main, 8) + directory(ext, ext_start))


def jpeg_prefix(payload):
    """Minimal complete APP1 stream for tests which do not require a decoder."""
    return b"\xff\xd8\xff\xe1" + struct.pack(">H", len(payload) + 2) + payload + b"\xff\xd9"

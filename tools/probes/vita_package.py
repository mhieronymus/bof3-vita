"""Verify the VitaSDK VPK against the staged SELF and the linked Vita ELF."""

import hashlib
import struct
import sys
import zipfile
import zlib
from pathlib import Path


def check(ok, what):
    if not ok:
        raise SystemExit(f"Vita package check failed: {what}")


def verify(build):
    with zipfile.ZipFile(build / "bof3x.vpk") as vpk:
        live = "sce_sys/livearea/contents/"
        art = {"sce_sys/icon0.png": (128, 128), "sce_sys/pic0.png": (960, 544),
               live + "bg.png": (840, 500), live + "startup.png": (280, 158)}
        expected = {*art, live + "template.xml", "eboot.bin", "sce_sys/param.sfo"}
        check(sorted(vpk.namelist()) == sorted(expected), "unexpected VPK contents")
        for name in expected - {"eboot.bin", "sce_sys/param.sfo"}:
            data = vpk.read(name)
            check(data == (Path(__file__).resolve().parents[2] / "vita" / name).read_bytes(), name)
            if name in art:
                check(data[:8] == b"\x89PNG\r\n\x1a\n" and data[25] == 3 and
                      struct.unpack_from(">II", data, 16) == art[name], name + " dimensions/palette")
        # Reading the entries also checks their CRCs.
        sfo = vpk.read("sce_sys/param.sfo")
        boot = vpk.read("eboot.bin")
    check(boot == (build / "eboot.bin").read_bytes(), "stale eboot.bin")
    magic, _, names, values, n = struct.unpack_from("<4s4I", sfo)
    check(magic == b"\0PSF", "SFO magic")
    fields = {}
    for i in range(n):
        key, _, length, _, value = struct.unpack_from("<HHIII", sfo, 20 + i * 16)
        name = sfo[names + key:].split(b"\0", 1)[0].decode("ascii")
        fields[name] = sfo[values + value:values + value + length].rstrip(b"\0")
    check(fields["TITLE_ID"] == b"BOF3XVITA" and fields["CATEGORY"] == b"gd", "application identity")
    check(fields["TITLE"] == b"Breath of Fire III" and fields["APP_VER"] == fields["VERSION"] == b"00.90", "title/version")

    check(boot[:4] == b"SCE\0" and struct.unpack_from("<Q", boot, 32)[0] == len(boot), "SELF header")
    elf, phdrs, _, segments = struct.unpack_from("<4Q", boot, 64)
    velf = (build / "bof3x.velf").read_bytes()
    check(boot[elf:elf + 7] == b"\x7fELF\x01\x01\x01", "ELF32 little-endian")
    check(struct.unpack_from("<HH", boot, elf + 16) == (0xFE04, 40), "Vita ARM executable")
    stride, count = struct.unpack_from("<HH", boot, elf + 42)
    check(stride == 32 and count == 3, "program headers")
    # vita-make-fself fills sce_module_info_raw.module_nid before compression.
    # For ET_SCE_RELEXEC e_entry gives the segment index and module info offset.
    entry, = struct.unpack_from("<I", velf, 24)
    check(entry == struct.unpack_from("<I", boot, elf + 24)[0], "module info address")
    nid = hashlib.sha256(hashlib.sha256(velf).digest()).digest()[:4][::-1]
    for i, expected in enumerate((1, 1, 0x60000000)):
        kind, src, _, _, size = struct.unpack_from("<5I", boot, phdrs + i * stride)
        off, packed, compression, encryption = struct.unpack_from("<4Q", boot, segments + i * 32)
        check(kind == expected and encryption == 2 and compression == 2, f"segment {i} type")
        data = zlib.decompress(boot[off:off + packed])
        original = bytearray(velf[src:src + size])
        if i == entry >> 30:
            at = (entry & 0x3FFFFFFF) + 52
            original[at:at + 4] = nid
        check(len(data) == size and data == original, f"segment {i} contents")
    print(f"BOF3XVITA: verified SFO, eboot.bin ({len(boot)} bytes), code, data and relocations")


if __name__ == "__main__":
    verify(Path(sys.argv[1]))

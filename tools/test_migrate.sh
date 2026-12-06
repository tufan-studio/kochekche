#!/bin/sh
# Settings migration check: a v0.6 / v0.7 settings record (KCK2, 60 bytes) must load in this version with its values.
# Saves settings in the simulator, dumps the flash, rewrites the settings object as a KCK2 record, powers on with it.
# Usage: tools/test_migrate.sh   (after ./build.sh --host)
set -e
cd "$(dirname "$0")/.."
OUT=app/build/t/migrate
mkdir -p "$OUT"
H=app/build/host/kochekche_host
"$H" tests/migrate/save.txt "$OUT" | grep -a "FAIL" && exit 1
python3 - "$OUT/img.bin" "$OUT/k2.bin" <<'PY'
import struct, sys, zlib
img = bytearray(open(sys.argv[1], "rb").read())
s = 0xFC000                                   # OBJ_SETTINGS, copy A (app.h APP_STORE_MAP)
assert struct.unpack_from("<I", img, s)[0] == 0x30583058
ln = struct.unpack_from("<I", img, s + 12)[0]
pay = bytes(img[s + 256:s + 256 + ln])
assert struct.unpack_from("<I", pay)[0] == 0x4B434B33 and ln == 64
k2 = struct.pack("<I", 0x4B434B32) + pay[4:57] + b"\0\0\0"
img[s + 256:s + 0x1000] = b"\xff" * (0x1000 - 256)
img[s + 256:s + 256 + 60] = k2
struct.pack_into("<I", img, s + 12, 60)
struct.pack_into("<I", img, s + 16, zlib.crc32(k2) & 0xFFFFFFFF)
struct.pack_into("<I", img, s + 28, zlib.crc32(bytes(img[s:s + 28])) & 0xFFFFFFFF)
open(sys.argv[2], "wb").write(img)
PY
if FM1B_FLASH="$OUT/k2.bin" "$H" tests/migrate/boot_k2.txt "$OUT" | grep -a "FAIL"; then exit 1; fi
echo "migrate: ok"

#!/usr/bin/env python3
import struct
import sys
import zlib
from pathlib import Path

TRAILER_MAGIC = b"SEGAHPY2"


def entry(name: str, data: bytes) -> bytes:
    comp = zlib.compressobj(9, zlib.DEFLATED, -15)
    packed = comp.compress(data) + comp.flush()
    name_b = name.encode("utf-8")
    return (struct.pack("<H", len(name_b)) + name_b +
            struct.pack("<QQ", len(data), len(packed)) + packed)


def main() -> int:
    if len(sys.argv) != 4:
        print("usage: pack_payload.py <release_dir> <db.sqlite> <out_payload.bin>",
              file=sys.stderr)
        return 2
    release_dir, db_path, out_path = (Path(a) for a in sys.argv[1:])

    payload = b""
    total_raw = total_comp = 0
    for path in (release_dir / "segah.exe", Path(db_path)):
        if not path.is_file():
            print(f"missing payload file: {path}", file=sys.stderr)
            return 1
        data = path.read_bytes()
        part = entry(path.name, data)
        total_raw += len(data)
        total_comp += len(part) - 10 - len(path.name.encode())
        payload += part
        print(f"  {path.name}: {len(data):,} -> {len(part):,} bytes")

    Path(out_path).write_bytes(payload)
    print(f"payload: {total_raw:,} raw -> {total_comp:,} compressed "
          f"({100.0 * total_comp / total_raw:.1f}%) -> {out_path}")
    return 0


if __name__ == "__main__":
    sys.exit(main())

"""Build the portable release archive with correct Unicode entry names."""

from __future__ import annotations

import hashlib
import zipfile
from pathlib import Path


ROOT = Path(__file__).resolve().parent.parent
DIST = ROOT / "dist"


def sha256_bytes(data: bytes) -> str:
    return hashlib.sha256(data).hexdigest()


def main() -> None:
    executable = DIST / "LiteWall.exe"
    manual = DIST / "使用说明.txt"
    demo = ROOT / "samples" / "qingmu_aurora_demo.mp4"
    archive = DIST / "LiteWall-v1.0.0-win64.zip"
    entries = [
        (executable, "LiteWall.exe"),
        (manual, "使用说明.txt"),
        (demo, "samples/qingmu_aurora_demo.mp4"),
    ]
    with zipfile.ZipFile(archive, "w", compression=zipfile.ZIP_DEFLATED, compresslevel=9) as zf:
        for source, name in entries:
            zf.write(source, name)
    with zipfile.ZipFile(archive) as zf:
        names = zf.namelist()
        for info in zf.infolist():
            print(f"{info.filename}\t{info.file_size}\t{sha256_bytes(zf.read(info.filename))[:16]}")
        assert "使用说明.txt" in names and "LiteWall.exe" in names
        assert sha256_bytes(zf.read("LiteWall.exe")) == sha256_bytes(executable.read_bytes())
    (DIST / "SHA256SUMS.txt").write_text(
        f"{sha256_bytes(executable.read_bytes())}  LiteWall.exe\n"
        f"{sha256_bytes(archive.read_bytes())}  LiteWall-v1.0.0-win64.zip\n",
        encoding="ascii",
    )
    print(f"archive: {archive.stat().st_size} bytes")


if __name__ == "__main__":
    main()

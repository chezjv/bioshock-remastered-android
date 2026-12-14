#!/usr/bin/env python3
"""Pre-release IP, binary, and privacy audit for the public BioShock Remastered Android repository.

Fails with exit code 1 if any game binary/asset file, compiled artifact, private
host path, internal infrastructure name, private LAN IP, key material, or stale
template reference is found in the tracked tree.
"""
import re
import sys
from pathlib import Path

REPO = Path(__file__).resolve().parent.parent

FORBIDDEN_EXTS = {
    ".exe", ".dll", ".so", ".apk", ".idsig", ".o", ".a",
    ".upk", ".tfc", ".umap", ".xcmap", ".pck", ".bik", ".forge",
    ".bin", ".dat", ".dds", ".wav", ".dxvk-cache", ".log",
    ".keystore", ".jks", ".pem", ".key", ".pk8",
    ".jpg", ".jpeg", ".png", ".webp", ".bmp",
}

FORBIDDEN_PATTERNS = [
    (re.compile(r"/mnt/cache|/mnt/user|/srv/plum|/home/node"), "internal mount path"),
    (re.compile(r"plum-hub|geekom|android-app-creator|wind-waker-android|se64-odin|com\.plum\.se64|bbb64198", re.I), "internal infrastructure name"),
    (re.compile(r"192\.168\.\d+\.\d+|10\.10\.10\."), "private LAN IP"),
    (re.compile(r"-----BEGIN (RSA |EC |OPENSSH )?PRIVATE KEY-----"), "private key material"),
    (re.compile(r"TrackmaniaTurbo|ManiaPlanet|libtmturbo|ch\.plum\.fc3recomp|libfc3recomp|ch\.plum\.dishonoredrecomp|libdishonoredrecomp|Dishonored\.exe|ch\.plum\.bioshockinfiniterecomp|libbioshockinfiniterecomp|BioShockInfinite\.exe", re.I), "stale template reference"),
]

SKIP_DIRS = {".git", "ref", "gen", "work", "out", "third_party", ".venv", "__pycache__", ".gradle", "jniLibs", "target"}

SELF_REL = Path("tools/audit_clean_tree.py")

ALLOWED_IMAGE_PATTERNS = (
    re.compile(r"^docs/images/[a-z0-9-]+\.(jpg|png)$"),
    re.compile(r"^android/app/src/main/res/drawable-nodpi/plum_productions_logo\.png$"),
    re.compile(r"^android/app/src/main/res/mipmap-[a-z0-9-]+/ic_launcher\.png$"),
)

SKIP_FILES = {
    "AGENTS.md",
    "port/target-inventory.json",
}


def main() -> int:
    errors = []
    file_count = 0
    for p in sorted(REPO.rglob("*")):
        if not p.is_file():
            continue
        rel = p.relative_to(REPO)
        if any(part in SKIP_DIRS for part in rel.parts):
            continue
        if len(rel.parts) >= 2 and rel.parts[0] == "android" and ("build" in rel.parts[1:3]):
            continue
        file_count += 1
        s = rel.as_posix()
        if s in SKIP_FILES:
            continue
        if any(pat.match(s) for pat in ALLOWED_IMAGE_PATTERNS):
            continue
        if p.suffix.lower() in FORBIDDEN_EXTS:
            errors.append(f"FORBIDDEN_EXT: {rel}")
            continue
        if rel == SELF_REL or s.endswith(".jar") or s.endswith(".xz"):
            continue
        try:
            text = p.read_text(encoding="utf-8", errors="ignore")
        except Exception:
            continue
        for pat, desc in FORBIDDEN_PATTERNS:
            m = pat.search(text)
            if m:
                errors.append(f"FORBIDDEN_TEXT ({desc}): {rel}: {m.group(0)!r}")

    if errors:
        print(f"AUDIT FAIL ({len(errors)} finding(s) across {file_count} files):")
        for e in errors[:50]:
            print("  -", e)
        return 1
    print(f"AUDIT PASS (0 findings across {file_count} files)")
    return 0


if __name__ == "__main__":
    sys.exit(main())

"""Preserve and verify compact acceptance evidence before explicit generated cleanup."""
import argparse
import hashlib
import json
from pathlib import Path
import zipfile


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--output", type=Path, required=True)
    args = parser.parse_args()
    output = args.output.resolve()
    root = Path("F:/repositories/DIVE-validation").resolve()
    if output == root or not output.is_relative_to(root) or not (output / "inputs.json").is_file():
        raise SystemExit("Expected an owned acceptance run")
    archive = output / "compact-evidence.zip"
    if archive.exists():
        raise SystemExit("Evidence archive already exists; use a new run rather than overwrite preserved evidence")
    selected = []
    for item in output.rglob("*"):
        if not item.is_file() or item.is_symlink():
            continue
        relative = item.relative_to(output)
        parts = relative.parts
        generated = any(p in {"Binaries", "Intermediate", "Saved", "__pycache__"} or p.startswith("Package-") for p in parts)
        if generated or parts[0] == "KDP-Cooked" or (item.suffix == ".zip" and not item.name.startswith(("kdp-source-", "kdp-cook-"))):
            continue
        if parts[0] in {"Host", "Excluded"}:
            if item.suffix not in {".h", ".cpp", ".cs", ".ini", ".json", ".uproject", ".uplugin", ".uasset"}:
                continue
        elif parts[0] in {"LegacyBackup", "LegacyBackupUE58", "InputBackupUE59", "InputBackupUE58"} and item.suffix == ".uasset":
            pass  # Owner assets require exact backup bytes until manual acceptance.
        elif item.suffix not in {".json", ".png", ".log", ".txt", ".zip"}:
            continue
        selected.append(item)
    index = {}
    with zipfile.ZipFile(archive, "w", zipfile.ZIP_DEFLATED, compresslevel=6) as target:
        for item in selected:
            data = item.read_bytes()
            name = item.relative_to(output).as_posix()
            index[name] = {"bytes": len(data), "sha256": hashlib.sha256(data).hexdigest()}
            target.writestr(name, data)
        target.writestr("archive-index.json", json.dumps(index, indent=2))
    compact_bytes = sum(p.stat().st_size for p in root.glob("*/compact-evidence.zip") if p.is_file())
    if compact_bytes > 1024**3:
        raise SystemExit("Combined compact evidence exceeds 1 GiB")
    with zipfile.ZipFile(archive) as source:
        if source.testzip() is not None:
            raise SystemExit("Archive CRC verification failed")
        for name, expected in index.items():
            data = source.read(name)
            if len(data) != expected["bytes"] or hashlib.sha256(data).hexdigest() != expected["sha256"]:
                raise SystemExit("Archive content verification failed: " + name)
    receipt = {"archive": str(archive), "sha256": hashlib.sha256(archive.read_bytes()).hexdigest(),
               "bytes": archive.stat().st_size, "verified_files": len(index), "retention_days": 14}
    (output / "compact-evidence.receipt.json").write_text(json.dumps(receipt, indent=2))
    print(json.dumps(receipt))


if __name__ == "__main__":
    main()

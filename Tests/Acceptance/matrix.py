"""Sequential final DIVE optional-backend build/runtime matrix on frozen inputs."""
import argparse
import hashlib
import json
from pathlib import Path
import subprocess
import sys
from acceptance import PLUGIN, inputs, write_json


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--output", type=Path, required=True)
    parser.add_argument("--resume", action="store_true")
    parser.add_argument("--engine", type=Path, default=Path("F:/Unreal Engine/UE_5.8"))
    args = parser.parse_args()
    output = args.output.resolve()
    allowed = Path("F:/repositories/DIVE-validation").resolve()
    if output == allowed or not output.is_relative_to(allowed) or not (output / "inputs.json").is_file():
        raise SystemExit("Expected an owned acceptance run")
    runner = Path(__file__).with_name("acceptance.py")
    frozen = {name: inputs(PLUGIN / name) for name in ("Source", "Config", "Content")}
    source_receipt = output / "final-source-inputs.json"
    if args.resume and (not source_receipt.exists() or json.loads(source_receipt.read_text(encoding="utf-8")) != frozen):
        raise SystemExit("Cannot resume matrix with changed source inputs")
    write_json(source_receipt, frozen)
    def call(*arguments):
        if frozen != {name: inputs(PLUGIN / name) for name in frozen}:
            raise SystemExit("Canonical DIVE inputs changed during final matrix")
        subprocess.run([sys.executable, str(runner), *arguments, "--engine", str(args.engine), "--output", str(output)], check=True)
    progress = output / "final-matrix-progress.json"
    completed = json.loads(progress.read_text(encoding="utf-8"))["completed"] if args.resume and progress.exists() else []
    write_json(progress, {"completed": completed, "complete": False})
    for variant in ("on", "off", "absent"):
        builds_complete = all({"variant": variant, "configuration": config} in completed for config in ("Development", "Shipping"))
        if not builds_complete:
            call("configure", "--variant", variant)
            call("build")
            call("test", "--prefix", "DIVE.+DIVEAcceptance.+DIVEBaseline.UI.")
            report = json.loads((output / "last-test.json").read_text(encoding="utf-8"))
            write_json(output / ("final-editor-" + variant + ".json"), report)
            for configuration in ("Development", "Shipping"):
                if {"variant": variant, "configuration": configuration} in completed:
                    continue
                call("build", "--game", "--configuration", configuration)
                if variant != "absent":
                    call("package", "--configuration", configuration)
                    call("smoke", "--configuration", configuration)
                    binaries = output / ("Package-" + configuration) / "Windows/DIVEAcceptanceHost/Binaries/Win64"
                    hashes = {p.name: hashlib.sha256(p.read_bytes()).hexdigest() for p in binaries.glob("*.exe")}
                    smoke = json.loads((output / ("smoke-" + configuration + ".json")).read_text(encoding="utf-8"))
                    write_json(output / ("final-package-" + variant + "-" + configuration + ".json"),
                               {"executables": hashes, "smoke": smoke})
                completed.append({"variant": variant, "configuration": configuration})
                write_json(output / "final-matrix-progress.json", {"completed": completed, "complete": False})
        if variant != "on":
            call("configure", "--variant", variant)
            call("build")
            candidates = list(Path("F:/Visual Studio/2026/VC/Tools/MSVC").glob("*/bin/Hostx64/x64/dumpbin.exe"))
            if not candidates:
                raise SystemExit("dumpbin.exe not found in installed Visual Studio MSVC tools")
            dump = max(candidates, key=lambda p: tuple(int(n) for n in p.parents[3].name.split(".")))
            records = {}
            for binary in (output / "Host/Plugins" / PLUGIN.name / "Binaries/Win64").glob("UnrealEditor-DIVE*.dll"):
                raw = subprocess.check_output([str(dump), "/imports", str(binary)], text=True)
                imports = [line.strip() for line in raw.splitlines() if line.strip().lower().endswith(".dll")]
                if any("gripcore" in item.lower() or "gripruntime" in item.lower() for item in imports):
                    raise SystemExit("Unexpected GRIP DLL import in " + str(binary))
                records[binary.name] = {"sha256": hashlib.sha256(binary.read_bytes()).hexdigest(), "imports": imports}
            if not records: raise SystemExit("No DIVE modules found for import check")
            write_json(output / ("final-imports-" + variant + ".json"), records)
    call("configure", "--variant", "on")
    call("build")
    for x, y, dpi in ((1920, 1080, 1.5), (3840, 2160, 2)):
        call("test", "--prefix", "DIVE.UI.+DIVEAcceptance.UI.", "--resx", str(x), "--resy", str(y), "--dpi", str(dpi))
        write_json(output / ("final-ui-" + str(x) + ".json"), json.loads((output / "last-test.json").read_text(encoding="utf-8")))
    call("editor-test", "--prefix", "DIVE.Authoring.SharedPipeline+DIVE.Authoring.PIEStartup")
    write_json(output / "final-editor-pie.json", json.loads((output / "last-test.json").read_text(encoding="utf-8")))
    write_json(output / "final-matrix-progress.json", {"completed": completed, "complete": True})


if __name__ == "__main__":
    main()

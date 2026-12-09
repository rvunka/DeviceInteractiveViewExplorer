"""Rebuildable DIVE acceptance host. Outputs never live in the plugin or KDP/Saved."""
import argparse
import hashlib
import json
from pathlib import Path
import shutil
import subprocess
import time

PLUGIN = Path(__file__).resolve().parents[2]
TEMPLATES = Path(__file__).resolve().parent / "Host"
GIB = 1024 ** 3


def write_json(path, value):
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(json.dumps(value, ensure_ascii=False, indent=2), encoding="utf-8")


def inputs(root):
    result = {}
    for path in sorted(root.rglob("*")):
        if path.is_file() and not any(x in {"Binaries", "Intermediate", "Saved", ".git", "__pycache__"}
                                      for x in path.relative_to(root).parts):
            result[path.relative_to(root).as_posix()] = hashlib.sha256(path.read_bytes()).hexdigest()
    return result


def check_budget(output):
    size = sum(p.stat().st_size for p in Path("F:/repositories/DIVE-validation").rglob("*") if p.is_file()) if output.exists() else 0
    if size > 20 * GIB:
        raise RuntimeError(f"Output budget exceeded: {size / GIB:.2f} GiB > 20 GiB. Review before continuing.")
    return size


def copy_changed(source, target):
    target = Path(target)
    if not target.exists() or Path(source).read_bytes() != target.read_bytes():
        shutil.copy2(source, target)
    return str(target)


def copy_plugin(source, target):
    target.mkdir(parents=True, exist_ok=True)
    for name in ("Source", "Config", "Content", "Resources"):
        if (source / name).exists():
            shutil.copytree(source / name, target / name, dirs_exist_ok=True,
                            ignore=shutil.ignore_patterns("__pycache__", "*.pyc"), copy_function=copy_changed)
    for descriptor in source.glob("*.uplugin"):
        copy_changed(descriptor, target / descriptor.name)


def prepare(output, variant):
    host = output / "Host"
    if host.exists():
        raise RuntimeError("Host already exists. Use a separate --output or explicit clean after preserving receipts.")
    shutil.copytree(TEMPLATES, host)
    project = json.loads((host / "DIVEAcceptanceHost.uproject").read_text(encoding="utf-8"))
    project["Plugins"].append({"Name": "GraspRigidbodyInertialPhysics", "Enabled": variant == "on"})
    write_json(host / "DIVEAcceptanceHost.uproject", project)
    copy_plugin(PLUGIN, host / "Plugins" / PLUGIN.name)
    copy_plugin(PLUGIN.parent / "SharedPluginUtils", host / "Plugins" / "SharedPluginUtils")
    if variant != "absent":
        copy_plugin(PLUGIN.parent / "GraspRigidbodyInertialPhysics",
                    host / "Plugins" / "GraspRigidbodyInertialPhysics")
    write_json(output / "inputs.json", {"variant": variant, "host_inputs": inputs(host),
                                       "retention_days": 14, "budget_bytes": 20 * GIB})


def run(output, label, command, additional_inputs=None):
    check_budget(output)
    output.mkdir(parents=True, exist_ok=True)
    start = time.time()
    stamp = time.strftime("%Y%m%d-%H%M%S", time.gmtime())
    log_path = output / f"{label}-{stamp}.log"
    input_path = output / f"inputs-{label}-{stamp}.json"
    manifest = json.loads((output / "inputs.json").read_text(encoding="utf-8"))
    manifest["host_inputs"] = inputs(output / "Host")
    if additional_inputs:
        manifest.update(additional_inputs)
    write_json(input_path, manifest)
    input_hash = hashlib.sha256(input_path.read_bytes()).hexdigest()
    with log_path.open("wb") as log:
        proc = subprocess.Popen(command, stdout=log, stderr=subprocess.STDOUT)
        while proc.poll() is None:
            time.sleep(2)
            try:
                check_budget(output)
            except RuntimeError:
                subprocess.run(["taskkill", "/PID", str(proc.pid), "/T", "/F"], capture_output=True)
                raise
    receipt = {"command": command, "exit_code": proc.returncode, "seconds": time.time() - start,
               "log": str(log_path), "inputs": str(input_path), "inputs_sha256": input_hash, "output_bytes": check_budget(output)}
    write_json(output / f"{label}.receipt.json", receipt)
    write_json(output / f"{label}-{stamp}.receipt.json", receipt)
    if proc.returncode:
        raise SystemExit(f"{label} failed ({proc.returncode}); inspect {log_path}")
    print(f"{label}: exit 0", flush=True)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("operation", choices=["prepare", "sync", "sync-fixture", "configure", "build", "test", "package", "smoke", "editor-smoke", "clean"])
    parser.add_argument("--engine", type=Path, default=Path("F:/Unreal Engine/UE_5.8"))
    parser.add_argument("--output", type=Path, required=True)
    parser.add_argument("--variant", choices=["on", "off", "absent"])
    parser.add_argument("--configuration", choices=["Development", "Shipping"], default="Development")
    parser.add_argument("--game", action="store_true")
    parser.add_argument("--prefix", default="DIVE.")
    parser.add_argument("--resx", type=int, default=1280)
    parser.add_argument("--resy", type=int, default=720)
    parser.add_argument("--dpi", type=float, default=1.0)
    args = parser.parse_args()
    output = args.output.resolve()
    allowed = Path("F:/repositories/DIVE-validation").resolve()
    if not output.is_relative_to(allowed) or output == allowed:
        raise SystemExit("--output must be a child of F:/repositories/DIVE-validation")
    project = output / "Host" / "DIVEAcceptanceHost.uproject"
    recorded = json.loads((output / "inputs.json").read_text(encoding="utf-8")) if (output / "inputs.json").exists() else {}
    args.variant = args.variant or recorded.get("variant", "on")
    if args.operation not in {"prepare", "configure", "clean"} and args.variant != recorded.get("variant"):
        raise SystemExit("Variant differs from configured host. Run configure first.")
    if args.operation == "prepare":
        prepare(output, args.variant)
    elif args.operation in ("sync", "sync-fixture"):
        if not (output / "inputs.json").is_file():
            raise SystemExit("Missing acceptance ownership receipt")
        if args.operation == "sync":
            copy_plugin(PLUGIN, output / "Host/Plugins" / PLUGIN.name)
        shutil.copytree(TEMPLATES / "Source", output / "Host/Source", dirs_exist_ok=True, copy_function=copy_changed)
        shutil.copytree(TEMPLATES / "Config", output / "Host/Config", dirs_exist_ok=True, copy_function=copy_changed)
        current_project = json.loads(project.read_text(encoding="utf-8"))
        template_project = json.loads((TEMPLATES / "DIVEAcceptanceHost.uproject").read_text(encoding="utf-8"))
        current_project["Modules"] = template_project["Modules"]
        current_project["DisableEnginePluginsByDefault"] = True
        for plugin in template_project["Plugins"]:
            if not any(p["Name"] == plugin["Name"] for p in current_project["Plugins"]): current_project["Plugins"].append(plugin)
        write_json(project, current_project)
        selected_headers = output / "Host/Plugins" / PLUGIN.name / "Source/DIVERuntime/Public"
        consumer = output / "Host/Source/DIVEAcceptanceHost/PublicConsumer.cpp"
        consumer.write_text("// Public consumer for this selected source snapshot.\n" + "\n".join('#include "' + p.relative_to(selected_headers).as_posix() + '"' for p in sorted(selected_headers.rglob("*.h"))) + '\n#include "DIVEGRIPPhysicalDriveProvider.h"\n', encoding="utf-8")
        write_json(output / "inputs.json", {"variant": args.variant, "host_inputs": inputs(output / "Host"),
                   "retention_days": 14, "budget_bytes": 20 * GIB})
    elif args.operation == "configure":
        if not (output / "inputs.json").is_file():
            raise SystemExit("Missing acceptance ownership receipt")
        active = output / "Host/Plugins/GraspRigidbodyInertialPhysics"
        excluded = output / "Excluded/GraspRigidbodyInertialPhysics"
        source, target = (active, excluded) if args.variant == "absent" else (excluded, active)
        if source.exists():
            if not source.resolve().is_relative_to(output) or not target.resolve().is_relative_to(output):
                raise SystemExit("Unsafe source-copy movement")
            target.parent.mkdir(parents=True, exist_ok=True)
            if target.exists():
                raise SystemExit("Both active and excluded copies exist")
            shutil.move(str(source), str(target))
        descriptor = json.loads(project.read_text(encoding="utf-8"))
        for plugin in descriptor["Plugins"]:
            if plugin["Name"] == "GraspRigidbodyInertialPhysics": plugin["Enabled"] = args.variant == "on"
        write_json(project, descriptor)
        write_json(output / "inputs.json", {"variant": args.variant, "host_inputs": inputs(output / "Host"),
                   "retention_days": 14, "budget_bytes": 20 * GIB})
    elif args.operation == "build":
        target = "DIVEAcceptanceHost" if args.game else "DIVEAcceptanceHostEditor"
        run(output, f"build-{args.variant}-{target}-{args.configuration}", [str(args.engine / "Engine/Binaries/ThirdParty/DotNet/10.0/win-x64/dotnet.exe"),
            str(args.engine / "Engine/Binaries/DotNET/UnrealBuildTool/UnrealBuildTool.dll"), target,
            "Win64", args.configuration, f"-Project={project}", "-NoHotReloadFromIDE", "-NoUBTMakefiles", "-NoUBA", "-WaitMutex"])
    elif args.operation == "test":
        report_path = output / "Reports" / (time.strftime("%Y%m%d-%H%M%S", time.gmtime()) + "-" + args.prefix.replace(".", "-"))
        run(output, "automation", [str(args.engine / "Engine/Binaries/Win64/UnrealEditor-Cmd.exe"), str(project),
            "/Engine/Maps/Entry", "-game", "-RenderOffscreen", f"-ResX={args.resx}", f"-ResY={args.resy}", "-ForceRes", "-windowed",
            "-unattended", "-nosplash", "-nop4", "-nosound", "-DIVEAcceptanceGenerate", f"-ExecCmds=Automation RunTests {args.prefix}",
            "-TestExit=Automation Test Queue Empty", f"-ReportExportPath={report_path}",
            f"-abslog={output / 'editor.log'}", f"-DIVEBenchmarkOutput={output / 'workload.json'}", f"-DIVEAcceptanceScreenshot={report_path / 'ui.png'}", f"-DIVEAcceptanceScale={args.dpi}"])
        if not (report_path / "index.json").exists():
            raise SystemExit("Automation did not produce a report (including zero matched tests)")
        report = json.loads((report_path / "index.json").read_text(encoding="utf-8-sig"))
        write_json(output / "last-test.json", {"report": str(report_path / "index.json"), "tests": len(report.get("tests", []))})
        if report.get("failed", 0) or report.get("notRun", 0) or not report.get("tests"):
            raise SystemExit("Automation report contains failures/notRun or no tests")
    elif args.operation == "package":
        run(output, f"package-{args.variant}-{args.configuration}", ["cmd", "/c", str(args.engine / "Engine/Build/BatchFiles/RunUAT.bat"),
            "BuildCookRun", f"-project={project}", "-noP4", "-platform=Win64", f"-clientconfig={args.configuration}",
            "-build", "-ubtargs=-WaitMutex", "-cook", "-map=/Engine/Maps/Entry", "-stage", "-pak", "-iostore", "-archive",
            f"-archivedirectory={output / ('Package-' + args.configuration)}", "-unattended", "-utf8output"])
    elif args.operation == "editor-smoke":
        smoke_path = output / "smoke-Editor.json"
        smoke_path.unlink(missing_ok=True)
        run(output, "smoke-Editor", [str(args.engine / "Engine/Binaries/Win64/UnrealEditor-Cmd.exe"), str(project),
            "/Engine/Maps/Entry", "-game", "-RenderOffscreen", "-unattended", "-nosound", "-nop4", "-DIVEAcceptanceSmoke",
            f"-DIVEAcceptanceOutput={output / 'smoke-Editor.json'}"])
        if not json.loads((output / "smoke-Editor.json").read_text(encoding="utf-8")).get("passed"):
            raise SystemExit("Editor smoke did not pass")
        shutil.copy2(smoke_path, output / ("smoke-Editor-" + time.strftime("%Y%m%d-%H%M%S", time.gmtime()) + ".json"))
    elif args.operation == "smoke":
        smoke_path = output / ("smoke-" + args.configuration + ".json")
        smoke_path.unlink(missing_ok=True)
        package = output / ("Package-" + args.configuration) / "Windows"
        executables = list((package / "DIVEAcceptanceHost/Binaries/Win64").glob("DIVEAcceptanceHost*.exe"))
        if len(executables) != 1:
            raise SystemExit("Exactly one packaged executable required")
        run(output, f"smoke-{args.configuration}", [str(executables[0]), "/Engine/Maps/Entry", "-RenderOffscreen",
            "-unattended", "-nosound", "-DIVEAcceptanceSmoke", f"-DIVEAcceptanceOutput={output / ('smoke-' + args.configuration + '.json')}"])
        report = json.loads((output / ("smoke-" + args.configuration + ".json")).read_text(encoding="utf-8"))
        if not report.get("passed"):
            raise SystemExit("Packaged smoke did not pass")
        shutil.copy2(smoke_path, output / ("smoke-" + args.configuration + "-" + time.strftime("%Y%m%d-%H%M%S", time.gmtime()) + ".json"))
    else:
        # Only generated directories inside this explicitly bounded acceptance run.
        if not (output / "inputs.json").is_file():
            raise SystemExit("Missing acceptance ownership receipt")
        evidence_path = output / "compact-evidence.receipt.json"
        if not evidence_path.is_file():
            raise SystemExit("Preserve and verify compact evidence before cleanup")
        evidence = json.loads(evidence_path.read_text(encoding="utf-8"))
        archive = output / "compact-evidence.zip"
        if not archive.is_file() or hashlib.sha256(archive.read_bytes()).hexdigest() != evidence.get("sha256"):
            raise SystemExit("Compact evidence archive differs from verified receipt")
        targets = [output / name for name in ("Host", "Package-Development", "Package-Shipping", "KDP-Cooked")]
        for path in targets:
            resolved = path.resolve()
            if (not resolved.is_relative_to(output) or resolved == output or path.is_symlink()
                    or (path.exists() and not path.is_dir())):
                raise SystemExit("Unsafe generated cleanup target")
        for path in targets:
            if path.exists():
                shutil.rmtree(path)


if __name__ == "__main__":
    main()

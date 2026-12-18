"""Rebuildable DIVE acceptance host. Outputs never live in the plugin or KDP/Saved."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import shutil
import subprocess
import time

PLUGIN = Path(__file__).resolve().parents[2]
TEMPLATES = Path(__file__).resolve().parent / "Host"
GIB = 1024 ** 3
VALIDATION_ROOT = Path("F:/repositories/DIVE-validation").resolve()


def write_json(path, value):
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(json.dumps(value, ensure_ascii=False, indent=2), encoding="utf-8")


def inputs(root):
    result = {}
    excluded = {"Binaries", "Intermediate", "Saved", "DerivedDataCache", ".git", "__pycache__"}
    for current, directories, files in os.walk(root):
        relative = Path(current).relative_to(root)
        directories[:] = sorted(name for name in directories if name not in excluded
                                and not (name == "FileOpenOrder" and "Build" in relative.parts))
        for name in sorted(files):
            path = Path(current) / name
            result[path.relative_to(root).as_posix()] = hashlib.sha256(path.read_bytes()).hexdigest()
    return result


def check_budget(output):
    size = 0
    for path in VALIDATION_ROOT.rglob("*"):
        try:
            if path.is_file():
                size += path.stat().st_size
        except FileNotFoundError:
            # Cook/stage may replace a file between enumeration and stat.
            continue
    if size > 20 * GIB:
        raise RuntimeError(f"Output budget exceeded: {size / GIB:.2f} GiB > 20 GiB. Review before continuing.")
    return size


def copy_changed(source, target):
    target = Path(target)
    if not target.exists() or Path(source).read_bytes() != target.read_bytes():
        shutil.copy2(source, target)
    return str(target)


def mirror_directory(source, target):
    """Mirror only disposable source-copy directories; leave build products elsewhere intact."""
    source, target = Path(source).resolve(), Path(target).resolve()
    if (not target.is_relative_to(VALIDATION_ROOT) or target == VALIDATION_ROOT
            or source == target or target.is_relative_to(source) or source.is_relative_to(target)):
        raise RuntimeError("Unsafe source-copy target")
    expected = {p.relative_to(source) for p in source.rglob("*") if p.is_file()
                and "__pycache__" not in p.relative_to(source).parts and p.suffix != ".pyc"}
    stale = [p for p in target.rglob("*") if p.is_file() and p.relative_to(target) not in expected]
    for path in stale:
        if not path.resolve().is_relative_to(target):
            raise RuntimeError("Unsafe stale source-copy path")
    for path in stale:
        path.unlink()
    if source.exists():
        shutil.copytree(source, target, dirs_exist_ok=True,
                        ignore=shutil.ignore_patterns("__pycache__", "*.pyc"), copy_function=copy_changed)


def copy_plugin(source, target):
    target = Path(target)
    if not target.resolve().is_relative_to(VALIDATION_ROOT) or target.resolve() == VALIDATION_ROOT:
        raise RuntimeError("Unsafe plugin-copy target")
    target.mkdir(parents=True, exist_ok=True)
    for name in ("Source", "Config", "Content", "Resources"):
        mirror_directory(source / name, target / name)
    for descriptor in source.glob("*.uplugin"):
        copy_changed(descriptor, target / descriptor.name)


def write_public_consumer(host):
    selected = host / "Plugins" / PLUGIN.name / "Source"
    headers = []
    for module in ("DIVECore", "DIVERuntime", "DIVEGRIPBridge"):
        public = selected / module / "Public"
        headers.extend(p.relative_to(public).as_posix() for p in sorted(public.rglob("*.h")))
    consumer = host / "Source/DIVEAcceptanceHost/PublicConsumer.cpp"
    data = "// Generated public consumer for the selected source snapshot.\n" + "".join(
        '#include "' + name + '"\n' for name in headers)
    if not consumer.exists() or consumer.read_text(encoding="utf-8") != data:
        consumer.write_text(data, encoding="utf-8")


def prepare(output, variant):
    host = output / "Host"
    if host.exists() or (output / "inputs.json").exists():
        raise RuntimeError("Run already exists. Use a new --output; cleaned runs retain their evidence.")
    shutil.copytree(TEMPLATES, host)
    project = json.loads((host / "DIVEAcceptanceHost.uproject").read_text(encoding="utf-8"))
    project["Plugins"].append({"Name": "GraspRigidbodyInertialPhysics", "Enabled": variant == "on"})
    write_json(host / "DIVEAcceptanceHost.uproject", project)
    copy_plugin(PLUGIN, host / "Plugins" / PLUGIN.name)
    copy_plugin(PLUGIN.parent / "SharedPluginUtils", host / "Plugins" / "SharedPluginUtils")
    if variant != "absent":
        copy_plugin(PLUGIN.parent / "GraspRigidbodyInertialPhysics",
                    host / "Plugins" / "GraspRigidbodyInertialPhysics")
    write_public_consumer(host)
    write_json(output / "inputs.json", {"variant": variant, "host_inputs": inputs(host),
                                       "retention_days": 14, "budget_bytes": 20 * GIB})


def native_inputs(host):
    return {name: digest for name, digest in inputs(host).items()
            if name.startswith(("Source/", "Config/")) or Path(name).suffix in {".uproject", ".uplugin"}
            or (name.startswith("Plugins/") and len(Path(name).parts) > 2
                and Path(name).parts[2] in {"Source", "Config"})}


def editor_binaries(host):
    files = list((host / "Binaries/Win64").glob("UnrealEditor-*.dll"))
    files += list((host / "Plugins").glob("*/Binaries/Win64/UnrealEditor-*.dll"))
    return {p.relative_to(host).as_posix(): hashlib.sha256(p.read_bytes()).hexdigest() for p in files}


def require_editor_build(output):
    certificate = output / "editor-build.json"
    data = json.loads(certificate.read_text(encoding="utf-8")) if certificate.exists() else {}
    binaries = editor_binaries(output / "Host")
    if (not binaries or data.get("native_inputs") != native_inputs(output / "Host")
            or data.get("binaries") != binaries):
        raise SystemExit("Fresh Editor build required: source/configuration or binaries changed")


def package_products(package):
    return {p.relative_to(package).as_posix(): hashlib.sha256(p.read_bytes()).hexdigest()
            for p in package.rglob("*") if p.is_file() and p.suffix.lower() in {".exe", ".dll", ".pak", ".ucas", ".utoc"}}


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
        try:
            while proc.poll() is None:
                time.sleep(2)
                check_budget(output)
        finally:
            if proc.poll() is None:
                subprocess.run(["taskkill", "/PID", str(proc.pid), "/T", "/F"], capture_output=True)
                proc.wait()
    receipt = {"command": command, "exit_code": proc.returncode, "seconds": time.time() - start,
               "log": str(log_path), "inputs": str(input_path), "inputs_sha256": input_hash, "output_bytes": check_budget(output)}
    write_json(output / f"{label}.receipt.json", receipt)
    write_json(output / f"{label}-{stamp}.receipt.json", receipt)
    if proc.returncode:
        raise SystemExit(f"{label} failed ({proc.returncode}); inspect {log_path}")
    print(f"{label}: exit 0", flush=True)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("operation", choices=["prepare", "sync", "sync-fixture", "configure", "build", "test", "editor-test", "package", "smoke", "editor-smoke", "clean"])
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
    # UE 5.9 moved GPU particle CVars out of Engine into CascadeVertexFactories.
    # RendererSettings still imports them during cook. This minimal host disables
    # default engine plugins, so explicitly load the engine provider when present.
    if project.is_file() and args.operation != "clean":
        descriptor = json.loads(project.read_text(encoding="utf-8"))
        plugins = [p for p in descriptor["Plugins"] if p["Name"] != "Cascade"]
        if (args.engine / "Engine/Plugins/FX/Cascade/Cascade.uplugin").is_file():
            plugins.append({"Name": "Cascade", "Enabled": True})
        if descriptor["Plugins"] != plugins:
            descriptor["Plugins"] = plugins
            write_json(project, descriptor)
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
        mirror_directory(TEMPLATES / "Source", output / "Host/Source")
        mirror_directory(TEMPLATES / "Config", output / "Host/Config")
        current_project = json.loads(project.read_text(encoding="utf-8"))
        template_project = json.loads((TEMPLATES / "DIVEAcceptanceHost.uproject").read_text(encoding="utf-8"))
        current_project["Modules"] = template_project["Modules"]
        current_project["DisableEnginePluginsByDefault"] = True
        for plugin in template_project["Plugins"]:
            if not any(p["Name"] == plugin["Name"] for p in current_project["Plugins"]): current_project["Plugins"].append(plugin)
        write_json(project, current_project)
        write_public_consumer(output / "Host")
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
        before = native_inputs(output / "Host")
        target = "DIVEAcceptanceHost" if args.game else "DIVEAcceptanceHostEditor"
        run(output, f"build-{args.variant}-{target}-{args.configuration}", [str(args.engine / "Engine/Binaries/ThirdParty/DotNet/10.0/win-x64/dotnet.exe"),
            str(args.engine / "Engine/Binaries/DotNET/UnrealBuildTool/UnrealBuildTool.dll"), target,
            "Win64", args.configuration, f"-Project={project}", "-NoHotReloadFromIDE", "-NoUBTMakefiles", "-NoUBA", "-WaitMutex"])
        if before != native_inputs(output / "Host"):
            raise SystemExit("Native inputs changed during build")
        if not args.game:
            write_json(output / "editor-build.json", {"native_inputs": before, "binaries": editor_binaries(output / "Host")})
    elif args.operation in {"test", "editor-test"}:
        require_editor_build(output)
        report_path = output / "Reports" / (time.strftime("%Y%m%d-%H%M%S", time.gmtime()) + "-" + args.prefix.replace(".", "-"))
        run(output, "automation", [str(args.engine / "Engine/Binaries/Win64/UnrealEditor-Cmd.exe"), str(project),
            "/Engine/Maps/Entry", *(["-game"] if args.operation == "test" else []), "-RenderOffscreen", f"-ResX={args.resx}", f"-ResY={args.resy}", "-ForceRes", "-windowed",
            "-unattended", "-nosplash", "-nop4", "-nosound", "-DIVEAcceptanceGenerate", f"-ExecCmds=r.SSGI.Quality 0,Automation RunTests {args.prefix}",
            "-TestExit=Automation Test Queue Empty", f"-ReportExportPath={report_path}",
            f"-abslog={output / 'editor.log'}", f"-DIVEBenchmarkOutput={output / 'workload.json'}", f"-DIVEAcceptanceScreenshot={report_path / 'ui.png'}", f"-DIVEAcceptanceScale={args.dpi}"])
        if not (report_path / "index.json").exists():
            raise SystemExit("Automation did not produce a report (including zero matched tests)")
        report = json.loads((report_path / "index.json").read_text(encoding="utf-8-sig"))
        write_json(output / "last-test.json", {"report": str(report_path / "index.json"), "tests": len(report.get("tests", []))})
        if report.get("failed", 0) or report.get("notRun", 0) or not report.get("tests"):
            raise SystemExit("Automation report contains failures/notRun or no tests")
    elif args.operation == "package":
        before = inputs(output / "Host")
        run(output, f"package-{args.variant}-{args.configuration}", ["cmd", "/c", str(args.engine / "Engine/Build/BatchFiles/RunUAT.bat"),
            "BuildCookRun", f"-project={project}", "-noP4", "-platform=Win64", f"-clientconfig={args.configuration}",
            "-build", "-ubtargs=-WaitMutex", "-cook", "-map=/Engine/Maps/Entry", "-stage", "-pak", "-iostore", "-archive",
            f"-archivedirectory={output / ('Package-' + args.configuration)}", "-unattended", "-utf8output"])
        if before != inputs(output / "Host"):
            raise SystemExit("Host inputs changed during packaging")
        write_json(output / ("package-" + args.configuration + ".json"), {"variant": args.variant,
                   "host_inputs": before, "products": package_products(output / ("Package-" + args.configuration) / "Windows")})
    elif args.operation == "editor-smoke":
        require_editor_build(output)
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
        certificate = output / ("package-" + args.configuration + ".json")
        data = json.loads(certificate.read_text(encoding="utf-8")) if certificate.exists() else {}
        if (data.get("variant") != args.variant or data.get("host_inputs") != inputs(output / "Host")
                or not data.get("products") or data.get("products") != package_products(package)):
            raise SystemExit("Fresh matching package required: variant, inputs or products changed")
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

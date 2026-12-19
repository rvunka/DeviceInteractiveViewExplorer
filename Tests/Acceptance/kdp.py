"""Read-only KDP integration verification; generated reports/cook outside KDP/Saved."""
import argparse
import hashlib
import zipfile
import json
from pathlib import Path
import time
from acceptance import PLUGIN, inputs, run, write_json


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("operation", choices=["build", "test", "pie", "audit", "cook"])
    parser.add_argument("--output", type=Path, required=True)
    parser.add_argument("--project-root", type=Path, default=PLUGIN.parent.parent)
    parser.add_argument("--engine", type=Path, default=Path("F:/Unreal Engine/UE_5.8"))
    parser.add_argument("--prefix", help="Override the runtime/PIE automation prefix for focused reproduction")
    args = parser.parse_args()
    output = args.output.resolve()
    allowed = Path("F:/repositories/DIVE-validation").resolve()
    if output == allowed or not output.is_relative_to(allowed) or not (output / "inputs.json").is_file():
        raise SystemExit("Use an owned acceptance run below F:/repositories/DIVE-validation")
    kdp = args.project_root.resolve()
    if kdp not in {PLUGIN.parent.parent.resolve(), Path("F:/Unreal Engine/Projects/KDP 5.9").resolve()}:
        raise SystemExit("Expected the canonical KDP or its explicit KDP 5.9 migration copy")
    dive = kdp / "Plugins" / PLUGIN.name
    project = kdp / "KDP.uproject"
    tag = "kdp59" if kdp.name == "KDP 5.9" else "kdp58"
    def selected_inputs():
        return {"DIVE": inputs(dive / "Source"), "project_source": inputs(kdp / "Source"),
                "project_config": inputs(kdp / "Config"),
                "project_content": {root + "/" + name: digest
                                    for root in ("Project", "__ExternalActors__/Project", "__ExternalObjects__/Project")
                                    for name, digest in inputs(kdp / "Content" / root).items()},
                "GRIP": inputs(dive.parent / "GraspRigidbodyInertialPhysics/Source"),
                "SharedPluginUtils": inputs(dive.parent / "SharedPluginUtils/Source")}
    def binary_inputs():
        files = list((kdp / "Binaries/Win64").glob("*.dll"))
        files += list((kdp / "Plugins").glob("*/Binaries/Win64/UnrealEditor-*.dll"))
        return {p.relative_to(kdp).as_posix(): hashlib.sha256(p.read_bytes()).hexdigest() for p in sorted(files)}
    selected = selected_inputs()
    built = output / (tag + "-built-inputs.json")
    if args.operation == "build":
        stamp = time.strftime("%Y%m%d-%H%M%S", time.gmtime())
        archive = output / ("kdp-source-" + stamp + ".zip")
        with zipfile.ZipFile(archive, "w", zipfile.ZIP_DEFLATED) as target:
            source_roots = {"DIVE": dive / "Source", "GRIP": dive.parent / "GraspRigidbodyInertialPhysics/Source",
                            "SharedPluginUtils": dive.parent / "SharedPluginUtils/Source",
                            "project_source": kdp / "Source", "project_config": kdp / "Config"}
            for name, source in source_roots.items():
                for relative, expected in selected[name].items():
                    data = (source / relative).read_bytes()
                    if hashlib.sha256(data).hexdigest() != expected:
                        raise SystemExit("Source changed while preserving build snapshot")
                    target.writestr(name + "/" + relative, data)
            target.writestr("inputs.json", json.dumps(selected, ensure_ascii=False))
        with zipfile.ZipFile(archive) as saved:
            if saved.testzip() is not None: raise SystemExit("Source snapshot CRC failed")
        source_archive = {"path": str(archive), "sha256": hashlib.sha256(archive.read_bytes()).hexdigest()}
        extra = {"kdp_inputs": selected, "source_archive": source_archive}
    else:
        evidence = json.loads(built.read_text(encoding="utf-8")) if built.exists() else {}
        pinned = evidence.get("source_inputs", {})
        before_binaries = binary_inputs()
        runtime_keys = ("DIVE", "project_source", "project_config", "project_content")
        if any(selected[k] != pinned.get(k) for k in runtime_keys) or before_binaries != evidence.get("binaries"):
            raise SystemExit("DIVE/project/runtime binaries differ from the pinned build. Run kdp.py build first.")
        extra = {"kdp_inputs": pinned, "runtime_binaries": before_binaries,
                 "source_archive": evidence["source_archive"],
                 "uncompiled_dependency_changes": [k for k in ("GRIP", "SharedPluginUtils") if selected[k] != pinned.get(k)]}
    editor = str(args.engine / "Engine/Binaries/Win64/UnrealEditor-Cmd.exe")
    common = [editor, str(project), "-unattended", "-nop4", "-nosound", "-RenderOffscreen",
              f"-abslog={output / ('kdp-' + args.operation + '-' + time.strftime('%Y%m%d-%H%M%S', time.gmtime()) + '.log')}"]
    if args.operation == "build":
        command = [str(args.engine / "Engine/Binaries/ThirdParty/DotNet/10.0/win-x64/dotnet.exe"),
                   str(args.engine / "Engine/Binaries/DotNET/UnrealBuildTool/UnrealBuildTool.dll"),
                   "KDPEditor", "Win64", "Development", f"-Project={project}", "-NoUBA", "-NoHotReloadFromIDE", "-NoUBTMakefiles", "-WaitMutex"]
    elif args.operation in {"test", "pie"}:
        prefix = args.prefix or ("DIVEProject.EditorPIE" if args.operation == "pie" else "DIVE.+DIVEProject.MigratedPlayerWiring")
        report = output / "Reports" / ("KDP-" + time.strftime("%Y%m%d-%H%M%S", time.gmtime()) + "-" + args.operation)
        command = common + (["/Engine/Maps/Entry", "-game"] if args.operation == "test" else ["/Engine/Maps/Entry"])
        command += [f"-ExecCmds=r.SSGI.Quality 0,Automation RunTests {prefix}", "-TestExit=Automation Test Queue Empty",
                    f"-ReportExportPath={report}", "-DIVEAcceptancePawn=/Game/Project/Blueprints/BP_SimpleCameraCharacter.BP_SimpleCameraCharacter_C",
                    f"-DIVEAcceptanceScreenshot={report / 'ui.png'}", "-ResX=1280", "-ResY=720", "-ForceRes", "-windowed"]
    elif args.operation == "audit":
        command = common + ["-run=DIVEContentAudit", f"-Output={output / 'kdp-content-audit.json'}"]
    else:
        command = common + ["-run=Cook", "-SkipZenStore", "-TargetPlatform=Windows", "-Map=/Game/Project/KDP/Maps/Map_KDP",
                            f"-OutputDir={output / 'KDP-Cooked'}", "-UTF8Output"]
    run(output, "kdp-" + args.operation, command, extra)
    after = selected_inputs()
    if args.operation == "build":
        unchanged = selected == after
        if unchanged:
            write_json(built, {"source_inputs": selected, "source_archive": source_archive, "binaries": binary_inputs()})
    else:
        unchanged = all(selected[k] == after[k] for k in runtime_keys) and before_binaries == binary_inputs()
    write_json(output / ("kdp-" + args.operation + "-input-stability.json"), {"unchanged": unchanged,
               "scope": "Build: source invariant. Runtime: pinned binaries, DIVE source and project inputs invariant; later uncompiled dependency edits are not certified."})
    if not unchanged:
        raise SystemExit("Inputs relevant to this operation changed; repeat from a stable pinned build.")
    if args.operation == "audit":
        audit = json.loads((output / "kdp-content-audit.json").read_text(encoding="utf-8-sig"))
        pawn = [row for row in audit.get("packages", []) if row.get("package") == "/Game/Project/Blueprints/BP_SimpleCameraCharacter"]
        if len(pawn) != 1:
            raise SystemExit("Project Pawn is missing from the content audit")
        def links(function):
            return [link for call in pawn[0].get("calls", []) if call.get("function") == function
                    for pin in call.get("pins", []) if pin.get("name") == "execute" for link in pin.get("links", [])]
        released, canceled = links("HandlePrimaryActionReleased"), links("HandlePrimaryActionCanceled")
        wiring = {"project": str(project), "canceled_to_cancel": any(p.endswith(":Canceled") for p in canceled),
                  "completed_to_release": any(p.endswith(":Completed") for p in released),
                  "no_canceled_commit": not any(p.endswith(":Canceled") for p in released)}
        write_json(output / (tag + "-primary-input-wiring.json"), wiring)
        write_json(output / (tag + "-content-audit.json"), audit)
        if not all(wiring[k] for k in ("canceled_to_cancel", "completed_to_release", "no_canceled_commit")):
            raise SystemExit("Primary input wiring does not separate Completed commit from Canceled rollback")
    if args.operation in {"test", "pie"}:
        data = json.loads((report / "index.json").read_text(encoding="utf-8-sig"))
        if data.get("failed", 0) or data.get("notRun", 0) or not data.get("tests"):
            raise SystemExit("KDP report failed/notRun/empty")
        write_json(output / ("last-kdp-" + args.operation + ".json"), {"report": str(report / "index.json"), "tests": len(data["tests"])})
        write_json(output / ("last-" + tag + "-" + args.operation + ".json"), {"report": str(report / "index.json"), "tests": len(data["tests"])})


if __name__ == "__main__":
    main()

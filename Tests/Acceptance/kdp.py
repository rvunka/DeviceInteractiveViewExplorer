"""Read-only KDP integration verification; generated reports/cook outside KDP/Saved."""
import argparse
import json
from pathlib import Path
import time
from acceptance import PLUGIN, inputs, run, write_json


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("operation", choices=["build", "test", "pie", "audit", "cook"])
    parser.add_argument("--output", type=Path, required=True)
    parser.add_argument("--engine", type=Path, default=Path("F:/Unreal Engine/UE_5.8"))
    args = parser.parse_args()
    output = args.output.resolve()
    allowed = Path("F:/repositories/DIVE-validation").resolve()
    if output == allowed or not output.is_relative_to(allowed) or not (output / "inputs.json").is_file():
        raise SystemExit("Use an owned acceptance run below F:/repositories/DIVE-validation")
    kdp = PLUGIN.parent.parent
    project = kdp / "KDP.uproject"
    selected = {"DIVE": inputs(PLUGIN / "Source"), "project_source": inputs(kdp / "Source"),
                "project_config": inputs(kdp / "Config"), "project_content": inputs(kdp / "Content/Project")}
    extra = {"kdp_inputs": selected}
    editor = str(args.engine / "Engine/Binaries/Win64/UnrealEditor-Cmd.exe")
    common = [editor, str(project), "-unattended", "-nop4", "-nosound", "-RenderOffscreen",
              f"-abslog={output / ('kdp-' + args.operation + '.log')}"]
    if args.operation == "build":
        command = [str(args.engine / "Engine/Binaries/ThirdParty/DotNet/10.0/win-x64/dotnet.exe"),
                   str(args.engine / "Engine/Binaries/DotNET/UnrealBuildTool/UnrealBuildTool.dll"),
                   "KDPEditor", "Win64", "Development", f"-Project={project}", "-NoUBA", "-NoHotReloadFromIDE", "-WaitMutex"]
    elif args.operation in {"test", "pie"}:
        prefix = "DIVEProject.EditorPIE" if args.operation == "pie" else "DIVE.+DIVEProject.MigratedPlayerWiring"
        report = output / "Reports" / ("KDP-" + time.strftime("%Y%m%d-%H%M%S", time.gmtime()) + "-" + args.operation)
        command = common + (["/Engine/Maps/Entry", "-game"] if args.operation == "test" else ["/Engine/Maps/Entry"])
        command += [f"-ExecCmds=Automation RunTests {prefix}", "-TestExit=Automation Test Queue Empty",
                    f"-ReportExportPath={report}", "-DIVEAcceptancePawn=/Game/Project/Blueprints/BP_SimpleCameraCharacter.BP_SimpleCameraCharacter_C",
                    f"-DIVEAcceptanceScreenshot={report / 'ui.png'}", "-ResX=1280", "-ResY=720", "-ForceRes", "-windowed"]
    elif args.operation == "audit":
        command = common + ["-run=DIVEContentAudit", f"-Output={output / 'kdp-content-audit.json'}"]
    else:
        command = common + ["-run=Cook", "-TargetPlatform=Windows", "-Map=/Game/Project/KDP/Maps/Map_KDP",
                            f"-OutputDir={output / 'KDP-Cooked'}", "-UTF8Output"]
    run(output, "kdp-" + args.operation, command, extra)
    if args.operation in {"test", "pie"}:
        data = json.loads((report / "index.json").read_text(encoding="utf-8-sig"))
        if data.get("failed", 0) or data.get("notRun", 0) or not data.get("tests"):
            raise SystemExit("KDP report failed/notRun/empty")
        write_json(output / ("last-kdp-" + args.operation + ".json"), {"report": str(report / "index.json"), "tests": len(data["tests"])})


if __name__ == "__main__":
    main()

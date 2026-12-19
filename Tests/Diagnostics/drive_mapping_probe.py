"""Compile unmodified DIVE mapping with a minimal identity-camera math shim.

This diagnoses geometry, not UE integration, Slate routing, transforms or frame timing.
The shim deliberately supports only identity FRotator; all cases use that camera.
Outputs are bounded to DIVE-validation and contain source hashes and raw observations.
Run: python Tests/Diagnostics/drive_mapping_probe.py --output <new-run>
"""
import argparse
import hashlib
import json
from pathlib import Path
import subprocess

PLUGIN = Path(__file__).resolve().parents[2]
SHIM = r'''
#pragma once
#include <algorithm>
#include <cassert>
#include <cmath>
#define DIVECORE_API
constexpr float KINDA_SMALL_NUMBER = 0.0001f;
struct FVector2D {
 double X=0,Y=0;
 FVector2D(double x=0,double y=0):X(x),Y(y){}
 bool IsNearlyZero() const { return std::abs(X)<=0.0001 && std::abs(Y)<=0.0001; }
};
struct FVector {
 double X=0,Y=0,Z=0;
 FVector(double x=0,double y=0,double z=0):X(x),Y(y),Z(z){}
 FVector operator+(FVector b) const {return {X+b.X,Y+b.Y,Z+b.Z};}
 FVector operator-(FVector b) const {return {X-b.X,Y-b.Y,Z-b.Z};}
 FVector operator*(double s) const {return {X*s,Y*s,Z*s};}
 double SizeSquared() const {return X*X+Y*Y+Z*Z;}
 bool IsNearlyZero() const {return std::abs(X)<=0.0001&&std::abs(Y)<=0.0001&&std::abs(Z)<=0.0001;}
 FVector GetSafeNormal() const {double n=SizeSquared();return n<1.e-8?FVector():*this*(1/std::sqrt(n));}
 static double DotProduct(FVector a,FVector b){return a.X*b.X+a.Y*b.Y+a.Z*b.Z;}
 static FVector CrossProduct(FVector a,FVector b){return {a.Y*b.Z-a.Z*b.Y,a.Z*b.X-a.X*b.Z,a.X*b.Y-a.Y*b.X};}
 static FVector VectorPlaneProject(FVector a,FVector n){return a-n*DotProduct(a,n);}
 static const FVector ZeroVector,ForwardVector,RightVector,UpVector;
};
inline const FVector FVector::ZeroVector(0,0,0),FVector::ForwardVector(1,0,0),FVector::RightVector(0,1,0),FVector::UpVector(0,0,1);
struct FRotator { FVector RotateVector(FVector v) const {return v;} };
struct FDIVEInteractionUpdate { FVector2D ScreenDelta; FVector ViewLocation,PickRayDir; FRotator ViewRotation; };
struct FMath {
 template<class T> static T Abs(T a){return std::abs(a);}
 template<class T> static T Square(T a){return a*a;}
 template<class T> static T Max(T a,T b){return std::max(a,b);}
 static bool IsNearlyZero(float a){return std::abs(a)<=KINDA_SMALL_NUMBER;}
 static double Atan2(double y,double x){return std::atan2(y,x);}
 static double RadiansToDegrees(double a){return a*180/3.141592653589793;}
 static float FindDeltaAngleDegrees(float a,float b){float d=std::fmod(b-a,360.f);if(d>180)d-=360;if(d<-180)d+=360;return d;}
};
'''
PROBE = r'''
#include "DIVEDriveMapping.h"
#include <cstdio>
int main(){
 FVector axis(0,1,0),u,v; DIVE::BuildAxisPlaneBasis(axis,u,v);
 FVector camera(-100,0.1,0),near(-2,0,0),far(2,0,0);
 auto n=DIVE::MapPointerToAxisAngle({},axis,u,v,camera,near+FVector(0,0,.2)-camera,near,1.f);
 auto f=DIVE::MapPointerToAxisAngle({},axis,u,v,camera,far+FVector(0,0,.2)-camera,far,1.f);
 auto fallback=DIVE::MapScreenDeltaToAxisAngle({0,-2},{},axis,.25f);
 auto side0=DIVE::MapPointerToAxisAngle({},axis,u,v,{-100,0,0},{1,0,0.002},near,1.f);
 auto tiny=DIVE::MapPointerToAxisAngle({},axis,u,v,{0,100,0},{.2,-100,.2},{.2,0,0},1.f);
 // Same +screen-right motion on both sides of the linear fallback threshold.
 auto travel0=DIVE::MapPointerToAxisTravel({},FVector::ForwardVector,{0,0,0},{1,.010001,0},true,100.f);
 auto travel1=DIVE::MapPointerToAxisTravel({},FVector::ForwardVector,{0,0,0},{1,.009999,0},true,100.f);
 auto lin0=DIVE::MapScreenDeltaToAxisTravel({10,0},{},{1,.010001,0},1.f);
 auto lin1=DIVE::MapScreenDeltaToAxisTravel({10,0},{},{1,.009999,0},1.f);
 FVector prev=near; bool seed=false;
 FDIVEInteractionUpdate frame; frame.ViewLocation=camera;
 frame.PickRayDir=far+FVector(0,0,.2)-camera; frame.ScreenDelta={.04,-2};
 auto jitter=ResolvePolarDeltaDegrees(frame,{},axis,u,v,prev,seed,.25f);
 // Parent scale (2,1,1): production InGestureFrame inverse-scales origin,
 // but does not inverse-scale the ray direction. Both call the real mapper.
 auto scaleWrong=DIVE::MapPointerToAxisAngle({},axis,u,v,{-50,.1,0},near-camera,{},1.f);
 auto scaleCorrect=DIVE::MapPointerToAxisAngle({},axis,u,v,{-50,.1,0},{49,-.1,0},{},1.f);
 // Slope variation of about 0.00004 rad (~0.04px at f=1000px) moves the
 // plane hit from the near to the far radius, reversing the next polar delta.
 std::printf("{\"near_delta_deg\":%.9g,\"far_delta_deg\":%.9g,\"fallback_up_deg\":%.9g,\"near_applied\":%s,\"far_applied\":%s,\"exact_side_polar_applied\":%s,\"tiny_radius_polar_applied\":%s,\"linear_before_applied\":%s,\"linear_after_applied\":%s,\"linear_fallback_before_cm\":%.9g,\"linear_fallback_after_cm\":%.9g,\"subpixel_polar_delta_deg\":%.9g,\"scaled_parent_wrong_hit_x\":%.9g,\"scaled_parent_correct_hit_x\":%.9g}\n",
 n.DeltaDegrees,f.DeltaDegrees,fallback,n.bApplied?"true":"false",f.bApplied?"true":"false",side0.bApplied?"true":"false",tiny.bApplied?"true":"false",travel0.bApplied?"true":"false",travel1.bApplied?"true":"false",lin0,lin1,jitter,scaleWrong.PlaneVector.X,scaleCorrect.PlaneVector.X);
}
'''


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--source-root', type=Path, default=PLUGIN, help='Plugin snapshot to diagnose (historical pre-U1 implementation)')
    parser.add_argument('--output', type=Path, required=True)
    parser.add_argument('--compiler', type=Path, default=Path('F:/Visual Studio/2026/VC/Tools/Llvm/x64/bin/clang++.exe'))
    args = parser.parse_args()
    output = args.output.resolve()
    allowed = Path('F:/repositories/DIVE-validation').resolve()
    if output == allowed or not output.is_relative_to(allowed):
        raise SystemExit('Expected a child of DIVE-validation')
    plugin = args.source_root.resolve()
    actions = plugin/'Source/DIVERuntime/Private/Actions/DIVEBuiltInActions.cpp'
    if 'float ResolvePolarDeltaDegrees(' not in actions.read_text(encoding='utf-8'):
        raise SystemExit('Historical reproducer requires a pre-U1 source snapshot via --source-root. Current regression: DIVE.UI.EdgeGestureAndInputCancel in UE automation.')
    output.mkdir(parents=True, exist_ok=True)
    (output/'CoreMinimal.h').write_text(SHIM, encoding='utf-8')
    source = plugin/'Source/DIVECore/Private/DIVEDriveMapping.cpp'
    actions = plugin/'Source/DIVERuntime/Private/Actions/DIVEBuiltInActions.cpp'
    action_text = actions.read_text(encoding='utf-8')
    start = action_text.index('float ResolvePolarDeltaDegrees(')
    opening = action_text.index('{', start)
    depth, closing = 1, opening+1
    while depth:
        if action_text[closing] == '{': depth += 1
        if action_text[closing] == '}': depth -= 1
        closing += 1
    helper = action_text[start:closing]
    (output/'probe.cpp').write_text('#include "DIVEDriveMapping.h"\nconstexpr float PolarDeadRadiusCm=1.f;\n'+helper+'\n'+PROBE, encoding='utf-8')
    public = plugin/'Source/DIVECore/Public'
    command = [str(args.compiler), '-std=c++17', '-O0', '-I'+str(output), '-I'+str(public),
               str(output/'probe.cpp'), str(source), '-o', str(output/'mapping-probe.exe')]
    result = subprocess.run(command, capture_output=True, text=True)
    (output/'compile.log').write_text(result.stdout+result.stderr, encoding='utf-8')
    if result.returncode:
        raise SystemExit('Compile failed; inspect '+str(output/'compile.log'))
    values = json.loads(subprocess.check_output([str(output/'mapping-probe.exe')], text=True))
    # Diagnostic evidence, not a passing production regression suite.
    report = {'scope': 'Unmodified production mapping.cpp; identity-camera portable math shim. Not an Unreal/Slate execution.',
              'source_sha256': hashlib.sha256(source.read_bytes()).hexdigest(),
              'header_sha256': hashlib.sha256((public/'DIVEDriveMapping.h').read_bytes()).hexdigest(),
              'actions_sha256': hashlib.sha256(actions.read_bytes()).hexdigest(),
              'command': command, 'observations': values}
    (output/'mapping-observations.json').write_text(json.dumps(report, indent=2), encoding='utf-8')
    print(json.dumps(report, indent=2))


if __name__ == '__main__':
    main()

// Copyright (c) 2026. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

class UDIVEMonitorSession;
struct FDIVEInteractionUpdate;

struct FDIVESessionPhysicalDriveOps
{
	static void EndActivePhysicalDrive(UDIVEMonitorSession &Session, bool bCommit);
	static void ResetPhysicalDriveState(UDIVEMonitorSession &Session);
	static bool TryBeginPawnGrabAtScreenPosition(UDIVEMonitorSession &Session, const FVector2D &ScreenPosition,
	                                             class APlayerController *PlayerController);
	static void UpdateActiveInteraction(UDIVEMonitorSession &Session, const FDIVEInteractionUpdate &Update);
	static void EndSessionGesture(UDIVEMonitorSession &Session, bool bCommit);
	static void HandleActivePawnPhysicalManualRotatePressed(UDIVEMonitorSession &Session);
	static void HandleActivePawnPhysicalManualRotateReleased(UDIVEMonitorSession &Session);
};

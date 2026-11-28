// Copyright (c) 2026. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

class UDIVEMonitorSession;
class APlayerController;

struct FDIVESessionWidgetPointerOps
{
	static void EnsureOnCameraRig(UDIVEMonitorSession &Session);
	static void Teardown(UDIVEMonitorSession &Session);

	/** Push the pick already resolved this cursor sample. Empty hit when it is not a widget. */
	static void ApplyCachedPick(UDIVEMonitorSession &Session);

	/** Press LMB into the world panel; returns true if the click was consumed (no catalog primary). */
	static bool TryPress(UDIVEMonitorSession &Session, const FVector2D &ScreenPosition,
	                     APlayerController *PlayerController);

	static void Release(UDIVEMonitorSession &Session);

  private:
	static class UWidgetInteractionComponent *GetOrCreate(UDIVEMonitorSession &Session);
};

// Copyright (c) 2026. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

class UDIVEMonitorSession;
struct FDIVEFocusTarget;
struct FHitResult;

struct FDIVESessionPickOps
{
	static bool ResolvePickAtScreenPositionWithHit(const UDIVEMonitorSession &Session, const FVector2D &ScreenPosition,
	                                               class APlayerController *PlayerController,
	                                               FDIVEFocusTarget &OutPickTarget, FHitResult &OutHit);

	static bool ExecutePrimaryActionAtScreenPosition(UDIVEMonitorSession &Session, const FVector2D &ScreenPosition,
	                                                 class APlayerController *PlayerController);

	static void UpdatePickHover(UDIVEMonitorSession &Session, const FVector2D &ScreenPosition,
	                            class APlayerController *PlayerController);

	static void ClearPickHover(UDIVEMonitorSession &Session);

  private:
	static void ClearHoverOverlay(UDIVEMonitorSession &Session);
};

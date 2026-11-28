// Copyright (c) 2026. All Rights Reserved.

#pragma once

class UDIVEMonitorSession;
struct FDIVEFocusTarget;

struct FDIVESessionIsolationOps
{
	static bool ApplyIsolationForTarget(UDIVEMonitorSession &Session, const FDIVEFocusTarget &Target);
	static void CollectIsolationVisiblePrimitives(const UDIVEMonitorSession &Session, const FDIVEFocusTarget &Target,
	                                              TArray<class UPrimitiveComponent *> &OutVisible);
	static void ClearIsolation(UDIVEMonitorSession &Session);
};

// Copyright (c) 2026. All Rights Reserved.

#pragma once

class UDIVEMonitorSession;

struct FDIVESessionFocusOps
{
	static bool ApplyFocusTarget(UDIVEMonitorSession &Session, const struct FDIVEFocusTarget &Target, bool bPushToStack,
	                             bool bBlendCamera, bool bResetOrbitDistance);

	static bool ApplyInitialSessionFocus(UDIVEMonitorSession &Session, FName InitialFocusId);
};

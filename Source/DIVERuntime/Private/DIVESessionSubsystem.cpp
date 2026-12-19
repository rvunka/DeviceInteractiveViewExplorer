// Copyright (c) 2026. All Rights Reserved.
#include "DIVESessionSubsystem.h"
#include "DIVEMonitorSession.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
bool UDIVESessionSubsystem::IsSessionActive() const
{
	if (auto *World = GetWorld())
		for (FConstPlayerControllerIterator It = World->GetPlayerControllerIterator(); It; ++It)
			if (auto *Session = UDIVEMonitorSession::ForController(It->Get()))
				if (Session->IsSessionActive())
					return true;
	return false;
}

// Copyright (c) 2026. All Rights Reserved.
#include "DIVESessionSubsystem.h"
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
UDIVEInspectableComponent *UDIVESessionSubsystem::GetActiveInspectable() const
{
	auto *S = UDIVEMonitorSession::ForUniqueLocalPlayer(GetWorld());
	return S ? S->GetActiveInspectable() : nullptr;
}
AActor *UDIVESessionSubsystem::GetActiveDeviceHost() const
{
	auto *S = UDIVEMonitorSession::ForUniqueLocalPlayer(GetWorld());
	return S ? S->GetActiveDeviceHost() : nullptr;
}
bool UDIVESessionSubsystem::TryBeginSession(AActor *Host, UDIVEInspectableComponent *Device,
                                            const FDIVESessionParams &Params)
{
	auto *S = UDIVEMonitorSession::ForUniqueLocalPlayer(GetWorld());
	return S && S->TryBeginSession(Host, Device, Params);
}
void UDIVESessionSubsystem::EndSession(EDIVESessionEndReason Reason)
{
	if (auto *S = UDIVEMonitorSession::ForUniqueLocalPlayer(GetWorld()))
		S->EndSession(Reason);
}

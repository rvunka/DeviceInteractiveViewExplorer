// Copyright (c) 2026. All Rights Reserved.
#include "Utils/DIVEGripLegacyDevQuery.h"
#include "DIVEPlayerComponent.h"
#include "DIVEMonitorSession.h"
#include "GameFramework/Actor.h"
bool DIVEGripLegacyDevQuery::TryForwardMouseWheelToGrip(const AActor *Owner, const float WheelDelta)
{
	if (!Owner || FMath::IsNearlyZero(WheelDelta))
		return false;
	auto *Player = Owner->FindComponentByClass<UDIVEPlayerComponent>();
	auto *Session = Player ? UDIVEMonitorSession::ForController(Player->GetOwningPlayerController()) : nullptr;
	if (!Session || !Session->IsPawnPhysicalDriveActive())
		return false;
	Player->AdjustPhysicalHoldDistance(WheelDelta);
	return true;
}

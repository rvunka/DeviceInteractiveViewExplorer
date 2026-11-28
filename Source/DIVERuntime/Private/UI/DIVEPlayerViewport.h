// Copyright (c) 2026. All Rights Reserved.
#pragma once
#include "Blueprint/WidgetLayoutLibrary.h"
#include "Engine/LocalPlayer.h"
#include "GameFramework/PlayerController.h"
namespace DIVEPlayerViewport
{
struct FRect
{
	FVector2D Origin = FVector2D::ZeroVector, Size = FVector2D::ZeroVector;
};
inline FRect Get(const APlayerController *Controller)
{
	FRect R;
	R.Size = UWidgetLayoutLibrary::GetViewportSize(Controller);
	if (Controller)
		if (const auto *Local = Controller->GetLocalPlayer())
		{
			R.Origin = R.Size * Local->Origin;
			R.Size *= Local->Size;
		}
	return R;
}
} // namespace DIVEPlayerViewport

// Copyright (c) 2026. All Rights Reserved.
#pragma once
#include "Components/WidgetInteractionComponent.h"
#include "DIVEWidgetPointerComponent.generated.h"

/** Presenter-owned pointer: refresh Slate hit path synchronously before a press. */
UCLASS(Transient)
class UDIVEWidgetPointerComponent : public UWidgetInteractionComponent
{
	GENERATED_BODY()
  public:
	void RefreshPath()
	{
		SimulatePointerMovement();
	}
};

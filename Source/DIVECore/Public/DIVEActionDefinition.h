// Copyright (c) 2026. All Rights Reserved.
#pragma once
#include "CoreMinimal.h"
#include "UObject/Object.h"
#include "DIVEActionDefinition.generated.h"

class UDIVEDeviceAction;

/** Compiled immutable configuration. Serialized Actions remain the authoring adapter. */
UCLASS(Transient, BlueprintType)
class DIVECORE_API UDIVEActionDefinition : public UObject
{
	GENERATED_BODY()
public:
	bool Initialize(const UDIVEDeviceAction* Source);
	const UDIVEDeviceAction* GetParameters() const { return Parameters; }
	const UDIVEDeviceAction* GetSource() const { return Source.Get(); }
	UDIVEDeviceAction* CreateStrategy(UObject* Outer) const;
private:
	UPROPERTY(Transient)
	TObjectPtr<UDIVEDeviceAction> Parameters;
	TWeakObjectPtr<const UDIVEDeviceAction> Source;
};

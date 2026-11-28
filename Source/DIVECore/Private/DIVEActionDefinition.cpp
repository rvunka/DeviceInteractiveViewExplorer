// Copyright (c) 2026. All Rights Reserved.
#include "DIVEActionDefinition.h"
#include "DIVEDeviceAction.h"

bool UDIVEActionDefinition::Initialize(const UDIVEDeviceAction* InSource)
{
	if (!IsInGameThread() || Parameters || !IsValid(InSource)) return false;
	Source = InSource;
	Parameters = DuplicateObject<UDIVEDeviceAction>(InSource, this);
	if (!Parameters) return false;
	Parameters->ResetExecutionState();
	Parameters->SetDefinitionSource(InSource);
	return true;
}

UDIVEDeviceAction* UDIVEActionDefinition::CreateStrategy(UObject* Outer) const
{
	if (!IsInGameThread() || !Parameters || !Outer) return nullptr;
	UDIVEDeviceAction* Strategy = DuplicateObject<UDIVEDeviceAction>(Parameters, Outer);
	if (Strategy)
	{
		Strategy->ResetExecutionState();
		Strategy->SetDefinitionSource(Source.Get());
	}
	return Strategy;
}

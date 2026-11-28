// Copyright (c) 2026. All Rights Reserved.
#pragma once
#include "CoreMinimal.h"
#include "DIVEActionReason.generated.h"
UENUM(BlueprintType)
enum class EDIVEActionReason : uint8
{
	None,
	Busy,
	ConditionFailed,
	PreconditionFailed,
	AmbiguousTarget,
	TargetLost,
	DeviceLost,
	StaleHandle,
	TopologyMismatch,
	MissingBackend,
	MissingRest,
	InvalidHost,
	LeaseDenied,
	LeaseLost,
	AlreadySeated,
	InvalidAction,
	InvalidRequest,
	WrongThread,
	BeginFailed,
	HostLost,
	Cancelled,
	ReentrantCommand,
	CapabilityDenied,
	BlockedByHolders,
	AlreadyDemounted,
	UnsupportedProfile
};

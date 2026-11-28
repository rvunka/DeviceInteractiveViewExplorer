// Copyright (c) 2026. All Rights Reserved.
#pragma once
#include "CoreMinimal.h"
#include "DIVEDeviceAction.h"
#include "DIVEActionProtocol.generated.h"

class UDIVEActionDefinition;
class UDIVEActionExecutor;
class UDIVEActionExecution;

UENUM(BlueprintType)
enum class EDIVEActionStatus : uint8
{
	Rejected,
	Queued,
	Starting,
	Active,
	Ending,
	Completed,
	Cancelled,
	Failed
};

/** Identity is issued by one device executor. It does not keep the owner alive. */
USTRUCT(BlueprintType)
struct DIVECORE_API FDIVEActionHostHandle
{
	GENERATED_BODY()
	UPROPERTY(BlueprintReadOnly, Category = "DIVE") FGuid DeviceEpoch;
	UPROPERTY(BlueprintReadOnly, Category = "DIVE") FGuid HostId;
	UPROPERTY(BlueprintReadOnly, Category = "DIVE") TWeakObjectPtr<UObject> Owner;
	bool IsSet() const
	{
		return DeviceEpoch.IsValid() && HostId.IsValid();
	}
};

/** An opaque receipt: changing any public identity field invalidates it. */
USTRUCT(BlueprintType)
struct DIVECORE_API FDIVEExecutionHandle
{
	GENERATED_BODY()
	UPROPERTY(BlueprintReadOnly, Category = "DIVE") FGuid DeviceEpoch;
	UPROPERTY(BlueprintReadOnly, Category = "DIVE") FGuid HostId;
	UPROPERTY(BlueprintReadOnly, Category = "DIVE") int64 Sequence = 0;
	bool IsSet() const
	{
		return DeviceEpoch.IsValid() && HostId.IsValid() && Sequence > 0;
	}

  private:
	friend class UDIVEActionExecutor;
	friend class UDIVEActionExecution;
	UPROPERTY(Transient) TWeakObjectPtr<UObject> Receipt;
};

USTRUCT(BlueprintType)
struct DIVECORE_API FDIVEActionResult
{
	GENERATED_BODY()
	UPROPERTY(BlueprintReadOnly, Category = "DIVE") EDIVEActionStatus Status = EDIVEActionStatus::Rejected;
	UPROPERTY(BlueprintReadOnly, Category = "DIVE") EDIVEActionReason Reason = EDIVEActionReason::InvalidRequest;
	UPROPERTY(BlueprintReadOnly, Category = "DIVE") FDIVEExecutionHandle Handle;
	UPROPERTY(BlueprintReadOnly, Category = "DIVE") FGuid PartId;
	bool IsAccepted() const
	{
		return Status == EDIVEActionStatus::Queued || Status == EDIVEActionStatus::Starting ||
		       Status == EDIVEActionStatus::Active || Status == EDIVEActionStatus::Ending ||
		       Status == EDIVEActionStatus::Completed;
	}
	bool IsTerminal() const
	{
		return Status == EDIVEActionStatus::Rejected || Status == EDIVEActionStatus::Completed ||
		       Status == EDIVEActionStatus::Cancelled || Status == EDIVEActionStatus::Failed;
	}
};

USTRUCT(BlueprintType)
struct DIVECORE_API FDIVEActionAvailability
{
	GENERATED_BODY()
	UPROPERTY(BlueprintReadOnly, Category = "DIVE") bool bVisible = false;
	UPROPERTY(BlueprintReadOnly, Category = "DIVE") bool bEnabled = false;
	UPROPERTY(BlueprintReadOnly, Category = "DIVE") bool bChecked = false;
	UPROPERTY(BlueprintReadOnly, Category = "DIVE") FText DisplayName;
	UPROPERTY(BlueprintReadOnly, Category = "DIVE") EDIVEActionReason Reason = EDIVEActionReason::InvalidRequest;
	FDIVEActionDisplayState ToDisplayState() const
	{
		FDIVEActionDisplayState State;
		State.bVisible = bVisible;
		State.bEnabled = bEnabled;
		State.bChecked = bChecked;
		State.DisplayName = DisplayName;
		State.Reason = Reason;
		return State;
	}
};

/** Read-only preparation, containing weak scene references. Submit always revalidates. */
USTRUCT(BlueprintType)
struct DIVECORE_API FDIVEPreparedInvocation
{
	GENERATED_BODY()
	UPROPERTY(BlueprintReadOnly, Category = "DIVE") FDIVEActionAvailability Availability;
	UPROPERTY(BlueprintReadOnly, Category = "DIVE") int64 ConfigurationRevision = 0;
	UPROPERTY(BlueprintReadOnly, Category = "DIVE") FGuid PartId;
	UPROPERTY(BlueprintReadOnly, Category = "DIVE") int64 TopologyRevision = 0;
	UPROPERTY(BlueprintReadOnly, Category = "DIVE") int64 StateRevision = 0;
	UPROPERTY(BlueprintReadOnly, Category = "DIVE") TArray<FString> Resources;

  private:
	friend class UDIVEActionExecutor;
	UPROPERTY(Transient) FDIVEActionHostHandle Host;
	UPROPERTY(Transient) TWeakObjectPtr<UWorld> World;
	UPROPERTY(Transient) TWeakObjectPtr<UDIVEDeviceAction> Source;
	UPROPERTY(Transient) TWeakObjectPtr<UDIVEActionDefinition> Definition;
	UPROPERTY(Transient) FDIVEActionContextSnapshot Request;
	UPROPERTY(Transient) FDIVEActionContextSnapshot Resolved;
	UPROPERTY(Transient) TArray<TWeakObjectPtr<UObject>> Dependencies;
	FGuid ReservationPartId;
	bool bReservationOnly = false;
	bool bWholeDevice = false;
	bool bRequiresClaim = false;
	bool bValidRequest = false;

  public:
	FDIVEActionContext GetResolvedContext() const
	{
		return Resolved.Resolve();
	}
};

UENUM(BlueprintType)
enum class EDIVEActionEventType : uint8
{
	GestureStarted,
	ValueChanged,
	GestureEnded,
	InstantCommitted,
	Rejected,
	ReservationStarted,
	ReservationEnded
};

/** Event context is a by-value snapshot; keeping a copy is the listener's explicit choice. */
USTRUCT(BlueprintType)
struct DIVECORE_API FDIVEActionEvent
{
	GENERATED_BODY()
	UPROPERTY(BlueprintReadOnly, Category = "DIVE") EDIVEActionEventType Type = EDIVEActionEventType::Rejected;
	UPROPERTY(BlueprintReadOnly, Category = "DIVE") FDIVEActionResult Result;
	UPROPERTY(BlueprintReadOnly, Category = "DIVE") FDIVEActionContext Context;
	UPROPERTY(BlueprintReadOnly, Category = "DIVE") FDIVEInteractionValue Value;
	UPROPERTY(BlueprintReadOnly, Category = "DIVE") TSubclassOf<UDIVEDeviceAction> DefinitionClass;
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnDIVEActionEvent, const FDIVEActionEvent &, Event);

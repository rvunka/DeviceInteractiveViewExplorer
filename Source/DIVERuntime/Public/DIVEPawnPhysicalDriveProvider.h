// Copyright (c) 2026. All Rights Reserved.
#pragma once
#include "CoreMinimal.h"
#include "DIVEActionProtocol.h"
#include "DIVEPawnPhysicalDrive.h"
#include "UObject/Object.h"
#include "DIVEPawnPhysicalDriveProvider.generated.h"
class AActor;
class UDIVEPawnPhysicalDriveProvider;
USTRUCT(BlueprintType)
struct DIVERUNTIME_API FDIVEDriveHandle
{
	GENERATED_BODY()
	bool IsSet() const
	{
		return Token.IsValid() && Provider.IsValid();
	}
	bool Matches(const FDIVEDriveHandle &Other) const
	{
		return IsSet() && Token == Other.Token && Provider == Other.Provider;
	}

  private:
	friend class UDIVEPawnPhysicalDriveProvider;
	UPROPERTY(Transient) FGuid Token;
	UPROPERTY(Transient) TWeakObjectPtr<UDIVEPawnPhysicalDriveProvider> Provider;
};
USTRUCT(BlueprintType)
struct DIVERUNTIME_API FDIVEDriveResult
{
	GENERATED_BODY()
	UPROPERTY(BlueprintReadOnly, Category = "DIVE") EDIVEActionStatus Status = EDIVEActionStatus::Rejected;
	UPROPERTY(BlueprintReadOnly, Category = "DIVE") EDIVEActionReason Reason = EDIVEActionReason::MissingBackend;
	UPROPERTY(BlueprintReadOnly, Category = "DIVE") FDIVEDriveHandle Handle;
};
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnDIVEDriveEnded, const FDIVEDriveResult &, Result);
/** Explicit instanced backend owned by one Player. No global provider registration. */
UCLASS(Abstract, EditInlineNew, DefaultToInstanced, CollapseCategories)
class DIVERUNTIME_API UDIVEPawnPhysicalDriveProvider : public UObject
{
	GENERATED_BODY()
  public:
	UPROPERTY(BlueprintAssignable, Category = "DIVE|Physical") FOnDIVEDriveEnded OnDriveEnded;
	virtual void InitializeOnPawn(AActor *Owner);
	virtual void ShutdownOnPawn();
	virtual void TickDrive(float DeltaTime);
	UFUNCTION(BlueprintCallable, Category = "DIVE|Physical")
	FDIVEActionAvailability PrepareDrive(const FDIVEPawnPhysicalDriveContext &Context) const;
	UFUNCTION(BlueprintCallable, Category = "DIVE|Physical")
	FDIVEDriveResult BeginDrive(const FDIVEPawnPhysicalDriveContext &Context);
	UFUNCTION(BlueprintCallable, Category = "DIVE|Physical")
	FDIVEDriveResult UpdateDrive(const FDIVEDriveHandle &Handle, const FDIVEInteractionUpdate &Frame);
	UFUNCTION(BlueprintCallable, Category = "DIVE|Physical")
	FDIVEDriveResult EndDrive(const FDIVEDriveHandle &Handle, bool bCommit = true);
	UFUNCTION(BlueprintCallable, Category = "DIVE|Physical")
	FDIVEDriveResult TransferDrive(const FDIVEDriveHandle &Handle, UDIVEPawnPhysicalDriveProvider *Successor);
	virtual EDIVEActionReason ValidateSetup(AActor *Owner, FString &Error) const;
	virtual bool HasPhysicalBackend() const
	{
		return false;
	}

  protected:
	virtual bool TransferDriveBackend(UDIVEPawnPhysicalDriveProvider *)
	{
		return false;
	}
	EDIVEActionReason LastDriveFailure = EDIVEActionReason::BeginFailed;
	virtual void ApplyDriveFrame(const FDIVEInteractionUpdate &Frame)
	{
	}
	void RevokeDriveHandle(EDIVEActionReason Reason = EDIVEActionReason::LeaseLost);

  private:
	mutable bool bPreparing = false;
	FDIVEDriveHandle CurrentHandle;
	bool bStarting = false, bEnding = false, bPendingEnd = false, bPendingCommit = true;
};

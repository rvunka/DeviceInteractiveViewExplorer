#pragma once
#include "Actions/DIVEBuiltInActions.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "DIVEDevActions.generated.h"
/** Explicit opt-in debug actions; Runtime/Core never depend on this module. */
UCLASS(EditInlineNew, meta = (DisplayName = "DIVE Dev Simulate Physics"))
class DIVERUNTIMEDEV_API UDIVESimulatePhysicsDevAction : public UDIVEDeviceAction
{
	GENERATED_BODY()
  public:
	UDIVESimulatePhysicsDevAction();
	virtual bool IsDevelopmentOnly() const override
	{
		return true;
	}
	virtual bool CanExecute_Implementation(const FDIVEActionContext &Context) const override;
	virtual FDIVEActionDisplayState GetDisplayState_Implementation(const FDIVEActionContext &Context) const override;

  protected:
	virtual bool Execute_Implementation(const FDIVEActionContext &Context) override;
};
UCLASS(EditInlineNew, meta = (DisplayName = "DIVE Dev Delete Mesh"))
class DIVERUNTIMEDEV_API UDIVEDeleteMeshDevAction : public UDIVEDeviceAction
{
	GENERATED_BODY()
  public:
	UDIVEDeleteMeshDevAction();
	virtual bool IsDevelopmentOnly() const override
	{
		return true;
	}
	virtual bool CanExecute_Implementation(const FDIVEActionContext &Context) const override;
	virtual FDIVEActionDisplayState GetDisplayState_Implementation(const FDIVEActionContext &Context) const override;

  protected:
	virtual bool Execute_Implementation(const FDIVEActionContext &Context) override;
};

class UDIVEInspectableComponent;
UCLASS()
class DIVERUNTIMEDEV_API UDIVEDevActionLibrary : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()
  public:
	UFUNCTION(BlueprintCallable, Category = "DIVE|Development")
	static bool AddDebugDefaults(UDIVEInspectableComponent *Device);
};

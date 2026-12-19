#pragma once
#include "Commandlets/Commandlet.h"
#include "DIVECancelInputMigrationCommandlet.generated.h"
UCLASS()
class UDIVECancelInputMigrationCommandlet : public UCommandlet
{
    GENERATED_BODY()
public:
    UDIVECancelInputMigrationCommandlet();
    virtual int32 Main(const FString &Params) override;
};

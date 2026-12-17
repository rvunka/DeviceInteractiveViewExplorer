#pragma once
#include "Commandlets/Commandlet.h"
#include "DIVELegacyDefaultsMigrationCommandlet.generated.h"
/** Explicit one-time migration of unreferenced legacy default action exports. */
UCLASS()
class UDIVELegacyDefaultsMigrationCommandlet : public UCommandlet
{
    GENERATED_BODY()
public:
    UDIVELegacyDefaultsMigrationCommandlet();
    virtual int32 Main(const FString &Params) override;
};

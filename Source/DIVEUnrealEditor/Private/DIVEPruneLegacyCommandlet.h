#pragma once
#include "Commandlets/Commandlet.h"
#include "DIVEPruneLegacyCommandlet.generated.h"
/** Explicit one-time migration of unreferenced legacy default action exports. */
UCLASS()
class UDIVEPruneLegacyCommandlet : public UCommandlet
{
    GENERATED_BODY()
public:
    UDIVEPruneLegacyCommandlet();
    virtual int32 Main(const FString &Params) override;
};

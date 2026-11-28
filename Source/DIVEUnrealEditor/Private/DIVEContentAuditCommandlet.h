#pragma once
#include "Commandlets/Commandlet.h"
#include "DIVEContentAuditCommandlet.generated.h"
/** Read-only inventory and compile gate for actual project consumers. */
UCLASS()
class UDIVEContentAuditCommandlet : public UCommandlet
{
	GENERATED_BODY()
  public:
	UDIVEContentAuditCommandlet();
	virtual int32 Main(const FString &Params) override;
};

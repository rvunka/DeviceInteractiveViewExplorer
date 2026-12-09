#pragma once
#include "CoreMinimal.h"
#include "DIVEOutlinerStyle.generated.h"

USTRUCT(BlueprintType)
struct DIVERUNTIME_API FDIVEOutlinerStyle
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DIVE|Outliner", meta = (ClampMin = "160"))
	float Width = 280.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DIVE|Outliner", meta = (ClampMin = "100"))
	float MaxHeight = 420.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DIVE|Outliner", meta = (ClampMin = "10", ClampMax = "24"))
	int32 FontSize = 13;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DIVE|Outliner", meta = (ClampMin = "24", ClampMax = "48"))
	float RowHeight = 28.f;
};

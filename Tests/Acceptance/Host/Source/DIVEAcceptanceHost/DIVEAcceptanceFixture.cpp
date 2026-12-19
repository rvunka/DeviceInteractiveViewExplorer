// Copyright (c) 2026. All Rights Reserved.
#include "DIVEAcceptanceFixture.h"
#include "Components/SphereComponent.h"
#include "DIVEActionExecutor.h"
#include "DIVEInspectableComponent.h"

ADIVEAcceptanceFixture::ADIVEAcceptanceFixture()
{
	Target = CreateDefaultSubobject<USphereComponent>(TEXT("Target"));
	SetRootComponent(Target);
	Inspectable = CreateDefaultSubobject<UDIVEInspectableComponent>(TEXT("Inspectable"));
	Target->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	Target->SetCollisionResponseToAllChannels(ECR_Ignore);
	Target->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
	// Explicit test fixture authoring; this is not a production material fallback.
	Inspectable->DefaultPickHoverOverlayMaterial = TSoftObjectPtr<UMaterialInterface>(
	    FSoftObjectPath(TEXT("/Engine/EngineMaterials/DefaultMaterial.DefaultMaterial")));
}

FDIVEActionResult ADIVEAcceptanceFixture::SubmitThroughBlueprint_Implementation(UDIVEActionExecutor *Executor,
                                                                                const FDIVEPreparedInvocation &Prepared)
{
	return Executor->Submit(Prepared);
}

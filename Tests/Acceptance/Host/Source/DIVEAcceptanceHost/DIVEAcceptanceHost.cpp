#include "Modules/ModuleManager.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
class FDIVEAcceptanceHostModule : public FDefaultGameModuleImpl
{
	virtual void StartupModule() override
	{
#if WITH_EDITOR
		if (FParse::Param(FCommandLine::Get(), TEXT("DIVEAcceptanceGenerate")))
			FModuleManager::LoadModuleChecked<IModuleInterface>(TEXT("DIVEAcceptanceHostEditor"));
#endif
	}
};
IMPLEMENT_PRIMARY_GAME_MODULE(FDIVEAcceptanceHostModule, DIVEAcceptanceHost, "DIVEAcceptanceHost");

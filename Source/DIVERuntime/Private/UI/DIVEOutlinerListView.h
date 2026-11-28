#pragma once
#include "Components/ListView.h"
#include "UI/DIVEOutlinerWidget.h"
#include "UObject/ConstructorHelpers.h"
#include "DIVEOutlinerListView.generated.h"
/** Managed virtualized list; its minimal Blueprint entry inherits the native row behavior. */
UCLASS(Transient)
class UDIVEOutlinerListView : public UListView
{
	GENERATED_BODY()
  public:
#if WITH_DEV_AUTOMATION_TESTS
	SListView<UObject *> *TestList() const
	{
		return GetMyListView();
	}
#endif
	UDIVEOutlinerListView(const FObjectInitializer &Init) : Super(Init)
	{
		static ConstructorHelpers::FClassFinder<UUserWidget> RowClass(
		    TEXT("/DeviceInteractiveViewExplorer/UI/WBP_DIVEOutlinerRow"));
		EntryWidgetClass = RowClass.Class;
		SetSelectionMode(ESelectionMode::None);
	}
};

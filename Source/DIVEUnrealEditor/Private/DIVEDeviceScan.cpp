#include "DIVEDeviceScan.h"
#include "DIVEAuthoringAnalysis.h"
#include "DIVEAnchorComponent.h"
#include "DIVEHierarchy.h"
#include "DIVEInspectableComponent.h"
#include "DIVEDeviceAction.h"
#include "DIVEPlayerComponent.h"
#include "DIVEMonitorSession.h"
#include "GameFramework/Actor.h"
#include "Misc/DataValidation.h"
FString FDIVEDeviceScanReport::ToLogString() const
{
	FString Output = FString::Printf(TEXT("DIVE Preview/Scan: %s (%d anchors)\n"), *DeviceName, AnchorCount);
	for (const auto &Message : Messages)
		Output += FString::Printf(TEXT("  [%s] %s\n"), *Message.Severity, *Message.Text);
	return Output;
}
FDIVEDeviceScanReport DIVEDeviceScan::ScanActor(AActor *Actor)
{
	FDIVEDeviceScanReport Report;
	auto *Device = Actor ? Actor->FindComponentByClass<UDIVEInspectableComponent>() : nullptr;
	TArray<UDIVEPlayerComponent *> Players;
	if (Actor)
		Actor->GetComponents(Players);
	if (!Device && Players.IsEmpty())
	{
		Report.Messages.Add({TEXT("Error"), TEXT("InvalidHost: select an actor with DIVEInspectable or DIVEPlayer")});
		return Report;
	}
	Report.DeviceName = Actor->GetPathName();
	TArray<UDIVEAnchorComponent *> Anchors;
	DIVE::CollectDeviceComponents(Actor, Anchors);
	Report.AnchorCount = Anchors.Num();
	FDataValidationContext Context;
	for (const auto *Player : Players)
		Player->IsDataValid(Context);
	const auto Sessions = UDIVEMonitorSession::ForDevice(Device);
	const auto Host = Sessions.Num() == 1 ? Sessions[0]->GetActionHost(Device) : FDIVEActionHostHandle();
	const auto Analysis = Device ? FDIVEAuthoringAnalysis::Analyze(Device, Context, Host) : FDIVEAuthoringAnalysis();
	if (!Host.IsSet())
		Report.Messages.Add(
		    {TEXT("Info"),
		     TEXT(
		         "No unique active monitor host: runtime availability is InvalidHost. Open inspection in PIE to preview effective primary/conditions with its real capabilities.")});
	for (const auto &Issue : Context.GetIssues())
	{
		FString Text = Issue.Message.ToString();
		if (Text.IsEmpty() && Issue.TokenizedMessage.IsValid())
			Text = Issue.TokenizedMessage->ToText().ToString();
		Report.Messages.Add({Issue.Severity == EMessageSeverity::Error     ? TEXT("Error")
		                     : Issue.Severity == EMessageSeverity::Warning ? TEXT("Warning")
		                                                                   : TEXT("Info"),
		                     Text});
	}
	for (const auto &Row : Analysis.Rows)
	{
		Report.Messages.Add(
		    {TEXT("Preview"),
		     FString::Printf(
		         TEXT(
		             "Binding=%s Pick=%s Action=%s PrimaryCandidate=%s Driven=%s Root=%s Payload=[%s] Holders=[%s] HeldBy=[%s] Reason=%s"),
		         *Row.BindingId.ToString(), *GetNameSafe(Row.Pick.Get()), *GetNameSafe(Row.Action.Get()),
		         Row.bPrimaryCandidate ? TEXT("yes") : TEXT("no"), *GetNameSafe(Row.Driven.Get()),
		         *GetNameSafe(Row.Root.Get()), *FString::Join(Row.Payload, TEXT(",")),
		         *FString::Join(Row.Holders, TEXT(",")), *FString::Join(Row.HeldBy, TEXT(",")),
		         *StaticEnum<EDIVEActionReason>()->GetNameStringByValue(int64(Row.Reason)))});
	}
	for (const auto &Row : Analysis.Rows)
		Report.Messages.Add(
		    {TEXT("Availability"),
		     FString::Printf(TEXT("Binding=%s Action=%s EffectivePrimary=%s Enabled=%s Reason=%s"),
		                     *Row.BindingId.ToString(), *GetNameSafe(Row.Action.Get()),
		                     Row.bEffectivePrimary ? TEXT("yes") : TEXT("no"),
		                     Row.Availability.bEnabled ? TEXT("yes") : TEXT("no"),
		                     *StaticEnum<EDIVEActionReason>()->GetNameStringByValue(int64(Row.Availability.Reason)))});
	return Report;
}

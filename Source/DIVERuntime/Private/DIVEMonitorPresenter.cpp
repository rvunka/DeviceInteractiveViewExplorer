// Copyright (c) 2026. All Rights Reserved.
#include "DIVEMonitorPresenter.h"
#include "DIVEPlayerComponent.h"
#include "DIVEMonitorSession.h"
#include "GameFramework/PlayerController.h"
#include "UI/DIVEContextMenuWidget.h"
#include "UI/DIVEOutlinerWidget.h"
#include "UI/DIVESessionChromeWidget.h"
#include "UI/DIVEValueReadoutWidget.h"
#include "Widgets/Layout/Anchors.h"
#include "Engine/LocalPlayer.h"
#include "Framework/Application/SlateApplication.h"
#include "Framework/Application/SlateUser.h"
void UDIVEMonitorPresenter::ShowSessionChrome()
{
	auto *Root = GetTypedOuter<UDIVEPlayerComponent>();
	if (!Root)
		return;
	if (!Root->bShowSessionChrome || !Root->bSessionPresentationActive)
	{
		return;
	}

	APlayerController *PlayerController = Root->GetLocalPlayerController();
	UDIVEMonitorSession *Subsystem = Root->GetSessionSubsystem();
	if (!PlayerController || !Subsystem || !Subsystem->IsSessionActive())
	{
		return;
	}

	if (!SessionChromeWidget)
	{
		TSubclassOf<UDIVESessionChromeWidget> WidgetClass = Root->SessionChromeWidgetClass;
		if (!*WidgetClass)
		{
			WidgetClass = UDIVESessionChromeWidget::StaticClass();
		}
		SessionChromeWidget = CreateWidget<UDIVESessionChromeWidget>(PlayerController, WidgetClass);
	}

	if (!SessionChromeWidget)
	{
		return;
	}

	SessionChromeWidget->SetPlayerOwner(Root);
	SessionChromeWidget->SetFeedback(FText::GetEmpty());
	SessionChromeWidget->SetStyle(Root->ChromeStyle);
	SessionChromeWidget->SetInteractionMode(Subsystem->GetInteractionMode());

	if (!SessionChromeWidget->IsInViewport())
	{
		SessionChromeWidget->AddToPlayerScreen(Root->ChromeViewportZOrder);
	}

	SessionChromeWidget->SetAnchorsInViewport(FAnchors(0.f, 0.f, 1.f, 1.f));
	SessionChromeWidget->SetAlignmentInViewport(FVector2D::ZeroVector);
	SessionChromeWidget->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
}

void UDIVEMonitorPresenter::ShowOutliner()
{
	auto *Root = GetTypedOuter<UDIVEPlayerComponent>();
	if (!Root)
		return;
	if (!Root->bSessionPresentationActive)
	{
		return;
	}

	APlayerController *PlayerController = Root->GetLocalPlayerController();
	UDIVEMonitorSession *Subsystem = Root->GetSessionSubsystem();
	if (!PlayerController || !Subsystem || !Subsystem->IsSessionActive())
	{
		return;
	}

	if (!OutlinerWidget)
	{
		OutlinerWidget = CreateWidget<UDIVEOutlinerWidget>(PlayerController, UDIVEOutlinerWidget::StaticClass());
	}

	if (!OutlinerWidget)
	{
		return;
	}

	if (!OutlinerWidget->IsInViewport())
	{
		OutlinerWidget->AddToPlayerScreen(Root->ChromeViewportZOrder + 1);
	}

	// Full viewport so the panel can sit in the corner. The root is not hit-testable;
	// only the panel child takes clicks, so Physical grab still receives the mouse.
	OutlinerWidget->SetAnchorsInViewport(FAnchors(0.f, 0.f, 1.f, 1.f));
	OutlinerWidget->SetAlignmentInViewport(FVector2D::ZeroVector);
	OutlinerWidget->SetStyle(Root->OutlinerStyle);
	OutlinerWidget->SetSession(Subsystem);
}

void UDIVEMonitorPresenter::HideOutliner()
{
	if (OutlinerWidget)
	{
		OutlinerWidget->SetSession(nullptr);
		OutlinerWidget->RemoveFromParent();
		OutlinerWidget->SetVisibility(ESlateVisibility::Collapsed);
	}
}

void UDIVEMonitorPresenter::HideSessionChrome()
{
	if (SessionChromeWidget)
	{
		SessionChromeWidget->RemoveFromParent();
		SessionChromeWidget->SetVisibility(ESlateVisibility::Collapsed);
	}
}

void UDIVEMonitorPresenter::UpdateSessionChromeMode(EDIVESessionInteractionMode NewMode)
{
	if (SessionChromeWidget && SessionChromeWidget->IsInViewport())
	{
		SessionChromeWidget->SetInteractionMode(NewMode);
	}
}

void UDIVEMonitorPresenter::EnsureValueReadoutWidget()
{
	auto *Root = GetTypedOuter<UDIVEPlayerComponent>();
	if (!Root)
		return;
	if (ValueReadoutWidget)
	{
		return;
	}

	APlayerController *PlayerController = Root->GetLocalPlayerController();
	if (!PlayerController)
	{
		return;
	}

	TSubclassOf<UDIVEValueReadoutWidget> WidgetClass = Root->ValueReadoutWidgetClass;
	if (!*WidgetClass)
	{
		WidgetClass = UDIVEValueReadoutWidget::StaticClass();
	}

	ValueReadoutWidget = CreateWidget<UDIVEValueReadoutWidget>(PlayerController, WidgetClass);
	if (ValueReadoutWidget && !ValueReadoutWidget->IsInViewport())
	{
		ValueReadoutWidget->SetVisibility(ESlateVisibility::Collapsed);
		ValueReadoutWidget->AddToPlayerScreen(Root->ValueReadoutZOrder);
	}
}

void UDIVEMonitorPresenter::HideValueReadout()
{
	if (ValueReadoutWidget)
	{
		ValueReadoutWidget->ClearReadout();
		ValueReadoutWidget->RemoveFromParent();
		ValueReadoutWidget = nullptr;
	}
}

void UDIVEMonitorPresenter::ShowContextMenu()
{
	auto *Root = GetTypedOuter<UDIVEPlayerComponent>();
	if (!Root)
		return;
	APlayerController *PlayerController = Root->GetLocalPlayerController();
	UDIVEMonitorSession *Subsystem = Root->GetSessionSubsystem();
	if (!PlayerController || !Subsystem)
	{
		return;
	}

	if (!ContextMenuWidget)
	{
		TSubclassOf<UDIVEContextMenuWidget> WidgetClass = Root->ContextMenuWidgetClass;
		if (!*WidgetClass)
		{
			WidgetClass = UDIVEContextMenuWidget::StaticClass();
		}
		ContextMenuWidget = CreateWidget<UDIVEContextMenuWidget>(PlayerController, WidgetClass);
		if (ContextMenuWidget)
		{
			ContextMenuWidget->OnEntrySelected.AddDynamic(Root, &UDIVEPlayerComponent::HandleContextMenuEntrySelected);
			ContextMenuWidget->OnDismissed.AddDynamic(Root, &UDIVEPlayerComponent::HandleContextMenuDismissed);
		}
	}

	if (!ContextMenuWidget)
	{
		return;
	}

	const bool AlreadyOpen = ContextMenuWidget->IsInViewport();
	if (!AlreadyOpen && FSlateApplication::IsInitialized())
		if (auto *Local = PlayerController->GetLocalPlayer())
			if (auto User = Local->GetSlateUser())
			{
				MenuFocusUser = User->GetUserIndex();
				PreMenuFocus = FSlateApplication::Get().GetUserFocusedWidget(MenuFocusUser);
			}

	ContextMenuWidget->SetStyle(Root->MenuStyle);
	ContextMenuWidget->SetEntries(Subsystem->GetContextMenuEntries());
	ContextMenuWidget->SetScreenPosition(Subsystem->GetContextMenuScreenPosition());

	if (!ContextMenuWidget->IsInViewport())
	{
		ContextMenuWidget->AddToPlayerScreen(Root->ViewportZOrder);
	}

	ContextMenuWidget->SetAnchorsInViewport(FAnchors(0.f, 0.f, 1.f, 1.f));
	ContextMenuWidget->SetAlignmentInViewport(FVector2D::ZeroVector);
	ContextMenuWidget->SetVisibility(ESlateVisibility::Visible);
	if (!AlreadyOpen)
		ContextMenuWidget->FocusInitialEntry();
}

void UDIVEMonitorPresenter::HideContextMenu()
{
	if (ContextMenuWidget)
	{
		auto *PC = ContextMenuWidget->GetOwningPlayer();
		const bool OwnedFocus =
		    PC && (ContextMenuWidget->HasUserFocus(PC) || ContextMenuWidget->HasUserFocusedDescendants(PC));
		ContextMenuWidget->RemoveFromParent();
		ContextMenuWidget->SetVisibility(ESlateVisibility::Collapsed);
		if (OwnedFocus && !bInputLeaseRevoked && FSlateApplication::IsInitialized())
		{
			if (auto Previous = PreMenuFocus.Pin())
				FSlateApplication::Get().SetUserFocus(MenuFocusUser, Previous);
			else
				FSlateApplication::Get().SetUserFocusToGameViewport(MenuFocusUser);
		}
	}
	PreMenuFocus.Reset();
}

void UDIVEMonitorPresenter::CapturePreSessionInputState(APlayerController *PlayerController)
{
	auto *Root = GetTypedOuter<UDIVEPlayerComponent>();
	if (!Root)
		return;
	if (!PlayerController || bHasPreservedInputState)
	{
		return;
	}

	bPreservedShowMouseCursor = PlayerController->bShowMouseCursor;
	bPreservedEnableClickEvents = PlayerController->bEnableClickEvents;
	bPreservedEnableMouseOverEvents = PlayerController->bEnableMouseOverEvents;
	InputLeaseToken = FGuid::NewGuid();
	CapturedRelease = Root->ReleaseInputLease;
	bLeaseIgnoresMove = Root->bIgnoreMoveInputInSession;
	bInputLeaseRevoked = false;

	bHasPreservedInputState = true;
}

void UDIVEMonitorPresenter::RestorePreSessionInputState(APlayerController *PlayerController)
{
	auto *Root = GetTypedOuter<UDIVEPlayerComponent>();
	if (!Root)
		return;
	if (!PlayerController || !bHasPreservedInputState)
	{
		return;
	}

	if (bSessionAppliedInputFlags)
	{
		PlayerController->SetIgnoreLookInput(false);
		if (bLeaseIgnoresMove)
		{
			PlayerController->SetIgnoreMoveInput(false);
		}

		bSessionAppliedInputFlags = false;
	}

	if (!bInputLeaseRevoked)
	{
		PlayerController->bEnableClickEvents = bPreservedEnableClickEvents;
		PlayerController->bEnableMouseOverEvents = bPreservedEnableMouseOverEvents;
		PlayerController->bShowMouseCursor = bPreservedShowMouseCursor;
	}
	const FGuid ReleasedToken = InputLeaseToken;
	const bool bShouldRestore = !bInputLeaseRevoked;
	InputLeaseToken.Invalidate();
	bHasPreservedInputState = false;
	const auto Release = CapturedRelease;
	CapturedRelease.Unbind();
	if (bShouldRestore && Release.IsBound())
		Release.Execute(ReleasedToken);
}

void UDIVEMonitorPresenter::ApplySessionInputMode(APlayerController *PlayerController)
{
	auto *Root = GetTypedOuter<UDIVEPlayerComponent>();
	if (!Root)
		return;
	if (!PlayerController)
	{
		return;
	}

	if (!bHasPreservedInputState || bInputLeaseRevoked || bAcquiringInputLease)
		return;
	// The broker may synchronously revoke the lease or end the session.
	if (!bSessionAppliedInputFlags && Root->AcquireInputLease.IsBound())
	{
		const FGuid Token = InputLeaseToken;
		TGuardValue<bool> Acquiring(bAcquiringInputLease, true);
		const bool bAccepted = Root->AcquireInputLease.Execute(Token);
		if (InputLeaseToken != Token || !bHasPreservedInputState || bInputLeaseRevoked)
			return;
		if (!bAccepted)
		{
			bInputLeaseRevoked = true;
			return;
		}
	}

	if (!bSessionAppliedInputFlags)
	{
		PlayerController->SetIgnoreLookInput(true);
		if (bLeaseIgnoresMove)
		{
			PlayerController->SetIgnoreMoveInput(true);
		}

		bSessionAppliedInputFlags = true;
	}

	MaintainSessionInputFlags(PlayerController);
}

void UDIVEMonitorPresenter::MaintainSessionInputFlags(APlayerController *PlayerController)
{
	auto *Root = GetTypedOuter<UDIVEPlayerComponent>();
	if (!Root)
		return;
	if (!PlayerController || bInputLeaseRevoked)
	{
		return;
	}

	PlayerController->bShowMouseCursor = Root->bShowMouseCursorInSession;
}

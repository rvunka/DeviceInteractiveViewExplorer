#pragma once
#include "CoreMinimal.h"
#include "DIVEActionReason.h"

namespace DIVEPresentationText
{
inline FText Reason(EDIVEActionReason Value)
{
	switch (Value)
	{
	case EDIVEActionReason::None:
		return FText::GetEmpty();
	case EDIVEActionReason::Busy:
		return NSLOCTEXT("DIVE", "ReasonBusy", "Деталь занята другой операцией");
	case EDIVEActionReason::BlockedByHolders:
		return NSLOCTEXT("DIVE", "ReasonHolders", "Сначала снимите удерживающие детали");
	case EDIVEActionReason::MissingBackend:
		return NSLOCTEXT("DIVE", "ReasonBackend", "Физический захват недоступен");
	case EDIVEActionReason::MissingRest:
		return NSLOCTEXT("DIVE", "ReasonRest", "Исходное положение детали не сохранено");
	case EDIVEActionReason::AlreadySeated:
		return NSLOCTEXT("DIVE", "ReasonSeated", "Деталь уже установлена");
	case EDIVEActionReason::AlreadyDemounted:
		return NSLOCTEXT("DIVE", "ReasonDemounted", "Деталь уже снята");
	case EDIVEActionReason::AmbiguousTarget:
		return NSLOCTEXT("DIVE", "ReasonAmbiguous", "Не удалось однозначно выбрать деталь");
	case EDIVEActionReason::TargetLost:
		return NSLOCTEXT("DIVE", "ReasonTarget", "Выбранная деталь больше недоступна");
	case EDIVEActionReason::DeviceLost:
		return NSLOCTEXT("DIVE", "ReasonDevice", "Устройство больше недоступно");
	case EDIVEActionReason::TopologyMismatch:
		return NSLOCTEXT("DIVE", "ReasonTopology", "Состав устройства изменился; требуется обновление");
	case EDIVEActionReason::CapabilityDenied:
		return NSLOCTEXT("DIVE", "ReasonCapability", "Нет разрешения на это действие");
	case EDIVEActionReason::LeaseDenied:
		return NSLOCTEXT("DIVE", "ReasonLeaseDenied", "Управление занято другим владельцем");
	case EDIVEActionReason::LeaseLost:
		return NSLOCTEXT("DIVE", "ReasonLeaseLost", "Управление передано другому владельцу");
	case EDIVEActionReason::UnsupportedProfile:
		return NSLOCTEXT("DIVE", "ReasonProfile", "Настройки детали не поддерживают действие");
	case EDIVEActionReason::ConditionFailed:
	case EDIVEActionReason::PreconditionFailed:
		return NSLOCTEXT("DIVE", "ReasonCondition", "Не выполнены условия действия");
	case EDIVEActionReason::StaleHandle:
		return NSLOCTEXT("DIVE", "ReasonStale", "Операция больше не актуальна");
	case EDIVEActionReason::HostLost:
	case EDIVEActionReason::InvalidHost:
		return NSLOCTEXT("DIVE", "ReasonHost", "Владелец управления недоступен");
	case EDIVEActionReason::Cancelled:
		return NSLOCTEXT("DIVE", "ReasonCancelled", "Действие отменено");
	case EDIVEActionReason::ReentrantCommand:
		return NSLOCTEXT("DIVE", "ReasonReentrant", "Дождитесь завершения текущей операции");
	default:
		return NSLOCTEXT("DIVE", "ReasonUnavailable", "Действие недоступно");
	}
}
} // namespace DIVEPresentationText

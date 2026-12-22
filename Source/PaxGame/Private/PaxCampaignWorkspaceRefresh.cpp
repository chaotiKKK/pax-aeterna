#include "PaxAppShellWidget.h"
#include "PaxGameAudioSubsystem.h"
#include "PaxUiMotion.h"
#include "Framework/Application/SlateApplication.h"

#include "Components/TextBlock.h"
#include "Components/ProgressBar.h"
#include "Blueprint/WidgetTree.h"
#include "PaxUiTheme.h"
#include "FPaxCampaign.h"
#include "FPaxCampaignAbilities.h"
#include "FPaxResearchCatalog.h"
#include "PaxCampaignDiplomacy.h"
#include "PaxCampaignSubsystem.h"
#include "PaxShellActionButton.h"
#include "PaxHullPanel.h"

TArray<int32> UPaxAppShellWidget::WorkspaceStructure() const
{
    TArray<int32> Key;
    const auto* Domain = Campaign ? Campaign->GetCampaign() : nullptr;
    if (!Domain || !Campaign->HasActiveGame()) { return Key; }
    const auto& State = Domain->GetState();
    const int32 Player = Campaign->GetPlayerEmpireId();
    Key.Append({Player, SelectedPlanetId, SelectedShipId, SelectedDesignId, SelectedDesignRevision});

    if (CurrentScreen == EPaxAppScreen::Shipyard)
    {
        Key.Append({bShipyardBuildView, InspectedPartId, static_cast<int32>(InspectedPartKind)});
        for (const auto& Design : State.Designs)
        {
            if (Design.OwnerEmpireId == Player) { Key.Append({Design.Id, Design.Revision}); }
        }
        Key.Add(INDEX_NONE);
        if (bShipyardBuildView)
        {
            Key.Add(Domain->GetShipyardMaxHullSlots(Player, SelectedPlanetId));
            for (const auto& Planet : State.Planets)
            {
                if (Planet.OwnerEmpireId == Player) { Key.Add(Planet.Id); }
            }
            Key.Add(INDEX_NONE);
            for (const auto& Ship : State.Ships)
            {
                if (Ship.OwnerEmpireId == Player && Ship.Hull > 0) { Key.Append({Ship.Id, Ship.DesignRevision}); }
            }
            Key.Add(INDEX_NONE);
            for (const auto& Job : State.Jobs)
            {
                if (Job.OwnerEmpireId == Player) { Key.Add(Job.Id); }
            }
        }
        else if (const auto* Empire = Domain->FindEmpire(Player))
        {
            for (const int32 Tech : Empire->CompletedTechIds) { Key.Add(Tech); }
        }
        return Key;
    }

    if (CurrentScreen == EPaxAppScreen::Fleet)
    {
        Key.Add(SelectedFleetNumber);
        Key.Append(FleetSelection);
        Key.Add(INDEX_NONE);
        if (const auto* Fleet = Domain->GetFleet(Player, SelectedFleetNumber))
        {
            Key.Add(static_cast<int32>(Fleet->Tactic));
            for (const int32 Id : Fleet->ShipIds) { Key.Add(Id); }
        }
        Key.Add(INDEX_NONE);
        for (const auto& Ship : State.Ships)
        {
            if (Ship.OwnerEmpireId == Player && Ship.Hull > 0)
            { Key.Append({Ship.Id, Ship.DesignId, Ship.DesignRevision, Ship.SystemId}); }
        }
        Key.Add(INDEX_NONE);
        if (const auto* Ship = Domain->FindShip(SelectedShipId); Ship && Ship->OwnerEmpireId == Player && Ship->Hull > 0)
        {
            Key.Append({Ship->BattleId, static_cast<int32>(Ship->Tactic)});
            for (const auto& Planet : State.Planets)
            {
                if (Planet.OwnerEmpireId == Player || (Planet.SystemId == Ship->SystemId && Planet.OwnerEmpireId == -1))
                { Key.Append({Planet.Id, Planet.OwnerEmpireId}); }
            }
        }
        return Key;
    }

    if (CurrentScreen == EPaxAppScreen::Empire)
    {
         for (const auto& Planet : State.Planets)
        {
            if (!Planet.bDestroyed) { Key.Append({Planet.Id, Planet.OwnerEmpireId}); }
        }
        Key.Add(INDEX_NONE);
        for (const auto& Ship : State.Ships)
        {
            if (Ship.Hull > 0) { Key.Append({Ship.Id, Ship.OwnerEmpireId, Ship.DesignId, Ship.DesignRevision}); }
        }
        Key.Add(INDEX_NONE);
        if (const auto* Empire = Domain->FindEmpire(Player))
        {
            for (const int32 Tech : Empire->CompletedTechIds) { Key.Add(Tech); }
        }
        Key.Add(INDEX_NONE);
        // Diplomacy changes rebuild the card and the chronicle; the gate refresh alone
        // cannot update the relation value, delta, reason and pending countdown.
        for (const auto& Relation : State.Relations)
        {
            Key.Append({Relation.EmpireA, Relation.EmpireB, static_cast<int32>(Relation.Level), Relation.Value,
                Relation.PendingFromEmpireId, Relation.PendingLevel, static_cast<int32>(Relation.LastChangeTick)});
        }
        // Decision events rebuild the event panel, the chronicle and the card availability.
        Key.Add(INDEX_NONE);
        for (const auto& Event : State.DecisionEvents)
        {
            Key.Append({Event.EventId, Event.ChosenOption});
        }
        return Key;
    }

    if (CurrentScreen == EPaxAppScreen::Battle)
    {
        for (const auto& Battle : State.Battles) { Key.Append({Battle.Id, Battle.bActive}); }
        const auto* Battle = Domain->FindBattle(SelectedBattleId);
        if (!Battle || !Battle->bActive) { return Key; }
        Key.Add(Domain->CommandBonusPercent(Player,Battle->Id));
        Key.Append(FleetSelection);
        Key.Add(INDEX_NONE);
        const auto* Selected=Domain->FindShip(SelectedShipId);
        const bool bValidSelection=Selected&&Selected->BattleId==Battle->Id&&Selected->Hull>0&&
            Selected->OwnerEmpireId==Player&&FleetSelection.Contains(SelectedShipId);
        if (bValidSelection)
        {
            Key.Append({Selected->bRetreating, Selected->EscortTargetShipId, static_cast<int32>(Selected->Tactic)});
        }
        Key.Add(INDEX_NONE);
        for (const int32 Id : Battle->ShipIds)
        {
            const auto* Ship=Domain->FindShip(Id);
            if (Ship&&Ship->BattleId==Battle->Id&&Ship->Hull>0)
            {
                const bool bEscort=bValidSelection&&FleetSelection.Num()==1&&State.Setup.EscortVersion==1&&
                    Ship->OwnerEmpireId==Player&&Ship->Id!=Selected->EscortTargetShipId&&Domain->CanCommand(MakeEscortCommand(Id)).Ok();
                Key.Append({Id, Ship->DesignId, Ship->DesignRevision, bEscort});
            }
        }
        return Key;
    }

    return {};
}

void UPaxAppShellWidget::BindWorkspaceGate(UPaxShellActionButton* Control, const FPaxCampaignCommand& Order,
    UTextBlock* Readout, const FString& AvailableHint, bool bWaitForNetwork, bool bFixedTarget, bool bHintWhenLocked)
{
    WorkspaceGates.Add({Control, Readout, Order, AvailableHint, bWaitForNetwork, bFixedTarget, bHintWhenLocked});
}

FString UPaxAppShellWidget::AbilityLockReason(const FPaxCampaign& Domain, int32 Player, int32 AbilityId,
    const FPaxCampaignResult& Result) const
{
    const auto* Definition = FPaxCampaignAbilityCatalog::Find(AbilityId);
    if (Definition && !Definition->RequiredStatKey.empty()
        && Domain.GetEffectiveStat(Player, Definition->RequiredStatKey) < Definition->RequiredValue)
    {
        const auto* Stat = FPaxResearchCatalog::StatByKey(Definition->RequiredStatKey);
        const FString Name = Stat ? FString(UTF8_TO_TCHAR(Stat->Name.c_str())) : FString(UTF8_TO_TCHAR(Definition->RequiredStatKey.c_str()));
        return FPaxLocalization::Format(TEXT("Benötigt Forschung: %s (Stufe %d)."), *Name, static_cast<int32>(Definition->RequiredValue));
    }
    return Availability(Result);
}

void UPaxAppShellWidget::RefreshDiplomacyCountdown(const FPaxCampaign& Domain)
{
    auto* Pending = DiplomacyPendingText.Get();
    if (!Pending || !Campaign) { return; }
    const int32 Player = Campaign->GetPlayerEmpireId();
    const FPaxCampaignEmpire* Rival = nullptr;
    for (const auto& Empire : Domain.GetState().Empires) { if (Empire.Id != Player) { Rival = &Empire; break; } }
    if (!Rival) { return; }
    const auto* Relation = Domain.FindRelation(Player, Rival->Id);
    if (!Relation || Relation->PendingFromEmpireId < 0) { return; }
    const auto* Sender = Domain.FindEmpire(Relation->PendingFromEmpireId);
    const uint64_t Now = Domain.GetState().Tick;
    const uint64_t Remaining = Relation->OfferExpiresTick > Now ? Relation->OfferExpiresTick - Now : 0;
    const int32 SecondsLeft = static_cast<int32>(FMath::Min<uint64>(Remaining, 999999ull) / 10);
    // OfferExpiresTick is not part of the workspace key; the open card updates this line twice a second.
    const FText Countdown = FText::FromString(FPaxLocalization::Format(TEXT("Offenes Angebot von %s: %s · läuft in %d s ab."),
        *(Sender ? FString(UTF8_TO_TCHAR(Sender->Race.Name.c_str())) : FString(TEXT("?"))),
        *PaxDiplomacy::LevelName(static_cast<EPaxCampaignRelation>(FMath::Clamp(Relation->PendingLevel, 0, 4))), SecondsLeft));
    if (!Pending->GetText().EqualTo(Countdown)) { Pending->SetText(Countdown); }
}

bool UPaxAppShellWidget::RefreshLiveWorkspace()
{
    if (CurrentScreen != WorkspaceGateScreen || !Campaign ||
        (CurrentScreen != EPaxAppScreen::Shipyard && CurrentScreen != EPaxAppScreen::Fleet
            && CurrentScreen != EPaxAppScreen::Empire && CurrentScreen != EPaxAppScreen::Battle))
    { return false; }
    const auto* Domain = Campaign->GetCampaign();
    if (!Domain || WorkspaceKey != WorkspaceStructure()) { return false; }
    if (CurrentScreen == EPaxAppScreen::Empire) { RefreshDiplomacyCountdown(*Domain); }

    for (const auto& Gate : WorkspaceGates)
    {
        auto* Control = Gate.Control.Get();
        if (!Control) { continue; }
        auto Order = Gate.Command;
        if (CurrentScreen == EPaxAppScreen::Empire && !Gate.bFixedTarget) { Order = AbilityCommand(Order.DefinitionId); }

        const auto Result = Domain->CanCommand(Order);
        const bool bPending = Gate.bWaitForNetwork && Campaign->IsCommandPending();
        const bool bEnabled = Result.Ok() && !bPending;
        if (Control->GetIsEnabled() != bEnabled)
        {
            Control->SetIsEnabled(bEnabled);
            if (Gate.bHintWhenLocked)
            {
                FPaxUiTheme::ApplyButton(Control, bEnabled
                    ? (Order.DefinitionId == static_cast<int32>(EPaxCampaignAbility::DeclareWar) ? EPaxUiTone::Danger : EPaxUiTone::Action)
                    : FPaxUiTheme::ToneForAction(TEXT("DiplomacyAction")));
            }
        }
        if (CurrentScreen==EPaxAppScreen::Battle && Control->Action==TEXT("Target"))
        {
            const auto* Source=Domain->FindShip(SelectedShipId);
            const bool bMarked=Source&&FleetSelection.Contains(SelectedShipId)&&Source->TargetShipId==Control->Id;
            if (Control->IsSelectionMarked()!=bMarked) { FPaxUiTheme::ApplyButton(Control,EPaxUiTone::Danger,bMarked); }
        }
        const FString Reason = bPending ? FPaxLocalization::Translate(TEXT("Warte auf den Host.")) :
            (Result.Ok() && !Gate.AvailableHint.IsEmpty() ? FPaxLocalization::Translate(Gate.AvailableHint) :
                (Gate.bHintWhenLocked && !Result.Ok() ? AbilityLockReason(*Domain, Campaign->GetPlayerEmpireId(), Order.DefinitionId, Result) : Availability(Result)));
        const FText Hint = FText::FromString(Reason);
        if (!Control->GetToolTipText().EqualTo(Hint)) { FPaxUiTheme::SetToolTipText(Control, Hint); }
        if (auto* Readout = Gate.Readout.Get())
        {
            const ESlateVisibility HintVisibility = bEnabled ? ESlateVisibility::Collapsed : ESlateVisibility::Visible;
            if (Gate.bHintWhenLocked && Readout->GetVisibility() != HintVisibility) { Readout->SetVisibility(HintVisibility); }
            if (!Readout->GetText().EqualTo(Hint)) { Readout->SetText(Hint); }
        }
    }

    if (CurrentScreen == EPaxAppScreen::Shipyard)
    {
        if (bShipyardBuildView) { RefreshShipyardJobTimes(); }
        else { RefreshDraftSummary(); }
    }
    if (CurrentScreen == EPaxAppScreen::Fleet)
    {
        if (const auto* Ship = Domain->FindShip(SelectedShipId))
        {
            if (auto* TextWidget = FleetVitals.Get())
            {
                const auto Text = FText::FromString(FPaxLocalization::Format(TEXT("Hülle %d/%d · Schild %d/%d"),
                    Ship->Hull, Ship->MaxHull, Ship->Shield, Ship->MaxShield));
                if (!TextWidget->GetText().EqualTo(Text)) { TextWidget->SetText(Text); }
            }
        }
        if (FleetAutoExploreButton) { RefreshAutoExploreButton(FleetAutoExploreButton.Get(), SelectedShipId); }
    }
    if (CurrentScreen==EPaxAppScreen::Battle) { RefreshBattleReadouts(*Domain); }
    return true;
}

void UPaxAppShellWidget::RememberFocusedRow(UWidget* Row)
{
    if (Row) { LastScreenFocus.Add(CurrentScreen, Row); }
}

void UPaxAppShellWidget::FocusCardOf(UWidget* Row)
{
    UPaxHullPanel* Card = nullptr;
    for (UWidget* Parent = Row ? Row->GetParent() : nullptr; Parent; Parent = Parent->GetParent())
    {
        if (auto* Panel = Cast<UPaxHullPanel>(Parent)) { Card = Panel; break; }
    }
    if (FocusContextCard.Get() == Card) { return; }
    if (auto* Previous = FocusContextCard.Get()) { Previous->SetFocusContext(false); }
    FocusContextCard = Card;
    if (Card) { Card->SetFocusContext(true); }
}

void UPaxAppShellWidget::EndMenuStagger()
{
    for (const TWeakObjectPtr<UWidget>& Entry : StaggerWidgets)
    {
        if (auto* Widget = Entry.Get()) { Widget->SetRenderOpacity(1.f); }
    }
    StaggerWidgets.Reset();
    StaggerAge = -1.f;
}

void UPaxAppShellWidget::BeginMenuStagger(UWidget* Surface)
{
    EndMenuStagger();
    // Only a painted, owned shell pays for the entrance. Tests and headless rebuilds
    // keep their fully settled frames; reduced motion already fails SurfaceMotionOn.
    if (!Surface || !SurfaceMotionOn()) { return; }
    TArray<UWidget*> Widgets;
    WidgetTree->GetAllWidgets(Widgets);
    for (UWidget* Widget : Widgets)
    {
        if (!Cast<UPaxShellActionButton>(Widget) || Widget->GetVisibility() == ESlateVisibility::Collapsed
            || Widget->GetVisibility() == ESlateVisibility::Hidden) { continue; }
        bool bInside = false;
        for (UWidget* Parent = Widget->GetParent(); Parent; Parent = Parent->GetParent())
        {
            if (Parent == Surface) { bInside = true; break; }
        }
        if (!bInside) { continue; }
        // Opacity is paint-only: the row never moves and stays clickable, so an early
        // click during the entrance is not swallowed by the animation.
        StaggerWidgets.Add(Widget);
        Widget->SetRenderOpacity(0.f);
    }
    if (StaggerWidgets.Num() > 0)
    {
        // Long lists compress the step instead of spending a second on the entrance.
        StaggerStep = PaxUiMotion::StaggerStepSeconds(StaggerWidgets.Num());
        StaggerAge = 0.f;
    }
}

void UPaxAppShellWidget::TickMenuStagger(float DeltaTime)
{
    if (StaggerAge < 0.f) { return; }
    StaggerAge += FMath::Max(0.f, DeltaTime);
    bool bComplete = true;
    for (int32 Index = 0; Index < StaggerWidgets.Num(); ++Index)
    {
        auto* Widget = StaggerWidgets[Index].Get();
        if (!Widget) { continue; }
        const float Alpha = PaxUiMotion::StaggerBlend(Index, StaggerAge, StaggerStep);
        Widget->SetRenderOpacity(Alpha);
        if (Alpha < 1.f) { bComplete = false; }
    }
    // StaggerBlend is already 1 for every row without motion, so completion is the
    // single exit: no second switch-off check can disagree with the painted result.
    if (bComplete) { EndMenuStagger(); }
}

void UPaxAppShellWidget::FadeWorkspace(UWidget* Surface, EPaxMotion Kind)
{
    if (auto* Previous = FadingWorkspace.Get()) { Previous->SetRenderOpacity(1.f); }
    FadingWorkspace.Reset();
    // Re-opening a surface that is still easing out takes it back immediately; the
    // out-tween must never leave a half-faded panel behind.
    if (ClosingSurface.Widget.Get() == Surface) { ClosingSurface.Cancel(); }
    FadeMotion = Kind;
    if (!Surface || !PaxUiMotion::MotionEnabled()) { return; }
    FadingWorkspace = Surface;
    FadeAge = 0.f;
    Surface->SetRenderOpacity(PaxUiMotion::TransitionFromOpacity(Kind));
}

bool UPaxAppShellWidget::IsRenderedOnScreen() const
{
    const TSharedPtr<SWidget> Cached = GetCachedWidget();
    if (!Cached.IsValid() || !FSlateApplicationBase::IsInitialized()) { return false; }
    return FSlateApplicationBase::Get().FindWidgetWindow(Cached.ToSharedRef()).IsValid();
}

bool UPaxAppShellWidget::SurfaceMotionOn() const
{
    if (!PaxUiMotion::MotionEnabled()) { return false; }
    const bool bOnScreen = GetOwningPlayer() != nullptr && IsRenderedOnScreen();
    return PaxUiMotion::SurfaceMotionActive(bOnScreen);
}

void UPaxAppShellWidget::CloseSurface(UWidget* Surface, EPaxMotion Kind, TFunction<void()> OnCollapsed)
{
    // A surface nobody can see has nothing to ease; only a painted, owned shell
    // spends the table duration before collapsing. Automation can force either branch.
    const bool bHadVisibleSurface = Surface && Surface->GetVisibility() != ESlateVisibility::Collapsed;
    if (!SurfaceMotionOn())
    {
        ClosingSurface.Cancel();
        if (bHadVisibleSurface)
        {
            Surface->SetRenderOpacity(1.f);
            Surface->SetVisibility(ESlateVisibility::Collapsed);
        }
        ++CloseCollapseCount;
        if (bHadVisibleSurface)
        {
            if (auto* Audio = UPaxGameAudioSubsystem::Get(this))
            {
                Audio->NotifyClose(TEXT("SurfaceClose"), static_cast<int32>(Kind));
            }
        }
        if (OnCollapsed) { OnCollapsed(); }
        return;
    }
    ClosingSurface.BeginClose(Surface, Kind, [this, Kind, bHadVisibleSurface, Collapsed = MoveTemp(OnCollapsed)]()
    {
        ++CloseCollapseCount;
        // FPaxSurfaceTween::Finish has already collapsed the widget when this runs.
        // Cue and collapse therefore share the same frame, never the initiating input.
        if (bHadVisibleSurface)
        {
            if (auto* Audio = UPaxGameAudioSubsystem::Get(this))
            {
                Audio->NotifyClose(TEXT("SurfaceClose"), static_cast<int32>(Kind));
            }
        }
        if (Collapsed) { Collapsed(); }
    });
}

void UPaxAppShellWidget::PaintOrderFlash(UTextBlock& Text, float AgeSeconds)
{
    const float Alpha = PaxUiMotion::OrderFlashAlpha(bOrderFlashAccepted, AgeSeconds);
    Text.SetColorAndOpacity(FSlateColor(FMath::Lerp(OrderFlashBaseColor,
        PaxUiMotion::OrderFlashTint(bOrderFlashAccepted, 1.f), Alpha)));
    Text.SetRenderScale(FVector2D(PaxUiMotion::OrderFlashScale(bOrderFlashAccepted, AgeSeconds)));
    Text.SetRenderTranslation(PaxUiMotion::OrderFlashOffset(bOrderFlashAccepted, AgeSeconds));
}

void UPaxAppShellWidget::EndOrderFlash()
{
    if (auto* Text = OrderFlashTarget.Get())
    {
        Text->SetColorAndOpacity(FSlateColor(OrderFlashBaseColor));
        Text->SetRenderScale(FVector2D(1.0));
        Text->SetRenderTranslation(FVector2D::ZeroVector);
    }
    OrderFlashAge = -1.f;
    OrderFlashTarget.Reset();
}

void UPaxAppShellWidget::FlashOrderResult(bool bAccepted)
{
    // A second result during a flash must start from the painted colour, never from the
    // tint the previous one left on the line.
    EndOrderFlash();
    OrderFlashAge = 0.f;
    bOrderFlashAccepted = bAccepted;
    OrderFlashTarget = StatusText;
    if (auto* Text = OrderFlashTarget.Get())
    {
        OrderFlashBaseColor = Text->GetColorAndOpacity().GetSpecifiedColor();
        // First frame immediately, so the flash starts on the same frame as the cue
        // instead of one tick later.
        PaintOrderFlash(*Text, 0.f);
    }
}

void UPaxAppShellWidget::TickOrderFlash(float DeltaTime)
{
    if (OrderFlashAge < 0.f) { return; }
    auto* Text = OrderFlashTarget.Get();
    // A closing or rebuilt line has nothing left to react to: drop the reaction instead
    // of painting a pulse, or a shake offset, onto a surface that is going away.
    if (!Text || Text->GetVisibility() == ESlateVisibility::Collapsed) { EndOrderFlash(); return; }
    OrderFlashAge += FMath::Max(0.f, DeltaTime);
    PaintOrderFlash(*Text, OrderFlashAge);
    if (OrderFlashAge >= PaxUiMotion::OrderFlashSeconds(bOrderFlashAccepted)) { EndOrderFlash(); }
}

void UPaxAppShellWidget::ShowProgress(UProgressBar* Bar, float Target)
{
    if (!Bar) { return; }
    Target = FMath::Clamp(Target, 0.f, 1.f);
    if (!FPaxUiTheme::MotionEnabled())
    {
        ProgressMotions.Remove(Bar);
        if (!FMath::IsNearlyEqual(Bar->GetPercent(), Target)) { Bar->SetPercent(Target); }
        return;
    }
    if (const auto* Motion = ProgressMotions.Find(Bar); Motion && FMath::IsNearlyEqual(Motion->Target, Target)) { return; }
    if (!FMath::IsNearlyEqual(Bar->GetPercent(), Target))
    { ProgressMotions.Add(Bar, {Bar->GetPercent(), Target, 0.f}); }
    else { ProgressMotions.Remove(Bar); }
}

void UPaxAppShellWidget::HideResourceFlyout()
{
    ResourceFlyoutAge = -1.f;
    if (ResourceFlyout) { ResourceFlyout->SetVisibility(ESlateVisibility::Collapsed); }
}

void UPaxAppShellWidget::TickMenuMotion(float DeltaTime)
{
    if ((!FadingWorkspace.IsValid() && ProgressMotions.IsEmpty() && OrderFlashAge < 0.f
        && ResourceFlyoutAge < 0.f && !ClosingSurface.IsActive() && StaggerAge < 0.f)
        || !FMath::IsFinite(DeltaTime)) { return; }
    const bool bMove = PaxUiMotion::MotionEnabled();
    const float Step = FMath::Max(0.f, DeltaTime);
    TickMenuStagger(Step);
    TickOrderFlash(Step);
    if (ResourceFlyoutAge >= 0.f)
    {
        ResourceFlyoutAge += Step;
        if (ResourceFlyoutAge >= ResourceFlyoutSeconds) { HideResourceFlyout(); }
    }
    ClosingSurface.Advance(Step);
    if (auto* Surface = FadingWorkspace.Get())
    {
        FadeAge += Step;
        const float Alpha = bMove ? PaxUiMotion::Blend(FadeMotion, FadeAge) : 1.f;
        Surface->SetRenderOpacity(FMath::Lerp(PaxUiMotion::TransitionFromOpacity(FadeMotion), 1.f, Alpha));
        if (Alpha >= 1.f) { FadingWorkspace.Reset(); }
    }
    for (auto It = ProgressMotions.CreateIterator(); It; ++It)
    {
        auto* Bar = It.Key().Get();
        auto& Motion = It.Value();
        const float Alpha = bMove ? FMath::Min((Motion.Age += Step) / .20f, 1.f) : 1.f;
        if (Bar) { Bar->SetPercent(FMath::InterpEaseOut(Motion.Start, Motion.Target, Alpha, 2.f)); }
        if (!Bar || Alpha >= 1.f) { It.RemoveCurrent(); }
    }
}

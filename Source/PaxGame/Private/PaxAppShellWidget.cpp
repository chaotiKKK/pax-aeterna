#include "PaxAppShellWidget.h"
#include "PaxHullPanel.h"
#include "PaxTacticalHudWidget.h"
#include "PaxCatalogPresentation.h"
#include "PaxCampaignSubsystem.h"
#include "PaxGalaxyMapActor.h"
#include "PaxGalaxyPlayerController.h"
#include "PaxHoloSystemWidget.h"
#include "PaxCampaignGoal.h"
#include "PaxHelpContent.h"
#include "PaxShellActionButton.h"
#include "PaxShipIdentity.h"
#include "PaxUiStyle.h"
#include "PaxUiTheme.h"
#include "PaxUiGlyph.h"
#include "PaxCursorWidget.h"
#include "PaxUpdateSubsystem.h"
#include "Misc/CoreDelegates.h"
#include "Misc/ScopeExit.h"
#include "PaxTextBlock.h"
#include "PaxChoiceRowWidget.h"
#include "PaxAstrolabeWidget.h"
#include "PaxGameUserSettings.h"
#include "PaxStartupGuard.h"
#include "PaxGameAudioSubsystem.h"
#include "FPaxCampaignAbilities.h"
#include "Blueprint/WidgetTree.h"
#include "Blueprint/WidgetBlueprintLibrary.h"
#include "Brushes/SlateColorBrush.h"
#include "Components/Border.h"
#include "Components/ButtonSlot.h"
#include "Components/ComboBoxString.h"
#include "Components/EditableTextBox.h"
#include "Components/EditableText.h"
#include "Components/MultiLineEditableText.h"
#include "Components/MultiLineEditableTextBox.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/Image.h"
#include "Components/Overlay.h"
#include "Components/OverlaySlot.h"
#include "Components/ProgressBar.h"
#include "Components/ScrollBox.h"
#include "Components/ScaleBox.h"
#include "Components/SizeBox.h"
#include "Components/Spacer.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Components/WidgetSwitcher.h"
#include "Components/WrapBox.h"
#include "Components/WrapBoxSlot.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "GameFramework/GameUserSettings.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Kismet/KismetSystemLibrary.h"
#include "InputCoreTypes.h"
#include "Input/Events.h"
#include "GameFramework/PlayerController.h"
#include "Framework/Application/SlateApplication.h"
#include "Widgets/SWindow.h"
#include "String/LexFromString.h"
#include <algorithm>

namespace
{
    FString Ui(const std::string& Value) { return UTF8_TO_TCHAR(Value.c_str()); }
    std::string Sim(const FString& Value) { return TCHAR_TO_UTF8(*Value); }
    FString Seconds(int32 Ticks) { return FString::Printf(TEXT("%.1f s"), Ticks * FPaxCampaign::TickSeconds); }
    FString SystemName(const FPaxCampaignState& State, int32 Id)
    {
        for (const auto& S : State.Systems) { if (S.Id == Id) { return Ui(S.Name); } }
        return FString::Printf(TEXT("System %d"), Id);
    }
    FString PlanetName(const FPaxCampaignState& State, const FPaxCampaignPlanet& P)
    {
        return FString::Printf(TEXT("%s %d"), *SystemName(State, P.SystemId), P.OrbitIndex + 1);
    }
    bool HasPlanetTelemetry(const FPaxCampaignPlanet& Planet, int32 EmpireId)
    {
        return Planet.OwnerEmpireId == EmpireId
            || (EmpireId >= 0 && EmpireId < 32 && (Planet.AnalysisMask & (1u << EmpireId)));
    }
    bool IsPlanetAssaultAction(FName Action)
    {
        return Action == TEXT("PlanetSiege") || Action == TEXT("PlanetLand") || Action == TEXT("PlanetWar")
            || Action == TEXT("PlanetOrbit") || Action == TEXT("PlanetBombard") || Action == TEXT("PlanetCease");
    }
    FString AutoBuildFocusLabel(int32 Focus)
    {
        switch (Focus)
        {
        case static_cast<int32>(EPaxColonyAutoBuildFocus::Energy): return TEXT("Energie");
        case static_cast<int32>(EPaxColonyAutoBuildFocus::Research): return TEXT("Forschung");
        case static_cast<int32>(EPaxColonyAutoBuildFocus::Industry): return TEXT("Industrie");
        case static_cast<int32>(EPaxColonyAutoBuildFocus::Housing): return TEXT("Wohnen");
        default: return TEXT("Ausgewogen");
        }
    }
    const TCHAR* SetupRaceLabel(int32 Basis)
    {
        const TCHAR* Names[]={TEXT("Terraner"),TEXT("Organische"),TEXT("Kristalline")};
        return Names[FMath::Clamp(Basis,0,2)];
    }
    const FPaxResearchRaceDefinition* SetupRaceProfile(int32 Basis)
    {
        const char* Keys[]={"terran","organisch","kristallin"};
        return FPaxResearchCatalog::RaceByKey(Keys[FMath::Clamp(Basis,0,2)]);
    }
    FString SetupRaceDescription(int32 Basis)
    {
        const auto* Profile=SetupRaceProfile(Basis);if (!Profile) {return FString();}
        FString Value=Ui(Profile->Description);
        if (!Profile->Profile.empty()) {Value+=TEXT("\n\n")+Ui(Profile->Profile);}
        for (const auto& Entry:Profile->Stats)
        {
            if (!ShowCatalogStat(Entry.StatId)) {continue;}
            const auto* Stat=FPaxResearchCatalog::Stat(Entry.StatId);if (!Stat) {continue;}
            const FString Amount=Stat->Kind==EPaxResearchStatKind::Flag?(Entry.Value?TEXT("Verfügbar"):TEXT("Nicht verfügbar"))
                :FString::Printf(TEXT("%lld%s"),static_cast<long long>(Entry.Value),Stat->Kind==EPaxResearchStatKind::Percent?TEXT(" %"):TEXT(""));
            Value+=TEXT("\n")+Ui(Stat->Name)+TEXT(": ")+Amount;
        }
        return Value;
    }
    FString EventName(EPaxCampaignEventKind Kind)
    {
        switch (Kind)
        {
        case EPaxCampaignEventKind::ResearchCompleted: return TEXT("Forschung abgeschlossen");
        case EPaxCampaignEventKind::BuildingCompleted: return TEXT("Gebäude fertig");
        case EPaxCampaignEventKind::ShipCompleted: return TEXT("Schiff fertig");
        case EPaxCampaignEventKind::RefitCompleted: return TEXT("Umrüstung fertig");
        case EPaxCampaignEventKind::Colonized: return TEXT("Kolonie gegründet");
        case EPaxCampaignEventKind::Arrived: return TEXT("Flotte angekommen");
        case EPaxCampaignEventKind::BattleStarted: return TEXT("Gefecht begonnen");
        case EPaxCampaignEventKind::BattleEnded: return TEXT("Gefecht beendet");
        case EPaxCampaignEventKind::ShipDestroyed: return TEXT("Schiff verloren");
        case EPaxCampaignEventKind::FlagshipLost: return TEXT("Kommandoschiff verloren");
        case EPaxCampaignEventKind::AbilityExecuted: return TEXT("Strategischer Befehl ausgeführt");
        case EPaxCampaignEventKind::AbilityFailed: return TEXT("Strategischer Befehl gescheitert");
        case EPaxCampaignEventKind::DiplomacyChanged: return TEXT("Diplomatischer Status geändert");
        case EPaxCampaignEventKind::JumpDetected: return TEXT("Fremden Sprung erkannt");
        case EPaxCampaignEventKind::CampaignGoalWarning: return TEXT("Partieziel in Reichweite");
        case EPaxCampaignEventKind::DecisionEventOpened: return TEXT("Ereignis: Entscheidung nötig");
        case EPaxCampaignEventKind::DecisionEventResolved: return TEXT("Ereignis entschieden");
        case EPaxCampaignEventKind::DiscoverySiteFound: return TEXT("Entdeckungsziel entdeckt");
        case EPaxCampaignEventKind::DiscoveryResolved: return TEXT("Entdeckungsziel entschieden");
        default: return TEXT("Ereignis");
        }
    }
    void Fill(UVerticalBoxSlot* Slot)
    {
        if (Slot) { Slot->SetSize(FSlateChildSize(ESlateSizeRule::Fill)); }
    }

    void SetVisibilityIfChanged(UWidget* Widget, ESlateVisibility Visibility)
    {
        if (Widget && Widget->GetVisibility() != Visibility) { Widget->SetVisibility(Visibility); }
    }

    void SetTextIfChanged(UTextBlock* Widget, const FString& RawCaption)
    {
        const FString Caption=FPaxLocalization::Translate(RawCaption);
        if (Widget && Widget->GetText().ToString() != Caption) { Widget->SetText(FText::FromString(Caption)); }
    }

    void SetNavigationStyle(UPaxShellActionButton* Widget, bool bSelected)
    {
        if (Widget && bSelected != Widget->IsSelectionMarked())
        { FPaxUiTheme::ApplyButton(Widget, EPaxUiTone::Navigation, bSelected); }
    }
}

TSharedRef<SWidget> UPaxAppShellWidget::RebuildWidget()
{
    SetIsFocusable(true);
    if (WidgetTree && !WidgetTree->RootWidget) { BuildShell(); }
    return Super::RebuildWidget();
}

void UPaxAppShellWidget::EnsureBuilt()
{
    SetIsFocusable(true);
    if (WidgetTree && !WidgetTree->RootWidget) { RebuildWidget(); }
}

bool UPaxAppShellWidget::IsFrontEndPresentationActive() const {return bStudioIntroActive||CurrentScreen<EPaxAppScreen::Galaxy;}

void UPaxAppShellWidget::SetTitleSceneVisible(bool bVisible)
{
    bTitleSceneVisible=bVisible;
    SetVisibilityIfChanged(TitleFallbackBackdrop,bVisible?ESlateVisibility::Collapsed:ESlateVisibility::HitTestInvisible);
}
bool UPaxAppShellWidget::IsStudioIntroActive() const {return bStudioIntroActive;}
bool UPaxAppShellWidget::EnsureFrontierScenarioEnabled(bool& bOutChanged, FString& OutError)
{
    bOutChanged = false;
    OutError.Reset();
    if (CurrentScreen != EPaxAppScreen::NewGame)
    {
        OutError = TEXT("Der Frontier-Schalter ist nur im New-Game-Menü verfügbar.");
        return false;
    }
    UPaxShellActionButton* Toggle = NewGameFrontierButton;
    if (!Toggle && WidgetTree) { Toggle = Cast<UPaxShellActionButton>(WidgetTree->FindWidget(TEXT("FrontierSetup"))); }
    const UTextBlock* Label = Toggle ? Cast<UTextBlock>(Toggle->GetContent()) : nullptr;
    if (!Toggle || !Label)
    {
        OutError = TEXT("Der Schalter für die Frontier-Kolonie fehlt im New-Game-Menü.");
        return false;
    }
    if (Label->GetText().ToString().Contains(TEXT("· An"))) { return true; }
    // Drive the same control the player uses; the handler captures the form
    // and rebuilds the page, so the caller must retry on the next frame.
    Toggle->OnClicked.Broadcast();
    bOutChanged = true;
    return true;
}
void UPaxAppShellWidget::SetDecisionEventsVersionForReplay(int32 Version)
{
    Setup.DecisionEventsVersion = FMath::Clamp(Version, 0, 1);
}
void UPaxAppShellWidget::SkipStudioIntro()
{
    bStudioIntroActive=false;
    if(StudioFrame){CloseSurface(StudioFrame,EPaxMotion::PanelClose);}
}
bool UPaxAppShellWidget::IsInspectorExpanded() const {return bInspectorExpanded;}
void UPaxAppShellWidget::SetInspectorExpanded(bool bExpanded)
{
    bInspectorExpanded=bExpanded;const bool Holo=HoloSystemWidget&&HoloSystemWidget->IsActiveSystem();
    if(InspectorFrame)
    {
        const bool bShow=bExpanded&&(!Holo||bShipInspector);
        if(bShow){InspectorFrame->SetVisibility(ESlateVisibility::Visible);}
        else{CloseSurface(InspectorFrame,EPaxMotion::PanelClose);}
    }
    if(Holo){HoloSystemWidget->SelectStar(bExpanded&&!bShipInspector);}
    if (bExpanded && CurrentScreen == EPaxAppScreen::Galaxy) { BuildGalaxy(); }
}
bool UPaxAppShellWidget::IsPointerOverControls(const FVector2D& DesktopPosition) const
{
    if(bStudioIntroActive||IsCampaignOutcomeOpen()||(ModalFrame&&ModalFrame->GetVisibility()!=ESlateVisibility::Collapsed)){return true;}
    if(HoloSystemWidget&&HoloSystemWidget->IsPointerOverControls(DesktopPosition)){return true;}
    if(WidgetTree)if(const auto* Tactical=Cast<UPaxTacticalHudWidget>(WidgetTree->FindWidget(TEXT("CampaignTacticalHud"))))
        if(Tactical->IsPointerOverControls(DesktopPosition))return true;
    if(!WidgetTree){return false;}TArray<UWidget*> Widgets;WidgetTree->GetAllWidgets(Widgets);
    for(UWidget* Widget:Widgets)
    {
        bool Shown=true;for(UWidget* Branch=Widget;Branch;Branch=Branch->GetParent())
        {if(!Branch->IsVisible()){Shown=false;break;}if(auto* Switch=Cast<UWidgetSwitcher>(Branch->GetParent());Switch&&Switch->GetActiveWidget()!=Branch){Shown=false;break;}}
        if(!Shown){continue;}
        if(auto* Choice=Cast<UComboBoxString>(Widget);Choice&&Choice->IsOpen()){return true;}
        const bool Interactive=Widget->IsA<UButton>()||Widget->IsA<UEditableTextBox>()||Widget->IsA<UComboBoxString>()||Widget->IsA<UScrollBox>()
            || Widget == InspectorFrame.Get() || Widget == PlanetDirectoryFrame.Get();
        if(Interactive&&Widget->GetCachedGeometry().IsUnderLocation(DesktopPosition)){return true;}
    }
    return false;
}
void UPaxAppShellWidget::CollectMapHudBounds(TArray<FBox2D>& OutBounds) const
{
    if(CurrentScreen!=EPaxAppScreen::Galaxy||IsFrontEndPresentationActive()||!WidgetTree
        ||(HoloSystemWidget&&HoloSystemWidget->IsActiveSystem())) {return;}
    const auto Append=[&](const UWidget* Widget)
    {
        bool bDisplayed=Widget!=nullptr;
        for(const UWidget* Branch=Widget;bDisplayed&&Branch;Branch=Branch->GetParent())
        {
            bDisplayed=Branch->IsVisible()&&Branch->GetRenderOpacity()>0.f;
            if(const auto* Switch=Cast<UWidgetSwitcher>(Branch->GetParent());Switch&&Switch->GetActiveWidget()!=Branch) {bDisplayed=false;}
        }
        if(!bDisplayed) {return;}
        const auto& Geometry=Widget->GetCachedGeometry();const FVector2D Extent=Geometry.GetLocalSize();
        if(Extent.X<=0.||Extent.Y<=0.) {return;}
        FBox2D Bounds(ForceInit);
        for(const FVector2D Corner:{FVector2D::ZeroVector,FVector2D(Extent.X,0),Extent,FVector2D(0,Extent.Y)})
        {Bounds+=Geometry.LocalToAbsolute(Corner);}
        OutBounds.Add(Bounds);
    };
    Append(WidgetTree->FindWidget(TEXT("ShellHeader")));Append(NavigationFrame);Append(EventRail);
    Append(OpeningGoalsFrame);Append(InspectorFrame);Append(PlanetDirectoryFrame);Append(FeedbackSize);
    Append(CurrentResearchBanner);Append(QuickJumpFooterHost);Append(HelpFooterHost);
    Append(FleetTray?FleetTray->GetParent():nullptr);
    if(const auto* Tactical=Cast<UPaxTacticalHudWidget>(WidgetTree->FindWidget(TEXT("CampaignTacticalHud"))))
    {Tactical->CollectVisibleHudBounds(OutBounds);}
}
FReply UPaxAppShellWidget::NativeOnPreviewMouseButtonDown(const FGeometry& Geometry,const FPointerEvent& Event)
{if(bStudioIntroActive){SkipStudioIntro();return FReply::Handled();}return Super::NativeOnPreviewMouseButtonDown(Geometry,Event);}

FReply UPaxAppShellWidget::NativeOnPreviewKeyDown(const FGeometry& Geometry, const FKeyEvent& KeyEvent)
{
    if (KeyEvent.GetKey()==EKeys::Escape && GamepadTextTarget.IsValid())
    {
        CloseGamepadTextEntry(false);
        return FReply::Handled();
    }
    if(bStudioIntroActive){if(!KeyEvent.IsRepeat()){SkipStudioIntro();}return FReply::Handled();}
    if (IsCampaignOutcomeOpen())
    {
        if (KeyEvent.GetKey() == EKeys::Escape && DismissCampaignOutcomeIfOpen()) { return FReply::Handled(); }
        return Super::NativeOnPreviewKeyDown(Geometry, KeyEvent);
    }
    if (KeyEvent.GetKey() == EKeys::F1 && !KeyEvent.IsRepeat() && !HasEditingInteraction())
    {
        ToggleHelp();
        return FReply::Handled();
    }
    if (KeyEvent.GetKey() == EKeys::K && KeyEvent.IsControlDown() && !KeyEvent.IsRepeat()
        && CurrentScreen >= EPaxAppScreen::Galaxy && Campaign && Campaign->HasActiveGame()
        && Campaign->IsNetworkSynchronized() && !IsGamepadModalOpen())
    { OpenQuickJump(); return FReply::Handled(); }
    if (KeyEvent.GetKey() == EKeys::Left && KeyEvent.IsAltDown() && !KeyEvent.IsRepeat()
        && !HasEditingInteraction() && NavigateWorkspaceBack())
    { return FReply::Handled(); }
    const bool bModalOpen = IsGamepadModalOpen();
    if (!bModalOpen && CurrentScreen == EPaxAppScreen::Empire && (FreePortSection || FrontierSection))
    {
        auto& Slate = FSlateApplication::Get();
        const EUINavigation Direction = Slate.GetNavigationDirectionFromKey(KeyEvent);
        if (Direction == EUINavigation::Up || Direction == EUINavigation::Down)
        {
            UPaxShellActionButton* const FrontierRows[] = {FrontierEvacuateButton, FrontierTradeButton,
                FrontierDefendButton, FrontierFocusButton};
            UPaxShellActionButton* const FreePortRows[] = {FreePortContractButton, FreePortEscortButton,
                FreePortBlockadeButton, FreePortFocusButton};
            UPaxShellActionButton* const* Groups[] = {FrontierRows, FreePortRows};
            const bool GroupOpen[] = {FrontierSection != nullptr, FreePortSection != nullptr};
            const auto Focus = Slate.GetUserFocusedWidget(KeyEvent.GetUserIndex());
            const int32 Step = Direction == EUINavigation::Down ? 1 : -1;
            for (int32 Group = 0; Group < UE_ARRAY_COUNT(Groups) && Focus; ++Group)
            {
                if (!GroupOpen[Group]) { continue; }
                UPaxShellActionButton* const* Rows = Groups[Group];
                for (int32 Index = 0; Index < 4; ++Index)
                {
                    if (!Rows[Index] || Rows[Index]->GetCachedWidget() != Focus) { continue; }
                    // A completed order can disable the focused row. Its next
                    // available neighbor may also be below the visible scroll area.
                    for (int32 Next = Index + Step; Next >= 0 && Next < 4; Next += Step)
                    {
                        auto* Target = Rows[Next];
                        if (!Target || !Target->GetIsEnabled() || !Target->IsVisible()) { continue; }
                        if (auto* Scroll = Scrolls.FindRef(CurrentScreen).Get()) { Scroll->ScrollWidgetIntoView(Target, false); }
                        return FReply::Handled().SetUserFocus(Target->TakeWidget(), EFocusCause::Navigation);
                    }
                    break;
                }
            }
        }
    }
    if (KeyEvent.GetKey() == EKeys::SpaceBar && CurrentScreen >= EPaxAppScreen::Galaxy
        && Campaign && Campaign->HasActiveGame() && Campaign->IsNetworkSynchronized()
        && !bModalOpen && !HasEditingInteraction())
    {
        if (!KeyEvent.IsRepeat()) { ToggleCampaignPause(); }
        return FReply::Handled();
    }
    if(!bModalOpen&&WidgetTree)
        if(auto* Tactical=Cast<UPaxTacticalHudWidget>(WidgetTree->FindWidget(TEXT("CampaignTacticalHud"))))
        {
            if(KeyEvent.GetKey()==EKeys::Escape&&Tactical->DismissTargetPicker())return FReply::Handled();
            if(!HasEditingInteraction()&&Tactical->HandleHotkey(KeyEvent))return FReply::Handled();
        }
    if (KeyEvent.GetKey() != EKeys::Escape) { return Super::NativeOnPreviewKeyDown(Geometry, KeyEvent); }
    if (bModalOpen)
    {
        CloseModal();
        return FReply::Handled();
    }
    if (bPlanetDirectoryOpen)
    {
        SetPlanetDirectoryOpen(false);
        return FReply::Handled().SetUserFocus(TakeWidget());
    }
    const bool CanResume = Campaign && Campaign->HasActiveGame() && Campaign->IsNetworkSynchronized();
    EPaxAppScreen Target = EPaxAppScreen::Title;
    if (CurrentScreen == EPaxAppScreen::Title && CanResume)
    {
        Target = ReturnScreen >= EPaxAppScreen::Galaxy ? ReturnScreen : EPaxAppScreen::Galaxy;
    }
    else if (CurrentScreen > EPaxAppScreen::Title && CurrentScreen < EPaxAppScreen::Galaxy
        && CurrentScreen != EPaxAppScreen::NewGame && CanResume && MenuReturnScreen >= EPaxAppScreen::Galaxy)
    {
        Target = MenuReturnScreen;
    }
    ShowScreen(Target);
    // ShowScreen has already restored viewport focus for strategy. A focus
    // request in this reply would otherwise put it back onto the UI root.
    return CurrentScreen >= EPaxAppScreen::Galaxy ? FReply::Handled()
        : FReply::Handled().SetUserFocus(TakeWidget());
}

bool UPaxAppShellWidget::HasEditingInteraction() const
{
    if(WidgetTree)if(const auto* Tactical=Cast<UPaxTacticalHudWidget>(WidgetTree->FindWidget(TEXT("CampaignTacticalHud"))))
        if(Tactical->HasEditingInteraction())return true;
    if (!WidgetTree) { return false; }
    TArray<UWidget*> Widgets;
    WidgetTree->GetAllWidgets(Widgets);
    for (UWidget* Widget : Widgets)
    {
        bool bDisplayed = true;
        for (UWidget* Branch = Widget; Branch; Branch = Branch->GetParent())
        {
            if (!Branch->IsVisible()) { bDisplayed = false; break; }
            const auto* Switcher = Cast<UWidgetSwitcher>(Branch->GetParent());
            if (Switcher && Switcher->GetActiveWidget() != Branch) { bDisplayed = false; break; }
        }
        if (!bDisplayed) { continue; }
        if (const auto* Choice = Cast<UComboBoxString>(Widget); Choice && Choice->IsOpen()) { return true; }
        const bool bEditable = Widget->IsA<UEditableTextBox>() || Widget->IsA<UEditableText>()
            || Widget->IsA<UMultiLineEditableText>() || Widget->IsA<UMultiLineEditableTextBox>();
        if (bEditable && (Widget->HasAnyUserFocus() || Widget->HasFocusedDescendants())) { return true; }
    }
    return false;
}

bool UPaxAppShellWidget::IsNavigationButton(const UWidget* Widget) const
{
    if (!Widget) { return false; }
    if (Widget == WorkspaceBackNav || Widget == SystemMapNav || Widget == PlanetDirectoryNav) { return true; }
    for (const auto& Entry : NavigationButtons)
    {
        if (Entry.Value == Widget) { return true; }
    }
    return false;
}

FReply UPaxAppShellWidget::NativeOnFocusReceived(const FGeometry& Geometry,const FFocusEvent& InFocusEvent)
{
    // A rail click changes the page and UMG then hands focus back to the shell
    // root. Put it on the row the pointer actually used, so the ordinary D-pad
    // path continues from that workspace instead of dead-ending on the root.
    if (UWidget* Target = PointerFocusTarget.Get())
    {
        PointerFocusTarget.Reset();
        // The galaxy map, system map and planet directory deliberately hand
        // focus to the world viewport. The other workspace rows keep the D-pad
        // path on the rail the player touched.
        bool bMapFocus = Target==WorkspaceBackNav||Target==SystemMapNav||Target==PlanetDirectoryNav;
        for (const auto& Entry : NavigationButtons)
        {
            if (Entry.Value==Target && Entry.Key==static_cast<int32>(EPaxAppScreen::Galaxy)) { bMapFocus=true; }
        }
        if (!bMapFocus && IsNavigationButton(Target) && Target->IsVisible() && Target->GetCachedWidget().IsValid())
        {
            return FReply::Handled().SetUserFocus(Target->TakeWidget(),EFocusCause::Mouse);
        }
    }
    return Super::NativeOnFocusReceived(Geometry,InFocusEvent);
}

void UPaxAppShellWidget::FocusStrategyInput()
{
    if (!FSlateApplication::IsInitialized()) { return; }
    FSlateApplication& App = FSlateApplication::Get();
    if (GetOwningPlayer() && IsInViewport() && App.GetGameViewport().IsValid())
    {
        App.ClearKeyboardFocus();
        UWidgetBlueprintLibrary::SetFocusToGameViewport();
    }
    else if (HasAnyUserFocus() || HasFocusedDescendants())
    {
        // Virtual-window fixtures have no game viewport. Keep focus on the
        // visible shell, never on a button in the inactive switcher page.
        App.ClearKeyboardFocus();
        App.SetKeyboardFocus(TakeWidget());
    }
}

void UPaxAppShellWidget::ToggleCampaignPause()
{
    if (!Campaign || !Campaign->HasActiveGame() || !Campaign->IsNetworkSynchronized()) { return; }
    if (Campaign->HasEnded())
    {
        bOutcomeDismissed = false;
        RefreshCampaignOutcomeOverlay();
        return;
    }
    const bool bPause = !Campaign->IsPaused();
    if (auto* PC = Cast<APaxGalaxyPlayerController>(GetOwningPlayer())) { PC->RequestCampaignPause(bPause); }
    else if (!Campaign->IsNetworkClient()) { Campaign->SetAuthorityPause(bPause); }
    RefreshHeader();
}

void UPaxAppShellWidget::BindCampaign(UPaxCampaignSubsystem* InCampaign)
{
    if (Campaign != InCampaign)
    {
        GalaxyViewGeneration = MAX_uint64;
        WorkspaceHistory.Reset();
        bPlanetDirectoryOpen = false;
        PlanetDirectoryKey.Reset();
        LastResearchGoalQueueSize = 0;
        bResearchGoalCompletionSuggestion = false;
        ObservedResearchGoalId = 0;
        ResearchGoalOutcomeNotice.Empty();
        QuickJumpEntries.Reset(); QuickJumpInput=nullptr; QuickJumpResults=nullptr; QuickJumpCount=nullptr; QuickJumpFeedback=nullptr;
        bResearchBannerKeyValid=false; ResearchBannerPulseKey.Reset(); ResearchBannerPulseAge=10.f; bResearchBannerPulseActive=false;
        TransferPathInput.Reset();
        SaveTransferPath.Empty();
        PendingImportPath.Empty();
    }
    if (Campaign)
    {
        Campaign->OnCampaignChanged.RemoveAll(this);
        Campaign->OnCampaignReplaced.RemoveAll(this);
        Campaign->OnClockChanged.RemoveAll(this);
    }
    Campaign = InCampaign;
    if (Campaign)
    {
        Campaign->OnCampaignChanged.AddUObject(this, &UPaxAppShellWidget::HandleCampaignChanged);
        Campaign->OnCampaignReplaced.AddUObject(this, &UPaxAppShellWidget::HandleCampaignReplaced);
        Campaign->OnClockChanged.AddUObject(this, &UPaxAppShellWidget::HandleClockChanged);
        Campaign->SetMenuPaused(CurrentScreen < EPaxAppScreen::Galaxy);
    }
    EnsureBuilt();
    if(WidgetTree)if(auto* Tactical=Cast<UPaxTacticalHudWidget>(WidgetTree->FindWidget(TEXT("CampaignTacticalHud"))))Tactical->SetContext(this,Campaign);
    PickDefaults();
    PrimeFeedbackCursor();
    Refresh();
}

void UPaxAppShellWidget::NativeDestruct()
{
    CancelPendingScreenSwitch();
    YardJobToReveal.Reset();
    BuildingOfferToReveal.Reset();
    if (Campaign)
    {
        Campaign->OnCampaignChanged.RemoveAll(this);
        Campaign->OnCampaignReplaced.RemoveAll(this);
        Campaign->OnClockChanged.RemoveAll(this);
        Campaign->SetMenuPaused(false);
    }
    Super::NativeDestruct();
}

void UPaxAppShellWidget::ResolveHostLayout()
{
    FVector2D Size = GetCachedGeometry().GetLocalSize();
    if (Size.X <= 100.f && FSlateApplication::IsInitialized())
    {
        const TSharedPtr<SWidget> SlateWidget = GetCachedWidget();
        if (SlateWidget.IsValid())
        {
            if (const TSharedPtr<SWindow> HostWindow = FSlateApplication::Get().FindWidgetWindow(SlateWidget.ToSharedRef()))
            {
                const float AppScale = FMath::Max(FSlateApplication::Get().GetApplicationScale(), .01f);
                Size = HostWindow->GetSizeInScreen() / AppScale;
            }
        }
    }
    if (Size.X > 100.f && Size.Y > 100.f && !Size.Equals(LastLayoutSize, 1.f))
    {
        // Resolve density before a page is built and faded in. Otherwise the first
        // tick can collapse compact-only copy mid-fade and move the focused field.
        UpdateCompactLayout(Size);
    }
}

void UPaxAppShellWidget::NativeTick(const FGeometry& Geometry, float DeltaTime)
{
    Super::NativeTick(Geometry, DeltaTime);
    FPaxStartupGuard::MarkReady();
    TickResearchBannerPulse(DeltaTime);
    LastTickGeometry = Geometry;
    if (bMenuNavigationDirty) { ConfigureMenuNavigation(); bMenuNavigationDirty = false; }
    RefreshDecisionEventCardBounds();
    TickFocusLanguage();
    TickFocusReveal();
    TickScrollFades();
    TickInputBuffer();
    ON_SCOPE_EXIT { TickMenuMotion(DeltaTime); };
    if(bStudioIntroActive&&StudioFrame&&StudioFrame->IsVisible()
        &&Geometry.GetLocalSize().X>100.f&&Geometry.GetLocalSize().Y>100.f)
    {
        // The first arranged UI tick may include a slow cold load. Start the
        // presentation here, then count subsequent visible UI frame deltas.
        if(!bStudioVisibleTickStarted){bStudioVisibleTickStarted=true;}
        else if(FMath::IsFinite(DeltaTime)&&DeltaTime>0.f)
        {
            StudioElapsed=FMath::Min(3.f,StudioElapsed+DeltaTime);
            if(StudioElapsed>=3.f){SkipStudioIntro();}
        }
    }
    if(Geometry.GetLocalSize().X>100&&!Geometry.GetLocalSize().Equals(LastLayoutSize,1.f)){UpdateCompactLayout(Geometry.GetLocalSize());}
    if (auto* Tactical = Cast<UPaxTacticalHudWidget>(WidgetTree ? WidgetTree->FindWidget(TEXT("CampaignTacticalHud")) : nullptr))
    {
        const float Scale = GEngine && UPaxGameUserSettings::GetPaxSettings() ? UPaxGameUserSettings::GetPaxSettings()->GetTextScale() : 1.f;
        const FVector2D Size = Geometry.GetLocalSize();
        Tactical->ApplyOverlayLayout(Size.X, Size.Y, Scale);
    }
    RefreshMenuCardBounds();
    MaybeOpenDecisionEventCard();
    if (CurrentScreen == EPaxAppScreen::Title)
    {
        EnsureUpdateCheck();
        RefreshUpdateUi();
    }
    if (CurrentScreen == EPaxAppScreen::Galaxy)
    {
        RefreshRoutePanel();
    }
    if (CurrentScreen == EPaxAppScreen::Galaxy && GalaxyStandardContent && HoloSystemWidget)
    {
        const bool Holo=HoloSystemWidget->IsActiveSystem();const bool ShipContext=bShipInspector&&!HoloSystemWidget->IsStarSelected();
        SetVisibilityIfChanged(GalaxyStandardContent, Holo && !ShipContext ? ESlateVisibility::Collapsed : ESlateVisibility::SelfHitTestInvisible);
        SetVisibilityIfChanged(InspectorFrame, bInspectorExpanded && (!Holo || ShipContext) ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
    }
    PageAge += DeltaTime;
    if (bPageDirty && PageAge >= .5f)
    {
        if (RefreshLiveWorkspace()) { bPageDirty = false; PageAge = 0.f; return; }
        if (GetOwningPlayer() && GetOwningPlayer()->IsInputKeyDown(EKeys::LeftMouseButton)) { return; }
        if (CurrentScreen >= EPaxAppScreen::Galaxy)
        {
            TArray<UWidget*> Controls;
            WidgetTree->GetAllWidgets(Controls);
            for (const UWidget* Widget : Controls)
            {
                if (const auto* Button = Cast<UButton>(Widget); Button && Button->IsPressed()) { return; }
                if (const auto* Choice = Cast<UComboBoxString>(Widget); Choice && Choice->IsOpen()) { return; }
            }
        }
        if ((CurrentScreen == EPaxAppScreen::Shipyard && DesignNameInput && DesignNameInput->HasKeyboardFocus())
            || (CurrentScreen == EPaxAppScreen::Multiplayer && AddressInput && AddressInput->HasKeyboardFocus())) { return; }
        if (CurrentScreen==EPaxAppScreen::Empire&&AbilityAmountInput&&AbilityAmountInput->HasKeyboardFocus()) {return;}
        if (CurrentScreen==EPaxAppScreen::Empire)
        {
            bool Open=false;
            for (UComboBoxString* Choice:{AbilityPlanetChoice.Get(),AbilityShipChoice.Get(),AbilitySourceChoice.Get(),AbilityEmpireChoice.Get(),AbilityTechChoice.Get()}) {Open|=Choice&&Choice->IsOpen();}
            if (Open) {return;}
        }
        bPageDirty = false;
        PageAge = 0;
        if (CurrentScreen == EPaxAppScreen::Planet) { RefreshPlanetInspector(); }
        else { RefreshPage(); }
    }
}

void UPaxAppShellWidget::HandleCampaignChanged()
{
    CollectFeedbackEvents();
    bPageDirty = true;
    RefreshHeader();
    RefreshSalvage();
    RefreshDiscovery();
    if (Campaign && Campaign->IsNetworkClient() && !Campaign->IsCommandPending() && !Campaign->GetLastError().IsEmpty())
    {
        LastShellFeedback = Campaign->GetLastError();
        StatusText->SetText(FText::FromString(LastShellFeedback));
        FPaxUiTheme::SetToolTipText(StatusText, FText::FromString(LastShellFeedback));
    }
    MaybeOpenDecisionEventCard();
}
void UPaxAppShellWidget::HandleClockChanged()
{
    RefreshHeader();
    if (CurrentScreen == EPaxAppScreen::Galaxy)
    {
        RefreshGalaxyOrderActions();
        RefreshRoutePanel();
        if (GalaxyView && OpeningGoalsFrame && OpeningGoalsFrame->IsVisible())
        { BuildOpeningGoals(GalaxyView); }
    }
    if (CurrentScreen == EPaxAppScreen::Empire) { RefreshFrontierPanel(); RefreshFreePortPanel(); RefreshDecisionEventPanel(); RefreshAiBorderPanel(); }
    if (SalvageContextSystem > 0) { RefreshSalvage(); }
    if (CurrentScreen == EPaxAppScreen::Galaxy) { RefreshDiscovery(); }
    if (CurrentScreen == EPaxAppScreen::Fleet && FleetOrderReadout.IsValid() && Campaign)
    {
        if (const auto* Ship = Campaign->GetCampaign()->FindShip(SelectedShipId))
        { SetTextIfChanged(FleetOrderReadout.Get(), DescribeShipOrder(*Ship)); }
    }
    if (CurrentScreen == EPaxAppScreen::Fleet && FleetAutoExploreButton)
    {
        RefreshAutoExploreButton(FleetAutoExploreButton.Get(), SelectedShipId);
    }
    if (CurrentScreen == EPaxAppScreen::Shipyard && bShipyardBuildView) { RefreshShipyardJobTimes(); }
    // Clock updates for fixed decision pages only touch live readouts. The
    // selected planet and research tree already have retained refresh paths.
    if (CurrentScreen == EPaxAppScreen::Planet || CurrentScreen == EPaxAppScreen::Research
        || (Campaign && !Campaign->IsPaused() && (CurrentScreen == EPaxAppScreen::Battle
            || CurrentScreen == EPaxAppScreen::Shipyard || CurrentScreen == EPaxAppScreen::Fleet || CurrentScreen == EPaxAppScreen::Empire)))
    {
        bPageDirty = true;
    }
}
void UPaxAppShellWidget::HandleCampaignReplaced()
{
    bPlanningPauseActive = false;
    bDecisionModalOpen = false; DecisionModalEventId = 0;
    DecisionEventScrollSize = nullptr; DecisionEventScrollCap = -1.f; DecisionEventScrollOwner.Reset();
    WorkspaceHistory.Reset();
    SetPlanetDirectoryOpen(false);
    PlanetDirectoryKey.Reset();
    bOpeningGoalsCollapsed=false;
    bOpeningGoalsChainFinished=false;
    bShipInspector=false;bInspectorExpanded=false;
    SelectedPlanetId = SelectedSystemId = SelectedShipId = SelectedDesignId = SelectedBattleId = 0;
    SelectedDesignRevision = 0;
    Draft = FPaxCampaignDesign();
    Draft.Name = "Spitze I";
    Draft.ModuleIds = {1};
    DesignNameInput = nullptr;
    bResearchBuilt = false; ResearchSignature = 0; SelectedResearchId = 0; ResearchFilter = {};
    LastResearchGoalQueueSize = 0; bResearchGoalCompletionSuggestion = false;
    ObservedResearchGoalId = 0; ResearchGoalOutcomeNotice.Empty();
    QuickJumpEntries.Reset(); QuickJumpInput=nullptr; QuickJumpResults=nullptr; QuickJumpCount=nullptr; QuickJumpFeedback=nullptr;
    bResearchBannerKeyValid=false; ResearchBannerPulseKey.Reset(); ResearchBannerPulseAge=10.f; bResearchBannerPulseActive=false;
    bHasPreviousResourceStock = false; PreviousResourceEmpire = -1; HideResourceFlyout();
    FleetSelection.Reset(); SelectedFleetNumber = 0;
    bFleetGroupAssignmentArmed = false;
    bShipyardBuildView = false;
    PartsPage=0;PartsFilter=0;
    InspectedBuildingId=InspectedPartId=0;
    bHasComparisonBase=bHasPreservedWorkingDraft=false;
    SelectionOrderSignature=MAX_uint64;CachedSelectionOrder.Empty();
    PrimeFeedbackCursor();
    LastOrderFeedback.Empty(); LastShellFeedback.Empty();
    if (StatusText) { StatusText->SetText(FText::FromString(TEXT("Bereit."))); FPaxUiTheme::SetToolTipText(StatusText, FText::FromString(TEXT("Bereit."))); }
    AbilityPlanetId=AbilityShipId=AbilitySourceId=AbilityTechId=0;AbilityEmpireId=-1;AbilityAmountInput=nullptr;
    PickDefaults();
    OnDraftDesignChanged.Broadcast();
    Refresh();
    if (Campaign && Campaign->IsNetworkClient() && Campaign->HasActiveGame() && CurrentScreen == EPaxAppScreen::Multiplayer)
    {
        ShowScreen(EPaxAppScreen::Galaxy);
    }
}

float UPaxAppShellWidget::GetBattleViewportRightInsetFraction() const
{
    // BuildBattle uses the same two widths. The extra gutter keeps the outermost
    // hull pixel out of the projected scrollbar/rim at the panel's left edge;
    // without it an adaptive fit can end exactly on the painted border.
    const float PanelWidth=(bCompactViewport?264.f:300.f)+16.f;
    return FMath::Clamp(PanelWidth/FMath::Max(1.f,static_cast<float>(LastLayoutSize.X)),.12f,.30f);
}

float UPaxAppShellWidget::GetBattleViewportLeftInsetFraction() const
{
    // The full-height navigation rail is part of the battle chrome. The camera
    // must reserve it as well, otherwise the left side of a fitted fleet can
    // disappear beneath the rail while the right edge is already protected.
    const float RailWidth=(bCompactViewport?64.f:88.f)+20.f;
    return FMath::Clamp(RailWidth/FMath::Max(1.f,static_cast<float>(LastLayoutSize.X)),.04f,.12f);
}

bool UPaxAppShellWidget::AllowsMapInput() const
{
    return !bStudioIntroActive && !IsCampaignOutcomeOpen()
        && !IsGamepadModalOpen()
        && (CurrentScreen == EPaxAppScreen::Galaxy || CurrentScreen == EPaxAppScreen::Planet
            || CurrentScreen == EPaxAppScreen::Fleet);
}

bool UPaxAppShellWidget::AllowsOrderInput() const
{
    return !bStudioIntroActive && !IsCampaignOutcomeOpen()
        && !IsGamepadModalOpen()
        && (CurrentScreen == EPaxAppScreen::Galaxy || CurrentScreen == EPaxAppScreen::Planet
            || CurrentScreen == EPaxAppScreen::Fleet || CurrentScreen == EPaxAppScreen::Battle);
}

void UPaxAppShellWidget::CancelPendingScreenSwitch()
{
    if (!bScreenSwitchPending) { return; }
    bScreenSwitchPending = false;
    if (ScreenSwitchFrameHandle.IsValid())
    {
        FCoreDelegates::OnBeginFrame.Remove(ScreenSwitchFrameHandle);
        ScreenSwitchFrameHandle.Reset();
        // The close tween has already released the collapsed body.
        if (UWidget* Outgoing = Bodies.FindRef(CurrentScreen))
        {
            Outgoing->SetVisibility(ScreenSwitchRestoreVisibility);
        }
    }
    else
    {
        ClosingSurface.Cancel();
    }
    if (Pages) { Pages->SetVisibility(ESlateVisibility::Visible); }
}

void UPaxAppShellWidget::CommitPendingScreenSwitch()
{
    if (!ScreenSwitchFrameHandle.IsValid()) { return; }
    const EPaxAppScreen Screen = PendingScreen;
    CancelPendingScreenSwitch();
    const TGuardValue<bool> Committing(bCommittingScreenSwitch, true);
    ShowScreen(Screen);
}

void UPaxAppShellWidget::ShowScreen(EPaxAppScreen Screen)
{
    EnsureBuilt();
    ResolveHostLayout();
    // Leaving a completed report is a report close, not merely a generic back
    // click. The state is reset here so opening the same report again announces a
    // fresh open interaction.
    if(CurrentScreen==EPaxAppScreen::Battle&&Screen!=EPaxAppScreen::Battle) {CloseBattleReport();}
    if (Screen != EPaxAppScreen::Planet) { YardJobToReveal.Reset(); BuildingOfferToReveal.Reset(); }
    if (bScreenSwitchPending)
    {
        if (Screen == CurrentScreen)
        {
            CancelPendingScreenSwitch();
        }
        else { PendingScreen = Screen; return; }
    }
    if (CurrentScreen != Screen && !bRestoringWorkspace && !bCommittingScreenSwitch && SurfaceMotionOn())
    {
        if (UWidget* Outgoing = Bodies.FindRef(CurrentScreen))
        {
            bScreenSwitchPending = true;
            PendingScreen = Screen;
            ScreenSwitchRestoreVisibility = Outgoing->GetVisibility();
            CloseSurface(Outgoing, EPaxMotion::TabClose, [this]()
            {
                // NativeTick can finish the close during Slate paint. Publish the
                // new page and camera before the next world tick and Slate prepass.
                ScreenSwitchFrameHandle = FCoreDelegates::OnBeginFrame.AddUObject(
                    this, &UPaxAppShellWidget::CommitPendingScreenSwitch);
            });
            if (Pages) { Pages->SetVisibility(ESlateVisibility::HitTestInvisible); }
            return;
        }
    }
    if(Screen!=EPaxAppScreen::Title){SkipStudioIntro();}
    const bool bGamePage = Screen >= EPaxAppScreen::Galaxy;
    if (bGamePage && (!Campaign || !Campaign->HasActiveGame() || !Campaign->IsNetworkSynchronized()))
    {
        Screen = EPaxAppScreen::Title;
        YardJobToReveal.Reset();
    }
    // Leaving a running campaign for a menu keeps the current state in the
    // rotating automatic saves, so quitting or reloading never loses progress.
    if (CurrentScreen != Screen && CurrentScreen >= EPaxAppScreen::Galaxy && Screen < EPaxAppScreen::Galaxy
        && Campaign && Campaign->HasActiveGame() && !Campaign->IsNetworkClient())
    {
        Campaign->SaveAutosave();
    }
    if (Screen >= EPaxAppScreen::Galaxy)
    {
        MenuScrollOwner = nullptr;
        MenuScrollCard = nullptr;
        MenuScrollFade = nullptr;
        MenuScrollMask = nullptr;
        MenuScrollCardCap = -1.f;
    }
    if (CurrentScreen == EPaxAppScreen::NewGame) { CaptureSetupForm(); }
    if (CurrentScreen == EPaxAppScreen::Shipyard && DesignNameInput) { Draft.Name = Sim(DesignNameInput->GetText().ToString()); }
    if (CurrentScreen != Screen && Screen < EPaxAppScreen::Galaxy && CurrentScreen >= EPaxAppScreen::Galaxy)
    {
        ReturnScreen = CurrentScreen;
    }
    if (CurrentScreen != Screen && Screen > EPaxAppScreen::Title && Screen < EPaxAppScreen::Galaxy)
    {
        MenuReturnScreen = CurrentScreen >= EPaxAppScreen::Galaxy ? CurrentScreen : EPaxAppScreen::Title;
    }
    if (Screen == EPaxAppScreen::Options && CurrentScreen != Screen)
    {
        SetVisibilityIfChanged(OptionFeedback, ESlateVisibility::Collapsed);
        if (UGameUserSettings* Settings = GEngine ? GEngine->GetGameUserSettings() : nullptr)
        {
            const auto Resolution = Settings->GetScreenResolution();
            PendingResolution = FString::Printf(TEXT("%dx%d"), Resolution.X, Resolution.Y);
            PendingWindowMode = static_cast<int32>(Settings->GetFullscreenMode());
            PendingQuality = FMath::Clamp(Settings->GetOverallScalabilityLevel(), 0, 3);
        }
    }
    if (CurrentScreen != Screen)
    {
        if (Screen >= EPaxAppScreen::Galaxy) { RememberWorkspaceLocation(); }
        bFleetGroupAssignmentArmed = false;
        SetPlanetDirectoryOpen(false);
    }
    const bool bScreenChanged = CurrentScreen != Screen;
    CurrentScreen = Screen;
    FocusCardOf(nullptr);
    if (GamepadTextTarget.IsValid()) { CloseGamepadTextEntry(false); }
    CloseModal(false);
    if (Campaign) { Campaign->SetMenuPaused(Screen < EPaxAppScreen::Galaxy); }
    PickDefaults();
    RefreshPage();
    if (Pages) { Pages->SetActiveWidgetIndex(static_cast<int32>(Screen)); }
    if (bScreenChanged)
    {
        FadeWorkspace(Bodies.FindRef(Screen));
        BeginMenuStagger(Bodies.FindRef(Screen));
    }
    RefreshHeader();
    OnScreenChanged.Broadcast(Screen);
    RefreshGamepadHelp();
    MaybeOpenDecisionEventCard();
    if (bScreenChanged && bGamepadPresentation && !bGamepadMapPresentation)
    {
        // Focus handoff: returning to a screen puts the player back on the row they left,
        // as long as it is still shown and enabled. Otherwise the usual default wins.
        if (UWidget* Remembered = LastScreenFocus.FindRef(Screen).Get())
        {
            bool bShown = Remembered->GetCachedWidget().IsValid();
            for (UWidget* Walk = Remembered; bShown && Walk; Walk = Walk->GetParent())
            {
                if (!Walk->IsVisible()) { bShown = false; }
            }
            if (bShown && Remembered->GetIsEnabled())
            {
                Remembered->SetUserFocus(GetOwningPlayer());
                return;
            }
        }
    }
    if (bGamepadPresentation && !bGamepadMapPresentation)
    {
        FocusGamepadControls(true);
        return;
    }
    if (CurrentScreen >= EPaxAppScreen::Galaxy)
    {
        if (!IsCampaignOutcomeOpen()) { FocusStrategyInput(); }
        else if (GetOwningPlayer() && IsInViewport()) { OutcomeReviewButton->SetUserFocus(GetOwningPlayer()); }
    }
}

void UPaxAppShellWidget::OpenPlanet(int32 SystemId, int32 PlanetId)
{
    if (CurrentScreen != EPaxAppScreen::Planet || SelectedPlanetId != PlanetId) { RememberWorkspaceLocation(); }
    const TGuardValue<bool> PreserveHistory(bRestoringWorkspace, true);
    SetPlanetDirectoryOpen(false);
    SelectedSystemId = SystemId;
    SelectedPlanetId = PlanetId;
    ShowScreen(EPaxAppScreen::Planet);
}

void UPaxAppShellWidget::ShowPlanet(int32 PlanetId)
{
    if (Campaign && Campaign->GetCampaign())
    {
        if (const auto* Planet = Campaign->GetCampaign()->FindPlanet(PlanetId))
        {
            OpenPlanet(Planet->SystemId, Planet->Id);
        }
    }
}

void UPaxAppShellWidget::SelectSystem(int32 SystemId)
{
    const auto* Domain = Campaign ? Campaign->GetCampaign() : nullptr;
    if (!Domain || !Domain->GetState().bActive) { return; }
    const auto& Systems = Domain->GetState().Systems;
    if (std::none_of(Systems.begin(), Systems.end(), [SystemId](const auto& System) { return System.Id == SystemId; })) { return; }
    const auto* Current = Domain->FindPlanet(SelectedPlanetId);
    if (CurrentScreen == EPaxAppScreen::Planet && SelectedSystemId == SystemId && Current && Current->SystemId == SystemId) { return; }
    SelectedSystemId = SystemId;
    if (!Current || Current->SystemId != SystemId)
    {
        for (const auto& Planet : Domain->GetState().Planets)
        {
            if (Planet.SystemId == SystemId) { SelectedPlanetId = Planet.Id; break; }
        }
    }
    RefreshPage();
}

void UPaxAppShellWidget::SelectShip(int32 ShipId)
{
    const auto* Domain = Campaign ? Campaign->GetCampaign() : nullptr;
    const auto* Ship = Domain ? Domain->FindShip(ShipId) : nullptr;
    if (!Ship || Ship->OwnerEmpireId != Campaign->GetPlayerEmpireId() || Ship->Hull <= 0) { return; }
    SelectedShipId = ShipId;
    SelectedSystemId = Ship->SystemId;
    OnInspectorShipSelected.Broadcast(ShipId);
    ShowScreen(EPaxAppScreen::Fleet);
}

void UPaxAppShellWidget::SetSelectedShipContext(int32 ShipId)
{
    const auto* Domain = Campaign ? Campaign->GetCampaign() : nullptr;
    const auto* Ship = Domain ? Domain->FindShip(ShipId) : nullptr;
    if (!Ship || Ship->Hull <= 0 || Ship->OwnerEmpireId != Campaign->GetPlayerEmpireId()) { return; }
    const bool Changed=SelectedShipId!=ShipId||!bShipInspector;
    bShipInspector=true;bInspectorExpanded=true;if(HoloSystemWidget){HoloSystemWidget->SelectStar(false);}
    SelectedShipId = ShipId;
    if (Changed&&(CurrentScreen == EPaxAppScreen::Galaxy||CurrentScreen == EPaxAppScreen::Fleet || CurrentScreen == EPaxAppScreen::Battle)) { RefreshPage(); }
    else { RefreshHeader(); }
    SetInspectorExpanded(true);
}

FString UPaxAppShellWidget::GetShipInspectorTitleText() const
{
    return ShipInspectorTitle ? ShipInspectorTitle->GetText().ToString() : FString();
}

void UPaxAppShellWidget::SetShipPreview(UTextureRenderTarget2D* Texture)
{
    PreviewTexture = Texture;
    if (PreviewImage)
    {
        FSlateBrush Brush;
        Brush.SetResourceObject(Texture);
        Brush.ImageSize = Texture ? FVector2D(Texture->SizeX, Texture->SizeY) : FVector2D(1024, 640);
        Brush.DrawAs = ESlateBrushDrawType::Image;
        PreviewImage->SetBrush(Brush);
    }
}

void UPaxAppShellWidget::SetHoloContext(APaxGalaxyMapActor* Map,UPaxOrbitCameraComponent* Orbit,
    APaxCampaignVisualsActor* Visuals,APaxHoloTableActor* WorldOverlay)
{
    EnsureBuilt();
    NavigationMap = Map;
    const int32 Focus = Map ? Map->GetFocusedSystemId() : 0;
    if (NavigationFocus != Focus) { NavigationFocus = Focus; RefreshMapNavigation(); }
    if (HoloSystemWidget)
    {
        HoloSystemWidget->SetContext(Campaign,Map,Orbit,Visuals);
        HoloSystemWidget->SetWorldOverlay(WorldOverlay);
        const bool Holo=HoloSystemWidget->IsActiveSystem();const bool ShipContext=bShipInspector&&!HoloSystemWidget->IsStarSelected();
        SetVisibilityIfChanged(OpeningGoalsFrame, Holo ? ESlateVisibility::Collapsed : ESlateVisibility::Visible);
        SetVisibilityIfChanged(GalaxyStandardContent, Holo && !ShipContext ? ESlateVisibility::Collapsed : ESlateVisibility::SelfHitTestInvisible);
        SetVisibilityIfChanged(InspectorFrame, bInspectorExpanded && (!Holo || ShipContext) ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
        if (CurrentScreen == EPaxAppScreen::Galaxy && HoloSystemWidget->GetContextSystemId() != SalvageContextSystem) { RefreshSalvage(); }
        if (CurrentScreen == EPaxAppScreen::Galaxy && HoloSystemWidget->GetContextSystemId() != DiscoveryContextSystem) { RefreshDiscovery(); }
    }
}

const TCHAR* UPaxAppShellWidget::CampaignCurrencyCaption() const
{
    const bool bLegacy = Campaign && Campaign->HasActiveGame() && !Campaign->GetCampaign()->GetState().Setup.bExpandedCatalog;
    return bLegacy ? TEXT("Einfluss") : TEXT("Credits");
}

UTextBlock* UPaxAppShellWidget::Text(UVerticalBox* Parent, const FString& RawValue, int32 Size, bool bSecondary, FName Name)
{
    const FString Value = FPaxLocalization::Translate(RawValue);
    UTextBlock* Block = WidgetTree->ConstructWidget<UPaxTextBlock>(UPaxTextBlock::StaticClass(), Name);
    const int32 CompactSize=Size>=30?Size:Size>=20?Size-3:Size>=16?Size-2:Size;
    FPaxUiTheme::ApplyText(Block,CompactSize,bSecondary);
    auto Font = Block->GetFont();
    Font.Size = FMath::RoundToFloat(static_cast<float>(CompactSize)*(GEngine&&UPaxGameUserSettings::GetPaxSettings()?UPaxGameUserSettings::GetPaxSettings()->GetTextScale():1.f));
    Block->SetFont(Font);
    Block->SetText(FText::FromString(Value));
    Block->SetAutoWrapText(true);
    if (Parent)
    {
        auto* TextLayoutSlot = Parent->AddChildToVerticalBox(Block);
        TextLayoutSlot->SetPadding(FMargin(0, 0, 0, 4));
    }
    return Block;
}

FName UPaxAppShellWidget::GlyphColorRole(FName Action, int32 Id)
{
    if (Action != TEXT("Route")) { return Action; }
    switch (static_cast<EPaxAppScreen>(Id))
    {
    case EPaxAppScreen::Research: return TEXT("Research");
    case EPaxAppScreen::Shipyard: return TEXT("Shipyard");
    case EPaxAppScreen::Multiplayer: return TEXT("Multiplayer");
    case EPaxAppScreen::Battle: return TEXT("Attack");
    case EPaxAppScreen::NewGame: return TEXT("Resume");
    case EPaxAppScreen::Options: return TEXT("Options");
    default: return Action;
    }
}

USizeBox* UPaxAppShellWidget::PixelGlyph(EPaxUiGlyph Symbol, const FLinearColor& Tint, int32 Extent)
{
    auto* Glyph = WidgetTree->ConstructWidget<UPaxUiGlyph>();
    Glyph->SetGlyph(Symbol);
    Glyph->SetTint(Tint);
    Glyph->SetVisibility(ESlateVisibility::HitTestInvisible);
    auto* Size = WidgetTree->ConstructWidget<USizeBox>();
    Size->SetWidthOverride(Extent);
    Size->SetHeightOverride(Extent);
    Size->SetVisibility(ESlateVisibility::HitTestInvisible);
    Size->SetContent(Glyph);
    return Size;
}

UTextBlock* UPaxAppShellWidget::AddMetric(UHorizontalBox* Parent, const TCHAR* Label, EPaxUiMetric Metric,
    int32 ValueSize, bool bStacked, FName ValueName, FName CaptionName)
{
    auto* Caption = Text(nullptr, Label, 11, true, CaptionName);
    Caption->SetAutoWrapText(false);
    auto* Value = WidgetTree->ConstructWidget<UPaxTextBlock>(UPaxTextBlock::StaticClass(), ValueName);
    FPaxUiTheme::ApplyMetric(Value, Metric, ValueSize);
    const EPaxUiGlyph Symbols[] = {
        EPaxUiGlyph::Energy, EPaxUiGlyph::Alloys, EPaxUiGlyph::Credits, EPaxUiGlyph::Research,
        EPaxUiGlyph::Population, EPaxUiGlyph::Climate, EPaxUiGlyph::Defense, EPaxUiGlyph::Unrest,
        EPaxUiGlyph::Food, EPaxUiGlyph::Water, EPaxUiGlyph::Ecology, EPaxUiGlyph::Work,
        EPaxUiGlyph::Planet, EPaxUiGlyph::Planet, EPaxUiGlyph::Planet
    };
    const int32 IconIndex = static_cast<int32>(Metric);
    auto* Icon = PixelGlyph(Symbols[FMath::Clamp(IconIndex, 0, static_cast<int32>(UE_ARRAY_COUNT(Symbols)) - 1)],
        FPaxUiTheme::MetricColor(Metric), bStacked ? 12 : 10);
    if (bStacked)
    {
        auto* Cell = WidgetTree->ConstructWidget<UVerticalBox>();
        auto* Key = WidgetTree->ConstructWidget<UHorizontalBox>();
        Cell->AddChildToVerticalBox(Key);
        Key->AddChildToHorizontalBox(Icon)->SetPadding(FMargin(0, 0, 4, 0));
        Key->AddChildToHorizontalBox(Caption)->SetVerticalAlignment(VAlign_Center);
        Cell->AddChildToVerticalBox(Value)->SetPadding(FMargin(0, 1, 0, 0));
        auto* Layout = Parent->AddChildToHorizontalBox(Cell);
        Layout->SetPadding(FMargin(0, 3, 8, 5));
        Layout->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
    }
    else
    {
        auto* Cell = WidgetTree->ConstructWidget<UHorizontalBox>();
        auto* IconLayout = Cell->AddChildToHorizontalBox(Icon);
        IconLayout->SetPadding(FMargin(0, 0, 3, 0));
        IconLayout->SetVerticalAlignment(VAlign_Center);
        auto* LabelLayout = Cell->AddChildToHorizontalBox(Caption);
        LabelLayout->SetVerticalAlignment(VAlign_Center);
        LabelLayout->SetPadding(FMargin(0, 0, 4, 0));
        Cell->AddChildToHorizontalBox(Value)->SetVerticalAlignment(VAlign_Center);
        Parent->AddChildToHorizontalBox(Cell)->SetPadding(FMargin(0, 0, 8, 0));
    }
    return Value;
}

void UPaxAppShellWidget::AddCostReadout(UVerticalBox* Parent, const FPaxCampaignStock& Stock)
{
    auto* Line = WidgetTree->ConstructWidget<UHorizontalBox>();
    Parent->AddChildToVerticalBox(Line)->SetPadding(FMargin(0, 1, 0, 5));
    const struct { int32 Amount; const TCHAR* Caption; EPaxUiMetric Metric; } Costs[] = {
        {Stock.Energy, TEXT("Energie"), EPaxUiMetric::Energy},
        {Stock.Alloys, TEXT("Leg."), EPaxUiMetric::Alloys},
        {Stock.Influence, CampaignCurrencyCaption(), EPaxUiMetric::Influence},
        {Stock.Research, TEXT("FP"), EPaxUiMetric::Research}
    };
    bool bAny = false;
    for (const auto& Item : Costs)
    {
        if (Item.Amount == 0) { continue; }
        AddMetric(Line, Item.Caption, Item.Metric, 12, false)->SetText(FText::AsNumber(Item.Amount));
        bAny = true;
    }
    if (!bAny) { Line->AddChildToHorizontalBox(Text(nullptr, TEXT("Kostenfrei"), 12, true)); }
}

void UPaxAppShellWidget::ApplyActionHint(UPaxShellActionButton* Control, bool bEnabled, const FString& Hint,
    UTextBlock* VisibleHint, const FString& TooltipCaption)
{
    if (!Control) { return; }
    if (Control->GetIsEnabled() != bEnabled) { Control->SetIsEnabled(bEnabled); }
    const FString Message = FPaxLocalization::Translate(Hint);
    const FString Caption = FPaxLocalization::Translate(TooltipCaption);
    const FText Tip = FText::FromString(Caption.IsEmpty() ? Message : Caption + TEXT("\n") + Message);
    if (!Control->GetToolTipText().EqualTo(Tip)) { FPaxUiTheme::SetToolTipText(Control, Tip); }
    if (VisibleHint)
    {
        const FText Visible = FText::FromString(Message);
        if (!VisibleHint->GetText().EqualTo(Visible)) { VisibleHint->SetText(Visible); }
    }
}

UPaxShellActionButton* UPaxAppShellWidget::Button(UVerticalBox* Parent, const FString& Label,
    FName Action, int32 Id, int32 Aux, FName Name, bool bEnabled, const FString& Reason)
{
    auto* Control = WidgetTree->ConstructWidget<UPaxShellActionButton>(UPaxShellActionButton::StaticClass(), Name);
    Control->InitializeAction(Action, Id, Aux);
    FPaxUiTheme::ApplyButton(Control, FPaxUiTheme::ToneForAction(Action));
    Control->Activated.BindUObject(this, &UPaxAppShellWidget::HandleAction);
    auto* LabelWidget = Text(nullptr, Label, 13);
    LabelWidget->SetColorAndOpacity(FSlateColor::UseForeground());
    LabelWidget->SetAutoWrapText(false);
    LabelWidget->SetTextOverflowPolicy(ETextOverflowPolicy::Ellipsis);
    LabelWidget->SetJustification(ETextJustify::Left);
    // The plate owns pointer input; its caption must never become the hit target.
    LabelWidget->SetVisibility(ESlateVisibility::HitTestInvisible);
    Control->SetContent(LabelWidget);
    TOptional<EPaxUiGlyph> Glyph;
    if (Action==TEXT("Route"))
    {
        switch (static_cast<EPaxAppScreen>(Id))
        {
        case EPaxAppScreen::Title: Glyph=EPaxUiGlyph::Back; break;
        case EPaxAppScreen::NewGame: Glyph=EPaxUiGlyph::Play; break;
        case EPaxAppScreen::Save: Glyph=EPaxUiGlyph::Save; break;
        case EPaxAppScreen::Load: Glyph=EPaxUiGlyph::Load; break;
        case EPaxAppScreen::Multiplayer: Glyph=EPaxUiGlyph::Multiplayer; break;
        case EPaxAppScreen::Options: Glyph=EPaxUiGlyph::Options; break;
        case EPaxAppScreen::Galaxy: Glyph=EPaxUiGlyph::Galaxy; break;
        case EPaxAppScreen::Planet: Glyph=EPaxUiGlyph::Planet; break;
        case EPaxAppScreen::Research: Glyph=EPaxUiGlyph::Research; break;
        case EPaxAppScreen::Shipyard: Glyph=EPaxUiGlyph::Shipyard; break;
        case EPaxAppScreen::Fleet: Glyph=EPaxUiGlyph::Fleet; break;
        case EPaxAppScreen::Battle: Glyph=EPaxUiGlyph::Battle; break;
        case EPaxAppScreen::Empire: Glyph=EPaxUiGlyph::Empire; break;
        }
    }
    else if (Action==TEXT("Resume") || Action==TEXT("StartNow")) { Glyph=EPaxUiGlyph::Play; }
    else if (Action==TEXT("AskQuit") || Action==TEXT("Quit")) { Glyph=EPaxUiGlyph::Exit; }
    else if (Action==TEXT("StartupSafeGraphics")) { Glyph=EPaxUiGlyph::Play; }
    else if (Action==TEXT("AskSave") || Action==TEXT("SaveNow")) { Glyph=EPaxUiGlyph::Save; }
    else if (Action==TEXT("AskLoad") || Action==TEXT("LoadNow")) { Glyph=EPaxUiGlyph::Load; }
    else if (Action==TEXT("AskHost") || Action==TEXT("Join")) { Glyph=EPaxUiGlyph::Multiplayer; }
    if (Glyph.IsSet())
    {
        auto* Row = WidgetTree->ConstructWidget<UHorizontalBox>();
        auto* Icon = PixelGlyph(Glyph.GetValue(), FPaxUiTheme::ActionColor(GlyphColorRole(Action, Id)), 16);
        auto* IconLayout = Row->AddChildToHorizontalBox(Icon);
        IconLayout->SetPadding(FMargin(0,0,8,0));
        IconLayout->SetVerticalAlignment(VAlign_Center);
        auto* LabelLayout=Row->AddChildToHorizontalBox(LabelWidget);
        LabelLayout->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
        LabelLayout->SetVerticalAlignment(VAlign_Center);
        Control->SetContent(Row);
    }
    if (auto* LabelLayout = Cast<UButtonSlot>(Control->GetContent()->Slot))
    {
        LabelLayout->SetHorizontalAlignment(HAlign_Fill);
        LabelLayout->SetVerticalAlignment(VAlign_Center);
        LabelLayout->SetPadding(FMargin(PaxShellButtonCaptionInsetX, PaxShellButtonCaptionInsetY));
    }
    ApplyActionHint(Control, bEnabled, Reason.IsEmpty() ? Label : Reason, nullptr,
        Reason.IsEmpty() ? FString() : Label);
    auto* Size = WidgetTree->ConstructWidget<USizeBox>();
    Size->SetMinDesiredHeight(PLATFORM_ANDROID ? FPaxUiTheme::AndroidTouchTarget : 32.f);
    Size->SetContent(Control);
    if (Parent)
    {
        auto* ButtonLayout = Parent->AddChildToVerticalBox(Size);
        ButtonLayout->SetPadding(FMargin(0, 0, 0, 2));
        ButtonLayout->SetHorizontalAlignment(HAlign_Fill);
        if (CurrentScreen < EPaxAppScreen::Galaxy) { CompactRowSpacing.Add(Size); }
    }
    return Control;
}

UEditableTextBox* UPaxAppShellWidget::Input(UVerticalBox* Parent, const FString& Value,
    const FString& Hint, FName Name)
{
    auto* Edit = WidgetTree->ConstructWidget<UEditableTextBox>(UEditableTextBox::StaticClass(), Name);
    Edit->SetText(FText::FromString(Value));
    Edit->SetHintText(FText::FromString(FPaxLocalization::Translate(Hint)));
    Edit->SetMinDesiredWidth(180);
    FPaxUiTheme::ApplyInput(Edit);
    if (CurrentScreen < EPaxAppScreen::Galaxy)
    {
        AddMenuField(Parent, Edit, FMargin(0, 0, 0, 10));
        return Edit;
    }
    auto* Size = WidgetTree->ConstructWidget<USizeBox>();
    Size->SetMinDesiredHeight(30);
    Size->SetContent(Edit);
    Parent->AddChildToVerticalBox(Size)->SetPadding(FMargin(0, 0, 0, 10));
    return Edit;
}

void UPaxAppShellWidget::Heading(UVerticalBox* Parent, const FString& Title, const FString& Description)
{
    UTextBlock* TitleBlock = Text(Parent, Title.ToUpper(), 24);
    const bool bCompactGameHeading = bCompactViewport && CurrentScreen >= EPaxAppScreen::Galaxy
        && CurrentScreen != EPaxAppScreen::Battle;
    FPaxUiTheme::ApplyText(TitleBlock, bCompactGameHeading ? 13 : 21, false, true);
    if (CurrentScreen < EPaxAppScreen::Galaxy)
    {
        MenuHeadingTitles.Add(TitleBlock);
        if (!Description.IsEmpty()) { FPaxUiTheme::SetToolTipText(TitleBlock, FText::FromString(Description)); }
    }
    if (!Description.IsEmpty())
    {
        UTextBlock* DetailBlock = Text(Parent, Description, 14, true);
        if (bCompactGameHeading) { DetailBlock->SetVisibility(ESlateVisibility::Collapsed); }
        if (CurrentScreen < EPaxAppScreen::Galaxy) { MenuHeadingDescriptions.Add(DetailBlock); }
    }
}

void UPaxAppShellWidget::ResetMenuDensityTracking()
{
    MenuHeadingTitles.Reset();
    MenuHeadingDescriptions.Reset();
    CompactHiddenTexts.Reset();
    CompactRowSpacing.Reset();
}

void UPaxAppShellWidget::ApplyCompactMenuDensity()
{
    for (const TObjectPtr<UTextBlock>& Entry : MenuHeadingTitles)
    {
        if (UTextBlock* Title = Entry.Get())
        { FPaxUiTheme::ApplyText(Title, bCompactViewport ? 13 : 21, false, true); }
    }
    for (const TObjectPtr<UTextBlock>& Entry : MenuHeadingDescriptions)
    {
        if (UTextBlock* Detail = Entry.Get())
        { Detail->SetVisibility(bCompactViewport ? ESlateVisibility::Collapsed : ESlateVisibility::HitTestInvisible); }
    }
    for (const TObjectPtr<UTextBlock>& Entry : CompactHiddenTexts)
    {
        if (UTextBlock* Hidden = Entry.Get())
        { Hidden->SetVisibility(bCompactViewport ? ESlateVisibility::Collapsed : ESlateVisibility::HitTestInvisible); }
    }
    for (const TObjectPtr<UWidget>& Row : CompactRowSpacing)
    {
        if (UWidget* Widget = Row.Get())
        {
            if (auto* RowSlot = Cast<UVerticalBoxSlot>(Widget->Slot))
            { RowSlot->SetPadding(FMargin(0, 0, 0, bCompactViewport ? 0.f : 2.f)); }
        }
    }
}

void UPaxAppShellWidget::RefreshMenuCardBounds()
{
    if (!MenuScrollCard) { SetVisibilityIfChanged(MenuScrollFade, ESlateVisibility::Collapsed); return; }
    UScrollBox* Deck = Scrolls.FindRef(CurrentScreen).Get();
    if (!Deck) { return; }
    const float DeckHeight = static_cast<float>(Deck->GetCachedGeometry().GetLocalSize().Y);
    if (DeckHeight <= 0.f) { return; }
    // The inner owner viewport ends a full 24px fold buffer above the deck clip;
    // its card frame adds the remaining inset, so the cap also accounts for it.
    const float Cap = FMath::Max(160.f, DeckHeight - 32.f);
    if (!FMath::IsNearlyEqual(MenuScrollCardCap, Cap, .5f))
    {
        MenuScrollCard->SetMaxDesiredHeight(Cap);
        MenuScrollCardCap = Cap;
    }
    const bool bOverflow = MenuScrollOwner && MenuScrollOwner->GetScrollOffsetOfEnd() > 1.f;
    float MaskHeight = 0.f;
    if (bCompactViewport && bOverflow && MenuScrollOwner)
    {
        const FGeometry& OwnerGeometry = MenuScrollOwner->GetCachedGeometry();
        const float OwnerBottom = static_cast<float>(OwnerGeometry.GetAbsolutePosition().Y
            + OwnerGeometry.GetLocalSize().Y);
        float LastFullRow = 0.f;
        if (const auto* Content = Cast<UVerticalBox>(MenuScrollOwner->GetChildAt(0)))
        {
            for (int32 Index = 0; Index < Content->GetChildrenCount(); ++Index)
            {
                const UWidget* Row = Content->GetChildAt(Index);
                if (!Row || Row->GetVisibility() == ESlateVisibility::Collapsed
                    || Row->GetVisibility() == ESlateVisibility::Hidden) { continue; }
                const FGeometry& RowGeometry = Row->GetCachedGeometry();
                if (RowGeometry.GetLocalSize().IsNearlyZero()) { continue; }
                const float RowBottom = static_cast<float>(RowGeometry.GetAbsolutePosition().Y
                    + RowGeometry.GetLocalSize().Y);
                if (RowBottom <= OwnerBottom + .5f) { LastFullRow = FMath::Max(LastFullRow, RowBottom); }
            }
        }
        if (LastFullRow > 0.f)
        {
            // Keep the band active for any compact overflow, even when the last row
            // happens to end exactly on the viewport edge.
            MaskHeight = FMath::Max(1.f, FMath::Clamp(OwnerBottom - LastFullRow, 0.f, 40.f));
        }
    }
    if (MenuScrollMask) { MenuScrollMask->SetHeightOverride(MaskHeight); }
    SetVisibilityIfChanged(MenuScrollFade, bOverflow ? ESlateVisibility::SelfHitTestInvisible : ESlateVisibility::Collapsed);
}

void UPaxAppShellWidget::StyleChoice(UComboBoxString* Choice)
{
    FPaxUiTheme::ApplyChoice(Choice);
    Choice->OnGenerateWidgetEvent.BindDynamic(this,&UPaxAppShellWidget::CreateChoiceEntry);
}

UWidget* UPaxAppShellWidget::CreateChoiceEntry(FString Item)
{
    auto* Row=CreateWidget<UPaxChoiceRowWidget>(this,UPaxChoiceRowWidget::StaticClass());
    if(Row){Row->Configure(FPaxLocalization::Translate(Item),false);}
    return Row;
}

UHorizontalBox* UPaxAppShellWidget::Columns(UVerticalBox* Parent, float Height)
{
    auto* Row = WidgetTree->ConstructWidget<UHorizontalBox>();
    UWidget* Host = Row;
    if (Height > 0.f)
    {
        // A fixed row height keeps the scrollable columns intact on a scrolling page.
        auto* Size = WidgetTree->ConstructWidget<USizeBox>();
        Size->SetHeightOverride(Height);
        Size->SetContent(Row);
        Host = Size;
    }
    auto* RowLayout = Parent->AddChildToVerticalBox(Host);
    RowLayout->SetPadding(FMargin(-6, 8, -6, 4));
    RowLayout->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
    return Row;
}

UVerticalBox* UPaxAppShellWidget::Column(UHorizontalBox* Parent, float Width, UVerticalBox** FixedHeader, UVerticalBox** FixedFooter)
{
    auto* Frame = WidgetTree->ConstructWidget<UPaxHullPanel>();
    FPaxUiTheme::ApplyPanel(Frame);
    Frame->SetPadding(FMargin(14, 12));
    auto* Body = WidgetTree->ConstructWidget<UVerticalBox>();
    auto* PanelScroll = WidgetTree->ConstructWidget<UScrollBox>();
    PanelScroll->SetConsumeMouseWheel(EConsumeMouseWheel::WhenScrollingPossible);
    PanelScroll->AddChild(Body);
    if (FixedHeader || FixedFooter)
    {
        auto* Stack = WidgetTree->ConstructWidget<UVerticalBox>();
        if (FixedHeader)
        {
            *FixedHeader = WidgetTree->ConstructWidget<UVerticalBox>();
            Stack->AddChildToVerticalBox(*FixedHeader)->SetPadding(FMargin(0, 0, 0, 6));
        }
        Stack->AddChildToVerticalBox(PanelScroll)->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
        if (FixedFooter)
        {
            *FixedFooter = WidgetTree->ConstructWidget<UVerticalBox>();
            Stack->AddChildToVerticalBox(*FixedFooter)->SetPadding(FMargin(0, 8, 0, 0));
        }
        Frame->SetContent(Stack);
    }
    else
    {
        Frame->SetContent(PanelScroll);
    }
    Scrolls.Add(CurrentScreen,PanelScroll);
    auto* Size = WidgetTree->ConstructWidget<USizeBox>();
    if (Width > 0) { Size->SetWidthOverride(Width); }
    Size->SetContent(Frame);
    auto* ColumnLayoutSlot = Parent->AddChildToHorizontalBox(Size);
    ColumnLayoutSlot->SetPadding(FMargin(6, 0));
    ColumnLayoutSlot->SetVerticalAlignment(VAlign_Fill);
    if (Width <= 0) { ColumnLayoutSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill)); }
    return Body;
}

float UPaxAppShellWidget::MenuWrapWidth() const
{
    // Root rails are collapsed on all front-end pages. Reserve the outer
    // shell gutters, the page inset and the scroll bar when deciding to wrap.
    return FMath::Max(216.f, static_cast<float>(LastLayoutSize.X) - 64.f);
}

UWrapBox* UPaxAppShellWidget::MenuDeck(UVerticalBox* Parent, EPaxAppScreen Screen, FName ScrollName)
{
    // The deck is a clipped viewport, not a scroll owner. It cannot consume the wheel
    // and shows no bar; a section card that needs more room owns exactly one inner
    // scroll instead. This keeps every front-end page to at most one scrolling surface.
    auto* Scroll = WidgetTree->ConstructWidget<UScrollBox>(UScrollBox::StaticClass(), ScrollName);
    Scroll->SetConsumeMouseWheel(EConsumeMouseWheel::Never);
    Scroll->SetClipping(EWidgetClipping::ClipToBounds);
    Scroll->SetScrollBarVisibility(ESlateVisibility::Collapsed);
    Scroll->SetAllowOverscroll(false);
    auto* ScrollLayout = Parent->AddChildToVerticalBox(Scroll);
    ScrollLayout->SetPadding(FMargin(0, 10, 0, 8));
    ScrollLayout->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
    Scrolls.Add(Screen, Scroll);
    MenuScrollOwner = nullptr;
    MenuScrollCard = nullptr;
    MenuScrollFade = nullptr;
    MenuScrollMask = nullptr;
    MenuScrollCardCap = -1.f;

    auto* Deck = WidgetTree->ConstructWidget<UWrapBox>();
    Deck->SetExplicitWrapSize(true);
    Deck->SetWrapSize(MenuWrapWidth());
    Deck->SetInnerSlotPadding(FVector2D(10, 10));
    Deck->SetHorizontalAlignment(HAlign_Fill);
    Scroll->AddChild(Deck);
    return Deck;
}

UVerticalBox* UPaxAppShellWidget::MenuSection(UWrapBox* Deck, bool bScrollable)
{
    auto* Frame = WidgetTree->ConstructWidget<UPaxHullPanel>();
    FPaxUiTheme::ApplyPanel(Frame);
    Frame->SetHoverReactive(true);
    Frame->SetPadding(FMargin(12, 10));
    auto* Content = WidgetTree->ConstructWidget<UVerticalBox>();
    auto* Size = WidgetTree->ConstructWidget<USizeBox>();
    Size->SetWidthOverride(284);
    if (bScrollable)
    {
        auto* Viewport = WidgetTree->ConstructWidget<UScrollBox>();
        Viewport->SetConsumeMouseWheel(EConsumeMouseWheel::WhenScrollingPossible);
        Viewport->SetAllowOverscroll(false);
        Viewport->SetAnimateWheelScrolling(FPaxUiTheme::MotionEnabled());
        Viewport->SetScrollBarVisibility(ESlateVisibility::Visible);
        Viewport->AddChild(Content);
        auto* Overlay = WidgetTree->ConstructWidget<UOverlay>();
        auto* ViewportLayout = Overlay->AddChildToOverlay(Viewport);
        ViewportLayout->SetHorizontalAlignment(HAlign_Fill);
        ViewportLayout->SetVerticalAlignment(VAlign_Fill);
        auto* Fade = WidgetTree->ConstructWidget<UVerticalBox>();
        Fade->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
        // The gradient itself is painted by the shell-wide scroll fade overlay, which
        // knows both edges and both directions; this retained container keeps the mask.
        // Compact scroll cards stop on a whole row: this solid band grows over the
        // partial next row, so the card closes cleanly instead of slicing a button.
        auto* MaskBorder = WidgetTree->ConstructWidget<UBorder>();
        MaskBorder->SetBrush(FSlateColorBrush(FPaxUiTheme::MenuRowMaskColor()));
        MaskBorder->SetBrushColor(FLinearColor::White);
        MaskBorder->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
        auto* MaskSize = WidgetTree->ConstructWidget<USizeBox>();
        MaskSize->SetHeightOverride(0.f);
        MaskSize->SetContent(MaskBorder);
        Fade->AddChildToVerticalBox(MaskSize);
        auto* FadeLayout = Overlay->AddChildToOverlay(Fade);
        FadeLayout->SetHorizontalAlignment(HAlign_Fill);
        FadeLayout->SetVerticalAlignment(VAlign_Bottom);
        Frame->SetContent(Overlay);
        MenuScrollOwner = Viewport;
        MenuScrollCard = Size;
        MenuScrollFade = Fade;
        MenuScrollMask = MaskSize;
        MenuScrollCardCap = -1.f;
    }
    else
    {
        Frame->SetContent(Content);
    }
    Size->SetContent(Frame);
    auto* Layout = Deck->AddChildToWrapBox(Size);
    Layout->SetHorizontalAlignment(HAlign_Fill);
    Layout->SetVerticalAlignment(VAlign_Fill);
    Layout->SetFillSpanWhenLessThan(578.f);
    return Content;
}

UVerticalBox* UPaxAppShellWidget::MenuActionCell(UHorizontalBox* Row)
{
    auto* Cell = WidgetTree->ConstructWidget<UVerticalBox>();
    auto* Layout = Row->AddChildToHorizontalBox(Cell);
    Layout->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
    Layout->SetPadding(FMargin(3, 0));
    return Cell;
}

void UPaxAppShellWidget::AddMenuField(UVerticalBox* Parent, UWidget* Field, const FMargin& Margin)
{
    auto* Frame = WidgetTree->ConstructWidget<UPaxHullPanel>();
    FPaxUiTheme::ApplyPanel(Frame, true);
    Frame->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
    Frame->SetPadding(FMargin(3.f));
    Frame->SetContent(Field);
    auto* Size = WidgetTree->ConstructWidget<USizeBox>();
    Size->SetMinDesiredHeight(36.f);
    Size->SetContent(Frame);
    Parent->AddChildToVerticalBox(Size)->SetPadding(Margin);
}

UVerticalBox* UPaxAppShellWidget::NewPage(EPaxAppScreen Screen, FName Name)
{
    auto* Frame = WidgetTree->ConstructWidget<UPaxHullPanel>(UPaxHullPanel::StaticClass(), Name);
    Frame->SetPadding(FMargin(0));
    Frame->SetBrushColor(FLinearColor::Transparent);
    if (Screen > EPaxAppScreen::Title && Screen < EPaxAppScreen::Galaxy)
    {
        FPaxUiTheme::ApplyPanel(Frame, true);
        Frame->SetPadding(FMargin(16, 12));
    }
    else if(Screen==EPaxAppScreen::Research||Screen==EPaxAppScreen::Shipyard||Screen==EPaxAppScreen::Empire)
    {FPaxUiTheme::ApplyPanel(Frame,true);Frame->SetPadding(FMargin(8));}
    Frame->SetClipping(EWidgetClipping::ClipToBounds);
    Frame->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
    auto* Body = WidgetTree->ConstructWidget<UVerticalBox>();
    Body->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
    Frame->SetContent(Body);
    Pages->AddChild(Frame);
    Bodies.Add(Screen, Body);
    return Body;
}

void UPaxAppShellWidget::Refresh()
{
    EnsureBuilt();
    RefreshHeader();
    RefreshPage();
}

int32 UPaxAppShellWidget::GetNavigationSystemId() const
{
    const auto* Domain = Campaign && Campaign->HasActiveGame() ? Campaign->GetCampaign() : nullptr;
    if (!Domain) { return 0; }
    if (const auto* Map = NavigationMap.Get(); Map && Domain->FindSystem(Map->GetFocusedSystemId())) { return Map->GetFocusedSystemId(); }
    if (Domain->FindSystem(SelectedSystemId)) { return SelectedSystemId; }
    for (const auto& Planet : Domain->GetState().Planets)
    {
        if (Planet.OwnerEmpireId == Campaign->GetPlayerEmpireId() && !Planet.bDestroyed) { return Planet.SystemId; }
    }
    const auto& Systems = Domain->GetState().Systems;
    return Systems.empty() ? 0 : Systems.front().Id;
}

void UPaxAppShellWidget::RefreshMapNavigation()
{
    const auto* Map = NavigationMap.Get();
    const bool bMapPage = CurrentScreen == EPaxAppScreen::Galaxy;
    const bool bSystemVisible = bMapPage && Map && Map->GetFocusedSystemId() > 0;
    if (const auto* Galaxy = NavigationButtons.Find(static_cast<int32>(EPaxAppScreen::Galaxy)))
    { SetNavigationStyle(Galaxy->Get(), bMapPage && !bSystemVisible); }
    SetNavigationStyle(SystemMapNav, bSystemVisible);
    SetNavigationStyle(PlanetDirectoryNav, bPlanetDirectoryOpen || CurrentScreen == EPaxAppScreen::Planet);
    const bool bCanGoBack = bPlanetDirectoryOpen || !WorkspaceHistory.IsEmpty() || bSystemVisible || CurrentScreen > EPaxAppScreen::Galaxy;
    if (WorkspaceBackNav && WorkspaceBackNav->GetIsEnabled() != bCanGoBack) { WorkspaceBackNav->SetIsEnabled(bCanGoBack); }
    SetVisibilityIfChanged(PlanetDirectoryFrame, bPlanetDirectoryOpen ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
    if (bPlanetDirectoryOpen) { RefreshPlanetDirectory(); }
}

void UPaxAppShellWidget::SetPlanetDirectoryOpen(bool bOpen)
{
    bPlanetDirectoryOpen = bOpen;
    RefreshMapNavigation();
}

void UPaxAppShellWidget::RememberWorkspaceLocation()
{
    if (bRestoringWorkspace || CurrentScreen < EPaxAppScreen::Galaxy || !Campaign || !Campaign->HasActiveGame()) { return; }
    const auto* Map = NavigationMap.Get();
    const UScrollBox* Scroll = Scrolls.FindRef(CurrentScreen);
    FWorkspaceLocation Location;
    Location.Screen = CurrentScreen;
    Location.SystemId = GetNavigationSystemId();
    Location.PlanetId = SelectedPlanetId;
    Location.ScrollOffset = Scroll ? Scroll->GetScrollOffset() : 0.f;
    Location.bSystemView = CurrentScreen == EPaxAppScreen::Galaxy && Map && Map->GetFocusedSystemId() > 0;
    if (!WorkspaceHistory.IsEmpty())
    {
        auto& Last = WorkspaceHistory.Last();
        if (Last.Screen == Location.Screen && Last.SystemId == Location.SystemId
            && Last.PlanetId == Location.PlanetId && Last.bSystemView == Location.bSystemView)
        { Last.ScrollOffset = Location.ScrollOffset; return; }
    }
    if (WorkspaceHistory.Num() >= 16) { WorkspaceHistory.RemoveAt(0); }
    WorkspaceHistory.Add(Location);
}

bool UPaxAppShellWidget::NavigateWorkspaceBack()
{
    if (CurrentScreen < EPaxAppScreen::Galaxy || !Campaign || !Campaign->HasActiveGame()
        || (ModalFrame && ModalFrame->GetVisibility() != ESlateVisibility::Collapsed)) { return false; }
    if (bPlanetDirectoryOpen) { SetPlanetDirectoryOpen(false); return true; }
    auto* PC = Cast<APaxGalaxyPlayerController>(GetOwningPlayer());
    if (!PC) { return false; }
    const TGuardValue<bool> PreserveHistory(bRestoringWorkspace, true);
    if (!WorkspaceHistory.IsEmpty())
    {
        const FWorkspaceLocation Previous = WorkspaceHistory.Pop();
        SelectedSystemId = Previous.SystemId;
        SelectedPlanetId = Previous.PlanetId;
        const auto* Planet = Campaign->GetCampaign()->FindPlanet(SelectedPlanetId);
        if (Previous.Screen == EPaxAppScreen::Planet && (!Planet || Planet->bDestroyed))
        { PC->ShowCampaignSystem(Previous.SystemId); }
        else
        {
            ShowScreen(Previous.Screen);
            if (Previous.Screen == EPaxAppScreen::Galaxy)
            {
                if (Previous.bSystemView) { PC->ShowCampaignSystem(Previous.SystemId); }
                else { PC->ShowGalaxyOverview(); }
            }
            if (UScrollBox* Scroll = Scrolls.FindRef(Previous.Screen)) { Scroll->SetScrollOffset(Previous.ScrollOffset); }
        }
        RefreshMapNavigation();
        return true;
    }
    if (CurrentScreen == EPaxAppScreen::Galaxy && (!NavigationMap.IsValid() || !NavigationMap->GetFocusedSystemId())) { return false; }
    const bool bFromPlanet = CurrentScreen == EPaxAppScreen::Planet;
    const int32 SystemId = GetNavigationSystemId();
    if (bFromPlanet) { PC->ShowCampaignSystem(SystemId); }
    else
    {
        ShowScreen(EPaxAppScreen::Galaxy);
        PC->ShowGalaxyOverview();
    }
    return true;
}

void UPaxAppShellWidget::RefreshPlanetDirectory()
{
    const auto* Domain = Campaign ? Campaign->GetCampaign() : nullptr;
    const auto* System = Domain ? Domain->FindSystem(GetNavigationSystemId()) : nullptr;
    if (!PlanetDirectoryList || !System) { return; }
    const auto& State = Domain->GetState();
    const int32 Player = Campaign->GetPlayerEmpireId();
    const FString SystemName = Ui(System->Name);
    SetTextIfChanged(PlanetDirectoryHeading, SystemName);
    TArray<int32> Key{System->Id, Player};
    for (const auto& Planet : State.Planets)
    {
        if (Planet.SystemId == System->Id && !Planet.bDestroyed) { Key.Append({Planet.Id, Planet.TypeId, Planet.OwnerEmpireId}); }
    }
    if (PlanetDirectoryKey != Key)
    {
        PlanetDirectoryKey = MoveTemp(Key);
        PlanetDirectoryList->ClearChildren();
        PlanetDirectoryButtons.Reset();
        for (const auto& Planet : State.Planets)
        {
            if (Planet.SystemId != System->Id || Planet.bDestroyed) { continue; }
            const FString Name = PlanetName(State, Planet);
            const FPaxFrontierSector Frontier = Domain->GetFrontierSector();
            const bool bFrontierColony = State.Setup.FrontierSectorVersion == 1
                && Frontier.ColonyPlanetId == Planet.Id && Planet.OwnerEmpireId == Player;
            const TCHAR* Owner = bFrontierColony ? TEXT("Grenzsektor-Kolonie")
                : Planet.OwnerEmpireId == Player ? TEXT("Eigene Kolonie")
                : Planet.OwnerEmpireId < 0 ? TEXT("Unbesiedelt") : TEXT("Fremde Kolonie");
            auto* Entry = Button(PlanetDirectoryList, Name, TEXT("PlanetDirectoryEntry"), Planet.Id, 0,
                FName(*FString::Printf(TEXT("NavPlanet%d"), Planet.Id)), true, FString(Owner));
            PlanetDirectoryButtons.Add(Planet.Id, Entry);
            auto* Detail = Text(PlanetDirectoryList, Owner, 11, true);
            Detail->SetColorAndOpacity(FSlateColor(bFrontierColony ? FPaxUiTheme::Amber()
                : FPaxUiTheme::MetricColor(FPaxUiTheme::PlanetMetric(Planet.TypeId))));
            if (auto* Layout = Cast<UVerticalBoxSlot>(Detail->Slot)) { Layout->SetPadding(FMargin(7, 0, 0, 4)); }
        }
        if (PlanetDirectoryButtons.IsEmpty()) { Text(PlanetDirectoryList, TEXT("Keine Planeten in diesem System"), 13, true); }
    }
    for (const auto& Pair : PlanetDirectoryButtons)
    { SetNavigationStyle(Pair.Value, CurrentScreen == EPaxAppScreen::Planet && Pair.Key == SelectedPlanetId); }
}

UPaxUpdateSubsystem* UPaxAppShellWidget::GetUpdateSubsystem() const
{
    UGameInstance* GameInstance = GetGameInstance();
    return GameInstance ? GameInstance->GetSubsystem<UPaxUpdateSubsystem>() : nullptr;
}

void UPaxAppShellWidget::EnsureUpdateCheck()
{
    if (bUpdateAutoCheckDone) { return; }
    bUpdateAutoCheckDone = true;
    if (UPaxUpdateSubsystem* Update = GetUpdateSubsystem())
    {
        if (Update->GetState() == EPaxUpdateState::Idle) { Update->CheckNow(); }
    }
}

void UPaxAppShellWidget::RefreshUpdateUi()
{
    UPaxUpdateSubsystem* Update = GetUpdateSubsystem();
    if (!Update || !UpdateStatus || !UpdateCheckButton || !UpdatePrimaryButton || !UpdateProgressHost) { return; }
    const EPaxUpdateState State = Update->GetState();
    const bool bHasDownload = Update->HasVerifiedDownload();
    SetTextIfChanged(UpdateStatus, Update->GetStatusText().ToString());
    if (State == EPaxUpdateState::Downloading)
    {
        if (!UpdateProgress && UpdateProgressHost)
        {
            UpdateProgress = WidgetTree->ConstructWidget<UProgressBar>(UProgressBar::StaticClass(), TEXT("UpdateProgress"));
            FPaxUiTheme::ApplyProgress(UpdateProgress, EPaxUiMetric::Research);
            UpdateProgressHost->AddChildToVerticalBox(UpdateProgress);
        }
        SetVisibilityIfChanged(UpdateProgressHost, ESlateVisibility::Visible);
        if (UpdateProgress)
        {
            UpdateProgress->SetPercent(Update->GetProgress());
            const double ReceivedMb = static_cast<double>(Update->GetReceivedBytes()) / (1024.0 * 1024.0);
            const double ExpectedMb = static_cast<double>(Update->GetExpectedBytes()) / (1024.0 * 1024.0);
            FPaxUiTheme::SetToolTipText(UpdateProgress, FText::FromString(FPaxLocalization::Format(TEXT("%.1f von %.1f MB geladen"), ReceivedMb, ExpectedMb)));
        }
    }
    else
    {
        SetVisibilityIfChanged(UpdateProgressHost, ESlateVisibility::Collapsed);
    }
    const int32 Signature = static_cast<int32>(State) * 4 + (bHasDownload ? 2 : 0) + (Update->HasAvailableRelease() ? 1 : 0);
    if (Signature == UpdateUiSignature) { return; }
    UpdateUiSignature = Signature;

    const bool bCheckEnabled = State == EPaxUpdateState::Idle || State == EPaxUpdateState::Current
        || State == EPaxUpdateState::Available || State == EPaxUpdateState::Failed;
    UpdateCheckButton->SetIsEnabled(bCheckEnabled);
    if (auto* Caption = Cast<UTextBlock>(UpdateCheckButton->GetContent()))
    {
        SetTextIfChanged(Caption, State == EPaxUpdateState::Idle ? TEXT("Nach Updates suchen") : TEXT("Erneut suchen"));
    }

    FString PrimaryLabel;
    bool bPrimaryEnabled = true;
    bool bPrimaryVisible = true;
    switch (State)
    {
    case EPaxUpdateState::Available:
        PrimaryLabel = TEXT("Update herunterladen"); break;
    case EPaxUpdateState::Downloading:
        PrimaryLabel = TEXT("Download abbrechen"); break;
    case EPaxUpdateState::Downloaded:
        PrimaryLabel = TEXT("Update jetzt installieren"); break;
    case EPaxUpdateState::Installing:
        PrimaryLabel = TEXT("Update wird vorbereitet …"); bPrimaryEnabled = false; break;
    case EPaxUpdateState::Installed:
#if PLATFORM_ANDROID
        PrimaryLabel = TEXT("Android-Installer erneut öffnen");
#else
        PrimaryLabel = TEXT("Neue Version startet …"); bPrimaryEnabled = false;
#endif
        break;
    case EPaxUpdateState::Failed:
        PrimaryLabel = bHasDownload ? TEXT("Installation erneut versuchen")
            : Update->HasAvailableRelease() ? TEXT("Download erneut versuchen") : TEXT("Erneut suchen");
        break;
    default:
        bPrimaryVisible = false; break;
    }
    const ESlateVisibility NextVisibility = bPrimaryVisible ? ESlateVisibility::Visible : ESlateVisibility::Collapsed;
    if (UpdatePrimaryButton->GetVisibility() != NextVisibility) { UpdatePrimaryButton->SetVisibility(NextVisibility); }
    if (UWidget* Parent = UpdatePrimaryButton->GetParent())
    {
        if (Parent->GetVisibility() != NextVisibility) { Parent->SetVisibility(NextVisibility); }
    }
    UpdatePrimaryButton->SetIsEnabled(bPrimaryEnabled);
    if (auto* Caption = Cast<UTextBlock>(UpdatePrimaryButton->GetContent())) { SetTextIfChanged(Caption, PrimaryLabel); }
    FPaxUiTheme::ApplyButton(UpdatePrimaryButton, State == EPaxUpdateState::Available || State == EPaxUpdateState::Downloaded
        || (State == EPaxUpdateState::Failed && (bHasDownload || Update->HasAvailableRelease()))
        ? EPaxUiTone::Action : EPaxUiTone::Navigation);

}

bool UPaxAppShellWidget::IsResourceFlyoutVisibleForTesting() const
{
    return ResourceFlyout != nullptr && ResourceFlyout->GetVisibility() != ESlateVisibility::Collapsed;
}

FString UPaxAppShellWidget::GetResourceFlyoutTextForTesting() const
{
    return ResourceFlyout ? ResourceFlyout->GetText().ToString() : FString();
}

void UPaxAppShellWidget::TickResearchBannerPulse(float DeltaSeconds)
{
    if (!bResearchBannerPulseActive) { return; }
    ResearchBannerPulseAge+=FMath::Max(0.f,DeltaSeconds);
    if (!CurrentResearchTitle) { bResearchBannerPulseActive=false; return; }
    const float Pulse=PaxUiMotion::ResearchBannerPulse(ResearchBannerPulseAge);
    const FLinearColor TitleColor=FMath::Lerp(ResearchBannerBaseColor,FPaxUiTheme::Ivory(),Pulse);
    CurrentResearchTitle->SetColorAndOpacity(FSlateColor(TitleColor));
    if(Pulse<=0.f) { bResearchBannerPulseActive=false; }
}

void UPaxAppShellWidget::RefreshCampaignGoalStrip()
{
    if (!CampaignGoalStrip) { return; }
    const FPaxCampaign* Domain = Campaign && Campaign->HasActiveGame() && Campaign->IsNetworkSynchronized() ? Campaign->GetCampaign() : nullptr;
    const EPaxCampaignGoal Goal = Domain ? static_cast<EPaxCampaignGoal>(Domain->GetState().Setup.CampaignGoal) : EPaxCampaignGoal::Free;
    const bool bShow = Domain && CurrentScreen >= EPaxAppScreen::Galaxy && !Campaign->HasEnded() && Goal != EPaxCampaignGoal::Free;
    SetVisibilityIfChanged(CampaignGoalStrip, bShow ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
    if (!bShow) { return; }
    const FPaxCampaignGoalProgress Progress = FPaxCampaignGoalTracker::Current(*Domain, Campaign->GetPlayerEmpireId());
    const int32 WarnLevel = FMath::Max(FPaxCampaignGoalTracker::WarningLevel(Progress), Domain->GetGoalWarningLevel());
    const FLinearColor Accent = WarnLevel >= 2 ? FPaxUiTheme::Coral() : WarnLevel == 1 ? FPaxUiTheme::Amber() : FPaxUiTheme::Cyan();
    FString Status = FPaxCampaignGoalTracker::SummaryText(Progress) + FPaxCampaignGoalTracker::WarningSuffix(WarnLevel);
    SetTextIfChanged(CampaignGoalTitle, FPaxLocalization::Translate(TEXT("Partieziel")) + TEXT(" · ") + FPaxCampaignGoalTracker::GoalName(Goal));
    SetTextIfChanged(CampaignGoalStatus, Status);
    if (CampaignGoalTitle) { CampaignGoalTitle->SetColorAndOpacity(FSlateColor(Accent)); }
    if (CampaignGoalStatus) { CampaignGoalStatus->SetColorAndOpacity(FSlateColor(Accent)); }
    if (CampaignGoalProgress)
    {
        CampaignGoalProgress->SetPercent(Progress.Fraction());
        CampaignGoalProgress->SetFillColorAndOpacity(Accent);
    }
    // The rival pursues the same goal. Keep its progress and its own 75 % / 90 % warnings
    // in the shared strip so every campaign screen shows the race.
    FString RivalStatus;
    FString Tip = FPaxCampaignGoalTracker::Headline(Progress) + TEXT(" – ") + FPaxCampaignGoalTracker::ShortDescription(Goal);
    for (const auto& Empire : Domain->GetState().Empires)
    {
        if (Empire.Id == Campaign->GetPlayerEmpireId()) { continue; }
        const FString RivalName = FString(UTF8_TO_TCHAR(Empire.Race.Name.c_str()));
        const FPaxCampaignGoalProgress RivalProgress = FPaxCampaignGoalTracker::Current(*Domain, Empire.Id);
        RivalStatus = FPaxCampaignGoalTracker::RivalStatusText(RivalProgress, RivalName);
        if (CampaignGoalRivalStatus)
        {
            const int32 RivalWarn = FPaxCampaignGoalTracker::WarningLevel(RivalProgress);
            const FLinearColor RivalColor = RivalWarn >= 2 ? FPaxUiTheme::Coral() : RivalWarn == 1 ? FPaxUiTheme::Amber() : FPaxUiTheme::Secondary();
            SetTextIfChanged(CampaignGoalRivalStatus, RivalStatus);
            CampaignGoalRivalStatus->SetColorAndOpacity(FSlateColor(RivalColor));
            SetVisibilityIfChanged(CampaignGoalRivalStatus, ESlateVisibility::HitTestInvisible);
        }
        Tip += TEXT("\n") + FPaxCampaignGoalTracker::OpponentHeadline(RivalProgress, RivalName);
        break;
    }
    if (CampaignGoalRivalStatus && RivalStatus.IsEmpty())
    {
        SetTextIfChanged(CampaignGoalRivalStatus, RivalStatus);
        SetVisibilityIfChanged(CampaignGoalRivalStatus, ESlateVisibility::Collapsed);
    }
    FPaxUiTheme::SetToolTipText(CampaignGoalStrip, FText::FromString(Tip));
}

void UPaxAppShellWidget::BuildPlanningPause(UOverlay* View)
{
    if (PlanningPauseFrame || !View) { return; }
    auto* Host=WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), TEXT("PlanningPauseOverlay"));
    Host->SetVisibility(ESlateVisibility::Collapsed);
    auto* Size=WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), TEXT("PlanningPauseSize"));
    Size->SetWidthOverride(620.f);
    auto* Card=WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("PlanningPauseCard"));
    FPaxUiTheme::ApplyPanel(Card,true);
    Card->SetPadding(FMargin(18,12,18,10));
    auto* Column=WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("PlanningPauseContent"));
    auto* Title=WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("PlanningPauseTitle"));
    Title->SetText(FText::FromString(FPaxLocalization::Translate(TEXT("Planungsphase"))));
    Title->SetFont(FPaxUiTheme::Font(19,true,true));
    Title->SetColorAndOpacity(FSlateColor(FPaxUiTheme::Amber()));
    Title->SetVisibility(ESlateVisibility::HitTestInvisible);
    Column->AddChildToVerticalBox(Title)->SetPadding(FMargin(0,0,0,4));
    auto* Body=WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("PlanningPauseBody"));
    Body->SetText(FText::FromString(FPaxLocalization::Translate(TEXT("Die Zeit steht still. Plane Forschung, Bauaufträge und die ersten Flottenbewegungen in Ruhe. „Zeit starten“ setzt die Simulation fort."))));
    Body->SetFont(FPaxUiTheme::Font(13));
    Body->SetColorAndOpacity(FSlateColor(FPaxUiTheme::Ivory()));
    Body->SetAutoWrapText(true);
    Body->SetVisibility(ESlateVisibility::HitTestInvisible);
    Column->AddChildToVerticalBox(Body)->SetPadding(FMargin(0,0,0,10));
    auto* Actions=WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(), TEXT("PlanningPauseActions"));
    Column->AddChildToVerticalBox(Actions);
    auto* StartBox=WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), TEXT("PlanningPauseStartBox"));
    StartBox->SetMinDesiredHeight(34.f);
    StartBox->SetWidthOverride(190.f);
    PlanningStartButton=WidgetTree->ConstructWidget<UPaxShellActionButton>(UPaxShellActionButton::StaticClass(), TEXT("PlanningPauseStart"));
    PlanningStartButton->InitializeAction(TEXT("StartClock"),0,0);
    FPaxUiTheme::ApplyButton(PlanningStartButton,FPaxUiTheme::ToneForAction(TEXT("StartClock")));
    PlanningStartButton->Activated.BindUObject(this,&UPaxAppShellWidget::HandleAction);
    auto* StartLabel=WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("PlanningPauseStartLabel"));
    StartLabel->SetText(FText::FromString(FPaxLocalization::Translate(TEXT("Zeit starten"))));
    StartLabel->SetFont(FPaxUiTheme::Font(13,true));
    StartLabel->SetColorAndOpacity(FSlateColor::UseForeground());
    StartLabel->SetJustification(ETextJustify::Center);
    StartLabel->SetVisibility(ESlateVisibility::HitTestInvisible);
    PlanningStartButton->SetContent(StartLabel);
    if (auto* LabelSlot=Cast<UButtonSlot>(StartLabel->Slot))
    {
        LabelSlot->SetHorizontalAlignment(HAlign_Center);
        LabelSlot->SetVerticalAlignment(VAlign_Center);
        LabelSlot->SetPadding(FMargin(12,6));
    }
    FPaxUiTheme::SetToolTipText(PlanningStartButton,FText::FromString(FPaxLocalization::Translate(TEXT("Planung beenden und die Simulationszeit starten"))));
    StartBox->SetContent(PlanningStartButton);
    Actions->AddChildToHorizontalBox(StartBox);
    auto* Hint=WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("PlanningPauseHint"));
    Hint->SetText(FText::FromString(FPaxLocalization::Translate(TEXT("Leertaste: Pause/Fortsetzen"))));
    Hint->SetFont(FPaxUiTheme::Font(12));
    Hint->SetColorAndOpacity(FSlateColor(FPaxUiTheme::Secondary()));
    Hint->SetVisibility(ESlateVisibility::HitTestInvisible);
    auto* HintLayout=Actions->AddChildToHorizontalBox(Hint);
    HintLayout->SetPadding(FMargin(14,0,0,0));
    HintLayout->SetVerticalAlignment(VAlign_Center);
    Card->SetContent(Column);
    Size->SetContent(Card);
    Host->SetContent(Size);
    auto* ViewSlot=View->AddChildToOverlay(Host);
    ViewSlot->SetHorizontalAlignment(HAlign_Center);
    ViewSlot->SetVerticalAlignment(VAlign_Top);
    ViewSlot->SetPadding(FMargin(0,96,0,0));
    PlanningPauseFrame=Host;
}

void UPaxAppShellWidget::RefreshPlanningPause()
{
    const bool bEligible=Campaign && Campaign->HasActiveGame() && !Campaign->IsNetworkClient();
    if (bEligible && Campaign->IsPlanningPausePending()) { bPlanningPauseActive=Campaign->IsPaused(); }
    else { bPlanningPauseActive=false; }
    const bool bShow=bPlanningPauseActive && Campaign && Campaign->HasActiveGame() && Campaign->IsNetworkSynchronized()
        && Campaign->IsPaused() && !Campaign->HasEnded() && CurrentScreen >= EPaxAppScreen::Galaxy;
    if (PlanningPauseFrame)
    { SetVisibilityIfChanged(PlanningPauseFrame,bShow?ESlateVisibility::Visible:ESlateVisibility::Collapsed); }
}

void UPaxAppShellWidget::RefreshHeader()
{
    if (!Header) { return; }
    const bool Active = Campaign && Campaign->HasActiveGame() && Campaign->IsNetworkSynchronized();
    // Collapse the frame as well; leaving it visible reserves an empty header.
    const bool bShowWorkspace = Active && CurrentScreen >= EPaxAppScreen::Galaxy;
    const auto WorkspaceVisibility = bShowWorkspace ? ESlateVisibility::Visible : ESlateVisibility::Collapsed;
    SetVisibilityIfChanged(Header->GetParent(), WorkspaceVisibility);
    SetVisibilityIfChanged(CurrentResearchBanner, WorkspaceVisibility);
    RefreshCampaignGoalStrip();
    SetVisibilityIfChanged(NavigationSize, WorkspaceVisibility);
    if (FleetTray) { SetVisibilityIfChanged(FleetTray->GetParent(), WorkspaceVisibility); }
    SetVisibilityIfChanged(FooterFrame, bShowWorkspace ? ESlateVisibility::SelfHitTestInvisible : ESlateVisibility::Collapsed);
    SetVisibilityIfChanged(QuickJumpFooterHost, bShowWorkspace ? ESlateVisibility::SelfHitTestInvisible : ESlateVisibility::Collapsed);
    SetVisibilityIfChanged(HelpFooterHost, bShowWorkspace ? ESlateVisibility::SelfHitTestInvisible : ESlateVisibility::Collapsed);
    if (!bShowWorkspace) { bPlanetDirectoryOpen = false; }
    for (const auto& Entry : NavigationButtons)
    {
        if (Entry.Key != static_cast<int32>(EPaxAppScreen::Galaxy))
        { SetNavigationStyle(Entry.Value, Entry.Key == static_cast<int32>(CurrentScreen)); }
    }
    RefreshMapNavigation();
    if (TitleSave) { TitleSave->SetIsEnabled(Active && !Campaign->IsNetworkClient()); }
    if (TitleResume) { TitleResume->SetVisibility(Active ? ESlateVisibility::Visible : ESlateVisibility::Collapsed); }
    if (TitleResume && TitleResume->GetParent()) { TitleResume->GetParent()->SetVisibility(Active ? ESlateVisibility::Visible : ESlateVisibility::Collapsed); }
    RefreshFeedbackRail();
    RefreshCampaignOutcomeOverlay();
    SetVisibilityIfChanged(MenuBackdrop, CurrentScreen > EPaxAppScreen::Title && CurrentScreen < EPaxAppScreen::Galaxy
        ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
    RefreshUpdateUi();
    if (CurrencyLabel) { SetTextIfChanged(CurrencyLabel, CampaignCurrencyCaption()); }
    if (!Active)
    {
        bHasPreviousResourceStock = false;
        PreviousResourceEmpire = -1;
        HideResourceFlyout();
        return;
    }
    RefreshFleetTray();
    const auto* Domain = Campaign->GetCampaign();
    const auto* Empire = Domain ? Domain->FindEmpire(Campaign->GetPlayerEmpireId()) : nullptr;
    if (Empire)
    {
        const int64 CurrentStock[4] = {Empire->Stock.Energy, Empire->Stock.Alloys, Empire->Stock.Influence, Empire->Stock.Research};
        const int32 PlayerEmpire = Campaign->GetPlayerEmpireId();
        if (bHasPreviousResourceStock && PreviousResourceEmpire == PlayerEmpire && ResourceFlyout)
        {
            for (int32 Index = 0; Index < 4; ++Index)
            {
                const int64 Delta = CurrentStock[Index] - PreviousResourceStock[Index];
                if (Delta == 0) { continue; }
                SetTextIfChanged(ResourceFlyout, FString::Printf(TEXT("%+lld"), static_cast<long long>(Delta)));
                ResourceFlyout->SetColorAndOpacity(FSlateColor(Delta > 0 ? FPaxUiTheme::Ready() : FPaxUiTheme::Coral()));
                ResourceFlyout->SetVisibility(ESlateVisibility::HitTestInvisible);
                ResourceFlyoutAge = 0.f;
                break;
            }
        }
        for (int32 Index = 0; Index < 4; ++Index) { PreviousResourceStock[Index] = CurrentStock[Index]; }
        PreviousResourceEmpire = PlayerEmpire;
        bHasPreviousResourceStock = true;
    }
    if (ShipInspectorStatus)
    {
        if (const auto* Ship = Domain->FindShip(SelectedShipId))
        {
            if (ShipInspectorTitle)
            {
                const auto* Design = Domain->FindDesign(Ship->DesignId, Ship->DesignRevision);
                SetTextIfChanged(ShipInspectorTitle.Get(), Design ? FPaxShipIdentity::Label(*Domain, Ship->Id, Ui(Design->Name)) : FPaxLocalization::Translate(TEXT("Schiff")));
            }
            SetTextIfChanged(ShipInspectorStatus, FPaxLocalization::Format(TEXT("Hülle %d/%d · Schirm %d/%d"), Ship->Hull, Ship->MaxHull, Ship->Shield, Ship->MaxShield));
            SetTextIfChanged(ShipInspectorOrderText, DescribeShipOrder(*Ship) + TEXT("\n") + DescribeTacticCompact(Ship->Tactic));
        }
    }
    if (Empire)
    {
        const bool bExpanded = Domain->GetState().Setup.bExpandedCatalog;
        const FString Research = bExpanded
            ? FPaxLocalization::Format(TEXT("%s FP/Spielmin"), *FString::SanitizeFloat(Domain->GetResearchRateFPPerMinute(Empire->Id) / 100.0, 0))
            : FString::FromInt(Empire->Stock.Research) + TEXT(" FP");
        const FText Captions[] = {FText::AsNumber(Empire->Stock.Energy), FText::AsNumber(Empire->Stock.Alloys),
            FText::AsNumber(Empire->Stock.Influence), FText::FromString(Research)};
        for (int32 Index = 0; Index < ResourceValues.Num() && Index < UE_ARRAY_COUNT(Captions); ++Index)
        {
            if (!ResourceValues[Index]->GetText().EqualTo(Captions[Index])) { ResourceValues[Index]->SetText(Captions[Index]); }
        }
        const TCHAR* ResearchHint = bExpanded ? TEXT("Forschung pro Simulationsminute") : TEXT("Forschungsvorrat");
        const FText ResourceHint=FText::FromString(Ui(Empire->Race.Name)+FPaxLocalization::Format(TEXT(" · Energie / Legierungen / %s / %s"),
            *FPaxLocalization::Translate(FString(CampaignCurrencyCaption())), *FPaxLocalization::Translate(FString(ResearchHint))));
        if(!ResourceBand->GetToolTipText().EqualTo(ResourceHint))FPaxUiTheme::SetToolTipText(ResourceBand, ResourceHint);
        const auto* ActiveCanon=FPaxResearchCatalog::Tech(Empire->ResearchTechId);
        const auto* ActiveLegacy=FPaxCampaignCatalog::Tech(Empire->ResearchTechId);
        const FString ActiveName=ActiveCanon?Ui(ActiveCanon->Name):ActiveLegacy?Ui(ActiveLegacy->Name):FString();
        const auto* GoalTech=FPaxResearchCatalog::Tech(Empire->ResearchGoalTechId);
        const int32 GoalQueueCount=static_cast<int32>(Empire->ResearchGoalQueue.size());
        if(Empire->ResearchGoalTechId!=0)
        {
            ObservedResearchGoalId=Empire->ResearchGoalTechId;
            ResearchGoalOutcomeNotice.Empty();
        }
        else if(ObservedResearchGoalId!=0)
        {
            const int32 EndedGoalId=ObservedResearchGoalId;
            ObservedResearchGoalId=0;
            const auto* EndedTech=FPaxResearchCatalog::Tech(EndedGoalId);
            if(EndedTech&&GoalQueueCount==0)
            {
                ResearchGoalOutcomeNotice=Domain->HasTech(Empire->Id,EndedGoalId)
                    ?FPaxLocalization::Format(TEXT("Forschungsziel abgeschlossen: %s"),*Ui(EndedTech->Name))
                    :FPaxLocalization::Format(TEXT("Forschungsziel abgebrochen: %s"),*Ui(EndedTech->Name));
            }
        }
        const FString BannerTitle=ActiveName.IsEmpty()?FPaxLocalization::Translate(TEXT("Keine Forschung aktiv")):FPaxLocalization::Format(TEXT("Forschung: %s"),*ActiveName);
        FString BannerMeta;
        int32 ResearchPercent=0;
        float ResearchFraction=0.f;
        if(!ActiveName.IsEmpty())
        {
            const int32 Cost=bExpanded&&ActiveCanon?Domain->GetResearchCostFP(Empire->Id,ActiveCanon->Id):ActiveLegacy?ActiveLegacy->ResearchCost:0;
            const int64 Work=Domain->GetResearchWork(Empire->Id,Empire->ResearchTechId);
            ResearchFraction=Cost>0?FMath::Clamp(static_cast<float>((Work/24000.0)/Cost),0.f,1.f):0.f;
            ResearchPercent=Cost>0?FMath::Clamp(static_cast<int32>(ResearchFraction*100.f),0,100):0;
            BannerMeta=FPaxLocalization::Translate(Domain->IsResearchPaused(Empire->Id)?TEXT("Pausiert"):TEXT("Forschung"))+FString::Printf(TEXT(" · %d %%"),ResearchPercent);
            const int64 EtaTicks=Domain->GetResearchEtaTicks(Empire->Id);
            if(EtaTicks>0)
            {
                const int64 EtaSeconds=FMath::Max<int64>(1,FMath::CeilToInt64(static_cast<double>(EtaTicks)*FPaxCampaign::TickSeconds));
                BannerMeta+=TEXT(" · ")+FPaxLocalization::Format(TEXT("noch ca. %lld:%02lld"),static_cast<long long>(EtaSeconds/60),static_cast<long long>(EtaSeconds%60));
            }
        }
        if(GoalTech)
        {
            BannerMeta+=(BannerMeta.IsEmpty()?FString():TEXT(" · "))+FPaxLocalization::Format(TEXT("Ziel: %s"),*Ui(GoalTech->Name));
            if(bExpanded)
            {
                const auto GoalPath=Domain->GetResearchGoalPath(Empire->Id,Empire->ResearchGoalTechId);
                if(!GoalPath.empty())
                {
                    const auto GoalPlan=Domain->PlanResearchGoal(Empire->Id,Empire->ResearchGoalTechId);
                    if(GoalPlan.CurrentStepOrdinal>0 && GoalPlan.TotalSteps>0)
                    {
                        BannerMeta+=TEXT(" · ")+FPaxLocalization::Format(TEXT("Schritt %d/%d"),GoalPlan.CurrentStepOrdinal,GoalPlan.TotalSteps);
                    }
                    if(GoalPlan.bBlockedByOtherProject && Empire->ResearchTechId)
                    {
                        const auto* BlockingTech=FPaxResearchCatalog::Tech(Empire->ResearchTechId);
                        BannerMeta+=TEXT(" · ")+FPaxLocalization::Format(TEXT("wartet auf %s"),BlockingTech?*Ui(BlockingTech->Name):*FString::FromInt(Empire->ResearchTechId));
                    }
                    const int32 RemainingSteps=static_cast<int32>(GoalPath.size());
                    BannerMeta+=TEXT(" · ")+(RemainingSteps==1?FPaxLocalization::Format(TEXT("Weg: noch %d Schritt"),RemainingSteps)
                        :FPaxLocalization::Format(TEXT("Weg: noch %d Schritte"),RemainingSteps));
                }
            }
        }
        if(Empire&&Empire->ResearchGoalQueue.size()>1) {BannerMeta+=(BannerMeta.IsEmpty()?FString():TEXT(" · "))+FPaxLocalization::Format(TEXT("Warteschlange: %d"),static_cast<int32>(Empire->ResearchGoalQueue.size()));}
        if(!ResearchGoalOutcomeNotice.IsEmpty()) {BannerMeta+=(BannerMeta.IsEmpty()?FString():TEXT(" · "))+ResearchGoalOutcomeNotice;}
        SetTextIfChanged(CurrentResearchTitle,BannerTitle);
        SetTextIfChanged(CurrentResearchMeta,BannerMeta);
        if(CurrentResearchProgress)
        {
            const bool bResearchShown=!ActiveName.IsEmpty();
            const float ProgressValue=bResearchShown?ResearchFraction:0.f;
            CurrentResearchProgress->SetPercent(ProgressValue);
            CurrentResearchProgress->SetFillColorAndOpacity(Domain->IsResearchPaused(Empire->Id)?FPaxUiTheme::Secondary():FPaxUiTheme::MetricColor(EPaxUiMetric::Research));
            SetVisibilityIfChanged(CurrentResearchProgress,bResearchShown?ESlateVisibility::HitTestInvisible:ESlateVisibility::Collapsed);
            if(UWidget* ProgressParent=CurrentResearchProgress->GetParent())
            { SetVisibilityIfChanged(ProgressParent,bResearchShown?ESlateVisibility::HitTestInvisible:ESlateVisibility::Collapsed); }
        }
        ResearchBannerBaseColor=ActiveName.IsEmpty()?FPaxUiTheme::Secondary():FPaxUiTheme::MetricColor(EPaxUiMetric::Research);
        const FString BannerKey=ActiveName.IsEmpty()
            ?FString::Printf(TEXT("idle:%s"),*ResearchGoalOutcomeNotice)
            :FString::Printf(TEXT("tech:%d"),Empire->ResearchTechId);
        if(!bResearchBannerKeyValid) {bResearchBannerKeyValid=true;ResearchBannerPulseKey=BannerKey;}
        else if(ResearchBannerPulseKey!=BannerKey)
        {
            ResearchBannerPulseKey=BannerKey;
            ResearchBannerPulseAge=0.f;
            bResearchBannerPulseActive=PaxUiMotion::MotionEnabled();
        }
        if(CurrentResearchTitle)
        {
            const bool bIdle=ActiveName.IsEmpty();
            const FSlateFontInfo TitleFont=FPaxUiTheme::Font(bIdle?20:24,!bIdle,true);
            if(CurrentResearchTitle->GetFont().Size!=TitleFont.Size || CurrentResearchTitle->GetFont().TypefaceFontName!=TitleFont.TypefaceFontName)
            { CurrentResearchTitle->SetFont(TitleFont); }
            const float Pulse=bResearchBannerPulseActive?PaxUiMotion::ResearchBannerPulse(ResearchBannerPulseAge):0.f;
            const FLinearColor TitleColor=FMath::Lerp(ResearchBannerBaseColor,FPaxUiTheme::Ivory(),Pulse);
            CurrentResearchTitle->SetColorAndOpacity(FSlateColor(TitleColor));
        }
    }
    else
    {
        for (UTextBlock* Value : ResourceValues) { Value->SetText(FText::FromString(TEXT("—"))); }
        const FText ResourceHint=FText::FromString(FPaxLocalization::Translate(TEXT("Warte auf Reichsdaten")));
        if(!ResourceBand->GetToolTipText().EqualTo(ResourceHint))FPaxUiTheme::SetToolTipText(ResourceBand, ResourceHint);
    }
    SetTextIfChanged(ClockText, Campaign->GetTimeText());
    const bool bPhysicalCalendar = Domain && Domain->GetState().Setup.PhysicalWorldVersion == 1;
    const FString ClockStatus = Campaign->IsPaused() ? Campaign->GetPauseReason() : FPaxLocalization::Translate(TEXT("Simulation läuft"));
    const FString OrbitStatus = FPaxLocalization::Format(TEXT("Orbit-Zeitraffer: %d× (nur Darstellung, jede Bahn bleibt sichtbar%s)"),
        Campaign->GetPresentationOrbitScale(), Campaign->IsPaused() ? *FPaxLocalization::Translate(TEXT(", angehalten")) : TEXT(""));
    const FString ClockHint = bPhysicalCalendar
        ? FPaxLocalization::Format(TEXT("Astronomischer Kalender\n1 Spielsekunde entspricht %.2f Tagen\nTempo skaliert Forschung, Bau, Bewegung und Kampf gemeinsam.\n%s\n%s"),
            Domain->GetState().Setup.AstronomicalDaysPerSimSecondMillionths / 1000000., *OrbitStatus, *ClockStatus) : ClockStatus;
    const FText ClockTooltip = FText::FromString(ClockHint);
    if (!ClockText->GetToolTipText().EqualTo(ClockTooltip)) { FPaxUiTheme::SetToolTipText(ClockText, ClockTooltip); }
    if (auto* Label = Cast<UTextBlock>(PauseButton->GetContent()))
    {
        const FText Caption = FText::FromString(FPaxLocalization::Translate(Campaign->HasEnded() ? TEXT("Ergebnis")
            : Campaign->IsPaused() ? TEXT("Fortsetzen") : TEXT("Pause")));
        if (!Label->GetText().EqualTo(Caption))
        {
            Label->SetText(Caption);
            FPaxUiTheme::SetToolTipText(PauseButton, Caption);
        }
    }
    if (PauseButton)
    {
        const bool bPausedNow=Campaign->IsPaused() && !Campaign->HasEnded();
        if (PauseButton->IsSelectionMarked()!=bPausedNow) { PauseButton->SetSelectionMarked(bPausedNow); }
    }
    if (ClockText)
    {
        const FLinearColor ClockColor=Campaign->HasEnded()?FPaxUiTheme::Coral()
            : Campaign->IsPaused()?FPaxUiTheme::Amber():FPaxUiTheme::Ivory();
        ClockText->SetColorAndOpacity(FSlateColor(ClockColor));
    }
    RefreshPlanningPause();
    if (TempoButton)
    {
        if (UWidget* Cell = TempoButton->GetParent(); Cell && Cell->GetParent())
        {
            SetVisibilityIfChanged(Cell->GetParent(), Campaign->HasEnded() ? ESlateVisibility::Collapsed : ESlateVisibility::Visible);
        }
        SetTextIfChanged(Cast<UTextBlock>(TempoButton->GetContent()), UPaxCampaignSubsystem::SpeedLabel(Campaign->GetSpeed()));
    }
    if (OrbitButton)
    {
        if (UWidget* Cell = OrbitButton->GetParent(); Cell && Cell->GetParent())
        {
            SetVisibilityIfChanged(Cell->GetParent(), bPhysicalCalendar && !Campaign->HasEnded()
                ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
        }
        SetTextIfChanged(Cast<UTextBlock>(OrbitButton->GetContent()),
            FPaxLocalization::Format(TEXT("Bahn %d×"), Campaign->GetPresentationOrbitScale()));
    }
}

void UPaxAppShellWidget::PickDefaults()
{
    if (!Campaign || !Campaign->GetCampaign()) { return; }
    const auto& State = Campaign->GetCampaign()->GetState();
    if (!Campaign->GetCampaign()->FindPlanet(SelectedPlanetId))
    {
        for (const auto& Planet : State.Planets)
        {
            if (Planet.OwnerEmpireId == Campaign->GetPlayerEmpireId())
            {
                SelectedPlanetId = Planet.Id;
                SelectedSystemId = Planet.SystemId;
                break;
            }
        }
    }
    if (!Campaign->GetCampaign()->FindShip(SelectedShipId))
    {
        for (const auto& Ship : State.Ships)
        {
            if (Ship.OwnerEmpireId == Campaign->GetPlayerEmpireId() && Ship.Hull > 0) { SelectedShipId = Ship.Id; break; }
        }
    }
    if (!Campaign->GetCampaign()->FindDesign(SelectedDesignId, SelectedDesignRevision))
    {
        for (const auto& Design : State.Designs)
        {
            if (Design.OwnerEmpireId == Campaign->GetPlayerEmpireId())
            {
                SelectedDesignId = Design.Id;
                SelectedDesignRevision = Design.Revision;
                break;
            }
        }
    }
    if (State.Setup.bExpandedCatalog && Draft.HullId<1000)
    {
        const FPaxCampaignDesign* Template=nullptr;
        for (const auto& Design:State.Designs)
        {
            if (Design.OwnerEmpireId!=Campaign->GetPlayerEmpireId()) {continue;}
            if (!Template) {Template=&Design;}
            if (!Design.ModuleIds.empty()) {Template=&Design;break;}
        }
        if (Template) {Draft=*Template;Draft.Id=0;Draft.Revision=0;Draft.Name="Spitze I";}
    }
    if (!bHasComparisonBase) {Draft.OwnerEmpireId=Campaign->GetPlayerEmpireId();ComparisonBase=Draft;bHasComparisonBase=true;}
}

void UPaxAppShellWidget::SetFleetSelection(const TArray<int32>& ShipIds)
{
    const TArray<int32, TInlineAllocator<FPaxCampaign::MaxCommandShips>> Previous(FleetSelection);
    FleetSelection.Reset();
    const auto* Domain=Campaign?Campaign->GetCampaign():nullptr;
    for (int32 Id:ShipIds)
    {
        const auto* Ship=Domain?Domain->FindShip(Id):nullptr;
        if (Ship&&Ship->OwnerEmpireId==Campaign->GetPlayerEmpireId()&&Ship->Hull>0&&FleetSelection.Num()<FPaxCampaign::MaxCommandShips) {FleetSelection.AddUnique(Id);}
    }
    FleetSelection.Sort();
    if (!std::equal(Previous.begin(), Previous.end(), FleetSelection.begin(), FleetSelection.end()))
    {
        if (CurrentScreen == EPaxAppScreen::Planet || CurrentScreen == EPaxAppScreen::Battle) { bPageDirty = true; }
    }
    if(FleetSelection.IsEmpty()&&bShipInspector){bShipInspector=false;SetInspectorExpanded(false);}
    RefreshFleetTray();
    if (JumpPreviewTarget > 0) { RefreshJumpPreview(); }
}

void UPaxAppShellWidget::SetJumpPreviewTarget(int32 SystemId)
{
    if (SystemId == JumpPreviewTarget) { return; }
    JumpPreviewTarget = SystemId;
    RefreshJumpPreview();
}

void UPaxAppShellWidget::RefreshJumpPreview()
{
    JumpPreviewShort.Empty();
    JumpPreviewDetails.Empty();
    const auto* Domain = Campaign && Campaign->HasActiveGame() ? Campaign->GetCampaign() : nullptr;
    if (Domain && JumpPreviewTarget > 0 && !FleetSelection.IsEmpty())
    {
        const auto* System = Domain->FindSystem(JumpPreviewTarget);
        const FString Name = System ? Ui(System->Name) : FString::FromInt(JumpPreviewTarget);
        FPaxCampaignCommand Command;
        Command.Kind = EPaxCampaignCommandKind::Navigate;
        Command.EmpireId = Campaign->GetPlayerEmpireId();
        Command.DestinationSystemId = JumpPreviewTarget;
        Command.ShipIds.assign(FleetSelection.begin(), FleetSelection.end());
        const FPaxCampaignTravelPreview Preview = Domain->PreviewTravel(Command);
        if (!Preview.Result)
        {
            JumpPreviewShort = FPaxLocalization::Format(TEXT("Flugziel %s · gesperrt"), *Name);
            JumpPreviewDetails = JumpPreviewShort + TEXT("\n") + FPaxLocalization::Translate(Ui(Preview.Result.Message));
        }
        else
        {
            const int32 Seconds = FMath::RoundToInt(Preview.SlowestTransitTicks * FPaxCampaign::TickSeconds);
            JumpPreviewShort = FPaxLocalization::Format(TEXT("Flugziel %s · %d s"), *Name, Seconds);
            JumpPreviewDetails = FPaxLocalization::Format(TEXT("Direktflug nach %s\nAnkunft in %d s · %d Schiffe"),
                *Name, Seconds, static_cast<int32>(Preview.Ships.size()))
                + TEXT("\n") + FPaxLocalization::Translate(TEXT("Pro Flug höchstens drei Systemverbindungen."));
        }
    }
    if (FleetSelectionText)
    {
        RefreshFleetTray();
    }
}

void UPaxAppShellWidget::SetSelectedFleetNumber(int32 Number)
{
    const int32 Next=FMath::Clamp(Number,0,9);const bool Changed=SelectedFleetNumber!=Next;
    SelectedFleetNumber=Next;RefreshFleetTray();if(Changed&&bShipInspector&&CurrentScreen==EPaxAppScreen::Galaxy){RefreshPage();}
    if (CurrentScreen==EPaxAppScreen::Fleet) {bPageDirty=true;}
}

void UPaxAppShellWidget::RefreshFleetTray()
{
    if (!FleetTray||!Campaign) {return;}
    const auto* Domain=Campaign->GetCampaign();
    int32 Living=0;
    for (int32 Id:FleetSelection) {const auto* Ship=Domain->FindShip(Id);if (Ship&&Ship->Hull>0) {++Living;}}
    const bool bCanAssign = CurrentScreen == EPaxAppScreen::Fleet && Living > 0 && OnFleetGroupRequested.IsBound()
        && Campaign->IsNetworkSynchronized() && !Campaign->HasEnded();
    if (!bCanAssign) { bFleetGroupAssignmentArmed = false; }
    if (FleetGroupAssignMode && CurrentScreen == EPaxAppScreen::Fleet)
    {
        FleetGroupAssignMode->GetParent()->SetVisibility(bCanAssign ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
        FleetGroupAssignMode->SetIsEnabled(bCanAssign);
        const FText Caption = FText::FromString(FPaxLocalization::Translate(bFleetGroupAssignmentArmed ? TEXT("Zuweisung abbrechen") : TEXT("Gruppe belegen")));
        auto* Label = CastChecked<UTextBlock>(FleetGroupAssignMode->GetContent());
        if (!Label->GetText().EqualTo(Caption)) { Label->SetText(Caption); }
    }
    uint64 OrderSignature=Domain->GetState().Tick;
    for(int32 Id:FleetSelection)
    {
        OrderSignature=OrderSignature*1099511628211ULL+static_cast<uint64>(Id);
        if(const auto* Ship=Domain->FindShip(Id))
        {
            // Commands can change while paused, without advancing State.Tick.
            for(int32 Value:{static_cast<int32>(Ship->OrderKind),Ship->DestinationSystemId,Ship->TransitTicks,
                Ship->NavigationPlanetId,Ship->AttackTargetShipId,Ship->DefensePlanetId,Ship->BattleId,
                Ship->TargetShipId,Ship->RetreatTicks,Ship->bRetreating?1:0,Ship->bNavigationArrived?1:0,Ship->Hull>0?1:0,
                Ship->bSiegeOrder?1:0})
            {OrderSignature=OrderSignature*1099511628211ULL+static_cast<uint64>(Value);}
            OrderSignature=OrderSignature*1099511628211ULL+Ship->PlanetLandingCompleteTick;
            OrderSignature=OrderSignature*1099511628211ULL+Ship->PlanetFireReadyTick;
        }
    }
    if(OrderSignature!=SelectionOrderSignature)
    {
        SelectionOrderSignature=OrderSignature;CachedSelectionOrder.Empty();TArray<FString> Orders;
        for(int32 Id:FleetSelection)
        {const auto* Ship=Domain->FindShip(Id);if(Ship&&Ship->Hull>0) {Orders.AddUnique(DescribeShipOrder(*Ship));}}
        if(Orders.Num()==1) {CachedSelectionOrder=Orders[0];}
        else if(Orders.Num()>1) {CachedSelectionOrder=FPaxLocalization::Format(TEXT("%d verschiedene Aufträge"),Orders.Num());}
    }
    if (FleetSelectionText)
    {
        const bool bPreview = CurrentScreen == EPaxAppScreen::Galaxy && JumpPreviewTarget > 0 && !JumpPreviewShort.IsEmpty();
        const FString SelectionText = (bFleetGroupAssignmentArmed ? FPaxLocalization::Translate(TEXT("Gruppe belegen · unten 1–9 antippen"))
            : FPaxLocalization::Format(TEXT("%d / %d Schiffe ausgewählt"), Living, FPaxCampaign::MaxCommandShips)
                + (CachedSelectionOrder.IsEmpty() ? FString() : TEXT(" · ") + CachedSelectionOrder))
            + (bPreview ? TEXT(" · ") + JumpPreviewShort : FString());
        SetTextIfChanged(FleetSelectionText, SelectionText);
        const FString Tip = bPreview && !JumpPreviewDetails.IsEmpty() ? JumpPreviewDetails : SelectionText;
        if (FleetSelectionText->GetToolTipText().ToString() != Tip)
        { FPaxUiTheme::SetToolTipText(FleetSelectionText, FText::FromString(Tip)); }
    }
    for (const auto& Pair:FleetGroupButtons)
    {
        const auto* Group=Domain->GetFleet(Campaign->GetPlayerEmpireId(),Pair.Key);
        const int32 Count=Group?static_cast<int32>(Group->ShipIds.size()):0;
        if (auto* Label = Cast<UTextBlock>(Pair.Value->GetContent()))
        {
            const FString Caption = Count > 0 ? FString::Printf(TEXT("%d·%d"), Pair.Key, Count) : FString::FromInt(Pair.Key);
            if (Label->GetText().ToString() != Caption) { Label->SetText(FText::FromString(Caption)); }
        }
        Pair.Value->SetIsEnabled(OnFleetGroupRequested.IsBound()&&(Count>0||Living>0));
        const bool bSelected = Pair.Key == SelectedFleetNumber;
        const bool bSelectedStyle = Pair.Value->IsSelectionMarked();
        if (bSelected != bSelectedStyle) { FPaxUiTheme::ApplyButton(Pair.Value.Get(), EPaxUiTone::Navigation, bSelected); }
    }
}

void UPaxAppShellWidget::RefreshPage()
{
    if (!Pages || !Bodies.Contains(CurrentScreen)) { return; }
    bScrollAreasDirty = true;
    // Pages that refresh in place (setup, options) return before the end; the deck
    // rules are always rebuilt on the next arranged tick.
    bMenuNavigationDirty = true;
    if (CurrentScreen == EPaxAppScreen::Galaxy)
    {
        BuildGalaxy();
        if (HoloSystemWidget) { HoloSystemWidget->Refresh(); }
        RefreshSalvage();
        RefreshDiscovery();
        PageAge = 0;
        return;
    }
    if (CurrentScreen == EPaxAppScreen::Title) { RefreshHeader(); return; }
    // Typed setup and design names are not replaced by clock notifications.
    if (CurrentScreen == EPaxAppScreen::NewGame) { return; }
    if (CurrentScreen == EPaxAppScreen::Options)
    {
        if (!OptionsMenuDeck) { BuildOptions(); }
        RefreshOptionsControls();
        return;
    }
    if (CurrentScreen == EPaxAppScreen::Research) { RefreshResearch(); return; }
    if (CurrentScreen == EPaxAppScreen::Shipyard && DesignNameInput) { Draft.Name = Sim(DesignNameInput->GetText().ToString()); }
    WorkspaceGates.Reset();
    WorkspaceGateScreen = CurrentScreen;

    FName FocusedAction = NAME_None;
    int32 FocusedId = 0, FocusedAux = 0;
    auto* FocusOwner = IsInViewport() ? GetOwningPlayer() : nullptr;
    if (FocusOwner && !bGamepadMapPresentation)
    {
        UWidgetTree::ForWidgetAndChildren(Bodies[CurrentScreen], [&](UWidget* Widget)
        {
            if (auto* Button = Cast<UPaxShellActionButton>(Widget); Button && Button->HasUserFocus(FocusOwner))
            { FocusedAction = Button->Action; FocusedId = Button->Id; FocusedAux = Button->Aux; }
        });
    }
    UScrollBox* PageScroll = Scrolls.FindRef(CurrentScreen);
    const float Offset = PageScroll ? PageScroll->GetScrollOffset() : 0.f;
    if (CurrentScreen != EPaxAppScreen::Battle) { Bodies[CurrentScreen]->ClearChildren(); }
    switch (CurrentScreen)
    {
    case EPaxAppScreen::Save: BuildSlots(true); break;
    case EPaxAppScreen::Load: BuildSlots(false); break;
    case EPaxAppScreen::Multiplayer: BuildMultiplayer(); break;
    case EPaxAppScreen::Planet: BuildPlanet(); break;
    case EPaxAppScreen::Research: BuildResearch(); break;
    case EPaxAppScreen::Shipyard: BuildShipyard(); break;
    case EPaxAppScreen::Fleet: BuildFleet(); break;
    case EPaxAppScreen::Battle: BuildBattle(); break;
    case EPaxAppScreen::Empire: BuildEmpire(); break;
    default: break;
    }
    UScrollBox* UpdatedScroll = Scrolls.FindRef(CurrentScreen);
    if (UpdatedScroll) { UpdatedScroll->SetScrollOffset(Offset); }
    if (CurrentScreen == EPaxAppScreen::Planet && YardJobToReveal.IsSet())
    {
        const FPlanetJobTarget Target = YardJobToReveal.GetValue();
        YardJobToReveal.Reset();
        const FPlanetJobReadout* Job = Target.PlanetId == SelectedPlanetId
            ? PlanetJobReadouts.FindByPredicate([Target](const FPlanetJobReadout& Readout) { return Readout.Id == Target.JobId; })
            : nullptr;
        if (UTextBlock* Countdown = Job ? Job->Remaining.Get() : nullptr; UpdatedScroll && Countdown)
        {
            UpdatedScroll->ScrollWidgetIntoView(Countdown, false, EDescendantScrollDestination::Center);
        }
    }
    else if (CurrentScreen == EPaxAppScreen::Planet && BuildingOfferToReveal.IsSet())
    {
        const FPlanetBuildingTarget Target = BuildingOfferToReveal.GetValue();
        BuildingOfferToReveal.Reset();
        if (UpdatedScroll && Target.PlanetId == SelectedPlanetId)
        {
            for (const TWeakObjectPtr<UPaxShellActionButton>& Entry : PlanetCommands)
            {
                auto* Offer = Entry.Get();
                if (Offer && Offer->Action == TEXT("Build") && Offer->Id == Target.BuildingId)
                {
                    UpdatedScroll->ScrollWidgetIntoView(Offer, false, EDescendantScrollDestination::Center);
                    break;
                }
            }
        }
    }
    WorkspaceKey = WorkspaceStructure();
    if (FocusOwner && !FocusedAction.IsNone())
    {
        UWidgetTree::ForWidgetAndChildren(Bodies[CurrentScreen], [&](UWidget* Widget)
        {
            if (auto* Button = Cast<UPaxShellActionButton>(Widget); Button && Button->Action == FocusedAction
                && Button->Id == FocusedId && Button->Aux == FocusedAux && Button->GetIsEnabled() && Button->IsVisible())
            { Button->SetUserFocus(FocusOwner); }
        });
    }
    PageAge = 0;
}

FPaxCampaignCommand UPaxAppShellWidget::Command(EPaxCampaignCommandKind Kind) const
{
    FPaxCampaignCommand Result;
    Result.Kind = Kind;
    Result.EmpireId = Campaign ? Campaign->GetPlayerEmpireId() : 0;
    Result.PlanetId = SelectedPlanetId;
    Result.ShipId = SelectedShipId;
    Result.DesignId = SelectedDesignId;
    Result.Revision = SelectedDesignRevision;
    return Result;
}

FPaxCampaignCommand UPaxAppShellWidget::MakeBattleSelectionCommand(EPaxCampaignCommandKind Kind) const
{
    auto Result = Command(Kind);
    const auto* Domain = Campaign ? Campaign->GetCampaign() : nullptr;
    if (!Domain || CurrentScreen != EPaxAppScreen::Battle) { return Result; }
    for (int32 Id : FleetSelection)
    {
        const auto* Ship = Domain->FindShip(Id);
        if (Ship && Ship->Hull > 0 && Ship->OwnerEmpireId == Result.EmpireId && Ship->BattleId == SelectedBattleId)
        { Result.ShipIds.push_back(Id); }
    }
    if (Result.ShipIds.size() <= 1) { Result.ShipIds.clear(); }
    else { Result.ShipId = 0; }
    return Result;
}

FPaxCampaignCommand UPaxAppShellWidget::MakeEscortCommand(int32 TargetShipId) const
{
    FPaxCampaignCommand Result;
    Result.Kind = EPaxCampaignCommandKind::EscortShip;
    Result.EmpireId = Campaign ? Campaign->GetPlayerEmpireId() : 0;
    Result.DefinitionId = SelectedBattleId;
    Result.ShipId = FleetSelection.Num() == 1 && FleetSelection[0] == SelectedShipId ? SelectedShipId : 0;
    Result.TargetShipId = TargetShipId;
    return Result;
}

FPaxCampaignCommand UPaxAppShellWidget::MakeAutoResolveCommand(int32 BattleId) const
{
    FPaxCampaignCommand Result;
    Result.Kind = EPaxCampaignCommandKind::AutoResolve;
    Result.EmpireId = Campaign ? Campaign->GetPlayerEmpireId() : 0;
    Result.BattleId = BattleId;
    return Result;
}

FPaxCampaignCommand UPaxAppShellWidget::MakeOrbitDefenseCommand(int32 PlanetId) const
{
    auto Result = Command(EPaxCampaignCommandKind::DefendOrbit);
    Result.PlanetId = PlanetId;
    Result.ShipIds.assign(FleetSelection.begin(), FleetSelection.end());
    if (Result.ShipIds.empty() && SelectedShipId > 0) { Result.ShipIds.push_back(SelectedShipId); }

    const auto* Domain = Campaign ? Campaign->GetCampaign() : nullptr;
    const auto* Fleet = Domain && SelectedFleetNumber > 0 ? Domain->GetFleet(Result.EmpireId, SelectedFleetNumber) : nullptr;
    // A badge can select the local members of a split fleet. Only the whole
    // group selection should change its standing orbit defense.
    if (Fleet && Result.ShipIds.size() == Fleet->ShipIds.size()
        && std::is_permutation(Result.ShipIds.begin(), Result.ShipIds.end(), Fleet->ShipIds.begin()))
    {
        Result.DefinitionId = SelectedFleetNumber;
        Result.ShipIds.clear();
    }
    return Result;
}

FString UPaxAppShellWidget::Availability(const FPaxCampaignResult& Result) const
{
    return Result.Ok() ? FPaxLocalization::Translate(TEXT("Bereit")) : FPaxLocalization::Translate(Ui(Result.Message));
}

FString UPaxAppShellWidget::TechRequirement(int32 TechId) const
{
    if (TechId == 0) { return FPaxLocalization::Translate(TEXT("Grundausstattung")); }
    const auto* Tech = FPaxCampaignCatalog::Tech(TechId);
    const FString Name = Tech ? Ui(Tech->Name) : FString::FromInt(TechId);
    const bool Known = Campaign && Campaign->GetCampaign() && Campaign->GetCampaign()->HasTech(Campaign->GetPlayerEmpireId(), TechId);
    return FPaxLocalization::Format(Known ? TEXT("Erforscht: %s") : TEXT("Benötigt: %s"), *Name);
}

bool UPaxAppShellWidget::Submit(FPaxCampaignCommand Cmd)
{
    if (!Campaign) { return false; }
    const bool Ok = Campaign->SubmitCommand(Cmd);
    if (auto* Audio = UPaxGameAudioSubsystem::Get(this)) { Audio->NotifyOrderResult(Ok); }
    NotifyResult(Ok, Campaign->IsCommandPending() ? TEXT("Befehl an den Host gesendet · warte auf Bestätigung.") : TEXT("Befehl angenommen."));
    if (CurrentScreen == EPaxAppScreen::Planet)
    {
        RefreshHeader();
        RefreshPlanetInspector();
    }
    else if (CurrentScreen == EPaxAppScreen::Empire && Cmd.Kind == EPaxCampaignCommandKind::FreePort
        && RefreshLiveWorkspace())
    {
        // Harbor actions change the retained rows and their availability. Keep
        // the live Slate focus path and scroll position when their parent is stable.
        RefreshHeader();
    }
    else { Refresh(); }
    return Ok;
}

void UPaxAppShellWidget::NotifyResult(bool bSuccess, const FString& SuccessText)
{
    LastShellFeedback = FPaxLocalization::Translate(bSuccess ? SuccessText : Campaign ? Campaign->GetLastError() : FString(TEXT("Keine Kampagne gebunden.")));
    if (StatusText) { StatusText->SetText(FText::FromString(LastShellFeedback)); FPaxUiTheme::SetToolTipText(StatusText, FText::FromString(LastShellFeedback)); }
    // Command rejection already owns its contextual SFX cue. This layer is the
    // menu/error acknowledgement for every other result, including save/load/join.
    if (!bSuccess) { if (auto* Audio = UPaxGameAudioSubsystem::Get(this)) { Audio->NotifyError(TEXT("Result")); } }
}

void UPaxAppShellWidget::SetOrderFeedback(const FString& Feedback)
{
    if (LastOrderFeedback == Feedback) { return; }
    LastOrderFeedback = Feedback;
    const FString Message = FPaxLocalization::Translate(Feedback.IsEmpty() ? (LastShellFeedback.IsEmpty() ? FString(TEXT("Bereit.")) : LastShellFeedback) : Feedback);
    if (StatusText) { StatusText->SetText(FText::FromString(Message)); FPaxUiTheme::SetToolTipText(StatusText, FText::FromString(Message)); }
}

void UPaxAppShellWidget::Confirm(const FString& Message, FName Action, int32 Id, UPaxShellActionButton* PreviousAction)
{
    QuickJumpInput=nullptr; QuickJumpResults=nullptr; QuickJumpCount=nullptr; QuickJumpFeedback=nullptr; QuickJumpEntries.Reset();
    bHelpOpen = false;
    bDecisionModalOpen = false; DecisionModalEventId = 0;
    DecisionEventScrollSize = nullptr; DecisionEventScrollCap = -1.f; DecisionEventScrollOwner.Reset();
    ModalHost->ClearChildren();
    Heading(ModalHost, TEXT("Bestätigen"), Message);
    auto* Row = WidgetTree->ConstructWidget<UHorizontalBox>();
    ModalHost->AddChildToVerticalBox(Row)->SetPadding(FMargin(0, 12, 0, 0));
    const TCHAR* Label = TEXT("Kampagne beginnen");
    if (Action == TEXT("Quit")) { Label = TEXT("Spiel beenden"); }
    else if (Action == TEXT("AutoResolveBattle")) { Label = TEXT("Gefecht auflösen"); }
    else if (Action == TEXT("SaveNow")) { Label = TEXT("Überschreiben"); }
    else if (Action == TEXT("LoadNow")) { Label = TEXT("Spielstand laden"); }
    else if (Action == TEXT("HostNow")) { Label = TEXT("LAN-Partie hosten"); }
    auto* Cancel = Button(MenuActionCell(Row), TEXT("Abbrechen"), TEXT("CloseModal"));
    auto* Accept = Button(MenuActionCell(Row), Label, Action, Id);
    for (const auto Direction : {EUINavigation::Left, EUINavigation::Right, EUINavigation::Next, EUINavigation::Previous})
    {
        Cancel->SetNavigationRuleExplicit(Direction, Accept);
        Accept->SetNavigationRuleExplicit(Direction, Cancel);
    }
    for (const auto Direction : {EUINavigation::Up, EUINavigation::Down})
    {
        Cancel->SetNavigationRuleBase(Direction, EUINavigationRule::Stop);
        Accept->SetNavigationRuleBase(Direction, EUINavigationRule::Stop);
    }
    OpenModal(PreviousAction, Cancel);
}

void UPaxAppShellWidget::OpenModal(UPaxShellActionButton* PreviousAction, UWidget* InitialFocus)
{
    ModalPreviousAction = PreviousAction;
    ModalLayer->SetVisibility(ESlateVisibility::Visible);
    ModalFrame->SetVisibility(ESlateVisibility::Visible);
    FadeWorkspace(ModalFrame, EPaxMotion::Modal);
    if (InitialFocus && GetOwningPlayer() && IsInViewport()) { InitialFocus->SetUserFocus(GetOwningPlayer()); }
}

void UPaxAppShellWidget::CloseModal(bool bRestoreFocus)
{
    if (!ModalFrame) { return; }
    const bool WasOpen = ModalFrame->GetVisibility() != ESlateVisibility::Collapsed;
    bHelpOpen = false;
    if (!WasOpen) { bDecisionModalOpen = false; DecisionModalEventId = 0; ModalPreviousAction.Reset(); return; }
    // An open decision event can only be dismissed by choosing an answer.
    if (bDecisionModalOpen) { return; }
    DecisionModalEventId = 0;
    // The click that dismisses a modal must not immediately activate the page
    // underneath it; real presses are held for this short window instead.
    BlockUserInputFor(static_cast<float>(FPaxInputBuffer::DismissLockSeconds()));
    const TWeakObjectPtr<UPaxShellActionButton> Previous = ModalPreviousAction;
    ModalPreviousAction.Reset();
    // The layer stops taking input at once; the frame itself finishes fading first.
    if (ModalLayer) { ModalLayer->SetVisibility(ESlateVisibility::HitTestInvisible); }
    CloseSurface(ModalFrame, EPaxMotion::ModalClose, [this, bRestoreFocus, Previous]()
    {
        if (ModalFrame) { ModalFrame->SetVisibility(ESlateVisibility::Collapsed); }
        if (ModalLayer) { ModalLayer->SetVisibility(ESlateVisibility::Collapsed); }
        if (bRestoreFocus && FSlateApplication::IsInitialized())
        {
            UWidget* FocusTarget = Previous.Get();
            if (!FocusTarget || !FocusTarget->IsVisible() || !FocusTarget->GetIsEnabled()) { FocusTarget = this; }
            if (auto* Player = GetOwningPlayer(); Player && IsInViewport()) { FocusTarget->SetUserFocus(Player); }
            else { FSlateApplication::Get().SetKeyboardFocus(FocusTarget->TakeWidget()); }
        }
    });
}

void UPaxAppShellWidget::RestoreSetupFocus(bool bHadFocus, UPaxShellActionButton* Replacement)
{
    if (!bHadFocus || !Replacement) { return; }
    if (auto* Player = GetOwningPlayer(); Player && Replacement->IsInViewport())
    {
        Replacement->SetUserFocus(Player);
    }
    else if (FSlateApplication::IsInitialized())
    {
        FSlateApplication::Get().SetKeyboardFocus(Replacement->TakeWidget(), EFocusCause::SetDirectly);
    }
}

void UPaxAppShellWidget::CaptureSetupForm()
{
    if (SeedInput) { SeedDraft = SeedInput->GetText().ToString(); }
    if (SystemChoice) { Setup.SystemCount = FCString::Atoi(*SystemChoice->GetSelectedOption()); }
    if (Setup.PlayerRace.PresetId == -1 && RaceNameInput)
    {
        CustomName = RaceNameInput->GetText().ToString();
        Setup.PlayerRace.Name = Sim(CustomName);
        Setup.PlayerRace.TraitIds = CustomTraits;
        if (CustomBaseRaceChoice) {Setup.VisualStyle=FMath::Clamp(CustomBaseRaceChoice->GetSelectedIndex(),0,2);}
    }
}

void UPaxAppShellWidget::BuildNewGame()
{
    auto* Body = Bodies[EPaxAppScreen::NewGame].Get();
    const float ScrollOffset = NewGameMenuDeck && Scrolls.FindRef(EPaxAppScreen::NewGame)
        ? Scrolls.FindRef(EPaxAppScreen::NewGame)->GetScrollOffset() : 0.f;
    Body->ClearChildren();
    ResetMenuDensityTracking();
    NewGameRaceButtons.Reset();
    NewGameFrontierButton = nullptr;
    NewGameTraitBudget = nullptr;
    CustomBaseRaceChoice=nullptr;CustomBaseRaceInfo=nullptr;
    Heading(Body, TEXT("Neues Spiel"), TEXT("Bestimme deine Spezies und die Größe der Galaxie."));
    NewGameMenuDeck = MenuDeck(Body, EPaxAppScreen::NewGame, TEXT("NewGameMenuScroll"));
    auto* Galaxy = MenuSection(NewGameMenuDeck);
    Heading(Galaxy, TEXT("Galaxie"), TEXT("Gleicher Seed erzeugt dieselbe Ausgangslage."));
    SeedInput = Input(Galaxy, SeedDraft, TEXT("Ganzzahliger Seed"), TEXT("SetupSeed"));
    Text(Galaxy, TEXT("Systeme"));
    SystemChoice = WidgetTree->ConstructWidget<UComboBoxString>(UComboBoxString::StaticClass(), TEXT("SetupSystemCount"));
    StyleChoice(SystemChoice);
    for (const TCHAR* Count : {TEXT("8"), TEXT("16"), TEXT("32")}) { SystemChoice->AddOption(Count); }
    SystemChoice->SetSelectedOption(FString::FromInt(Setup.SystemCount));
    AddMenuField(Galaxy, SystemChoice, FMargin(0, 0, 0, 8));
    Text(Galaxy, TEXT("Startlage"));
    NewGameFrontierButton = Button(Galaxy,
        Setup.FrontierSectorVersion == 1 ? TEXT("Grenzsektor-Krise · An") : TEXT("Grenzsektor-Krise · Aus"),
        TEXT("FrontierSetup"), 0, 0, TEXT("SetupFrontier"));
    FPaxUiTheme::ApplyButton(NewGameFrontierButton, EPaxUiTone::Navigation, Setup.FrontierSectorVersion == 1);
    Text(Galaxy, Setup.FrontierSectorVersion == 1
        ? TEXT("Du beginnst mit Sol und einer eigenen Frontier-Kolonie in einem Nachbarsystem. Deren Krise öffnet nach 2:30 Spielzeit.")
        : TEXT("Du beginnst nur mit Sol. Die optionale Krise fügt eine zweite eigene Kolonie in einem Nachbarsystem hinzu."), 12, true);
    FPaxUiTheme::SetToolTipText(NewGameFrontierButton, FText::FromString(
        TEXT("Aus: Standardstart mit einer Heimatkolonie. An: Zusätzlich eine Frontier-Kolonie in einem Nachbarsystem; die Krise startet nach 600 Simulationsschritten (2:30).")));
    auto* Races = MenuSection(NewGameMenuDeck);
    Heading(Races, TEXT("Spezies"), TEXT("Jede Spezies hat eigene Forschungswege und Schiffsrümpfe."));
    for (const auto& Race : FPaxCampaignCatalog::ExpandedRaces())
    {
        auto* Choice=Button(Races,SetupRaceLabel(Race.PresetId-2),TEXT("Race"),Race.PresetId);
        NewGameRaceButtons.Add(Race.PresetId, Choice);
        FPaxUiTheme::ApplyButton(Choice,EPaxUiTone::Navigation,Setup.PlayerRace.PresetId==Race.PresetId);
        if (const auto* Profile=SetupRaceProfile(Race.PresetId-2)) {CompactHiddenTexts.Add(Text(Races,Ui(Profile->Description),14,true));FPaxUiTheme::SetToolTipText(Choice, FText::FromString(Ui(Race.Name)+TEXT("\n")+Ui(Profile->Description)));}
    }
    auto* OwnRace = Button(Races, TEXT("Eigenes Volk"), TEXT("Race"), -1);
    FPaxUiTheme::ApplyButton(OwnRace, EPaxUiTone::Navigation, Setup.PlayerRace.PresetId == -1);
    NewGameRaceButtons.Add(-1, OwnRace);
    auto* Custom = MenuSection(NewGameMenuDeck, true);
    if (Setup.PlayerRace.PresetId == -1)
    {
        Heading(Custom, TEXT("Eigenes Volk"), TEXT("Wähle die Basis und passe ihre Merkmale an."));
        RaceNameInput = Input(Custom, CustomName, TEXT("Name des Volkes"), TEXT("CustomRaceName"));
        Text(Custom,TEXT("Basisrasse"),18);
        CustomBaseRaceChoice=WidgetTree->ConstructWidget<UComboBoxString>(UComboBoxString::StaticClass(),TEXT("CustomBaseRace"));
        StyleChoice(CustomBaseRaceChoice);
        for (int32 Basis=0;Basis<3;++Basis) {CustomBaseRaceChoice->AddOption(SetupRaceLabel(Basis));}
        CustomBaseRaceChoice->SetSelectedIndex(FMath::Clamp(Setup.VisualStyle,0,2));
        AddMenuField(Custom, CustomBaseRaceChoice, FMargin(0, 0, 0, 8));
        CustomBaseRaceChoice->OnSelectionChanged.AddDynamic(this,&UPaxAppShellWidget::HandleCustomBaseRaceChanged);
        CustomBaseRaceInfo=Text(Custom,SetupRaceDescription(Setup.VisualStyle),14,true);
        CompactHiddenTexts.Add(CustomBaseRaceInfo);
        FPaxUiTheme::SetToolTipText(CustomBaseRaceChoice, FText::FromString(SetupRaceDescription(Setup.VisualStyle)));
        Text(Custom,TEXT("Eigene Merkmale"),20);
        int32 Spent = 0;
        for (const auto& Trait : FPaxCampaignCatalog::Traits())
        {
            const bool Selected = std::find(CustomTraits.begin(), CustomTraits.end(), Trait.Id) != CustomTraits.end();
            if (Selected) { Spent += Trait.Points; }
            const FString TraitLabel = FString::Printf(TEXT("%s (%+d)"), *Ui(Trait.Name), Trait.Points);
            auto* TraitButton = Button(Custom, TraitLabel, TEXT("Trait"), Trait.Id);
            FPaxUiTheme::ApplyButton(TraitButton, EPaxUiTone::Navigation, Selected);
            FPaxUiTheme::SetToolTipText(TraitButton, FText::FromString(TraitLabel + TEXT("\n") + Ui(Trait.Description)));
            CompactHiddenTexts.Add(Text(Custom, Ui(Trait.Description), 14, true));
        }
        NewGameTraitBudget = Text(Custom, FPaxLocalization::Format(TEXT("Merkmalspunkte · %d / %d"), Spent, FPaxCampaignCatalog::CustomTraitBudget));
    }
    else
    {
        RaceNameInput = nullptr;
        Heading(Custom, Ui(Setup.PlayerRace.Name), SetupRaceDescription(Setup.PlayerRace.PresetId-2));
        Text(Custom, Setup.FrontierSectorVersion == 1
            ? TEXT("Du startest mit deiner Heimatkolonie, einer Frontier-Kolonie in einem Nachbarsystem, einem Labor und einer kleinen Flotte.")
            : TEXT("Du startest mit einer Kolonie, einem Labor und einer kleinen Flotte."), 14, true);
    }
    {
        // Difficulty and campaign goal live inside the page's single scrollable card so the
        // compact New Game layout keeps its fold buffer at 960x540.
        {
            auto* Gap = WidgetTree->ConstructWidget<USpacer>();
            Gap->SetSize(FVector2D(0.f, 8.f));
            Gap->SetVisibility(ESlateVisibility::HitTestInvisible);
            Custom->AddChildToVerticalBox(Gap);
        }
        Heading(Custom, TEXT("Schwierigkeit und Partieziel"), TEXT("Die Schwierigkeit steuert die gegnerische KI. Das Partieziel beendet die Partie, sobald es erreicht ist. Beide gelten fest für die neue Partie."));
        const auto* Prefs = UPaxGameUserSettings::GetPaxSettings();
        const int32 Difficulty = Prefs ? Prefs->GetAiAggression() : 1;
        const TCHAR* DifficultyNames[] = {TEXT("Rekrut"), TEXT("Offizier"), TEXT("Admiral")};
        const TCHAR* DifficultyHints[] = {
            TEXT("Die KI bleibt defensiv: Sie späht ab 300 s, greift nur bei zwei Schiffen Überzahl an und baut höchstens so viele Kriegsschiffe wie der Gegner. Bei aktivem Partieziel: Wirtschaft und Forschung 20 % langsamer, Geschenke höchstens alle 120 s, Forschungs- und Wirtschaftsgebäude nur bei Forschungs- oder Wirtschaftsziel alle 90 s (bei Vorherrschaft alle 60 s)."),
            TEXT("Die KI balanciert Ausbau und Angriff: Sie späht ab 150 s, greift mit einem Schiff Überzahl an und baut ein Kriegsschiff mehr als der Gegner. Bei aktivem Partieziel: Wirtschaft und Forschung mit normalem Tempo, Geschenke höchstens alle 60 s, Forschungs- und Wirtschaftsgebäude alle 60 s."),
            TEXT("Die KI rüstet auf und greift früh an: Sie späht ab 75 s, greift schon bei Gleichstand an und baut zwei Kriegsschiffe mehr als der Gegner. Bei aktivem Partieziel: Wirtschaft und Forschung 20 % schneller, Geschenke höchstens alle 24 s, Forschungs- und Wirtschaftsgebäude nur bei Forschungs- oder Wirtschaftsziel alle 45 s (bei Vorherrschaft alle 60 s).")};
        for (int32 Index = 0; Index < 3; ++Index)
        {
            auto* Choice = Button(Custom, DifficultyNames[Index], TEXT("Difficulty"), Index, 0, FName(*FString::Printf(TEXT("SetupDifficulty%d"), Index)));
            FPaxUiTheme::ApplyButton(Choice, EPaxUiTone::Navigation, Difficulty == Index);
            FPaxUiTheme::SetToolTipText(Choice, FText::FromString(FString::Printf(TEXT("%s · %s"),
                *FPaxLocalization::Translate(FString(DifficultyNames[Index])), *FPaxLocalization::Translate(FString(DifficultyHints[Index])))));
        }
        Text(Custom, DifficultyHints[FMath::Clamp(Difficulty, 0, 2)], 13, true, TEXT("SetupDifficultySummary"));
        Text(Custom, TEXT("Partieziel"), 18);
        const int32 ChosenGoal = Prefs ? Prefs->GetCampaignGoal() : UPaxGameUserSettings::DefaultCampaignGoal;
        for (int32 Index = 0; Index < 4; ++Index)
        {
            const FString GoalLabel = FPaxCampaignGoalTracker::GoalName(static_cast<EPaxCampaignGoal>(Index));
            auto* Choice = Button(Custom, GoalLabel, TEXT("CampaignGoal"), Index, 0, FName(*FString::Printf(TEXT("SetupGoal%d"), Index)));
            FPaxUiTheme::ApplyButton(Choice, EPaxUiTone::Navigation, ChosenGoal == Index);
            FPaxUiTheme::SetToolTipText(Choice, FText::FromString(FPaxCampaignGoalTracker::Description(static_cast<EPaxCampaignGoal>(Index))));
        }
        Text(Custom, FPaxCampaignGoalTracker::Description(static_cast<EPaxCampaignGoal>(FMath::Clamp(ChosenGoal, 0, 3))), 13, true, TEXT("SetupGoalSummary"));
        Text(Custom, ChosenGoal == 0
            ? TEXT("Endlosspiel: keine Warnstufen, kein Sieg durch ein Ziel. Die Partie endet nur durch Ausschaltung.")
            : TEXT("Gilt fest für diese Partie. Warnung bei 75 % und 90 %, Sieg bei 100 %."), 12, true, TEXT("SetupGoalRuleHint"));
    }
    const auto ValidRace = FPaxCampaignCatalog::ValidateRace(Setup.PlayerRace);
    if (auto* Scroll = Scrolls.FindRef(EPaxAppScreen::NewGame).Get()) { Scroll->SetScrollOffset(ScrollOffset); }
    NewGameFeedback = Text(Body, ValidRace.Ok() ? FString() : Availability(ValidRace), 13);
    NewGameFeedback->SetColorAndOpacity(FSlateColor(FPaxUiTheme::Coral()));
    NewGameFeedback->SetVisibility(ValidRace.Ok() ? ESlateVisibility::Collapsed : ESlateVisibility::HitTestInvisible);
    auto* Footer = WidgetTree->ConstructWidget<UHorizontalBox>();
    Body->AddChildToVerticalBox(Footer);
    Button(MenuActionCell(Footer), TEXT("Zurück"), TEXT("Route"), static_cast<int32>(EPaxAppScreen::Title), 0, TEXT("NewGameBack"));
    // The authoritative race and seed are also checked at activation.
    Button(MenuActionCell(Footer), TEXT("Kampagne beginnen"), TEXT("AskStart"), 0, 0, TEXT("StartCampaign"), Campaign != nullptr);
    ApplyCompactMenuDensity();
    MenuScrollByScreen.Add(EPaxAppScreen::NewGame, MenuScrollOwner);
}

void UPaxAppShellWidget::SetNewGameFeedback(const FString& Message)
{
    if (CurrentScreen == EPaxAppScreen::NewGame && NewGameFeedback)
    {
        SetTextIfChanged(NewGameFeedback, Message);
        SetVisibilityIfChanged(NewGameFeedback, Message.IsEmpty() ? ESlateVisibility::Collapsed : ESlateVisibility::HitTestInvisible);
    }
}

void UPaxAppShellWidget::HandleCustomBaseRaceChanged(FString Value,ESelectInfo::Type Method)
{
    if (Setup.PlayerRace.PresetId!=-1||!CustomBaseRaceChoice) {return;}
    Setup.VisualStyle=FMath::Clamp(CustomBaseRaceChoice->GetSelectedIndex(),0,2);
    if (auto* Audio = UPaxGameAudioSubsystem::Get(this)) { Audio->NotifyRaceSelect(Setup.VisualStyle); }
    // Keep the live name field and its focus while changing only the racial
    // profile text. The selected base is persisted through the existing setup.
    if (CustomBaseRaceInfo) {CustomBaseRaceInfo->SetText(FText::FromString(SetupRaceDescription(Setup.VisualStyle)));}
    if (CustomBaseRaceChoice) {FPaxUiTheme::SetToolTipText(CustomBaseRaceChoice, FText::FromString(SetupRaceDescription(Setup.VisualStyle)));}
}

void UPaxAppShellWidget::BuildSlots(bool bSave)
{
    auto* Body = Bodies[bSave ? EPaxAppScreen::Save : EPaxAppScreen::Load].Get();
    ResetMenuDensityTracking();
    Heading(Body, bSave ? TEXT("Spiel speichern") : TEXT("Spiel laden"),
        TEXT("Fünf Speicherplätze und die letzten drei automatischen Speicherstände."));
    if (!Campaign) { Text(Body, TEXT("Keine Kampagnenverwaltung verfügbar.")); return; }
    auto* Deck = MenuDeck(Body, bSave ? EPaxAppScreen::Save : EPaxAppScreen::Load,
        bSave ? TEXT("SaveSlotList") : TEXT("LoadSlotList"));
    if (bSave) { SaveMenuDeck = Deck; } else { LoadMenuDeck = Deck; }
    {
        auto* TransferCard = MenuSection(Deck);
        Heading(TransferCard, TEXT("Export und Import"), TEXT("Sicherungsdatei für Spielstände. Leer lassen für den Standardordner."));
        TransferPathInput = Input(TransferCard, SaveTransferPath, TEXT("Dateipfad (leer = Standardordner)"), TEXT("SaveTransferPath"));
    }
    for (const auto& SaveInfo : Campaign->GetSaveSlots())
    {
        // The automatic saves are loaded from the load page, never overwritten by the manual save page.
        if (bSave && SaveInfo.Slot >= UPaxCampaignSubsystem::AutosaveSlot) { continue; }
        auto* SlotCard = MenuSection(Deck);
        if (auto* CardFrame = Cast<UPaxHullPanel>(SlotCard->GetParent())) { CardFrame->SetPadding(FMargin(12, bSave ? 5 : 4)); }
        Heading(SlotCard, FString::Printf(TEXT("Slot %d · %s"), SaveInfo.Slot, SaveInfo.bExists ? *SaveInfo.Title : *FPaxLocalization::Translate(TEXT("Leer"))), SaveInfo.Detail);
        const bool bClient = Campaign->IsNetworkClient();
        const bool bManual = SaveInfo.Slot >= 1 && SaveInfo.Slot < UPaxCampaignSubsystem::AutosaveSlot;
        const bool Allowed = !bClient && (bSave ? Campaign->HasActiveGame() : SaveInfo.bExists && SaveInfo.bValid);
        const FString Reason = bClient ? FString(TEXT("Der Host verwaltet lokale Spielstände."))
            : !bSave && !SaveInfo.bExists ? FString(TEXT("Dieser Speicherplatz ist leer."))
            : !bSave && !SaveInfo.bValid ? FString(TEXT("Der Spielstand kann nicht geladen werden.")) : FString();
        Button(SlotCard, bSave ? TEXT("Hier speichern") : TEXT("Spielstand laden"), bSave ? TEXT("AskSave") : TEXT("AskLoad"),
            SaveInfo.Slot, 0, NAME_None, Allowed, Reason);
        if (!Reason.IsEmpty()) { Text(SlotCard, Reason, 12, true); }
        auto* TransferRow = WidgetTree->ConstructWidget<UHorizontalBox>();
        SlotCard->AddChildToVerticalBox(TransferRow);
        auto AddTransferButton = [&](const FString& Label, FName Action, bool bEnabled, const FString& Tip)
        {
            auto* TransferButton = Button(nullptr, Label, Action, SaveInfo.Slot, 0, NAME_None, bEnabled, Tip);
            auto* TransferSize = WidgetTree->ConstructWidget<USizeBox>();
            TransferSize->SetMinDesiredHeight(PLATFORM_ANDROID ? FPaxUiTheme::AndroidTouchTarget : 32.f);
            TransferSize->SetContent(TransferButton);
            auto* Layout = TransferRow->AddChildToHorizontalBox(TransferSize);
            Layout->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
            Layout->SetPadding(FMargin(2, 0, 2, 0));
        };
        const bool bExportAllowed = !bClient && SaveInfo.bExists && SaveInfo.bValid;
        const FString ExportTip = bClient ? FString(TEXT("Der Host verwaltet lokale Spielstände."))
            : !SaveInfo.bExists ? FString(TEXT("Dieser Speicherplatz ist leer."))
            : !SaveInfo.bValid ? FString(TEXT("Der Spielstand kann nicht geladen werden.")) : FString();
        AddTransferButton(TEXT("Export"), TEXT("ExportSlot"), bExportAllowed, ExportTip);
        if (bManual)
        {
            const FString ImportTip = bClient ? FString(TEXT("Der Host verwaltet lokale Spielstände.")) : FString();
            const FName ImportAction = SaveInfo.bExists ? FName(TEXT("AskImport")) : FName(TEXT("ImportSlot"));
            AddTransferButton(TEXT("Import"), ImportAction, !bClient, ImportTip);
        }
    }
    Button(Body, TEXT("Zurück"), TEXT("Route"), static_cast<int32>(EPaxAppScreen::Title));
    ApplyCompactMenuDensity();
}

void UPaxAppShellWidget::BuildMultiplayer()
{
    FString Address = AddressInput ? AddressInput->GetText().ToString() : TEXT("127.0.0.1");
    auto* Body = Bodies[EPaxAppScreen::Multiplayer].Get();
    ResetMenuDensityTracking();
    Heading(Body, TEXT("Mehrspieler · LAN"), TEXT("Zwei Spieler · der Host verwaltet die Kampagne und prüft alle Befehle."));
    auto* Deck = MenuDeck(Body, EPaxAppScreen::Multiplayer, TEXT("LanMenuScroll"));
    LanMenuDeck = Deck;
    auto* Host = MenuSection(Deck);
    Heading(Host, TEXT("Kampagne hosten"), TEXT("Die unter Neues Spiel gewählte Spezies und Galaxie werden verwendet."));
    Text(Host, FPaxLocalization::Format(TEXT("Seed %s · %d Systeme · %s"), *SeedDraft, Setup.SystemCount, *Ui(Setup.PlayerRace.Name)));
    Button(Host, TEXT("Startauswahl bearbeiten"), TEXT("Route"), static_cast<int32>(EPaxAppScreen::NewGame));
    Button(Host, TEXT("LAN-Partie hosten"), TEXT("AskHost"), 0, 0, NAME_None, Campaign != nullptr && !Campaign->IsNetworkClient());
    auto* Join = MenuSection(Deck);
    Heading(Join, TEXT("Beitreten"), TEXT("Adresse des Hosts, optional mit Port (z. B. 192.168.0.10:7777)."));
    AddressInput = Input(Join, Address, TEXT("Hostadresse"), TEXT("CampaignHostAddress"));
    Button(Join, TEXT("Verbinden"), TEXT("Join"), 0, 0, NAME_None, Campaign != nullptr);
    Text(Join, Campaign ? Campaign->GetNetworkStatus() : TEXT("Keine Netzwerkverwaltung verfügbar."));
    Button(Body, TEXT("Zurück"), TEXT("Route"), static_cast<int32>(EPaxAppScreen::Title));
    ApplyCompactMenuDensity();
}

void UPaxAppShellWidget::BuildOptions()
{
    auto* Body = Bodies[EPaxAppScreen::Options].Get();
    ResetMenuDensityTracking();
    Heading(Body, TEXT("Optionen"), TEXT("Audio, Oberfläche, Gefechtsfeedback und Ereignispause wirken sofort. Anzeigeänderungen übernimmst du unten."));
    OptionsMenuDeck = MenuDeck(Body, EPaxAppScreen::Options, TEXT("OptionsMenuScroll"));
    // One full-width scrollable settings card keeps every option readable at
    // 960x540 and at large text sizes without clipping labels in narrow columns.
    auto* OptionsCard = MenuSection(OptionsMenuDeck, true);
    for (UWidget* CardWidget = OptionsCard; CardWidget; CardWidget = CardWidget->GetParent())
    {
        if (auto* CardSize = Cast<USizeBox>(CardWidget))
        {
            CardSize->SetWidthOverride(MenuWrapWidth());
            break;
        }
    }
    Heading(OptionsCard, TEXT("Anzeige"), FString());
    const auto AddOptionRow = [this](UVerticalBox* Section,
        const TArray<TPair<FString, FName>>& Choices)
    {
        auto* Row = WidgetTree->ConstructWidget<UHorizontalBox>();
        auto* RowLayout = Section->AddChildToVerticalBox(Row);
        RowLayout->SetHorizontalAlignment(HAlign_Fill);
        TArray<UPaxShellActionButton*> Controls;
        for (int32 Index = 0; Index < Choices.Num(); ++Index)
        {
            auto* Column = WidgetTree->ConstructWidget<UVerticalBox>();
            if (auto* ColumnSlot = Row->AddChildToHorizontalBox(Column))
            {
                ColumnSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
                if (Index > 0) { ColumnSlot->SetPadding(FMargin(4, 0, 0, 0)); }
            }
            Controls.Add(Button(Column, Choices[Index].Key, Choices[Index].Value));
        }
        return Controls;
    };
    OptionValues.Add(TEXT("Resolution"), Button(OptionsCard, TEXT("Auflösung"), TEXT("Resolution")));
    OptionValues.Add(TEXT("WindowMode"), Button(OptionsCard, TEXT("Fenstermodus"), TEXT("WindowMode")));
    OptionValues.Add(TEXT("Quality"), Button(OptionsCard, TEXT("Grafikqualität"), TEXT("Quality")));
    Button(OptionsCard, TEXT("Aktive Anzeige laden"), TEXT("ResetOptions"));
    Heading(OptionsCard, TEXT("Oberfläche"), FString());
    const auto ThemeRow = AddOptionRow(OptionsCard, {
        {TEXT("Neon-Konsole"), TEXT("InterfaceTheme")}, {TEXT("Retro-Sonnenuntergang"), TEXT("InterfaceTheme")}});
    for (int32 Id = 0; Id < 2; ++Id)
    {
        auto* Choice = ThemeRow[Id];
        Choice->InitializeAction(TEXT("InterfaceTheme"), Id, 0);
        FPaxUiTheme::SetToolTipText(Choice, FText::FromString(Id ? TEXT("Koralle · Violett · Gold") : TEXT("Cyan · Violett · Eis")));
        OptionThemes.Add(Choice);
    }
    OptionValues.Add(TEXT("ReducedMotion"), Button(OptionsCard, TEXT("Menüanimation reduzieren"), TEXT("ReducedMotion")));
#if !PLATFORM_ANDROID
    OptionValues.Add(TEXT("EdgeScroll"), Button(OptionsCard, TEXT("Kanten-Scrollen"), TEXT("EdgeScroll")));
#endif
    const auto InterfaceRow = AddOptionRow(OptionsCard, {
        {TEXT("Sprache"), TEXT("Language")}, {TEXT("Textgröße"), TEXT("TextScale")},
        {TEXT("Bildrate"), TEXT("FrameRate")}});
    OptionValues.Add(TEXT("Language"), InterfaceRow[0]);
    OptionValues.Add(TEXT("TextScale"), InterfaceRow[1]);
    OptionValues.Add(TEXT("FrameRate"), InterfaceRow[2]);
    Heading(OptionsCard, TEXT("Zeiger"), TEXT("Eigene Zeiger für Aktion, Text, Ziel, Karte und Größenänderung. Zeiger auf ein Feld führen."));
    {
        const TArray<EMouseCursor::Type>& CursorTypes = UPaxCursorWidget::ThemedCursorTypes();
        const TCHAR* CursorLabels[] = {
            TEXT("Standard"), TEXT("Aktion"), TEXT("Text"), TEXT("Ziel"), TEXT("Karte"), TEXT("Ziehen"),
            TEXT("Gesperrt"), TEXT("Vier-Wege"), TEXT("Breite"), TEXT("Höhe"), TEXT("Diag. ↘"), TEXT("Diag. ↙")};
        static_assert(UE_ARRAY_COUNT(CursorLabels) == 12, "Pointer preview must label every themed cursor type.");
        for (int32 Row = 0; Row < 2; ++Row)
        {
            TArray<TPair<FString, FName>> Choices;
            for (int32 Column = 0; Column < 6; ++Column)
            {
                Choices.Add(TPair<FString, FName>(CursorLabels[Row * 6 + Column], FName(TEXT("CursorPreview"))));
            }
            const TArray<UPaxShellActionButton*> PreviewRow = AddOptionRow(OptionsCard, Choices);
            for (int32 Column = 0; Column < PreviewRow.Num(); ++Column)
            {
                const int32 TypeIndex = Row * 6 + Column;
                UPaxShellActionButton* Cell = PreviewRow[Column];
                Cell->InitializeAction(TEXT("CursorPreview"), TypeIndex, 0);
                Cell->SetCursorOverride(CursorTypes.IsValidIndex(TypeIndex) ? CursorTypes[TypeIndex] : EMouseCursor::Default);
                // Hovering the field is the preview, so it needs no duplicate text bubble.
                FPaxUiTheme::SetToolTipText(Cell, FText::GetEmpty());
            }
        }
    }
    Heading(OptionsCard, TEXT("Audio"), FString());
    for (int32 Bus = 0; Bus < static_cast<int32>(EPaxAudioBus::Count); ++Bus)
    {
        auto* Audio = Button(OptionsCard, FString(), TEXT("AudioVolume"), Bus);
        FPaxUiTheme::SetToolTipText(Audio, FText::FromString(TEXT("Zum nächsten Pegel wechseln. Aus, −36, −24, −18, −12, −6 oder 0 dB.")));
        OptionAudio.Add(Audio);
    }
    Heading(OptionsCard, TEXT("Ereignispause"), TEXT("Markierte Ereignisse pausieren."));
    Heading(OptionsCard, TEXT("Gefechtsfeedback"), TEXT("Shake, Hitstop und Pad-Puls; Audio und Zahlen bleiben sichtbar."));
    OptionValues.Add(TEXT("CombatImpact"), Button(OptionsCard, TEXT("Gefechts-Impact"), TEXT("CombatImpact")));
    OptionValues.Add(TEXT("CombatShake"), Button(OptionsCard, TEXT("Kamera-Shake"), TEXT("CombatShake")));
    OptionValues.Add(TEXT("CombatHitstop"), Button(OptionsCard, TEXT("Treffer-Hitstop"), TEXT("CombatHitstop")));
    OptionValues.Add(TEXT("HapticStrength"), Button(OptionsCard, TEXT("Haptik-Stärke"), TEXT("HapticStrength")));
    const auto FeedbackRow = AddOptionRow(OptionsCard, {
        {TEXT("Haptik-Mono"), TEXT("HapticMono")}, {TEXT("KI-Verhalten"), TEXT("AiAggression")}});
    OptionValues.Add(TEXT("HapticMono"), FeedbackRow[0]);
    OptionValues.Add(TEXT("AiAggression"), FeedbackRow[1]);
    for (int32 Kind = 0; Kind <= static_cast<int32>(EPaxCampaignEventKind::JumpDetected); ++Kind)
    {
        OptionPauses.Add(Button(OptionsCard, EventName(static_cast<EPaxCampaignEventKind>(Kind)), TEXT("AutoPause"), Kind));
    }
    auto* Footer = WidgetTree->ConstructWidget<UHorizontalBox>();
    Body->AddChildToVerticalBox(Footer);
    // Status and credits share the footer instead of another band below the deck; the
    // deck viewport keeps that height as fold buffer.
    auto* FooterStatus = WidgetTree->ConstructWidget<UVerticalBox>();
    auto* FooterStatusLayout = Footer->AddChildToHorizontalBox(FooterStatus);
    FooterStatusLayout->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
    FooterStatusLayout->SetVerticalAlignment(VAlign_Center);
    FooterStatusLayout->SetPadding(FMargin(0, 0, 8, 0));
    Text(FooterStatus, TEXT("ISS · NASA VTAD | Erde · NASA Earth Observatory"), 11, true);
    OptionFeedback = Text(FooterStatus, FString(), 13);
    OptionFeedback->SetVisibility(ESlateVisibility::Collapsed);
    Button(MenuActionCell(Footer), TEXT("Zurück"), TEXT("Route"), static_cast<int32>(EPaxAppScreen::Title));
    Button(MenuActionCell(Footer), TEXT("Anzeige anwenden"), TEXT("ApplyOptions"));
    ApplyCompactMenuDensity();
    MenuScrollByScreen.Add(EPaxAppScreen::Options, MenuScrollOwner);
}

void UPaxAppShellWidget::RefreshOptionsControls()
{
    if (!OptionsMenuDeck) { return; }
    const auto SetValue = [this](FName Key, const FString& Value)
    {
        if (auto* Control = OptionValues.FindRef(Key).Get())
        {
            const FString Localized = FPaxLocalization::Translate(Value);
            SetTextIfChanged(Cast<UTextBlock>(Control->GetContent()), Localized);
            if (Control->GetToolTipText().ToString() != Localized) { FPaxUiTheme::SetToolTipText(Control, FText::FromString(Localized)); }
        }
    };
    const TCHAR* Modes[] = {TEXT("Vollbild"), TEXT("Randlos"), TEXT("Fenster")};
    const TCHAR* Quality[] = {TEXT("Niedrig"), TEXT("Mittel"), TEXT("Hoch"), TEXT("Episch")};
    SetValue(TEXT("Resolution"), FPaxLocalization::Format(TEXT("Auflösung · %s"), *PendingResolution));
    SetValue(TEXT("WindowMode"), FPaxLocalization::Format(TEXT("Fenstermodus · %s"), *FPaxLocalization::Translate(FString(Modes[FMath::Clamp(PendingWindowMode, 0, 2)]))));
    SetValue(TEXT("Quality"), FPaxLocalization::Format(TEXT("Grafikqualität · %s"), *FPaxLocalization::Translate(FString(Quality[FMath::Clamp(PendingQuality, 0, 3)]))));

    const auto* Preferences = UPaxGameUserSettings::GetPaxSettings();
    const bool bEnglish = FPaxLocalization::CurrentLanguage()==1;
    SetValue(TEXT("FrameRate"), FString(bEnglish?TEXT("Frame rate · "):TEXT("Bildrate · "))
        + FString::Printf(TEXT("%d fps"), FMath::RoundToInt(Preferences ? Preferences->GetFrameRateLimit() : 60.f)));
    SetValue(TEXT("Language"), FString(bEnglish?TEXT("Language · "):TEXT("Sprache · ")) + FPaxLocalization::LanguageLabel(Preferences ? Preferences->GetLanguage() : 0));
    SetValue(TEXT("TextScale"), FString(bEnglish?TEXT("Text size · "):TEXT("Textgröße · "))
        + FString::Printf(TEXT("%d %%"), FMath::RoundToInt((Preferences ? Preferences->GetTextScale() : 1.f) * 100.f)));
    const TCHAR* AiNames[] = {TEXT("Defensiv"), TEXT("Ausgeglichen"), TEXT("Aggressiv")};
    SetValue(TEXT("AiAggression"), FString(bEnglish?TEXT("AI behavior · "):TEXT("KI-Verhalten · "))
        + FPaxLocalization::Translate(AiNames[FMath::Clamp(Preferences ? Preferences->GetAiAggression() : 1, 0, 2)]));
    const int32 Theme = Preferences ? Preferences->GetInterfaceTheme() : 0;
    const bool ReducedMotion = Preferences && Preferences->GetReducedMenuMotion();
    SetNavigationStyle(OptionValues.FindRef(TEXT("ReducedMotion")), ReducedMotion);
#if !PLATFORM_ANDROID
    const bool EdgeScroll = Preferences == nullptr || Preferences->GetEdgeScrollEnabled();
    SetValue(TEXT("EdgeScroll"), FString(TEXT("Kanten-Scrollen · ")) + (EdgeScroll ? TEXT("an") : TEXT("aus")));
    SetNavigationStyle(OptionValues.FindRef(TEXT("EdgeScroll")), EdgeScroll);
#endif
    const bool Impact = Preferences == nullptr || Preferences->GetCombatImpactEnabled();
    const bool ImpactShake = Preferences == nullptr || Preferences->GetCombatShakeEnabled();
    const bool ImpactHitstop = Preferences == nullptr || Preferences->GetCombatHitstopEnabled();
    SetValue(TEXT("CombatImpact"), FString(TEXT("Gefechts-Impact · ")) + (Impact ? TEXT("an") : TEXT("aus")));
    SetValue(TEXT("CombatShake"), FString(TEXT("Kamera-Shake · ")) + (ImpactShake ? TEXT("an") : TEXT("aus")));
    SetValue(TEXT("CombatHitstop"), FString(TEXT("Treffer-Hitstop · ")) + (ImpactHitstop ? TEXT("an") : TEXT("aus")));
    SetNavigationStyle(OptionValues.FindRef(TEXT("CombatImpact")), Impact);
    SetNavigationStyle(OptionValues.FindRef(TEXT("CombatShake")), ImpactShake);
    SetNavigationStyle(OptionValues.FindRef(TEXT("CombatHitstop")), ImpactHitstop);
    const float HapticGain = Preferences ? Preferences->GetHapticGain() : 1.f;
    const bool HapticMono = Preferences && Preferences->GetHapticMono();
    SetValue(TEXT("HapticStrength"), FPaxLocalization::Format(TEXT("Haptik-Stärke · %.0f %%"), HapticGain * 100.f));
    SetValue(TEXT("HapticMono"), FString(TEXT("Haptik-Mono · ")) + (HapticMono ? TEXT("an") : TEXT("aus")));
    SetNavigationStyle(OptionValues.FindRef(TEXT("AiAggression")), (Preferences ? Preferences->GetAiAggression() : 1) != 1);
    SetNavigationStyle(OptionValues.FindRef(TEXT("HapticStrength")), HapticGain > 0.f);
    SetNavigationStyle(OptionValues.FindRef(TEXT("HapticMono")), HapticMono);
    for (int32 Id = 0; Id < OptionThemes.Num(); ++Id)
    {
        SetNavigationStyle(OptionThemes[Id], Theme == Id);
    }
    const TCHAR* AudioNames[] = {TEXT("Gesamt"), TEXT("Oberfläche"), TEXT("Effekte & Atmosphäre"), TEXT("Meldungen"), TEXT("Musik"), TEXT("Bericht")};
    for (int32 Bus = 0; Bus < OptionAudio.Num(); ++Bus)
    {
        const float Db = Preferences ? Preferences->GetAudioGainDb(static_cast<EPaxAudioBus>(Bus)) : (Bus == 0 ? -6.f : -12.f);
        const FString Level = Db <= -60.f ? FPaxLocalization::Translate(TEXT("aus")) : FString::Printf(TEXT("%.0f dB"), Db);
        SetTextIfChanged(Cast<UTextBlock>(OptionAudio[Bus]->GetContent()), FString::Printf(TEXT("%s · %s"), *FPaxLocalization::Translate(FString(AudioNames[Bus])), *Level));
    }
    const bool CanSetPause = Campaign && !Campaign->IsNetworkClient();
    for (int32 Kind = 0; Kind < OptionPauses.Num(); ++Kind)
    {
        auto* Button = OptionPauses[Kind].Get();
        if (Button->GetIsEnabled() != CanSetPause) { Button->SetIsEnabled(CanSetPause); }
        const bool Marked = Campaign && Campaign->GetAutoPause(Kind);
        SetNavigationStyle(Button, Marked);
        const FString Status = !CanSetPause ? FPaxLocalization::Translate(TEXT("Die Ereignispause stellt der Host ein."))
            : FPaxLocalization::Translate(Marked ? TEXT("Ereignispause an") : TEXT("Ereignispause aus"));
        if (Button->GetToolTipText().ToString() != Status) { FPaxUiTheme::SetToolTipText(Button, FText::FromString(Status)); }
    }
}

TArray<int32> UPaxAppShellWidget::PlanetInspectorKey() const
{
    const auto* Domain = Campaign ? Campaign->GetCampaign() : nullptr;
    const auto* Planet = Domain ? Domain->FindPlanet(SelectedPlanetId) : nullptr;
    if (!Planet) { return {}; }
    const int32 Player = Campaign->GetPlayerEmpireId();
    const auto& State = Domain->GetState();
    TArray<int32> Key{Planet->Id, Planet->OwnerEmpireId, Planet->bDestroyed ? 1 : 0,
        static_cast<int32>(Planet->AnalysisMask), bCompactViewport ? 1 : 0,
        Domain->IsHostile(Player, Planet->OwnerEmpireId) ? 1 : 0};
    for (const auto& World : State.Planets)
    {
        if (World.SystemId == Planet->SystemId && !World.bDestroyed) { Key.Add(World.Id); }
    }
    Key.Add(INDEX_NONE);
    if (Planet->OwnerEmpireId < 0)
    {
        for (const auto& Ship : State.Ships)
        {
            if (Ship.OwnerEmpireId == Player && Ship.SystemId == Planet->SystemId && Ship.Hull > 0) { Key.Add(Ship.Id); }
        }
    }
    Key.Add(INDEX_NONE);
    for (const auto& Building : Planet->Buildings) { Key.Add(Building.TypeId); Key.Add(Building.Level); }
    Key.Add(INDEX_NONE);
    if (const auto* Empire = Domain->FindEmpire(Player))
    {
        for (int32 TechId : Empire->CompletedTechIds) { Key.Add(TechId); }
    }
    if (!Planet->bDestroyed && Planet->OwnerEmpireId == Player)
    {
        Key.Add(Domain->HasShipyard(Player, Planet->Id) ? 1 : 0);
        if (State.Setup.bExpandedCatalog)
        {
            Key.Add(static_cast<int32>(FMath::Clamp<int64>(Domain->GetEffectiveStat(Player, "baukostenReduktion", Planet->Id), 0, 95)));
            Key.Add(static_cast<int32>(FMath::Clamp<int64>(Domain->GetEffectiveStat(Player, "frachtkostenReduktion", Planet->Id), 0, 100)));
            for (const char* Stat : {"habitatfrei", "orbitalaufzug", "materietransmitter"})
            {
                Key.Add(Domain->GetEffectiveStat(Player, Stat, Planet->Id) > 0 ? 1 : 0);
            }
        }
    }
    return Key;
}

FPaxCampaignResult UPaxAppShellWidget::PreparePlanetAssault(FName Action, const FPaxCampaignPlanet& Planet, FPaxCampaignCommand& Order) const
{
    const auto& Domain = *Campaign->GetCampaign();
    Order = FPaxCampaignCommand();
    Order.Kind = EPaxCampaignCommandKind::Ability;
    Order.EmpireId = Campaign->GetPlayerEmpireId();
    Order.PlanetId = Planet.Id;
    if (Campaign->HasEnded()) { return {EPaxCampaignError::Inactive, "Die Kampagne ist beendet."}; }
    if (Action == TEXT("PlanetWar"))
    {
        Order.DefinitionId = static_cast<int32>(EPaxCampaignAbility::DeclareWar);
        Order.X = Planet.OwnerEmpireId;
        return Domain.CanCommand(Order);
    }
    if (FleetSelection.IsEmpty()) { return {EPaxCampaignError::InvalidTarget, "Wähle eigene Schiffe auf der Karte."}; }
    if (Action == TEXT("PlanetSiege") || Action == TEXT("PlanetOrbit"))
    {
        const bool bOrbitOnly = Action == TEXT("PlanetOrbit");
        Order.Kind = bOrbitOnly ? EPaxCampaignCommandKind::Navigate : EPaxCampaignCommandKind::SiegePlanet;
        for (const int32 ShipId : FleetSelection)
        {
            const auto* Ship = Domain.FindShip(ShipId);
            if (bOrbitOnly && Ship && Ship->NavigationPlanetId == Planet.Id && Ship->bNavigationArrived && Ship->TransitTicks == 0)
            {
                // No new navigation command for a ship already there. It could cancel a landing.
                continue;
            }
            Order.ShipIds.push_back(ShipId);
        }
        if (Order.ShipIds.empty()) { return {EPaxCampaignError::InvalidTarget, "Die Auswahl ist bereits im Zielorbit."}; }
        return Domain.CanCommand(Order);
    }

    if (Action == TEXT("PlanetBombard") || Action == TEXT("PlanetCease"))
    {
        if (FleetSelection.Num() != 1) { return {EPaxCampaignError::InvalidTarget, "Wähle genau ein eigenes Schiff."}; }
        Order.ShipId = FleetSelection[0];
        if (Action == TEXT("PlanetCease")) { Order.Kind = EPaxCampaignCommandKind::CeasePlanetAssault; }
        else { Order.DefinitionId = static_cast<int32>(EPaxCampaignAbility::BombardPlanet); }
        return Domain.CanCommand(Order);
    }

    Order.DefinitionId = static_cast<int32>(EPaxCampaignAbility::InvadePlanet);
    const bool bDefenseKnown = HasPlanetTelemetry(Planet, Order.EmpireId);
    FPaxCampaignResult Blocker{EPaxCampaignError::InvalidTarget, "Ein Truppentransporter muss den Zielorbit erreichen."};
    int32 BlockerPriority = -1;
    for (int32 ShipId : FleetSelection)
    {
        Order.ShipId = ShipId;
        const auto Gate = Domain.CanCommand(Order);
        const bool bForceRejected = Gate.Error == EPaxCampaignError::InsufficientLandingForces;
        // A blind attempt can be ordered. Only the simulation resolves its outcome.
        if (Gate || (bForceRejected && !bDefenseKnown)) { return {}; }
        const auto* Ship = Domain.FindShip(ShipId);
        const bool bInOrbit = Ship && Ship->NavigationPlanetId == Planet.Id && Ship->bNavigationArrived;
        const int32 FeedbackPriority = bForceRejected ? 2 : bInOrbit ? 1 : 0;
        if (FeedbackPriority > BlockerPriority)
        {
            Blocker = Gate;
            BlockerPriority = FeedbackPriority;
        }
    }
    return Blocker;
}

void UPaxAppShellWidget::RefreshPlanetInspector()
{
    if (PlanetInspectorState != PlanetInspectorKey())
    {
        RefreshPage();
        return;
    }
    const auto* Domain = Campaign ? Campaign->GetCampaign() : nullptr;
    const auto* Planet = Domain ? Domain->FindPlanet(SelectedPlanetId) : nullptr;
    if (!Planet || Planet->bDestroyed) { return; }
    const auto& State = Domain->GetState();
    const int32 Player = Campaign->GetPlayerEmpireId();

    auto SetText = [](UTextBlock* Label, const FString& Value)
    {
        if (Label && Label->GetText().ToString() != Value) { Label->SetText(FText::FromString(Value)); }
    };
    const auto SetReadout = [&SetText](UTextBlock* Label, const FString& Value)
    {
        if (!Label) { return; }
        SetText(Label, Value);
        const ESlateVisibility Visibility = Value.IsEmpty() ? ESlateVisibility::Collapsed : ESlateVisibility::HitTestInvisible;
        if (Label->GetVisibility() != Visibility) { Label->SetVisibility(Visibility); }
    };
    const auto ShipLabel = [Domain](int32 ShipId)
    {
        const auto* Ship = Domain->FindShip(ShipId);
        const auto* Design = Ship ? Domain->FindDesign(Ship->DesignId, Ship->DesignRevision) : nullptr;
        return Design ? FString::Printf(TEXT("#%d · %s"), ShipId, *FPaxShipIdentity::Label(*Domain, ShipId, Ui(Design->Name))) : FPaxLocalization::Format(TEXT("Schiff #%d"), ShipId);
    };
    const int32 Values[] = {Planet->Population, Planet->Climate, Planet->Defense, Planet->Unrest,
        Planet->Ecology, Planet->FoodStore, Planet->WaterStore};
    for (int32 Index = 0; Index < PlanetMetrics.Num() && Index < UE_ARRAY_COUNT(Values); ++Index)
    {
        SetText(PlanetMetrics[Index].Get(), FText::AsNumber(Values[Index]).ToString());
    }
    RefreshPlanetJobs(*Domain, Planet->Id);
    for (const auto& Entry : PlanetCommands)
    {
        auto* Control = Entry.Get();
        if (!Control) { continue; }
        const bool bSiege = Control->Action == TEXT("PlanetSiege");
        const bool bBombard = Control->Action == TEXT("PlanetBombard");
        const bool bLanding = Control->Action == TEXT("PlanetLand");
        const bool bCancelJob = Control->Action == TEXT("CancelJob");
        const bool bAutoBuild = Control->Action == TEXT("ColonyAutoBuild");
        const bool bAutoBuildFocus = Control->Action == TEXT("ColonyAutoBuildFocus");
        FPaxCampaignCommand Cmd;
        FPaxCampaignResult Gate;
        if (IsPlanetAssaultAction(Control->Action))
        {
            Gate = PreparePlanetAssault(Control->Action, *Planet, Cmd);
        }
        else if (bCancelJob)
        {
            Cmd = Command(EPaxCampaignCommandKind::CancelJob);
            Cmd.PlanetId = 0; Cmd.DefinitionId = Control->Id;
            Gate = Domain->CanCommand(Cmd);
        }
        else if (bAutoBuild)
        {
            Cmd = Command(EPaxCampaignCommandKind::ColonyAutoBuild);
            Cmd.PlanetId = Planet->Id; Cmd.DefinitionId = Planet->bAutoBuild ? 0 : 1;
            Gate = Domain->CanCommand(Cmd);
        }
        else if (bAutoBuildFocus)
        {
            Cmd = Command(EPaxCampaignCommandKind::ColonyAutoBuildFocus);
            Cmd.PlanetId = Planet->Id; Cmd.DefinitionId = Control->Aux;
            Gate = Domain->CanCommand(Cmd);
        }
        else
        {
            const bool bColonize = Control->Action == TEXT("Colonize");
            Cmd = Command(bColonize ? EPaxCampaignCommandKind::Colonize : EPaxCampaignCommandKind::Building);
            if (bColonize) { Cmd.ShipId = Control->Id; }
            else { Cmd.DefinitionId = Control->Id; }
            Gate = Domain->CanCommand(Cmd);
        }
        const bool Allowed = Gate.Ok();
        if (Control->GetIsEnabled() != Allowed) { Control->SetIsEnabled(Allowed); }
        if (bAutoBuildFocus)
        {
            const bool bSelected = Planet->AutoBuildFocus == Control->Aux;
            if (Control->IsSelectionMarked() != bSelected) { FPaxUiTheme::ApplyButton(Control, EPaxUiTone::Navigation, bSelected); }
        }
        auto* Caption = Cast<UTextBlock>(Control->GetContent());
        if (bAutoBuild && Caption)
        {
            const FString CaptionText = FPaxLocalization::Translate(Planet->bAutoBuild ? TEXT("Kolonie-Autobau: AN") : TEXT("Kolonie-Autobau: AUS"));
            if (Caption->GetText().ToString() != CaptionText) { Caption->SetText(FText::FromString(CaptionText)); }
        }
        else if (bAutoBuildFocus && Caption)
        {
            const FString CaptionText = FPaxLocalization::Translate(AutoBuildFocusLabel(Control->Aux));
            if (Caption->GetText().ToString() != CaptionText) { Caption->SetText(FText::FromString(CaptionText)); }
        }
        const FString Label = Caption ? Caption->GetText().ToString() : FString();
        FString Feedback = Availability(Gate);
        if (bAutoBuild && Gate.Ok())
        {
            Feedback = FPaxLocalization::Translate(Planet->bAutoBuild ? TEXT("Autobau ist eingeschaltet.") : TEXT("Autobau ist ausgeschaltet."));
        }
        else if (bAutoBuildFocus && Gate.Ok())
        {
            Feedback = FPaxLocalization::Format(TEXT("Autobau-Schwerpunkt: %s"), *FPaxLocalization::Translate(AutoBuildFocusLabel(Planet->AutoBuildFocus)));
        }
        else if (bCancelJob && Gate.Ok())
        {
            const FPaxCampaignStock Refund = Domain->GetCancelRefund(Control->Id);
            Feedback = FPaxLocalization::Format(TEXT("Erstattung: %d Energie · %d Legierungen · %d Credits"), Refund.Energy, Refund.Alloys, Refund.Influence);
        }
        if (bSiege)
        {
            int32 InOrbit = 0;
            int32 Approaching = 0;
            int32 NextTransit = MAX_int32;
            for (const auto& Ship : State.Ships)
            {
                if (Ship.OwnerEmpireId != Player || Ship.Hull <= 0 || !Ship.bSiegeOrder || Ship.NavigationPlanetId != Planet->Id) { continue; }
                if (Ship.TransitTicks > 0) { NextTransit = FMath::Min(NextTransit, Ship.TransitTicks); }
                if (Ship.bNavigationArrived && !Ship.BattleId) { ++InOrbit; }
                else { ++Approaching; }
            }
            const FString Readout = InOrbit || Approaching
                ? FPaxLocalization::Format(TEXT("Angriffe · %d im Orbit · %d im Anflug"), InOrbit, Approaching) : FString();
            SetReadout(PlanetSiegeReadout.Get(), Readout);
            if (Allowed) { Feedback = FPaxLocalization::Translate(TEXT("Der Angriff beginnt im Zielorbit.")); }
            if (NextTransit != MAX_int32) { Feedback = FPaxLocalization::Format(TEXT("%s\nSystemankunft in %s"), *Feedback, *Seconds(NextTransit)); }
        }
        else if (bBombard)
        {
            FString Readout;
            if (const auto* Ship = Domain->FindShip(Cmd.ShipId))
            {
                FString StateCaption;
                if (Ship->PlanetFireReadyTick > State.Tick && Ship->NavigationPlanetId == Planet->Id)
                {
                    StateCaption = FPaxLocalization::Format(TEXT("Nachladen · %s"), *Seconds(static_cast<int32>(Ship->PlanetFireReadyTick - State.Tick)));
                }
                else if (Allowed) { StateCaption = FPaxLocalization::Translate(TEXT("Einzelsalve bereit")); }
                if (!StateCaption.IsEmpty()) { Readout = FString::Printf(TEXT("#%d · %s"), Ship->Id, *StateCaption); }
                Feedback = ShipLabel(Ship->Id) + TEXT(" · ") + (StateCaption.IsEmpty() ? Feedback : StateCaption);
            }
            SetReadout(PlanetBombardReadout.Get(), Readout);
        }
        else if (bLanding)
        {
            FString Readout;
            const FPaxCampaignShip* NextLanding = nullptr;
            int32 ActiveLandings = 0;
            for (const auto& Ship : State.Ships)
            {
                if (Ship.OwnerEmpireId != Player || Ship.Hull <= 0 || Ship.NavigationPlanetId != Planet->Id
                    || Ship.PlanetLandingCompleteTick <= State.Tick) { continue; }
                ++ActiveLandings;
                if (!NextLanding || Ship.PlanetLandingCompleteTick < NextLanding->PlanetLandingCompleteTick) { NextLanding = &Ship; }
            }
            if (Allowed)
            {
                const bool bAnalyzed = HasPlanetTelemetry(*Planet, Cmd.EmpireId);
                const FString StateCaption = FPaxLocalization::Translate(bAnalyzed ? TEXT("Landung bereit") : TEXT("Verteidigung unbekannt"));
                Feedback = ShipLabel(Cmd.ShipId) + TEXT(" · ") + StateCaption;
                Readout = FString::Printf(TEXT("#%d · %s"), Cmd.ShipId, *StateCaption);
            }
            if (NextLanding)
            {
                const FString Remaining = Seconds(static_cast<int32>(NextLanding->PlanetLandingCompleteTick - State.Tick));
                Readout = FPaxLocalization::Format(TEXT("#%d · Landung · %s"), NextLanding->Id, *Remaining);
                if (ActiveLandings > 1) { Readout += FString::Printf(TEXT(" · +%d"), ActiveLandings - 1); }
                Feedback = ShipLabel(NextLanding->Id) + TEXT(" · ") + FPaxLocalization::Translate(TEXT("Landung · ")) + Remaining + TEXT("\n") + Feedback;
            }
            if (const auto* Ability = FPaxCampaignAbilityCatalog::Find(static_cast<int32>(EPaxCampaignAbility::InvadePlanet)))
            {
                Feedback += FPaxLocalization::Format(TEXT("\nLandekosten · %d Energie · %d Legierungen · %d %s"),
                    Ability->EnergyCost, Ability->AlloyCost, Ability->InfluenceCost, *FPaxLocalization::Translate(FString(CampaignCurrencyCaption())));
            }
            SetReadout(PlanetLandingReadout.Get(), Readout);
        }
        const FString Hint = Label + TEXT("\n") + Feedback;
        if (Control->GetToolTipText().ToString() != Hint) { FPaxUiTheme::SetToolTipText(Control, FText::FromString(Hint)); }
    }
}

void UPaxAppShellWidget::RefreshPlanetJobs(const FPaxCampaign& Domain, int32 PlanetId)
{
    UVerticalBox* Panel = PlanetJobsPanel.Get();
    if (!Panel) { return; }
    TArray<const FPaxCampaignJob*, TInlineAllocator<8>> Jobs;
    for (const auto& Job : Domain.GetState().Jobs)
    {
        if (Job.PlanetId == PlanetId) { Jobs.Add(&Job); }
    }
    const auto* Planet = Domain.FindPlanet(PlanetId);
    const bool bCanManage = Domain.GetState().Setup.ColonyManagementVersion == 1 && Campaign && Planet && !Planet->bDestroyed
        && Planet->OwnerEmpireId == Campaign->GetPlayerEmpireId();
    bool bActiveBuildingSeen = false;
    TArray<bool, TInlineAllocator<8>> QueuedFlags;
    for (const FPaxCampaignJob* Job : Jobs)
    {
        const bool bBuilding = Job->Kind == EPaxCampaignJobKind::Building;
        QueuedFlags.Add(bBuilding && bActiveBuildingSeen);
        if (bBuilding) { bActiveBuildingSeen = true; }
    }
    bool bChanged = PlanetJobReadouts.Num() != Jobs.Num() || Panel->GetChildrenCount() == 0;
    for (int32 Index = 0; !bChanged && Index < Jobs.Num(); ++Index)
    {
        bChanged = PlanetJobReadouts[Index].Id != Jobs[Index]->Id || PlanetJobReadouts[Index].bQueued != QueuedFlags[Index];
    }
    if (bChanged)
    {
        Panel->ClearChildren();
        PlanetJobReadouts.Reset();
        if (Jobs.IsEmpty()) { Text(Panel, TEXT("Keine laufenden Aufträge"), 12, true); }
        for (int32 Index = 0; Index < Jobs.Num(); ++Index)
        {
            const FPaxCampaignJob* Job = Jobs[Index];
            const bool bBuilding = Job->Kind == EPaxCampaignJobKind::Building;
            const bool bQueued = QueuedFlags[Index];
            const auto* Building = bBuilding ? FPaxCampaignCatalog::Building(Job->DefinitionId) : nullptr;
            const auto* Design = Building ? nullptr : Domain.FindDesign(Job->DesignId, Job->DesignRevision);
            FString NameText = Building ? CatalogDisplayName(*Building) : Design ? Ui(Design->Name) : FPaxLocalization::Translate(TEXT("Werftauftrag"));
            if (bQueued) { NameText += TEXT(" · ") + FPaxLocalization::Translate(TEXT("Warteschlange")); }
            auto* Name = Text(Panel, NameText, 14);
            FPaxUiTheme::ApplyText(Name, 14, false, true);
            auto* Remaining = Text(Panel, TEXT(""), 12, true);
            FPaxUiTheme::ApplyMetric(Remaining, EPaxUiMetric::Work, 12);
            auto* Progress = WidgetTree->ConstructWidget<UProgressBar>();
            FPaxUiTheme::ApplyProgress(Progress, EPaxUiMetric::Work);
            auto* Height = WidgetTree->ConstructWidget<USizeBox>();
            Height->SetHeightOverride(8);
            Height->SetContent(Progress);
            Panel->AddChildToVerticalBox(Height)->SetPadding(FMargin(0, 1, 0, 9));
            PlanetJobReadouts.Add({Job->Id, bQueued, Remaining, Progress});
            if (bCanManage)
            {
                auto* Cancel = Button(Panel, TEXT("Auftrag stornieren"), TEXT("CancelJob"), Job->Id);
                PlanetCommands.Add(Cancel);
            }
        }
    }
    for (int32 Index = 0; Index < Jobs.Num(); ++Index)
    {
        const FPaxCampaignJob& Job = *Jobs[Index];
        const auto& Readout = PlanetJobReadouts[Index];
        const FString Caption = FPaxLocalization::Format(TEXT("%s verbleibend"), *Seconds(Job.RemainingTicks));
        if (auto* Remaining = Readout.Remaining.Get(); Remaining && Remaining->GetText().ToString() != Caption)
        {
            Remaining->SetText(FText::FromString(Caption));
        }
        const float Completed = Job.TotalTicks > 0
            ? FMath::Clamp(1.f - static_cast<float>(Job.RemainingTicks) / Job.TotalTicks, 0.f, 1.f) : 0.f;
        if (auto* Progress = Readout.Progress.Get(); Progress && !FMath::IsNearlyEqual(Progress->GetPercent(), Completed))
        {
            ShowProgress(Progress, Completed);
        }
    }
}

void UPaxAppShellWidget::BuildPlanet()
{
    PlanetInspectorState = PlanetInspectorKey();
    PlanetMetrics.Reset();
    PlanetJobsPanel.Reset();
    PlanetJobReadouts.Reset();
    PlanetCommands.Reset();
    PlanetSiegeReadout.Reset();
    PlanetBombardReadout.Reset();
    PlanetLandingReadout.Reset();
    auto* Body = Bodies[EPaxAppScreen::Planet].Get();
    const auto* Domain = Campaign ? Campaign->GetCampaign() : nullptr;
    if (!Domain) { return; }
    const auto& State = Domain->GetState();
    const auto* Planet = Domain->FindPlanet(SelectedPlanetId);
    if (!Planet) { Text(Body, TEXT("Wählen Sie einen Planeten auf der Galaxiekarte.")); return; }
    SelectedSystemId = Planet->SystemId;
    auto* Row = Columns(Body);
    auto* MapSpace = WidgetTree->ConstructWidget<USpacer>();
    MapSpace->SetVisibility(ESlateVisibility::HitTestInvisible);
    Row->AddChildToHorizontalBox(MapSpace)->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
    const float UiScale = GEngine && UPaxGameUserSettings::GetPaxSettings() ? UPaxGameUserSettings::GetPaxSettings()->GetTextScale() : 1.f;
    const float DetailWidth = (bCompactViewport ? 336.f : 380.f) * UiScale;
    auto* Detail = Column(Row, DetailWidth);
    Button(Detail, TEXT("Zur Galaxie"), TEXT("Route"), static_cast<int32>(EPaxAppScreen::Galaxy));
    auto* System = Text(Detail, SystemName(State, SelectedSystemId).ToUpper(), 11, true);
    auto SystemFont = System->GetFont();
    SystemFont.LetterSpacing = 140;
    System->SetFont(SystemFont);
    auto* Worlds = WidgetTree->ConstructWidget<UHorizontalBox>();
    Detail->AddChildToVerticalBox(Worlds)->SetPadding(FMargin(0,2,0,10));
    const TCHAR* Types[] = {TEXT("Gesteinswelt"),TEXT("Ozeanwelt"),TEXT("Gasriese")};
    for (const auto& P : State.Planets)
    {
        if (P.SystemId != SelectedSystemId || P.bDestroyed) { continue; }
        auto* World = Button(nullptr, FString::FromInt(P.OrbitIndex + 1), TEXT("Planet"), P.Id);
        FPaxUiTheme::SetToolTipText(World, FText::FromString(PlanetName(State, P) + TEXT(" · ") + FPaxLocalization::Translate(FString(Types[FMath::Clamp(P.TypeId, 0, 2)]))));
        FPaxUiTheme::ApplyButton(World, EPaxUiTone::Navigation, P.Id == Planet->Id);
        if (auto* Orbit = Cast<UTextBlock>(World->GetContent()))
        {
            FPaxUiTheme::ApplyMetric(Orbit, FPaxUiTheme::PlanetMetric(P.TypeId), 13);
            Orbit->SetJustification(ETextJustify::Center);
        }
        auto* Cell = Worlds->AddChildToHorizontalBox(World->GetParent());
        Cell->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
        Cell->SetPadding(FMargin(0,0,2,0));
    }
    const auto* Owner = Domain->FindEmpire(Planet->OwnerEmpireId);
    auto* Name = Text(Detail, PlanetName(State, *Planet), 30);
    FPaxUiTheme::ApplyText(Name, 26, false, true);
    auto* Identity = WidgetTree->ConstructWidget<UHorizontalBox>();
    Detail->AddChildToVerticalBox(Identity)->SetPadding(FMargin(0, 0, 0, 4));
    auto* Type = Text(nullptr, Types[FMath::Clamp(Planet->TypeId, 0, 2)], 14);
    FPaxUiTheme::ApplyMetric(Type, FPaxUiTheme::PlanetMetric(Planet->TypeId), 14);
    Identity->AddChildToHorizontalBox(Type)->SetPadding(FMargin(0, 0, 9, 0));
    Identity->AddChildToHorizontalBox(Text(nullptr,
        Planet->bDestroyed ? FString(TEXT("Zerstört")) : Owner ? Ui(Owner->Race.Name) : FString(TEXT("Unbesiedelt")), 13, true));
    if (Planet->bDestroyed) { return; }
    if (State.Setup.PhysicalWorldVersion == 1)
    {
        auto* Physical = Text(Detail, FString::Printf(TEXT("%.3f AU  ·  %lld km  ·  %.3f M⊕"),
            Planet->Physical.Orbit.SemiMajorAxisAuMillionths / 1'000'000.,
            static_cast<long long>(Planet->Physical.RadiusKm), Planet->Physical.MassEarthMillionths / 1'000'000.), 12, true);
        FPaxUiTheme::SetToolTipText(Physical, FText::FromString(FPaxLocalization::Format(TEXT("Umlaufbahn · Radius · Masse\nMittlere Dichte: %d kg/m³\nRotationsperiode: %lld s"),
            Planet->Physical.BulkDensityKgPerCubicMeter, static_cast<long long>(Planet->Physical.SpinPeriodSeconds))));
    }
    auto* Population = WidgetTree->ConstructWidget<UHorizontalBox>();
    Detail->AddChildToVerticalBox(Population)->SetPadding(FMargin(0, 5, 0, 7));
    PlanetMetrics.Add(AddMetric(Population, TEXT("Bevölkerung"), EPaxUiMetric::Population, 21, false, TEXT("PlanetPopulation")));
    const int32 Player = Campaign->GetPlayerEmpireId();
    if (HasPlanetTelemetry(*Planet, Player))
    {
        const struct { const TCHAR* Label; EPaxUiMetric Metric; const TCHAR* Name; } Telemetry[] = {
            {TEXT("Klima"), EPaxUiMetric::Climate, TEXT("PlanetClimate")},
            {TEXT("Verteidigung"), EPaxUiMetric::Defense, TEXT("PlanetDefense")},
            {TEXT("Unruhe"), EPaxUiMetric::Unrest, TEXT("PlanetUnrest")},
            {TEXT("Umweltlast"), EPaxUiMetric::Ecology, TEXT("PlanetEcology")},
            {TEXT("Nahrung"), EPaxUiMetric::Food, TEXT("PlanetFood")},
            {TEXT("Wasser"), EPaxUiMetric::Water, TEXT("PlanetWater")}
        };
        auto* TelemetryFrame = WidgetTree->ConstructWidget<UPaxHullPanel>();
        FPaxUiTheme::ApplyPanel(TelemetryFrame, true);
        TelemetryFrame->SetPadding(FMargin(11, 6));
        Detail->AddChildToVerticalBox(TelemetryFrame)->SetPadding(FMargin(0, 1, 0, 13));
        auto* Grid = WidgetTree->ConstructWidget<UVerticalBox>();
        TelemetryFrame->SetContent(Grid);
        UHorizontalBox* Line = nullptr;
        for (int32 Index = 0; Index < UE_ARRAY_COUNT(Telemetry); ++Index)
        {
            if (Index % 2 == 0)
            {
                Line = WidgetTree->ConstructWidget<UHorizontalBox>();
                Grid->AddChildToVerticalBox(Line);
            }
            PlanetMetrics.Add(AddMetric(Line, Telemetry[Index].Label, Telemetry[Index].Metric, 18, true, Telemetry[Index].Name));
        }
    }
    if (Planet->OwnerEmpireId == -1)
    {
        Heading(Detail, TEXT("Kolonisieren"), TEXT("Bringe eine Arche in ein eigenes oder direkt benachbartes System."));
        for (const auto& Ship : State.Ships)
        {
            if (Ship.OwnerEmpireId != Campaign->GetPlayerEmpireId() || Ship.SystemId != Planet->SystemId || Ship.Hull <= 0) { continue; }
            PlanetCommands.Add(Button(Detail, FPaxLocalization::Format(TEXT("Mit Schiff #%d kolonisieren"), Ship.Id), TEXT("Colonize"), Ship.Id));
        }
        RefreshPlanetInspector();
        return;
    }
    if (State.Setup.ResearchPacingVersion==1 && Planet->OwnerEmpireId!=Campaign->GetPlayerEmpireId())
    {
        const bool Hostile=Domain->IsHostile(Campaign->GetPlayerEmpireId(),Planet->OwnerEmpireId);
        if (Hostile)
        {
            auto* Title = Text(Detail, TEXT("Orbitalangriff"), 19);
            FPaxUiTheme::ApplyText(Title, 18, false, true);
            Title->SetAutoWrapText(false);
            const auto AddOrderRow = [&]()
            {
                auto* CommandRow = WidgetTree->ConstructWidget<UHorizontalBox>();
                Detail->AddChildToVerticalBox(CommandRow)->SetPadding(FMargin(0, 0, 0, 4));
                return CommandRow;
            };
            const auto AddOrder = [&, Planet](UHorizontalBox* CommandRow, const TCHAR* Caption, FName Action)
            {
                auto* Control = Button(nullptr, Caption, Action, Planet->Id);
                auto* Size = CastChecked<USizeBox>(Control->GetParent());
                Size->SetMinDesiredHeight(36);
                CastChecked<UTextBlock>(Control->GetContent())->SetJustification(ETextJustify::Center);
                if (Action == TEXT("PlanetCease")) { FPaxUiTheme::ApplyButton(Control, EPaxUiTone::Danger); }
                const bool bFollowing = CommandRow->GetChildrenCount() > 0;
                auto* OrderSlot = CommandRow->AddChildToHorizontalBox(Size);
                OrderSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
                if (bFollowing) { OrderSlot->SetPadding(FMargin(5, 0, 0, 0)); }
                PlanetCommands.Add(Control);
            };
            const auto AddReadout = [&](FName Name)
            {
                auto* Label = WidgetTree->ConstructWidget<UPaxTextBlock>(UPaxTextBlock::StaticClass(), Name);
                FPaxUiTheme::ApplyText(Label, 12, true);
                Label->SetAutoWrapText(false);
                Label->SetWrapTextAt(DetailWidth - 42.f);
                Label->SetWrappingPolicy(ETextWrappingPolicy::AllowPerCharacterWrapping);
                Detail->AddChildToVerticalBox(Label)->SetPadding(FMargin(0, 0, 0, 3));
                return Label;
            };
            const bool bIndividualOrders = State.Setup.FreeTravelVersion == 1 && State.Setup.RangeTacticsVersion == 1;
            auto* ApproachRow = AddOrderRow();
            if (bIndividualOrders) { AddOrder(ApproachRow, TEXT("Orbit anfliegen"), TEXT("PlanetOrbit")); }
            AddOrder(ApproachRow, TEXT("Belagern"), TEXT("PlanetSiege"));
            auto* LandingRow = ApproachRow;
            if (bIndividualOrders)
            {
                LandingRow = AddOrderRow();
                AddOrder(LandingRow, TEXT("Einzelsalve"), TEXT("PlanetBombard"));
            }
            AddOrder(LandingRow, TEXT("Landen"), TEXT("PlanetLand"));
            if (bIndividualOrders) { AddOrder(AddOrderRow(), TEXT("Angriff stoppen"), TEXT("PlanetCease")); }
            PlanetLandingReadout = AddReadout(TEXT("PlanetLandingStatus"));
            if (bIndividualOrders) { PlanetBombardReadout = AddReadout(TEXT("PlanetBombardStatus")); }
            PlanetSiegeReadout = AddReadout(TEXT("PlanetSiegeStatus"));
        }
        else
        {
            Heading(Detail, TEXT("Orbitalangriff"), TEXT("Eine Kriegserklärung schaltet den Angriff frei."));
            PlanetCommands.Add(Button(Detail,TEXT("Krieg erklären"),TEXT("PlanetWar"),Planet->Id));
        }
        RefreshPlanetInspector();
        return;
    }
    Heading(Detail, TEXT("Bauaufträge"), TEXT(""));
    if (State.Setup.ColonyManagementVersion == 1 && Planet->OwnerEmpireId == Campaign->GetPlayerEmpireId())
    {
        auto* AutoBuild = Button(Detail, Planet->bAutoBuild ? TEXT("Kolonie-Autobau: AN") : TEXT("Kolonie-Autobau: AUS"),
            TEXT("ColonyAutoBuild"), Planet->Id, 0, TEXT("ColonyAutoBuild"));
        FPaxUiTheme::ApplyButton(AutoBuild, EPaxUiTone::Navigation, Planet->bAutoBuild);
        PlanetCommands.Add(AutoBuild);
        Text(Detail, TEXT("Autobau-Schwerpunkt"), 12, true);
        const auto AddFocusRow = [&](int32 First, int32 Last)
        {
            auto* FocusRow = WidgetTree->ConstructWidget<UHorizontalBox>();
            Detail->AddChildToVerticalBox(FocusRow)->SetPadding(FMargin(0, 0, 0, 2));
            for (int32 Focus = First; Focus < Last; ++Focus)
            {
                auto* FocusButton = Button(nullptr, AutoBuildFocusLabel(Focus), TEXT("ColonyAutoBuildFocus"), Planet->Id, Focus);
                FPaxUiTheme::ApplyButton(FocusButton, EPaxUiTone::Navigation, Planet->AutoBuildFocus == Focus);
                if (auto* FocusCaption = Cast<UTextBlock>(FocusButton->GetContent()))
                {
                    FocusCaption->SetJustification(ETextJustify::Center);
                    if (auto* Content = Cast<UButtonSlot>(FocusCaption->Slot)) { Content->SetPadding(FMargin(3, 4)); }
                }
                PlanetCommands.Add(FocusButton);
                auto* Cell = FocusRow->AddChildToHorizontalBox(FocusButton->GetParent());
                Cell->SetPadding(FMargin(0, 0, 2, 0));
                Cell->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
            }
        };
        AddFocusRow(0, 1);
        AddFocusRow(1, 5);
    }
    PlanetJobsPanel = WidgetTree->ConstructWidget<UVerticalBox>();
    Detail->AddChildToVerticalBox(PlanetJobsPanel.Get())->SetPadding(FMargin(0, 1, 0, 10));
    Heading(Detail, TEXT("Anlagen"), TEXT(""));
    if (Planet->OwnerEmpireId==Campaign->GetPlayerEmpireId() && Domain->HasShipyard(Campaign->GetPlayerEmpireId(),Planet->Id))
    {Button(Detail,TEXT("In dieser Werft Schiffe bauen"),TEXT("OpeningYard"),Planet->Id);}
    if (Planet->Buildings.empty()) { Text(Detail, TEXT("Keine Gebäude."), 14, true); }
    for (const auto& Building : Planet->Buildings)
    {
        const auto* Definition = FPaxCampaignCatalog::Building(Building.TypeId);
        Text(Detail, FPaxLocalization::Format(TEXT("%s · Stufe %d"), Definition ? *CatalogDisplayName(*Definition) : *FPaxLocalization::Translate(TEXT("Unbekannt")), Building.Level));
        FString BuildingEffects;
        if (const auto* ExpandedBuilding = FPaxResearchCatalog::Building(Building.TypeId)) { BuildingEffects = BuildingEffectText(*ExpandedBuilding); }
        else if (Definition) { BuildingEffects = BuildingEffectText(*Definition); }
        if (!BuildingEffects.IsEmpty()) { Text(Detail, BuildingEffects, 12, true)->SetColorAndOpacity(FSlateColor(FPaxUiTheme::Secondary())); }
    }
    Heading(Detail, TEXT("Ausbau"), TEXT(""));
    if (State.Setup.bExpandedCatalog)
    {
        const FString Scopes[]={FPaxLocalization::CurrentLanguage()==1?FString(TEXT("Surface")):FString(TEXT("Oberfläche")),FPaxLocalization::Translate(TEXT("Orbit")),FPaxLocalization::Translate(TEXT("System"))};
        auto* Tabs = WidgetTree->ConstructWidget<UHorizontalBox>();
        Detail->AddChildToVerticalBox(Tabs)->SetPadding(FMargin(0,0,0,4));
        for (int32 Scope=0;Scope<3;++Scope)
        {
            auto* ScopeButton=Button(nullptr,Scopes[Scope],TEXT("BuildingScope"),Scope);
            FPaxUiTheme::ApplyButton(ScopeButton,EPaxUiTone::Navigation,BuildingScopeFilter==Scope);
            if (auto* Caption = Cast<UTextBlock>(ScopeButton->GetContent()))
            {
                Caption->SetJustification(ETextJustify::Center);
                if (auto* Content = Cast<UButtonSlot>(Caption->Slot)) { Content->SetPadding(FMargin(3, 4)); }
            }
            auto* Cell = Tabs->AddChildToHorizontalBox(ScopeButton->GetParent());
            Cell->SetPadding(FMargin(0,0,2,0));
            Cell->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
        }
        Button(Detail,bShowLockedBuildings?TEXT("Gesperrte Angebote ausblenden"):TEXT("Gesperrte Angebote zeigen"),TEXT("BuildingLocked"));
    }
    const auto Offers=BuildingOffers();
    constexpr int32 PageSize=12;
    BuildingPage=FMath::Clamp(BuildingPage,0,FMath::Max(0,(static_cast<int32>(Offers.size())-1)/PageSize));
    for (int32 Index=BuildingPage*PageSize;Index<FMath::Min(static_cast<int32>(Offers.size()),(BuildingPage+1)*PageSize);++Index)
    {
        const auto& Building=*Offers[Index];
        auto* Offer=Button(Detail,CatalogDisplayName(Building),TEXT("Build"),Building.Id);
        FPaxUiTheme::ApplyButton(Offer,EPaxUiTone::Navigation,InspectedBuildingId==Building.Id);
        PlanetCommands.Add(Offer);
        if (InspectedBuildingId==Building.Id) {FPaxUiTheme::ApplyButton(Offer,EPaxUiTone::Navigation,true);}
        AddCostReadout(Detail, Domain->GetBuildingCost(Campaign->GetPlayerEmpireId(), Planet->Id, Building.Id));
        Text(Detail, FPaxLocalization::Format(TEXT("Basisbauzeit %s"), *Seconds(Building.BuildTicks)), 12, true);
        FString BuildingEffects;
        if (State.Setup.bExpandedCatalog)
        {
            if (const auto* ExpandedBuilding = FPaxResearchCatalog::Building(Building.Id)) { BuildingEffects = BuildingEffectText(*ExpandedBuilding); }
        }
        else if (const auto* LegacyBuilding = FPaxCampaignCatalog::Building(Building.Id)) { BuildingEffects = BuildingEffectText(*LegacyBuilding); }
        if (!BuildingEffects.IsEmpty()) { Text(Detail, BuildingEffects, 12, true)->SetColorAndOpacity(FSlateColor(FPaxUiTheme::Secondary())); }
    }
    if (Offers.empty()) {Text(Detail,TEXT("Keine erforschten Bauangebote in diesem Bereich. Forschung öffnen oder gesperrte Angebote einblenden."),14,true);}
    if (Offers.size()>PageSize)
    {
        Text(Detail,FPaxLocalization::Format(TEXT("Angebote %d–%d von %d"),BuildingPage*PageSize+1,FMath::Min((BuildingPage+1)*PageSize,static_cast<int32>(Offers.size())),static_cast<int32>(Offers.size())),14,true);
        Button(Detail,TEXT("Vorherige Angebote"),TEXT("BuildingPage"),-1,0,NAME_None,BuildingPage>0);
        Button(Detail,TEXT("Weitere Angebote"),TEXT("BuildingPage"),1,0,NAME_None,(BuildingPage+1)*PageSize<static_cast<int32>(Offers.size()));
    }
    Button(Detail, TEXT("Werft & Schiffsentwürfe"), TEXT("Route"), static_cast<int32>(EPaxAppScreen::Shipyard));
    RefreshPlanetInspector();
}

void UPaxAppShellWidget::HandleDesignNameCommitted(const FText& Name, ETextCommit::Type Method)
{
    Draft.Name = Sim(Name.ToString());
    RefreshDraftSummary();
    OnDraftDesignChanged.Broadcast();
}

void UPaxAppShellWidget::RefreshDraftSummary()
{
    if (!Campaign || !Campaign->GetCampaign() || !DesignSummary) { return; }
    const auto* Domain = Campaign->GetCampaign();
    const auto* Hull = FPaxCampaignCatalog::Hull(Draft.HullId);
    const auto Result = Domain->CanDesign(Campaign->GetPlayerEmpireId(), Draft.Name, Draft.HullId, Draft.CoreId, Draft.ModuleIds, Draft.Id);
    SetTextIfChanged(DesignSummary, FPaxLocalization::Format(TEXT("Slots %d / %d · %d Module\nMasse %d / %d\nEnergie %d / %d\nHülle %d · Schild %d\n%s"),
        Domain->GetDesignUsedSlots(Draft), Domain->GetDesignModuleSlots(Draft), static_cast<int32>(Draft.ModuleIds.size()),
        Domain->GetDesignMass(Draft), Hull ? Hull->Mass : 0, Domain->DesignPowerDraw(Draft),
        Domain->GetDesignPowerOutput(Draft), Domain->GetDesignHull(Draft), Domain->GetDesignShield(Draft), *Availability(Result)));
    const FPaxCampaignStock Stock = Domain->DesignCost(Draft);
    const int32 Costs[] = {Stock.Energy, Stock.Alloys, Stock.Influence, Stock.Research};
    for (int32 Index = 0; Index < DesignCostValues.Num() && Index < UE_ARRAY_COUNT(Costs); ++Index)
    {
        const FText Value = FText::AsNumber(Costs[Index]);
        if (!DesignCostValues[Index]->GetText().EqualTo(Value)) { DesignCostValues[Index]->SetText(Value); }
    }
    if (DesignSave)
    {
        if (DesignSave->GetIsEnabled() != Result.Ok()) { DesignSave->SetIsEnabled(Result.Ok()); }
        const FText Hint = FText::FromString(Availability(Result));
        if (!DesignSave->GetToolTipText().EqualTo(Hint)) { FPaxUiTheme::SetToolTipText(DesignSave, Hint); }
    }
    RefreshDesignComparison();
}

void UPaxAppShellWidget::BuildFleet()
{
    FleetOrderReadout.Reset();
    FleetVitals.Reset();
    FleetAutoExploreButton = nullptr;
    auto* Body = Bodies[EPaxAppScreen::Fleet].Get();
    const auto* Domain = Campaign ? Campaign->GetCampaign() : nullptr;
    if (!Domain) { return; }
    const auto& State = Domain->GetState();
    const int32 Player = Campaign->GetPlayerEmpireId();
    Heading(Body, TEXT("Flottenkommando"), FString());
    auto* Row = Columns(Body);
    auto* MapSpace=WidgetTree->ConstructWidget<USpacer>();MapSpace->SetVisibility(ESlateVisibility::HitTestInvisible);
    Row->AddChildToHorizontalBox(MapSpace)->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
    const float FleetScale = GEngine && UPaxGameUserSettings::GetPaxSettings() ? UPaxGameUserSettings::GetPaxSettings()->GetTextScale() : 1.f;
    const float ColumnWidth = (bCompactViewport ? 264.f : 300.f) * FleetScale;
    auto* Detail = Column(Row, ColumnWidth);
    // Allow for the column frame's horizontal padding and the scrollbar gutter.
    const float WrapWidth = ColumnWidth - 42.f;
    const auto FleetText = [&](const FString& Value, int32 Size = 14, bool bSecondary = true)
    {
        auto* Label = Text(Detail, Value, Size, bSecondary);
        Label->SetAutoWrapText(false);
        Label->SetWrapTextAt(WrapWidth);
        Label->SetWrappingPolicy(ETextWrappingPolicy::AllowPerCharacterWrapping);
        return Label;
    };
    const auto FleetHeading = [&](const FString& Title)
    {
        FPaxUiTheme::ApplyText(FleetText(Title, 20, false), 18, false, true);
    };
    FleetText(TEXT("Schiffe wählen. Ziel auf der Karte rechtsklicken oder berühren und halten."));
    FleetGroupAssignMode = Button(Detail, TEXT("Gruppe belegen"), TEXT("FleetGroupAssignMode"), 0, 0, TEXT("FleetGroupAssignMode"));
    CastChecked<USizeBox>(FleetGroupAssignMode->GetParent())->SetMinDesiredHeight(40);
    RefreshFleetTray();
    FleetHeading(TEXT("Eigene Schiffe"));
    for (const auto& Ship : State.Ships)
    {
        if (Ship.OwnerEmpireId != Player || Ship.Hull <= 0) { continue; }
        const auto* Design = Domain->FindDesign(Ship.DesignId, Ship.DesignRevision);
        const bool bSelected = FleetSelection.Contains(Ship.Id);
        const FString FleetShipName = Design ? FPaxShipIdentity::Label(*Domain, Ship.Id, Ui(Design->Name))
            : FPaxLocalization::Translate(TEXT("Schiff"));
        auto* Entry = Button(Detail, FString::Printf(TEXT("%s#%d · %s"), bSelected ? TEXT("✓ ") : TEXT(""),
            Ship.Id, *FleetShipName), TEXT("SelectShip"), Ship.Id);
        if (bSelected) { FPaxUiTheme::ApplyButton(Entry, EPaxUiTone::Navigation, true); }
        FleetText(FString::Printf(TEXT("%s · R%d"), *SystemName(State, Ship.SystemId), Ship.DesignRevision), 12);
        FleetText(FPaxShipIdentity::IdentityLine(*Domain, Ship.Id), 11);
    }
    if (SelectedFleetNumber>0)
    {
        const auto* Fleet=Domain->GetFleet(Player,SelectedFleetNumber);
        FleetHeading(FPaxLocalization::Format(TEXT("Flotte %d"), SelectedFleetNumber));
        FleetText(Fleet ? FPaxLocalization::Format(TEXT("%d zugewiesene Schiffe"), static_cast<int32>(Fleet->ShipIds.size()))
            : FPaxLocalization::Translate(TEXT("Noch keine Schiffe zugewiesen.")));
        const TCHAR* Tactics[]={TEXT("Halten"),TEXT("Durchbruch"),TEXT("Schirm")};
        for (int32 Index=0;Index<3;++Index)
        {
            auto Cmd=Command(EPaxCampaignCommandKind::FleetTactic);Cmd.DefinitionId=SelectedFleetNumber;Cmd.Tactic=static_cast<EPaxCampaignTactic>(Index);
            const auto Result=Domain->CanCommand(Cmd);
            auto* Order=Button(Detail,Tactics[Index],TEXT("FleetTactic"),Index,0,NAME_None,Result.Ok(),Availability(Result));
            FPaxUiTheme::ApplyButton(Order,EPaxUiTone::Navigation,Fleet&&Fleet->Tactic==Cmd.Tactic);
            BindWorkspaceGate(Order, Cmd, nullptr, DescribeTactic(Cmd.Tactic));
            FPaxUiTheme::SetToolTipText(Order, FText::FromString(Result.Ok() ? DescribeTactic(Cmd.Tactic) : Availability(Result)));
        }
    }
    const auto* Ship = Domain->FindShip(SelectedShipId);
    if (!Ship || Ship->OwnerEmpireId != Player || Ship->Hull <= 0)
    {
        FleetText(TEXT("Ein eigenes Schiff auswählen."));
        return;
    }
    const auto* Design = Domain->FindDesign(Ship->DesignId, Ship->DesignRevision);
    const auto* Hull = Design ? FPaxCampaignCatalog::Hull(Design->HullId) : nullptr;
    FleetHeading(FString::Printf(TEXT("#%d · %s"), Ship->Id, Design ? *FPaxShipIdentity::Label(*Domain, Ship->Id, Ui(Design->Name)) : *FPaxLocalization::Translate(TEXT("Schiff"))));
    FleetText(FPaxShipIdentity::IdentityLine(*Domain, Ship->Id), 12);
    if (Hull) { FleetText(CatalogDisplayName(*Hull), 12); }
    FleetVitals = FleetText(FPaxLocalization::Format(TEXT("Hülle %d/%d · Schild %d/%d"), Ship->Hull, Ship->MaxHull, Ship->Shield, Ship->MaxShield));
    FleetOrderReadout = FleetText(DescribeShipOrder(*Ship), 14, false);
    FleetText(DescribeTacticCompact(Ship->Tactic), 12);
    FleetAutoExploreButton = Button(Detail, TEXT("Auto-Erkundung: AUS"), TEXT("AutoExplore"), Ship->Id, 0, TEXT("AutoExploreFleet"));
    RefreshAutoExploreButton(FleetAutoExploreButton, Ship->Id);
    if (Ship->BattleId)
    {
        Button(Detail, TEXT("Gefecht öffnen"), TEXT("SelectBattle"), Ship->BattleId);
        const auto ResolveOrder = MakeAutoResolveCommand(Ship->BattleId);
        const auto ResolveResult = Domain->CanCommand(ResolveOrder);
        auto* Resolve = Button(Detail, TEXT("Gefecht automatisch auflösen"), TEXT("AskAutoResolveBattle"),
            Ship->BattleId, 0, NAME_None, ResolveResult.Ok(), Availability(ResolveResult));
        FPaxUiTheme::ApplyButton(Resolve, EPaxUiTone::Action);
        BindWorkspaceGate(Resolve, ResolveOrder, nullptr,
            TEXT("Löst dieses Gefecht sofort mit denselben Kampfformeln auf. Bestätigung erforderlich."), true);
    }
    FleetHeading(TEXT("Orbit verteidigen"));
    for (const auto& Planet:State.Planets)
    {
        if (Planet.OwnerEmpireId!=Player) {continue;}
        const auto Order = MakeOrbitDefenseCommand(Planet.Id);
        const auto Result = Domain->CanCommand(Order);
        auto* Control = Button(Detail, PlanetName(State, Planet), TEXT("DefendOrbit"), Planet.Id, 0, NAME_None, Result.Ok(), Availability(Result));
        BindWorkspaceGate(Control, Order);
    }

    FleetHeading(TEXT("Kolonisierung"));
    bool bColoniesAvailable = false;
    for (const auto& Planet : State.Planets)
    {
        if (Planet.SystemId != Ship->SystemId || Planet.OwnerEmpireId != -1) { continue; }
        bColoniesAvailable = true;
        auto Cmd = Command(EPaxCampaignCommandKind::Colonize);
        Cmd.PlanetId = Planet.Id;
        const auto Result = Domain->CanCommand(Cmd);
        auto* Control = Button(Detail, FPaxLocalization::Format(TEXT("%s kolonisieren"), *PlanetName(State, Planet)), TEXT("ColonizePlanet"),
            Planet.Id, 0, NAME_None, Result.Ok(), Availability(Result));
        auto* Reason = FleetText(Availability(Result), 11);
        BindWorkspaceGate(Control, Cmd, Reason);
    }
    if (!bColoniesAvailable) { FleetText(TEXT("An diesem Standort keine unbesiedelte Welt.")); }
    Button(Detail, TEXT("Werft & Umrüstung"), TEXT("Route"), static_cast<int32>(EPaxAppScreen::Shipyard));
}

void UPaxAppShellWidget::BuildBattle()
{
    BattleVitals.Reset();
    BattleOrderState.Reset();
    BattleWeaponState.Reset();
    BattleTacticCard.Reset();
    BattleTacticRail.Reset();
    BattleTacticTitle.Reset();
    BattleTacticReadout.Reset();
    BattleTacticMeta.Reset();
    BattleTacticClash.Reset();
    BattleExplicitTarget.Reset();
    BattleEscortState.Reset();
    BattleConditionCard.Reset();
    BattleConditionState.Reset();
    BattleConditionHullValue.Reset();
    BattleConditionShieldValue.Reset();
    BattleConditionHullBar.Reset();
    BattleConditionShieldBar.Reset();
    auto* Body = Bodies[EPaxAppScreen::Battle].Get();
    const auto* Domain = Campaign ? Campaign->GetCampaign() : nullptr;
    if (!Domain)
    {
        Body->ClearChildren();
        Scrolls.Remove(EPaxAppScreen::Battle);
        return;
    }
    const auto& State = Domain->GetState();
    const int32 Player = Campaign->GetPlayerEmpireId();
    const FPaxCampaignBattle* Battle = Domain->FindBattle(SelectedBattleId);
    if (!Battle && !State.Battles.empty())
    {
        Battle = &State.Battles.back();
        for (auto It = State.Battles.rbegin(); It != State.Battles.rend(); ++It)
        {
            if (It->bActive) { Battle = &*It; break; }
        }
    }
    const bool bLive = Battle && Battle->bActive;
    const float Width = bCompactViewport ? 264.f : 300.f;
    UVerticalBox* Orders = nullptr;
    UVerticalBox* List = nullptr;
    UVerticalBox* ReportFooter = nullptr;
    if (bLive)
    {
        UScrollBox* Scroll = Scrolls.FindRef(EPaxAppScreen::Battle);
        auto* Stack = Scroll ? Cast<UVerticalBox>(Scroll->GetParent()) : nullptr;
        auto* Frame = Stack ? Cast<UBorder>(Stack->GetParent()) : nullptr;
        auto* Size = Frame ? Cast<USizeBox>(Frame->GetParent()) : nullptr;
        if (Size && Size->GetParent() == Body->GetChildAt(0))
        {
            Orders = Cast<UVerticalBox>(Stack->GetChildAt(0));
            List = Cast<UVerticalBox>(Scroll->GetChildAt(0));
            if (Orders && List)
            {
                // Keep the painted frame and scroll surface through live refreshes.
                Size->SetWidthOverride(Width);
                FPaxUiTheme::ApplyPanel(Frame);
                Orders->ClearChildren();
                List->ClearChildren();
            }
        }
    }
    if (!List || (bLive && !Orders))
    {
        Body->ClearChildren();
        auto* Row = Columns(Body);
        auto* MapSpace = WidgetTree->ConstructWidget<USpacer>();
        MapSpace->SetVisibility(ESlateVisibility::HitTestInvisible);
        Row->AddChildToHorizontalBox(MapSpace)->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
        List = Column(Row, Width, bLive ? &Orders : nullptr, bLive ? nullptr : &ReportFooter);
    }
    const auto AddBattleLog = [&]
    {
        Text(List, TEXT("Gefechtsprotokoll"), 17);
        for (auto It = State.Battles.rbegin(); It != State.Battles.rend(); ++It)
        {
            auto* Entry = Button(List, FString::Printf(TEXT("%s · %s"), *SystemName(State, It->SystemId),
                It->bActive ? TEXT("Aktiv") : TEXT("Bericht")), TEXT("SelectBattle"), It->Id);
            FPaxUiTheme::ApplyButton(Entry, EPaxUiTone::Navigation, It->Id==SelectedBattleId);
        }
    };
    if (!Battle)
    {
        Text(List, TEXT("Noch kein Gefecht. Schicken Sie eine bewaffnete Flotte in ein gegnerisches System."), 16, true);
        Button(List, TEXT("Zum Flottenkommando"), TEXT("Route"), static_cast<int32>(EPaxAppScreen::Fleet));
        return;
    }
    SelectedBattleId = Battle->Id;
    if (!Battle->bActive) { BuildBattleReport(List,Battle->Id,ReportFooter); AddBattleLog(); return; }
    auto* Live = Text(Orders, FPaxLocalization::Format(TEXT("ECHTZEITGEFECHT   /   #%d"), Battle->Id), 11, true);
    FPaxUiTheme::ApplyMetric(Live, EPaxUiMetric::Defense, 11);
    Text(Orders, SystemName(State, Battle->SystemId), 23);
#if PLATFORM_ANDROID || PLATFORM_IOS
    auto* Hint=Text(Orders, TEXT("Schiff antippen · Ziel gedrückt halten"), 12, true);
#else
    auto* Hint=Text(Orders, TEXT("Klick wählt · Rechtsklick: Angriff"), 12, true);
#endif
    Hint->SetAutoWrapText(false);
    Hint->SetWrapTextAt(bCompactViewport?236.f:272.f);
    const auto* Selected = Domain->FindShip(SelectedShipId);
    if (!Selected || !FleetSelection.Contains(Selected->Id) || Selected->BattleId != Battle->Id
        || Selected->OwnerEmpireId != Player || Selected->Hull <= 0)
    {
        Selected = nullptr;
    }
    const bool bIndividualEscort = State.Setup.EscortVersion == 1 && Selected && FleetSelection.Num() == 1;
    if (Selected)
    {
        BattleOrderState = Text(Orders, FString(), 17);
        BattleExplicitTarget = Text(Orders, FString(), 12, true, TEXT("BattleFireControlTarget"));
        BattleWeaponState = Text(Orders, FString(), 12, true);
        // The selected ship gets one fixed condition instrument above the order
        // controls. It stays visible at compact heights, keeps the numbers in the
        // shared mono face and reuses the status palette of the battle HUD.
        BattleConditionCard = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("BattleConditionCard"));
        FPaxUiTheme::ApplyPanel(BattleConditionCard.Get(), true);
        BattleConditionCard->SetPadding(FMargin(7, 5, 7, 6));
        BattleConditionCard->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
        FPaxUiTheme::SetToolTipText(BattleConditionCard.Get(), FText::FromString(
            FPaxLocalization::Translate(TEXT("Hülle und Schild des ausgewählten Schiffs. Ab 34 % Hülle wird der Zustand angeschlagen, ab 67 % wieder stabil; ein offline geschalteter Schild bleibt als kritisch markiert."))));
        auto* Condition = WidgetTree->ConstructWidget<UVerticalBox>();
        BattleConditionCard->SetContent(Condition);
        BattleConditionState = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("BattleConditionState"));
        FPaxUiTheme::ApplyText(BattleConditionState.Get(), 8, false, true);
        BattleConditionState->SetAutoWrapText(false);
        Condition->AddChildToVerticalBox(BattleConditionState.Get());
        auto* ConditionNumbers = WidgetTree->ConstructWidget<UHorizontalBox>();
        Condition->AddChildToVerticalBox(ConditionNumbers)->SetPadding(FMargin(0, 2, 0, 0));
        BattleConditionHullValue = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("BattleConditionHullValue"));
        FPaxUiTheme::ApplyText(BattleConditionHullValue.Get(), 9, false, true);
        BattleConditionHullValue->SetFont(FPaxUiTheme::NumberFont(9));
        BattleConditionHullValue->SetAutoWrapText(false);
        ConditionNumbers->AddChildToHorizontalBox(BattleConditionHullValue.Get());
        auto* ConditionSpacer = WidgetTree->ConstructWidget<USpacer>();
        ConditionNumbers->AddChildToHorizontalBox(ConditionSpacer)->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
        BattleConditionShieldValue = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("BattleConditionShieldValue"));
        FPaxUiTheme::ApplyText(BattleConditionShieldValue.Get(), 9, false, true);
        BattleConditionShieldValue->SetFont(FPaxUiTheme::NumberFont(9));
        BattleConditionShieldValue->SetAutoWrapText(false);
        ConditionNumbers->AddChildToHorizontalBox(BattleConditionShieldValue.Get());
        auto* ConditionMeters = WidgetTree->ConstructWidget<UHorizontalBox>();
        Condition->AddChildToVerticalBox(ConditionMeters)->SetPadding(FMargin(0, 2, 0, 0));
        const auto AddConditionMeter = [this, ConditionMeters](const TCHAR* Prefix, EPaxUiMetric Metric) -> UProgressBar*
        {
            auto* Bar = WidgetTree->ConstructWidget<UProgressBar>(UProgressBar::StaticClass(),
                FName(*FString::Printf(TEXT("BattleCondition%sBar"), Prefix)));
            FPaxUiTheme::ApplyProgress(Bar, Metric);
            Bar->SetBorderPadding(FVector2D(1, 1));
            auto* BarSize = WidgetTree->ConstructWidget<USizeBox>();
            BarSize->SetHeightOverride(3.f);
            BarSize->SetContent(Bar);
            auto* Cell = ConditionMeters->AddChildToHorizontalBox(BarSize);
            Cell->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
            if (FCString::Strcmp(Prefix, TEXT("Shield")) == 0) { Cell->SetPadding(FMargin(3, 0, 0, 0)); }
            return Bar;
        };
        BattleConditionHullBar = AddConditionMeter(TEXT("Hull"), EPaxUiMetric::Health);
        BattleConditionShieldBar = AddConditionMeter(TEXT("Shield"), EPaxUiMetric::Shield);
        Orders->AddChildToVerticalBox(BattleConditionCard.Get())->SetPadding(FMargin(0, 3, 0, 1));
        // The doctrine is a compact instrument card rather than a lone tinted line:
        // a colored rule, an eyebrow, a bold stance title and two quiet detail rows.
        BattleTacticCard = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("BattleTacticCard"));
        FPaxUiTheme::ApplyPanel(BattleTacticCard.Get());
        BattleTacticCard->SetPadding(FMargin(7, 4, 7, 5));
        auto* Doctrine = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("BattleTacticDoctrine"));
        BattleTacticCard->SetContent(Doctrine);
        auto* RailSize = WidgetTree->ConstructWidget<USizeBox>();
        RailSize->SetHeightOverride(2.f);
        BattleTacticRail = WidgetTree->ConstructWidget<UBorder>();
        BattleTacticRail->SetBrush(FPaxUiTheme::SolidBrush());
        RailSize->SetContent(BattleTacticRail.Get());
        Doctrine->AddChildToVerticalBox(RailSize)->SetPadding(FMargin(0, 0, 0, 4));
        auto* Eyebrow = Text(Doctrine, TEXT("TAKTISCHE DOKTRIN"), 9, true);
        Eyebrow->SetAutoWrapText(false);
        BattleTacticTitle = Text(Doctrine, FString(), 17, false, TEXT("BattleTacticTitle"));
        FPaxUiTheme::ApplyText(BattleTacticTitle.Get(), 17, false, true);
        BattleTacticReadout = Text(Doctrine, FString(), 11, true, TEXT("BattleTacticReadout"));
        FPaxUiTheme::ApplyText(BattleTacticReadout.Get(), 10, true);
        BattleTacticMeta = Text(Doctrine, FString(), 10, true, TEXT("BattleTacticMeta"));
        FPaxUiTheme::ApplyText(BattleTacticMeta.Get(), 9, true);
        BattleTacticClash = Text(Doctrine, FString(), 10, true, TEXT("BattleTacticClash"));
        Orders->AddChildToVerticalBox(BattleTacticCard.Get())->SetPadding(FMargin(0, 4, 0, 4));
        if (bIndividualEscort && Selected->EscortTargetShipId > 0)
        {
            BattleEscortState = Text(Orders, FString(), 12, true);
            const auto Result = Domain->CanCommand(MakeEscortCommand(0));
            Button(Orders, TEXT("Geleit lösen"), TEXT("EscortShip"), 0, Selected->Id, NAME_None, Result.Ok(),
                Result.Ok() ? FString(TEXT("Hebt den Geleitbefehl für dieses Schiff auf.")) : Availability(Result));
        }
        const FString Tactics[] = {FPaxLocalization::Translate(TEXT("Halten")),FPaxLocalization::Translate(TEXT("Vorstoß")),FPaxLocalization::Translate(TEXT("Schirm")),FPaxLocalization::Translate(TEXT("Distanz"))};
        const int32 Count=State.Setup.RangeTacticsVersion==1 ? UE_ARRAY_COUNT(Tactics) : 3;
        UHorizontalBox* Stances=nullptr;
        for (int32 Id = 0; Id < Count; ++Id)
        {
            if (Id==0 || (Count>3 && Id==2))
            {
                Stances=WidgetTree->ConstructWidget<UHorizontalBox>();
                Orders->AddChildToVerticalBox(Stances);
            }
            auto Cmd = MakeBattleSelectionCommand(EPaxCampaignCommandKind::Tactic);
            Cmd.Tactic = static_cast<EPaxCampaignTactic>(Id);
            const auto Result = Domain->CanCommand(Cmd);
            FString Tooltip = Availability(Result);
            if (Result.Ok())
            {
                const bool bHoldPosition = Cmd.Tactic==EPaxCampaignTactic::Hold && State.Setup.FreeTravelVersion==1;
                Tooltip = bHoldPosition && State.Setup.RangeTacticsVersion==1
                    ? FPaxLocalization::Translate(TEXT("Hält am Feuerpunkt. Wenn kein Ziel mehr in Reichweite ist, rückt das Schiff zu einem neuen Feuerpunkt vor.")) + TEXT("\n") + DescribeTactic(Cmd.Tactic)
                    : bHoldPosition ? FPaxLocalization::Translate(TEXT("Hält die aktuelle Position und feuert auf Ziele in Waffenreichweite."))
                    : DescribeTactic(Cmd.Tactic);
            }
            auto* TacticButton=Button(nullptr, Tactics[Id], TEXT("Tactic"), Id, 0, NAME_None, Result.Ok(), Tooltip);
            auto* Cell = Stances->AddChildToHorizontalBox(TacticButton->GetParent());
            Cell->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
            Cell->SetPadding(FMargin(0,0,2,0));
            FPaxUiTheme::SetToolTipText(TacticButton, FText::FromString(Tooltip));
            BindWorkspaceGate(TacticButton, Cmd, nullptr, Tooltip);
            FPaxUiTheme::ApplyButton(TacticButton,EPaxUiTone::Navigation,Selected->Tactic==Cmd.Tactic);
        }
        const auto RetreatCommand = MakeBattleSelectionCommand(EPaxCampaignCommandKind::Retreat);
        const auto Result = Domain->CanCommand(RetreatCommand);
        auto* Withdraw = Button(Orders, Selected->bRetreating ? TEXT("Rückzug läuft") : TEXT("Rückzug"),
            TEXT("Retreat"), 0, 0, NAME_None, Result.Ok(), Availability(Result));
        FPaxUiTheme::ApplyButton(Withdraw, EPaxUiTone::Danger);
        BindWorkspaceGate(Withdraw, RetreatCommand);
    }
    {
        auto* Actions = WidgetTree->ConstructWidget<UHorizontalBox>();
        Orders->AddChildToVerticalBox(Actions);
        const auto ResolveOrder = MakeAutoResolveCommand(Battle->Id);
        const auto ResolveResult = Domain->CanCommand(ResolveOrder);
        auto* Resolve = Button(nullptr, TEXT("Auto-Auflösung"), TEXT("AskAutoResolveBattle"), Battle->Id,
            0, NAME_None, ResolveResult.Ok(), Availability(ResolveResult));
        FPaxUiTheme::ApplyButton(Resolve, EPaxUiTone::Action);
        BindWorkspaceGate(Resolve, ResolveOrder, nullptr,
            TEXT("Löst dieses Gefecht sofort mit denselben Kampfformeln auf. Bestätigung erforderlich."), true);
        auto* ResolveCell = Actions->AddChildToHorizontalBox(Resolve->GetParent());
        ResolveCell->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
        ResolveCell->SetPadding(FMargin(0, 0, 2, 0));
        auto* Galaxy = Button(nullptr, TEXT("Zur Galaxie"), TEXT("Route"), static_cast<int32>(EPaxAppScreen::Galaxy));
        auto* GalaxyCell = Actions->AddChildToHorizontalBox(Galaxy->GetParent());
        GalaxyCell->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
        GalaxyCell->SetPadding(FMargin(2, 0, 0, 0));
    }
    Text(List, TEXT("Eigene Schiffe"), 21);
    Button(List, TEXT("Alle Kampfschiffe wählen"), TEXT("BattleSelectAll"), Battle->Id,
        0, NAME_None, true, TEXT("Wählt alle eigenen einsatzfähigen Schiffe dieses Gefechts für gemeinsame Befehle."));
    const int32 BattleSelectionCount = static_cast<int32>(MakeBattleSelectionCommand(EPaxCampaignCommandKind::Tactic).ShipIds.size());
    if (BattleSelectionCount > 1)
    { Text(List, FPaxLocalization::Format(TEXT("%d Schiffe ausgewählt · Befehle gelten für die Auswahl"), BattleSelectionCount), 11, true); }
    for (int32 Id : Battle->ShipIds)
    {
        const auto* Ship = Domain->FindShip(Id);
        if (!Ship || Ship->OwnerEmpireId != Player || Ship->BattleId != Battle->Id || Ship->Hull<=0) { continue; }
        const auto* Design = Domain->FindDesign(Ship->DesignId, Ship->DesignRevision);
        const bool bCanGiveEscort = bIndividualEscort && Ship->Id != Selected->EscortTargetShipId
            && Domain->CanCommand(MakeEscortCommand(Ship->Id)).Ok();
        auto* Pick = Button(bCanGiveEscort ? nullptr : List, FString::Printf(TEXT("#%d · %s"), Ship->Id, Design ? *FPaxShipIdentity::Label(*Domain, Ship->Id, Ui(Design->Name)) : *FPaxLocalization::Translate(TEXT("Schiff"))),
            TEXT("BattleShip"), Ship->Id);
        FPaxUiTheme::ApplyButton(Pick, EPaxUiTone::Navigation, Selected && Ship->Id==Selected->Id);
        if (bCanGiveEscort)
        {
            auto* Row = WidgetTree->ConstructWidget<UHorizontalBox>();
            List->AddChildToVerticalBox(Row)->SetPadding(FMargin(0, 0, 0, 2));
            auto* Left = Row->AddChildToHorizontalBox(Pick->GetParent());
            Left->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
            Left->SetPadding(FMargin(0, 0, 4, 0));
            auto* Give = Button(nullptr, TEXT("Geleit geben"), TEXT("EscortShip"), Ship->Id, Selected->Id, NAME_None, true,
                TEXT("Das ausgewählte Schiff folgt diesem Verbündeten und deckt ihn mit seiner Punktverteidigung."));
            FPaxUiTheme::ApplyButton(Give, EPaxUiTone::Action);
            Row->AddChildToHorizontalBox(Give->GetParent());
        }
        auto* Readout = Text(List, FPaxLocalization::Format(TEXT("Hülle %d/%d · Schild %d/%d"),
            Ship->Hull, Ship->MaxHull, Ship->Shield, Ship->MaxShield), 10, true,
            FName(*FString::Printf(TEXT("BattleVitalReadout_%d"), Ship->Id)));
        BattleVitals.Add(Ship->Id, Readout);
    }
    auto* Targets = List;
    Text(Targets, TEXT("Gegnerische Ziele"), 17);
    for (int32 Id : Battle->ShipIds)
    {
        const auto* Ship = Domain->FindShip(Id);
        if (!Ship || Ship->OwnerEmpireId == Player || Ship->BattleId != Battle->Id || Ship->Hull<=0) { continue; }
        auto Cmd = MakeBattleSelectionCommand(EPaxCampaignCommandKind::Target);
        Cmd.TargetShipId = Id;
        const auto Result = Domain->CanCommand(Cmd);
        const auto* Design = Domain->FindDesign(Ship->DesignId, Ship->DesignRevision);
        auto* Target = Button(Targets, FString::Printf(TEXT("#%d · %s"), Id, Design ? *FPaxShipIdentity::Label(*Domain, Id, Ui(Design->Name)) : *FPaxLocalization::Translate(TEXT("Schiff"))),
            TEXT("Target"), Id, 0, NAME_None, Result.Ok(), Availability(Result));
        FPaxUiTheme::ApplyButton(Target, EPaxUiTone::Danger, Selected && Selected->TargetShipId==Id);
        BindWorkspaceGate(Target, Cmd);
        auto* Readout = Text(Targets, FPaxLocalization::Format(TEXT("Hülle %d/%d · Schild %d/%d"),
            Ship->Hull, Ship->MaxHull, Ship->Shield, Ship->MaxShield), 10, true,
            FName(*FString::Printf(TEXT("BattleVitalReadout_%d"), Ship->Id)));
        BattleVitals.Add(Ship->Id, Readout);
    }
    const int32 CommandBonus = Domain->CommandBonusPercent(Player, Battle->Id);
    if (CommandBonus>0) { Text(Targets, FPaxLocalization::Format(TEXT("Flaggschiff · +%d %% Feuerkraft"), CommandBonus), 12, true); }
    AddBattleLog();
    RefreshBattleReadouts(*Domain);
}

const FPaxCampaignShip* UPaxAppShellWidget::BattleTacticTarget(const FPaxCampaign& Domain,
    const FPaxCampaignShip& Selected) const
{
    const auto Valid = [&](const FPaxCampaignShip* Candidate)
    {
        return Candidate && Candidate->Id != Selected.Id && Candidate->BattleId == Selected.BattleId
            && Candidate->Hull > 0 && Candidate->OwnerEmpireId != Selected.OwnerEmpireId
            && Domain.IsHostile(Selected.OwnerEmpireId, Candidate->OwnerEmpireId);
    };
    if (const FPaxCampaignShip* Explicit = Domain.FindShip(Selected.TargetShipId); Valid(Explicit))
    {
        return Explicit;
    }
    for (const FPaxCampaignShip& Candidate : Domain.GetState().Ships)
    {
        if (Valid(&Candidate)) { return &Candidate; }
    }
    return nullptr;
}

FString UPaxAppShellWidget::DescribeTacticClash(EPaxTacticClashResult Result)
{
    switch (Result)
    {
    case EPaxTacticClashResult::Counter: return FPaxLocalization::Translate(TEXT("GEGENSCHLAG · Deckung kontert den Vorstoß"));
    case EPaxTacticClashResult::Breakthrough: return FPaxLocalization::Translate(TEXT("DURCHBRUCH · Vorstoß bricht die Linie"));
    case EPaxTacticClashResult::Stalemate: return FPaxLocalization::Translate(TEXT("PATT · Kräfte binden sich"));
    case EPaxTacticClashResult::Distance: return FPaxLocalization::Translate(TEXT("DISTANZSPIEL · Reichweite gehalten"));
    default: return FPaxLocalization::Translate(TEXT("TAKTIK UNKLAR"));
    }
}

void UPaxAppShellWidget::RefreshBattleReadouts(const FPaxCampaign& Domain)
{
    const int32 Player = Campaign->GetPlayerEmpireId();
    for (const auto& Entry : BattleVitals)
    {
        const auto* Ship = Domain.FindShip(Entry.Key);
        if (!Ship) { continue; }
        const bool bHullCritical = Ship->MaxHull > 0 && Ship->Hull * 3 <= Ship->MaxHull;
        if (auto* Readout = Entry.Value.Get())
        {
            SetTextIfChanged(Readout, FPaxLocalization::Format(TEXT("Hülle %d/%d · Schild %d/%d"),
                Ship->Hull, Ship->MaxHull, Ship->Shield, Ship->MaxShield));
            const FSlateColor Tone(bHullCritical ? FPaxUiTheme::Coral() : FPaxUiTheme::Secondary());
            if (Readout->GetColorAndOpacity() != Tone) { Readout->SetColorAndOpacity(Tone); }
        }
    }
    const auto* Selected = Domain.FindShip(SelectedShipId);
    if (!BattleOrderState.IsValid() || !Selected || Selected->BattleId != SelectedBattleId) { return; }
    const float HullPercent = Selected->MaxHull > 0
        ? FMath::Clamp(static_cast<float>(Selected->Hull) / static_cast<float>(Selected->MaxHull), 0.f, 1.f) : 0.f;
    const float ShieldPercent = Selected->MaxShield > 0
        ? FMath::Clamp(static_cast<float>(Selected->Shield) / static_cast<float>(Selected->MaxShield), 0.f, 1.f) : 0.f;
    const bool bShieldOffline = Selected->ShieldOfflineUntilTick > Domain.GetState().Tick;
    const bool bHullCritical = Selected->MaxHull > 0 && Selected->Hull * 3 <= Selected->MaxHull;
    const bool bHullWorn = !bHullCritical && Selected->MaxHull > 0 && Selected->Hull * 3 <= Selected->MaxHull * 2;
    const FLinearColor HullTone = bHullCritical ? FPaxUiTheme::Coral()
        : bHullWorn ? FPaxUiTheme::Amber() : FPaxUiTheme::Ready();
    const FLinearColor ShieldTone = bShieldOffline ? FPaxUiTheme::Coral()
        : Selected->Shield <= 0 ? FPaxUiTheme::Steel() : FPaxUiTheme::Cyan();
    const bool bCritical = bHullCritical || bShieldOffline;
    const bool bWarning = !bCritical && (bHullWorn || Selected->Shield <= 0);
    const FLinearColor StateTone = Selected->bRetreating ? FPaxUiTheme::Amber()
        : bCritical ? FPaxUiTheme::Coral() : bWarning ? FPaxUiTheme::Amber() : FPaxUiTheme::Ready();
    const FString StateText = FPaxLocalization::Translate(Selected->bRetreating ? TEXT("RÜCKZUG")
        : bShieldOffline ? TEXT("SCHILD OFFLINE")
        : bHullCritical ? TEXT("KRITISCH")
        : bHullWorn ? TEXT("ANGESCHLAGEN")
        : Selected->Shield <= 0 ? TEXT("SCHILD LEER") : TEXT("STABIL"));
    if (auto* Bar = BattleConditionHullBar.Get())
    {
        ShowProgress(Bar, HullPercent);
        Bar->SetFillColorAndOpacity(HullTone);
    }
    if (auto* Bar = BattleConditionShieldBar.Get())
    {
        ShowProgress(Bar, ShieldPercent);
        Bar->SetFillColorAndOpacity(ShieldTone);
    }
    if (auto* Value = BattleConditionHullValue.Get())
    {
        SetTextIfChanged(Value, FPaxLocalization::Format(TEXT("HÜLLE %d/%d"), Selected->Hull, Selected->MaxHull));
        Value->SetColorAndOpacity(FSlateColor(HullTone));
    }
    if (auto* Value = BattleConditionShieldValue.Get())
    {
        SetTextIfChanged(Value, FPaxLocalization::Format(TEXT("SCHILD %d/%d"), Selected->Shield, Selected->MaxShield));
        Value->SetColorAndOpacity(FSlateColor(ShieldTone));
    }
    if (auto* Status = BattleConditionState.Get())
    {
        SetTextIfChanged(Status, StateText);
        Status->SetColorAndOpacity(FSlateColor(StateTone));
    }
    const bool bAtWaypoint = Selected->BattleX==Selected->MoveTargetX && Selected->BattleY==Selected->MoveTargetY;
    const FString Name = Selected->bRetreating ? FPaxLocalization::Translate(TEXT("Rückzug")) : Selected->bManualBattleMove
        ? FPaxLocalization::Translate(bAtWaypoint ? TEXT("Hält Position") : TEXT("Manövriert")) : Selected->TargetShipId>0
            ? FPaxLocalization::Translate(Selected->Tactic==EPaxCampaignTactic::KeepRange ? TEXT("Hält Distanz") : TEXT("Greift an"))
            : (FPaxLocalization::CurrentLanguage()==1 ? FString(TEXT("Ready")) : FString(TEXT("Bereit")));
    const FString Order = Selected->bRetreating
        ? FString::Printf(TEXT("%s · %s"), *Name, *Seconds(Selected->RetreatTicks)) : Name;
    SetTextIfChanged(BattleOrderState.Get(), FString::Printf(TEXT("#%d · %s"), Selected->Id, *Order));
    SetTextIfChanged(BattleWeaponState.Get(), Selected->CooldownTicks>0
        ? FPaxLocalization::Format(TEXT("Waffen laden · %s"), *Seconds(Selected->CooldownTicks)) : FPaxLocalization::Translate(TEXT("Waffen bereit")));
    if (auto* Doctrine = BattleTacticReadout.Get())
    {
        const FSlateColor Tone = Selected->Tactic==EPaxCampaignTactic::Breakthrough ? FPaxUiTheme::Coral()
            : Selected->Tactic==EPaxCampaignTactic::Shield ? FPaxUiTheme::Cyan()
            : Selected->Tactic==EPaxCampaignTactic::KeepRange ? FPaxUiTheme::Amber() : FPaxUiTheme::Secondary();
        SetTextIfChanged(Doctrine, DescribeTacticDoctrine(Selected->Tactic));
        const FSlateColor DetailTone(FPaxUiTheme::Ivory());
        if (Doctrine->GetColorAndOpacity() != DetailTone) { Doctrine->SetColorAndOpacity(DetailTone); }
        if (auto* Title = BattleTacticTitle.Get())
        {
            SetTextIfChanged(Title, DescribeTacticTitle(Selected->Tactic));
            if (Title->GetColorAndOpacity() != Tone) { Title->SetColorAndOpacity(Tone); }
        }
        if (auto* Meta = BattleTacticMeta.Get())
        {
            SetTextIfChanged(Meta, DescribeTacticMeta(Selected->Tactic));
            const FSlateColor MetaTone(FPaxUiTheme::Secondary());
            if (Meta->GetColorAndOpacity() != MetaTone) { Meta->SetColorAndOpacity(MetaTone); }
        }
        if (auto* Rail = BattleTacticRail.Get())
        {
            const FLinearColor RailTone=Tone.GetSpecifiedColor();
            if (!Rail->GetBrushColor().Equals(RailTone, .001f)) { Rail->SetBrushColor(RailTone); }
        }
        if (auto* Clash = BattleTacticClash.Get())
        {
            const FPaxCampaignShip* Target = BattleTacticTarget(Domain, *Selected);
            if (Target)
            {
                const EPaxTacticClashResult Result = UPaxGameAudioSubsystem::ClassifyTacticClash(
                    Selected->Tactic, Target->Tactic);
                const FString Readout = FPaxLocalization::Format(TEXT("TAKTIKDUELL · %s"), *DescribeTacticClash(Result));
                SetTextIfChanged(Clash, Readout);
                const FSlateColor ClashTone = Result==EPaxTacticClashResult::Counter ? FPaxUiTheme::Coral()
                    : Result==EPaxTacticClashResult::Breakthrough ? FPaxUiTheme::Amber()
                    : Result==EPaxTacticClashResult::Distance ? FPaxUiTheme::Cyan() : FPaxUiTheme::Secondary();
                if (Clash->GetColorAndOpacity() != ClashTone) { Clash->SetColorAndOpacity(ClashTone); }
            }
            else
            {
                SetTextIfChanged(Clash, TEXT("TAKTIKDUELL · Ziel wählen"));
                const FSlateColor ClashTone(FPaxUiTheme::Secondary());
                if (Clash->GetColorAndOpacity() != ClashTone) { Clash->SetColorAndOpacity(ClashTone); }
            }
        }
        const FText Hint = FText::FromString(DescribeTactic(Selected->Tactic));
        if (auto* Card = BattleTacticCard.Get())
        {
            if (!Card->GetToolTipText().EqualTo(Hint)) { FPaxUiTheme::SetToolTipText(Card, Hint); }
        }
    }
    const auto* Ordered = Selected->OrderKind==EPaxCampaignOrderKind::Attack ? Domain.FindShip(Selected->AttackTargetShipId) : nullptr;
    if (const bool bValid = Ordered && Ordered->BattleId==SelectedBattleId && Ordered->Hull>0 && Domain.IsHostile(Player, Ordered->OwnerEmpireId);
        auto* Target = BattleExplicitTarget.Get())
    {
        const bool bAcquired = bValid && Selected->TargetShipId==Ordered->Id && Domain.CanDetectBattleShip(*Selected,*Ordered);
        SetVisibilityIfChanged(Target, bValid ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
        if (bValid)
        {
            const bool bTacticalFireControl=Domain.GetState().Setup.RangeTacticsVersion==1;
            const int32 Reach=bTacticalFireControl && bAcquired?Domain.GetBattleWeaponReach(*Selected):0;
            const int64 DX=int64(Ordered->BattleX)-Selected->BattleX;
            const int64 DY=int64(Ordered->BattleY)-Selected->BattleY;
            const bool bNoWeapon=bTacticalFireControl && bAcquired && Reach<=0;
            const bool bOutOfReach=bTacticalFireControl && bAcquired && Reach>0 && DX*DX+DY*DY>int64(Reach)*Reach;
            const TCHAR* LockState=bNoWeapon?TEXT("Keine einsatzfähige Waffe"):bOutOfReach?TEXT("Außer Reichweite"):
                bAcquired?TEXT("Ziel erfasst"):TEXT("Zielsuche");
            FString Readout=FString::Printf(TEXT("%s · #%d"),*FPaxLocalization::Translate(LockState),Ordered->Id);
            if(bOutOfReach)
            {
                const auto& Journal=Domain.GetCombatShotJournal();
                for(auto It=Journal.rbegin();It!=Journal.rend();++It)
                {
                    if(It->FireTick+uint64(FMath::Max(Selected->CooldownTicks,8))<Domain.GetState().Tick)break;
                    if(It->BattleId!=SelectedBattleId || It->SourceShipId!=Selected->Id)continue;
                    const auto* Contact=Domain.FindShip(It->TargetShipId);
                    if(Contact && Contact->Id!=Ordered->Id && Contact->BattleId==SelectedBattleId
                        && Contact->Hull>0 && Domain.IsHostile(Player,Contact->OwnerEmpireId) && Domain.CanDetectBattleShip(*Selected,*Contact))
                        Readout+=TEXT("\n")+FPaxLocalization::Format(TEXT("Letzter Feuerkontakt · #%d"),Contact->Id);
                    break;
                }
            }
            SetTextIfChanged(Target, Readout);
            const FSlateColor Tone(bAcquired && !bOutOfReach && !bNoWeapon?FPaxUiTheme::Coral():FPaxUiTheme::Amber());
            if (Target->GetColorAndOpacity()!=Tone) { Target->SetColorAndOpacity(Tone); }
        }
    }
    if (auto* Escort = BattleEscortState.Get())
    {
        const auto* Protected = Domain.FindShip(Selected->EscortTargetShipId);
        const bool bValid = Protected && Domain.IsEscortAssignmentValid(*Selected,*Protected);
        SetVisibilityIfChanged(Escort, bValid ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
        if (bValid)
        {
            const bool bInCoverage=Domain.GetEscortProtectionPercent(*Selected,*Protected)>0;
            SetTextIfChanged(Escort, FString::Printf(TEXT("%s · #%d"), bInCoverage?*FPaxLocalization::Translate(TEXT("Deckung aktiv")):*FPaxLocalization::Translate(TEXT("Anschließen")),Protected->Id));
            const FSlateColor Tone(bInCoverage?FPaxUiTheme::Cyan():FPaxUiTheme::Amber());
            if (Escort->GetColorAndOpacity()!=Tone) { Escort->SetColorAndOpacity(Tone); }
        }
    }
}

void UPaxAppShellWidget::HandleAction(UPaxShellActionButton* Control)
{
    if (!Control || !Control->GetIsEnabled()) { return; }
    if (HandleGamepadTextAction(Control)) { return; }
    const FName Action = Control->Action;
    const int32 Id = Control->Id;
    const int32 Aux = Control->Aux;
    // Pointer preview fields demonstrate their own cursor on hover and change nothing.
    if (Action == TEXT("CursorPreview")) { return; }
    if (Action == TEXT("StartupSafeGraphics"))
    {
        FString Error;
        if (FPaxStartupGuard::AcceptSafeGraphicsMode(&Error))
        {
            NotifyResult(true, TEXT("Sicherer Grafikmodus aktiv: 1280×720 im Fenster, Qualitätsstufe 0, VSync, 60 FPS."));
            if (CurrentScreen == EPaxAppScreen::Title) { BuildTitle(); RefreshHeader(); }
        }
        else
        {
            SetOrderFeedback(Error);
            if (auto* Audio = UPaxGameAudioSubsystem::Get(this)) { Audio->NotifyError(TEXT("Result")); }
        }
        return;
    }
    if (Action == TEXT("StartupDismiss"))
    {
        FPaxStartupGuard::DismissIncident();
        if (CurrentScreen == EPaxAppScreen::Title) { BuildTitle(); RefreshHeader(); }
        return;
    }
    if (Action == TEXT("UpdateCheck"))
    {
        if (UPaxUpdateSubsystem* Update = GetUpdateSubsystem()) { Update->CheckNow(); RefreshUpdateUi(); }
        return;
    }
    if (Action == TEXT("UpdatePrimary"))
    {
        if (UPaxUpdateSubsystem* Update = GetUpdateSubsystem())
        {
            switch (Update->GetState())
            {
            case EPaxUpdateState::Available: Update->StartDownload(); break;
            case EPaxUpdateState::Downloading: Update->CancelDownload(); break;
            case EPaxUpdateState::Downloaded: Update->InstallDownloaded(); break;
            case EPaxUpdateState::Installed: Update->InstallDownloaded(); break;
            case EPaxUpdateState::Failed:
                if (Update->HasVerifiedDownload()) { Update->InstallDownloaded(); }
                else if (Update->HasAvailableRelease()) { Update->StartDownload(); }
                else { Update->CheckNow(); }
                break;
            default: break;
            }
            RefreshUpdateUi();
        }
        return;
    }
    if (HandleFeedbackAction(Control)) {return;}
    if (Action == TEXT("QuickJump")) { OpenQuickJump(); return; }
    if (Action == TEXT("QuickJumpGo"))
    {
        const int32 Kind=FMath::Clamp(Aux,0,static_cast<int32>(PaxQuickJump::EPaxQuickJumpKind::Research));
        ExecuteQuickJump(static_cast<PaxQuickJump::EPaxQuickJumpKind>(Kind),Id);
        return;
    }
    if (Action == TEXT("QuickJumpGoal")) { ExecuteQuickJumpGoal(Id); return; }
    if (Action == TEXT("AiBorderFocus"))
    {
        auto* PC = Cast<APaxGalaxyPlayerController>(GetOwningPlayer());
        if (PC) { PC->FocusAiBorder(Id); }
        return;
    }
    if (Action == TEXT("RoutePlan") || Action == TEXT("RouteStart") || Action == TEXT("RouteDiscard"))
    {
        auto* PC = Cast<APaxGalaxyPlayerController>(GetOwningPlayer());
        if (!PC || CurrentScreen != EPaxAppScreen::Galaxy || !AllowsOrderInput()) { return; }
        if (Action == TEXT("RouteStart")) { PC->ConfirmCampaignRoutePlan(); }
        else if (Action == TEXT("RouteDiscard")) { PC->CancelCampaignRoutePlan(); }
        else { PC->BeginCampaignRoutePlan(Id > 0 ? Id : SelectedFleetNumber); }
        RefreshRoutePanel();
        return;
    }
    if (Action == TEXT("RouteResume") || Action == TEXT("RouteCancel"))
    {
        if (CurrentScreen != EPaxAppScreen::Galaxy || !AllowsOrderInput() || !Campaign) { return; }
        FPaxCampaignCommand Command;
        Command.Kind = Action == TEXT("RouteResume") ? EPaxCampaignCommandKind::FleetRouteResume : EPaxCampaignCommandKind::FleetRouteCancel;
        Command.EmpireId = Campaign->GetPlayerEmpireId();
        Command.DefinitionId = Id > 0 ? Id : SelectedFleetNumber;
        if (Submit(Command)) { NotifyResult(true, Action == TEXT("RouteResume") ? TEXT("Flottenroute fortgesetzt.") : TEXT("Flottenroute abgebrochen.")); }
        RefreshRoutePanel();
        return;
    }
    if (Action==TEXT("ApplyInspectedPart")) {ApplyInspectedPart();return;}
    if (Action==TEXT("NewHullDraft")) {StartInspectedHullCopy();return;}
    if (Action==TEXT("RestoreWorkingDraft")) {RestoreWorkingDraft();return;}
    if (Action == TEXT("ShipyardView"))
    {
        bShipyardBuildView = Id == 1;
        // Each local view owns its scroll positions. Do not carry a long parts
        // list offset into the build controls or back into the design preview.
        Scrolls.Remove(EPaxAppScreen::Shipyard);
        ShowScreen(EPaxAppScreen::Shipyard);
        return;
    }
    if (HandleOpeningAction(Action,Id) || HandleResearchAction(Control)) { return; }
    if (IsPlanetAssaultAction(Action))
    {
        if (CurrentScreen != EPaxAppScreen::Planet || SelectedPlanetId != Id || !AllowsOrderInput()) { return; }
        const auto* Domain=Campaign?Campaign->GetCampaign():nullptr;
        const auto* Planet=Domain?Domain->FindPlanet(Id):nullptr;
        if (!Planet || Planet->OwnerEmpireId<0 || Planet->OwnerEmpireId==Campaign->GetPlayerEmpireId()) {return;}
        FPaxCampaignCommand Order;
        if (PreparePlanetAssault(Action, *Planet, Order)) { Submit(Order); }
        else { RefreshPlanetInspector(); }
        return;
    }
    if (Action == TEXT("FleetGroupAssignMode"))
    {
        if (Control != FleetGroupAssignMode || CurrentScreen != EPaxAppScreen::Fleet || !AllowsOrderInput()) { return; }
        bFleetGroupAssignmentArmed = !bFleetGroupAssignmentArmed;
        RefreshFleetTray();
        return;
    }
    if (Action == TEXT("FleetGroup"))
    {
        const bool bShift = GetOwningPlayer() && (GetOwningPlayer()->IsInputKeyDown(EKeys::LeftShift) || GetOwningPlayer()->IsInputKeyDown(EKeys::RightShift));
        const bool Assign = bShift || (CurrentScreen == EPaxAppScreen::Fleet && bFleetGroupAssignmentArmed && AllowsOrderInput());
        bFleetGroupAssignmentArmed = false;
        if (!Assign) { SelectedFleetNumber=Id; }
        OnFleetGroupRequested.Broadcast(Id,Assign); RefreshFleetTray(); return;
    }
    if(Action==TEXT("Inspector")){SetInspectorExpanded(!bInspectorExpanded);return;}
    if(Action==TEXT("AudioVolume"))
    {
        if(auto* Preferences=UPaxGameUserSettings::GetPaxSettings())
        {
            const auto Bus=static_cast<EPaxAudioBus>(FMath::Clamp(Id,0,static_cast<int32>(EPaxAudioBus::Count)-1));const float Current=Preferences->GetAudioGainDb(Bus);
            const float Steps[]={-60.f,-36.f,-24.f,-18.f,-12.f,-6.f,0.f};float Next=-60.f;
            for(float Step:Steps){if(Step>Current+.001f){Next=Step;break;}}
                            Preferences->SetAudioGainDb(Bus,Next);Preferences->SaveSettings();
                PulseOptionValue(Control);
            if (auto* Audio = UPaxGameAudioSubsystem::Get(this))
            {
                Audio->RefreshVolumes();
                // The music group is heard through its running bed, so it needs no preview
                // one-shot: the loop itself changes level on the next mix tick.
                const EPaxAudioCue Preview[] = {EPaxAudioCue::Click, EPaxAudioCue::Click, EPaxAudioCue::EnginePulse,
                    EPaxAudioCue::Research, EPaxAudioCue::Click, EPaxAudioCue::ReportOpen};
                if (Bus != EPaxAudioBus::Music) { Audio->PlayCue(Preview[static_cast<int32>(Bus)], TEXT("VolumePreview"), Id); }
            }
            RefreshOptionsControls();
        }
        return;
    }
    if (Action == TEXT("EdgeScroll"))
    {
        if (auto* Preferences = UPaxGameUserSettings::GetPaxSettings())
        {
            Preferences->SetEdgeScrollEnabled(!Preferences->GetEdgeScrollEnabled());
            Preferences->SaveSettings();
        }
        PulseOptionValue(Control);
        RefreshOptionsControls();
        return;
    }
    if (Action == TEXT("FrameRate"))
    {
        if (auto* Preferences = UPaxGameUserSettings::GetPaxSettings())
        {
            Preferences->SetFrameRateLimit(UPaxGameUserSettings::NextFrameRateLimit(Preferences->GetFrameRateLimit()));
            Preferences->ApplyNonResolutionSettings();
            Preferences->SaveSettings();
        }
        PulseOptionValue(Control);
        RefreshOptionsControls();
        return;
    }
    if (Action == TEXT("Language") || Action == TEXT("TextScale"))
    {
        if (auto* Preferences = UPaxGameUserSettings::GetPaxSettings())
        {
            if (Action == TEXT("Language")) { Preferences->SetLanguage(1 - Preferences->GetLanguage()); }
            else { Preferences->SetTextScaleIndex((Preferences->GetTextScaleIndex() + 1) % 3); }
            Preferences->SaveSettings();
        }
        // Labels and fonts are built from the live preference, so rebuild the
        // visible pages instead of patching single widgets.
        if (auto* Body = Bodies[EPaxAppScreen::Options].Get())
        {
            Body->ClearChildren();
            BuildOptions();
            RefreshOptionsControls();
        }
        BuildTitle();
        const struct { EPaxAppScreen Screen; const TCHAR* Caption; } NavCaptions[] = {
            {EPaxAppScreen::Galaxy, TEXT("Galaxie")}, {EPaxAppScreen::Planet, TEXT("Planeten")},
            {EPaxAppScreen::Research, TEXT("Forschung")}, {EPaxAppScreen::Shipyard, TEXT("Werft")},
            {EPaxAppScreen::Fleet, TEXT("Flotte")}, {EPaxAppScreen::Battle, TEXT("Kampf")},
            {EPaxAppScreen::Empire, TEXT("Reich")}, {EPaxAppScreen::Title, TEXT("Menü")}};
        for (const auto& Entry : NavCaptions)
        {
            auto* Nav = NavigationButtons.FindRef(static_cast<int32>(Entry.Screen)).Get();
            auto* Column = Nav ? Cast<UVerticalBox>(Nav->GetContent()) : nullptr;
            if (!Column) { continue; }
            for (UWidget* Child : Column->GetAllChildren())
            {
                if (auto* Caption = Cast<UTextBlock>(Child))
                {
                    SetTextIfChanged(Caption, Entry.Caption);
                    break;
                }
            }
            FPaxUiTheme::SetToolTipText(Nav, FText::FromString(FPaxLocalization::Translate(Entry.Caption)));
        }
        if (WorkspaceBackNav)
        {
            if (auto* Column = Cast<UVerticalBox>(WorkspaceBackNav->GetContent()))
            {
                for (UWidget* Child : Column->GetAllChildren())
                { if (auto* Caption = Cast<UTextBlock>(Child)) { SetTextIfChanged(Caption, TEXT("Zurück")); break; } }
            }
        }
        if (PauseButton) { if (auto* Label = Cast<UTextBlock>(PauseButton->GetContent())) { SetTextIfChanged(Label, TEXT("Pause")); } }
        if (OrbitButton) { if (auto* Label = Cast<UTextBlock>(OrbitButton->GetContent())) { SetTextIfChanged(Label, TEXT("Bahn 30×")); } }
        PulseOptionValue(Control);
        return;
    }
    if (Action == TEXT("AiAggression"))
    {
        if (auto* Preferences = UPaxGameUserSettings::GetPaxSettings())
        {
            const int32 Next = (Preferences->GetAiAggression() + 1) % 3;
            Preferences->SetAiAggression(Next);
            Preferences->SaveSettings();
        }
        PulseOptionValue(Control);
        RefreshOptionsControls();
        return;
    }
    if(Action==TEXT("CombatImpact")||Action==TEXT("CombatShake")||Action==TEXT("CombatHitstop"))
    {
        if(auto* Preferences=UPaxGameUserSettings::GetPaxSettings())
        {
            if (Action == TEXT("CombatImpact")) { Preferences->SetCombatImpactEnabled(!Preferences->GetCombatImpactEnabled()); }
            else if (Action == TEXT("CombatShake")) { Preferences->SetCombatShakeEnabled(!Preferences->GetCombatShakeEnabled()); }
            else { Preferences->SetCombatHitstopEnabled(!Preferences->GetCombatHitstopEnabled()); }
            Preferences->SaveSettings();
            PulseOptionValue(Control);
            RefreshOptionsControls();
        }
        return;
    }
    if(Action==TEXT("HapticStrength"))
    {
        if(auto* Preferences=UPaxGameUserSettings::GetPaxSettings())
        {
            const float Steps[]={0.f,.25f,.50f,.75f,1.f};
            const float Current=Preferences->GetHapticGain();
            float Next=0.f;
            for(float Step:Steps){if(Step>Current+.001f){Next=Step;break;}}
            Preferences->SetHapticGain(Next);
            Preferences->SaveSettings();
            PulseOptionValue(Control);
            RefreshOptionsControls();
        }
        return;
    }
    if(Action==TEXT("HapticMono"))
    {
        if(auto* Preferences=UPaxGameUserSettings::GetPaxSettings())
        {
            Preferences->SetHapticMono(!Preferences->GetHapticMono());
            Preferences->SaveSettings();
            PulseOptionValue(Control);
            RefreshOptionsControls();
        }
        return;
    }
    if(Action==TEXT("InterfaceTheme")||Action==TEXT("ReducedMotion"))
    {
        if(auto* Preferences=UPaxGameUserSettings::GetPaxSettings())
        {
            if (Action == TEXT("InterfaceTheme"))
            {
                if (Id == Preferences->GetInterfaceTheme()) { return; }
                const FLinearColor OldIvory = FPaxUiTheme::Ivory();
                const FLinearColor OldSecondary = FPaxUiTheme::Secondary();
                Preferences->SetInterfaceTheme(Id);
                ApplyInterfaceTheme(OldIvory,OldSecondary);
                PulseOptionValue(Control);
            }
            else
            {
                Preferences->SetReducedMenuMotion(!Preferences->GetReducedMenuMotion());
                PulseOptionValue(Control);
            }
            Preferences->SaveSettings();
            RefreshOptionsControls();
        }
        return;
    }
    if (Action == TEXT("BuildingScope")) { BuildingScopeFilter=Id; BuildingPage=0; RefreshPage(); return; }
    if (Action == TEXT("BuildingPage")) { BuildingPage=FMath::Max(0,BuildingPage+Id); RefreshPage(); return; }
    if (Action == TEXT("BuildingLocked")) { bShowLockedBuildings=!bShowLockedBuildings; BuildingPage=0; RefreshPage(); return; }
    if (Action == TEXT("PartsPage")) { PartsPage=FMath::Max(0,PartsPage+Id); RefreshPage(); return; }
    if (Action == TEXT("PartsFilter"))
    {
        const int32 Filter=FMath::Clamp(Id,0,4);
        if (Filter!=PartsFilter) { PartsFilter=Filter; PartsPage=0; RefreshPage(); }
        return;
    }
    if (Action == TEXT("SystemMap"))
    {
        const int32 SystemId = GetNavigationSystemId();
        SetPlanetDirectoryOpen(false);
        if (auto* PC = Cast<APaxGalaxyPlayerController>(GetOwningPlayer())) { PC->ShowCampaignSystem(SystemId); }
        return;
    }
    if (Action == TEXT("WorkspaceBack"))
    {
        if (NavigateWorkspaceBack()) { if (auto* Audio = UPaxGameAudioSubsystem::Get(this)) { Audio->NotifyCancel(TEXT("WorkspaceBack")); } }
        return;
    }
    if (Action == TEXT("PlanetDirectory"))
    {
        SetPlanetDirectoryOpen(!bPlanetDirectoryOpen && GetNavigationSystemId() > 0);
        return;
    }
    if (Action == TEXT("PlanetDirectoryEntry"))
    {
        const auto* Domain = Campaign ? Campaign->GetCampaign() : nullptr;
        const auto* Planet = Domain ? Domain->FindPlanet(Id) : nullptr;
        if (bPlanetDirectoryOpen && Planet && !Planet->bDestroyed && Planet->SystemId == GetNavigationSystemId()) { ShowPlanet(Id); }
        return;
    }
    if (Action == TEXT("Route"))
    {
        if (Id < 0 || Id > static_cast<int32>(EPaxAppScreen::Empire)) { return; }
        const auto Destination = static_cast<EPaxAppScreen>(Id);
        if (Destination == EPaxAppScreen::Galaxy && CurrentScreen == Destination
            && NavigationMap.IsValid() && NavigationMap->GetFocusedSystemId() > 0)
        { RememberWorkspaceLocation(); }
        if (Destination != EPaxAppScreen::Galaxy || CurrentScreen != Destination) { ShowScreen(Destination); }
        if (Destination == EPaxAppScreen::Galaxy)
        {
            SetPlanetDirectoryOpen(false);
            if (auto* PC = Cast<APaxGalaxyPlayerController>(GetOwningPlayer())) { PC->ShowGalaxyOverview(); }
        }
        return;
    }
    if (Action == TEXT("Resume")) { ShowScreen(ReturnScreen >= EPaxAppScreen::Galaxy ? ReturnScreen : EPaxAppScreen::Galaxy); return; }
    if (Action == TEXT("CloseModal"))
    {
        if (auto* Audio = UPaxGameAudioSubsystem::Get(this)) { Audio->NotifyCancel(TEXT("CloseModal")); }
        CloseModal(); return;
    }
    if (Action == TEXT("AskQuit")) { Confirm(TEXT("Pax Aeterna beenden? Der aktuelle Spielstand wird automatisch gespeichert."), TEXT("Quit"), 0, Control); return; }
    if (Action == TEXT("Quit"))
    {
        if (Campaign && Campaign->HasActiveGame()) { Campaign->SaveBeforeExit(); }
        if (auto* Audio = UPaxGameAudioSubsystem::Get(this)) { Audio->NotifyConfirm(TEXT("Quit")); }
        UKismetSystemLibrary::QuitGame(this, GetOwningPlayer(), EQuitPreference::Quit, false); return;
    }
    if (Action == TEXT("Help")) { ToggleHelp(); return; }
    if (Action == TEXT("Difficulty"))
    {
        const bool RestoreFocus = Control && (Control->HasAnyUserFocus() || Control->HasFocusedDescendants());
        if (auto* Preferences = UPaxGameUserSettings::GetPaxSettings())
        {
            Preferences->SetAiAggression(Id);
            Preferences->SaveSettings();
        }
        CaptureSetupForm();
        Setup.PhysicalWorldVersion = 1;
        Setup.AstronomicalDaysPerSimSecondMillionths = FPaxCampaignSetup::CurrentAstronomicalDaysPerSimSecondMillionths;
        BuildNewGame();
        RestoreSetupFocus(RestoreFocus, Cast<UPaxShellActionButton>(WidgetTree->FindWidget(FName(*FString::Printf(TEXT("SetupDifficulty%d"), Id)))));
        return;
    }
    if (Action == TEXT("CampaignGoal"))
    {
        const bool RestoreFocus = Control && (Control->HasAnyUserFocus() || Control->HasFocusedDescendants());
        if (auto* Preferences = UPaxGameUserSettings::GetPaxSettings())
        {
            Preferences->SetCampaignGoal(Id);
            Preferences->SaveSettings();
        }
        CaptureSetupForm();
        Setup.PhysicalWorldVersion = 1;
        Setup.AstronomicalDaysPerSimSecondMillionths = FPaxCampaignSetup::CurrentAstronomicalDaysPerSimSecondMillionths;
        BuildNewGame();
        RestoreSetupFocus(RestoreFocus, Cast<UPaxShellActionButton>(WidgetTree->FindWidget(FName(*FString::Printf(TEXT("SetupGoal%d"), Id)))));
        return;
    }
    if (Action == TEXT("FrontierSetup"))
    {
        const bool RestoreFocus = Control && (Control->HasAnyUserFocus() || Control->HasFocusedDescendants());
        CaptureSetupForm();
        Setup.PhysicalWorldVersion = 1;
        Setup.AstronomicalDaysPerSimSecondMillionths = FPaxCampaignSetup::CurrentAstronomicalDaysPerSimSecondMillionths;
        Setup.FrontierSectorVersion = Setup.FrontierSectorVersion == 1 ? 0 : 1;
        BuildNewGame();
        RestoreSetupFocus(RestoreFocus, NewGameFrontierButton);
        return;
    }
    if (Action == TEXT("Race"))
    {
        if (Setup.PlayerRace.PresetId == Id) { return; }
        const bool RestoreFocus = Control && (Control->HasAnyUserFocus() || Control->HasFocusedDescendants());
        CaptureSetupForm();
        Setup.PhysicalWorldVersion=1;
        Setup.AstronomicalDaysPerSimSecondMillionths=FPaxCampaignSetup::CurrentAstronomicalDaysPerSimSecondMillionths;
        if (Id == -1)
        {
            Setup.PlayerRace.PresetId = -1;
            Setup.PlayerRace.Name = Sim(CustomName);
            Setup.PlayerRace.TraitIds = CustomTraits;
        }
        else
        {
            for (const auto& Race : FPaxCampaignCatalog::ExpandedRaces())
            {if (Race.PresetId==Id) {Setup.PlayerRace=Race;Setup.VisualStyle=Race.PresetId-2;break;}}
        }
        BuildNewGame();
        if (auto* Audio = UPaxGameAudioSubsystem::Get(this)) { Audio->NotifyRaceSelect(Id); }
        RestoreSetupFocus(RestoreFocus, NewGameRaceButtons.FindRef(Id).Get());
        return;
    }
    if (Action == TEXT("Trait"))
    {
        CaptureSetupForm();
        if (Setup.PlayerRace.PresetId != -1 || !FPaxCampaignCatalog::Trait(Id)) { return; }
        auto It = std::find(CustomTraits.begin(), CustomTraits.end(), Id);
        const bool Select = It == CustomTraits.end();
        if (Select) { CustomTraits.push_back(Id); } else { CustomTraits.erase(It); }
        Setup.PlayerRace.TraitIds = CustomTraits;
        SetNavigationStyle(Control, Select);
        int32 Spent = 0;
        for (const int32 TraitId : CustomTraits)
        {
            if (const auto* Trait = FPaxCampaignCatalog::Trait(TraitId)) { Spent += Trait->Points; }
        }
        SetTextIfChanged(NewGameTraitBudget, FPaxLocalization::Format(TEXT("Merkmalspunkte · %d / %d"), Spent, FPaxCampaignCatalog::CustomTraitBudget));
        const auto ValidRace = FPaxCampaignCatalog::ValidateRace(Setup.PlayerRace);
        SetNewGameFeedback(ValidRace.Ok() ? FString() : Availability(ValidRace));
        return;
    }
    if (!Campaign) { NotifyResult(false, FString()); return; }
    if (Action == TEXT("ChronicleFilter"))
    {
        ChronicleFilter = FMath::Clamp(Id, 0, 3);
        RefreshPage();
        return;
    }
    if (Action == TEXT("BriefingBattle"))
    {
        if (Id > 0) { SelectedBattleId = Id; ShowScreen(EPaxAppScreen::Battle); }
        return;
    }
    if (Action == TEXT("BriefingShip"))
    {
        const auto* Domain = Campaign->GetCampaign();
        const auto* Ship = Domain ? Domain->FindShip(Id) : nullptr;
        if (Ship && Ship->OwnerEmpireId == Campaign->GetPlayerEmpireId() && Ship->Hull > 0)
        {
            SelectedShipId = Id;
            SelectedSystemId = Ship->SystemId;
            SetFleetSelection({Id});
            ShowScreen(EPaxAppScreen::Fleet);
        }
        return;
    }
    if (Action == TEXT("BriefingPlanet")) { ShowPlanet(Id); return; }
    if (Action == TEXT("BriefingResearch"))
    {
        if (Id > 0) { SelectedResearchId = Id; ResearchFilter = {}; ShowScreen(EPaxAppScreen::Research); }
        return;
    }
    if (Action == TEXT("BriefingEmpire")) { RefreshPage(); return; }
    if (Action == TEXT("AutoExplore"))
    {
        const int32 TargetShip = Id > 0 ? Id : SelectedShipId;
        const bool bEnable = !Campaign->IsAutoExploreEnabled(TargetShip);
        if (Campaign->SetAutoExplore(TargetShip, bEnable))
        {
            NotifyResult(true, bEnable ? TEXT("Auto-Erkundung aktiviert.") : TEXT("Auto-Erkundung deaktiviert."));
            if (auto* Audio = UPaxGameAudioSubsystem::Get(this))
            {
                if (bEnable && !LastShellFeedback.IsEmpty()) { Audio->NotifyConfirm(TEXT("AutoExplore")); }
                else if (!bEnable) { Audio->NotifyCancel(TEXT("AutoExplore")); }
            }
            RefreshAutoExploreButton(GalaxyAutoExploreButton, SelectedShipId);
            RefreshAutoExploreButton(FleetAutoExploreButton, SelectedShipId);
        }
        else { NotifyResult(false, FString()); }
        return;
    }
    if (Action == TEXT("DecisionEventOpen")) { OpenDecisionEventCard(); return; }
    if (Action == TEXT("DecisionEventOption"))
    {
        const auto* Domain = Campaign ? Campaign->GetCampaign() : nullptr;
        const auto* Open = Domain ? Domain->FindOpenDecisionEvent() : nullptr;
        if (!Open || !Campaign->IsNetworkSynchronized() || Campaign->HasEnded() || Campaign->IsCommandPending())
        { NotifyResult(false, FString()); return; }
        auto Order = Command(EPaxCampaignCommandKind::DecisionEvent);
        Order.DefinitionId = Open->EventId; Order.Revision = Id;
        Order.PlanetId = 0; Order.ShipId = 0; Order.DesignId = 0;
        if (Submit(Order)) { NotifyResult(true, TEXT("Ereignis entschieden.")); }
        return;
    }
    if (Action == TEXT("EmpireAbility")) { Submit(AbilityCommand(Id)); return; }
    if (Action == TEXT("DiplomacyAction"))
    {
        auto Cmd=Command(EPaxCampaignCommandKind::Ability);Cmd.DefinitionId=Id;Cmd.X=Aux;
        Submit(Cmd);return;
    }
    if (Action == TEXT("FleetTactic"))
    {
        auto Cmd=Command(EPaxCampaignCommandKind::FleetTactic); Cmd.DefinitionId=SelectedFleetNumber; Cmd.Tactic=static_cast<EPaxCampaignTactic>(Id);
        if (Submit(Cmd)) { if (auto* Audio=UPaxGameAudioSubsystem::Get(this)) { Audio->NotifyTactic(Cmd.Tactic); } }
        return;
    }
    if (Action == TEXT("DefendOrbit"))
    {
        Submit(MakeOrbitDefenseCommand(Id));
        return;
    }
    if (Action == TEXT("AskStart") || Action == TEXT("StartNow") || Action == TEXT("AskHost") || Action == TEXT("HostNow"))
    {
        CaptureSetupForm();
        if (!LexTryParseString(Setup.Seed, *SeedDraft))
        {
            const FString Message = FPaxLocalization::Translate(TEXT("Der Seed muss eine gültige ganze Zahl sein."));
            SetNewGameFeedback(Message);
            StatusText->SetText(FText::FromString(Message));
            if (auto* Audio = UPaxGameAudioSubsystem::Get(this)) { Audio->NotifyWarning(TEXT("Seed")); }
            return;
        }
        const auto RaceResult = FPaxCampaignCatalog::ValidateRace(Setup.PlayerRace);
        if (!RaceResult.Ok())
        {
            const FString Message = Ui(RaceResult.Message);
            SetNewGameFeedback(Message);
            StatusText->SetText(FText::FromString(Message));
            if (auto* Audio = UPaxGameAudioSubsystem::Get(this)) { Audio->NotifyWarning(TEXT("Race")); }
            return;
        }
        SetNewGameFeedback(FString());
        // Difficulty and campaign goal become fixed rules of the new campaign.
        if (const auto* Preferences = UPaxGameUserSettings::GetPaxSettings())
        {
            Setup.CampaignGoal = FMath::Clamp(Preferences->GetCampaignGoal(), 0, 3);
            Setup.AiDifficulty = FMath::Clamp(Preferences->GetAiAggression(), 0, 2);
        }
        const bool Host = Action == TEXT("AskHost") || Action == TEXT("HostNow");
        const bool Ask = Action == TEXT("AskStart") || Action == TEXT("AskHost");
        if (Ask && Campaign->HasActiveGame())
        {
            Confirm(TEXT("Eine neue Kampagne beginnen? Der aktuelle Zustand wird ersetzt. Speichere die laufende Partie vorher, wenn du sie behalten möchtest."),
                Host ? FName(TEXT("HostNow")) : FName(TEXT("StartNow")), 0, Control);
            return;
        }
        const bool Ok = Host ? Campaign->HostCampaign(Setup) : Campaign->NewCampaign(Setup);
        NotifyResult(Ok, Host ? Campaign->GetNetworkStatus() : TEXT("Neue Kampagne gestartet."));
        if (Ok)
        {
            if (Action == TEXT("StartNow") || Action == TEXT("HostNow"))
            { if (auto* Audio = UPaxGameAudioSubsystem::Get(this)) { Audio->NotifyConfirm(TEXT("NewGame")); } }
            // Interactive starts (AskStart/StartNow/AskHost/HostNow) open in a planning
            // pause; direct subsystem calls stay unpaused.
            Campaign->SetPlanningPausePending(true);
            Campaign->SetUserPaused(true);
            bPlanningPauseActive = true;
        }
        if (Ok) { ReturnScreen = EPaxAppScreen::Galaxy; ShowScreen(EPaxAppScreen::Galaxy); }
        else { CloseModal(); SetNewGameFeedback(Campaign->GetLastError()); }
        return;
    }
    if (Action == TEXT("ExportSlot"))
    {
        FString Path = SaveTransferPath;
        if (auto* Edit = TransferPathInput.Get()) { Path = Edit->GetText().ToString().TrimStartAndEnd(); }
        SaveTransferPath = Path;
        const FString Resolved = Path.IsEmpty() ? Campaign->GetDefaultExportPath(Id) : Path;
        const bool Exported = Campaign->ExportSlot(Id, Resolved);
        if (Exported) { SaveTransferPath = Resolved; }
        NotifyResult(Exported, FPaxLocalization::Format(TEXT("Spielstand exportiert nach %s."), *Resolved));
        if (Exported) { if (auto* Audio = UPaxGameAudioSubsystem::Get(this)) { Audio->NotifyConfirm(TEXT("Save")); } }
        Refresh(); return;
    }
    if (Action == TEXT("ImportSlot") || Action == TEXT("AskImport") || Action == TEXT("ImportNow"))
    {
        FString Path;
        if (Action == TEXT("ImportNow")) { Path = PendingImportPath; PendingImportPath.Empty(); }
        else
        {
            Path = SaveTransferPath;
            if (auto* Edit = TransferPathInput.Get()) { Path = Edit->GetText().ToString().TrimStartAndEnd(); }
            SaveTransferPath = Path;
        }
        const FString Resolved = Path.IsEmpty() ? Campaign->GetDefaultExportPath(Id) : Path;
        if (Action == TEXT("AskImport"))
        {
            PendingImportPath = Resolved;
            Confirm(FPaxLocalization::Format(TEXT("Spielstand in Slot %d aus Datei überschreiben?"), Id), TEXT("ImportNow"), Id, Control);
            return;
        }
        const bool Imported = Campaign->ImportSlot(Resolved, Id);
        if (Imported) { SaveTransferPath = Resolved; }
        NotifyResult(Imported, TEXT("Spielstand importiert."));
        if (Imported) { if (auto* Audio = UPaxGameAudioSubsystem::Get(this)) { Audio->NotifyConfirm(TEXT("Load")); } }
        CloseModal(); Refresh(); return;
    }
    if (Action == TEXT("AskSave") || Action == TEXT("SaveNow"))
    {
        bool Exists = false;
        for (const auto& SaveInfo : Campaign->GetSaveSlots()) { if (SaveInfo.Slot == Id) { Exists = SaveInfo.bExists; break; } }
        if (Action == TEXT("AskSave") && Exists) { Confirm(FPaxLocalization::Format(TEXT("Spielstand in Slot %d überschreiben?"), Id), TEXT("SaveNow"), Id, Control); return; }
        const bool Saved = Campaign->SaveSlot(Id);
        NotifyResult(Saved, FPaxLocalization::Format(TEXT("Kampagne in Slot %d gespeichert."), Id));
        if (Saved) { if (auto* Audio = UPaxGameAudioSubsystem::Get(this)) { Audio->NotifyConfirm(TEXT("Save")); } }
        CloseModal(); Refresh(); return;
    }
    if (Action == TEXT("AskLoad") || Action == TEXT("LoadNow"))
    {
        if (Action == TEXT("AskLoad") && Campaign->HasActiveGame()) { Confirm(TEXT("Diesen Spielstand laden und die laufende Kampagne ersetzen?"), TEXT("LoadNow"), Id, Control); return; }
        const bool Ok = Campaign->LoadSlot(Id, true);
        NotifyResult(Ok, TEXT("Kampagne geladen."));
        if (Ok) { if (auto* Audio = UPaxGameAudioSubsystem::Get(this)) { Audio->NotifyConfirm(TEXT("Load")); } }
        if (Ok) { ReturnScreen = EPaxAppScreen::Galaxy; ShowScreen(EPaxAppScreen::Galaxy); }
        else { CloseModal(); Refresh(); }
        return;
    }
    if (Action == TEXT("Join"))
    {
        const FString Address = AddressInput ? AddressInput->GetText().ToString().TrimStartAndEnd() : FString();
        const bool Ok = Campaign->JoinCampaign(Address);
        NotifyResult(Ok, Campaign->GetNetworkStatus());
        if (Ok) { if (auto* Audio = UPaxGameAudioSubsystem::Get(this)) { Audio->NotifyConfirm(TEXT("Join")); } }
        return;
    }
    if (Action == TEXT("Pause"))
    {
        ToggleCampaignPause(); return;
    }
    if (Action == TEXT("StartClock"))
    {
        if (Campaign && Campaign->HasActiveGame() && Campaign->IsNetworkSynchronized())
        {
            Campaign->SetPlanningPausePending(false);
            bPlanningPauseActive = false;
            if (auto* PC = Cast<APaxGalaxyPlayerController>(GetOwningPlayer())) { PC->RequestCampaignPause(false); }
            else if (!Campaign->IsNetworkClient()) { Campaign->SetAuthorityPause(false); }
            RefreshPlanningPause();
            RefreshHeader();
            NotifyResult(true, TEXT("Simulation gestartet."));
        }
        return;
    }
    if (Action == TEXT("Speed")) { Campaign->SetSpeed(UPaxCampaignSubsystem::NextSpeed(Campaign->GetSpeed())); RefreshHeader(); return; }
    if (Action == TEXT("OrbitScale"))
    {
        const int32 Scale = Campaign->GetPresentationOrbitScale();
        Campaign->SetPresentationOrbitScale(Scale == 1 ? 30 : Scale == 30 ? 120 : 1);
        RefreshHeader(); return;
    }
    if (Action == TEXT("AutoPause")) { Campaign->SetAutoPause(Id, !Campaign->GetAutoPause(Id)); PulseOptionValue(Control); RefreshOptionsControls(); return; }
    if (Action == TEXT("Resolution"))
    {
        const TArray<FString> Choices = {TEXT("1280x720"),TEXT("1600x900"),TEXT("1920x1080"),TEXT("2560x1440"),TEXT("3840x2160")};
        PendingResolution = Choices[(Choices.IndexOfByKey(PendingResolution) + 1) % Choices.Num()];
        SetVisibilityIfChanged(OptionFeedback, ESlateVisibility::Collapsed);
        PulseOptionValue(Control);
        RefreshOptionsControls(); return;
    }
    if (Action == TEXT("WindowMode") || Action == TEXT("Quality"))
    {
        if (Action == TEXT("WindowMode")) { PendingWindowMode = (PendingWindowMode + 1) % 3; }
        else { PendingQuality = (PendingQuality + 1) % 4; }
        SetVisibilityIfChanged(OptionFeedback, ESlateVisibility::Collapsed);
        PulseOptionValue(Control);
        RefreshOptionsControls();
        return;
    }
    if (Action == TEXT("ApplyOptions") || Action == TEXT("ResetOptions"))
    {
        if (UGameUserSettings* Settings = GEngine ? GEngine->GetGameUserSettings() : nullptr)
        {
            if (Action == TEXT("ApplyOptions"))
            {
                FString Width, Height;
                int32 W = 0, H = 0;
                if (PendingResolution.Split(TEXT("x"), &Width, &Height) && LexTryParseString(W, *Width) && LexTryParseString(H, *Height))
                {
                    Settings->SetScreenResolution(FIntPoint(W, H));
                    Settings->SetFullscreenMode(static_cast<EWindowMode::Type>(PendingWindowMode));
                    Settings->SetOverallScalabilityLevel(PendingQuality);
                    Settings->ApplySettings(false);
                    Settings->SaveSettings();
                    SetTextIfChanged(OptionFeedback, TEXT("Anzeigeeinstellungen angewendet."));
                    SetVisibilityIfChanged(OptionFeedback, ESlateVisibility::HitTestInvisible);
                }
            }
            else
            {
                const auto Resolution = Settings->GetScreenResolution();
                PendingResolution = FString::Printf(TEXT("%dx%d"), Resolution.X, Resolution.Y);
                PendingWindowMode = static_cast<int32>(Settings->GetFullscreenMode());
                PendingQuality = FMath::Clamp(Settings->GetOverallScalabilityLevel(), 0, 3);
                SetVisibilityIfChanged(OptionFeedback, ESlateVisibility::Collapsed);
            }
        }
        RefreshOptionsControls(); return;
    }
    if (Action == TEXT("Planet")) { ShowPlanet(Id); return; }
    if (Action == TEXT("System"))
    {
        if (const auto* Domain = Campaign->GetCampaign())
        {
            for (const auto& Planet : Domain->GetState().Planets) { if (Planet.SystemId == Id) { OpenPlanet(Id, Planet.Id); break; } }
        }
        return;
    }
    if (Action == TEXT("YardPlanet"))
    {
        if (const auto* Planet = Campaign->GetCampaign()->FindPlanet(Id)) { SelectedPlanetId = Id; SelectedSystemId = Planet->SystemId; }
        RefreshPage(); return;
    }
    if (Action == TEXT("SelectDesign")) { SelectedDesignId = Id; SelectedDesignRevision = Aux; RefreshPage(); return; }
    if (Action == TEXT("SelectShip") || Action == TEXT("BattleShip"))
    {
        if (CurrentScreen == EPaxAppScreen::Fleet) { SetFleetSelection({Id}); }
        SetSelectedShipContext(Id);
        OnInspectorShipSelected.Broadcast(Id);
        return;
    }
    if (Action == TEXT("BattleSelectAll") && CurrentScreen == EPaxAppScreen::Battle && Id == SelectedBattleId)
    {
        auto* PC = Cast<APaxGalaxyPlayerController>(GetOwningPlayer());
        const auto* Domain = Campaign ? Campaign->GetCampaign() : nullptr;
        const auto* Battle = Domain ? Domain->FindBattle(Id) : nullptr;
        if (PC && Battle && Battle->bActive)
        {
            TArray<int32> Ships;
            for (int32 ShipId : Battle->ShipIds)
                if (const auto* Ship = Domain->FindShip(ShipId))
                    if (Ship->Hull > 0 && Ship->BattleId == Id && Ship->OwnerEmpireId == Campaign->GetPlayerEmpireId())
                        Ships.Add(ShipId);
            PC->SelectCampaignShips(Ships);
        }
        return;
    }
    if (Action == TEXT("SelectBattle")) { SelectedBattleId = Id; ShowScreen(EPaxAppScreen::Battle); return; }
    if (Action == TEXT("AskAutoResolveBattle"))
    {
        const auto* Domain = Campaign ? Campaign->GetCampaign() : nullptr;
        if (!Domain) { return; }
        const auto Order = MakeAutoResolveCommand(Id);
        const auto Result = Domain->CanCommand(Order);
        if (!Result.Ok())
        {
            NotifyResult(false, Availability(Result));
            return;
        }
        const auto* Battle = Domain->FindBattle(Id);
        const FString Where = Battle ? SystemName(Domain->GetState(), Battle->SystemId) : FString::Printf(TEXT("#%d"), Id);
        Confirm(FPaxLocalization::Format(TEXT("Gefecht in %s automatisch auflösen? Die Schlacht wird sofort mit denselben Kampfformeln berechnet; die Ansicht wechselt nicht in den taktischen Modus."), *Where),
            TEXT("AutoResolveBattle"), Id, Control);
        return;
    }
    if (Action == TEXT("AutoResolveBattle"))
    {
        const auto Order = MakeAutoResolveCommand(Id);
        const bool bClient = Campaign && Campaign->IsNetworkClient();
        CloseModal(false);
        const bool Ok = Submit(Order);
        if (Ok)
        {
            if (!bClient)
            {
                const auto* Domain = Campaign->GetCampaign();
                const auto* Report = Domain ? Domain->GetBattleReport(Id) : nullptr;
                const int32 Player = Campaign->GetPlayerEmpireId();
                const FString Outcome = FPaxLocalization::Translate(!Report ? TEXT("abgeschlossen.") :
                    Report->WinnerEmpireId == Player ? TEXT("Sieg.") :
                    Report->WinnerEmpireId >= 0 ? TEXT("Niederlage.") : TEXT("Unentschieden."));
                NotifyResult(true, FPaxLocalization::Format(TEXT("Gefecht #%d automatisch aufgelöst: %s Bericht im Ereignisstreifen."), Id, *Outcome));
                if (auto* Audio = UPaxGameAudioSubsystem::Get(this)) { Audio->NotifyConfirm(TEXT("AutoResolveBattle")); }
            }
            ReturnScreen = EPaxAppScreen::Galaxy;
            ShowScreen(EPaxAppScreen::Galaxy);
        }
        return;
    }
    if (Action == TEXT("PreviewRotate")) { OnPreviewInteraction.Broadcast(static_cast<float>(Id), 0.f); return; }
    if (Action == TEXT("PreviewZoom")) { OnPreviewInteraction.Broadcast(0.f, static_cast<float>(Id)); return; }
    if (DesignNameInput && CurrentScreen == EPaxAppScreen::Shipyard) { Draft.Name = Sim(DesignNameInput->GetText().ToString()); }
    bool DraftChanged = false;
    if (Action == TEXT("NewDesign"))
    {
        Draft = FPaxCampaignDesign(); Draft.Name = "Spitze I"; Draft.ModuleIds = {1}; bHasComparisonBase=false;PickDefaults(); DraftChanged = true;
    }
    else if (Action == TEXT("EditDesign"))
    {
        if (const auto* Design = Campaign->GetCampaign()->FindDesign(Id, Aux)) { Draft = *Design;ComparisonBase=Draft;bHasComparisonBase=true; DraftChanged = true; }
    }
    else if (Action == TEXT("Hull"))
    {
        if (const auto* Hull = FPaxCampaignCatalog::Hull(Id))
        {
            if (Campaign->GetCampaign()->HasTech(Campaign->GetPlayerEmpireId(), Hull->RequiredTechId)) { Draft.HullId = Id; DraftChanged = true; }
        }
    }
    else if (Action == TEXT("Core"))
    {
        if (const auto* Core = FPaxCampaignCatalog::Core(Id))
        {
            if (Campaign->GetCampaign()->HasTech(Campaign->GetPlayerEmpireId(), Core->RequiredTechId)) { Draft.CoreId = Id; DraftChanged = true; }
        }
    }
    else if (Action == TEXT("Module"))
    {
        auto Modules = Draft.ModuleIds;
        Modules.push_back(Id);
        if (Campaign->GetCampaign()->CanDesign(Campaign->GetPlayerEmpireId(), Draft.Name, Draft.HullId, Draft.CoreId, Modules, Draft.Id)) { Draft.ModuleIds = Modules; DraftChanged = true; }
    }
    else if (Action == TEXT("RemoveModule"))
    {
        if (Id >= 0 && Id < static_cast<int32>(Draft.ModuleIds.size())) { Draft.ModuleIds.erase(Draft.ModuleIds.begin() + Id); DraftChanged = true; }
    }
    if (DraftChanged)
    {
        Draft.OwnerEmpireId = Campaign->GetPlayerEmpireId();
        DesignNameInput = nullptr;
        OnDraftDesignChanged.Broadcast();
        RefreshPage(); return;
    }
    if (Action == TEXT("SaveDesign"))
    {
        auto Cmd = Command(EPaxCampaignCommandKind::Design);
        Cmd.DesignId = Draft.Id; Cmd.Name = Draft.Name; Cmd.HullId = Draft.HullId; Cmd.CoreId = Draft.CoreId; Cmd.ModuleIds = Draft.ModuleIds;
        const bool Ok = Campaign->SubmitCommand(Cmd);
        if (auto* Audio = UPaxGameAudioSubsystem::Get(this)) { Audio->NotifyOrderResult(Ok); }
        NotifyResult(Ok, Campaign->IsCommandPending() ? TEXT("Entwurf an den Host gesendet · warte auf Bestätigung.") : TEXT("Entwurfsrevision gespeichert."));
        if (Ok && !Campaign->IsNetworkClient())
        {
            const auto& Designs = Campaign->GetCampaign()->GetState().Designs;
            for (auto It = Designs.rbegin(); It != Designs.rend(); ++It)
            {
                if (It->OwnerEmpireId == Campaign->GetPlayerEmpireId() && It->Name == Draft.Name && It->HullId == Draft.HullId && It->CoreId == Draft.CoreId && It->ModuleIds == Draft.ModuleIds)
                {
                    Draft = *It; SelectedDesignId = It->Id; SelectedDesignRevision = It->Revision; break;
                }
            }
        }
        DesignNameInput = nullptr; OnDraftDesignChanged.Broadcast(); Refresh(); return;
    }
    if (Action == TEXT("CancelJob")) { auto Cmd = Command(EPaxCampaignCommandKind::CancelJob); Cmd.PlanetId = 0; Cmd.DefinitionId = Id; Submit(Cmd); return; }
    if (Action == TEXT("ColonyAutoBuild"))
    {
        const auto* Domain = Campaign ? Campaign->GetCampaign() : nullptr;
        const int32 PlanetId = Id > 0 ? Id : SelectedPlanetId;
        const auto* Planet = Domain ? Domain->FindPlanet(PlanetId) : nullptr;
        auto Cmd = Command(EPaxCampaignCommandKind::ColonyAutoBuild);
        Cmd.PlanetId = PlanetId; Cmd.DefinitionId = (Planet && Planet->bAutoBuild) ? 0 : 1;
        Submit(Cmd); return;
    }
    if (Action == TEXT("ColonyAutoBuildFocus"))
    {
        const auto* Domain = Campaign ? Campaign->GetCampaign() : nullptr;
        const int32 PlanetId = Id > 0 ? Id : SelectedPlanetId;
        const auto* Planet = Domain ? Domain->FindPlanet(PlanetId) : nullptr;
        if (Planet && Planet->AutoBuildFocus == Aux) { return; }
        auto Cmd = Command(EPaxCampaignCommandKind::ColonyAutoBuildFocus);
        Cmd.PlanetId = PlanetId; Cmd.DefinitionId = Aux;
        Submit(Cmd); return;
    }
    if (Action == TEXT("Build")) { auto Cmd = Command(EPaxCampaignCommandKind::Building); Cmd.DefinitionId = Id; Submit(Cmd); }
    else if (Action == TEXT("Research")) { auto Cmd = Command(EPaxCampaignCommandKind::Research); Cmd.DefinitionId = Id; Submit(Cmd); }
    else if (Action == TEXT("BuildShip")) { Submit(Command(EPaxCampaignCommandKind::Ship)); }
    else if (Action == TEXT("Refit")) { auto Cmd = Command(EPaxCampaignCommandKind::Refit); Cmd.ShipId = Id; Submit(Cmd); }
    else if (Action == TEXT("Move")) { auto Cmd = Command(EPaxCampaignCommandKind::Move); Cmd.DestinationSystemId = Id; Submit(Cmd); }
    else if (Action == TEXT("Colonize")) { auto Cmd = Command(EPaxCampaignCommandKind::Colonize); Cmd.ShipId = Id; Submit(Cmd); }
    else if (Action == TEXT("ColonizePlanet")) { auto Cmd = Command(EPaxCampaignCommandKind::Colonize); Cmd.PlanetId = Id; Submit(Cmd); }
    else if (Action == TEXT("Tactic"))
    {
        auto Cmd = MakeBattleSelectionCommand(EPaxCampaignCommandKind::Tactic); Cmd.Tactic = static_cast<EPaxCampaignTactic>(Id);
        if (Submit(Cmd))
        {
            if (auto* Audio=UPaxGameAudioSubsystem::Get(this))
            {
                const FPaxCampaign* Domain = Campaign ? Campaign->GetCampaign() : nullptr;
                const FPaxCampaignShip* Ship = Domain ? Domain->FindShip(SelectedShipId) : nullptr;
                const FPaxCampaignShip* Target = Ship ? BattleTacticTarget(*Domain, *Ship) : nullptr;
                if (Target) { Audio->NotifyTacticClash(Cmd.Tactic, Target->Tactic); }
                else { Audio->NotifyTactic(Cmd.Tactic); }
            }
        }
    }
    else if (Action == TEXT("Target")) { auto Cmd = MakeBattleSelectionCommand(EPaxCampaignCommandKind::Target); Cmd.TargetShipId = Id; Submit(Cmd); }
    else if (Action == TEXT("EscortShip") && CurrentScreen == EPaxAppScreen::Battle)
    {
        const auto Cmd = MakeEscortCommand(Id);
        if (Cmd.ShipId > 0 && Cmd.ShipId == Aux) { Submit(Cmd); }
    }
    else if (Action == TEXT("Retreat")) { Submit(MakeBattleSelectionCommand(EPaxCampaignCommandKind::Retreat)); }
}


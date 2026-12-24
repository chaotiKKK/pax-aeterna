#include "PaxHullPanel.h"
#include "PaxAppShellWidget.h"
#include "PaxCampaignSubsystem.h"
#include "PaxHoloSystemWidget.h"
#include "PaxShellActionButton.h"
#include "PaxUiTheme.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/Overlay.h"
#include "Components/OverlaySlot.h"
#include "Components/ScrollBox.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Engine/Engine.h"
#include "PaxGameUserSettings.h"

namespace
{
FString Duration(int64 Ticks)
{
    if (Ticks < 0) {return FPaxLocalization::Translate(TEXT("Labor erforderlich"));}
    const int64 Seconds=FMath::CeilToInt64(Ticks*FPaxCampaign::TickSeconds);
    return FPaxLocalization::Format(TEXT("%lld:%02lld Spielzeit"),Seconds/60,Seconds%60);
}

FString WorldName(const FPaxCampaign& Domain,const FPaxCampaignPlanet& Planet)
{
    const auto* System=Domain.FindSystem(Planet.SystemId);
    return FString::Printf(TEXT("%s %d"),System?UTF8_TO_TCHAR(System->Name.c_str()):TEXT("Planet"),Planet.OrbitIndex+1);
}

bool IsColonyHull(const FPaxCampaign& Domain,const FPaxCampaignShip& Ship)
{
    const auto* Design=Domain.FindDesign(Ship.DesignId,Ship.DesignRevision);
    if (!Design) {return false;}
    if (Design->HullId==1) {return true;}
    const auto* Hull=FPaxCampaignCatalog::Hull(Design->HullId);
    if (!Hull) {return false;}
    return Hull->Key=="sh_kolonie"||Hull->Key=="sh_org_samenkapsel"||Hull->Key=="sh_kri_garten";
}

FString ColonyBlockReason(const FPaxCampaign& Domain,int32 Player)
{
    const FPaxCampaignShip* Ark=nullptr;
    bool bAnyArk=false;
    for (const auto& Ship:Domain.GetState().Ships)
    {
        if (Ship.OwnerEmpireId!=Player||Ship.Hull<=0||!IsColonyHull(Domain,Ship)) {continue;}
        bAnyArk=true;
        if (Ship.TransitTicks||Ship.BattleId) {continue;}
        Ark=&Ship;
        break;
    }
    if (!bAnyArk) {return FPaxLocalization::Translate(TEXT("Keine einsatzbereite Arche vorhanden."));}
    if (!Ark) {return FPaxLocalization::Translate(TEXT("Die Arche ist noch nicht einsatzbereit."));}
    bool bFreeWorld=false;
    FString Failure;
    for (const auto& Planet:Domain.GetState().Planets)
    {
        if (Planet.OwnerEmpireId!=-1||Planet.bDestroyed||Planet.SystemId!=Ark->SystemId) {continue;}
        bFreeWorld=true;
        const FPaxCampaignResult Result=Domain.CanColonize(Player,Planet.Id,Ark->Id);
        if (Result.Ok()) {continue;}
        if (Failure.IsEmpty()) {Failure=UTF8_TO_TCHAR(Result.Message.c_str());}
    }
    if (!bFreeWorld) {return FPaxLocalization::Translate(TEXT("Keine freie Welt im System der Arche."));}
    if (Failure.Contains(TEXT("direkt benachbarten System")))
    {return FPaxLocalization::Translate(TEXT("Neue Kolonien brauchen ein eigenes oder direkt benachbartes System."));}
    if (Failure.Contains(TEXT("Verwaltungskapazitaet")))
    {return FPaxLocalization::Translate(TEXT("Verwaltungskapazität reicht für keine weitere Kolonie."));}
    if (Failure.Contains(TEXT("Kolonietechnik")))
    {return FPaxLocalization::Translate(TEXT("Kolonietechnik reicht für diese Welt nicht."));}
    if (Failure.Contains(TEXT("aufgeklaert")))
    {return FPaxLocalization::Translate(TEXT("Das System der Arche muss zuerst aufgeklärt werden."));}
    if (Failure.Contains(TEXT("Werft umgebaut")))
    {return FPaxLocalization::Translate(TEXT("Die Arche wird gerade umgebaut."));}
    if (Failure.Contains(TEXT("einsatzbereite Arche")))
    {return FPaxLocalization::Translate(TEXT("Die Arche ist noch nicht einsatzbereit."));}
    return FPaxLocalization::Translate(TEXT("Keine passende Welt für die Arche verfügbar."));
}

FString MissingResources(const FPaxCampaignStock& Cost,const FPaxCampaignStock& Stock)
{
    TArray<FString> Parts;
    const auto Add=[&Parts](const TCHAR* Label,int64 Need,int64 Have)
    {
        if (Need<=Have) {return;}
        const FString Amount=FPaxLocalization::Format(TEXT("%lld %s"),Need-Have,*FPaxLocalization::Translate(Label));
        Parts.Add(Amount);
    };
    Add(TEXT("Energie"),Cost.Energy,Stock.Energy);
    Add(TEXT("Legierungen"),Cost.Alloys,Stock.Alloys);
    Add(TEXT("Einfluss"),Cost.Influence,Stock.Influence);
    Add(TEXT("Forschung"),Cost.Research,Stock.Research);
    if (Parts.IsEmpty()) {return FPaxLocalization::Translate(TEXT("Rohstoffe für die Werft fehlen."));}
    return FPaxLocalization::Format(TEXT("Es fehlen %s."),*FString::Join(Parts,TEXT(", ")));
}
}

void UPaxAppShellWidget::BuildOpeningGoals(UOverlay* View)
{
    const auto* Domain = Campaign ? Campaign->GetCampaign() : nullptr;
    if (!Domain || Domain->GetState().Setup.ResearchPacingVersion != 1) { return; }
    const int32 Player = Campaign->GetPlayerEmpireId();
    const auto* Empire = Domain->FindEmpire(Player);
    if (!Empire) { return; }

    const auto SetText = [](UTextBlock* Label, const FString& Value)
    {
        const FText Next = FText::FromString(Value);
        if (!Label->GetText().EqualTo(Next)) { Label->SetText(Next); }
    };
    const auto SetVisibility = [](UWidget* Widget, bool bVisible)
    {
        const ESlateVisibility Next = bVisible ? ESlateVisibility::Visible : ESlateVisibility::Collapsed;
        if (Widget->GetVisibility() != Next) { Widget->SetVisibility(Next); }
    };
    if (!OpeningGoalsFrame)
    {
        auto* Frame = WidgetTree->ConstructWidget<UPaxHullPanel>();
        FPaxUiTheme::ApplyPanel(Frame);
        Frame->SetPadding(FMargin(8));
        auto* Content = WidgetTree->ConstructWidget<UVerticalBox>();
        Frame->SetContent(Content);
        OpeningGoalsFrame = WidgetTree->ConstructWidget<USizeBox>();
        OpeningGoalsFrame->SetContent(Frame);
        auto* Dock = View->AddChildToOverlay(OpeningGoalsFrame);
        Dock->SetHorizontalAlignment(HAlign_Left);
        Dock->SetVerticalAlignment(VAlign_Top);
        Dock->SetPadding(FMargin(8, 8, 0, 0));

        OpeningGoalsToggle = Button(Content, TEXT("Startziele"), TEXT("OpeningToggle"));
        if (Domain->GetState().Setup.SalvageVersion == 1) { BuildSalvageSignal(Content); }
        if (Domain->GetState().Setup.DiscoveryVersion == 1) { BuildDiscoverySignal(Content); }
        OpeningGoalsDetails = WidgetTree->ConstructWidget<UVerticalBox>();
        auto* DetailsScroll = WidgetTree->ConstructWidget<UScrollBox>();
        DetailsScroll->SetConsumeMouseWheel(EConsumeMouseWheel::WhenScrollingPossible);
        DetailsScroll->SetAllowOverscroll(false);
        DetailsScroll->SetAnimateWheelScrolling(FPaxUiTheme::MotionEnabled());
        DetailsScroll->SetScrollBarVisibility(ESlateVisibility::Visible);
        DetailsScroll->AddChild(OpeningGoalsDetails);
        OpeningGoalsDetailsSize = WidgetTree->ConstructWidget<USizeBox>();
        OpeningGoalsDetailsSize->SetContent(DetailsScroll);
        Content->AddChildToVerticalBox(OpeningGoalsDetailsSize);
        OpeningGoalButtons.Reset();
        OpeningGoalStatus.Reset();
        const TCHAR* Titles[] = {TEXT("Eine zweite Welt besiedeln"), TEXT("Technologie erforschen"), TEXT("Ein eigenes Schiff bauen")};
        for (const TCHAR* Title : Titles)
        {
            auto* Goal=Button(OpeningGoalsDetails, Title, NAME_None);
            Goal->GetContent()->SetClipping(EWidgetClipping::ClipToBounds);
            OpeningGoalButtons.Add(Goal);
            OpeningGoalStatus.Add(Text(OpeningGoalsDetails, FString(), 11, true));
        }
    }

    const float GoalScale = GEngine && UPaxGameUserSettings::GetPaxSettings() ? UPaxGameUserSettings::GetPaxSettings()->GetTextScale() : 1.f;
    const float Width = (bCompactViewport ? 248.f : 296.f) * GoalScale;
    if (!FMath::IsNearlyEqual(OpeningGoalsFrame->GetWidthOverride(), Width)) { OpeningGoalsFrame->SetWidthOverride(Width); }
    if (OpeningGoalsDetailsSize)
    {
        // Keep the expanded objectives above the command dock even on short
        // viewports and at large text sizes; long lists scroll inside the card.
        const float ScreenH = LastLayoutSize.Y > 200.f ? static_cast<float>(LastLayoutSize.Y) : 635.f;
        const float BottomReserve = 365.f + 150.f * (GoalScale - 1.f);
        const float MaxPanelHeight = FMath::Max(140.f, ScreenH - BottomReserve);
        const float DetailsMax = FMath::Max(64.f, MaxPanelHeight - (75.f + 25.f * GoalScale));
        if (!FMath::IsNearlyEqual(OpeningGoalsDetailsSize->GetMaxDesiredHeight(), DetailsMax, .5f))
        { OpeningGoalsDetailsSize->SetMaxDesiredHeight(DetailsMax); }
    }
    SetVisibility(OpeningGoalsFrame, !HoloSystemWidget || !HoloSystemWidget->IsActiveSystem());
    const uint8 Done = Empire->OpeningMilestones;
    const int32 Completed = (Done&OpeningColony ? 1 : 0) + (Done&OpeningResearch ? 1 : 0) + (Done&OpeningShip ? 1 : 0);
    const bool bComplete = Completed >= 3;
    if (bComplete != bOpeningGoalsChainFinished)
    {
        if (bComplete) { bOpeningGoalsCollapsed = true; }
        bOpeningGoalsChainFinished = bComplete;
    }
    SetVisibility(OpeningGoalsDetails, !bOpeningGoalsCollapsed);
    // The optional frontier colony already gives the player a second world.
    // Keep the opening task meaningful instead of claiming it is still the first.
    if (OpeningGoalButtons.Num() > 0)
    {
        if (auto* Caption = Cast<UTextBlock>(OpeningGoalButtons[0]->GetContent()))
        {
            SetText(Caption, FPaxLocalization::Translate(Domain->GetState().Setup.FrontierSectorVersion == 1
                ? TEXT("Eine weitere Welt besiedeln") : TEXT("Eine zweite Welt besiedeln")));
        }
    }
    if (auto* Caption = Cast<UTextBlock>(OpeningGoalsToggle->GetContent()))
    {
        SetText(Caption, bComplete
            ? FPaxLocalization::Format(TEXT("Startphase · 3/3 ✓   %s"), bOpeningGoalsCollapsed ? TEXT("+") : TEXT("−"))
            : FPaxLocalization::Format(TEXT("Startziele · %d/3   %s"), Completed, bOpeningGoalsCollapsed ? TEXT("+") : TEXT("−")));
    }
    const FString ToggleHint=FPaxLocalization::Translate(bOpeningGoalsCollapsed ? TEXT("Startziele ausklappen") : TEXT("Startziele einklappen"));
    const FText ToggleTip = FText::FromString(bComplete
        ? FPaxLocalization::Translate(TEXT("Startphase abgeschlossen"))+TEXT(" · ")+ToggleHint : ToggleHint);
    if (!OpeningGoalsToggle->GetToolTipText().EqualTo(ToggleTip)) { FPaxUiTheme::SetToolTipText(OpeningGoalsToggle, ToggleTip); }
    if (OpeningGoalsToggle->IsSelectionMarked() == bOpeningGoalsCollapsed)
    { FPaxUiTheme::ApplyButton(OpeningGoalsToggle, EPaxUiTone::Navigation, !bOpeningGoalsCollapsed); }
    if (bOpeningGoalsCollapsed) { return; }

    struct FOpeningGoalPlan
    {
        uint8 Flag = 0;
        FString Summary;
        FName Action;
        int32 Id = 0;
        FString Reason;
    };
    FOpeningGoalPlan Plans[3];
    Plans[0].Flag = OpeningColony;
    Plans[0].Action = TEXT("OpeningColony");
    Plans[1].Flag = OpeningResearch;
    Plans[1].Action = TEXT("OpeningResearch");
    Plans[2].Flag = OpeningShip;

    const FPaxCampaignPlanet* Colony=nullptr;
    if (!(Done&OpeningColony))
    {
        for (const auto& Planet:Domain->GetState().Planets)
        {
            if (Planet.OwnerEmpireId!=-1 || Planet.bDestroyed) {continue;}
            for (const auto& Ship:Domain->GetState().Ships)
            {
                if (Ship.OwnerEmpireId==Player && Ship.SystemId==Planet.SystemId && Domain->CanColonize(Player,Planet.Id,Ship.Id))
                {Colony=&Planet;break;}
            }
            if (Colony) {break;}
        }
    }
    Plans[0].Summary = Colony
        ? WorldName(*Domain,*Colony)+FPaxLocalization::Translate(TEXT(" · eigene Arche einsetzen"))
        : FPaxLocalization::Translate(TEXT("Eine einsatzbereite Arche und eine geeignete Welt finden."));
    Plans[0].Id = Colony ? Colony->Id : 0;
    if (!(Done&OpeningColony) && !Colony) { Plans[0].Reason = ColonyBlockReason(*Domain,Player); }

    const FPaxCampaignTechDefinition* Project=FPaxCampaignCatalog::Tech(Empire->ResearchTechId);
    if (!(Done&OpeningResearch) && !Project)
    {
        for (const auto& Tech:FPaxCampaignCatalog::Technologies())
        {
            if (!Domain->CanResearch(Player,Tech.Id)) {continue;}
            if (!Project || Domain->GetResearchCostFP(Player,Tech.Id)<Domain->GetResearchCostFP(Player,Project->Id)) {Project=&Tech;}
        }
    }
    Plans[1].Summary = Project
        ? (Empire->ResearchTechId==0 && Domain->GetState().Setup.bExpandedCatalog
            ? FPaxLocalization::Translate(TEXT("Wirtschaft, Flotte oder Kolonie vergleichen."))
            : FPaxLocalization::Format(TEXT("%s · %d FP · %s"),UTF8_TO_TCHAR(Project->Name.c_str()),
                Domain->GetResearchCostFP(Player,Project->Id),*Duration(Domain->EstimateResearchTicks(Player,Project->Id))))
        : FPaxLocalization::Translate(TEXT("Ein verfügbares Projekt im Forschungsbaum wählen."));
    Plans[1].Id = Project ? Project->Id : 0;
    if (!(Done&OpeningResearch) && !Project)
    {
        bool bAnyOpenTech=false;
        for (const auto& Tech:FPaxResearchCatalog::Technologies())
        {
            if (!Domain->HasTech(Player,Tech.Id)) {bAnyOpenTech=true;break;}
        }
        Plans[1].Reason = bAnyOpenTech
            ? FPaxLocalization::Translate(TEXT("Kein Projekt mit erfüllten Voraussetzungen."))
            : FPaxLocalization::Translate(TEXT("Alle verfügbaren Projekte sind erforscht."));
    }

    const FPaxCampaignPlanet* Yard=nullptr;
    const FPaxCampaignPlanet* BuildSite=nullptr;
    const FPaxCampaignJob* ActiveJob=nullptr;
    const FPaxCampaignPlanet* JobPlanet=nullptr;
    const auto* YardDefinition=FPaxResearchCatalog::BuildingByKey("pb_werft_1");
    if (!(Done&OpeningShip))
    {
        for (const auto& Job : Domain->GetState().Jobs)
        {
            const bool bShip = Job.Kind == EPaxCampaignJobKind::Ship;
            const bool bYard = YardDefinition && Job.Kind == EPaxCampaignJobKind::Building
                && Job.DefinitionId == YardDefinition->Id;
            if (Job.OwnerEmpireId != Player || (!bShip && (!bYard || ActiveJob))) { continue; }
            const auto* Planet = Domain->FindPlanet(Job.PlanetId);
            if (!Planet || Planet->bDestroyed || Planet->OwnerEmpireId != Player) { continue; }
            ActiveJob = &Job;
            JobPlanet = Planet;
            if (bShip) { break; }
        }
        if (!ActiveJob)
        {
            for (const auto& Planet:Domain->GetState().Planets)
            {
                if (Planet.OwnerEmpireId!=Player || Planet.bDestroyed) {continue;}
                if (Domain->HasShipyard(Player,Planet.Id)) {Yard=&Planet;break;}
                if (!BuildSite && YardDefinition && Domain->CanBuilding(Player,Planet.Id,YardDefinition->Id)) {BuildSite=&Planet;}
            }
        }
    }
    if (ActiveJob)
    {
        const bool bShip = ActiveJob->Kind == EPaxCampaignJobKind::Ship;
        Plans[2].Summary = FPaxLocalization::Format(TEXT("%s auf %s · %s"),
            bShip ? *FPaxLocalization::Translate(TEXT("Schiff im Bau")) : *FPaxLocalization::Translate(TEXT("Planetare Werft im Bau")),
            *WorldName(*Domain, *JobPlanet), *Duration(ActiveJob->RemainingTicks));
        Plans[2].Action = bShip ? TEXT("OpeningYard") : TEXT("OpeningBuildYard");
        Plans[2].Id = JobPlanet->Id;
    }
    else if (Yard)
    {
        Plans[2].Summary = WorldName(*Domain,*Yard)+FPaxLocalization::Translate(TEXT(" · Entwurf auswählen und bauen"));
        Plans[2].Action = TEXT("OpeningYard");
        Plans[2].Id = Yard->Id;
    }
    else if (BuildSite && YardDefinition)
    {
        const auto Cost=Domain->GetBuildingCost(Player,BuildSite->Id,YardDefinition->Id);
        Plans[2].Summary = FPaxLocalization::Format(TEXT("Planetare Werft auf %s · %d E · %d Legierungen"),*WorldName(*Domain,*BuildSite),Cost.Energy,Cost.Alloys);
        Plans[2].Action = TEXT("OpeningBuildYard");
        Plans[2].Id = BuildSite->Id;
    }
    else
    {
        Plans[2].Summary = FPaxLocalization::Translate(TEXT("Eine planetare Werft erforschen und errichten."));
        Plans[2].Action = TEXT("OpeningBuildYard");
        Plans[2].Id = 0;
        if (!(Done&OpeningShip))
        {
            const auto DescribeBuildingFailure = [&](int32 PlanetId, const FPaxCampaignResult& Result) -> FString
            {
                const FString Raw = UTF8_TO_TCHAR(Result.Message.c_str());
                if (Raw.Contains(TEXT("Gebaeudetechnologie fehlt")))
                { return TechRequirement(YardDefinition ? YardDefinition->RequiredTechId : 0); }
                if (Result.Error == EPaxCampaignError::InsufficientResources || Raw.Contains(TEXT("Rohstoffe")))
                {
                    return YardDefinition
                        ? MissingResources(Domain->GetBuildingCost(Player,PlanetId,YardDefinition->Id),Empire->Stock)
                        : FPaxLocalization::Translate(TEXT("Rohstoffe für die Werft fehlen."));
                }
                if (Raw.Contains(TEXT("bearbeitet bereits einen Auftrag")))
                { return FPaxLocalization::Translate(TEXT("Der Planet bearbeitet bereits einen anderen Auftrag.")); }
                if (Raw.Contains(TEXT("Auftragslimit")))
                { return FPaxLocalization::Translate(TEXT("Auftragslimit erreicht.")); }
                if (Raw.Contains(TEXT("Bauweise")))
                { return FPaxLocalization::Translate(TEXT("Die Werft gehört zu einer anderen Bauweise.")); }
                return FPaxLocalization::Translate(TEXT("Werft kann derzeit nicht gebaut werden."));
            };
            bool bOwnPlanet=false;
            for (const auto& Planet:Domain->GetState().Planets)
            {
                if (Planet.OwnerEmpireId!=Player || Planet.bDestroyed) {continue;}
                bOwnPlanet=true;
                const FPaxCampaignResult Result=Domain->CanBuilding(Player,Planet.Id,YardDefinition?YardDefinition->Id:0);
                if (Result.Ok()) {continue;}
                Plans[2].Reason = DescribeBuildingFailure(Planet.Id,Result);
                break;
            }
            if (!bOwnPlanet) {Plans[2].Reason = FPaxLocalization::Translate(TEXT("Keine eigene Kolonie vorhanden."));}
            else if (Plans[2].Reason.IsEmpty())
            {Plans[2].Reason = FPaxLocalization::Translate(TEXT("Werft kann derzeit nicht gebaut werden."));}
        }
    }

    int32 ActiveIndex = INDEX_NONE;
    for (int32 Index=0; Index<3; ++Index)
    {
        if (!(Done&Plans[Index].Flag) && Plans[Index].Id > 0) {ActiveIndex=Index;break;}
    }
    if (ActiveIndex == INDEX_NONE)
    {
        for (int32 Index=0; Index<3; ++Index)
        {
            if (!(Done&Plans[Index].Flag)) {ActiveIndex=Index;break;}
        }
    }

    for (int32 Index=0; Index<3; ++Index)
    {
        const FOpeningGoalPlan& Plan=Plans[Index];
        const bool bFinished = (Done & Plan.Flag) != 0;
        auto* Control = OpeningGoalButtons[Index].Get();
        Control->Action = Plan.Action;
        Control->Id = Plan.Id;
        const bool bActionAvailable = !bFinished && Plan.Id > 0;
        const bool bActive = !bFinished && Index == ActiveIndex;
        FString Detail;
        if (bFinished) { Detail = FPaxLocalization::Translate(TEXT("Erreicht")); }
        else if (bActionAvailable)
        { Detail = FPaxLocalization::Format(bActive ? TEXT("Jetzt · %s") : TEXT("Danach · %s"), *Plan.Summary); }
        else if (bActive)
        { Detail = FPaxLocalization::Format(TEXT("Jetzt · Gesperrt · %s"), *Plan.Reason); }
        else
        { Detail = FPaxLocalization::Format(TEXT("Gesperrt · %s"), *Plan.Reason); }

        auto* Readout = OpeningGoalStatus[Index].Get();
        ApplyActionHint(Control, bActionAvailable, Detail, Readout);
        if (Control->IsSelectionMarked() != bActive)
        { FPaxUiTheme::ApplyButton(Control, bActive ? EPaxUiTone::Action : EPaxUiTone::Navigation, bActive); }
        const FLinearColor Accent = bFinished ? FPaxUiTheme::Ready()
            : (bActive || !bActionAvailable) ? FPaxUiTheme::Amber() : FPaxUiTheme::Secondary();
        if (!(Readout->GetColorAndOpacity() == FSlateColor(Accent))) { Readout->SetColorAndOpacity(FSlateColor(Accent)); }
    }
}

bool UPaxAppShellWidget::HandleOpeningAction(FName Action,int32 Id)
{
    if (Action==TEXT("OpeningToggle")) {bOpeningGoalsCollapsed=!bOpeningGoalsCollapsed;RefreshPage();return true;}
    if (Action==TEXT("OpeningColony")) {ShowPlanet(Id);return true;}
    if (Action==TEXT("OpeningResearch")) {ShowScreen(EPaxAppScreen::Research);SelectResearch(Id);return true;}
    if (Action!=TEXT("OpeningYard") && Action!=TEXT("OpeningBuildYard")) {return false;}
    const auto* Domain=Campaign?Campaign->GetCampaign():nullptr;
    const auto* Planet=Domain?Domain->FindPlanet(Id):nullptr;
    if (!Planet || Planet->bDestroyed || Planet->OwnerEmpireId!=Campaign->GetPlayerEmpireId()) {return true;}
    SelectedPlanetId=Planet->Id;
    SelectedSystemId=Planet->SystemId;
    if (Action==TEXT("OpeningYard"))
    {
        bShipyardBuildView=true;
        ShowScreen(EPaxAppScreen::Shipyard);
    }
    else if (const auto* Yard=FPaxResearchCatalog::BuildingByKey("pb_werft_1"))
    {
        YardJobToReveal.Reset();
        for (const auto& Job : Domain->GetState().Jobs)
        {
            if (Job.OwnerEmpireId == Planet->OwnerEmpireId && Job.PlanetId == Planet->Id
                && Job.Kind == EPaxCampaignJobKind::Building && Job.DefinitionId == Yard->Id)
            {
                YardJobToReveal = FPlanetJobTarget{Planet->Id, Job.Id};
                break;
            }
        }
        if (!NavigateUnlock(EUnlockKind::Building, Yard->Id)) { YardJobToReveal.Reset(); }
    }
    return true;
}

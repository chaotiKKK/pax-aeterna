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
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"

namespace
{
FString Duration(int64 Ticks)
{
    if (Ticks < 0) {return TEXT("Labor erforderlich");}
    const int64 Seconds=FMath::CeilToInt64(Ticks*FPaxCampaign::TickSeconds);
    return FString::Printf(TEXT("%lld:%02lld Spielzeit"),Seconds/60,Seconds%60);
}

FString WorldName(const FPaxCampaign& Domain,const FPaxCampaignPlanet& Planet)
{
    const auto* System=Domain.FindSystem(Planet.SystemId);
    return FString::Printf(TEXT("%s %d"),System?UTF8_TO_TCHAR(System->Name.c_str()):TEXT("Planet"),Planet.OrbitIndex+1);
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
        OpeningGoalsDetails = WidgetTree->ConstructWidget<UVerticalBox>();
        Content->AddChildToVerticalBox(OpeningGoalsDetails);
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

    const float Width = bCompactViewport ? 248.f : 296.f;
    if (!FMath::IsNearlyEqual(OpeningGoalsFrame->GetWidthOverride(), Width)) { OpeningGoalsFrame->SetWidthOverride(Width); }
    SetVisibility(OpeningGoalsFrame, !HoloSystemWidget || !HoloSystemWidget->IsActiveSystem());
    SetVisibility(OpeningGoalsDetails, !bOpeningGoalsCollapsed);
    const uint8 Done = Empire->OpeningMilestones;
    // The optional frontier colony already gives the player a second world.
    // Keep the opening task meaningful instead of claiming it is still the first.
    if (OpeningGoalButtons.Num() > 0)
    {
        if (auto* Caption = Cast<UTextBlock>(OpeningGoalButtons[0]->GetContent()))
        {
            SetText(Caption, Domain->GetState().Setup.FrontierSectorVersion == 1
                ? TEXT("Eine weitere Welt besiedeln") : TEXT("Eine zweite Welt besiedeln"));
        }
    }
    const int32 Completed = (Done&OpeningColony ? 1 : 0) + (Done&OpeningResearch ? 1 : 0) + (Done&OpeningShip ? 1 : 0);
    if (auto* Caption = Cast<UTextBlock>(OpeningGoalsToggle->GetContent()))
    {
        SetText(Caption, FString::Printf(TEXT("Startziele · %d/3   %s"), Completed, bOpeningGoalsCollapsed ? TEXT("+") : TEXT("−")));
    }
    const FText ToggleTip = FText::FromString(bOpeningGoalsCollapsed ? TEXT("Startziele ausklappen") : TEXT("Startziele einklappen"));
    if (!OpeningGoalsToggle->GetToolTipText().EqualTo(ToggleTip)) { FPaxUiTheme::SetToolTipText(OpeningGoalsToggle, ToggleTip); }
    if (OpeningGoalsToggle->IsSelectionMarked() == bOpeningGoalsCollapsed)
    { FPaxUiTheme::ApplyButton(OpeningGoalsToggle, EPaxUiTone::Navigation, !bOpeningGoalsCollapsed); }
    if (bOpeningGoalsCollapsed) { return; }

    const auto AddGoal = [&](int32 Index, uint8 Flag, const FString& Summary, FName Action, int32 Id)
    {
        const bool bFinished = (Done & Flag) != 0;
        auto* Control = OpeningGoalButtons[Index].Get();
        Control->Action = Action;
        Control->Id = Id;
        const bool bActionAvailable = !bFinished && Id > 0;
        if (Control->GetIsEnabled() != bActionAvailable) { Control->SetIsEnabled(bActionAvailable); }
        const FString Detail = bFinished ? FString(TEXT("Erreicht")) : Summary;
        const FText Hint = FText::FromString(Detail);
        if (!Control->GetToolTipText().EqualTo(Hint)) { FPaxUiTheme::SetToolTipText(Control, Hint); }
        auto* Readout = OpeningGoalStatus[Index].Get();
        SetText(Readout, Detail);
        const FSlateColor Accent(bFinished ? FPaxUiTheme::Ready() : FPaxUiTheme::Secondary());
        if (!(Readout->GetColorAndOpacity() == Accent)) { Readout->SetColorAndOpacity(Accent); }
    };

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
    AddGoal(0,OpeningColony,
        Colony?WorldName(*Domain,*Colony)+TEXT(" · eigene Arche einsetzen"):TEXT("Eine einsatzbereite Arche und eine geeignete Welt finden."),
        TEXT("OpeningColony"),Colony?Colony->Id:0);

    const FPaxCampaignTechDefinition* Project=FPaxCampaignCatalog::Tech(Empire->ResearchTechId);
    if (!(Done&OpeningResearch) && !Project)
    {
        for (const auto& Tech:FPaxCampaignCatalog::Technologies())
        {
            if (!Domain->CanResearch(Player,Tech.Id)) {continue;}
            if (!Project || Domain->GetResearchCostFP(Player,Tech.Id)<Domain->GetResearchCostFP(Player,Project->Id)) {Project=&Tech;}
        }
    }
    const FString ProjectText=Project?FString::Printf(TEXT("%s · %d FP · %s"),UTF8_TO_TCHAR(Project->Name.c_str()),
        Domain->GetResearchCostFP(Player,Project->Id),*Duration(Domain->EstimateResearchTicks(Player,Project->Id)))
        :TEXT("Ein verfügbares Projekt im Forschungsbaum wählen.");
    AddGoal(1,OpeningResearch,ProjectText,TEXT("OpeningResearch"),Project?Project->Id:0);

    const FPaxCampaignPlanet* Yard=nullptr;
    const FPaxCampaignPlanet* BuildSite=nullptr;
    const auto* YardDefinition=FPaxResearchCatalog::BuildingByKey("pb_werft_1");
    if (!(Done&OpeningShip))
    {
        const FPaxCampaignJob* ActiveJob=nullptr;
        const FPaxCampaignPlanet* JobPlanet=nullptr;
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
        if (ActiveJob)
        {
            const bool bShip = ActiveJob->Kind == EPaxCampaignJobKind::Ship;
            AddGoal(2, OpeningShip, FString::Printf(TEXT("%s auf %s · %s"),
                bShip ? TEXT("Schiff im Bau") : TEXT("Planetare Werft im Bau"),
                *WorldName(*Domain, *JobPlanet), *Duration(ActiveJob->RemainingTicks)),
                bShip ? TEXT("OpeningYard") : TEXT("OpeningBuildYard"), JobPlanet->Id);
            return;
        }
        for (const auto& Planet:Domain->GetState().Planets)
        {
            if (Planet.OwnerEmpireId!=Player || Planet.bDestroyed) {continue;}
            if (Domain->HasShipyard(Player,Planet.Id)) {Yard=&Planet;break;}
            if (!BuildSite && Domain->CanBuilding(Player,Planet.Id,YardDefinition?YardDefinition->Id:0)) {BuildSite=&Planet;}
        }
    }
    FString YardText=TEXT("Eine planetare Werft erforschen und errichten.");
    if (Yard) {YardText=WorldName(*Domain,*Yard)+TEXT(" · Entwurf auswählen und bauen");}
    else if (BuildSite)
    {
        const auto Cost=Domain->GetBuildingCost(Player,BuildSite->Id,YardDefinition->Id);
        YardText=FString::Printf(TEXT("Planetare Werft auf %s · %d E · %d Legierungen"),*WorldName(*Domain,*BuildSite),Cost.Energy,Cost.Alloys);
    }
    AddGoal(2,OpeningShip,YardText,Yard?TEXT("OpeningYard"):TEXT("OpeningBuildYard"),Yard?Yard->Id:BuildSite?BuildSite->Id:0);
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

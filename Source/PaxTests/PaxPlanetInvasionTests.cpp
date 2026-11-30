#include "Misc/AutomationTest.h"
#include "UObject/Package.h"
#include "Blueprint/WidgetTree.h"
#include "Components/TextBlock.h"
#include "Engine/GameInstance.h"
#include "FPaxCampaignAbilities.h"
#include "PaxAppShellWidget.h"
#include "PaxCampaignSubsystem.h"
#include "PaxShellActionButton.h"
#include "UObject/StrongObjectPtr.h"
#include <algorithm>
#include <iterator>

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxPlanetInvasionInspectorTest, "Pax.Campaign.UI.PlanetInvasion",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPaxPlanetInvasionInspectorTest::RunTest(const FString& Parameters)
{
    TStrongObjectPtr<UGameInstance> Instance(NewObject<UGameInstance>(GetTransientPackage()));
    TStrongObjectPtr<UPaxCampaignSubsystem> Session(NewObject<UPaxCampaignSubsystem>(Instance.Get()));
    TStrongObjectPtr<UPaxAppShellWidget> Shell(CreateWidget<UPaxAppShellWidget>(Instance.Get(), UPaxAppShellWidget::StaticClass()));
    if (!TestNotNull(TEXT("Campaign shell"), Shell.Get())) { return false; }
    Shell->BindCampaign(Session.Get());
    Shell->SkipStudioIntro();

    FPaxCampaignSetup Setup;
    Setup.bExpandedCatalog = true;
    Setup.PhysicalWorldVersion = Setup.CombatFeedbackVersion = Setup.ResearchPacingVersion = 1;
    Setup.FreeTravelVersion = 1;
    Setup.RangeTacticsVersion = 1;
    Setup.PlayerRace = *FPaxCampaignCatalog::RacePreset(2);
    if (!TestTrue(TEXT("Current campaign profile starts"), Session->NewCampaign(Setup))) { return false; }
    Session->SetAutoPauseMaskForTesting(0);
    Session->SetEmpireAIForTesting(1,false);
    auto* Domain = const_cast<FPaxCampaign*>(Session->GetCampaign());
    auto& State = const_cast<FPaxCampaignState&>(Domain->GetState());
    const int32 Player = Session->GetPlayerEmpireId();
    auto Foreign = std::find_if(State.Planets.begin(), State.Planets.end(), [Player](const auto& Planet)
        { return Planet.OwnerEmpireId >= 0 && Planet.OwnerEmpireId != Player; });
    auto Transport = std::find_if(State.Ships.begin(), State.Ships.end(), [Player](const auto& Ship)
        { return Ship.OwnerEmpireId == Player; });
    if (!TestTrue(TEXT("Scenario has a target, a landing ship and its escort"), Foreign != State.Planets.end()
        && Transport != State.Ships.end() && std::next(Transport) != State.Ships.end()
        && std::next(Transport)->OwnerEmpireId == Player)) { return false; }
    auto Escort = Transport++;
    const int32 TargetId = Foreign->Id;
    const int32 EscortId = Escort->Id;
    const int32 TransportId = Transport->Id;
    const int32 OwnerBefore = Foreign->OwnerEmpireId;
    auto& Empire = *std::find_if(State.Empires.begin(), State.Empires.end(), [Player](const auto& Value)
        { return Value.Id == Player; });
    const auto* LandingTech = FPaxResearchCatalog::TechByKey("soz_militaer_3");
    const auto* BombardTech = FPaxResearchCatalog::TechByKey("waf_bombardement_3");
    if (!TestNotNull(TEXT("Actual troop transport technology"), LandingTech)
        || !TestNotNull(TEXT("Actual bombardment technology"), BombardTech)) { return false; }
    Empire.CompletedTechIds.push_back(LandingTech->Id);
    Empire.CompletedTechIds.push_back(BombardTech->Id);
    auto LandingDesign = *Domain->FindDesign(Transport->DesignId, Transport->DesignRevision);
    LandingDesign.Id = State.NextDesignId++;
    LandingDesign.ModuleIds.push_back(20000 + LandingTech->Id);
    State.Designs.push_back(LandingDesign);
    Transport->DesignId = LandingDesign.Id;
    auto BombardDesign = *Domain->FindDesign(Escort->DesignId, Escort->DesignRevision);
    BombardDesign.Id = State.NextDesignId++;
    BombardDesign.ModuleIds.push_back(20000 + BombardTech->Id);
    State.Designs.push_back(BombardDesign);
    Escort->DesignId = BombardDesign.Id;
    // Install both technologies before the inspector records its research key and before overriding defence.
    Domain->InvalidateDerivedStats();
    Transport->Crew = 100;
    Transport->SystemId = Foreign->SystemId;
    Transport->OrderKind = EPaxCampaignOrderKind::Navigate;
    Transport->NavigationPlanetId = Foreign->Id;
    Escort->SystemId = Foreign->SystemId;
    Escort->OrderKind = EPaxCampaignOrderKind::Navigate;
    Escort->NavigationPlanetId = Foreign->Id;
    Escort->bNavigationArrived = true;
    for (auto& Ship : State.Ships)
    {
        if (Ship.OwnerEmpireId != Player && Ship.SystemId == Foreign->SystemId) { Ship.SystemId=State.Systems.front().Id; }
    }
    Foreign->AnalysisMask &= ~(1u << Player);
    Foreign->Defense = Foreign->MaxDefense = 1000000;

    const auto FindAction = [&Shell](FName Action) -> UPaxShellActionButton*
    {
        TArray<UWidget*> Widgets;
        Shell->WidgetTree->GetAllWidgets(Widgets);
        for (UWidget* Widget : Widgets)
        {
            if (auto* Button = Cast<UPaxShellActionButton>(Widget); Button && Button->Action == Action) { return Button; }
        }
        return nullptr;
    };
    Shell->ShowPlanet(Foreign->Id);
    const auto Root = Shell->TakeWidget();
    Root->SlatePrepass(1.f);
    const auto Geometry = FGeometry::MakeRoot(FVector2D(1280, 720), FSlateLayoutTransform());
    Shell->NativeTick(Geometry, .6f);
    auto* Siege = FindAction(TEXT("PlanetSiege"));
    auto* Land = FindAction(TEXT("PlanetLand"));
    auto* Orbit = FindAction(TEXT("PlanetOrbit"));
    auto* Bombard = FindAction(TEXT("PlanetBombard"));
    auto* Cease = FindAction(TEXT("PlanetCease"));
    if (!TestNotNull(TEXT("Siege order remains available"), Siege)
        || !TestNotNull(TEXT("Landing is a separate action in the normal inspector"), Land)
        || !TestNotNull(TEXT("Orbit approach is distinct from automatic siege"), Orbit)
        || !TestNotNull(TEXT("The selected ship can have a manual salvo action"), Bombard)
        || !TestNotNull(TEXT("The selected ship can have a cease action"), Cease)) { return false; }
    TestFalse(TEXT("No landing without a selection"), Land->GetIsEnabled());
    TestFalse(TEXT("No orbit order without a selection"), Orbit->GetIsEnabled());
    TestFalse(TEXT("No salvo without a selection"), Bombard->GetIsEnabled());
    TestFalse(TEXT("No cease order without a selection"), Cease->GetIsEnabled());

    Shell->SetFleetSelection({EscortId, TransportId});
    Shell->NativeTick(Geometry, .6f);
    TestFalse(TEXT("Transport must actually reach its orbit"), Land->GetIsEnabled());
    TestTrue(TEXT("The selected ships can start an orbital siege"), Siege->GetIsEnabled());
    TestTrue(TEXT("A group can approach orbit normally"), Orbit->GetIsEnabled());
    TestFalse(TEXT("Manual salvo takes one ship"), Bombard->GetIsEnabled());
    TestFalse(TEXT("Cease takes one ship"), Cease->GetIsEnabled());

    Transport->bNavigationArrived = true;
    Session->OnClockChanged.Broadcast();
    Shell->NativeTick(Geometry, .6f);
    TestTrue(TEXT("An unknown defence does not lock a prepared landing attempt"), Land->GetIsEnabled());
    TestTrue(TEXT("Unscanned defences are absent from the telemetry"), Shell->GetWidgetFromName(TEXT("PlanetDefense")) == nullptr);
    TestTrue(TEXT("The button warns the player about unknown defence"), Land->GetToolTipText().ToString().Contains(TEXT("unbekannt")));
    Shell->SetFleetSelection({TransportId});
    Shell->NativeTick(Geometry, .6f);
    TestFalse(TEXT("A transport without an orbital weapon cannot fire a manual salvo"), Bombard->GetIsEnabled());
    Land->OnClicked.Broadcast();
    TestTrue(TEXT("An unscanned target still starts a real attempt"), Transport->PlanetLandingCompleteTick > State.Tick);
    TestEqual(TEXT("The colony remains hostile during the blind landing"), Foreign->OwnerEmpireId, OwnerBefore);
    Shell->SetFleetSelection({TransportId});
    Shell->NativeTick(Geometry, .6f);
    TestFalse(TEXT("A ship already in the target orbit cannot erase its landing with Orbit"), Orbit->GetIsEnabled());
    TestFalse(TEXT("A transport cannot fire while its landing runs"), Bombard->GetIsEnabled());
    if (!TestTrue(TEXT("The active individual landing can be stopped"), Cease->GetIsEnabled())) { return false; }
    Orbit->OnClicked.Broadcast();
    TestTrue(TEXT("The inactive approach control leaves the queued landing intact"), Transport->PlanetLandingCompleteTick > State.Tick);

    FPaxCampaignCommand Salvo;
    Salvo.Kind = EPaxCampaignCommandKind::Ability;
    Salvo.EmpireId = Player;
    Salvo.DefinitionId = static_cast<int32>(EPaxCampaignAbility::BombardPlanet);
    Salvo.ShipId = EscortId;
    Salvo.PlanetId = TargetId;
    const auto SalvoGate = Domain->CanCommand(Salvo);
    if (!TestTrue(FString::Printf(TEXT("The bombardment fixture passes the simulation gate (%s)"),
        UTF8_TO_TCHAR(SalvoGate.Message.c_str())), SalvoGate.Ok())) { return false; }
    Shell->SetFleetSelection({EscortId});
    Shell->NativeTick(Geometry, .6f);
    Bombard = FindAction(TEXT("PlanetBombard"));
    if (!TestNotNull(TEXT("Manual salvo action after selecting the equipped ship"), Bombard)) { return false; }
    if (!TestTrue(FString::Printf(TEXT("The equipped ship in orbit can fire a manual salvo (%s)"),
        *Bombard->GetToolTipText().ToString()), Bombard->GetIsEnabled())) { return false; }
    const int32 DefenseBefore = Foreign->Defense;
    const uint64 LandingDeadline = Transport->PlanetLandingCompleteTick;
    Bombard->OnClicked.Broadcast();
    TestTrue(TEXT("The manual salvo actually reduces the planet's defence"), Foreign->Defense < DefenseBefore);
    TestTrue(TEXT("The firing ship receives an individual cooldown"), Escort->PlanetFireReadyTick > State.Tick);
    TestEqual(TEXT("Another ship's manual salvo preserves the landing deadline"), Transport->PlanetLandingCompleteTick, LandingDeadline);
    Shell->NativeTick(Geometry, .6f);
    const auto* Reload = Cast<UTextBlock>(Shell->GetWidgetFromName(TEXT("PlanetBombardStatus")));
    if (TestNotNull(TEXT("Manual salvo has a live status"), Reload))
    {
        const FString ReloadCaption = Reload->GetText().ToString();
        TestTrue(TEXT("Reload identifies the ship that fired"), ReloadCaption.Contains(FString::Printf(TEXT("#%d"), EscortId)));
        TestTrue(TEXT("The reload countdown is visible"), ReloadCaption.Contains(TEXT("Nachladen")));
    }
    TestFalse(TEXT("The same ship cannot fire again during cooldown"), Bombard->GetIsEnabled());

    Escort->OrderKind = EPaxCampaignOrderKind::None;
    Escort->NavigationPlanetId = 0;
    Escort->bNavigationArrived = false;
    Shell->SetFleetSelection({EscortId, TransportId});
    Shell->NativeTick(Geometry, .6f);
    if (!TestTrue(TEXT("An escort can approach while the other selected ship is landing"), Orbit->GetIsEnabled())) { return false; }
    Orbit->OnClicked.Broadcast();
    // A group command can replace the campaign's vectors with its validated state.
    const auto FindShipById = [&State](int32 Id)
    {
        return std::find_if(State.Ships.begin(), State.Ships.end(), [Id](const auto& Ship) { return Ship.Id == Id; });
    };
    Foreign = std::find_if(State.Planets.begin(), State.Planets.end(), [TargetId](const auto& Planet) { return Planet.Id == TargetId; });
    Escort = FindShipById(EscortId);
    Transport = FindShipById(TransportId);
    if (!TestTrue(TEXT("The group command preserves the target and both ships"), Foreign != State.Planets.end()
        && Escort != State.Ships.end() && Transport != State.Ships.end())) { return false; }
    TestTrue(TEXT("The group action gives the escort a real orbit course"), Escort->OrderKind == EPaxCampaignOrderKind::Navigate
        && Escort->NavigationPlanetId == TargetId && !Escort->bNavigationArrived && !Escort->bSiegeOrder);
    TestEqual(TEXT("The group approach preserves the already orbiting transport's exact deadline"), Transport->PlanetLandingCompleteTick, LandingDeadline);
    TestTrue(TEXT("The already orbiting transport stays at the target"), Transport->bNavigationArrived && Transport->NavigationPlanetId == TargetId);
    // The preceding salvo recomputes derived defenses. Restore the scenario for the blind landing.
    Foreign->Defense = Foreign->MaxDefense = 1000000;
    Shell->SetFleetSelection({TransportId});
    Shell->NativeTick(Geometry, .6f);
    Cease = FindAction(TEXT("PlanetCease"));
    Land = FindAction(TEXT("PlanetLand"));
    if (!TestNotNull(TEXT("Cease after the new group course"), Cease)
        || !TestNotNull(TEXT("Landing after the new group course"), Land)) { return false; }
    Cease->OnClicked.Broadcast();
    TestEqual(TEXT("Cease cancels the selected ship's landing deadline"), Transport->PlanetLandingCompleteTick, uint64(0));
    TestTrue(TEXT("Cease preserves the selected ship's current orbit"), Transport->bNavigationArrived && Transport->NavigationPlanetId == Foreign->Id);
    Land->OnClicked.Broadcast();
    TestTrue(TEXT("The selected ship can start another landing"), Transport->PlanetLandingCompleteTick > State.Tick);
    Shell->SetFleetSelection({EscortId, TransportId});
    Session->SetUserPaused(false);
    Session->AdvanceForTesting(5.0);
    TestEqual(TEXT("The authoritative simulation repels the blind landing at its deadline"), Foreign->OwnerEmpireId, OwnerBefore);
    TestEqual(TEXT("The failed landing leaves no stale deadline"), Transport->PlanetLandingCompleteTick, uint64(0));
    // The simulation resolves the landing by rebuilding campaign state, exactly like the
    // group command above; iterators into the old vectors are stale after the advance.
    Foreign = std::find_if(State.Planets.begin(), State.Planets.end(), [TargetId](const auto& Planet) { return Planet.Id == TargetId; });
    Escort = FindShipById(EscortId);
    Transport = FindShipById(TransportId);
    if (!TestTrue(TEXT("The resolved landing keeps the target and both ships"), Foreign != State.Planets.end()
        && Escort != State.Ships.end() && Transport != State.Ships.end())) { return false; }

    Foreign->AnalysisMask |= 1u << Player;
    Session->OnClockChanged.Broadcast();
    Shell->NativeTick(Geometry, .6f);
    Land = FindAction(TEXT("PlanetLand"));
    if (!TestNotNull(TEXT("Landing after analysis"), Land)) { return false; }
    TestFalse(TEXT("A known superior defence disables landing"), Land->GetIsEnabled());

    // Orbital defenses return fire during the advance; a one-million defense salvo can
    // strip the transport's hull and break its orbit. The gate check below is about the
    // escort-in-selection rule, so the transport is put back into the orbit it was
    // ordered to hold.
    Transport->Hull = std::max<int32_t>(Transport->Hull, 200);
    Transport->bNavigationArrived = true;
    Transport->NavigationPlanetId = TargetId;
    Foreign->Defense = 1;
    Transport->bSiegeOrder = true;
    Session->OnClockChanged.Broadcast();
    Shell->NativeTick(Geometry, .6f);
    TestTrue(TEXT("No page rebuild is required when the defence changes"), Land == FindAction(TEXT("PlanetLand")));
    AddInfo(FString::Printf(TEXT("Landing gate with escort selected: enabled %d, hint [%s]"),
        Land->GetIsEnabled() ? 1 : 0, *Land->GetToolTipText().ToString()));
    TestTrue(TEXT("The ship with troops can land while its escort is selected"), Land->GetIsEnabled());
    Land->OnClicked.Broadcast();
    TestEqual(TEXT("The occupation takes time after the UI submits the command"), Foreign->OwnerEmpireId, OwnerBefore);
    Session->AdvanceForTesting(4.75);
    TestEqual(TEXT("The enemy still owns the planet one tick before landing"), Foreign->OwnerEmpireId, OwnerBefore);
    Session->AdvanceForTesting(.25);
    TestEqual(TEXT("The colony changes ownership at the landing deadline"), Foreign->OwnerEmpireId, Player);
    TestFalse(TEXT("A completed landing ends the ongoing siege"), Transport->bSiegeOrder);
    TestTrue(TEXT("The transport stays in the captured world's orbit"), Transport->bNavigationArrived);
    Shell->NativeTick(Geometry,.6f);
    TestTrue(TEXT("A captured colony leaves the attack interface"), FindAction(TEXT("PlanetLand")) == nullptr);
    return true;
}

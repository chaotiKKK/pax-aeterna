#include "Misc/AutomationTest.h"
#include "Tests/AutomationEditorCommon.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "FPaxCampaignAbilities.h"
#include "PaxCampaignSubsystem.h"
#include "PaxCampaignVisualsActor.h"
#include "PaxGalaxyMapActor.h"
#include "UObject/StrongObjectPtr.h"

namespace
{
    bool GrantAssaultFixtureTech(FPaxCampaign& Domain, const FPaxResearchTechDefinition* Tech)
    {
        if (!Tech) { return false; }
        if (Domain.HasTech(0, Tech->Id)) { return true; }
        for (int32 PrerequisiteId : Tech->Prerequisites)
        {
            if (!GrantAssaultFixtureTech(Domain, FPaxResearchCatalog::Tech(PrerequisiteId))) { return false; }
        }
        auto& State = const_cast<FPaxCampaignState&>(Domain.GetState());
        State.Empires[0].CompletedTechIds.push_back(Tech->Id);
        Domain.InvalidateDerivedStats();
        return true;
    }

    struct FPlanetAssaultFixture
    {
        TStrongObjectPtr<UGameInstance> Instance{NewObject<UGameInstance>(GetTransientPackage())};
        TStrongObjectPtr<UPaxCampaignSubsystem> Session{NewObject<UPaxCampaignSubsystem>(Instance.Get())};
        TWeakObjectPtr<APaxGalaxyMapActor> Map;
        TWeakObjectPtr<APaxCampaignVisualsActor> Visuals;
        int32 ShipId = 0;
        int32 PlanetId = 0;
        int32 SystemId = 0;

        ~FPlanetAssaultFixture()
        {
            if (auto* Renderer = Visuals.Get()) { Renderer->BindCampaign(nullptr, nullptr); Renderer->Destroy(); }
            if (auto* Galaxy = Map.Get()) { Galaxy->Destroy(); }
        }

        bool Initialize(FAutomationTestBase& Test)
        {
            UWorld* World = FAutomationEditorCommonUtils::CreateNewMap();
            if (!World) { Test.AddError(TEXT("Planet assault fixture needs a world")); return false; }

            FPaxCampaignSetup Setup;
            Setup.Seed = 42;
            Setup.PlayerRace = *FPaxCampaignCatalog::RacePreset(2);
            Setup.bExpandedCatalog = true;
            Setup.PhysicalWorldVersion = Setup.CombatFeedbackVersion = Setup.ResearchPacingVersion = Setup.FreeTravelVersion = 1;
            Setup.RangeTacticsVersion = 1;
            if (!Session->NewCampaign(Setup)) { Test.AddError(Session->GetLastError()); return false; }
            Session->SetAutoPauseMaskForTesting(0);
            Session->SetUserPaused(true);

            auto& Domain = *const_cast<FPaxCampaign*>(Session->GetCampaign());
            auto& State = const_cast<FPaxCampaignState&>(Domain.GetState());
            if (!Domain.SetEmpireAI(1, false)) { Test.AddError(TEXT("Could not disable fixture AI")); return false; }
            const auto* Hull = FPaxResearchCatalog::HullByKey("sh_schlachtschiff");
            const auto* Core = FPaxResearchCatalog::TechByKey("energie_reaktor_8");
            const auto* Transport = FPaxResearchCatalog::TechByKey("soz_militaer_3");
            if (!Hull || !GrantAssaultFixtureTech(Domain, FPaxResearchCatalog::Tech(Hull->RequiredTechId))
                || !GrantAssaultFixtureTech(Domain, Core) || !GrantAssaultFixtureTech(Domain, Transport))
            { Test.AddError(TEXT("Canonical assault loadout is missing")); return false; }
            const auto Result = Domain.DoDesign(0, "Visual landing", Hull->Id, 10000 + Core->Id, {20000 + Transport->Id});
            if (!Result) { Test.AddError(UTF8_TO_TCHAR(Result.Message.c_str())); return false; }
            const auto* Design = Domain.FindDesign(Result.EntityId);
            if (!Design) { Test.AddError(TEXT("Assault design is missing")); return false; }

            for (auto& Planet : State.Planets)
            {
                if (Planet.OwnerEmpireId != 1) { continue; }
                PlanetId = Planet.Id;
                SystemId = Planet.SystemId;
                Planet.Defense = Planet.MaxDefense = 1;
                break;
            }
            if (!PlanetId || State.Ships.empty()) { Test.AddError(TEXT("Assault colony or source is missing")); return false; }
            State.Ships.resize(1);
            State.Fleets.clear();
            auto& Ship = State.Ships.front();
            if (Ship.OwnerEmpireId != 0) { Test.AddError(TEXT("Assault source must be locally owned")); return false; }
            ShipId = Ship.Id;
            Ship.SystemId = SystemId;
            Ship.DesignId = Design->Id;
            Ship.DesignRevision = Design->Revision;
            Ship.Hull = Ship.MaxHull = Domain.GetDesignHull(*Design);
            Ship.Shield = Ship.MaxShield = Domain.GetDesignShield(*Design);
            const auto Target = Domain.GetPlanetLocalPosition(PlanetId);
            Ship.LocalX = FMath::RoundToInt(Target.X);
            Ship.LocalY = FMath::RoundToInt(Target.Y) + 6000;

            // The fixture stages a transport abroad; run discovery as a real
            // arriving ship would, before asking the renderer for local detail.
            Domain.AdvanceTicks(1);
            if (!Test.TestTrue(TEXT("The assault transport reveals its actual system"),Domain.IsSystemDiscovered(0,SystemId))) { return false; }

            FPaxCampaignCommand Siege;
            Siege.Kind = EPaxCampaignCommandKind::SiegePlanet;
            Siege.ShipId = ShipId;
            Siege.PlanetId = PlanetId;
            const auto Order = Session->ApplyAuthorityCommand(Siege, 0);
            if (!Order) { Test.AddError(UTF8_TO_TCHAR(Order.Message.c_str())); return false; }

            Map = World->SpawnActor<APaxGalaxyMapActor>();
            Visuals = World->SpawnActor<APaxCampaignVisualsActor>();
            if (!Map.IsValid() || !Visuals.IsValid()) { Test.AddError(TEXT("Assault renderers are missing")); return false; }
            Map->BuildGalaxy(Setup.Seed, Setup.SystemCount);
            Map->BindCampaign(Session.Get());
            Map->SetSystemViewMode(EPaxSystemViewMode::TacticalOverview);
            Map->EnterSystemView(SystemId);
            Visuals->BindCampaign(Session.Get(), Map.Get());
            Visuals->SetSelectedShips(TArray<int32>{ShipId});
            return true;
        }

        UInstancedStaticMeshComponent* OrderMarkers() const
        {
            TArray<UInstancedStaticMeshComponent*> Components;
            Visuals->GetComponents(Components);
            for (auto* Component : Components)
            {
                if (Component && Component->GetFName() == TEXT("ActualOrderMarkers")) { return Component; }
            }
            return nullptr;
        }
    };
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxPlanetAssaultProjectedOrderTest, "Pax.Campaign.Combat.PlanetAssaultProjectedOrder",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FPaxPlanetAssaultProjectedOrderTest::RunTest(const FString&)
{
    FPlanetAssaultFixture Fixture;
    if (!Fixture.Initialize(*this)) { return false; }

    FVector Planet, Vessel;
    auto* Marks = Fixture.OrderMarkers();
    if (!TestNotNull(TEXT("Existing world-space order pool"), Marks)
        || !TestTrue(TEXT("Actual moving ship is visible"), Fixture.Visuals->GetShipWorldPosition(Fixture.ShipId, Vessel))
        || !TestTrue(TEXT("Target planet has a world projection"), Fixture.Map->GetPlanetPosition(Fixture.PlanetId, Planet)))
    { return false; }

    const FVector LocalBearing = Fixture.Map->GetActorTransform().InverseTransformVectorNoScale(Vessel - Planet);
    const FVector Orbit = Fixture.Map->GetSchematicPlanetOrbitPosition(Fixture.PlanetId, LocalBearing);
    const double Radius = Fixture.Map->GetPlanetDisplayRadius(Fixture.PlanetId);
    bool bTouchesOrbit = false;
    bool bClearOfDisc = true;
    for (int32 Index = 0; Index < Marks->GetInstanceCount(); ++Index)
    {
        FTransform Segment;
        if (!Marks->GetInstanceTransform(Index, Segment, true)) { continue; }
        const FVector HalfLength = Segment.GetUnitAxis(EAxis::X) * Segment.GetScale3D().X * 50.;
        const FVector A = Segment.GetLocation() - HalfLength;
        const FVector B = Segment.GetLocation() + HalfLength;
        bTouchesOrbit |= FVector::DistSquared(A, Orbit) < 1. || FVector::DistSquared(B, Orbit) < 1.;
        bClearOfDisc &= FVector::Dist(FMath::ClosestPointOnSegment(Planet, A, B), Planet) >= Radius - 1.;
    }

    TestEqual(TEXT("Exactly one destination is marked for the selected siege ship"), Fixture.Visuals->GetDestinationMarkerCount(), 1);
    TestTrue(TEXT("The actual installed marker reaches the tactical orbit on the visible approach side"), bTouchesOrbit);
    TestTrue(TEXT("No visible attack course segment enters the planet"), bClearOfDisc);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxPlanetAssaultLandingResumeTest, "Pax.Campaign.Combat.PlanetAssaultLandingResume",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FPaxPlanetAssaultLandingResumeTest::RunTest(const FString&)
{
    FPlanetAssaultFixture Fixture;
    if (!Fixture.Initialize(*this)) { return false; }
    auto& Domain = *const_cast<FPaxCampaign*>(Fixture.Session->GetCampaign());
    auto& Ship = const_cast<FPaxCampaignState&>(Domain.GetState()).Ships.front();
    // Begin at the game's orbit-arrival boundary. The real landing ability sets the deadline.
    Ship.bNavigationArrived = true;
    Fixture.Visuals->RefreshState();
    FPaxCampaignCommand Land;
    Land.Kind = EPaxCampaignCommandKind::Ability;
    Land.DefinitionId = static_cast<int32>(EPaxCampaignAbility::InvadePlanet);
    Land.ShipId = Fixture.ShipId;
    Land.PlanetId = Fixture.PlanetId;
    const auto Result = Fixture.Session->ApplyAuthorityCommand(Land, 0);
    if (!Result) { AddError(UTF8_TO_TCHAR(Result.Message.c_str())); return false; }
    if (!TestTrue(TEXT("Actual landing command schedules an active landing"), Ship.PlanetLandingCompleteTick > Domain.GetState().Tick)) { return false; }
    const uint64 StateHash = Domain.StateHash();

    Fixture.Map->LeaveSystemView();
    Fixture.Visuals->AdvancePresentationForTesting(0.f);
    TestEqual(TEXT("Leaving the system immediately retires its landing effect even while paused"), Fixture.Visuals->GetEffectCount(), 0);
    Fixture.Map->EnterSystemView(Fixture.SystemId);
    Fixture.Visuals->AdvancePresentationForTesting(0.f);
    TestEqual(TEXT("Re-entering the system reconstructs the active landing without a new command"), Fixture.Visuals->GetEffectCount(), 1);
    Fixture.Visuals->RefreshState();
    TestEqual(TEXT("Refreshing the same view does not duplicate the landing"), Fixture.Visuals->GetEffectCount(), 1);
    TestEqual(TEXT("Reconstructing a landing leaves the authoritative state unchanged"), Domain.StateHash(), StateHash);

    Fixture.Visuals->SetSelectedShips({Fixture.ShipId});
    TestEqual(TEXT("An active landing has a target marker"),Fixture.Visuals->GetDestinationMarkerCount(),1);
    FPaxCampaignCommand Stop;
    Stop.Kind = EPaxCampaignCommandKind::CeasePlanetAssault;
    Stop.ShipId = Fixture.ShipId;
    Stop.PlanetId = Fixture.PlanetId;
    if (!TestTrue(TEXT("The real transport can cancel its own landing"),Fixture.Session->ApplyAuthorityCommand(Stop,0).Ok())) {return false;}
    Fixture.Visuals->AdvancePresentationForTesting(0.f);
    TestEqual(TEXT("The stopped landing no longer displays a flight vector"),Fixture.Visuals->GetDestinationMarkerCount(),0);
    TestEqual(TEXT("A transport holding its orbit stays selected"),Fixture.Visuals->GetSelectionMarkerCount(),1);
    TestEqual(TEXT("The stopped landing retires its landing effect"),Fixture.Visuals->GetEffectCount(),0);
    return true;
}

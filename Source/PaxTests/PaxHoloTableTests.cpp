#include "Misc/AutomationTest.h"
#include "Tests/AutomationEditorCommon.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/GameInstance.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Materials/MaterialInterface.h"
#include "Misc/PackageName.h"
#include "PaxCampaignSubsystem.h"
#include "PaxCampaignVisualsActor.h"
#include "PaxGalaxyMapActor.h"
#include "PaxHoloTableActor.h"
#include "PaxOrbitCamera.h"
#include "PaxSystemDetail.h"
#include "UObject/Script.h"
#include "UObject/SoftObjectPath.h"
#include "UObject/StrongObjectPtr.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxHoloTableProjectionTest,"Pax.Campaign.Hologram.WorldProjection",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FPaxHoloTableProjectionTest::RunTest(const FString& Parameters)
{
    UWorld* World=FAutomationEditorCommonUtils::CreateNewMap();if (!World) return false;
    UGameInstance* Instance=NewObject<UGameInstance>(GetTransientPackage());
    TStrongObjectPtr<UPaxCampaignSubsystem> Session(NewObject<UPaxCampaignSubsystem>(Instance));
    FPaxCampaignSetup Setup;Setup.Seed=42;Setup.SystemCount=8;Setup.bExpandedCatalog=true;
    if (!Session->NewCampaign(Setup)) return false;
    Session->SetAutoPauseMaskForTesting(0);Session->SetEmpireAIForTesting(1,false);
    auto* Map=World->SpawnActor<APaxGalaxyMapActor>();Map->BuildGalaxy(Setup.Seed,Setup.SystemCount);Map->BindCampaign(Session.Get());
    auto* Visuals=World->SpawnActor<APaxCampaignVisualsActor>();Visuals->BindCampaign(Session.Get(),Map);
    auto* Camera=World->SpawnActor<APaxGalaxyCameraRig>();auto* Orbit=Camera->GetOrbitComponent();
    auto* Table=World->SpawnActor<APaxHoloTableActor>();Table->BindCampaign(Session.Get(),Map,Visuals,Orbit);
    Table->RefreshPresentation();
    TestEqual(TEXT("The galaxy overview has no local hologrid"),Table->GetGridLineCount(),0);
    Map->UpdateSystemDetail(1,12000);Orbit->Focus(Map->FindStarPositionById(1),12500);
    Visuals->RefreshState();Table->RefreshPresentation();
    const uint64 StateHash=Session->GetCampaign()->StateHash();
    TestTrue(TEXT("The focused expanded system has a bounded, real cyan coordinate grid"),Table->GetGridLineCount()>=50&&Table->GetGridLineCount()<=180);
    int32 Planets=0,GasPlanets=0,Ships=0;
    for (const auto& Planet:Session->GetCampaign()->GetState().Planets)
    {
        if (Planet.SystemId!=1||Planet.bDestroyed) continue;
        ++Planets;GasPlanets+=Planet.TypeId==2?1:0;
        FVector Foot;
        const bool HasFoot=Table->GetPlanetPinFoot(Planet.Id,Foot);
        TestTrue(TEXT("Every real visible planet has an elevation foot"),HasFoot);
        if (HasFoot)
        {
            FVector Position;Map->GetPlanetPosition(Planet.Id,Position);
            const FVector Local=Map->GetActorTransform().InverseTransformVector(Foot-Map->FindStarPositionById(1));
            TestTrue(TEXT("Planet elevation pins project to the exact lower grid plane"),FMath::IsNearlyEqual(Local.Z,double(APaxHoloTableActor::GridElevation),.01));
            TestTrue(TEXT("Elevation pins preserve the actual orbit XY position"),FVector2D(Foot-Position).Size()<.01);
        }
    }
    for (const auto& Ship:Session->GetCampaign()->GetState().Ships)
        if (Ship.SystemId==1&&Ship.Hull>0&&Ship.TransitTicks==0) ++Ships;
    TestEqual(TEXT("Only actual focused-system planets receive pins"),Table->GetPlanetPinCount(),Planets);
    TestEqual(TEXT("Every actual local ship receives an elevation pin"),Table->GetShipPinCount(),Ships);
    TestEqual(TEXT("Ring systems are attached only to actual gas giants"),Table->GetGasRingCount(),GasPlanets);
    TestEqual(TEXT("The authored asteroid arc uses a fixed bounded instance pool"),Table->GetAsteroidCount(),APaxHoloTableActor::AsteroidCapacity);
    FVector Asteroid;TestTrue(TEXT("HUD can anchor the real asteroid arc without inventing an economy"),Table->GetAsteroidAnchor(Asteroid));
    TestTrue(TEXT("Actual populated colonies have night-side city lights"),Table->GetCityLightCount()>0);
    TestEqual(TEXT("Unbuilt yards and absent defense fleets do not create sub-orbits"),Table->GetSubOrbitCount(),0);
    TArray<UInstancedStaticMeshComponent*> Before;Table->GetComponents(Before);
    TestEqual(TEXT("The pooled guides and three ownership footprints use a fixed batch budget"),Before.Num(),20);
    for (const auto* Batch:Before)
        TestTrue(TEXT("All holographic decoration leaves selection and navigation clear"),Batch->GetCollisionEnabled()==ECollisionEnabled::NoCollision&&!Batch->CastShadow&&!Batch->GetGenerateOverlapEvents());
    const uint64 Revision=Table->GetStructureRevision();
    Session->SetUserPaused(true);Session->AdvanceForTesting(2.);Table->RefreshPresentation();
    TArray<UInstancedStaticMeshComponent*> After;Table->GetComponents(After);
    TestTrue(TEXT("Paused and unchanged refresh retains the exact render components"),Before==After);
    TestEqual(TEXT("Paused redraw never rebuilds the table structure"),Table->GetStructureRevision(),Revision);
    TestEqual(TEXT("Hologram presentation cannot mutate the authoritative simulation"),Session->GetCampaign()->StateHash(),StateHash);
    Table->SetLayers(false,false,false,false);Table->RefreshPresentation();
    for (const auto* Batch:After)
        if (Batch->ComponentHasTag(TEXT("Pax.Holo.Orbit"))||Batch->ComponentHasTag(TEXT("Pax.Holo.Resource"))||Batch->ComponentHasTag(TEXT("Pax.Holo.Sensor"))||Batch->ComponentHasTag(TEXT("Pax.Holo.Vector")))
            TestFalse(TEXT("Disabled tactical layers remain disabled after refresh"),Batch->IsVisible());
    Map->UpdateSystemDetail(0,999999);Table->RefreshPresentation();
    TestEqual(TEXT("Returning to the galaxy removes local coordinate guides"),Table->GetGridLineCount(),0);
    TestEqual(TEXT("Returning to the galaxy removes local ship pins"),Table->GetShipPinCount(),0);
    FPaxCampaignSetup Legacy;Legacy.SystemCount=8;Session->NewCampaign(Legacy);Map->BindCampaign(Session.Get());Map->UpdateSystemDetail(1,12000);Table->RefreshPresentation();
    TestEqual(TEXT("Legacy demo campaigns never acquire new hologrid geometry"),Table->GetGridLineCount(),0);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxHoloTableModelSwitchTest,"Pax.Campaign.Hologram.ModelSwitchRetiresSymbols",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FPaxHoloTableModelSwitchTest::RunTest(const FString&)
{
    FEditorScriptExecutionGuard ScriptExecution;
    UWorld* World=FAutomationEditorCommonUtils::CreateNewMap();
    if (!World) return false;
    UGameInstance* Instance=NewObject<UGameInstance>(GetTransientPackage());
    TStrongObjectPtr<UPaxCampaignSubsystem> Session(NewObject<UPaxCampaignSubsystem>(Instance));
    FPaxCampaignSetup Setup;
    Setup.bExpandedCatalog=true;
    Setup.PhysicalWorldVersion=1;
    Setup.PlayerRace=*FPaxCampaignCatalog::RacePreset(2);
    if (!TestTrue(TEXT("The campaign starts in the physical model"),Session->NewCampaign(Setup))) return false;

    auto* Map=World->SpawnActor<APaxGalaxyMapActor>();
    Map->BuildGalaxy(Setup.Seed,Setup.SystemCount);
    Map->BindCampaign(Session.Get());
    auto* Visuals=World->SpawnActor<APaxCampaignVisualsActor>();
    Visuals->BindCampaign(Session.Get(),Map);
    auto* Rig=World->SpawnActor<APaxGalaxyCameraRig>();
    auto* Orbit=Rig->GetOrbitComponent();
    Map->SetOrbitCamera(Orbit);
    auto* Table=World->SpawnActor<APaxHoloTableActor>();
    Table->BindCampaign(Session.Get(),Map,Visuals,Orbit);
    Map->SetSystemViewMode(EPaxSystemViewMode::PhysicalScale);
    Map->EnterSystemView(1);
    Orbit->Focus(Map->FindStarPositionById(1),float(Map->GetSystemCameraDistance()));
    Visuals->RefreshState();
    Table->RefreshPresentation();
    TestTrue(TEXT("The initial system displays physical body symbols"),Table->GetBodySymbolCount()>0);
    TestTrue(TEXT("The initial system displays physical ship symbols"),Table->GetShipSymbolCount()>0);

    Setup.PhysicalWorldVersion=0;
    if (!TestTrue(TEXT("The session can replace the campaign with an expanded schematic model"),Session->NewCampaign(Setup))) return false;
    Map->BindCampaign(Session.Get());
    Visuals->BindCampaign(Session.Get(),Map);
    Map->UpdateSystemDetail(1,12000.f);
    Orbit->Focus(Map->FindStarPositionById(1),12500.f);
    Visuals->RefreshState();
    Table->RefreshPresentation();
    TestTrue(TEXT("The same holotable has rendered the schematic grid"),Table->GetGridLineCount()>0);
    TestEqual(TEXT("The schematic model hides retained physical body symbols"),Table->GetBodySymbolCount(),0);
    TestEqual(TEXT("The schematic model hides retained physical ship symbols"),Table->GetShipSymbolCount(),0);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxHoloTableConstructionTest,"Pax.Campaign.Hologram.CompletedOrbitalOnly",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FPaxHoloTableConstructionTest::RunTest(const FString& Parameters)
{
    UWorld* World=FAutomationEditorCommonUtils::CreateNewMap();if (!World) return false;
    UGameInstance* Instance=NewObject<UGameInstance>(GetTransientPackage());
    TStrongObjectPtr<UPaxCampaignSubsystem> Session(NewObject<UPaxCampaignSubsystem>(Instance));
    FPaxCampaignSetup Setup;Setup.bExpandedCatalog=true;Setup.SystemCount=8;if (!Session->NewCampaign(Setup)) return false;
    Session->SetAutoPauseMaskForTesting(0);Session->SetEmpireAIForTesting(1,false);
    auto* Map=World->SpawnActor<APaxGalaxyMapActor>();Map->BuildGalaxy(Setup.Seed,Setup.SystemCount);Map->BindCampaign(Session.Get());Map->UpdateSystemDetail(1,12000);
    auto* Table=World->SpawnActor<APaxHoloTableActor>();Table->BindCampaign(Session.Get(),Map,nullptr,nullptr);Table->RefreshPresentation();
    const auto* Yard=FPaxResearchCatalog::BuildingByKey("ob_werft_1");if (!Yard) return false;
    FPaxCampaignCommand Build;Build.Kind=EPaxCampaignCommandKind::Building;Build.PlanetId=11;Build.DefinitionId=Yard->Id;
    if (!TestTrue(TEXT("A real orbital yard is queued through domain gates"),Session->SubmitCommand(Build))) return false;
    Table->RefreshPresentation();TestEqual(TEXT("Queued construction never receives a completed orbital guide"),Table->GetSubOrbitCount(),0);
    for (int32 Tick=0;Tick<4096&&!Session->GetCampaign()->GetState().Jobs.empty();++Tick) Session->AdvanceForTesting(.25);
    Table->RefreshPresentation();TestEqual(TEXT("A genuinely finished orbital yard receives its planetary sub-orbit"),Table->GetSubOrbitCount(),1);
    Session->NewCampaign(Setup);Map->BindCampaign(Session.Get());Map->UpdateSystemDetail(1,12000);Table->RefreshPresentation();
    TestEqual(TEXT("Same-seed replacement clears old orbital completion guides"),Table->GetSubOrbitCount(),0);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxHoloTableMeshyAsteroidTest, "Pax.Campaign.Hologram.MeshyAsteroidBelt",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FPaxHoloTableMeshyAsteroidTest::RunTest(const FString& Parameters)
{
    static const FSoftObjectPath AssetPath(TEXT("/Game/Pax/Generated/Meshy/SystemAssets_20261127/Meshes/SM_System_Asteroid_Meshy01.SM_System_Asteroid_Meshy01"));
    if (!FPackageName::DoesPackageExist(AssetPath.GetLongPackageName()))
    {
        AddInfo(TEXT("Optional Meshy asteroid package absent. Live content assertions skipped."));
        return true;
    }
    auto* ImportedMesh = LoadObject<UStaticMesh>(nullptr, *AssetPath.ToString());
    if (!TestNotNull(TEXT("The installed Meshy asteroid mesh loads"), ImportedMesh)) return false;
    if (!TestNotNull(TEXT("The mesh supplies its imported PBR material"), ImportedMesh->GetMaterial(0))) return false;

    FEditorScriptExecutionGuard ScriptExecution;
    UWorld* World = FAutomationEditorCommonUtils::CreateNewMap();
    if (!World) return false;
    auto* Instance = NewObject<UGameInstance>(GetTransientPackage());
    TStrongObjectPtr<UPaxCampaignSubsystem> Session(NewObject<UPaxCampaignSubsystem>(Instance));
    FPaxCampaignSetup Setup;
    Setup.bExpandedCatalog = true;
    Setup.PhysicalWorldVersion = 1;
    Setup.PlayerRace = *FPaxCampaignCatalog::RacePreset(2);
    if (!TestTrue(TEXT("A physical-mode campaign starts"), Session->NewCampaign(Setup))) return false;
    Session->SetAutoPauseMaskForTesting(0);
    Session->SetEmpireAIForTesting(1, false);
    Session->SetUserPaused(true);
    auto* Map = World->SpawnActor<APaxGalaxyMapActor>();
    Map->BuildGalaxy(Setup.Seed, Setup.SystemCount);
    Map->BindCampaign(Session.Get());
    auto* Table = World->SpawnActor<APaxHoloTableActor>();
    Table->BindCampaign(Session.Get(), Map, nullptr, nullptr);
    Map->EnterSystemView(1);

    TArray<UInstancedStaticMeshComponent*> Batches;
    Table->GetComponents(Batches);
    auto** Found = Batches.FindByPredicate([](const UInstancedStaticMeshComponent* Batch)
    {
        return Batch->GetFName() == TEXT("AsteroidArc0");
    });
    if (!TestTrue(TEXT("The existing belt component is present"), Found && *Found)) return false;
    auto* Belt = *Found;
    const uint64 BeforeView = Session->GetCampaign()->StateHash();
    TOptional<FVector> OverviewAnchorAU;
    for (const auto Mode : {EPaxSystemViewMode::TacticalOverview, EPaxSystemViewMode::PhysicalScale})
    {
        Map->SetSystemViewMode(Mode);
        Table->RefreshPresentation();
        TestTrue(TEXT("A live visible belt instance uses the supplied Meshy asset"),
            Belt->IsVisible() && Belt->GetStaticMesh() == ImportedMesh && Belt->ComponentHasTag(TEXT("Pax.Holo.MeshyAsteroid")));
        TestEqual(TEXT("The native PBR slot remains in use"), Belt->GetMaterial(0), ImportedMesh->GetMaterial(0));
        TestEqual(TEXT("Only an existing 24-instance batch uses the new geometry"),
            Belt->GetInstanceCount(), APaxHoloTableActor::AsteroidCapacity/3);
        TestEqual(TEXT("The total belt count stays bounded"), Table->GetAsteroidCount(), APaxHoloTableActor::AsteroidCapacity);
        TestTrue(TEXT("The belt is a shadowless, non-colliding decoration lit by the local sun"),
            Belt->GetCollisionEnabled() == ECollisionEnabled::NoCollision && !Belt->GetGenerateOverlapEvents()
            && !Belt->CastShadow && Belt->LightingChannels.bChannel2 && !Belt->LightingChannels.bChannel0);
        const auto Projection = Map->GetSystemProjection(1);
        FVector AnchorWorld;
        if (!TestTrue(TEXT("Both projections supply a visible asteroid anchor"), Table->GetAsteroidAnchor(AnchorWorld))) return false;
        const FVector AnchorLocal = Table->GetActorTransform().InverseTransformPosition(AnchorWorld);
        const FVector AnchorAU = Projection.ToNavigation(AnchorLocal) / Projection.NavigationUnitsPerAU;
        if (Mode == EPaxSystemViewMode::TacticalOverview)
        {
            OverviewAnchorAU = AnchorAU;
        }
        else
        {
            TestTrue(TEXT("A paused scale switch leaves the asteroid anchor at the same AU position"),
                OverviewAnchorAU.IsSet() && OverviewAnchorAU.GetValue().Equals(AnchorAU, 1.e-6));
        }
        bool bAllClear = true;
        for (int32 Index = 0; Index < Belt->GetInstanceCount(); ++Index)
        {
            FTransform Pose;
            if (!Belt->GetInstanceTransform(Index, Pose, false)) { bAllClear = false; break; }
            const double OrbitRadius = Pose.GetLocation().Size();
            const double RockRadius = double(ImportedMesh->GetBounds().SphereRadius) * Pose.GetScale3D().GetAbsMax();
            bAllClear &= OrbitRadius-RockRadius > Projection.BodyRadius(Projection.StarRadiusKm, EPaxAstralBodyKind::Star);
            for (const auto& Planet : Session->GetCampaign()->GetState().Planets)
            {
                if (Planet.SystemId != 1 || Planet.bDestroyed) continue;
                const auto& Orbit = Planet.Physical.Orbit;
                const double Axis = double(Orbit.SemiMajorAxisAuMillionths) / PaxPhysicalWorld::Million;
                const double Eccentricity = double(Orbit.EccentricityMillionths) / PaxPhysicalWorld::Million;
                const auto Kind = Planet.TypeId == 2 ? EPaxAstralBodyKind::GasGiant : EPaxAstralBodyKind::RockyPlanet;
                const double BodyRadius = Projection.BodyRadius(Planet.Physical.RadiusKm, Kind);
                bAllClear &= OrbitRadius+RockRadius < Projection.RadiusForAU(Axis*(1.-Eccentricity)) - BodyRadius ||
                    OrbitRadius-RockRadius > Projection.RadiusForAU(Axis*(1.+Eccentricity)) + BodyRadius;
            }
        }
        TestTrue(TEXT("All imported belt rocks clear the projected star and planet orbit envelopes"), bAllClear);
    }
    TestEqual(TEXT("Asset selection and view projection preserve campaign state"), Session->GetCampaign()->StateHash(), BeforeView);
    FTransform InitialPose, LaterPose;
    TestTrue(TEXT("The imported rock has an initial transform"), Belt->GetInstanceTransform(0, InitialPose, false));
    const uint64 StructureRevision = Table->GetStructureRevision();
    Session->SetUserPaused(false);
    Session->AdvanceForTesting(2.);
    Session->SetUserPaused(true);
    const uint64 AfterClock = Session->GetCampaign()->StateHash();
    Table->RefreshPresentation();
    TestTrue(TEXT("The imported rock moves with astronomical time"), Belt->GetInstanceTransform(0, LaterPose, false)
        && !InitialPose.GetLocation().Equals(LaterPose.GetLocation(), .0001));
    TestEqual(TEXT("Animated rock positions reuse the existing belt structure"), Table->GetStructureRevision(), StructureRevision);
    TestEqual(TEXT("Rock presentation writes no campaign state"), Session->GetCampaign()->StateHash(), AfterClock);
    Map->LeaveSystemView();
    Table->RefreshPresentation();
    TestEqual(TEXT("Returning to the galaxy hides the asteroid belt"), Table->GetAsteroidCount(), 0);
    AddInfo(TEXT("Meshy asteroid live content assertions ran against the installed package."));
    return true;
}

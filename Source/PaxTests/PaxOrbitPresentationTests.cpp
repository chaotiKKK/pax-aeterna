#include "Misc/AutomationTest.h"
#include "Tests/AutomationEditorCommon.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "UObject/Script.h"
#include "UObject/StrongObjectPtr.h"

#include "FPaxCampaign.h"
#include "FPaxPhysicalWorld.h"
#include "PaxCampaignSubsystem.h"
#include "PaxGalaxyMapActor.h"
#include "PaxSystemDetail.h"

namespace
{
double OrbitBearing(const FPaxPhysicalVector& P) { return FMath::Atan2(P.Y, P.X); }

double BearingDelta(double A, double B)
{
    double D = B - A;
    while (D > UE_PI) { D -= 2.0 * UE_PI; }
    while (D < -UE_PI) { D += 2.0 * UE_PI; }
    return FMath::Abs(D);
}

int32 FirstLivePlanet(const FPaxCampaign& Game, int32 SystemId)
{
    for (const auto& Planet : Game.GetState().Planets)
    {
        if (Planet.SystemId == SystemId && !Planet.bDestroyed) { return Planet.Id; }
    }
    return 0;
}

FPaxCampaignSetup PhysicalSetup()
{
    FPaxCampaignSetup Setup;
    Setup.Seed = 42; Setup.SystemCount = 8; Setup.bExpandedCatalog = true; Setup.PhysicalWorldVersion = 1;
    return Setup;
}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxOrbitVisibleRevolutionTest, "Pax.Campaign.Physical.OrbitVisibleRevolution",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FPaxOrbitVisibleRevolutionTest::RunTest(const FString& Parameters)
{
    FPaxCampaign Game;
    if (!TestTrue(TEXT("The physical campaign fixture starts"), Game.NewGame(PhysicalSetup()).Ok())) { return false; }
    Game.SetPresentationOrbitScale(30.0);
    const double OuterDisplay = FPaxCampaign::PresentationOrbitPeriodDays(4712.0, 3.0);
    const double MiddleDisplay = FPaxCampaign::PresentationOrbitPeriodDays(1192.0, 3.0);
    TestTrue(TEXT("The display period is compressed into a readable window"), OuterDisplay < 4712.0 && MiddleDisplay < 1192.0);
    TestTrue(TEXT("Compression never inverts the physical period ordering"), OuterDisplay > MiddleDisplay);
    TestTrue(TEXT("A short physical period is displayed unchanged"), FMath::IsNearlyEqual(FPaxCampaign::PresentationOrbitPeriodDays(75.0, 3.0), 75.0, 1.e-9));

    int32 Checked = 0;
    for (const auto& Planet : Game.GetState().Planets)
    {
        if (Planet.SystemId != 1 || Planet.bDestroyed) { continue; }
        const auto Physical = Game.GetPlanetPhysicalPositionAU(Planet.Id);
        const auto Authority = PaxPhysicalWorld::PositionAu(Planet.Physical.Orbit, Game.GetAstronomicalDays());
        TestTrue(TEXT("Visual orbit speed leaves the exact Kepler position unchanged"),
            FMath::IsNearlyEqual(Physical.X, Authority.X, 1.e-9) && FMath::IsNearlyEqual(Physical.Y, Authority.Y, 1.e-9)
            && FMath::IsNearlyEqual(Physical.Z, Authority.Z, 1.e-9));
        const auto Before = Game.GetPlanetPresentationPositionAU(Planet.Id);
        Game.AdvanceTicks(8); // Two simulated seconds at TickSeconds.
        const auto After = Game.GetPlanetPresentationPositionAU(Planet.Id);
        const double Degrees = FMath::RadiansToDegrees(BearingDelta(OrbitBearing(Before), OrbitBearing(After)));
        TestTrue(*FString::Printf(TEXT("Planet %d visibly revolves around its star (%.3f deg in 2 s)"), Planet.Id, Degrees), Degrees >= 1.0);
        TestTrue(*FString::Printf(TEXT("Planet %d keeps a real orbital radius"), Planet.Id),
            FMath::Sqrt(After.X * After.X + After.Y * After.Y) > 0.0);
        ++Checked;
    }
    TestTrue(TEXT("The home system actually contains four or more physical planets"), Checked >= 4);

    FPaxCampaignSetup Legacy; Legacy.Seed = 42; Legacy.SystemCount = 8; Legacy.bExpandedCatalog = true;
    FPaxCampaign LegacyGame;
    if (!TestTrue(TEXT("The schematic campaign fixture starts"), LegacyGame.NewGame(Legacy).Ok())) { return false; }
    const int32 LegacyPlanet = FirstLivePlanet(LegacyGame, 1);
    const auto LegacyBefore = LegacyGame.GetPlanetLocalPosition(LegacyPlanet);
    LegacyGame.AdvanceTicks(8);
    const auto LegacyAfter = LegacyGame.GetPlanetLocalPosition(LegacyPlanet);
    TestTrue(TEXT("The schematic view keeps its own continuous revolution"),
        BearingDelta(FMath::Atan2(LegacyBefore.Y, LegacyBefore.X), FMath::Atan2(LegacyAfter.Y, LegacyAfter.X)) > 1.e-4);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxOrbitPauseResumeTest, "Pax.Campaign.Physical.OrbitPauseResume",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FPaxOrbitPauseResumeTest::RunTest(const FString& Parameters)
{
    TStrongObjectPtr<UGameInstance> Instance(NewObject<UGameInstance>(GetTransientPackage()));
    TStrongObjectPtr<UPaxCampaignSubsystem> Session(NewObject<UPaxCampaignSubsystem>(Instance.Get()));
    if (!TestTrue(TEXT("The paused fixture starts"), Session->NewCampaign(PhysicalSetup()))) { return false; }
    Session->SetAutoPauseMaskForTesting(0);
    Session->SetMenuPaused(false);
    Session->SetUserPaused(true);
    const int32 PlanetId = FirstLivePlanet(*Session->GetCampaign(), 1);
    const auto Frozen = Session->GetCampaign()->GetPlanetPresentationPositionAU(PlanetId);
    const uint64 FrozenHash = Session->GetCampaign()->StateHash();
    Session->AdvanceForTesting(8.0);
    const auto StillFrozen = Session->GetCampaign()->GetPlanetPresentationPositionAU(PlanetId);
    TestTrue(TEXT("A paused campaign holds the exact orbital phase"),
        Frozen.X == StillFrozen.X && Frozen.Y == StillFrozen.Y && Frozen.Z == StillFrozen.Z);
    TestEqual(TEXT("Pause does not rewrite simulation authority"), Session->GetCampaign()->StateHash(), FrozenHash);
    Session->SetUserPaused(false);
    Session->AdvanceForTesting(8.0);
    const auto Running = Session->GetCampaign()->GetPlanetPresentationPositionAU(PlanetId);
    TestTrue(TEXT("Resuming continues the same revolution"),
        FMath::Sqrt(FMath::Square(Running.X - Frozen.X) + FMath::Square(Running.Y - Frozen.Y)) > 1.e-3);
    Session->SetUserPaused(true);
    Session->AdvanceForTesting(5.0);
    const auto FrozenAgain = Session->GetCampaign()->GetPlanetPresentationPositionAU(PlanetId);
    TestTrue(TEXT("A second pause freezes the advanced phase again"), FrozenAgain.X == Running.X && FrozenAgain.Y == Running.Y);
    Session->SetUserPaused(false);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxOrbitViewModeTest, "Pax.Campaign.Visual.OrbitViewModes",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FPaxOrbitViewModeTest::RunTest(const FString& Parameters)
{
    FEditorScriptExecutionGuard ScriptExecution;
    UWorld* World = FAutomationEditorCommonUtils::CreateNewMap();
    if (!TestNotNull(TEXT("The view fixture has a world"), World)) { return false; }
    TStrongObjectPtr<UGameInstance> Instance(NewObject<UGameInstance>(GetTransientPackage()));
    TStrongObjectPtr<UPaxCampaignSubsystem> Session(NewObject<UPaxCampaignSubsystem>(Instance.Get()));
    const FPaxCampaignSetup Setup = PhysicalSetup();
    if (!TestTrue(TEXT("The view fixture starts"), Session->NewCampaign(Setup))) { return false; }
    Session->SetAutoPauseMaskForTesting(0);
    Session->SetMenuPaused(false);
    Session->SetUserPaused(true);
    auto* Map = World->SpawnActor<APaxGalaxyMapActor>();
    if (!TestNotNull(TEXT("The galaxy map exists"), Map)) { return false; }
    Map->BuildGalaxy(Setup.Seed, Setup.SystemCount);
    Map->BindCampaign(Session.Get());
    const int32 PlanetId = FirstLivePlanet(*Session->GetCampaign(), 1);
    if (!TestTrue(TEXT("The fixture planet exists"), PlanetId > 0)) { return false; }
    int32 ModesChecked = 0;
    for (auto Mode : { EPaxSystemViewMode::PhysicalScale, EPaxSystemViewMode::TacticalOverview })
    {
        Map->SetSystemViewMode(Mode);
        Map->EnterSystemView(1);
        auto* Detail = Map->GetSystemDetail();
        if (!TestNotNull(TEXT("The explicit system view owns real detail"), Detail)) { return false; }
        Detail->RefreshAnimation();
        FVector Paused;
        if (!TestTrue(TEXT("The displayed body has a real position"), Detail->GetPlanetPosition(PlanetId, Paused))) { return false; }
        Session->AdvanceForTesting(6.0);
        Detail->RefreshAnimation();
        FVector PausedAfter;
        TestTrue(TEXT("The body keeps its position while the clock is paused"),
            Detail->GetPlanetPosition(PlanetId, PausedAfter) && Paused.Equals(PausedAfter, .01f));
        Session->SetUserPaused(false);
        Session->AdvanceForTesting(6.0);
        Detail->RefreshAnimation();
        FVector Moved;
        TestTrue(TEXT("The running clock moves the body"), Detail->GetPlanetPosition(PlanetId, Moved));
        TestTrue(*FString::Printf(TEXT("The revolution is visible in view mode %d"), int32(Mode)),
            FVector::Dist(Paused, Moved) > 10.0);
        TestTrue(TEXT("The body still orbits its star rather than the camera"),
            FVector::Dist(Map->FindStarPositionById(1), Moved) > 100.0);
        Session->SetUserPaused(true);
        ++ModesChecked;
    }
    TestEqual(TEXT("Both projected view modes were actually checked"), ModesChecked, 2);
    const uint64 Hash = Session->GetCampaign()->StateHash();
    Map->SetSystemViewMode(EPaxSystemViewMode::TacticalOverview);
    Map->LeaveSystemView();
    TestEqual(TEXT("View mode and detail operations never change campaign authority"), Session->GetCampaign()->StateHash(), Hash);
    return true;
}

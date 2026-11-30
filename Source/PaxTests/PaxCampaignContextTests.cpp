#include "Misc/AutomationTest.h"
#include "PaxCampaignContext.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxCampaignObjectContextTest, "Pax.Campaign.Input.ObjectContext",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPaxCampaignObjectContextTest::RunTest(const FString& Parameters)
{
    FPaxCampaign Campaign;
    if (!Campaign.NewGame(FPaxCampaignSetup())) { AddError(TEXT("Campaign fixture failed")); return false; }
    auto& State = const_cast<FPaxCampaignState&>(Campaign.GetState());
    State.Ships[2].SystemId = State.Ships[3].SystemId = 1;
    Campaign.AdvanceTicks(1); // Actual battle detection and combat initialization.
    if (!TestTrue(TEXT("Real active battle exists"), !State.Battles.empty() && State.Battles[0].bActive)) { return false; }
    const int32 BattleId = State.Battles[0].Id;
    State.Ships[1].LocalX = 111; State.Ships[1].LocalY = 222;
    State.Ships[1].BattleX = -3100; State.Ships[1].BattleY = 1450;
    const uint64 Before = Campaign.StateHash();
    FPaxCampaignCommand Command;
    TestTrue(TEXT("Friendly object is resolved"), PaxCampaignContext::ResolveObjectOrder(Campaign, 0, {1}, BattleId, 2, 0, Command).Ok());
    TestTrue(TEXT("Friendly ship in tactical view becomes BattleMove"), Command.Kind == EPaxCampaignCommandKind::BattleMove);
    TestEqual(TEXT("The tactical waypoint uses rendered BattleX, not strategic LocalX"), Command.X, -3100);
    TestEqual(TEXT("The tactical waypoint uses rendered BattleY, not strategic LocalY"), Command.Y, 1450);
    TestTrue(TEXT("The real combat rules accept the friendly waypoint"), Campaign.CanCommand(Command).Ok());
    TestTrue(TEXT("Planet object is resolved"), PaxCampaignContext::ResolveObjectOrder(Campaign, 0, {1}, BattleId, 0, 11, Command).Ok());
    TestTrue(TEXT("Planet in tactical view becomes BattleMove"), Command.Kind == EPaxCampaignCommandKind::BattleMove);
    const auto Planet = Campaign.GetPlanetLocalPosition(11);
    TestEqual(TEXT("Planet waypoint uses authoritative orbit X"), Command.X, int32(FMath::RoundToInt(Planet.X)));
    TestEqual(TEXT("Planet waypoint uses authoritative orbit Y"), Command.Y, int32(FMath::RoundToInt(Planet.Y)));
    TestTrue(TEXT("The real combat rules accept the planetary waypoint"), Campaign.CanCommand(Command).Ok());
    PaxCampaignContext::ResolveObjectOrder(Campaign, 0, {1}, BattleId, 3, 0, Command);
    TestTrue(TEXT("Enemy remains an attack target"), Command.Kind == EPaxCampaignCommandKind::Attack && Command.TargetShipId == 3);
    TestTrue(TEXT("The real combat rules accept enemy attack"), Campaign.CanCommand(Command).Ok());
    TestEqual(TEXT("Resolving and validating context commands does not mutate authority"), Campaign.StateHash(), Before);
    FPaxCampaign Strategic;
    Strategic.NewGame(FPaxCampaignSetup());
    PaxCampaignContext::ResolveObjectOrder(Strategic, 0, {1}, 0, 0, 12, Command);
    TestTrue(TEXT("Outside battle, planet context retains orbital navigation"), Command.Kind == EPaxCampaignCommandKind::Navigate && Command.PlanetId == 12);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxCampaignMovementPlaneTest, "Pax.Campaign.Input.CursorWaypoint",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPaxCampaignMovementPlaneTest::RunTest(const FString& Parameters)
{
    const FVector Origin(100, -300, 10000), Direction(.4, .2, -1);
    FVector Point;
    TestTrue(TEXT("Perspective cursor ray intersects the ship flight plane"), PaxCampaignContext::IntersectMovementPlane(Origin, Direction, FTransform::Identity, false, 1400, Point));
    TestTrue(TEXT("System waypoint stays directly under the cursor at the rendered height"), Point.Equals(FVector(3540, 1420, 1400), .001));
    TestTrue(TEXT("Battle cursor ray intersects its existing tactical plane"), PaxCampaignContext::IntersectMovementPlane(Origin, Direction, FTransform::Identity, true, 1400, Point));
    TestTrue(TEXT("Battle plane remains at 2000"), Point.Equals(FVector(3300, 1300, 2000), .001));
    const FTransform Map(FRotator(0, 37, 0), FVector(500, 700, 100), FVector(2));
    TestTrue(TEXT("Transformed map supports the same local cursor ray"), PaxCampaignContext::IntersectMovementPlane(Map.TransformPosition(Origin), Map.TransformVector(Direction), Map, false, 1400, Point));
    TestTrue(TEXT("Map translation, rotation and scale preserve the waypoint"), Point.Equals(Map.TransformPosition(FVector(3540, 1420, 1400)), .001));
    TestFalse(TEXT("Parallel rays cannot invent an order"), PaxCampaignContext::IntersectMovementPlane(Origin, FVector::ForwardVector, FTransform::Identity, false, 1400, Point));
    return true;
}

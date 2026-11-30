#include "Misc/AutomationTest.h"
#include "Tests/AutomationEditorCommon.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/SceneComponent.h"
#include "Engine/GameInstance.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "PaxCampaignSubsystem.h"
#include "PaxCampaignVisualsActor.h"
#include "PaxRigidDebrisPool.h"
#include "PaxShipVisualComponent.h"
#include "UObject/StrongObjectPtr.h"

namespace
{
    struct FCombatFeedbackBudgetFixture
    {
        TStrongObjectPtr<UGameInstance> Instance{NewObject<UGameInstance>(GetTransientPackage())};
        TStrongObjectPtr<UPaxCampaignSubsystem> Session{NewObject<UPaxCampaignSubsystem>(Instance.Get())};
        TWeakObjectPtr<APaxCampaignVisualsActor> Visuals;
        int32 SelectedBattleId = 0, OffscreenBattleId = 0;

        ~FCombatFeedbackBudgetFixture()
        {
            if (auto* Actor = Visuals.Get()) { Actor->BindCampaign(nullptr, nullptr); Actor->Destroy(); }
        }

        bool Command(FAutomationTestBase& Test, const FPaxCampaignCommand& Input, int32 Owner = 0)
        {
            const auto Result = Session->ApplyAuthorityCommand(Input, Owner);
            if (!Result) { Test.AddError(UTF8_TO_TCHAR(Result.Message.c_str())); }
            return Result.Ok();
        }

        bool Initialize(FAutomationTestBase& Test, bool bTwoBattles)
        {
            UWorld* World = FAutomationEditorCommonUtils::CreateNewMap();
            if (!World) { Test.AddError(TEXT("Combat feedback budget fixture world is missing")); return false; }
            FPaxCampaignSetup Setup;
            // Feedback1 is independently opt-in, including on the small classic
            // catalog. The same real renderer consumes its Format-5 records.
            Setup.CombatFeedbackVersion = 1;
            if (!Session->NewCampaign(Setup)) { Test.AddError(Session->GetLastError()); return false; }
            Session->SetAutoPauseMaskForTesting(0);
            if (!Session->SetEmpireAIForTesting(1, false)) { return false; }
            auto& Domain = *const_cast<FPaxCampaign*>(Session->GetCampaign());
            auto& State = const_cast<FPaxCampaignState&>(Domain.GetState());
            // Arrange only starting fleets, using the two real starter designs.
            // Production detection, reports, commands and movement run below.
            State.Ships.clear(); State.Jobs.clear(); State.Fleets.clear();
            for (int32 Pair = 0; Pair < (bTwoBattles ? 2 : 1); ++Pair)
            {
                for (int32 Owner = 0; Owner != 2; ++Owner)
                {
                    FPaxCampaignShip Ship;
                    Ship.Id = Pair * 2 + Owner + 1; Ship.OwnerEmpireId = Owner;
                    Ship.SystemId = Pair + 1; Ship.DesignId = Owner == 0 ? 1 : 3;
                    Ship.DesignRevision = 1;
                    const auto* Design = Domain.FindDesign(Ship.DesignId, Ship.DesignRevision);
                    if (!Design) { Test.AddError(TEXT("Canonical starter design is missing")); return false; }
                    Ship.Hull = Ship.MaxHull = Domain.GetDesignHull(*Design);
                    Ship.Shield = Ship.MaxShield = Domain.GetDesignShield(*Design);
                    State.Ships.push_back(Ship);
                }
            }
            State.NextShipId = bTwoBattles ? 5 : 3;
            Session->AdvanceForTesting(.25);
            if (!Test.TestEqual(TEXT("Production detection creates the requested hostile battles"),
                static_cast<int32>(State.Battles.size()), bTwoBattles ? 2 : 1)) { return false; }
            SelectedBattleId = Domain.FindShip(1)->BattleId;
            OffscreenBattleId = bTwoBattles ? Domain.FindShip(3)->BattleId : 0;
            if (!Test.TestTrue(TEXT("Initial out-of-range detection has no recorded weapon discharge"),
                Domain.GetCombatShotJournal().empty())) { return false; }
            for (auto& Ship : State.Ships)
            {
                Ship.BattleX = Ship.OwnerEmpireId == 0 ? -1000 : 1000;
                Ship.BattleY = 0;
                // Keep the movement test free of destruction; the renderer
                // still sees actual targets and real authoritative movement.
                Ship.CooldownTicks = 1000;
            }
            for (int32 Id = 1; Id < State.NextShipId; ++Id)
            {
                // Commands may replace the domain's vector storage; keep an
                // input copy instead of iterating across command mutations.
                const FPaxCampaignShip Ship = *Domain.FindShip(Id);
                FPaxCampaignCommand Target;
                Target.Kind = EPaxCampaignCommandKind::Target; Target.ShipId = Ship.Id;
                Target.TargetShipId = Ship.OwnerEmpireId == 0 ? Ship.Id + 1 : Ship.Id - 1;
                if (!Command(Test, Target, Ship.OwnerEmpireId)) { return false; }
                FPaxCampaignCommand Hold;
                Hold.Kind = EPaxCampaignCommandKind::BattleMove; Hold.ShipId = Ship.Id;
                Hold.X = Ship.BattleX; Hold.Y = Ship.BattleY;
                if (!Command(Test, Hold, Ship.OwnerEmpireId)) { return false; }
            }
            Visuals = World->SpawnActor<APaxCampaignVisualsActor>();
            if (!Visuals.IsValid()) { Test.AddError(TEXT("Actual campaign renderer could not spawn")); return false; }
            Visuals->BindCampaign(Session.Get(), nullptr);
            Visuals->SetBattleView(SelectedBattleId);
            return Test.TestTrue(TEXT("Actual selected-battle ship assembly is available"), ShipVisual(1) != nullptr);
        }

        UPaxShipVisualComponent* ShipVisual(int32 Id) const
        {
            TArray<UPaxShipVisualComponent*> Components; Visuals->GetComponents(Components);
            for (auto* Component : Components)
            {
                if (Component && !Component->GetMeshes().IsEmpty()
                    && Visuals->GetShipIdForComponent(Component->GetMeshes()[0]) == Id) { return Component; }
            }
            return nullptr;
        }
    };
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxRigidDebrisPoolTest, "Pax.Combat.Visual.SharedDebrisPool",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FPaxRigidDebrisPoolTest::RunTest(const FString&)
{
    UWorld* World = FAutomationEditorCommonUtils::CreateNewMap();
    auto* Owner = World ? World->SpawnActor<APaxCampaignVisualsActor>() : nullptr;
    auto* Mesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
    auto* VariantMeshA = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere"));
    auto* VariantMeshB = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
    if (!TestNotNull(TEXT("A real render owner exists"), Owner)
        || !TestNotNull(TEXT("An engine mesh exercises the pool without optional assets"), Mesh)
        || !TestNotNull(TEXT("A second built-in mesh stands in for a second faction fragment"), VariantMeshA)
        || !TestNotNull(TEXT("A third built-in mesh stands in for a third faction fragment"), VariantMeshB)) { return false; }
    FPaxRigidDebrisPool Pool;
    auto* Terran = Pool.SetFactionMesh(*Owner, 0, Mesh);
    auto* TerranVariantA = Pool.SetFactionMeshVariant(*Owner, 0, VariantMeshA, 1);
    auto* TerranVariantB = Pool.SetFactionMeshVariant(*Owner, 0, VariantMeshB, 2);
    auto* Organic = Pool.SetFactionMesh(*Owner, 1, Mesh);
    if (!TestNotNull(TEXT("The two factions use distinct instance pools"), Terran)
        || !TestNotNull(TEXT("A faction can render its second fragment shape"), TerranVariantA)
        || !TestNotNull(TEXT("A faction can render its third fragment shape"), TerranVariantB)
        || !TestNotNull(TEXT("The organic pool exists"), Organic)) { return false; }
    TestTrue(TEXT("Faction and fragment-variant components are independent"),
        Terran != Organic && Terran != TerranVariantA && TerranVariantA != TerranVariantB);
    TestEqual(TEXT("Debris has no collision"), Terran->GetCollisionEnabled(), ECollisionEnabled::NoCollision);
    TestTrue(TEXT("Missing faction meshes preserve the fallback path"), !Pool.Burst(2, FVector::ZeroVector, 200., 1));
    TestTrue(TEXT("A real debris burst fills its faction pool"), Pool.Burst(0, FVector::ZeroVector, 200., 2));
    TestEqual(TEXT("A burst deterministically fills the first shard mesh"), Terran->GetInstanceCount(), 2);
    TestEqual(TEXT("A burst deterministically fills the second shard mesh"), TerranVariantA->GetInstanceCount(), 2);
    TestEqual(TEXT("A burst deterministically fills the third shard mesh"), TerranVariantB->GetInstanceCount(), 2);
    FTransform Before, After;
    TestTrue(TEXT("Read the first fragment transform"), Terran->GetInstanceTransform(0, Before, true));
    Pool.Advance(.16f);
    TestTrue(TEXT("Read the evolved fragment transform"), Terran->GetInstanceTransform(0, After, true));
    TestFalse(TEXT("The fragment drifts"), Before.GetLocation().Equals(After.GetLocation(), .01));
    TestFalse(TEXT("The fragment tumbles"), Before.GetRotation().Equals(After.GetRotation(), .001));
    for (int32 Index = 0; Index < 20; ++Index) { Pool.Burst(Index % 2, FVector(0., 20. * Index, 0.), 200., Index + 3); }
    TestEqual(TEXT("Two factions and their shard variants share the same per-platform cap"), Pool.NumActive(), FPaxRigidDebrisPool::Capacity);
    TestEqual(TEXT("The cap also bounds resident instances across every variant"),
        Terran->GetInstanceCount() + TerranVariantA->GetInstanceCount() + TerranVariantB->GetInstanceCount()
            + Organic->GetInstanceCount(), FPaxRigidDebrisPool::Capacity);
    Pool.Advance(2.f);
    TestEqual(TEXT("Expired debris releases every active slot"), Pool.NumActive(), 0);
    TestTrue(TEXT("Expired lanes can be used for a different faction"), Pool.Burst(1, FVector::ZeroVector, 200., 42));
    Pool.Clear();
    TestEqual(TEXT("A generation change clears every faction and variant mesh"),
        Terran->GetInstanceCount() + TerranVariantA->GetInstanceCount() + TerranVariantB->GetInstanceCount()
            + Organic->GetInstanceCount(), 0);
    TestTrue(TEXT("The pool accepts a directional ship-break impulse"),
        Pool.Burst(0, FVector::ZeroVector, 200., 81, 6, FVector::ForwardVector));
    FVector DebrisCentroid=FVector::ZeroVector;
    for (auto* Variant : {Terran, TerranVariantA, TerranVariantB})
    {
        for (int32 Index=0;Index<Variant->GetInstanceCount();++Index)
        {
            FTransform Piece;
            TestTrue(TEXT("Read each directionally-emitted fragment"),Variant->GetInstanceTransform(Index,Piece,true));
            DebrisCentroid+=Piece.GetLocation();
        }
    }
    TestTrue(TEXT("A hit impulse pushes the average shard burst along the incoming shot direction"),
        DebrisCentroid.X/6. > 10.);
    Pool.Clear();
    Owner->Destroy();
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxFactionDebrisAssetsTest, "Pax.Combat.Visual.FactionDebrisAssets",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FPaxFactionDebrisAssetsTest::RunTest(const FString&)
{
    UWorld* World = FAutomationEditorCommonUtils::CreateNewMap();
    auto* Owner = World ? World->SpawnActor<AActor>() : nullptr;
    if (!TestNotNull(TEXT("Fragment owner"), Owner)) { return false; }
    auto* Root = NewObject<USceneComponent>(Owner);
    Owner->SetRootComponent(Root); Root->RegisterComponent();
    FPaxRigidDebrisPool Pool;
    Pool.LoadOptionalMeshes(*Owner);
    TArray<UInstancedStaticMeshComponent*> Components;
    Owner->GetComponents(Components);
    TestEqual(TEXT("All three real faction meshes and their two new variants load"), Components.Num(), 9);
    for (int32 Faction = 0; Faction < 3; ++Faction)
    {
        TestTrue(TEXT("Each faction can emit a real hull-break burst"),
            Pool.Burst(Faction, FVector(Faction*500.,0.,0.), 100., 42+Faction, 6));
        for (int32 Variant = 0; Variant < 3; ++Variant)
        {
            const FName Name = Variant == 0
                ? FName(*FString::Printf(TEXT("CombatDebrisFaction%d"), Faction))
                : FName(*FString::Printf(TEXT("CombatDebrisFaction%dVariant%d"), Faction, Variant));
            auto* const* Found = Components.FindByPredicate([Name](auto* Component) { return Component->GetFName() == Name; });
            if (!TestTrue(FString::Printf(TEXT("Actual fragment lane %s exists"),*Name.ToString()), Found != nullptr)) { continue; }
            auto* Component = *Found;
            UStaticMesh* Mesh = Component->GetStaticMesh();
            if (!TestNotNull(TEXT("Lane uses an imported mesh"), Mesh)) { continue; }
            TestTrue(TEXT("The lane uses a real Meshy asset"), Mesh->GetPathName().StartsWith(TEXT("/Game/Pax/Generated/Meshy/")));
            TestEqual(TEXT("Each real fragment has three detail levels"), Mesh->GetNumLODs(), 3);
            TestEqual(TEXT("A six-piece burst uses each of the three faction shapes twice"), Component->GetInstanceCount(), 2);
            FTransform Before, After;
            TestTrue(TEXT("Read real shard transform"), Component->GetInstanceTransform(0, Before, true));
            Pool.Advance(.02f);
            TestTrue(TEXT("Read animated real shard transform"), Component->GetInstanceTransform(0, After, true));
            TestFalse(TEXT("Real shards drift"), Before.GetLocation().Equals(After.GetLocation(), .001));
            TestFalse(TEXT("Real shards tumble"), Before.GetRotation().Equals(After.GetRotation(), .0001));
        }
    }
    Pool.Advance(2.f);
    TestEqual(TEXT("Real Meshy shards release the bounded shared pool"), Pool.NumActive(), 0);
    Owner->Destroy();
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxCombatFeedbackMovementFacingTest,
    "Pax.Campaign.Feedback.Visual.MovementFacing",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FPaxCombatFeedbackMovementFacingTest::RunTest(const FString&)
{
    FCombatFeedbackBudgetFixture Fixture;
    if (!Fixture.Initialize(*this, false)) { return false; }
    auto* Assembly = Fixture.ShipVisual(1);
    const auto& Domain = *Fixture.Session->GetCampaign();
    const auto* Source = Domain.FindShip(1);
    const int32 BeforeX = Source->BattleX, BeforeY = Source->BattleY;
    FPaxCampaignCommand Move;
    Move.Kind = EPaxCampaignCommandKind::BattleMove; Move.ShipId = 1;
    Move.X = BeforeX; Move.Y = BeforeY + 4000;
    if (!Fixture.Command(*this, Move)) { return false; }
    TestTrue(TEXT("A real lateral movement command retains the existing enemy target"),
        Domain.FindShip(1)->bManualBattleMove && Domain.FindShip(1)->TargetShipId == 2);
    Fixture.Session->AdvanceForTesting(.25);
    Source = Domain.FindShip(1);
    if (!TestTrue(TEXT("Authoritative manual movement is lateral to the still-selected enemy"),
        Source->BattleX == BeforeX && Source->BattleY > BeforeY && Source->TargetShipId == 2)) { return false; }
    const uint64 ManualHash = Domain.StateHash();
    Fixture.Visuals->AdvancePresentationForTesting(.25f);
    TestTrue(TEXT("The real hull turns toward its lateral movement despite retaining an enemy target"),
        FVector::DotProduct(Assembly->GetForwardVector().GetSafeNormal2D(), FVector(0., 1., 0.)) > .85);
    TestTrue(TEXT("Turning the visible hull does not alter authoritative manual movement"), ManualHash == Domain.StateHash());

    const int32 RetreatX = Source->BattleX, RetreatY = Source->BattleY;
    FPaxCampaignCommand Retreat;
    Retreat.Kind = EPaxCampaignCommandKind::Retreat; Retreat.ShipId = 1;
    if (!Fixture.Command(*this, Retreat)) { return false; }
    Fixture.Session->AdvanceForTesting(.25);
    Source = Domain.FindShip(1);
    if (!TestTrue(TEXT("Authoritative retreat moves away while the same enemy remains targeted"),
        Source->bRetreating && Source->BattleX < RetreatX && Source->BattleY == RetreatY && Source->TargetShipId == 2)) { return false; }
    const uint64 RetreatHash = Domain.StateHash();
    Fixture.Visuals->AdvancePresentationForTesting(.25f);
    TestTrue(TEXT("The real hull faces its actual retreat rather than the retained enemy target"),
        FVector::DotProduct(Assembly->GetForwardVector().GetSafeNormal2D(), FVector(-1., 0., 0.)) > .85);
    TestTrue(TEXT("Visible retreat orientation does not alter authoritative gameplay"), RetreatHash == Domain.StateHash());
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxCombatFeedbackSelectedBattleBudgetTest,
    "Pax.Campaign.Feedback.Visual.SelectedBattleBudget",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FPaxCombatFeedbackSelectedBattleBudgetTest::RunTest(const FString&)
{
    FCombatFeedbackBudgetFixture Fixture;
    if (!Fixture.Initialize(*this, true)) { return false; }
    FBox SelectedRegion, TargetRegion;
    if (!Fixture.Visuals->GetShipWorldBounds(1, SelectedRegion)
        || !Fixture.Visuals->GetShipWorldBounds(2, TargetRegion)) { AddError(TEXT("Selected participant bounds are missing")); return false; }
    SelectedRegion += TargetRegion;
    SelectedRegion = SelectedRegion.ExpandBy(1000.);

    // This is an explicitly arranged renderer/transport boundary fixture, not
    // simulated weapon fire: one selected-battle miss is followed by 201 fresh
    // offscreen misses. The full producer payload, aggregates and physical ring
    // are accepted by the real Format-5 deserializer before presentation.
    FPaxCampaign TransportFixture = *Fixture.Session->GetCampaign();
    auto& TransportState = const_cast<FPaxCampaignState&>(TransportFixture.GetState());
    ++TransportState.Tick;
    TransportState.CombatShotJournal.clear();
    for (int32 Index = 0; Index != 202; ++Index)
    {
        const bool bSelected = Index == 0;
        const auto* Source = TransportFixture.FindShip(bSelected ? 1 : 3);
        const auto* Target = TransportFixture.FindShip(bSelected ? 2 : 4);
        FPaxCampaignShotRecord Shot;
        Shot.Sequence = Index + 1; Shot.FireTick = TransportState.Tick;
        Shot.BattleId = bSelected ? Fixture.SelectedBattleId : Fixture.OffscreenBattleId;
        Shot.SourceShipId = Source->Id; Shot.SourceEmpireId = Source->OwnerEmpireId;
        Shot.TargetShipId = Target->Id; Shot.TargetEmpireId = Target->OwnerEmpireId;
        Shot.WeaponModuleId = 1; Shot.SlotIndex = 0; Shot.SalvoIndex = 0;
        Shot.SourceX = Source->BattleX; Shot.SourceY = Source->BattleY;
        Shot.TargetX = Target->BattleX; Shot.TargetY = Target->BattleY;
        TransportState.CombatShotJournal.push_back(Shot);
    }
    TransportState.NextCombatShotSequence = 203;
    TransportState.CombatShotWriteIndex = 202;
    for (auto& Report : TransportState.ActiveBattleReports)
    {
        for (auto& Side : Report.Sides)
        {
            if (Side.EmpireId != 0) { continue; }
            Side.Shots = Side.Misses = Report.BattleId == Fixture.SelectedBattleId ? 1 : 201;
        }
    }
    FPaxCampaign AcceptedTransport;
    const auto Accepted = FPaxCampaign::Deserialize(TransportFixture.Serialize(), AcceptedTransport);
    if (!TestTrue(TEXT("The arranged complete two-battle transport fixture passes actual Format-5 validation"), Accepted.Ok()))
    { AddError(UTF8_TO_TCHAR(Accepted.Message.c_str())); return false; }
    auto& Domain = *const_cast<FPaxCampaign*>(Fixture.Session->GetCampaign());
    // Preserve the existing consumer cursor, as for a later same-generation
    // snapshot. Rebinding would intentionally prime past all existing records.
    Domain = MoveTemp(AcceptedTransport);
    const uint64 Hash = Domain.StateHash();
    Fixture.Visuals->RefreshState();
    int32 StoredInstances = 0, VisibleSelectedEffects = 0;
    TArray<UInstancedStaticMeshComponent*> Pools; Fixture.Visuals->GetComponents(Pools);
    for (auto* Pool : Pools)
    {
        if (!Pool || Pool->GetFName() == FName(TEXT("SelectedShipMarkers"))
            || Pool->GetFName() == FName(TEXT("ActualOrderMarkers"))) { continue; }
        StoredInstances += Pool->GetInstanceCount();
        for (int32 Index = 0; Index < Pool->GetInstanceCount(); ++Index)
        {
            FTransform Transform;
            if (Pool->GetInstanceTransform(Index, Transform, true) && !Transform.GetScale3D().IsNearlyZero()
                && SelectedRegion.IsInsideOrOn(Transform.GetLocation())) { ++VisibleSelectedEffects; }
        }
    }
    TestTrue(TEXT("More than 200 later offscreen records cannot suppress the selected battle's real pooled shot presentation"),
        VisibleSelectedEffects > 0 && Fixture.Visuals->GetEffectCount() > 0);
    TestTrue(TEXT("All actual family instances together remain within the global 200-slot effect budget"),
        StoredInstances <= APaxCampaignVisualsActor::EffectCapacity
        && Fixture.Visuals->GetEffectCount() <= APaxCampaignVisualsActor::EffectCapacity);
    TestTrue(TEXT("Rendering the accepted transport snapshot preserves its authoritative state"), Hash == Domain.StateHash());
    return true;
}

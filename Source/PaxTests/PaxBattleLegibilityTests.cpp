#include "Misc/AutomationTest.h"
#include "Algo/Reverse.h"
#include "Tests/AutomationEditorCommon.h"
#include "Camera/CameraComponent.h"
#include "Camera/CameraTypes.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/GameInstance.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "PaxCampaignSubsystem.h"
#include "PaxCampaignVisualsActor.h"
#include "PaxBattleScreenLayout.h"
#include "PaxShipVisualComponent.h"
#include "SceneView.h"
#include "UObject/StrongObjectPtr.h"

namespace
{
    bool GrantBattlePresentationTech(FAutomationTestBase& Test, FPaxCampaign& Domain, const char* Key)
    {
        const auto* Tech = FPaxResearchCatalog::TechByKey(Key);
        if (!Tech) { Test.AddError(FString::Printf(TEXT("Missing battle presentation fixture tech: %s"), UTF8_TO_TCHAR(Key))); return false; }
        if (Domain.HasTech(0, Tech->Id)) { return true; }
        for (int32 Id : Tech->Prerequisites)
        {
            const auto* Prerequisite = FPaxResearchCatalog::Tech(Id);
            if (!Prerequisite || !GrantBattlePresentationTech(Test, Domain, Prerequisite->Key.c_str())) { return false; }
        }
        const_cast<FPaxCampaignState&>(Domain.GetState()).Empires[0].CompletedTechIds.push_back(Tech->Id);
        Domain.InvalidateDerivedStats();
        return true;
    }

    struct FBattleLegibilityFixture
    {
        TStrongObjectPtr<UGameInstance> Instance{NewObject<UGameInstance>(GetTransientPackage())};
        TStrongObjectPtr<UPaxCampaignSubsystem> Session{NewObject<UPaxCampaignSubsystem>(Instance.Get())};
        TWeakObjectPtr<APaxCampaignVisualsActor> Visuals;
        int32 SourceShipId = 0, BattleId = 0;

        ~FBattleLegibilityFixture()
        {
            if (auto* Actor = Visuals.Get()) { Actor->BindCampaign(nullptr, nullptr); Actor->Destroy(); }
        }

        bool Tick(FAutomationTestBase& Test)
        {
            const uint64 Before = Session->GetCampaign()->GetState().Tick;
            Session->SetUserPaused(false);
            Session->AdvanceForTesting(FPaxCampaign::TickSeconds);
            Session->SetUserPaused(true);
            return Test.TestEqual(TEXT("Fixture advances exactly one actual simulation tick"),
                Session->GetCampaign()->GetState().Tick, Before + 1);
        }

        bool Command(FAutomationTestBase& Test, const FPaxCampaignCommand& Command)
        {
            const auto Result = Session->ApplyAuthorityCommand(Command, 0);
            if (!Result) { Test.AddError(UTF8_TO_TCHAR(Result.Message.c_str())); }
            return bool(Result);
        }

        bool Initialize(FAutomationTestBase& Test, int32 RacePreset, bool bEscort = false)
        {
            UWorld* World = FAutomationEditorCommonUtils::CreateNewMap();
            if (!World) { Test.AddError(TEXT("Battle legibility world is missing")); return false; }
            const auto* Race = FPaxCampaignCatalog::RacePreset(RacePreset);
            if (!Race) { Test.AddError(TEXT("Canonical expanded race is missing")); return false; }
            FPaxCampaignSetup Setup;
            Setup.Seed = 42; Setup.SystemCount = 8; Setup.PlayerRace = *Race;
            Setup.bExpandedCatalog = true; Setup.PhysicalWorldVersion = 1; Setup.CombatFeedbackVersion = 1;
            Setup.EscortVersion = bEscort ? 1 : 0;
            Setup.FreeTravelVersion = Setup.RangeTacticsVersion = Setup.EscortVersion;
            if (!Session->NewCampaign(Setup)) { Test.AddError(Session->GetLastError()); return false; }
            Session->SetAutoPauseMaskForTesting(0);
            if (!Session->SetEmpireAIForTesting(0, false) || !Session->SetEmpireAIForTesting(1, false))
            { Test.AddError(TEXT("Fixture cannot disable empire AI")); return false; }
            Session->SetUserPaused(true);
            const auto& Domain = *Session->GetCampaign();
            for (const auto& Ship : Domain.GetState().Ships)
            {
                const auto* Design = Domain.FindDesign(Ship.DesignId, Ship.DesignRevision);
                if (Ship.OwnerEmpireId == 0 && Ship.Hull > 0 && Design
                    && Domain.GetDesignWeaponProfile(*Design).WeaponCount > 0)
                { SourceShipId = Ship.Id; break; }
            }
            int32 Destination = 0;
            for (const auto& Planet : Domain.GetState().Planets)
            { if (Planet.OwnerEmpireId == 1) { Destination = Planet.SystemId; break; } }
            if (!SourceShipId || !Destination)
            { Test.AddError(TEXT("Actual new campaign lacks armed source or hostile home")); return false; }

            // This is the command-only encounter used by PaxPresentationCapture:
            // no ships, technology, battle positions, damage or shots are injected.
            for (int32 Step = 0; Step < 16000; ++Step)
            {
                const auto* Ship = Domain.FindShip(SourceShipId);
                if (!Ship || Ship->Hull <= 0) { Test.AddError(TEXT("Real source was lost during travel")); return false; }
                if (Ship->BattleId) { BattleId = Ship->BattleId; break; }
                if (!Ship->TransitTicks)
                {
                    if (Ship->SystemId == Destination)
                    { Test.AddError(TEXT("Arrival failed to create a real hostile encounter")); return false; }
                    TArray<int32> Queue{Ship->SystemId}; TMap<int32, int32> Parent;
                    Parent.Add(Ship->SystemId, Ship->SystemId);
                    for (int32 Index = 0; Index < Queue.Num() && !Parent.Contains(Destination); ++Index)
                    {
                        for (int32 Neighbor : Domain.GetNeighborSystemIds(Queue[Index]))
                        { if (!Parent.Contains(Neighbor)) { Parent.Add(Neighbor, Queue[Index]); Queue.Add(Neighbor); } }
                    }
                    if (!Parent.Contains(Destination)) { Test.AddError(TEXT("No real neighbor route exists")); return false; }
                    int32 Next = Destination;
                    while (Parent[Next] != Ship->SystemId) { Next = Parent[Next]; }
                    FPaxCampaignCommand Move;
                    Move.Kind = EPaxCampaignCommandKind::Move; Move.ShipId = SourceShipId; Move.DestinationSystemId = Next;
                    if (!Command(Test, Move)) { return false; }
                }
                if (!Tick(Test)) { return false; }
            }
            const auto* Battle = Domain.FindBattle(BattleId);
            if (!Test.TestTrue(TEXT("Production travel and detection create an active real battle"), Battle && Battle->bActive)
                || !Test.TestTrue(TEXT("Command-only encounter retains a valid authoritative state"), Domain.ValidateState().Ok()))
            { return false; }
            const uint64 AuthorityHash = Domain.StateHash();
            Visuals = World->SpawnActor<APaxCampaignVisualsActor>();
            if (!Visuals.IsValid()) { Test.AddError(TEXT("Actual campaign renderer cannot spawn")); return false; }
            // The renderer's established null-map battle path isolates the
            // combat framing contract from unrelated system/planet rendering.
            Visuals->BindCampaign(Session.Get(), nullptr);
            Visuals->SetBattleView(BattleId);
            return Test.TestEqual(TEXT("Selecting default battle framing preserves authoritativeStateHash"),
                Domain.StateHash(), AuthorityHash);
        }

        UPaxShipVisualComponent* SourceAssembly() const
        {
            TArray<UPaxShipVisualComponent*> Assemblies; Visuals->GetComponents(Assemblies);
            for (auto* Assembly : Assemblies)
            {
                if (Assembly && !Assembly->GetMeshes().IsEmpty()
                    && Visuals->GetShipIdForComponent(Assembly->GetMeshes()[0]) == SourceShipId) { return Assembly; }
            }
            return nullptr;
        }

        bool CheckFraming(FAutomationTestBase& Test, const TCHAR* Phase)
        {
            const auto& Domain = *Session->GetCampaign();
            const auto* Ship = Domain.FindShip(SourceShipId);
            const auto* Design = Ship ? Domain.FindDesign(Ship->DesignId, Ship->DesignRevision) : nullptr;
            auto* Assembly = SourceAssembly(); auto* Camera = Visuals->GetBattleCamera();
            if (!Test.TestTrue(TEXT("Representative is an actual living armed battle participant"),
                    Ship && Ship->Hull > 0 && Ship->BattleId == BattleId && Design
                    && Domain.GetDesignWeaponProfile(*Design).WeaponCount > 0)
                || !Test.TestTrue(TEXT("Actual participant assembly and battle camera are active"),
                    Assembly && Assembly->IsVisible() && Camera && Camera->IsActive())) { return false; }
            const uint64 AuthorityHash = Domain.StateHash();
            bool bReadable = true;
            for (const FIntPoint Resolution : {FIntPoint(1280, 720), FIntPoint(1920, 1080)})
            {
                FMinimalViewInfo View; Camera->GetCameraView(0.f, View);
                View.AspectRatio = float(Resolution.X) / float(Resolution.Y);
                FMatrix ViewMatrix, ProjectionMatrix, ViewProjection;
                UGameplayStatics::CalculateViewProjectionMatricesFromMinimalView(View, TOptional<FMatrix>(),
                    ViewMatrix, ProjectionMatrix, ViewProjection);
                const FIntRect ViewRect(0, 0, Resolution.X, Resolution.Y);
                FBox2D ScreenBounds(ForceInit); int32 MeshCount = 0; bool bInside = true;
                for (UStaticMeshComponent* Mesh : Assembly->GetMeshes())
                {
                    if (!Mesh || !Mesh->IsRegistered() || !Mesh->IsVisible() || !Mesh->GetStaticMesh()) { continue; }
                    ++MeshCount;
                    // Inspect the actual registered render components, not a
                    // surrogate hull tier, desired display size or camera distance.
                    const FBox Bounds = Mesh->Bounds.GetBox();
                    for (int32 Corner = 0; Corner != 8; ++Corner)
                    {
                        const FVector Point((Corner & 1) ? Bounds.Max.X : Bounds.Min.X,
                            (Corner & 2) ? Bounds.Max.Y : Bounds.Min.Y, (Corner & 4) ? Bounds.Max.Z : Bounds.Min.Z);
                        FVector2D Pixel;
                        if (!FSceneView::ProjectWorldToScreen(Point, ViewRect, ViewProjection, Pixel))
                        { bInside = false; continue; }
                        ScreenBounds += Pixel;
                        bInside &= Pixel.X >= 0. && Pixel.X <= Resolution.X && Pixel.Y >= 0. && Pixel.Y <= Resolution.Y;
                    }
                }
                const double Pixels = ScreenBounds.bIsValid ? ScreenBounds.GetSize().GetMax() : 0.;
                Test.AddInfo(FString::Printf(TEXT("%s race=%d ship=%d tick=%llu viewport=%dx%d realMeshExtent=%.3fpx FOV=%.3f"),
                    Phase, Domain.GetState().Setup.PlayerRace.PresetId, SourceShipId, Domain.GetState().Tick,
                    Resolution.X, Resolution.Y, Pixels, View.FOV));
                bReadable &= Test.TestTrue(FString::Printf(TEXT("%s at %dx%d: actual armed ship is fully framed and at least 20 pixels across (actual %.3f)"),
                    Phase, Resolution.X, Resolution.Y, Pixels), MeshCount > 0 && bInside && Pixels >= 20.);
            }
            Test.TestEqual(TEXT("Camera and bounds inspection preserves authoritativeStateHash"), Domain.StateHash(), AuthorityHash);
            return bReadable;
        }
    };
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxBattleScreenSeparationTest,
    "Pax.Campaign.Battle.Legibility.ScreenSeparation",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FPaxBattleScreenSeparationTest::RunTest(const FString&)
{
    TArray<PaxBattleScreenLayout::FShipBounds> Inputs;
    for (int32 Id = 1; Id <= 32; ++Id)
    {
        Inputs.Add({Id, FBox2D(FVector2D((Id % 4) * 10., (Id % 3) * 10.),
            FVector2D((Id % 4) * 10. + 45., (Id % 3) * 10. + 32.))});
    }
    TMap<int32, double> Offsets;
    PaxBattleScreenLayout::Separate(Inputs, Offsets);
    if (!TestEqual(TEXT("Every visible hull receives a placement"), Offsets.Num(), Inputs.Num())) { return false; }
    for (int32 A = 0; A < Inputs.Num(); ++A) for (int32 B = A + 1; B < Inputs.Num(); ++B)
    {
        const FBox2D& X = Inputs[A].Bounds; const FBox2D& Y = Inputs[B].Bounds;
        const double AX = Offsets.FindChecked(Inputs[A].ShipId), BX = Offsets.FindChecked(Inputs[B].ShipId);
        const bool bSeparate = X.Max.X + AX <= Y.Min.X + BX || Y.Max.X + BX <= X.Min.X + AX
            || X.Max.Y <= Y.Min.Y || Y.Max.Y <= X.Min.Y;
        TestTrue(TEXT("Projected hull bounds never overlap in a crowded formation"), bSeparate);
    }
    Algo::Reverse(Inputs);
    TMap<int32, double> Reordered;
    PaxBattleScreenLayout::Separate(Inputs, Reordered);
    for (const auto& Pair : Offsets)
    { TestTrue(TEXT("Ship order cannot change the visual layout"), FMath::IsNearlyEqual(Pair.Value, Reordered.FindChecked(Pair.Key))); }

    FBattleLegibilityFixture Fixture;
    if (!Fixture.Initialize(*this, 2)) { return false; }
    auto& Domain = *Fixture.Session->GetCampaign();
    auto& State = const_cast<FPaxCampaignState&>(Domain.GetState());
    const auto* Battle = Domain.FindBattle(Fixture.BattleId);
    if (!TestTrue(TEXT("The real battle contains two live hulls"), Battle && Battle->ShipIds.size() >= 2)) { return false; }
    const int32 FirstId = Battle->ShipIds[0], SecondId = Battle->ShipIds[1];
    for (auto& Ship : State.Ships)
    {
        if (Ship.Id == FirstId || Ship.Id == SecondId) { Ship.BattleX = 0; Ship.BattleY = 0; }
    }
    const uint64 Before = Domain.StateHash();
    Fixture.Visuals->RefreshState();
    Fixture.Visuals->SettleBattleCameraForTesting();
    Fixture.Visuals->RefreshState();
    auto CheckActualBounds = [&]()
    {
        FBox First, Second;
        if (!Fixture.Visuals->GetShipWorldBounds(FirstId, First) || !Fixture.Visuals->GetShipWorldBounds(SecondId, Second)) { return false; }
        FMinimalViewInfo View; Fixture.Visuals->GetBattleCamera()->GetCameraView(0.f, View);
        View.AspectRatio = 1920.f / 1080.f;
        FMatrix ViewMatrix, ProjectionMatrix, ViewProjection;
        UGameplayStatics::CalculateViewProjectionMatricesFromMinimalView(View, TOptional<FMatrix>(), ViewMatrix, ProjectionMatrix, ViewProjection);
        const FIntRect ViewRect(0, 0, 1920, 1080);
        auto Project = [&](const FBox& Box)
        {
            FBox2D Out(ForceInit);
            for (int32 Corner = 0; Corner < 8; ++Corner)
            {
                const FVector P((Corner & 1) ? Box.Max.X : Box.Min.X, (Corner & 2) ? Box.Max.Y : Box.Min.Y,
                    (Corner & 4) ? Box.Max.Z : Box.Min.Z);
                FVector2D Pixel;
                if (FSceneView::ProjectWorldToScreen(P, ViewRect, ViewProjection, Pixel)) { Out += Pixel; }
            }
            return Out;
        };
        const FBox2D A = Project(First), B = Project(Second);
        return A.bIsValid && B.bIsValid && (A.Max.X <= B.Min.X || B.Max.X <= A.Min.X
            || A.Max.Y <= B.Min.Y || B.Max.Y <= A.Min.Y);
    };
    TestTrue(TEXT("Actual rendered hulls stay separated when authority positions coincide"), CheckActualBounds());
    Fixture.Visuals->OrbitBattle(80.f, 0.f);
    TestTrue(TEXT("Actual hulls stay separated after rotating the paused camera"), CheckActualBounds());
    TestEqual(TEXT("Separating visual hulls never changes simulation or saves"), Domain.StateHash(), Before);
    return true;
}

IMPLEMENT_COMPLEX_AUTOMATION_TEST(FPaxBattleDefaultExpandedFramingTest,
    "Pax.Campaign.Battle.Legibility.DefaultExpandedFraming",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
void FPaxBattleDefaultExpandedFramingTest::GetTests(TArray<FString>& Names, TArray<FString>& Commands) const
{
    Names.Add(TEXT("Industrial")); Commands.Add(TEXT("2"));
    Names.Add(TEXT("Organic")); Commands.Add(TEXT("3"));
    Names.Add(TEXT("Crystalline")); Commands.Add(TEXT("4"));
}
bool FPaxBattleDefaultExpandedFramingTest::RunTest(const FString& Parameters)
{
    FBattleLegibilityFixture Fixture;
    if (!Fixture.Initialize(*this, FCString::Atoi(*Parameters))) { return false; }
    Fixture.CheckFraming(*this, TEXT("Initial default battle view"));
    const auto& Domain = *Fixture.Session->GetCampaign();
    const uint64 BeforeShot = Domain.GetLastCombatShotSequence();
    FPaxCampaignCommand Tactic; Tactic.Kind = EPaxCampaignCommandKind::Tactic;
    Tactic.ShipId = Fixture.SourceShipId; Tactic.Tactic = EPaxCampaignTactic::Breakthrough;
    if (!Fixture.Command(*this, Tactic)) { return false; }
    bool bActualShot = false;
    for (int32 Step = 0; Step < 16000 && !bActualShot; ++Step)
    {
        if (!Fixture.Tick(*this)) { return false; }
        const auto* Battle = Domain.FindBattle(Fixture.BattleId);
        if (!Battle || !Battle->bActive) { AddError(TEXT("Encounter ended before a new real shot")); return false; }
        for (const auto& Shot : Domain.GetCombatShotJournal())
        { if (Shot.BattleId == Fixture.BattleId && Shot.Sequence > BeforeShot) { bActualShot = true; break; } }
    }
    if (!TestTrue(TEXT("The same real encounter produces a new authoritative shot"), bActualShot)) { return false; }
    Fixture.Visuals->RefreshState();
    Fixture.CheckFraming(*this, TEXT("Default battle view after first actual shot"));
    return true;
}

IMPLEMENT_COMPLEX_AUTOMATION_TEST(FPaxBattleFreeTravelOpeningFramingTest,
    "Pax.Campaign.Battle.Legibility.FreeTravelOpeningFraming",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
void FPaxBattleFreeTravelOpeningFramingTest::GetTests(TArray<FString>& Names,TArray<FString>& Commands) const
{
    Names.Add(TEXT("Industrial"));Commands.Add(TEXT("2"));
    Names.Add(TEXT("Organic"));Commands.Add(TEXT("3"));
    Names.Add(TEXT("Crystalline"));Commands.Add(TEXT("4"));
}
bool FPaxBattleFreeTravelOpeningFramingTest::RunTest(const FString& Parameters)
{
    FBattleLegibilityFixture Fixture;
    if(!Fixture.Initialize(*this,FCString::Atoi(*Parameters),true))return false;
    return Fixture.CheckFraming(*this,TEXT("Current free-travel opening battle camera"));
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxBattleRetreatedHullLeavesStageTest,
    "Pax.Campaign.Battle.Legibility.RetreatedHullLeavesStage",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FPaxBattleRetreatedHullLeavesStageTest::RunTest(const FString& Parameters)
{
    FBattleLegibilityFixture Fixture;
    if (!Fixture.Initialize(*this, 2)) { return false; }
    const auto& Domain = *Fixture.Session->GetCampaign();
    const auto* Source = Domain.FindShip(Fixture.SourceShipId);
    if (!TestNotNull(TEXT("Real attacking ship exists"), Source)) { return false; }

    int32 RetreatingShipId = 0, RemainingRetreatTicks = 0;
    for (const auto& Ship : Domain.GetState().Ships)
    {
        const auto* Design = Domain.FindDesign(Ship.DesignId, Ship.DesignRevision);
        const auto* Hull = Design ? FPaxCampaignCatalog::Hull(Design->HullId) : nullptr;
        if (Ship.Hull > 0 && Ship.BattleId == Fixture.BattleId
            && Ship.OwnerEmpireId != Source->OwnerEmpireId && Ship.bRetreating && Ship.RetreatTicks > 0
            && Hull && Hull->Role == "Zivil" && Domain.GetDesignWeaponProfile(*Design).WeaponCount == 0)
        { RetreatingShipId = Ship.Id; RemainingRetreatTicks = Ship.RetreatTicks; break; }
    }
    if (!TestTrue(TEXT("Real encounter contains a living unarmed enemy civilian already retreating"),
        RetreatingShipId > 0)) { return false; }

    // Resolve the real hull through the same picking lookup used by the battle
    // view, then retain every actual render component before it leaves.
    TArray<TWeakObjectPtr<UStaticMeshComponent>> RetreatingMeshes;
    TArray<UPaxShipVisualComponent*> Assemblies; Fixture.Visuals->GetComponents(Assemblies);
    for (auto* Assembly : Assemblies)
    {
        if (!Assembly || Assembly->GetMeshes().IsEmpty()
            || Fixture.Visuals->GetShipIdForComponent(Assembly->GetMeshes()[0]) != RetreatingShipId) { continue; }
        for (UStaticMeshComponent* Mesh : Assembly->GetMeshes()) { RetreatingMeshes.Add(Mesh); }
        break;
    }
    if (!TestTrue(TEXT("Retreating civilian has actual renderer meshes before departure"),
        !RetreatingMeshes.IsEmpty())) { return false; }
    for (const auto& Mesh : RetreatingMeshes)
    {
        if (!TestTrue(TEXT("Actual civilian mesh is registered and visible before departure"),
            Mesh.IsValid() && Mesh->IsRegistered() && Mesh->IsVisible())) { return false; }
    }

    bool bDeparted = false;
    for (int32 Step = 0; Step <= RemainingRetreatTicks && !bDeparted; ++Step)
    {
        if (!Fixture.Tick(*this)) { return false; }
        const auto* Ship = Domain.FindShip(RetreatingShipId);
        if (!TestTrue(TEXT("Real retreat preserves the living civilian"), Ship && Ship->Hull > 0)) { return false; }
        bDeparted = Ship->BattleId != Fixture.BattleId;
    }
    const auto* Battle = Domain.FindBattle(Fixture.BattleId);
    if (!TestTrue(TEXT("Civilian actually leaves while the selected battle remains active"),
        bDeparted && Battle && Battle->bActive)) { return false; }
    bool bHistoricalParticipant = false;
    for (int32 ShipId : Battle->ShipIds) { bHistoricalParticipant |= ShipId == RetreatingShipId; }
    TestTrue(TEXT("Historical battle participant list retains the departed civilian"), bHistoricalParticipant);

    const uint64 AuthorityHash = Domain.StateHash();
    // The actual pause notification must publish a committed departure even
    // when this tick generated no economy/domain notification and no later
    // unpaused actor tick is allowed to run.
    for (const auto& Mesh : RetreatingMeshes)
    {
        if (!TestTrue(TEXT("Original civilian mesh survives the pause boundary"), Mesh.IsValid())) { continue; }
        TestFalse(TEXT("Pausing immediately after actual retreat publishes the hidden hull"), Mesh->IsVisible());
        TestEqual(TEXT("Pause boundary removes the departed hull from picking"), Fixture.Visuals->GetShipIdForComponent(Mesh.Get()), 0);
        TestTrue(TEXT("Pause boundary disables departed hull collision"), Mesh->GetCollisionEnabled() == ECollisionEnabled::NoCollision);
    }
    Fixture.Visuals->RefreshState();
    for (const auto& Mesh : RetreatingMeshes)
    {
        if (!TestTrue(TEXT("Retreated civilian retains its real render component"), Mesh.IsValid())) { continue; }
        TestFalse(TEXT("Retreated civilian mesh leaves the selected battle stage"), Mesh->IsVisible());
        TestEqual(TEXT("Retreated civilian mesh cannot be picked in the old battle"),
            Fixture.Visuals->GetShipIdForComponent(Mesh.Get()), 0);
        TestTrue(TEXT("Retreated civilian mesh has no battle picking collision"),
            Mesh->GetCollisionEnabled() == ECollisionEnabled::NoCollision);
    }
    TestEqual(TEXT("Renderer refresh and departed hull inspection preserve authoritativeStateHash"),
        Domain.StateHash(), AuthorityHash);
    AddInfo(FString::Printf(TEXT("Real civilian ship=%d departed battle=%d at tick=%llu; checked %d original meshes"),
        RetreatingShipId, Fixture.BattleId, Domain.GetState().Tick, RetreatingMeshes.Num()));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxBattleExplicitAttackFocusMarkersTest,
    "Pax.Campaign.Battle.Legibility.ExplicitAttackFocusMarkers",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FPaxBattleExplicitAttackFocusMarkersTest::RunTest(const FString& Parameters)
{
    FBattleLegibilityFixture Fixture;
    if (!Fixture.Initialize(*this, 2)) { return false; }
    const auto& Domain = *Fixture.Session->GetCampaign();
    // Let production targeting acquire its first contact. Automatic fire control
    // alone must never look like an explicit player attack in the field.
    for (int32 Step = 0; Step < 8 && !Domain.FindShip(Fixture.SourceShipId)->TargetShipId; ++Step)
    { if (!Fixture.Tick(*this)) { return false; } }
    const auto* Source = Domain.FindShip(Fixture.SourceShipId);
    if (!TestTrue(TEXT("Production auto-targeting has an acquired contact without an explicit attack order"),
        Source && Source->Hull > 0 && Source->TargetShipId > 0
        && Source->OrderKind != EPaxCampaignOrderKind::Attack && Source->AttackTargetShipId == 0)) { return false; }
    const int32 EnemyId = Source->TargetShipId;
    const auto* Enemy = Domain.FindShip(EnemyId);
    if (!TestTrue(TEXT("The acquired enemy is alive and belongs to this actual hostile battle"),
        Enemy && Enemy->Hull > 0 && Enemy->BattleId == Fixture.BattleId
        && Domain.IsHostile(Source->OwnerEmpireId, Enemy->OwnerEmpireId))) { return false; }
    FVector EnemyWorld; FBox EnemyBounds;
    if (!TestTrue(TEXT("Targeting proof refers to the actual visible enemy hull"),
        Fixture.Visuals->GetShipWorldPosition(EnemyId, EnemyWorld)
        && Fixture.Visuals->GetShipWorldBounds(EnemyId, EnemyBounds))) { return false; }
    Fixture.Visuals->SetSelectedShips({Fixture.SourceShipId});

    UInstancedStaticMeshComponent* Focus = nullptr;
    TArray<UInstancedStaticMeshComponent*> Components; Fixture.Visuals->GetComponents(Components);
    for (auto* Component : Components)
    { if (Component && Component->GetFName() == FName(TEXT("BattleFocusMarkers"))) { Focus = Component; break; } }
    if (!TestNotNull(TEXT("The real battle renderer owns its BattleFocusMarkers instance component"), Focus)) { return false; }
    if (!TestTrue(TEXT("Focus brackets use real registered visible mesh geometry and cannot intercept ship picking"),
        Focus->IsRegistered() && Focus->IsVisible() && Focus->GetStaticMesh()
        && Focus->GetCollisionEnabled() == ECollisionEnabled::NoCollision)) { return false; }

    const auto CheckEmpty = [this, Focus](const TCHAR* Reason)
    { return TestEqual(Reason, Focus->GetInstanceCount(), 0); };
    const auto CheckOneEnemy = [this, &Fixture, Focus, EnemyId](const TCHAR* Reason)
    {
        if (!TestEqual(Reason, Focus->GetInstanceCount(), 8)) { return false; }
        FVector Target; FBox Bounds;
        if (!Fixture.Visuals->GetShipWorldPosition(EnemyId, Target)
            || !Fixture.Visuals->GetShipWorldBounds(EnemyId, Bounds))
        { AddError(TEXT("A focus bracket lost its real visible target hull")); return false; }
        TArray<FTransform> Segments;
        FVector Center = FVector::ZeroVector;
        for (int32 Index = 0; Index < Focus->GetInstanceCount(); ++Index)
        {
            FTransform Segment;
            if (!TestTrue(TEXT("Each focus segment is a live world-space mesh instance"),
                Focus->GetInstanceTransform(Index, Segment, true) && Segment.GetScale3D().GetAbsMin() > 0.)) { return false; }
            Segments.Add(Segment); Center += Segment.GetLocation();
        }
        Center /= Segments.Num();
        TestTrue(TEXT("Eight target segments are centered directly on the enemy in the battle plane"),
            FVector::DistSquared2D(Center, Target) < 1.);
        TestTrue(TEXT("Target brackets stay beside the actual hull rather than another vertical scene layer"),
            FMath::Abs(Center.Z - Bounds.GetCenter().Z) <= Bounds.GetExtent().Z + 120.);

        // A bracket is an L: two perpendicular segments share an endpoint.
        // Checking the actual instance geometry distinguishes four corner
        // brackets from an eight-sided ring or eight unrelated points.
        const double MeshHalfLength = Focus->GetStaticMesh()->GetBounds().BoxExtent.X;
        TSet<int32> Paired;
        for (int32 First = 0; First < Segments.Num(); ++First)
        {
            if (Paired.Contains(First)) { continue; }
            const FVector AxisA = Segments[First].GetUnitAxis(EAxis::X);
            const FVector HalfA = AxisA * MeshHalfLength * Segments[First].GetScale3D().X;
            const FVector EndsA[] = {Segments[First].GetLocation() - HalfA, Segments[First].GetLocation() + HalfA};
            int32 Partner = INDEX_NONE;
            for (int32 Second = First + 1; Second < Segments.Num(); ++Second)
            {
                if (Paired.Contains(Second)) { continue; }
                const FVector AxisB = Segments[Second].GetUnitAxis(EAxis::X);
                if (FMath::Abs(FVector::DotProduct(AxisA, AxisB)) > .01) { continue; }
                const FVector HalfB = AxisB * MeshHalfLength * Segments[Second].GetScale3D().X;
                const FVector EndsB[] = {Segments[Second].GetLocation() - HalfB, Segments[Second].GetLocation() + HalfB};
                for (const FVector& A : EndsA) for (const FVector& B : EndsB)
                { if (A.Equals(B, 2.)) { Partner = Second; } }
                if (Partner != INDEX_NONE) { break; }
            }
            if (!TestTrue(TEXT("Each target corner joins two perpendicular real mesh segments"), Partner != INDEX_NONE)) { return false; }
            Paired.Add(First); Paired.Add(Partner);
        }
        TestEqual(TEXT("One focused enemy is represented by exactly four complete corner brackets"), Paired.Num() / 2, 4);
        return true;
    };

    const uint64 AutomaticHash = Domain.StateHash();
    CheckEmpty(TEXT("An automatically acquired contact has no explicit attack focus marker"));
    TestEqual(TEXT("Automatic-contact marker inspection leaves authority unchanged"), Domain.StateHash(), AutomaticHash);
    FPaxCampaignCommand Attack; Attack.Kind = EPaxCampaignCommandKind::Attack;
    Attack.ShipId = Fixture.SourceShipId; Attack.TargetShipId = EnemyId;
    if (!Fixture.Command(*this, Attack)) { return false; }
    Source = Domain.FindShip(Fixture.SourceShipId);
    if (!TestTrue(TEXT("The actual attack command records both explicit and currently acquired enemy IDs"),
        Source && Source->OrderKind == EPaxCampaignOrderKind::Attack
        && Source->AttackTargetShipId == EnemyId && Source->TargetShipId == EnemyId)) { return false; }
    uint64 AuthorityHash = Domain.StateHash();
    Fixture.Visuals->RefreshState();
    CheckOneEnemy(TEXT("An explicit selected attack produces exactly eight segments around one enemy"));
    TestEqual(TEXT("Publishing an explicit attack focus preserves authoritativeStateHash"), Domain.StateHash(), AuthorityHash);

    // Renderer-boundary arrangement only: a second real starter assembly joins
    // this command-created battle. The subsequent atomic group attack is the
    // real authority command; this does not claim a second ship was built.
    auto& State = const_cast<FPaxCampaignState&>(Domain.GetState());
    FPaxCampaignShip Second = *Domain.FindShip(Fixture.SourceShipId);
    Second.Id = State.NextShipId++; Second.BattleY += 1600; Second.MoveTargetY = Second.BattleY;
    const int32 SecondId = Second.Id;
    State.Ships.push_back(Second);
    const_cast<FPaxCampaignBattle*>(Domain.FindBattle(Fixture.BattleId))->ShipIds.push_back(SecondId);
    Attack.ShipId = 0; Attack.ShipIds = {Fixture.SourceShipId, SecondId};
    if (!Fixture.Command(*this, Attack)) { return false; }
    AuthorityHash = Domain.StateHash();
    Fixture.Visuals->RefreshState(); Fixture.Visuals->SetSelectedShips({Fixture.SourceShipId, SecondId});
    FVector SecondWorld;
    TestTrue(TEXT("The second selected attacker has its actual visible starter hull"),
        Fixture.Visuals->GetShipWorldPosition(SecondId, SecondWorld));
    CheckOneEnemy(TEXT("Two selected explicit attackers share one eight-segment enemy focus"));
    Fixture.Visuals->SetSelectedShips({});
    CheckEmpty(TEXT("Deselect removes the explicit enemy focus immediately"));
    Fixture.Visuals->SetSelectedShips({Fixture.SourceShipId});
    CheckOneEnemy(TEXT("Reselect restores the still-authoritative explicit enemy focus"));
    Fixture.Visuals->SetBattleView(0);
    CheckEmpty(TEXT("Leaving the selected battle removes all enemy focus instances"));
    Fixture.Visuals->SetBattleView(Fixture.BattleId);
    CheckOneEnemy(TEXT("Returning to the same active battle rebuilds its selected explicit focus"));
    TestEqual(TEXT("Selection and battle-view lifecycle preserve authoritativeStateHash"), Domain.StateHash(), AuthorityHash);

    // Arrange loss of the originally ordered sensor contact, then let the real
    // simulation choose its fallback. Do not inject TargetShipId: the original
    // explicit order must survive while the current fire-control target changes.
    auto* Cloaked = const_cast<FPaxCampaignShip*>(Domain.FindShip(EnemyId));
    auto* Observer = const_cast<FPaxCampaignShip*>(Domain.FindShip(Fixture.SourceShipId));
    Cloaked->bCloaked = true; Cloaked->BattleX = 12000; Cloaked->BattleY = 12000;
    Observer->BattleX = -12000; Observer->BattleY = -12000; Observer->CooldownTicks = 1000;
    // Even a newly accepted click can leave both target IDs equal until the
    // next simulation tick. The current sensor contact, not that stale equality,
    // decides whether an explicitly ordered enemy may be marked.
    Attack.ShipIds.clear(); Attack.ShipId = Fixture.SourceShipId;
    if (!Fixture.Command(*this, Attack)) { return false; }
    Source = Domain.FindShip(Fixture.SourceShipId);
    if (!TestTrue(TEXT("Clicking an already cloaked enemy retains both equal target IDs before the next tick"),
        Source && Source->OrderKind == EPaxCampaignOrderKind::Attack
        && Source->AttackTargetShipId == EnemyId && Source->TargetShipId == EnemyId)) { return false; }
    AuthorityHash = Domain.StateHash(); Fixture.Visuals->RefreshState();
    CheckEmpty(TEXT("An already cloaked distant target has no focus marker even before fire control replaces its equal IDs"));
    TestEqual(TEXT("Rejecting a stale equal-ID sensor contact preserves authoritativeStateHash"), Domain.StateHash(), AuthorityHash);
    if (!Fixture.Tick(*this)) { return false; }
    Source = Domain.FindShip(Fixture.SourceShipId);
    const auto* Fallback = Source ? Domain.FindShip(Source->TargetShipId) : nullptr;
    if (!TestTrue(TEXT("Real sensor fallback preserves the original attack order but acquires another live enemy"),
        Source && Source->OrderKind == EPaxCampaignOrderKind::Attack && Source->AttackTargetShipId == EnemyId
        && Source->TargetShipId > 0 && Source->TargetShipId != EnemyId && Fallback && Fallback->Hull > 0
        && Fallback->BattleId == Fixture.BattleId)) { return false; }
    FVector FallbackWorld;
    if (!TestTrue(TEXT("The automatically substituted contact also has an actual visible hull"),
        Fixture.Visuals->GetShipWorldPosition(Fallback->Id, FallbackWorld))) { return false; }
    AuthorityHash = Domain.StateHash(); Fixture.Visuals->RefreshState();
    CheckEmpty(TEXT("An unconfirmed sensor fallback must mark neither its contact nor the lost original target"));
    TestEqual(TEXT("Suppressing sensor fallback focus preserves authoritativeStateHash"), Domain.StateHash(), AuthorityHash);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxBattleEscortPresentationTest,
    "Pax.Campaign.Battle.Legibility.EscortPresentation",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FPaxBattleEscortPresentationTest::RunTest(const FString& Parameters)
{
    FBattleLegibilityFixture Fixture;
    if (!Fixture.Initialize(*this, 2, true)) { return false; }
    auto& Domain = *const_cast<FPaxCampaign*>(Fixture.Session->GetCampaign());
    const auto* Hull = FPaxResearchCatalog::HullByKey("sh_fregatte");
    const auto* Reactor = FPaxResearchCatalog::TechByKey("energie_reaktor_1");
    const auto* PointDefence = FPaxResearchCatalog::TechByKey("sch_punktverteidigung_2");
    const auto* HullTech = Hull ? FPaxResearchCatalog::Tech(Hull->RequiredTechId) : nullptr;
    if (!TestTrue(TEXT("Canonical escort hull, reactor and point defence exist"), Hull && Reactor && PointDefence && HullTech)
        || !GrantBattlePresentationTech(*this, Domain, HullTech->Key.c_str())
        || !GrantBattlePresentationTech(*this, Domain, Reactor->Key.c_str())
        || !GrantBattlePresentationTech(*this, Domain, PointDefence->Key.c_str())) { return false; }
    FPaxCampaignCommand Design;
    Design.Kind = EPaxCampaignCommandKind::Design; Design.Name = "Native PD escort";
    Design.HullId = Hull->Id; Design.CoreId = 10000 + Reactor->Id; Design.ModuleIds = {20000 + PointDefence->Id};
    const auto Designed = Fixture.Session->ApplyAuthorityCommand(Design, 0);
    if (!TestTrue(*FString::Printf(TEXT("The real design command accepts the PD escort: %s"), UTF8_TO_TCHAR(Designed.Message.c_str())), Designed.Ok())) { return false; }
    const auto* EscortDesign = Domain.FindDesign(Designed.EntityId, Designed.Revision);
    if (!TestNotNull(TEXT("The authority command created an immutable escort design"), EscortDesign)) { return false; }

    // Renderer-boundary arrangement, as in the attack focus regression: one
    // additional starter hull joins the command-created encounter; the selected
    // starter receives the real PD design. This is not a build/refit acceptance
    // claim. Escort assignment and coverage still come from production authority.
    auto& State = const_cast<FPaxCampaignState&>(Domain.GetState());
    FPaxCampaignShip Protected = *Domain.FindShip(Fixture.SourceShipId);
    Protected.Id = State.NextShipId++;
    Protected.BattleX += 900; Protected.MoveTargetX = Protected.BattleX;
    Protected.EscortTargetShipId = 0;
    const int32 ProtectedId = Protected.Id;
    State.Ships.push_back(Protected);
    const_cast<FPaxCampaignBattle*>(Domain.FindBattle(Fixture.BattleId))->ShipIds.push_back(ProtectedId);
    auto* Escort = const_cast<FPaxCampaignShip*>(Domain.FindShip(Fixture.SourceShipId));
    Escort->DesignId = EscortDesign->Id; Escort->DesignRevision = EscortDesign->Revision;
    Escort->Hull = Escort->MaxHull = Domain.GetDesignHull(*EscortDesign);
    Escort->Shield = Escort->MaxShield = Domain.GetDesignShield(*EscortDesign);
    Escort->Crew = FMath::Max(1, Escort->Crew); Escort->DisabledUntilTick = 0;
    Fixture.Visuals->RefreshState(); Fixture.Visuals->SetSelectedShips({Fixture.SourceShipId});
    FVector SourceWorld, TargetWorld; FBox SourceBounds, TargetBounds;
    if (!TestTrue(TEXT("Escort and protected starter have actual visible registered hull bounds"),
        Fixture.Visuals->GetShipWorldPosition(Fixture.SourceShipId, SourceWorld)
        && Fixture.Visuals->GetShipWorldPosition(ProtectedId, TargetWorld)
        && Fixture.Visuals->GetShipWorldBounds(Fixture.SourceShipId, SourceBounds)
        && Fixture.Visuals->GetShipWorldBounds(ProtectedId, TargetBounds))) { return false; }

    FPaxCampaignCommand Assign;
    Assign.Kind = EPaxCampaignCommandKind::EscortShip; Assign.ShipId = Fixture.SourceShipId;
    Assign.TargetShipId = ProtectedId; Assign.DefinitionId = Fixture.BattleId;
    if (!Fixture.Command(*this, Assign)) { return false; }
    Escort = const_cast<FPaxCampaignShip*>(Domain.FindShip(Fixture.SourceShipId));
    const auto* Target = Domain.FindShip(ProtectedId);
    if (!TestTrue(TEXT("The real individual EscortShip command assigns current effective protection"),
        Escort && Target && Escort->EscortTargetShipId == ProtectedId
        && Domain.IsEscortAssignmentValid(*Escort, *Target) && Domain.GetEscortProtectionPercent(*Escort, *Target) > 0)) { return false; }

    UInstancedStaticMeshComponent* Links = nullptr;
    UInstancedStaticMeshComponent* Warnings = nullptr;
    TArray<UInstancedStaticMeshComponent*> Components; Fixture.Visuals->GetComponents(Components);
    for (auto* Component : Components)
    {
        if (!Component) { continue; }
        if (Component->GetFName() == FName(TEXT("BattleEscortLinks"))) { Links = Component; }
        if (Component->GetFName() == FName(TEXT("BattleEscortWarnings"))) { Warnings = Component; }
    }
    if (!TestNotNull(TEXT("The real renderer owns BattleEscortLinks mesh instances"), Links)
        || !TestNotNull(TEXT("The real renderer owns separate BattleEscortWarnings mesh instances"), Warnings)) { return false; }
    for (auto* Batch : {Links, Warnings})
    {
        if (!TestTrue(TEXT("Escort indicators are registered visible geometry without selection collision"),
            Batch->IsRegistered() && Batch->IsVisible() && Batch->GetStaticMesh()
            && Batch->GetCollisionEnabled() == ECollisionEnabled::NoCollision)) { return false; }
    }
    const auto CheckEmpty = [this, Links, Warnings](const TCHAR* Reason)
    {
        TestEqual(Reason, Links->GetInstanceCount(), 0);
        TestEqual(Reason, Warnings->GetInstanceCount(), 0);
    };
    const auto CheckLivePath = [this, &Fixture, ProtectedId](UInstancedStaticMeshComponent* Batch, int32 Expected, const TCHAR* Reason)
    {
        if (!TestEqual(Reason, Batch->GetInstanceCount(), Expected)) { return false; }
        FVector From, To; FBox FromBounds, ToBounds;
        if (!Fixture.Visuals->GetShipWorldPosition(Fixture.SourceShipId, From)
            || !Fixture.Visuals->GetShipWorldPosition(ProtectedId, To)
            || !Fixture.Visuals->GetShipWorldBounds(Fixture.SourceShipId, FromBounds)
            || !Fixture.Visuals->GetShipWorldBounds(ProtectedId, ToBounds)) { return false; }
        FBox MarkerBounds(ForceInit); bool bSourceEnd = false, bTargetEnd = false;
        int32 TargetSegments = 0;
        const FBox LocalMesh = Batch->GetStaticMesh()->GetBoundingBox();
        for (int32 Index = 0; Index < Batch->GetInstanceCount(); ++Index)
        {
            FTransform Pose;
            if (!TestTrue(TEXT("Every escort indicator is a live world-space mesh instance"),
                Batch->GetInstanceTransform(Index, Pose, true) && Pose.GetScale3D().GetAbsMin() > 0.)) { return false; }
            MarkerBounds += LocalMesh.TransformBy(Pose);
            const FVector Half = Pose.GetUnitAxis(EAxis::X) * LocalMesh.GetExtent().X * Pose.GetScale3D().X;
            for (const FVector& End : {Pose.GetLocation() - Half, Pose.GetLocation() + Half})
            {
                bSourceEnd |= FVector::DistSquared2D(End, From) < 4.;
                bTargetEnd |= FVector::DistSquared2D(End, To) < 4.;
            }
            if (FVector::DistSquared2D(Pose.GetLocation(), To) < FMath::Square(ToBounds.GetExtent().Size() + 600.)) { ++TargetSegments; }
        }
        TestTrue(TEXT("The path connects the actual selected escort and its actual protected ship"), bSourceEnd && bTargetEnd);
        TestTrue(TEXT("The protected hull has a distinct multi-segment shield marker"), TargetSegments >= 6);
        TestTrue(TEXT("Escort geometry remains beside the battle's real hull layer"),
            MarkerBounds.Min.Z >= FMath::Min(FromBounds.Min.Z, ToBounds.Min.Z) - 150.
            && MarkerBounds.Max.Z <= FMath::Max(FromBounds.Max.Z, ToBounds.Max.Z) + 150.);
        return true;
    };

    uint64 Hash = Domain.StateHash(); Fixture.Visuals->RefreshState();
    CheckLivePath(Links, 8, TEXT("Effective escort coverage has one continuous link and a closed seven-edge shield"));
    TestEqual(TEXT("Effective coverage has no broken warning indicator"), Warnings->GetInstanceCount(), 0);
    auto* LinkMaterial = Cast<UMaterialInstanceDynamic>(Links->GetMaterial(0));
    if (!TestNotNull(TEXT("The live escort link has its real emissive material"), LinkMaterial)) { return false; }
    const FLinearColor Cyan = LinkMaterial->K2_GetVectorParameterValue(TEXT("Color"));
    TestTrue(TEXT("Active escort uses cyan, distinct from red attack focus and gold movement"), Cyan.G > .6f && Cyan.B > .6f && Cyan.R < .4f);
    Fixture.Visuals->SetSelectedShips({}); CheckEmpty(TEXT("Deselect removes all escort path instances immediately"));
    Fixture.Visuals->SetSelectedShips({ProtectedId}); CheckEmpty(TEXT("Selecting only the protected target does not draw an unselected escort's path"));
    Fixture.Visuals->SetSelectedShips({Fixture.SourceShipId});
    CheckLivePath(Links, 8, TEXT("Reselect rebuilds the real existing escort relationship"));
    TestEqual(TEXT("Escort selection and geometry inspection preserve authority"), Domain.StateHash(), Hash);

    // Move only the protected fixture hull beyond the declared coverage band;
    // authority, rather than presentation-side range arithmetic, classifies it.
    auto* MovingTarget = const_cast<FPaxCampaignShip*>(Domain.FindShip(ProtectedId));
    MovingTarget->BattleX = Domain.FindShip(Fixture.SourceShipId)->BattleX + 3000;
    Target = Domain.FindShip(ProtectedId); Escort = const_cast<FPaxCampaignShip*>(Domain.FindShip(Fixture.SourceShipId));
    if (!TestTrue(TEXT("The existing escort assignment is valid but has no active protection at this distance"),
        Domain.IsEscortAssignmentValid(*Escort, *Target) && Domain.GetEscortProtectionPercent(*Escort, *Target) == 0)) { return false; }
    Hash = Domain.StateHash(); Fixture.Visuals->RefreshState();
    TestEqual(TEXT("Lost coverage removes the continuous cyan link"), Links->GetInstanceCount(), 0);
    CheckLivePath(Warnings, 10, TEXT("Unavailable coverage changes form to a broken link and an open shield"));
    auto* WarningMaterial = Cast<UMaterialInstanceDynamic>(Warnings->GetMaterial(0));
    if (!TestNotNull(TEXT("The warning has its own real emissive material"), WarningMaterial)) { return false; }
    const FLinearColor Amber = WarningMaterial->K2_GetVectorParameterValue(TEXT("Color"));
    TestTrue(TEXT("Unavailable coverage changes color as well as shape"), Amber.R > .7f && Amber.G > .3f && Amber.B < .3f && !Amber.Equals(Cyan, .1f));
    TestEqual(TEXT("Classifying and drawing unavailable coverage never mutates authority"), Domain.StateHash(), Hash);

    MovingTarget = const_cast<FPaxCampaignShip*>(Domain.FindShip(ProtectedId));
    MovingTarget->BattleX = Domain.FindShip(Fixture.SourceShipId)->BattleX + 900;
    Fixture.Visuals->RefreshState();
    Hash = Domain.StateHash();
    Fixture.Visuals->SetBattleView(0); CheckEmpty(TEXT("Leaving the battle removes both escort forms"));
    Fixture.Visuals->SetBattleView(Fixture.BattleId);
    CheckLivePath(Links, 8, TEXT("Returning to the active battle restores the selected valid escort"));
    TestEqual(TEXT("Battle view changes leave the actual escort order unchanged"), Domain.StateHash(), Hash);

    // A ground click acts on the selected source only, never on the protected
    // target merely because the visual link connects them.
    const FPaxCampaignShip ProtectedBeforeMove = *Domain.FindShip(ProtectedId);
    FPaxCampaignCommand Move; Move.Kind = EPaxCampaignCommandKind::BattleMove;
    Move.ShipId = Fixture.SourceShipId; Move.X = Domain.FindShip(Fixture.SourceShipId)->BattleX; Move.Y = 400;
    if (!Fixture.Command(*this, Move)) { return false; }
    Escort = const_cast<FPaxCampaignShip*>(Domain.FindShip(Fixture.SourceShipId)); Target = Domain.FindShip(ProtectedId);
    TestTrue(TEXT("The real individual movement order cancels only the source escort assignment"), Escort && Escort->bManualBattleMove && Escort->EscortTargetShipId == 0);
    TestTrue(TEXT("The protected target keeps its position and order after the source's individual move"),
        Target && Target->BattleX == ProtectedBeforeMove.BattleX && Target->BattleY == ProtectedBeforeMove.BattleY
        && Target->bManualBattleMove == ProtectedBeforeMove.bManualBattleMove && Target->EscortTargetShipId == ProtectedBeforeMove.EscortTargetShipId);
    Fixture.Visuals->RefreshState(); CheckEmpty(TEXT("A manually replaced escort order has no stale link"));
    if (!Fixture.Command(*this, Assign)) { return false; }
    Fixture.Visuals->RefreshState();

    // Explicit receiver-boundary states exercise invalidation without claiming
    // a gameplay destruction/departure scenario. All render checks are read-only.
    MovingTarget = const_cast<FPaxCampaignShip*>(Domain.FindShip(ProtectedId)); MovingTarget->BattleId = 0;
    Hash = Domain.StateHash(); Fixture.Visuals->RefreshState(); CheckEmpty(TEXT("A target outside the viewed battle has no escort geometry"));
    TestEqual(TEXT("Filtering a departed target preserves the received state"), Domain.StateHash(), Hash);
    MovingTarget = const_cast<FPaxCampaignShip*>(Domain.FindShip(ProtectedId)); MovingTarget->BattleId = Fixture.BattleId;
    MovingTarget->Hull = 0;
    Hash = Domain.StateHash(); Fixture.Visuals->RefreshState(); CheckEmpty(TEXT("A destroyed protected hull removes the path and shield"));
    TestEqual(TEXT("Filtering a destroyed protected hull preserves the received state"), Domain.StateHash(), Hash);
    MovingTarget->Hull = MovingTarget->MaxHull;
    Escort = const_cast<FPaxCampaignShip*>(Domain.FindShip(Fixture.SourceShipId)); Escort->Hull = 0;
    Hash = Domain.StateHash(); Fixture.Visuals->RefreshState(); CheckEmpty(TEXT("A destroyed source escort cannot leave a screen-wide link"));
    Fixture.Visuals->BindCampaign(nullptr, nullptr); CheckEmpty(TEXT("Unbinding clears both escort presentation batches"));
    TestEqual(TEXT("Death filtering and unbinding preserve the received authority"), Domain.StateHash(), Hash);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxBattleRightPanelSafeAreaTest,
    "Pax.Campaign.Battle.Legibility.RightPanelSafeArea",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FPaxBattleRightPanelSafeAreaTest::RunTest(const FString& Parameters)
{
    FBattleLegibilityFixture Fixture;
    if (!Fixture.Initialize(*this, 2)) { return false; }
    const auto& Domain = *Fixture.Session->GetCampaign();
    const auto* Battle = Domain.FindBattle(Fixture.BattleId);
    auto* Camera = Fixture.Visuals->GetBattleCamera();
    if (!TestTrue(TEXT("A real active battle and its live camera exist"),
        Battle && Battle->bActive && Camera && Camera->IsActive())) { return false; }

    const auto Project = [Camera](const FVector& World, int32 Width, int32 Height, FVector2D& Out)
    {
        FMinimalViewInfo View; Camera->GetCameraView(0.f, View);
        View.AspectRatio = float(Width) / float(Height);
        FMatrix ViewMatrix, ProjectionMatrix, ViewProjection;
        UGameplayStatics::CalculateViewProjectionMatricesFromMinimalView(View, TOptional<FMatrix>(),
            ViewMatrix, ProjectionMatrix, ViewProjection);
        return FSceneView::ProjectWorldToScreen(World, FIntRect(0, 0, Width, Height), ViewProjection, Out);
    };

    const FVector Focus = Fixture.Visuals->GetBattleFocusWorldPosition();
    FVector2D Before;
    if (!TestTrue(TEXT("The battle focus projects into the default view"), Project(Focus, 1280, 720, Before)))
    { return false; }
    TestTrue(TEXT("Without an overlay the focus is centred in the viewport"),
        FMath::Abs(Before.X - 640.) < 1.);

    const uint64 AuthorityHash = Domain.StateHash();
    Fixture.Visuals->SetBattleViewportRightInset(.20f);
    TestEqual(TEXT("The camera retains the requested overlay share"),
        Fixture.Visuals->GetBattleViewportRightInset(), .20f);

    FVector2D After;
    if (!TestTrue(TEXT("The battle focus still projects with the inspector inset"),
        Project(Focus, 1280, 720, After))) { return false; }
    AddInfo(FString::Printf(TEXT("Safe-area projection before=(%.3f,%.3f) after=(%.3f,%.3f) inset=%.3f"),
        Before.X, Before.Y, After.X, After.Y, Fixture.Visuals->GetBattleViewportRightInset()));
    TestTrue(TEXT("The focus moves into the centre of the free map area"),
        FMath::Abs(After.X - 512.) < 1.5);
    TestTrue(TEXT("The focus shifts left rather than merely changing distance"),
        After.X < Before.X - 100.);

    FVector2D Wide;
    if (!TestTrue(TEXT("The wide viewport projects the same battle focus"),
        Project(Focus, 1920, 1080, Wide))) { return false; }
    TestTrue(TEXT("The safe-area offset follows the viewport width"),
        FMath::Abs(Wide.X - 768.) < 2.);

    int32 CheckedShips = 0;
    for (const int32 ShipId : Battle->ShipIds)
    {
        const auto* Ship = Domain.FindShip(ShipId);
        if (!Ship || Ship->Hull <= 0 || Ship->OwnerEmpireId != 0) { continue; }
        FBox Bounds;
        if (!TestTrue(TEXT("Every own battle participant has a real rendered bounds"),
            Fixture.Visuals->GetShipWorldBounds(ShipId, Bounds))) { continue; }
        for (const FIntPoint Resolution : {FIntPoint(1280, 720), FIntPoint(1920, 1080)})
        {
            double Left = TNumericLimits<double>::Max(), Right = -TNumericLimits<double>::Max();
            bool bProjected = true;
            for (int32 Corner = 0; Corner != 8; ++Corner)
            {
                const FVector Point((Corner & 1) ? Bounds.Max.X : Bounds.Min.X,
                    (Corner & 2) ? Bounds.Max.Y : Bounds.Min.Y,
                    (Corner & 4) ? Bounds.Max.Z : Bounds.Min.Z);
                FVector2D Pixel;
                if (!Project(Point, Resolution.X, Resolution.Y, Pixel)) { bProjected = false; break; }
                Left = FMath::Min(Left, Pixel.X); Right = FMath::Max(Right, Pixel.X);
            }
            if (!TestTrue(TEXT("Every own hull projects in front of the battle camera"), bProjected))
            { continue; }
            TestTrue(FString::Printf(TEXT("Own ship %d stays left of the inspector at %dx%d (right edge %.1f)"),
                ShipId, Resolution.X, Resolution.Y, Right),
                Right <= Resolution.X * (1. - Fixture.Visuals->GetBattleViewportRightInset()));
            TestTrue(FString::Printf(TEXT("Own ship %d stays inside the left viewport edge at %dx%d (left edge %.1f)"),
                ShipId, Resolution.X, Resolution.Y, Left), Left >= 0.);
        }
        ++CheckedShips;
    }
    TestTrue(TEXT("The real battle contains at least one own participant for the safe-area contract"), CheckedShips > 0);
    TestEqual(TEXT("Camera safe-area inspection preserves authoritativeStateHash"),
        Domain.StateHash(), AuthorityHash);
    return true;
}

// The battle camera has two full-height overlays: the navigation rail on the
// left and the inspector on the right. A right-only inset keeps the hull out of
// the orders panel but can still hide the wing under the rail. This contract
// reserves both edges and proves the fit against the real rendered hull bounds.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxBattleCombinedSafeAreaTest,
    "Pax.Campaign.Battle.Legibility.CombinedSafeArea",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FPaxBattleCombinedSafeAreaTest::RunTest(const FString& Parameters)
{
    FBattleLegibilityFixture Fixture;
    if (!Fixture.Initialize(*this, 2)) { return false; }
    const auto& Domain = *Fixture.Session->GetCampaign();
    const auto* Battle = Domain.FindBattle(Fixture.BattleId);
    auto* Visuals = Fixture.Visuals.Get();
    auto* Camera = Visuals ? Visuals->GetBattleCamera() : nullptr;
    if (!TestTrue(TEXT("A real active battle and camera exist for the combined safe-area contract"),
        Battle && Battle->bActive && Camera && Camera->IsActive())) { return false; }

    const auto Project = [Camera](const FVector& World, int32 Width, int32 Height, FVector2D& Out)
    {
        FMinimalViewInfo View;
        Camera->GetCameraView(0.f, View);
        View.AspectRatio = float(Width) / float(Height);
        FMatrix ViewMatrix, ProjectionMatrix, ViewProjection;
        UGameplayStatics::CalculateViewProjectionMatricesFromMinimalView(View, TOptional<FMatrix>(),
            ViewMatrix, ProjectionMatrix, ViewProjection);
        return FSceneView::ProjectWorldToScreen(World, FIntRect(0, 0, Width, Height), ViewProjection, Out);
    };

    const uint64 AuthorityHash = Domain.StateHash();
    Visuals->SetBattleViewportInsets(.06f, .20f);
    TestTrue(TEXT("The camera retains both requested overlay shares"),
        FMath::IsNearlyEqual(Visuals->GetBattleViewportLeftInset(), .06f)
        && FMath::IsNearlyEqual(Visuals->GetBattleViewportRightInset(), .20f));

    FVector2D FocusPixel;
    if (!TestTrue(TEXT("The combined safe-area focus projects into the viewport"),
        Project(Visuals->GetBattleFocusWorldPosition(), 1280, 720, FocusPixel))) { return false; }
    TestTrue(TEXT("The focus sits in the centre of the rail-to-inspector band"),
        FMath::Abs(FocusPixel.X - 1280. * (.06 + 1. - .20) / 2.) < 2.);

    int32 CheckedShips = 0;
    for (const FIntPoint Resolution : {FIntPoint(1280, 720), FIntPoint(1920, 1080)})
    {
        const double SafeLeft = Resolution.X * .06;
        const double SafeRight = Resolution.X * .80;
        for (const int32 ShipId : Battle->ShipIds)
        {
            const auto* Ship = Domain.FindShip(ShipId);
            if (!Ship || Ship->Hull <= 0 || Ship->OwnerEmpireId != 0) { continue; }
            FBox Bounds;
            if (!TestTrue(TEXT("Every own hull has real rendered bounds for the combined safe area"),
                Visuals->GetShipWorldBounds(ShipId, Bounds))) { continue; }
            double Left = TNumericLimits<double>::Max(), Right = -TNumericLimits<double>::Max();
            bool bProjected = true;
            for (int32 Corner = 0; Corner != 8; ++Corner)
            {
                const FVector Point((Corner & 1) ? Bounds.Max.X : Bounds.Min.X,
                    (Corner & 2) ? Bounds.Max.Y : Bounds.Min.Y,
                    (Corner & 4) ? Bounds.Max.Z : Bounds.Min.Z);
                FVector2D Pixel;
                if (!Project(Point, Resolution.X, Resolution.Y, Pixel)) { bProjected = false; break; }
                Left = FMath::Min(Left, Pixel.X); Right = FMath::Max(Right, Pixel.X);
            }
            if (!TestTrue(TEXT("Every own hull projects in front of the combined-safe-area camera"), bProjected))
            { continue; }
            TestTrue(FString::Printf(TEXT("Own ship %d clears the navigation rail at %dx%d (left %.1f, safe %.1f)"),
                ShipId, Resolution.X, Resolution.Y, Left, SafeLeft), Left >= SafeLeft);
            TestTrue(FString::Printf(TEXT("Own ship %d clears the inspector at %dx%d (right %.1f, safe %.1f)"),
                ShipId, Resolution.X, Resolution.Y, Right, SafeRight), Right <= SafeRight);
        }
        ++CheckedShips;
    }
    TestTrue(TEXT("Both tested resolutions exercise a real own participant"), CheckedShips > 0);
    TestEqual(TEXT("The combined framing contract preserves authoritativeStateHash"),
        Domain.StateHash(), AuthorityHash);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxBattleObserverPerspectiveFramingTest,
    "Pax.Campaign.Battle.Legibility.ObserverPerspectiveFraming",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FPaxBattleObserverPerspectiveFramingTest::RunTest(const FString& Parameters)
{
    FBattleLegibilityFixture Fixture;
    if (!Fixture.Initialize(*this, 2)) { return false; }
    auto& Domain = *Fixture.Session->GetCampaign();
    auto* Visuals = Fixture.Visuals.Get();
    const auto* Battle = Domain.FindBattle(Fixture.BattleId);
    auto* Camera = Visuals ? Visuals->GetBattleCamera() : nullptr;
    if (!TestTrue(TEXT("A real active battle and camera exist for the observer framing contract"),
        Battle && Battle->bActive && Camera && Camera->IsActive())) { return false; }

    int32 PlayerShips = 0, EnemyShips = 0;
    for (const int32 ShipId : Battle->ShipIds)
    {
        const auto* Ship = Domain.FindShip(ShipId);
        if (!Ship || Ship->Hull <= 0 || Ship->BattleId != Fixture.BattleId) { continue; }
        PlayerShips += Ship->OwnerEmpireId == 0;
        EnemyShips += Ship->OwnerEmpireId != 0;
    }
    if (!TestTrue(TEXT("The observer framing case has both fleets alive"), PlayerShips > 0 && EnemyShips > 0))
    { return false; }

    const auto Project = [Camera](const FVector& World, int32 Width, int32 Height, FVector2D& Out)
    {
        FMinimalViewInfo View;
        Camera->GetCameraView(0.f, View);
        View.AspectRatio = float(Width) / float(Height);
        FMatrix ViewMatrix, ProjectionMatrix, ViewProjection;
        UGameplayStatics::CalculateViewProjectionMatricesFromMinimalView(View, TOptional<FMatrix>(),
            ViewMatrix, ProjectionMatrix, ViewProjection);
        return FSceneView::ProjectWorldToScreen(World, FIntRect(0, 0, Width, Height), ViewProjection, Out);
    };

    Visuals->SetBattleViewportRightInset(.20f);
    const uint64 AuthorityHash = Domain.StateHash();
    // The automatic spectator return switches the observation target. The camera
    // must keep both fleets readable instead of keeping the previous side framing.
    Visuals->SetObserverEmpireId(1);
    TestEqual(TEXT("Switching the observation target never changes authoritativeState"),
        Domain.StateHash(), AuthorityHash);
    TestTrue(TEXT("The observer switch keeps the battle camera active"), Camera->IsActive());

    FVector2D FocusPixel;
    if (!TestTrue(TEXT("The reframed battle focus projects into the viewport"),
        Project(Visuals->GetBattleFocusWorldPosition(), 1280, 720, FocusPixel))) { return false; }
    TestTrue(TEXT("The reframed focus sits in the centre of the free map area"),
        FMath::Abs(FocusPixel.X - 1280. * (1. - Visuals->GetBattleViewportRightInset()) / 2.) < 2.);

    for (const FIntPoint Resolution : {FIntPoint(1280, 720), FIntPoint(1920, 1080)})
    {
        const double SafeRight = Resolution.X * (1. - Visuals->GetBattleViewportRightInset());
        int32 CheckedPlayer = 0, CheckedEnemy = 0;
        for (const int32 ShipId : Battle->ShipIds)
        {
            const auto* Ship = Domain.FindShip(ShipId);
            if (!Ship || Ship->Hull <= 0 || Ship->BattleId != Fixture.BattleId) { continue; }
            FBox Bounds;
            if (!TestTrue(TEXT("Every battle participant has real rendered bounds before projection"),
                Visuals->GetShipWorldBounds(ShipId, Bounds))) { continue; }
            double Left = TNumericLimits<double>::Max(), Right = -TNumericLimits<double>::Max();
            double Top = TNumericLimits<double>::Max(), Bottom = -TNumericLimits<double>::Max();
            bool bProjected = true;
            for (int32 Corner = 0; Corner != 8; ++Corner)
            {
                const FVector Point((Corner & 1) ? Bounds.Max.X : Bounds.Min.X,
                    (Corner & 2) ? Bounds.Max.Y : Bounds.Min.Y,
                    (Corner & 4) ? Bounds.Max.Z : Bounds.Min.Z);
                FVector2D Pixel;
                if (!Project(Point, Resolution.X, Resolution.Y, Pixel)) { bProjected = false; break; }
                Left = FMath::Min(Left, Pixel.X); Right = FMath::Max(Right, Pixel.X);
                Top = FMath::Min(Top, Pixel.Y); Bottom = FMath::Max(Bottom, Pixel.Y);
            }
            if (!TestTrue(TEXT("Every participant hull projects in front of the observer camera"), bProjected))
            { continue; }
            TestTrue(FString::Printf(TEXT("Ship %d stays left of the inspector after the observer switch at %dx%d (right edge %.1f, safe right %.1f)"),
                ShipId, Resolution.X, Resolution.Y, Right, SafeRight), Right <= SafeRight);
            TestTrue(FString::Printf(TEXT("Ship %d stays inside the left and vertical viewport after the observer switch at %dx%d (left %.1f, top %.1f, bottom %.1f)"),
                ShipId, Resolution.X, Resolution.Y, Left, Top, Bottom),
                Left >= 0. && Top >= 0. && Bottom <= Resolution.Y);
            if (Ship->OwnerEmpireId == 0) { ++CheckedPlayer; } else { ++CheckedEnemy; }
        }
        TestTrue(TEXT("The observer framing keeps both fleets represented at every tested resolution"),
            CheckedPlayer > 0 && CheckedEnemy > 0);
    }

    // A capture or a manual camera is a pin. The observer switch must not undo it.
    Visuals->SetBattleDistanceForTesting(20000.f);
    const float PinnedDistance = Visuals->GetBattleDistance();
    const FVector PinnedFocus = Visuals->GetBattleFocusWorldPosition();
    Visuals->SetObserverEmpireId(0);
    TestEqual(TEXT("An existing camera-distance pin survives the observer switch"),
        Visuals->GetBattleDistance(), PinnedDistance);
    TestTrue(TEXT("An existing camera-focus pin survives the observer switch"),
        Visuals->GetBattleFocusWorldPosition().Equals(PinnedFocus, .01));

    // The spectator run switches perspective from the galaxy overview, before
    // the next battle lens exists. That pending request must be applied when the
    // battle is opened, and only then may the automatic shot be fitted.
    Visuals->SetBattleView(0);
    Visuals->SetObserverEmpireId(1);
    Visuals->SetBattleView(Fixture.BattleId);
    TestTrue(TEXT("A deferred observer switch reopens the battle camera"), Camera->IsActive());
    FVector2D DeferredFocus;
    if (!TestTrue(TEXT("The deferred battle focus projects with the inspector inset"),
        Project(Visuals->GetBattleFocusWorldPosition(), 1280, 720, DeferredFocus))) { return false; }
    TestTrue(TEXT("A deferred observer switch fits the focus into the free map area"),
        FMath::Abs(DeferredFocus.X - 1280. * (1. - Visuals->GetBattleViewportRightInset()) / 2.) < 2.);

    // Returning from the spectator lens to the player empire is a real
    // transition too. The wide observer fit must not stay locked in as the
    // "automatic" frame and suppress the adaptive player/target/threat lens.
    Visuals->SetObserverEmpireId(0);
    TestTrue(TEXT("Returning to the player lens re-arms automatic player framing"),
        Visuals->IsBattleFramingAutomaticForTesting());
    const int32 ReturnedTargetId = Visuals->GetBattleFramingTargetShipIdForTesting();
    const auto* ReturnedTarget = Domain.FindShip(ReturnedTargetId);
    TestTrue(TEXT("Returning to the player lens frames a live hostile combat target"),
        ReturnedTarget && ReturnedTarget->Hull > 0 && ReturnedTarget->BattleId == Fixture.BattleId
        && ReturnedTarget->OwnerEmpireId != 0);
    TestTrue(TEXT("Returning to the player lens keeps the adaptive threat band bounded"),
        Visuals->GetBattleFramingThreatShipIdsForTesting().Num() <= 3);
    TestEqual(TEXT("Returning to the player lens preserves authoritativeStateHash"),
        Domain.StateHash(), AuthorityHash);

    Visuals->SetBattleView(0);
    Visuals->SetObserverEmpireId(1);
    Visuals->SetObserverEmpireId(0);
    Visuals->SetBattleView(Fixture.BattleId);
    TestTrue(TEXT("A spectator round trip before reopening the battle restores adaptive player framing"),
        Visuals->IsBattleFramingAutomaticForTesting()
        && Visuals->GetBattleFramingTargetShipIdForTesting() > 0);
    TestEqual(TEXT("The full observer framing contract preserves authoritativeStateHash"),
        Domain.StateHash(), AuthorityHash);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxBattleAdaptiveCombatFramingTest,
    "Pax.Campaign.Battle.Legibility.AdaptiveCombatFraming",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FPaxBattleAdaptiveCombatFramingTest::RunTest(const FString& Parameters)
{
    FBattleLegibilityFixture Fixture;
    if (!Fixture.Initialize(*this, 2)) { return false; }
    auto& Domain = *const_cast<FPaxCampaign*>(Fixture.Session->GetCampaign());
    auto* Visuals = Fixture.Visuals.Get();
    auto* Camera = Visuals ? Visuals->GetBattleCamera() : nullptr;
    const auto* Source = Domain.FindShip(Fixture.SourceShipId);
    const auto* Battle = Domain.FindBattle(Fixture.BattleId);
    if (!TestTrue(TEXT("The adaptive framing case has a real armed player ship and live battle"),
            Source && Source->Hull > 0 && Source->BattleId == Fixture.BattleId && Battle)
        || !TestTrue(TEXT("The adaptive framing case has an active battle camera"), Camera && Camera->IsActive()))
    { return false; }

    Visuals->SettleBattleCameraForTesting();
    Visuals->SetBattleViewportRightInset(.20f);

    TArray<int32> FriendShipIds, HostileShipIds;
    for (const int32 ShipId : Battle->ShipIds)
    {
        const auto* Ship = Domain.FindShip(ShipId);
        if (!Ship || Ship->Hull <= 0 || Ship->BattleId != Fixture.BattleId) { continue; }
        if (Ship->OwnerEmpireId == 0) { FriendShipIds.Add(ShipId); }
        else if (Domain.IsHostile(0, Ship->OwnerEmpireId)) { HostileShipIds.Add(ShipId); }
    }
    if (!TestTrue(TEXT("The adaptive case has a player formation and at least two live threats"),
        FriendShipIds.Num() > 0 && HostileShipIds.Num() >= 2)) { return false; }

    const auto CheckSafeAtCurrentPose = [&](const TCHAR* Label, int32 Width, int32 Height)
    {
        const int32 TargetShipId = Visuals->GetBattleFramingTargetShipIdForTesting();
        const TArray<int32> ThreatShipIds = Visuals->GetBattleFramingThreatShipIdsForTesting();
        if (!TestTrue(*FString::Printf(TEXT("%s has a live framing target"), Label),
                TargetShipId > 0 && Domain.FindShip(TargetShipId)))
        { return false; }
        TArray<int32> FramedShipIds = FriendShipIds;
        FramedShipIds.AddUnique(TargetShipId);
        for (const int32 ShipId : ThreatShipIds) { FramedShipIds.AddUnique(ShipId); }
        const double SafeRight = Width * (1. - Visuals->GetBattleViewportRightInset());
        bool bSafe = true;
        for (const int32 ShipId : FramedShipIds)
        {
            FBox WorldBounds;
            if (!Visuals->GetShipWorldBounds(ShipId, WorldBounds))
            {
                AddError(FString::Printf(TEXT("%s cannot read the actual hull bounds of ship %d"), Label, ShipId));
                bSafe = false;
                continue;
            }
            FMinimalViewInfo View; Camera->GetCameraView(0.f, View);
            View.AspectRatio = float(Width) / float(Height);
            FMatrix ViewMatrix, ProjectionMatrix, ViewProjection;
            UGameplayStatics::CalculateViewProjectionMatricesFromMinimalView(View, TOptional<FMatrix>(),
                ViewMatrix, ProjectionMatrix, ViewProjection);
            FBox2D Projected(ForceInit);
            bool bProjected = true;
            for (int32 Corner = 0; Corner != 8; ++Corner)
            {
                const FVector Point((Corner & 1) ? WorldBounds.Max.X : WorldBounds.Min.X,
                    (Corner & 2) ? WorldBounds.Max.Y : WorldBounds.Min.Y,
                    (Corner & 4) ? WorldBounds.Max.Z : WorldBounds.Min.Z);
                FVector2D Pixel;
                if (!FSceneView::ProjectWorldToScreen(Point, FIntRect(0, 0, Width, Height),
                    ViewProjection, Pixel)) { bProjected = false; break; }
                Projected += Pixel;
            }
            const bool bInside = bProjected && Projected.Min.X >= 0. && Projected.Max.X <= SafeRight
                && Projected.Min.Y >= 0. && Projected.Max.Y <= Height;
            if (!bInside)
            {
                TestTrue(*FString::Printf(TEXT("%s keeps ship %d inside the %dx%d safe area (%.1f..%.1f, %.1f..%.1f)"),
                    Label, ShipId, Width, Height, Projected.Min.X, Projected.Max.X,
                    Projected.Min.Y, Projected.Max.Y), false);
                bSafe = false;
            }
        }
        AddInfo(FString::Printf(TEXT("%s pose distance=%.1f target=%d threats=%d safe=%s"),
            Label, Visuals->GetBattleDistance(), TargetShipId, ThreatShipIds.Num(), bSafe ? TEXT("true") : TEXT("false")));
        return bSafe;
    };

    // One actual eased trip is sampled at beginning, quarter, middle, three-quarter
    // and end. The safe-area projection is repeated at every sample, and the
    // distance/focus progress must be monotone with no overshoot or early snap.
    const auto SampleTravel = [&](const TCHAR* Label, int32 Width, int32 Height,
        bool bRequireStartActive) -> bool
    {
        const float StartDistance = Visuals->GetBattleCameraTravelStartDistanceForTesting();
        const float TargetDistance = Visuals->GetBattleCameraTravelTargetDistanceForTesting();
        const FVector StartFocus = Visuals->GetBattleCameraTravelStartFocusWorldPositionForTesting();
        const FVector TargetFocus = Visuals->GetBattleCameraTravelTargetFocusWorldPositionForTesting();
        const float Duration = Visuals->GetBattleCameraTravelDurationForTesting();
        if (!TestTrue(*FString::Printf(TEXT("%s has a finite eased travel duration"), Label), Duration > .1f))
        { return false; }
        if (!TestTrue(*FString::Printf(TEXT("%s is an actual ongoing camera travel"), Label),
            !bRequireStartActive || Visuals->IsBattleCameraTravelActiveForTesting())) { return false; }
        if (!CheckSafeAtCurrentPose(Label, Width, Height)) { return false; }

        const float Fractions[] = {.0f, .25f, .5f, .75f, 1.f};
        float PreviousDistance = StartDistance;
        double PreviousFocusProgress = 0.;
        const double FocusSpan = FVector::Dist(StartFocus, TargetFocus);
        const bool bIncreasing = TargetDistance >= StartDistance;
        const bool bDistanceMoves = FMath::Abs(TargetDistance - StartDistance) > 1.f;
        const bool bFocusMoves = FocusSpan > 1.;
        for (int32 Index = 0; Index < UE_ARRAY_COUNT(Fractions); ++Index)
        {
            if (Index > 0)
            {
                const float Step = Duration * (Fractions[Index] - Fractions[Index - 1]);
                Visuals->AdvanceBattleCameraForTesting(Step);
            }
            FString SampleName = FString::Printf(TEXT("%s sample %d"), Label, Index);
            if (!CheckSafeAtCurrentPose(*SampleName, Width, Height)) { return false; }
            const float Distance = Visuals->GetBattleDistance();
            const bool bDistanceMonotone = bIncreasing ? Distance >= PreviousDistance - .01f
                : Distance <= PreviousDistance + .01f;
            TestTrue(*FString::Printf(TEXT("%s approaches monotonically at sample %d (%.1f -> %.1f)"),
                Label, Index, PreviousDistance, Distance), bDistanceMonotone);
            const float Low = FMath::Min(StartDistance, TargetDistance);
            const float High = FMath::Max(StartDistance, TargetDistance);
            TestTrue(*FString::Printf(TEXT("%s never overshoots its distance endpoints at sample %d (%.1f)"),
                Label, Index, Distance), Distance >= Low - .01f && Distance <= High + .01f);
            const double FocusProgress = FocusSpan > 1. ? FVector::Dist(StartFocus,
                Visuals->GetBattleFocusWorldPosition()) / FocusSpan : 0.;
            TestTrue(*FString::Printf(TEXT("%s never overshoots its focus endpoints at sample %d (%.3f)"),
                Label, Index, FocusProgress), FocusProgress >= PreviousFocusProgress - .001
                && FocusProgress <= 1.001);
            if (Index == 1 || Index == 2)
            {
                TestTrue(*FString::Printf(TEXT("%s has a visible camera movement at sample %d"),
                    Label, Index), bDistanceMoves || bFocusMoves);
                if (bDistanceMoves)
                {
                    TestTrue(*FString::Printf(TEXT("%s is visibly between its distance endpoints at sample %d"),
                        Label, Index), Distance > Low + 1.f && Distance < High - 1.f);
                }
                if (bFocusMoves)
                {
                    TestTrue(*FString::Printf(TEXT("%s is visibly between its focus endpoints at sample %d (%.3f)"),
                        Label, Index, FocusProgress), FocusProgress > .001 && FocusProgress < .999);
                }
                TestTrue(*FString::Printf(TEXT("%s has not snapped at sample %d"),
                    Label, Index), Visuals->IsBattleCameraTravelActiveForTesting());
            }
            if (Index + 1 == UE_ARRAY_COUNT(Fractions))
            {
                TestFalse(*FString::Printf(TEXT("%s finishes its travel at the final sample"), Label),
                    Visuals->IsBattleCameraTravelActiveForTesting());
                TestTrue(*FString::Printf(TEXT("%s lands exactly on its distance endpoint (%.2f vs %.2f)"),
                    Label, Distance, TargetDistance), FMath::IsNearlyEqual(Distance, TargetDistance, .01f));
                TestTrue(*FString::Printf(TEXT("%s lands exactly on its focus endpoint (%.2f cm)"),
                    Label, FVector::Dist(Visuals->GetBattleFocusWorldPosition(), TargetFocus)),
                    FVector::Dist(Visuals->GetBattleFocusWorldPosition(), TargetFocus) < .1);
            }
            PreviousDistance = Distance;
            PreviousFocusProgress = FocusProgress;
        }
        return true;
    };

    const auto BeginEntry = [&](const TCHAR* Label, int32 Width, int32 Height) -> bool
    {
        Visuals->SetBattleFramingAspectRatioForTesting(float(Width) / float(Height));
        Visuals->SetBattleView(0);
        Visuals->SetSelectedShips({Fixture.SourceShipId});
        Visuals->SetBattleView(Fixture.BattleId);
        if (!TestTrue(*FString::Printf(TEXT("%s selects the adaptive combat frame automatically"), Label),
            Visuals->IsBattleFramingAutomaticForTesting())) { return false; }
        return true;
    };

    const uint64 EntryHash = Domain.StateHash();
    const struct FAspectCase { int32 Width; int32 Height; const TCHAR* Name; } Aspects[] =
    {
        {1280, 720, TEXT("16:9 entry")},
        {2520, 1080, TEXT("21:9 entry")},
        {1280, 960, TEXT("4:3 entry")}
    };
    for (const FAspectCase& Aspect : Aspects)
    {
        if (!BeginEntry(Aspect.Name, Aspect.Width, Aspect.Height)
            || !SampleTravel(Aspect.Name, Aspect.Width, Aspect.Height, true)) { return false; }
    }
    TestEqual(TEXT("Adaptive entry interpolation never mutates authoritative state"),
        Domain.StateHash(), EntryHash);

    const int32 FirstTarget = Visuals->GetBattleFramingTargetShipIdForTesting();
    int32 SecondTarget = 0;
    for (const int32 ShipId : HostileShipIds)
    {
        if (ShipId != FirstTarget) { SecondTarget = ShipId; break; }
    }
    if (!TestTrue(TEXT("The target-change case has a second live hostile"), SecondTarget > 0)) { return false; }
    FPaxCampaignCommand ChangeTarget;
    ChangeTarget.Kind = EPaxCampaignCommandKind::Target;
    ChangeTarget.ShipId = Fixture.SourceShipId;
    ChangeTarget.TargetShipId = SecondTarget;
    Visuals->SetBattleFramingAspectRatioForTesting(16.f / 9.f);
    Visuals->SettleBattleCameraForTesting();
    if (!Fixture.Command(*this, ChangeTarget)) { return false; }
    uint64 TargetHash = Domain.StateHash();
    Visuals->RefreshState();
    TestEqual(TEXT("A real target change drives the next adaptive combat frame"),
        Visuals->GetBattleFramingTargetShipIdForTesting(), SecondTarget);
    const float BeforeTargetDistance = Visuals->GetBattleDistance();
    const FVector BeforeTargetFocus = Visuals->GetBattleFocusWorldPosition();
    TestTrue(TEXT("A real target change starts a fresh eased camera travel"),
        Visuals->IsBattleCameraTravelActiveForTesting());
    TestTrue(TEXT("Starting a target-change trip does not jump the camera in the first frame"),
        FMath::IsNearlyEqual(Visuals->GetBattleDistance(), BeforeTargetDistance, .01f)
        && Visuals->GetBattleFocusWorldPosition().Equals(BeforeTargetFocus, .1));
    if (!SampleTravel(TEXT("16:9 target change"), 1280, 720, true)) { return false; }
    TestEqual(TEXT("Interpolating a real target change preserves the command's authority"),
        Domain.StateHash(), TargetHash);

    Visuals->SetBattleFramingAspectRatioForTesting(2520.f / 1080.f);
    Visuals->SettleBattleCameraForTesting();
    ChangeTarget.TargetShipId = FirstTarget;
    if (!Fixture.Command(*this, ChangeTarget)) { return false; }
    TargetHash = Domain.StateHash();
    Visuals->RefreshState();
    if (!SampleTravel(TEXT("21:9 target change"), 2520, 1080, true)) { return false; }
    TestEqual(TEXT("The 21:9 target interpolation preserves the command's authority"),
        Domain.StateHash(), TargetHash);

    Visuals->SetBattleFramingAspectRatioForTesting(1280.f / 960.f);
    Visuals->SettleBattleCameraForTesting();
    ChangeTarget.TargetShipId = SecondTarget;
    if (!Fixture.Command(*this, ChangeTarget)) { return false; }
    TargetHash = Domain.StateHash();
    Visuals->RefreshState();
    if (!SampleTravel(TEXT("4:3 target change"), 1280, 960, true)) { return false; }
    TestEqual(TEXT("The 4:3 target interpolation preserves the command's authority"),
        Domain.StateHash(), TargetHash);

    // A second real target command lands in the middle of this trip. It must
    // replace the live interpolation without snapping and remain safe over its
    // own full sampled path.
    Visuals->SetBattleFramingAspectRatioForTesting(16.f / 9.f);
    Visuals->SettleBattleCameraForTesting();
    ChangeTarget.TargetShipId = FirstTarget;
    if (!Fixture.Command(*this, ChangeTarget)) { return false; }
    Visuals->RefreshState();
    Visuals->AdvanceBattleCameraForTesting(Visuals->GetBattleCameraTravelDurationForTesting() * .35f);
    const float MidFlightDistance = Visuals->GetBattleDistance();
    const FVector MidFlightFocus = Visuals->GetBattleFocusWorldPosition();
    ChangeTarget.TargetShipId = SecondTarget;
    if (!Fixture.Command(*this, ChangeTarget)) { return false; }
    Visuals->RefreshState();
    TestTrue(TEXT("A target change during travel retargets the live trip"),
        Visuals->IsBattleCameraTravelActiveForTesting());
    TestEqual(TEXT("The retargeted trip exposes the new real target"),
        Visuals->GetBattleFramingTargetShipIdForTesting(), SecondTarget);
    TestTrue(TEXT("Retargeting mid-flight does not jump the camera"),
        FMath::IsNearlyEqual(Visuals->GetBattleDistance(), MidFlightDistance, .01f)
        && Visuals->GetBattleFocusWorldPosition().Equals(MidFlightFocus, .1));
    if (!SampleTravel(TEXT("16:9 target change during travel"), 1280, 720, true)) { return false; }

    // Manual interruption in the middle of a trip: it stops immediately, sets
    // the pin, and later target changes cannot restart the camera.
    Visuals->SetBattleFramingAspectRatioForTesting(21.f / 9.f);
    Visuals->SettleBattleCameraForTesting();
    ChangeTarget.TargetShipId = FirstTarget;
    if (!Fixture.Command(*this, ChangeTarget)) { return false; }
    Visuals->RefreshState();
    Visuals->AdvanceBattleCameraForTesting(Visuals->GetBattleCameraTravelDurationForTesting() * .4f);
    const float DistanceAtAbort = Visuals->GetBattleDistance();
    Visuals->ZoomBattle(1.f);
    const float PinnedDistance = Visuals->GetBattleDistance();
    const FVector PinnedFocus = Visuals->GetBattleFocusWorldPosition();
    TestFalse(TEXT("Manual production zoom aborts the travel immediately"),
        Visuals->IsBattleCameraTravelActiveForTesting());
    TestTrue(TEXT("Manual production zoom actually changes the interrupted distance"),
        PinnedDistance < DistanceAtAbort);
    TestFalse(TEXT("Manual camera input keeps adaptive framing disabled"),
        Visuals->IsBattleFramingAutomaticForTesting());
    Visuals->AdvanceBattleCameraForTesting(2.f);
    TestTrue(TEXT("A settled aborted trip cannot resume after two presentation seconds"),
        FMath::IsNearlyEqual(Visuals->GetBattleDistance(), PinnedDistance, .01f)
        && Visuals->GetBattleFocusWorldPosition().Equals(PinnedFocus, .1));
    ChangeTarget.TargetShipId = SecondTarget;
    if (!Fixture.Command(*this, ChangeTarget)) { return false; }
    Visuals->RefreshState();
    TestEqual(TEXT("A later target change cannot undo the manual camera distance pin"),
        Visuals->GetBattleDistance(), PinnedDistance);
    TestTrue(TEXT("A later target change cannot undo the manual camera focus pin"),
        Visuals->GetBattleFocusWorldPosition().Equals(PinnedFocus, .1));
    TestFalse(TEXT("A later target change cannot make the aborted trip automatic again"),
        Visuals->IsBattleFramingAutomaticForTesting());
    return true;
}

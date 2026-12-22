#include "Misc/AutomationTest.h"
#include "Tests/AutomationEditorCommon.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "HAL/FileManager.h"
#include "Misc/Guid.h"
#include "Misc/Paths.h"
#include "Misc/ScopeExit.h"
#include "PaxCampaignSubsystem.h"
#include "PaxCampaignVisualsActor.h"
#include "PaxDamageDirectionWidget.h"
#include "PaxShipVisualComponent.h"
#include "UObject/Script.h"
#include "UObject/StrongObjectPtr.h"
#include "UObject/Class.h"
#include "UObject/UObjectGlobals.h"
#include "EngineUtils.h"
#include "NiagaraComponent.h"
#include "NiagaraComponentPool.h"
#include "NiagaraSystem.h"
#include "Camera/CameraComponent.h"
#include "PaxSharedCombatPresentation.h"
#include "PaxUiMotion.h"
#include "PaxUiTheme.h"
#include "Materials/MaterialInterface.h"
#include "HAL/PlatformProcess.h"
#include "Engine/Engine.h"
#include "PaxGameUserSettings.h"
#include "PaxGameAudioSubsystem.h"
#include "PaxUiTestSettings.h"

namespace
{
    // Only initial conditions are arranged here. Battle detection, targeting,
    // movement orders, firing, damage and the journal all use production code.
    bool GrantVisualFixtureTech(FAutomationTestBase& Test, FPaxCampaign& Domain,
        int32 Owner, const char* Key)
    {
        const auto* Tech = FPaxResearchCatalog::TechByKey(Key);
        if (!Tech) { Test.AddError(FString::Printf(TEXT("Missing fixture technology: %s"), UTF8_TO_TCHAR(Key))); return false; }
        if (Domain.HasTech(Owner, Tech->Id)) { return true; }
        for (int32 Id : Tech->Prerequisites)
        {
            const auto* Prerequisite = FPaxResearchCatalog::Tech(Id);
            if (!Prerequisite || !GrantVisualFixtureTech(Test, Domain, Owner, Prerequisite->Key.c_str())) { return false; }
        }
        auto& State = const_cast<FPaxCampaignState&>(Domain.GetState());
        State.Empires[Owner].CompletedTechIds.push_back(Tech->Id);
        Domain.InvalidateDerivedStats();
        return true;
    }

    struct FCombatFeedbackVisualFixture
    {
        TStrongObjectPtr<UGameInstance> Instance{NewObject<UGameInstance>(GetTransientPackage())};
        TStrongObjectPtr<UPaxCampaignSubsystem> Session{NewObject<UPaxCampaignSubsystem>(Instance.Get())};
        TWeakObjectPtr<APaxCampaignVisualsActor> Visuals;
        int32 KineticId = 0, TorpedoId = 0, BattleId = 0;

        ~FCombatFeedbackVisualFixture()
        {
            if (auto* Actor = Visuals.Get()) { Actor->BindCampaign(nullptr, nullptr); Actor->Destroy(); }
        }

        bool Initialize(FAutomationTestBase& Test, int32 FeedbackVersion, bool bMixedWeapons, const char* TargetHullKey = nullptr)
        {
            UWorld* World = FAutomationEditorCommonUtils::CreateNewMap();
            if (!World) { Test.AddError(TEXT("Visual fixture world is missing")); return false; }
            FPaxCampaignSetup Setup;
            Setup.bExpandedCatalog = true; Setup.PhysicalWorldVersion = 1;
            Setup.PlayerRace.PresetId = 2; Setup.CombatFeedbackVersion = FeedbackVersion;
            if (!Session->NewCampaign(Setup)) { Test.AddError(Session->GetLastError()); return false; }
            Session->SetAutoPauseMaskForTesting(0);
            if (!Session->SetEmpireAIForTesting(1, false)) { Test.AddError(TEXT("Fixture AI could not be disabled")); return false; }
            auto& Domain = *const_cast<FPaxCampaign*>(Session->GetCampaign());
            const auto* Kinetic = FPaxResearchCatalog::TechByKey("waf_kinetik_1");
            const auto* Torpedo = FPaxResearchCatalog::TechByKey("waf_torpedo_1");
            const auto* Reactor = FPaxResearchCatalog::TechByKey("energie_reaktor_8");
            const auto* LeftHull = FPaxResearchCatalog::HullByKey("sh_schlachtschiff");
            const auto* RightHull = FPaxResearchCatalog::HullByKey(TargetHullKey ? TargetHullKey : "sh_org_weltkoerper");
            if (!Kinetic || !Torpedo || !Reactor || !LeftHull || !RightHull)
            { Test.AddError(TEXT("Canonical visual fixture equipment is missing")); return false; }
            KineticId = 20000 + Kinetic->Id; TorpedoId = 20000 + Torpedo->Id;
            int32 Designs[2] = {};
            for (int32 Owner = 0; Owner != 2; ++Owner)
            {
                const auto* Hull = Owner == 0 ? LeftHull : RightHull;
                const auto* HullTech = FPaxResearchCatalog::Tech(Hull->RequiredTechId);
                if (!HullTech || !GrantVisualFixtureTech(Test, Domain, Owner, HullTech->Key.c_str())
                    || !GrantVisualFixtureTech(Test, Domain, Owner, "energie_reaktor_8")) { return false; }
                FPaxCampaignCommand Command;
                Command.Kind = EPaxCampaignCommandKind::Design;
                Command.Name = Owner == 0 ? "Visual source" : "Visual target";
                Command.HullId = Hull->Id; Command.CoreId = 10000 + Reactor->Id;
                if (Owner == 0)
                {
                    if (!GrantVisualFixtureTech(Test, Domain, Owner, "waf_kinetik_1")
                        || (bMixedWeapons && !GrantVisualFixtureTech(Test, Domain, Owner, "waf_torpedo_1"))) { return false; }
                    if (bMixedWeapons) { Command.ModuleIds.push_back(TorpedoId); }
                    Command.ModuleIds.push_back(KineticId);
                }
                const auto Result = Session->ApplyAuthorityCommand(Command, Owner);
                if (!Result) { Test.AddError(UTF8_TO_TCHAR(Result.Message.c_str())); return false; }
                Designs[Owner] = Result.EntityId;
            }
            auto& State = const_cast<FPaxCampaignState&>(Domain.GetState());
            State.Ships.clear(); State.Jobs.clear(); State.Battles.clear(); State.Fleets.clear();
            for (int32 Owner = 0; Owner != 2; ++Owner)
            {
                FPaxCampaignShip Ship;
                Ship.Id = Owner + 1; Ship.OwnerEmpireId = Owner; Ship.SystemId = 1;
                Ship.DesignId = Designs[Owner]; Ship.DesignRevision = 1;
                const auto* Design = Domain.FindDesign(Ship.DesignId, Ship.DesignRevision);
                if (!Design) { Test.AddError(TEXT("Real design command did not create its revision")); return false; }
                Ship.Hull = Ship.MaxHull = Domain.GetDesignHull(*Design);
                Ship.Shield = Ship.MaxShield = Domain.GetDesignShield(*Design);
                Ship.DisabledUntilTick = 10;
                State.Ships.push_back(Ship);
            }
            State.NextShipId = 3; State.NextBattleId = 1;
            Session->AdvanceForTesting(.25);
            if (!Test.TestTrue(TEXT("Production detection creates the actual hostile battle"),
                State.Battles.size() == 1 && State.Battles.front().bActive)) { return false; }
            BattleId = State.Battles.front().Id;
            for (auto& Ship : State.Ships)
            {
                Ship.BattleX = Ship.OwnerEmpireId == 0 ? -1000 : 1000; Ship.BattleY = 0;
                Ship.CooldownTicks = 0; Ship.DisabledUntilTick = Ship.OwnerEmpireId == 0 ? 0 : 10000;
                Ship.Ammo = Ship.OwnerEmpireId == 0 && bMixedWeapons ? 0 : 100;
            }
            for (int32 Owner = 0; Owner != 2; ++Owner)
            {
                FPaxCampaignCommand Command;
                Command.Kind = EPaxCampaignCommandKind::Target;
                Command.ShipId = Owner + 1; Command.TargetShipId = Owner == 0 ? 2 : 1;
                auto Result = Session->ApplyAuthorityCommand(Command, Owner);
                if (!Result) { Test.AddError(UTF8_TO_TCHAR(Result.Message.c_str())); return false; }
                Command = {}; Command.Kind = EPaxCampaignCommandKind::BattleMove;
                Command.ShipId = Owner + 1; Command.X = Owner == 0 ? -1000 : 1000;
                Result = Session->ApplyAuthorityCommand(Command, Owner);
                if (!Result) { Test.AddError(UTF8_TO_TCHAR(Result.Message.c_str())); return false; }
            }
            Visuals = World->SpawnActor<APaxCampaignVisualsActor>();
            if (!Visuals.IsValid()) { Test.AddError(TEXT("Actual campaign renderer could not spawn")); return false; }
            // A galaxy actor is unnecessary: battle positions have a production
            // null-map path. This also keeps the test independent of planet assets.
            Visuals->BindCampaign(Session.Get(), nullptr);
            Visuals->SetBattleView(BattleId);
            return Test.TestTrue(TEXT("Both actual participant assemblies are present"), Visuals->GetLiveVisualCount() == 2);
        }

        UInstancedStaticMeshComponent* Pool(FName Name = TEXT("LiveEffectPool")) const
        {
            TArray<UInstancedStaticMeshComponent*> Components; Visuals->GetComponents(Components);
            for (auto* Component : Components)
            { if (Component && Component->GetFName() == Name) { return Component; } }
            return nullptr;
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

    TArray<FTransform> ReadPoolTransforms(UInstancedStaticMeshComponent* Pool)
    {
        TArray<FTransform> Result;
        if (Pool)
        {
            for (int32 Index = 0; Index < Pool->GetInstanceCount(); ++Index)
            {
                FTransform Transform;
                if (Pool->GetInstanceTransform(Index, Transform, false)) { Result.Add(Transform); }
            }
        }
        return Result;
    }
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxCampaignBurstDistanceCurveTest,
    "Pax.Campaign.Visual.BurstDistanceCurve",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FPaxCampaignBurstDistanceCurveTest::RunTest(const FString&)
{
    using A=APaxCampaignVisualsActor;
    const double Reference=A::BurstReferenceDistanceCm,WideTanHalf=.4663077; // FOV 50 degrees
    TestTrue(TEXT("The authored framing keeps the authored burst size"),
        FMath::IsNearlyEqual(A::DistanceScaleFor(Reference),1.,1.e-9));
    TestTrue(TEXT("Nearest zoom is clamped instead of shrinking to nothing"),
        FMath::IsNearlyEqual(A::DistanceScaleFor(700.),A::BurstMinDistanceScale,.001));
    TestTrue(TEXT("Farthest zoom stays inside the authored ceiling"),
        A::DistanceScaleFor(45000.)>=2.1&&A::DistanceScaleFor(45000.)<=A::BurstMaxDistanceScale+.001);
    TestTrue(TEXT("The curve grows monotonically with camera distance"),
        A::DistanceScaleFor(4000.)<A::DistanceScaleFor(12000.)
        &&A::DistanceScaleFor(12000.)<A::DistanceScaleFor(30000.));
    const double NearScreen=A::DistanceScaleFor(700.)/700.,RefScreen=1./Reference,
        FarScreen=A::DistanceScaleFor(45000.)/45000.;
    TestTrue(TEXT("No monster sprite at the nearest zoom"),NearScreen<=RefScreen*3.);
    TestTrue(TEXT("The kill still reads at the farthest zoom"),FarScreen>=RefScreen*.8);
    constexpr double KillEnvelopeCm=2600.;
    const double NearFraction=KillEnvelopeCm*A::DistanceScaleFor(700.)/700./WideTanHalf;
    const double MidFraction=KillEnvelopeCm*A::DistanceScaleFor(Reference)/Reference/WideTanHalf;
    const double FarFraction=KillEnvelopeCm*A::DistanceScaleFor(45000.)/45000./WideTanHalf;
    TestTrue(TEXT("The kill envelope does not swallow the near view"),NearFraction<.7);
    TestTrue(TEXT("The mid framing is unchanged"),FMath::IsNearlyEqual(MidFraction,.2788,.002));
    TestTrue(TEXT("The kill envelope stays visible in the far overview"),FarFraction>.02);
    // Endpoint contract used by the capture evidence: the extreme near zoom is
    // clamped hard, the extreme far zoom roughly doubles the authored burst.
    TestTrue(TEXT("700 cm hits the near clamp"),FMath::IsNearlyEqual(A::DistanceScaleFor(700.),A::BurstMinDistanceScale,.0005));
    TestTrue(TEXT("45000 cm keeps the far burst larger than the authored size"),A::DistanceScaleFor(45000.)>2.1);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxCampaignParticleLibraryTest,
    "Pax.Campaign.Visual.CampaignParticleLibrary",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FPaxCampaignParticleLibraryTest::RunTest(const FString&)
{
    const auto Loads=[](const TCHAR* Path){auto* Asset=LoadObject<UObject>(nullptr,Path);return Asset&&Asset->GetClass()->GetName()==TEXT("NiagaraSystem");};
    TestTrue(TEXT("Campaign explosion burst loads"),Loads(TEXT("/Game/Pax/VFX/NS_Campaign_Explosion.NS_Campaign_Explosion")));
    TestTrue(TEXT("Campaign impact spark loads"),Loads(TEXT("/Game/Pax/VFX/NS_Campaign_Impact.NS_Campaign_Impact")));
    TestTrue(TEXT("Campaign shield ripple loads"),Loads(TEXT("/Game/Pax/VFX/NS_Campaign_ShieldImpact.NS_Campaign_ShieldImpact")));
    TestTrue(TEXT("Campaign engine plume loads"),Loads(TEXT("/Game/Pax/VFX/NS_Campaign_Engine.NS_Campaign_Engine")));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxCampaignBurstSpawnTest,
    "Pax.Campaign.Visual.CampaignBurstSpawn",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FPaxCampaignBurstSpawnTest::RunTest(const FString&)
{
    FCombatFeedbackVisualFixture Fixture;
    if (!Fixture.Initialize(*this, 1, false, "sh_org_kokon")) { return false; }
    auto& State = const_cast<FPaxCampaignState&>(Fixture.Session->GetCampaign()->GetState());
    UWorld* World = Fixture.Visuals->GetWorld();
    const auto CountSystem = [World](const TCHAR* Name)
    {
        int32 Count = 0;
        for (TActorIterator<AActor> It(World); It; ++It)
        {
            TArray<UNiagaraComponent*> Components; It->GetComponents(Components);
            for (UNiagaraComponent* Component : Components)
            {
                if (Component && Component->GetAsset() && Component->GetAsset()->GetName() == Name) { ++Count; }
            }
        }
        return Count;
    };
    TestTrue(TEXT("Battle view starts real engine plumes on both participants"),
        CountSystem(TEXT("NS_Campaign_Engine")) >= 2);

    const int32 TargetId = State.Ships[1].Id;
    const auto TargetAlive = [&State, TargetId]()
    {
        for (const auto& Ship : State.Ships) { if (Ship.Id == TargetId) { return Ship.Hull > 0; } }
        return false;
    };
    FPaxCampaignCommand Close;
    Close.Kind = EPaxCampaignCommandKind::Tactic;
    Close.ShipId = State.Ships[0].Id; Close.Tactic = EPaxCampaignTactic::Breakthrough;
    if (!Fixture.Session->ApplyAuthorityCommand(Close, 0))
    { AddError(TEXT("The real breakthrough command was rejected")); return false; }
    const auto CountExplosionSystems = [World]()
    {
        int32 Count = 0;
        for (TActorIterator<AActor> It(World); It; ++It)
        {
            TArray<UNiagaraComponent*> Components; It->GetComponents(Components);
            for (UNiagaraComponent* Component : Components)
            {
                // The kill carries one palette per weapon family, so the family
                // suffixes must all count as the destruction burst.
                if (Component && Component->GetAsset()
                    && Component->GetAsset()->GetName().StartsWith(TEXT("NS_Campaign_Explosion"))) { ++Count; }
            }
        }
        return Count;
    };
    int32 PeakImpacts = 0, PeakExplosions = 0;
    const auto Sample = [&]()
    {
        PeakImpacts = FMath::Max(PeakImpacts,
            CountSystem(TEXT("NS_Campaign_Impact"))+CountSystem(TEXT("NS_Campaign_ShieldImpact")));
        PeakExplosions = FMath::Max(PeakExplosions, CountExplosionSystems());
    };
    int32 Ticks = 0;
    for (; Ticks < 20000 && TargetAlive(); ++Ticks)
    {
        Fixture.Session->AdvanceForTesting(.25);
        Fixture.Visuals->AdvancePresentationForTesting(.25);
        if (Ticks % 4 == 0) { Sample(); }
    }
    Sample();
    int32 FixtureShots = 0;
    for (const auto& Shot : State.CombatShotJournal) { if (Shot.BattleId == Fixture.BattleId) { ++FixtureShots; } }
    uint64 RemainingHull = 0;
    for (const auto& Ship : State.Ships) { if (Ship.Id == TargetId) { RemainingHull = Ship.Hull; } }
    AddInfo(FString::Printf(TEXT("BurstFight ticks=%d shots=%d targetHull=%llu ammo=%d impacts=%d explosions=%d"),
        Ticks, FixtureShots, RemainingHull, State.Ships[0].Ammo, PeakImpacts, PeakExplosions));
    TestFalse(TEXT("Real simulation ticks destroy the hostile target"), TargetAlive());
    TestTrue(TEXT("The real fight resolves at least one impact burst"), PeakImpacts >= 1);
    TestTrue(TEXT("The real destruction spawns the explosion burst"), PeakExplosions >= 1);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxCombatJuiceImpulseTest,
    "Pax.Campaign.Visual.CombatJuiceImpulse",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FPaxCombatJuiceImpulseTest::RunTest(const FString&)
{
    FCombatFeedbackVisualFixture Fixture;
    if (!Fixture.Initialize(*this, 1, false)) { return false; }
    auto& State = const_cast<FPaxCampaignState&>(Fixture.Session->GetCampaign()->GetState());
    const auto& Source = State.Ships[0];
    const auto& Target = State.Ships[1];
    FPaxCampaignShotRecord Hit;
    Hit.Sequence = State.NextCombatShotSequence++;
    Hit.FireTick = State.Tick; Hit.BattleId = Fixture.BattleId;
    Hit.SourceShipId = Source.Id; Hit.SourceEmpireId = Source.OwnerEmpireId;
    Hit.TargetShipId = Target.Id; Hit.TargetEmpireId = Target.OwnerEmpireId;
    Hit.WeaponModuleId = Fixture.KineticId;
    Hit.SourceX = Source.BattleX; Hit.SourceY = Source.BattleY;
    Hit.TargetX = Target.BattleX; Hit.TargetY = Target.BattleY;
    Hit.bHit = true; Hit.HullDamage = 1;
    State.CombatShotJournal.push_back(Hit);
    Fixture.Visuals->AdvancePresentationForTesting(0.f);
    Fixture.Visuals->AdvancePresentationForTesting(.10f);
    Fixture.Visuals->AdvancePresentationForTesting(.05f);
    // The lens impulse is applied on the following presentation frame.
    Fixture.Visuals->AdvancePresentationForTesting(0.f);

    const auto VisibleExplosions = [&]()
    {
        int32 Count = 0;
        for (const FTransform& Transform : ReadPoolTransforms(Fixture.Pool(TEXT("ExplosionPool"))))
        { if (!Transform.GetScale3D().IsNearlyZero()) { ++Count; } }
        return Count;
    };
    TestTrue(TEXT("A resolved hit adds a core flash and shockwave disc"), VisibleExplosions() >= 2);
    TestTrue(TEXT("A resolved hit punches the battle lens"), Fixture.Visuals->GetBattlePunch() > 0.f);
    TestTrue(TEXT("The punched lens widens the battle field of view"),
        Fixture.Visuals->GetBattleCamera()->FieldOfView > 50.f);

    Fixture.Visuals->AdvancePresentationForTesting(1.5f);
    TestTrue(TEXT("The lens impulse settles to zero"), Fixture.Visuals->GetBattlePunch() <= KINDA_SMALL_NUMBER);
    TestTrue(TEXT("The battle field of view returns to its authored value"),
        FMath::IsNearlyEqual(Fixture.Visuals->GetBattleCamera()->FieldOfView, 50.f, .01f));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxCombatFeedbackAmmoFilteredVisualTest,
    "Pax.Campaign.Feedback.Visual.AmmoFilteredSlot",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FPaxCombatFeedbackAmmoFilteredVisualTest::RunTest(const FString& Parameters)
{
    FCombatFeedbackVisualFixture Fixture;
    if (!Fixture.Initialize(*this, 1, true)) { return false; }
    Fixture.Session->AdvanceForTesting(.25);
    Fixture.Visuals->AdvancePresentationForTesting(0.f);
    const auto& Domain = *Fixture.Session->GetCampaign();
    int32 SourceShots = 0;
    for (const auto& Shot : Domain.GetCombatShotJournal())
    {
        if (Shot.SourceShipId != 1) { continue; }
        ++SourceShots;
        TestTrue(TEXT("Only the actual kinetic slot fires while the adjacent torpedo has no ammunition"),
            Shot.WeaponModuleId == Fixture.KineticId && Shot.SlotIndex == 1 && Shot.SalvoIndex == 0);
    }
    if (!TestEqual(TEXT("The production journal contains exactly one real source salvo"), SourceShots, 1)) { return false; }
    const auto* Source = Domain.FindShip(1);
    if (!TestTrue(TEXT("Real fire raises the common ship cooldown while ammunition remains empty"),
        Source && Source->CooldownTicks > 0 && Source->Ammo == 0)) { return false; }
    auto* Pool = Fixture.Pool(); auto* Assembly = Fixture.ShipVisual(1);
    if (!TestNotNull(TEXT("The actual pooled effects component exists"), Pool)
        || !TestNotNull(TEXT("The actual firing assembly exists"), Assembly)) { return false; }
    FTransform TorpedoMuzzle, KineticMuzzle; FVector Target;
    if (!TestTrue(TEXT("Both installed slots have distinct real world muzzles"),
        Assembly->GetMuzzleTransform(0, TorpedoMuzzle) && Assembly->GetMuzzleTransform(1, KineticMuzzle)
        && !TorpedoMuzzle.GetLocation().Equals(KineticMuzzle.GetLocation(), .1))
        || !Fixture.Visuals->GetShipWorldPosition(2, Target)) { return false; }
    // This is the erroneous, observable old cooldown-derived torpedo beam.
    // Do not prescribe the replacement kinetic projectile/beam's visual shape.
    const FVector UnfiredBeamMidpoint = (TorpedoMuzzle.GetLocation() + Target) * .5;
    bool bUnfiredTorpedoEffect = false;
    for (int32 Index = 0; Index < Pool->GetInstanceCount(); ++Index)
    {
        FTransform Transform;
        if (Pool->GetInstanceTransform(Index, Transform, true) && !Transform.GetScale3D().IsNearlyZero()
            && Transform.GetLocation().Equals(UnfiredBeamMidpoint, .01)) { bUnfiredTorpedoEffect = true; }
    }
    TestTrue(TEXT("A genuine kinetic shot produces live presentation"), Fixture.Visuals->GetEffectCount() > 0);
    TestFalse(TEXT("An empty-ammunition torpedo must not acquire a beam merely because another slot raised the common cooldown"), bUnfiredTorpedoEffect);
    TestTrue(TEXT("Real effect storage and activity stay within the global 200-slot budget"),
        Pool->GetInstanceCount() <= APaxCampaignVisualsActor::EffectCapacity
        && Fixture.Visuals->GetEffectCount() <= APaxCampaignVisualsActor::EffectCapacity);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxCombatProjectileArrivalTest,
    "Pax.Campaign.Feedback.Visual.ProjectileArrival",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FPaxCombatProjectileArrivalTest::RunTest(const FString&)
{
    FCombatFeedbackVisualFixture Fixture;
    if (!Fixture.Initialize(*this, 1, false)) { return false; }
    auto& State = const_cast<FPaxCampaignState&>(Fixture.Session->GetCampaign()->GetState());
    const auto& Source = State.Ships[0];
    const auto& Target = State.Ships[1];
    FPaxCampaignShotRecord Hit;
    Hit.Sequence = State.NextCombatShotSequence++;
    Hit.FireTick = State.Tick;
    Hit.BattleId = Fixture.BattleId;
    Hit.SourceShipId = Source.Id;
    Hit.SourceEmpireId = Source.OwnerEmpireId;
    Hit.TargetShipId = Target.Id;
    Hit.TargetEmpireId = Target.OwnerEmpireId;
    Hit.WeaponModuleId = Fixture.KineticId;
    Hit.SourceX = Source.BattleX;
    Hit.SourceY = Source.BattleY;
    Hit.TargetX = Target.BattleX;
    Hit.TargetY = Target.BattleY;
    Hit.bHit = true;
    Hit.HullDamage = 1;
    State.CombatShotJournal.push_back(Hit);

    const auto Visible = [](UInstancedStaticMeshComponent* Pool)
    {
        return ReadPoolTransforms(Pool).ContainsByPredicate([](const FTransform& Transform)
        {
            return !Transform.GetScale3D().IsNearlyZero();
        });
    };
    Fixture.Visuals->AdvancePresentationForTesting(0.f);
    TestTrue(TEXT("The projectile appears when the recorded shot is received"), Visible(Fixture.Pool()));
    TestFalse(TEXT("A kinetic hit has no impact spark at launch"), Visible(Fixture.Pool(TEXT("HullImpactPool"))));
    Fixture.Visuals->AdvancePresentationForTesting(.10f);
    Fixture.Session->SetUserPaused(true);
    Fixture.Visuals->AdvancePresentationForTesting(2.f);
    TestTrue(TEXT("Pausing freezes the projectile in flight"), Visible(Fixture.Pool()));
    TestFalse(TEXT("The paused projectile cannot trigger its impact"), Visible(Fixture.Pool(TEXT("HullImpactPool"))));
    Fixture.Session->SetUserPaused(false);
    Fixture.Visuals->AdvancePresentationForTesting(.05f);
    TestFalse(TEXT("The projectile leaves its pool after contacting the target"), Visible(Fixture.Pool()));
    TestTrue(TEXT("The impact pool lights up when the projectile lands"), Visible(Fixture.Pool(TEXT("HullImpactPool"))));

    Fixture.Visuals->AdvancePresentationForTesting(.25f);
    Fixture.Session->SetSpeed(4);
    Hit.Sequence = State.NextCombatShotSequence++;
    State.CombatShotJournal.push_back(Hit);
    Fixture.Visuals->AdvancePresentationForTesting(.05f);
    TestTrue(TEXT("A long frame at fourfold speed still presents a newly launched projectile"), Visible(Fixture.Pool()));
    TestFalse(TEXT("A single long frame cannot combine launch and impact"), Visible(Fixture.Pool(TEXT("HullImpactPool"))));
    Fixture.Visuals->AdvancePresentationForTesting(.05f);
    TestTrue(TEXT("The fast projectile hits on a later frame"), Visible(Fixture.Pool(TEXT("HullImpactPool"))));

    Fixture.Session->SetSpeed(1);
    // Let the preceding, deliberately longer impact finish before testing
    // whether filling the projectile pool advances a new impact.
    Fixture.Visuals->AdvancePresentationForTesting(.35f);
    Hit.Sequence = State.NextCombatShotSequence++;
    State.CombatShotJournal.push_back(Hit);
    Hit.bHit = false;
    Hit.HullDamage = 0;
    auto* Kinetics = Fixture.Pool();
    for (int32 Index=0; Index<Kinetics->GetInstanceCount(); ++Index)
    {
        Hit.Sequence = State.NextCombatShotSequence++;
        State.CombatShotJournal.push_back(Hit);
    }
    Fixture.Visuals->AdvancePresentationForTesting(0.f);
    TestFalse(TEXT("A full projectile pool does not advance an earlier hit"), Visible(Fixture.Pool(TEXT("HullImpactPool"))));
    Fixture.Visuals->AdvancePresentationForTesting(.08f);
    Fixture.Visuals->AdvancePresentationForTesting(.08f);
    TestTrue(TEXT("A visual overflow does not discard a hit already in flight"), Visible(Fixture.Pool(TEXT("HullImpactPool"))));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxSeparatedHullShotAnchorsTest,
    "Pax.Campaign.Feedback.Visual.SeparatedHullShotAnchors",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FPaxSeparatedHullShotAnchorsTest::RunTest(const FString&)
{
    FCombatFeedbackVisualFixture Fixture;
    if (!Fixture.Initialize(*this, 1, false)) { return false; }
    auto& State = const_cast<FPaxCampaignState&>(Fixture.Session->GetCampaign()->GetState());
    State.Ships[0].BattleX = State.Ships[1].BattleX = 0;
    State.Ships[0].BattleY = State.Ships[1].BattleY = 0;
    Fixture.Visuals->RefreshState();
    FTransform Muzzle;
    FVector Source, Target;
    auto* SourceVisual = Fixture.ShipVisual(State.Ships[0].Id);
    if (!TestTrue(TEXT("The separated visible ships and real muzzle are available"),
        SourceVisual && SourceVisual->GetMuzzleTransform(0, Muzzle)
        && Fixture.Visuals->GetShipWorldPosition(State.Ships[0].Id, Source)
        && Fixture.Visuals->GetShipWorldPosition(State.Ships[1].Id, Target))) { return false; }
    if (!TestTrue(TEXT("The coincident authority positions have distinct visual positions"),
        FVector::Dist(Source, Target) > 1.)) { return false; }
    FPaxCampaignShotRecord Shot;
    Shot.Sequence = State.NextCombatShotSequence++; Shot.FireTick = State.Tick;
    Shot.BattleId = Fixture.BattleId; Shot.SourceShipId = State.Ships[0].Id; Shot.SourceEmpireId = 0;
    Shot.TargetShipId = State.Ships[1].Id; Shot.TargetEmpireId = 1; Shot.WeaponModuleId = Fixture.KineticId;
    Shot.SourceX = Shot.SourceY = Shot.TargetX = Shot.TargetY = 0;
    Shot.bHit = true; Shot.HullDamage = 1;
    State.CombatShotJournal.push_back(Shot);
    Fixture.Visuals->AdvancePresentationForTesting(0.f);
    auto* ProjectilePool = Fixture.Pool();
    const auto Starts = ReadPoolTransforms(ProjectilePool);
    const bool bAtMuzzle = Starts.ContainsByPredicate([&](const FTransform& Transform)
    {
        return !Transform.GetScale3D().IsNearlyZero() && FVector::Dist(
            ProjectilePool->GetComponentTransform().TransformPosition(Transform.GetLocation()), Muzzle.GetLocation()) < 2.;
    });
    TestTrue(TEXT("The recorded projectile starts at the displaced model's actual muzzle"), bAtMuzzle);
    Fixture.Visuals->AdvancePresentationForTesting(.08f);
    Fixture.Visuals->AdvancePresentationForTesting(.08f);
    auto* ImpactPool = Fixture.Pool(TEXT("HullImpactPool"));
    const auto Impacts = ReadPoolTransforms(ImpactPool);
    const bool bAtTarget = Impacts.ContainsByPredicate([&](const FTransform& Transform)
    {
        return !Transform.GetScale3D().IsNearlyZero() && FVector::Dist(
            ImpactPool->GetComponentTransform().TransformPosition(Transform.GetLocation()), Target) < 3.;
    });
    TestTrue(TEXT("The recorded impact lands at the displaced target's shot-time location"), bAtTarget);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxCombatFeedbackVisualLifecycleTest,
    "Pax.Campaign.Feedback.Visual.LifecycleAndLegacyFallback",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FPaxCombatFeedbackVisualLifecycleTest::RunTest(const FString& Parameters)
{
    FCombatFeedbackVisualFixture Fixture;
    if (!Fixture.Initialize(*this, 1, false)) { return false; }
    Fixture.Session->AdvanceForTesting(.25);
    Fixture.Visuals->AdvancePresentationForTesting(0.f);
    if (!TestTrue(TEXT("A real opted-in firing tick exists before lifecycle checks"),
        Fixture.Session->GetCampaign()->GetLastCombatShotSequence() > 0 && Fixture.Visuals->GetEffectCount() > 0)) { return false; }
    auto* Pool = Fixture.Pool();
    if (!TestNotNull(TEXT("Lifecycle checks inspect actual live effect instances"), Pool)) { return false; }
    const int32 Active = Fixture.Visuals->GetEffectCount();
    const auto Before = ReadPoolTransforms(Pool);
    const uint64 Hash = Fixture.Session->GetCampaign()->StateHash();
    Fixture.Session->SetUserPaused(true);
    Fixture.Session->AdvanceForTesting(2.0);
    Fixture.Visuals->AdvancePresentationForTesting(2.f);
    const auto Paused = ReadPoolTransforms(Pool);
    TestEqual(TEXT("Pause preserves the active effect count"), Fixture.Visuals->GetEffectCount(), Active);
    bool bSameTransforms = Before.Num() == Pool->GetInstanceCount() && Before.Num() == Paused.Num();
    for (int32 Index = 0; bSameTransforms && Index < Before.Num(); ++Index)
    { bSameTransforms = Before[Index].Equals(Paused[Index], .0001); }
    TestTrue(TEXT("Pause freezes actual pooled effect transforms rather than only a counter"), bSameTransforms);
    TestTrue(TEXT("Paused inspection does not advance authoritative gameplay"), Hash == Fixture.Session->GetCampaign()->StateHash());
    Fixture.Session->SetUserPaused(false);
    const uint64 LastSequence = Fixture.Session->GetCampaign()->GetLastCombatShotSequence();
    Fixture.Visuals->BindCampaign(Fixture.Session.Get(), nullptr);
    Fixture.Visuals->SetBattleView(Fixture.BattleId);
    Fixture.Visuals->RefreshState(); Fixture.Visuals->AdvancePresentationForTesting(.01f);
    TestEqual(TEXT("Rebinding primes the cursor without replaying existing journal records"), Fixture.Visuals->GetEffectCount(), 0);
    TestTrue(TEXT("Rebinding does not modify or consume the authoritative journal"),
        LastSequence == Fixture.Session->GetCampaign()->GetLastCombatShotSequence());

    FString SaveScope = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("PaxTests/CombatFeedback"));
    FPaths::NormalizeDirectoryName(SaveScope);
    FString SaveDirectory = FPaths::ConvertRelativePathToFull(SaveScope / FGuid::NewGuid().ToString(EGuidFormats::Digits));
    FPaths::NormalizeDirectoryName(SaveDirectory);
    if (!TestTrue(TEXT("The normalized absolute save fixture is a strict child of its isolated test scope"),
        FPaths::IsUnderDirectory(SaveDirectory, SaveScope) && !SaveDirectory.Equals(SaveScope, ESearchCase::IgnoreCase)))
    { return false; }
    Fixture.Session->SetSaveDirectoryForTesting(SaveDirectory);
    ON_SCOPE_EXIT
    {
        if (FPaths::IsUnderDirectory(SaveDirectory, SaveScope) && !SaveDirectory.Equals(SaveScope, ESearchCase::IgnoreCase))
        { IFileManager::Get().DeleteDirectory(*SaveDirectory, false, true); }
    };
    if (!TestTrue(TEXT("Format-5 lifecycle fixture saves only to its unique test directory"), Fixture.Session->SaveSlot(1))
        || !TestTrue(TEXT("The real save envelope reloads the recorded battle"), Fixture.Session->LoadSlot(1)))
    { AddError(Fixture.Session->GetLastError()); return false; }
    Fixture.Visuals->SetBattleView(Fixture.BattleId);
    Fixture.Visuals->RefreshState(); Fixture.Visuals->AdvancePresentationForTesting(.01f);
    TestEqual(TEXT("Loading a recorded battle does not replay its old salvos"), Fixture.Visuals->GetEffectCount(), 0);
    TestTrue(TEXT("Save/load retains the production shot sequence"),
        LastSequence == Fixture.Session->GetCampaign()->GetLastCombatShotSequence());

    // Existing saves remain feedback0. Their established visual path must
    // survive the new opted-in cursor path even though no journal is recorded.
    FCombatFeedbackVisualFixture Legacy;
    if (!Legacy.Initialize(*this, 0, false)) { return false; }
    Legacy.Session->AdvanceForTesting(.25);
    Legacy.Visuals->AdvancePresentationForTesting(0.f);
    TestTrue(TEXT("The legacy control has no opted-in shot journal"),
        Legacy.Session->GetCampaign()->GetCombatShotJournal().empty());
    TestTrue(TEXT("A real legacy battle still presents its firing ship"), Legacy.Visuals->GetEffectCount() > 0);
    auto* LegacyPool = Legacy.Pool();
    TestTrue(TEXT("The legacy fallback also respects the fixed global effect budget"),
        LegacyPool && LegacyPool->GetInstanceCount() <= APaxCampaignVisualsActor::EffectCapacity
        && Legacy.Visuals->GetEffectCount() <= APaxCampaignVisualsActor::EffectCapacity);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxShieldRippleTintTest,
    "Pax.Campaign.Visual.ShieldRippleTint",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FPaxShieldRippleTintTest::RunTest(const FString&)
{
    // The two identities are readable opposites, and neither is the old fixed cyan.
    const FLinearColor Blue=FPaxSharedCombatPresentation::ShieldRippleTint(0);
    const FLinearColor Orange=FPaxSharedCombatPresentation::ShieldRippleTint(1);
    TestTrue(TEXT("The blue identity stays cool"), Blue.B>Blue.R*1.5f && Blue.B>Blue.G);
    TestTrue(TEXT("The orange identity stays warm"), Orange.R>Orange.B*1.5f && Orange.R>Orange.G);
    TestFalse(TEXT("The two ship identities are not the same colour"), Blue.Equals(Orange,.01f));
    TestFalse(TEXT("A ship front is no longer the fixed cyan"),
        Blue.Equals(FLinearColor(.42f,.78f,1.f),.01f));

    FCombatFeedbackVisualFixture Fixture;
    if(!Fixture.Initialize(*this,1,false,"sh_org_kokon")) { return false; }
    const auto& State=Fixture.Session->GetCampaign()->GetState();
    const int32 OwnShip=State.Ships[0].Id, EnemyShip=State.Ships[1].Id;
    TestTrue(TEXT("An own ship resolves to its hull identity"),
        Fixture.Visuals->ShieldTintForShip(OwnShip).Equals(Blue,.01f));
    TestTrue(TEXT("A hostile ship resolves to the other hull identity"),
        Fixture.Visuals->ShieldTintForShip(EnemyShip).Equals(Orange,.01f));

    // The ripple gate measures the burst against the live framing, so the test has to
    // settle the same stand-off the capture uses before detonating.
    Fixture.Visuals->SetBattleDistanceForTesting(20000.f);
    const UCameraComponent* Camera=Fixture.Visuals->GetBattleCamera();
    TestNotNull(TEXT("The battle camera exists"),Camera);
    // Anchor on the view axis: the ripple gate only draws fronts the shot is aimed at.
    const FVector Anchor=Camera->GetComponentLocation()
        +Camera->GetForwardVector()*double(Fixture.Visuals->GetBattleDistance());
    Fixture.Visuals->SpawnKillBurstForTesting(EPaxSharedCombatKind::Energy,Anchor,120.,EnemyShip);
    TestTrue(TEXT("The shock front wears the struck ship's shield colour"),
        Fixture.Visuals->GetLastRippleTint().Equals(Orange,.01f));
    Fixture.Visuals->SpawnKillBurstForTesting(EPaxSharedCombatKind::Kinetic,Anchor,120.,OwnShip);
    TestTrue(TEXT("A second front keeps the other ship's colour in the same component"),
        Fixture.Visuals->GetLastRippleTint().Equals(Blue,.01f));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxShieldImpactLayerTest,
    "Pax.Campaign.Visual.ShieldImpactLayers",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FPaxShieldImpactLayerTest::RunTest(const FString&)
{
    FCombatFeedbackVisualFixture Fixture;
    if(!Fixture.Initialize(*this,1,false,"sh_org_kokon")) { return false; }
    APaxCampaignVisualsActor* Visuals=Fixture.Visuals.Get();
    const auto& State=Fixture.Session->GetCampaign()->GetState();
    const int32 EnemyShip=State.Ships[1].Id;
    Visuals->SetBattleDistanceForTesting(20000.f);
    const UCameraComponent* Camera=Visuals->GetBattleCamera();
    const FVector Anchor=Camera->GetComponentLocation()
        +Camera->GetForwardVector()*double(Visuals->GetBattleDistance());
    const auto CountSystem=[Visuals](const TCHAR* Name)
    {
        int32 Count=0;
        for(TActorIterator<AActor> It(Visuals->GetWorld());It;++It)
        {
            TArray<UNiagaraComponent*> Components;It->GetComponents(Components);
            for(const UNiagaraComponent* Component:Components)
            {
                if(Component&&Component->IsActive()&&Component->GetAsset()
                    &&Component->GetAsset()->GetName()==Name){++Count;}
            }
        }
        return Count;
    };

    // A hull kill has no shield left to flare: no barrier, no shield burst.
    Visuals->SpawnKillBurstForTesting(EPaxSharedCombatKind::Kinetic,Anchor,120.,EnemyShip,false);
    TestEqual(TEXT("A hull kill draws no barrier ring"),Visuals->GetActiveBarrierRingCountForTesting(),0);
    TestEqual(TEXT("A hull kill spawns no shield burst"),CountSystem(TEXT("NS_Campaign_ShieldImpact")),0);
    TestTrue(TEXT("The hull kill still owns its pressure front"),Visuals->GetActiveRippleCountForTesting()>=1);
    TestTrue(TEXT("The hull kill carries its family detonation"),
        CountSystem(TEXT("NS_Campaign_Explosion_Kinetic"))>=1);

    // A kill that broke a live shield shows the barrier, but the shield burst still
    // belongs to hits: it must not appear on the kill.
    Visuals->SpawnKillBurstForTesting(EPaxSharedCombatKind::Kinetic,Anchor,120.,EnemyShip,true);
    TestTrue(TEXT("A shielded kill shows the barrier ring"),Visuals->GetActiveBarrierRingCountForTesting()>=1);
    TestEqual(TEXT("The shield burst is not a kill layer"),CountSystem(TEXT("NS_Campaign_ShieldImpact")),0);

    // A live shield hit is the one place the shield system belongs.
    const int32 RipplesBefore=Visuals->GetActiveRippleCountForTesting();
    Visuals->SpawnShieldHitForTesting(Anchor,90.,EnemyShip);
    TestEqual(TEXT("A shield hit spawns exactly one shield burst"),CountSystem(TEXT("NS_Campaign_ShieldImpact")),1);
    TestEqual(TEXT("A shield hit opens no pressure front"),Visuals->GetActiveRippleCountForTesting(),RipplesBefore);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxShockwaveReadabilityTest,
    "Pax.Campaign.Visual.ShockwaveReadability",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FPaxShockwaveReadabilityTest::RunTest(const FString&)
{
    FCombatFeedbackVisualFixture Fixture;
    if(!Fixture.Initialize(*this,1,false,"sh_org_kokon")) { return false; }
    auto* Visuals=Fixture.Visuals.Get();
    const auto* Camera=Visuals->GetBattleCamera();
    const FVector Anchor=Camera->GetComponentLocation()+Camera->GetForwardVector()*Visuals->GetBattleDistance();
    const int32 Target=Fixture.Session->GetCampaign()->GetState().Ships[1].Id;
    const uint64 StateBefore=Fixture.Session->GetCampaign()->StateHash();
    Visuals->SpawnKillBurstForTesting(EPaxSharedCombatKind::Kinetic,Anchor,120.,Target,false);
    UInstancedStaticMeshComponent* Front=nullptr;
    TArray<UInstancedStaticMeshComponent*> Components;Visuals->GetComponents(Components);
    for(auto* Component:Components)if(Component->GetFName()==FName(TEXT("RippleDiscs"))){Front=Component;break;}
    if(!TestNotNull(TEXT("The actual hull-break pressure front exists"),Front)) { return false; }
    auto* Material=Front->GetMaterial(0);
    if(!TestNotNull(TEXT("Pressure front uses its real material"),Material)) { return false; }
    float RadiusUV=0.f,HalfWidthUV=0.f,Gain=0.f;
    const bool bProfile=Material->GetScalarParameterValue(FMaterialParameterInfo(TEXT("FrontRadiusUV")),RadiusUV)
        &&Material->GetScalarParameterValue(FMaterialParameterInfo(TEXT("BandHalfWidthUV")),HalfWidthUV)
        &&Material->GetScalarParameterValue(FMaterialParameterInfo(TEXT("FrontGain")),Gain);
    if(TestTrue(TEXT("The rendered ring exposes its actual radial footprint and gain"),bProfile))
    {
        TestTrue(TEXT("The entire smooth ring, including its outer tail, fits inside the sprite with a margin"),
            RadiusUV>0.f&&HalfWidthUV>0.f&&RadiusUV+HalfWidthUV<=.48f);
        TestTrue(TEXT("The centre stays empty for wreck visibility"),RadiusUV-HalfWidthUV>=.30f);
        TestTrue(TEXT("The front has restrained emissive gain"),Gain>0.f&&Gain<=1.8f);
    }
    if(TestTrue(TEXT("Each pressure front owns its own fade channel alongside its three tint channels"),
        Front->NumCustomDataFloats>=4&&Front->PerInstanceSMCustomData.Num()>=4))
    {
        const FLinearColor Tint(Front->PerInstanceSMCustomData[0],Front->PerInstanceSMCustomData[1],Front->PerInstanceSMCustomData[2]);
        const float InitialFade=Front->PerInstanceSMCustomData[3];
        FPlatformProcess::Sleep(.16f);
        Visuals->AdvancePresentationForTesting(.16f);
        const float Faded=Front->PerInstanceSMCustomData[3];
        TestTrue(TEXT("A live front fades before retirement rather than popping off at full brightness"),
            InitialFade>0.f&&InitialFade<=1.f&&Faded>=0.f&&Faded<InitialFade);
        TestTrue(TEXT("Fading preserves the individual receiver tint"),Tint.Equals(FLinearColor(
            Front->PerInstanceSMCustomData[0],Front->PerInstanceSMCustomData[1],Front->PerInstanceSMCustomData[2]),.0001f));
    }
    TestEqual(TEXT("Rendering a hull break does not mutate campaign authority"),Fixture.Session->GetCampaign()->StateHash(),StateBefore);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxShockwaveInstanceIsolationTest,
    "Pax.Campaign.Visual.ShockwaveInstanceIsolation",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FPaxShockwaveInstanceIsolationTest::RunTest(const FString&)
{
    FCombatFeedbackVisualFixture Fixture;
    if(!Fixture.Initialize(*this,1,false,"sh_org_kokon")) { return false; }
    auto* Visuals=Fixture.Visuals.Get();
    const auto* Camera=Visuals->GetBattleCamera();
    const FVector Anchor=Camera->GetComponentLocation()+Camera->GetForwardVector()*Visuals->GetBattleDistance();
    const int32 Target=Fixture.Session->GetCampaign()->GetState().Ships[1].Id;
    const uint64 StateBefore=Fixture.Session->GetCampaign()->StateHash();
    Visuals->SpawnKillBurstForTesting(EPaxSharedCombatKind::Kinetic,Anchor,120.,Target,true);
    UInstancedStaticMeshComponent* Barrier=nullptr;
    TArray<UInstancedStaticMeshComponent*> Components;Visuals->GetComponents(Components);
    for(auto* Component:Components)if(Component->GetFName()==FName(TEXT("BarrierDiscs"))){Barrier=Component;break;}
    if(!TestNotNull(TEXT("The actual shield front component exists"),Barrier)) { return false; }
    if(!TestTrue(TEXT("Shield fronts also own RGB and lifetime fade per instance"),
        Barrier->NumCustomDataFloats==4&&Barrier->PerInstanceSMCustomData.Num()>=4)) { return false; }
    const FLinearColor FirstTint(Barrier->PerInstanceSMCustomData[0],Barrier->PerInstanceSMCustomData[1],Barrier->PerInstanceSMCustomData[2]);
    TestEqual(TEXT("A newly spawned shield front starts fully visible"),Barrier->PerInstanceSMCustomData[3],1.f);
    Visuals->SpawnKillBurstForTesting(EPaxSharedCombatKind::Energy,Anchor,120.,Target,true);
    if(!TestTrue(TEXT("Simultaneous shield fronts retain two independent instances"),Barrier->PerInstanceSMCustomData.Num()>=8)) { return false; }
    const FLinearColor RetainedTint(Barrier->PerInstanceSMCustomData[0],Barrier->PerInstanceSMCustomData[1],Barrier->PerInstanceSMCustomData[2]);
    const FLinearColor SecondTint(Barrier->PerInstanceSMCustomData[4],Barrier->PerInstanceSMCustomData[5],Barrier->PerInstanceSMCustomData[6]);
    TestTrue(TEXT("The second weapon family cannot recolour the first shield front"),FirstTint.Equals(RetainedTint,.0001f));
    TestFalse(TEXT("Different weapon families retain different shield-front colours"),FirstTint.Equals(SecondTint,.01f));
    FPlatformProcess::Sleep(.16f);
    Visuals->AdvancePresentationForTesting(.16f);
    TestTrue(TEXT("A live shield front fades smoothly before it is removed"),
        Barrier->PerInstanceSMCustomData[3]>0.f&&Barrier->PerInstanceSMCustomData[3]<1.f);
    FPlatformProcess::Sleep(2.85f);
    Visuals->AdvancePresentationForTesting(2.85f);
    TestEqual(TEXT("Shield fronts retire at the end of their presentation lifetime"),Visuals->GetActiveBarrierRingCountForTesting(),0);
    TestEqual(TEXT("Pressure fronts retire at the end of their presentation lifetime"),Visuals->GetActiveRippleCountForTesting(),0);
    TestEqual(TEXT("Retired shield front leaves no stale fade"),Barrier->PerInstanceSMCustomData[3],0.f);
    Visuals->SpawnKillBurstForTesting(EPaxSharedCombatKind::Energy,Anchor,120.,Target,true);
    TestEqual(TEXT("A reused shield-front slot restores visibility"),Barrier->PerInstanceSMCustomData[3],1.f);
    TestEqual(TEXT("Shield-front animation never changes campaign authority"),Fixture.Session->GetCampaign()->StateHash(),StateBefore);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxNearKillClearanceTest,
    "Pax.Campaign.Visual.NearKillClearance",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FPaxNearKillClearanceTest::RunTest(const FString&)
{
    FCombatFeedbackVisualFixture Fixture;
    if(!Fixture.Initialize(*this,1,false,"sh_org_kokon")) { return false; }
    APaxCampaignVisualsActor* Visuals=Fixture.Visuals.Get();
    const auto& State=Fixture.Session->GetCampaign()->GetState();
    const int32 EnemyShip=State.Ships[1].Id;

    // The close capture keeps the lens at the requested 700 cm but aims at a point
    // pushed toward it, so the dying hull sits several thousand centimetres away.
    Visuals->SetBattleDistanceForTesting(700.f);
    const UCameraComponent* Camera=Visuals->GetBattleCamera();
    const FVector Eye=Camera->GetComponentLocation();
    const FVector Forward=Camera->GetForwardVector();
    const double Along=5000.;
    const FVector Anchor=Eye+Forward*Along;
    Visuals->SpawnKillBurstForTesting(EPaxSharedCombatKind::Kinetic,Anchor,300.,EnemyShip,false);
    const double NearDepth=Visuals->GetLastRippleViewDepthCm();
    AddInfo(FString::Printf(TEXT("near front depth %.1f cm for a kill %.1f cm away (battle distance %.1f)"),
        NearDepth,Along,double(Visuals->GetBattleDistance())));
    TestTrue(TEXT("The near kill draws a front"),NearDepth>0.);
    TestTrue(TEXT("The near front sits in front of the hull"),NearDepth<Along-250.);
    TestTrue(TEXT("The near front stays outside the lens"),NearDepth>=350.);

    // A far kill is untouched: the front keeps sitting on the kill itself.
    Visuals->SetBattleDistanceForTesting(20000.f);
    const UCameraComponent* FarCamera=Visuals->GetBattleCamera();
    const FVector FarEye=FarCamera->GetComponentLocation();
    const FVector FarAnchor=FarEye+FarCamera->GetForwardVector()*20000.;
    Visuals->SpawnKillBurstForTesting(EPaxSharedCombatKind::Kinetic,FarAnchor,700.,EnemyShip,false);
    TestEqual(TEXT("A far kill keeps the front on the kill"),
        Visuals->GetLastRippleViewDepthCm(),20000.,5.);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxMultiTargetImpactIsolationTest,
    "Pax.Campaign.Feedback.Visual.MultiTargetImpactIsolation",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FPaxMultiTargetImpactIsolationTest::RunTest(const FString&)
{
    FCombatFeedbackVisualFixture Fixture;
    if(!Fixture.Initialize(*this,1,false,"sh_org_kokon")) { return false; }
    APaxCampaignVisualsActor* Visuals=Fixture.Visuals.Get();
    auto& State=const_cast<FPaxCampaignState&>(Fixture.Session->GetCampaign()->GetState());
    const auto& ShipA=State.Ships[0];
    const auto& ShipB=State.Ships[1];
    Visuals->SetBattleDistanceForTesting(20000.f);
    FVector AnchorA,AnchorB;
    if(!TestTrue(TEXT("A and B have actual distinct participant positions"),
        Visuals->GetShipWorldPosition(ShipA.Id,AnchorA)
        &&Visuals->GetShipWorldPosition(ShipB.Id,AnchorB)
        &&FVector::Dist(AnchorA,AnchorB)>500.)) { return false; }

    // Renderer-boundary fixture, as in ProjectileArrival: arrange one recorded
    // hull hit without inventing a new public production hook. The existing
    // observer, projectile flight and arrival handler create the real pooled hit.
    // This is not a claim that simulation damage or either ship's death was run.
    FPaxCampaignShotRecord HullHit;
    HullHit.Sequence=State.NextCombatShotSequence++;
    HullHit.FireTick=State.Tick; HullHit.BattleId=Fixture.BattleId;
    HullHit.SourceShipId=ShipA.Id; HullHit.SourceEmpireId=ShipA.OwnerEmpireId;
    HullHit.TargetShipId=ShipB.Id; HullHit.TargetEmpireId=ShipB.OwnerEmpireId;
    HullHit.WeaponModuleId=Fixture.KineticId;
    HullHit.SourceX=ShipA.BattleX; HullHit.SourceY=ShipA.BattleY;
    HullHit.TargetX=ShipB.BattleX; HullHit.TargetY=ShipB.BattleY;
    HullHit.bHit=true; HullHit.HullDamage=1;
    State.CombatShotJournal.push_back(HullHit);
    Visuals->AdvancePresentationForTesting(0.f);
    Visuals->AdvancePresentationForTesting(.10f);
    Visuals->AdvancePresentationForTesting(.05f);

    auto* HullPool=Fixture.Pool(TEXT("HullImpactPool"));
    if(!TestNotNull(TEXT("The recorded hull hit uses the real hull-impact pool"),HullPool)) { return false; }
    TArray<TPair<int32,FTransform>> HullHitOnB;
    for(int32 Index=0;Index<HullPool->GetInstanceCount();++Index)
    {
        FTransform Pose;
        if(HullPool->GetInstanceTransform(Index,Pose,true)&&!Pose.GetScale3D().IsNearlyZero()
            &&FVector::Dist(Pose.GetLocation(),AnchorB)<2.)
        { HullHitOnB.Emplace(Index,Pose); }
    }
    if(!TestTrue(TEXT("A live hull hit is spatially attached to B before A's kill"),!HullHitOnB.IsEmpty())) { return false; }

    // SpawnAtLocation Niagara components are not necessarily owned by Visuals.
    // Retain the exact component at the exact anchor, rather than merely counting
    // names: the fresh kill's own Impact must not masquerade as B's old hit.
    const auto FindBurstAt=[Visuals](const TCHAR* Name,const FVector& Position)->UNiagaraComponent*
    {
        for(TActorIterator<AActor> It(Visuals->GetWorld());It;++It)
        {
            TArray<UNiagaraComponent*> Components; It->GetComponents(Components);
            for(UNiagaraComponent* Component:Components)
            {
                if(Component&&Component->IsActive()&&Component->IsVisible()&&Component->GetAsset()
                    &&Component->GetAsset()->GetName()==Name
                    &&Component->GetComponentLocation().Equals(Position,.1)) { return Component; }
            }
        }
        return nullptr;
    };
    const auto StillLiveAt=[](const TWeakObjectPtr<UNiagaraComponent>& Saved,const TCHAR* Name,const FVector& Position)
    {
        const UNiagaraComponent* Component=Saved.Get();
        return Component&&Component->IsActive()&&Component->IsVisible()&&Component->GetAsset()
            &&Component->GetAsset()->GetName()==Name&&Component->GetComponentLocation().Equals(Position,.1);
    };
    Visuals->SpawnShieldHitForTesting(AnchorB,90.,ShipB.Id);
    TWeakObjectPtr<UNiagaraComponent> ShieldHitOnB=FindBurstAt(TEXT("NS_Campaign_ShieldImpact"),AnchorB);
    if(!TestTrue(TEXT("B's live shield hit exists before the unrelated kill"),
        StillLiveAt(ShieldHitOnB,TEXT("NS_Campaign_ShieldImpact"),AnchorB))) { return false; }
    Visuals->SpawnShieldHitForTesting(AnchorA,90.,ShipA.Id);
    TWeakObjectPtr<UNiagaraComponent> ShieldHitOnA=FindBurstAt(TEXT("NS_Campaign_ShieldImpact"),AnchorA);
    if(!TestTrue(TEXT("A has a separate own shield contact before its kill"),
        StillLiveAt(ShieldHitOnA,TEXT("NS_Campaign_ShieldImpact"),AnchorA))) { return false; }
    const uint64 HashBeforeKills=Fixture.Session->GetCampaign()->StateHash();
    const int32 FrontsBeforeA=Visuals->GetActiveRippleCountForTesting();

    // These already-existing hooks call the production impact/layer selector.
    // No time advances between either observation and the unrelated kill, so
    // neither natural expiry nor pool saturation can explain a disappearing hit.
    Visuals->SpawnKillBurstForTesting(EPaxSharedCombatKind::Kinetic,AnchorA,120.,ShipA.Id,false);
    TestFalse(TEXT("Kill A may retire its own earlier shield contact"),
        StillLiveAt(ShieldHitOnA,TEXT("NS_Campaign_ShieldImpact"),AnchorA));
    TestTrue(TEXT("Kill A preserves the exact still-running shield hit on B"),
        StillLiveAt(ShieldHitOnB,TEXT("NS_Campaign_ShieldImpact"),AnchorB));
    bool bHullHitPreserved=true;
    for(const auto& Entry:HullHitOnB)
    {
        FTransform After;
        bHullHitPreserved&=HullPool->GetInstanceTransform(Entry.Key,After,true)&&After.Equals(Entry.Value,.001);
    }
    TestTrue(TEXT("Kill A preserves B's live hull-hit instances and their spatial identity"),bHullHitPreserved);
    TWeakObjectPtr<UNiagaraComponent> HullBreakOnA=FindBurstAt(TEXT("NS_Campaign_Impact"),AnchorA);
    TWeakObjectPtr<UNiagaraComponent> DetonationOnA=FindBurstAt(TEXT("NS_Campaign_Explosion_Kinetic"),AnchorA);
    if(!TestTrue(TEXT("Kill A still creates its own hull-break flash"),
        StillLiveAt(HullBreakOnA,TEXT("NS_Campaign_Impact"),AnchorA))
        ||!TestTrue(TEXT("Kill A still creates its own kinetic detonation"),
            StillLiveAt(DetonationOnA,TEXT("NS_Campaign_Explosion_Kinetic"),AnchorA))) { return false; }
    TestEqual(TEXT("Kill A still creates its own pressure front"),Visuals->GetActiveRippleCountForTesting(),FrontsBeforeA+1);
    TestEqual(TEXT("A hull kill does not invent a barrier ring"),Visuals->GetActiveBarrierRingCountForTesting(),0);

    // Reverse the roles: B now gets its own death presentation. A's still-running
    // hull-break flash and family detonation must survive alongside B's layers.
    const int32 FrontsBeforeB=Visuals->GetActiveRippleCountForTesting();
    Visuals->SpawnKillBurstForTesting(EPaxSharedCombatKind::Energy,AnchorB,120.,ShipB.Id,false);
    TestFalse(TEXT("Kill B may retire its own earlier shield contact"),
        StillLiveAt(ShieldHitOnB,TEXT("NS_Campaign_ShieldImpact"),AnchorB));
    TestTrue(TEXT("Kill B preserves A's existing hull-break flash at A"),
        StillLiveAt(HullBreakOnA,TEXT("NS_Campaign_Impact"),AnchorA));
    TestTrue(TEXT("Kill B preserves A's existing family detonation at A"),
        StillLiveAt(DetonationOnA,TEXT("NS_Campaign_Explosion_Kinetic"),AnchorA));
    TestNotNull(TEXT("Kill B still creates its own hull-break flash at B"),FindBurstAt(TEXT("NS_Campaign_Impact"),AnchorB));
    TestNotNull(TEXT("Kill B still creates its own energy detonation at B"),FindBurstAt(TEXT("NS_Campaign_Explosion_Energy"),AnchorB));
    TestEqual(TEXT("Both kills retain their own pressure fronts"),Visuals->GetActiveRippleCountForTesting(),FrontsBeforeB+1);
    TestTrue(TEXT("This two-target fixture stays below the existing shared effect cap"),
        Visuals->GetEffectCount()>0&&Visuals->GetEffectCount()<APaxCampaignVisualsActor::EffectCapacity);
    TestEqual(TEXT("Presentation-only kill hooks never mutate authoritative state"),
        Fixture.Session->GetCampaign()->StateHash(),HashBeforeKills);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxPooledImpactReuseIsolationTest,
    "Pax.Campaign.Feedback.Visual.PooledImpactReuseIsolation",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FPaxPooledImpactReuseIsolationTest::RunTest(const FString&)
{
    // This editor map has no BeginPlay, so enable the same actor delegate dispatch as in a running match.
    FEditorScriptExecutionGuard ScriptExecution;
    FCombatFeedbackVisualFixture Fixture;
    if(!Fixture.Initialize(*this,1,false,"sh_org_kokon")) { return false; }
    APaxCampaignVisualsActor* Visuals=Fixture.Visuals.Get();
    const auto& State=Fixture.Session->GetCampaign()->GetState();
    const int32 ShipA=State.Ships[0].Id,ShipB=State.Ships[1].Id;
    Visuals->SetBattleDistanceForTesting(20000.f);
    FVector AnchorA,AnchorB;
    if(!TestTrue(TEXT("The reuse fixture has two distinct actual participant anchors"),
        Visuals->GetShipWorldPosition(ShipA,AnchorA)&&Visuals->GetShipWorldPosition(ShipB,AnchorB)
        &&FVector::Dist(AnchorA,AnchorB)>500.)
        ||!TestTrue(TEXT("Real Niagara component pooling is enabled"),UNiagaraComponentPool::Enabled())) { return false; }
    const auto FindShieldAt=[Visuals](const FVector& Position)->UNiagaraComponent*
    {
        for(TActorIterator<AActor> It(Visuals->GetWorld());It;++It)
        {
            TArray<UNiagaraComponent*> Components; It->GetComponents(Components);
            for(UNiagaraComponent* Component:Components)
            {
                if(Component&&Component->IsActive()&&Component->IsVisible()&&Component->GetAsset()
                    &&Component->GetAsset()->GetName()==TEXT("NS_Campaign_ShieldImpact")
                    &&Component->GetComponentLocation().Equals(Position,.1)) { return Component; }
            }
        }
        return nullptr;
    };
    const uint64 DomainHash=Fixture.Session->GetCampaign()->StateHash();
    const int32 BaselineGrowth=Visuals->GetBurstGrowthCount();
    Visuals->SpawnShieldHitForTesting(AnchorA,90.,ShipA);
    UNiagaraComponent* First=FindShieldAt(AnchorA);
    if(!TestNotNull(TEXT("A owns a live shield burst before completion"),First)
        ||!TestTrue(TEXT("The production spawn uses AutoRelease"),First->PoolingMethod==ENCPoolMethod::AutoRelease)) { return false; }
    UNiagaraSystem* Asset=First->GetAsset();
    TestEqual(TEXT("A's burst has exactly one presentation entry"),Visuals->GetBurstGrowthCount(),BaselineGrowth+1);

    // Use the public engine completion API, not a simulated delegate broadcast or
    // a direct pool insertion. UE completes and broadcasts OnSystemFinished before
    // AutoRelease reclaims this component. No world tick, sleep or private state edit.
    First->DeactivateImmediate();
    if(!TestTrue(TEXT("Real completion returned A's component to the free pool"),
        IsValid(First)&&First->IsComplete()&&!First->IsActive()&&First->PoolingMethod==ENCPoolMethod::FreeInPool)) { return false; }
    TestEqual(TEXT("Real OnSystemFinished removed A's old presentation entry"),Visuals->GetBurstGrowthCount(),BaselineGrowth);

    // The engine's per-asset pool is LIFO. The same production hook immediately
    // acquires its last returned component; pointer equality proves actual reuse.
    Visuals->SpawnShieldHitForTesting(AnchorB,90.,ShipB);
    UNiagaraComponent* Reused=FindShieldAt(AnchorB);
    if(!TestTrue(TEXT("B reuses A's exact pooled pointer and original Niagara asset"),
        Reused==First&&Reused&&Reused->GetAsset()==Asset&&Reused->PoolingMethod==ENCPoolMethod::AutoRelease)) { return false; }
    TestEqual(TEXT("Only B's new presentation entry survives pointer reuse"),Visuals->GetBurstGrowthCount(),BaselineGrowth+1);
    const auto IsStillB=[Reused,Asset,&AnchorB]()
    {
        return IsValid(Reused)&&Reused->IsActive()&&Reused->IsVisible()&&Reused->GetAsset()==Asset
            &&Reused->PoolingMethod==ENCPoolMethod::AutoRelease&&Reused->GetComponentLocation().Equals(AnchorB,.1);
    };
    Visuals->SpawnKillBurstForTesting(EPaxSharedCombatKind::Kinetic,AnchorA,120.,ShipA,false);
    TestTrue(TEXT("A's later kill cannot retire the component now reused by B"),IsStillB());
    TestEqual(TEXT("A's kill still presents its normal kinetic detonation"),Visuals->GetLastKillBurstName(),FString(TEXT("NS_Campaign_Explosion_Kinetic")));
    Visuals->SpawnKillBurstForTesting(EPaxSharedCombatKind::Energy,AnchorA,120.,0,false);
    TestTrue(TEXT("An unidentified kill cannot retire B's live pooled shield burst"),IsStillB());
    TestEqual(TEXT("The unidentified kill still presents its normal energy detonation"),Visuals->GetLastKillBurstName(),FString(TEXT("NS_Campaign_Explosion_Energy")));
    TestEqual(TEXT("Pool reuse and kill presentation do not mutate the campaign"),Fixture.Session->GetCampaign()->StateHash(),DomainHash);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxCombatImpactReadoutTest,
    "Pax.Campaign.Feedback.Visual.ImpactReadouts",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FPaxCombatImpactReadoutTest::RunTest(const FString&)
{
    FCombatFeedbackVisualFixture Fixture;
    if(!Fixture.Initialize(*this,1,false,"sh_org_kokon")) { return false; }
    auto& State=const_cast<FPaxCampaignState&>(Fixture.Session->GetCampaign()->GetState());
    const auto& Player=State.Ships[0];
    const auto& Enemy=State.Ships[1];
    APaxCampaignVisualsActor* Visuals=Fixture.Visuals.Get();
    if(!TestEqual(TEXT("The first fixture hull belongs to the player empire"),
        Player.OwnerEmpireId,Fixture.Session->GetPlayerEmpireId())) { return false; }
    const auto HasText=[Visuals](const TCHAR* Text)
    {
        for(int32 Index=0;Index<Visuals->GetActiveCombatReadoutCountForTesting();++Index)
        { if(Visuals->GetCombatReadoutTextForTesting(Index)==Text) { return true; } }
        return false;
    };
    Visuals->SetBattleDistanceForTesting(20000.f);

    // One actual recorded hostile hit on the player's own hull. The journal is the
    // same record the simulation writes; no new production hook is introduced.
    FPaxCampaignShotRecord Incoming;
    Incoming.Sequence=State.NextCombatShotSequence++;
    Incoming.FireTick=State.Tick; Incoming.BattleId=Fixture.BattleId;
    Incoming.SourceShipId=Enemy.Id; Incoming.SourceEmpireId=Enemy.OwnerEmpireId;
    Incoming.TargetShipId=Player.Id; Incoming.TargetEmpireId=Player.OwnerEmpireId;
    Incoming.WeaponModuleId=Fixture.KineticId;
    Incoming.SourceX=Enemy.BattleX; Incoming.SourceY=Enemy.BattleY;
    Incoming.TargetX=Player.BattleX; Incoming.TargetY=Player.BattleY;
    Incoming.bHit=true; Incoming.ShieldDamage=12; Incoming.HullDamage=7; Incoming.bCritical=true;
    State.CombatShotJournal.push_back(Incoming);
    const uint64 Hash=Fixture.Session->GetCampaign()->StateHash();
    Visuals->AdvancePresentationForTesting(0.f);
    Visuals->AdvancePresentationForTesting(.10f);
    Visuals->AdvancePresentationForTesting(.05f);
    Visuals->AdvancePresentationForTesting(.02f);
    TestEqual(TEXT("One recorded impact produces exactly one readout"),
        Visuals->GetActiveCombatReadoutCountForTesting(),1);
    TestEqual(TEXT("The readout shows the actual capped shield plus hull damage"),
        Visuals->GetCombatReadoutTextForTesting(0),FString(TEXT("19!")));
    TestTrue(TEXT("A critical hit reads amber"),
        Visuals->GetCombatReadoutColorForTesting(0).Equals(FPaxUiTheme::Amber(),.01f));
    TestEqual(TEXT("Damage that reached the hull carries the open bracket mark"),
        Visuals->GetCombatReadoutMarkNameForTesting(0),FString(TEXT("HullBrackets")));
    TestTrue(TEXT("The copy carries a real world size at the battle framing"),
        Visuals->GetCombatReadoutWorldSizeForTesting(0)>100.f);
    TestTrue(TEXT("Taking a hit kicks the lens harder than a shared impact"),
        Visuals->GetBattlePunch()>1.2f&&Visuals->GetBattlePunch()<=2.6f);
    TestEqual(TEXT("Rendering the recorded hit never changes authority"),
        Fixture.Session->GetCampaign()->StateHash(),Hash);

    // Reduced motion: the number appears, holds and disappears without the pop
    // or the lift. It must never become invisible or stuck.
    Visuals->AdvancePresentationForTesting(2.f);
    TestEqual(TEXT("Hit copy retires at the end of its lifetime"),
        Visuals->GetActiveCombatReadoutCountForTesting(),0);
    PaxUiMotion::SetIntensityOverrideForTesting(0.f);
    ON_SCOPE_EXIT { PaxUiMotion::SetIntensityOverrideForTesting(-1.f); };
    FPaxCampaignShotRecord Second=Incoming;
    Second.Sequence=State.NextCombatShotSequence++;Second.bCritical=false;
    Second.ShieldDamage=3;Second.HullDamage=0;
    State.CombatShotJournal.push_back(Second);
    Visuals->AdvancePresentationForTesting(0.f);
    Visuals->AdvancePresentationForTesting(.10f);
    Visuals->AdvancePresentationForTesting(.05f);
    if(!TestEqual(TEXT("Reduced motion still shows the hit copy"),
        Visuals->GetActiveCombatReadoutCountForTesting(),1)) { return false; }
    TestEqual(TEXT("A shield-only hit keeps the ShieldHit identity"),
        Visuals->GetCombatReadoutKindNameForTesting(0),FString(TEXT("ShieldHit")));
    TestTrue(TEXT("A shield-only hit keeps its cool tone"),
        Visuals->GetCombatReadoutColorForTesting(0).Equals(FPaxUiTheme::Cyan(),.01f));
    TestEqual(TEXT("A shield-only hit carries the closed ring mark"),
        Visuals->GetCombatReadoutMarkNameForTesting(0),FString(TEXT("ShieldRing")));
    const FVector RestPosition=Visuals->GetCombatReadoutPositionForTesting(0);
    const float RestSize=Visuals->GetCombatReadoutWorldSizeForTesting(0);
    Visuals->AdvancePresentationForTesting(.35f);
    TestTrue(TEXT("Reduced motion never lifts the copy"),
        Visuals->GetCombatReadoutPositionForTesting(0).Equals(RestPosition,.01));
    TestTrue(TEXT("Reduced motion never pumps the copy"),
        FMath::IsNearlyEqual(Visuals->GetCombatReadoutWorldSizeForTesting(0),RestSize,.01f));

    // Pause: the copy stays exactly where it is instead of aging out behind a
    // paused battle. It resumes and retires once the clock runs again.
    Fixture.Session->SetUserPaused(true);
    Visuals->AdvancePresentationForTesting(.5f);
    TestEqual(TEXT("A paused battle keeps its hit copy"),
        Visuals->GetActiveCombatReadoutCountForTesting(),1);
    TestTrue(TEXT("Pause freezes the copy in place"),
        Visuals->GetCombatReadoutPositionForTesting(0).Equals(RestPosition,.01));
    Fixture.Session->SetUserPaused(false);
    Visuals->AdvancePresentationForTesting(2.f);
    TestEqual(TEXT("The copy retires after the battle resumes"),
        Visuals->GetActiveCombatReadoutCountForTesting(),0);


    // Kill confirmation uses the killer the journal already records. A player
    // kill and a lost player hull must never read the same.
    FPaxCampaignShotRecord Finisher=Incoming;
    Finisher.Sequence=State.NextCombatShotSequence++;
    Finisher.SourceShipId=Player.Id;Finisher.SourceEmpireId=Player.OwnerEmpireId;
    Finisher.TargetShipId=Enemy.Id;Finisher.TargetEmpireId=Enemy.OwnerEmpireId;
    Finisher.SourceX=Player.BattleX;Finisher.SourceY=Player.BattleY;
    Finisher.TargetX=Enemy.BattleX;Finisher.TargetY=Enemy.BattleY;
    Finisher.ShieldDamage=0;Finisher.HullDamage=6;Finisher.bCritical=false;
    State.CombatShotJournal.push_back(Finisher);
    // The journal is part of the authoritative hash, so snapshot only after the
    // fixture has arranged every record it intends to use.
    const uint64 HashBeforePresentation=Fixture.Session->GetCampaign()->StateHash();
    FVector EnemyAnchor,PlayerAnchor;
    if(!TestTrue(TEXT("Both wrecks have real world anchors"),
        Visuals->GetShipWorldPosition(Enemy.Id,EnemyAnchor)
        &&Visuals->GetShipWorldPosition(Player.Id,PlayerAnchor))) { return false; }
    Visuals->SpawnKillBurstForTesting(EPaxSharedCombatKind::Kinetic,EnemyAnchor,120.,Enemy.Id,false);
    TestEqual(TEXT("A player kill is confirmed exactly once"),
        Visuals->GetActiveCombatReadoutCountForTesting(),1);
    TestEqual(TEXT("A player kill names the result"),
        Visuals->GetCombatReadoutTextForTesting(0),FString(TEXT("ABSCHUSS")));
    TestTrue(TEXT("A player kill wears the ready tone"),
        Visuals->GetCombatReadoutColorForTesting(0).Equals(FPaxUiTheme::Ready(),.01f));
    Visuals->AdvancePresentationForTesting(2.f);
    Visuals->SpawnKillBurstForTesting(EPaxSharedCombatKind::Kinetic,PlayerAnchor,120.,Player.Id,false);
    TestEqual(TEXT("A lost player hull is confirmed as a loss"),
        Visuals->GetCombatReadoutTextForTesting(0),FString(TEXT("VERLUST")));
    TestTrue(TEXT("A lost player hull wears the danger tone"),
        Visuals->GetCombatReadoutColorForTesting(0).Equals(FPaxUiTheme::Coral(),.01f));

    // Framing: the same confirmation must be readable at both ends of the battle
    // zoom band instead of a fixed world size that vanishes in the overview.
    Visuals->AdvancePresentationForTesting(2.f);
    Visuals->SetBattleDistanceForTesting(20000.f);
    Visuals->SpawnKillBurstForTesting(EPaxSharedCombatKind::Energy,EnemyAnchor,120.,Enemy.Id,false);
    const auto LargestFont=[Visuals]()
    {
        int32 Largest=0;
        for(int32 Index=0;Index<Visuals->GetActiveCombatReadoutCountForTesting();++Index)
        { Largest=FMath::Max(Largest,Visuals->GetCombatReadoutFontSizeForTesting(Index)); }
        return Largest;
    };
    const int32 FarFont=LargestFont();
    Visuals->AdvancePresentationForTesting(2.f);
    Visuals->SetBattleDistanceForTesting(700.f);
    Visuals->SpawnKillBurstForTesting(EPaxSharedCombatKind::Energy,EnemyAnchor,120.,Enemy.Id,false);
    const int32 NearFont=LargestFont();
    AddInfo(FString::Printf(TEXT("readout font far %d pt, near %d pt"),FarFont,NearFont));
    TestTrue(TEXT("The screen-space readout keeps one readable font size at both zoom ends"),
        FarFont>=26&&NearFont>=26&&FMath::Abs(FarFont-NearFont)<=2);

    TestEqual(TEXT("Presentation before the killing blow never mutates campaign authority"),
        Fixture.Session->GetCampaign()->StateHash(),HashBeforePresentation);
    // The killing blow and its confirmation must both be readable in the same
    // frame. The number stays at the impact; the word owns the lane above it.
    Visuals->AdvancePresentationForTesting(2.f);
    Visuals->SetBattleDistanceForTesting(20000.f);
    FPaxCampaignShotRecord KillingBlow=Incoming;
    KillingBlow.Sequence=State.NextCombatShotSequence++;
    KillingBlow.SourceShipId=Player.Id;KillingBlow.SourceEmpireId=Player.OwnerEmpireId;
    KillingBlow.TargetShipId=Enemy.Id;KillingBlow.TargetEmpireId=Enemy.OwnerEmpireId;
    KillingBlow.SourceX=Player.BattleX;KillingBlow.SourceY=Player.BattleY;
    KillingBlow.TargetX=Enemy.BattleX;KillingBlow.TargetY=Enemy.BattleY;
    KillingBlow.bHit=true;KillingBlow.ShieldDamage=0;KillingBlow.HullDamage=9;KillingBlow.bCritical=false;
    State.CombatShotJournal.push_back(KillingBlow);
    const uint64 HashBeforeLane=Fixture.Session->GetCampaign()->StateHash();
    Visuals->AdvancePresentationForTesting(0.f);
    Visuals->AdvancePresentationForTesting(.10f);
    Visuals->AdvancePresentationForTesting(.05f);
    Visuals->AdvancePresentationForTesting(.02f);
    Visuals->SpawnKillBurstForTesting(EPaxSharedCombatKind::Kinetic,EnemyAnchor,120.,Enemy.Id,false);
    if(!TestEqual(TEXT("The killing blow and its confirmation are on screen together"),
        Visuals->GetActiveCombatReadoutCountForTesting(),2)) { return false; }
    FString DamageLabel,KillLabel;
    FVector DamagePosition=FVector::ZeroVector,KillPosition=FVector::ZeroVector;
    float DamageSize=0.f,KillSize=0.f;
    for(int32 Index=0;Index<2;++Index)
    {
        const FString Text=Visuals->GetCombatReadoutTextForTesting(Index);
        if(Text==TEXT("9"))
        {
            DamageLabel=Text;DamagePosition=Visuals->GetCombatReadoutPositionForTesting(Index);
            DamageSize=Visuals->GetCombatReadoutWorldSizeForTesting(Index);
        }
        else
        {
            KillLabel=Text;KillPosition=Visuals->GetCombatReadoutPositionForTesting(Index);
            KillSize=Visuals->GetCombatReadoutWorldSizeForTesting(Index);
        }
    }
    TestEqual(TEXT("The killing blow keeps its actual damage number"),DamageLabel,FString(TEXT("9")));
    TestEqual(TEXT("The confirmation keeps its own word"),KillLabel,FString(TEXT("ABSCHUSS")));
    TestTrue(TEXT("Both readouts keep a real size in the shared frame"),DamageSize>100.f&&KillSize>100.f);
    const FVector Up=Visuals->GetBattleCamera()->GetUpVector();
    const double LaneSeparation=(KillPosition-DamagePosition)|Up;
    const double RequiredSeparation=double(FMath::Max(DamageSize,KillSize))*1.1;
    AddInfo(FString::Printf(TEXT("kill lane separation %.1f cm (required %.1f, hit %.1f, kill %.1f)"),
        LaneSeparation,RequiredSeparation,double(DamageSize),double(KillSize)));
    TestTrue(TEXT("The confirmation sits above the number instead of overlapping it"),
        LaneSeparation>=RequiredSeparation);
    TestEqual(TEXT("Damage and kill readouts never mutate campaign authority"),
        Fixture.Session->GetCampaign()->StateHash(),HashBeforeLane);

    // Two real journal records on the same target, seven authority ticks apart.
    // The first is presented and ages past the presentation-only window before
    // the second is consumed: this is the late-journal path that used to split a
    // real salvo into two digits.
    Visuals->AdvancePresentationForTesting(2.f);
    Visuals->SetBattleDistanceForTesting(20000.f);
    FPaxCampaignShotRecord PairA=Incoming,PairB=Incoming;
    PairA.Sequence=State.NextCombatShotSequence++;
    for(FPaxCampaignShotRecord* Shot:{&PairA,&PairB})
    {
        Shot->SourceShipId=Enemy.Id;Shot->SourceEmpireId=Enemy.OwnerEmpireId;
        Shot->TargetShipId=Player.Id;Shot->TargetEmpireId=Player.OwnerEmpireId;
        Shot->SourceX=Enemy.BattleX;Shot->SourceY=Enemy.BattleY;
        Shot->TargetX=Player.BattleX;Shot->TargetY=Player.BattleY;
        Shot->bHit=true;Shot->bCritical=false;
    }
    PairA.FireTick=State.Tick>7?State.Tick-7:(State.Tick>0?State.Tick:1);
    PairB.FireTick=State.Tick>0?State.Tick:1;
    PairA.ShieldDamage=11;PairA.HullDamage=22;
    PairB.ShieldDamage=1;PairB.HullDamage=31;
    // Only the first record enters the first presentation pass. This reproduces
    // the real journal-consumption lag instead of feeding one synthetic batch.
    State.CombatShotJournal.push_back(PairA);
    Visuals->AdvancePresentationForTesting(0.f);
    Visuals->AdvancePresentationForTesting(.10f);
    Visuals->AdvancePresentationForTesting(.05f);
    Visuals->AdvancePresentationForTesting(.02f);
    // Deliberately consume a later presentation frame before the second shot.
    // The salvo window must remain anchored to FireTick, not rendered age.
    Visuals->AdvancePresentationForTesting(.26f);
    PairB.Sequence=State.NextCombatShotSequence++;
    State.CombatShotJournal.push_back(PairB);
    const uint64 HashBeforePair=Fixture.Session->GetCampaign()->StateHash();
    Visuals->AdvancePresentationForTesting(0.f);
    Visuals->AdvancePresentationForTesting(.10f);
    Visuals->AdvancePresentationForTesting(.05f);
    Visuals->AdvancePresentationForTesting(.02f);
    if(!TestEqual(TEXT("A live-timed salvo collapses to one readable readout"),
        Visuals->GetActiveCombatReadoutCountForTesting(),1)) { return false; }
    TestEqual(TEXT("The salvo readout carries the actual summed damage"),
        Visuals->GetCombatReadoutTextForTesting(0),FString(TEXT("65")));
    TestEqual(TEXT("The aggregate stays bound to the actual target"),
        Visuals->GetCombatReadoutTargetShipIdForTesting(0),Player.Id);
    TestEqual(TEXT("The merged salvo upgrades to the heavy beat"),
        Visuals->GetCombatReadoutKindNameForTesting(0),FString(TEXT("HeavyHit")));
    TestEqual(TEXT("The merged salvo keeps the hull bracket once either hit reached the hull"),
        Visuals->GetCombatReadoutMarkNameForTesting(0),FString(TEXT("HullBrackets")));
    TestTrue(TEXT("The salvo answers with a visible hit pulse"),
        Visuals->GetCombatReadoutHitPulseForTesting(0)>0.f);
    TestEqual(TEXT("The aggregate remembers the newest authority fire tick"),
        Visuals->GetCombatReadoutLastShotTickForTesting(0),PairB.FireTick);
    TestTrue(TEXT("The aggregated copy keeps a real readable size"),
        Visuals->GetCombatReadoutWorldSizeForTesting(0)>100.f);
    TestEqual(TEXT("Aggregating a salvo never mutates campaign authority"),
        Fixture.Session->GetCampaign()->StateHash(),HashBeforePair);
    // A critical hit on the same target is a separate emphasis, not part of the
    // normal total. The merged 65 must remain readable beside it.
    FPaxCampaignShotRecord MixedCritical=Incoming;
    MixedCritical.Sequence=State.NextCombatShotSequence++;
    MixedCritical.ShieldDamage=0;MixedCritical.HullDamage=7;MixedCritical.bCritical=true;
    State.CombatShotJournal.push_back(MixedCritical);
    Visuals->AdvancePresentationForTesting(0.f);
    Visuals->AdvancePresentationForTesting(.10f);
    Visuals->AdvancePresentationForTesting(.05f);
    Visuals->AdvancePresentationForTesting(.02f);
    // The preceding heavy salvo owns a short presentation hitstop. Give the
    // critical the same extra arrival time a real frame after that hold would.
    Visuals->AdvancePresentationForTesting(.10f);
    TestTrue(TEXT("The merged salvo survives a critical on the same target"),HasText(TEXT("65")));
    TestTrue(TEXT("The critical hit keeps its own readout"),HasText(TEXT("7!")));
    TestEqual(TEXT("A critical does not join the normal salvo total"),
        Visuals->GetActiveCombatReadoutCountForTesting(),2);
    {
        const FBox2D Safe=Visuals->GetCombatReadoutSafeScreenAreaForTesting();
        bool bAllInside=true,bOverlap=false;FString Overlap;
        const int32 Count=Visuals->GetActiveCombatReadoutCountForTesting();
        for(int32 Index=0;Index<Count;++Index)
        {
            const FBox2D Bounds=Visuals->GetCombatReadoutScreenBoundsForTesting(Index);
            bAllInside&=Bounds.Min.X>=Safe.Min.X-.5&&Bounds.Min.Y>=Safe.Min.Y-.5
                &&Bounds.Max.X<=Safe.Max.X+.5&&Bounds.Max.Y<=Safe.Max.Y+.5;
            for(int32 Other=Index+1;Other<Count;++Other)
            {
                const FBox2D OtherBounds=Visuals->GetCombatReadoutScreenBoundsForTesting(Other);
                if(Bounds.Min.X<OtherBounds.Max.X&&Bounds.Max.X>OtherBounds.Min.X
                    &&Bounds.Min.Y<OtherBounds.Max.Y&&Bounds.Max.Y>OtherBounds.Min.Y)
                {
                    bOverlap=true;
                    Overlap=FString::Printf(TEXT("%s/%s"),
                        *Visuals->GetCombatReadoutTextForTesting(Index),
                        *Visuals->GetCombatReadoutTextForTesting(Other));
                }
            }
        }
        TestTrue(TEXT("The aggregated live salvo and its critical stay inside the safe area"),bAllInside);
        TestFalse(FString::Printf(TEXT("Aggregated live readouts never overlap (%s)"),*Overlap),bOverlap);
    }

    // An intercepted shot has no damage layer, but it still owns its answer.
    // The old early return skipped this copy entirely; keep it readable and cool.
    Visuals->AdvancePresentationForTesting(2.f);
    FPaxCampaignShotRecord Intercepted=Incoming;
    Intercepted.Sequence=State.NextCombatShotSequence++;
    Intercepted.bHit=false;Intercepted.bIntercepted=true;
    Intercepted.ShieldDamage=0;Intercepted.HullDamage=0;Intercepted.bCritical=false;
    State.CombatShotJournal.push_back(Intercepted);
    const uint64 HashBeforeIntercept=Fixture.Session->GetCampaign()->StateHash();
    Visuals->AdvancePresentationForTesting(0.f);
    Visuals->AdvancePresentationForTesting(.10f);
    Visuals->AdvancePresentationForTesting(.05f);
    if(!TestEqual(TEXT("An intercepted shot produces its own readout"),
        Visuals->GetActiveCombatReadoutCountForTesting(),1)) { return false; }
    TestEqual(TEXT("An intercepted shot names the interception"),
        Visuals->GetCombatReadoutTextForTesting(0),FString(TEXT("ABGEFANGEN")));
    TestTrue(TEXT("An intercepted shot stays cool instead of borrowing hull coral"),
        Visuals->GetCombatReadoutColorForTesting(0).Equals(FPaxUiTheme::Cyan(),.01f));
    TestTrue(TEXT("The interception copy keeps a readable screen font"),
        Visuals->GetCombatReadoutFontSizeForTesting(0)>=22);
    TestEqual(TEXT("The interception copy never changes authority"),
        Fixture.Session->GetCampaign()->StateHash(),HashBeforeIntercept);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxCombatReadoutShapeDistinctionTest,
    "Pax.Campaign.Feedback.Visual.ReadoutShapeDistinction",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FPaxCombatReadoutShapeDistinctionTest::RunTest(const FString&)
{
    FCombatFeedbackVisualFixture Fixture;
    if(!Fixture.Initialize(*this,1,false,"sh_org_kokon")) { return false; }
    APaxCampaignVisualsActor* Visuals=Fixture.Visuals.Get();
    Visuals->SetBattleDistanceForTesting(20000.f);
    const FVector Focus=Visuals->GetBattleFocusWorldPosition();
    const uint64 Hash=Fixture.Session->GetCampaign()->StateHash();
    // Deliberately the same fill tone for both copies. If the silhouette is the
    // only difference left, the distinction cannot be a colour channel.
    const FLinearColor SharedTone=FPaxUiTheme::Amber();
    Visuals->SpawnCombatReadoutForTesting(Focus,TEXT("7"),
        APaxCampaignVisualsActor::EPaxCombatReadoutKind::ShieldHit,0,0,SharedTone);
    Visuals->SpawnCombatReadoutForTesting(Focus,TEXT("8"),
        APaxCampaignVisualsActor::EPaxCombatReadoutKind::LightHit,0,0,SharedTone);
    if(!TestEqual(TEXT("The distinction fixture presents both hit copies"),
        Visuals->GetActiveCombatReadoutCountForTesting(),2)) { return false; }
    if(!TestEqual(TEXT("The shield copy keeps the requested shared tone"),
        Visuals->GetCombatReadoutTextForTesting(0),FString(TEXT("7")))
        ||!TestEqual(TEXT("The hull copy keeps the requested shared tone"),
            Visuals->GetCombatReadoutTextForTesting(1),FString(TEXT("8")))) { return false; }
    TestTrue(TEXT("Both copies really share one colour"),
        Visuals->GetCombatReadoutColorForTesting(0).Equals(SharedTone,.01f)
        &&Visuals->GetCombatReadoutColorForTesting(1).Equals(SharedTone,.01f));
    TestEqual(TEXT("The shield copy is marked with a closed ring"),
        Visuals->GetCombatReadoutMarkNameForTesting(0),FString(TEXT("ShieldRing")));
    TestEqual(TEXT("The hull copy is marked with open brackets"),
        Visuals->GetCombatReadoutMarkNameForTesting(1),FString(TEXT("HullBrackets")));
    TestFalse(TEXT("Equal colour and equal glyphs still leave the two marks distinct"),
        Visuals->GetCombatReadoutMarkNameForTesting(0)
            ==Visuals->GetCombatReadoutMarkNameForTesting(1));
    TestEqual(TEXT("The shape distinction never mutates campaign authority"),
        Fixture.Session->GetCampaign()->StateHash(),Hash);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxLargeBattleOffscreenReadoutTest,
    "Pax.Campaign.Feedback.Visual.LargeBattleOffscreenReadout",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FPaxLargeBattleOffscreenReadoutTest::RunTest(const FString&)
{
    FCombatFeedbackVisualFixture Fixture;
    if (!Fixture.Initialize(*this, 1, false, "sh_org_kokon")) { return false; }
    auto* Visuals = Fixture.Visuals.Get();
    auto& Domain = *const_cast<FPaxCampaign*>(Fixture.Session->GetCampaign());
    auto* Battle = const_cast<FPaxCampaignBattle*>(Domain.FindBattle(Fixture.BattleId));
    if (!TestNotNull(TEXT("Active battle exists"), Battle)) { return false; }
    // Enlarge the roster for presentation only; no simulation tick consumes
    // these extra IDs. The target and all readout code remain production paths.
    while (Battle->ShipIds.size() < 12) { Battle->ShipIds.push_back(1); }
    Visuals->SetBattleDistanceForTesting(20000.f);
    const FVector Focus = Visuals->GetBattleFocusWorldPosition();
    const auto* Camera = Visuals->GetBattleCamera();
    if (!TestNotNull(TEXT("Battle camera exists"), Camera)) { return false; }
    const uint64 Before = Domain.StateHash();
    Visuals->SpawnCombatReadoutForTesting(Focus,TEXT("21"),
        APaxCampaignVisualsActor::EPaxCombatReadoutKind::LightHit,2,21);
    TestEqual(TEXT("Visible target retains its damage readout"),Visuals->GetActiveCombatReadoutCountForTesting(),1);
    Visuals->SpawnCombatReadoutForTesting(Focus - Camera->GetRightVector()*100000.,TEXT("19"),
        APaxCampaignVisualsActor::EPaxCombatReadoutKind::LightHit,1,19);
    TestEqual(TEXT("Off-screen target cannot pile another number on the screen edge"),Visuals->GetActiveCombatReadoutCountForTesting(),1);
    TestEqual(TEXT("Readout filtering does not change the simulation"),Domain.StateHash(),Before);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxLargeBattleReadoutSeparationTest,
    "Pax.Campaign.Feedback.Visual.LargeBattleReadoutSeparation",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FPaxLargeBattleReadoutSeparationTest::RunTest(const FString&)
{
    FCombatFeedbackVisualFixture Fixture;
    if (!Fixture.Initialize(*this, 1, false, "sh_org_kokon")) { return false; }
    auto* Visuals = Fixture.Visuals.Get();
    auto& Domain = *const_cast<FPaxCampaign*>(Fixture.Session->GetCampaign());
    auto* Battle = const_cast<FPaxCampaignBattle*>(Domain.FindBattle(Fixture.BattleId));
    if (!TestNotNull(TEXT("Active battle exists"), Battle)) { return false; }
    while (Battle->ShipIds.size() < 12) { Battle->ShipIds.push_back(1); }
    Visuals->SetBattleDistanceForTesting(20000.f);
    const FVector Focus = Visuals->GetBattleFocusWorldPosition();
    const uint64 Before = Domain.StateHash();
    for (int32 Index = 0; Index < 16; ++Index)
        Visuals->SpawnCombatReadoutForTesting(Focus,FString::Printf(TEXT("%d"), 100 + Index),
            Index == 0 ? APaxCampaignVisualsActor::EPaxCombatReadoutKind::CriticalHit
                : APaxCampaignVisualsActor::EPaxCombatReadoutKind::LightHit, Index + 1, 0);
    if (!TestEqual(TEXT("Sixteen simultaneous copies are active"), Visuals->GetActiveCombatReadoutCountForTesting(), 16)) { return false; }
    auto Check = [this, Visuals](const TCHAR* Phase)
    {
        TArray<FBox2D> Visible;
        for (int32 Index = 0; Index < Visuals->GetActiveCombatReadoutCountForTesting(); ++Index)
        {
            const FBox2D Box = Visuals->GetCombatReadoutScreenBoundsForTesting(Index);
            if (!Box.bIsValid) { continue; } // Bounded overflow is hidden rather than overlapping.
            for (const FBox2D& Other : Visible)
                if (Box.Intersect(Other)) { AddError(FString::Printf(TEXT("Readouts overlap during %s"), Phase)); return false; }
            Visible.Add(Box);
        }
        return TestTrue(FString::Printf(TEXT("Most hits remain readable during %s"), Phase), Visible.Num() >= 14);
    };
    if (!Check(TEXT("initial burst"))) { return false; }
    Visuals->AdvancePresentationForTesting(.12f);
    if (!Check(TEXT("animation"))) { return false; }
    Visuals->OrbitBattle(17.f, -4.f);
    if (!Check(TEXT("camera orbit"))) { return false; }
    TestEqual(TEXT("Presentation layout preserves campaign authority"), Domain.StateHash(), Before);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxCombatReadoutPrioritySafeAreaTest,
    "Pax.Campaign.Feedback.Visual.ReadoutPrioritySafeArea",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FPaxCombatReadoutPrioritySafeAreaTest::RunTest(const FString&)
{
    FCombatFeedbackVisualFixture Fixture;
    if(!Fixture.Initialize(*this,1,false,"sh_org_kokon")) { return false; }
    APaxCampaignVisualsActor* Visuals=Fixture.Visuals.Get();
    Visuals->SetBattleDistanceForTesting(20000.f);
    Visuals->SetBattleViewportRightInset(.20f);
    const FVector Focus=Visuals->GetBattleFocusWorldPosition();
    const uint64 Hash=Fixture.Session->GetCampaign()->StateHash();

    const auto HasText=[Visuals](const TCHAR* Text)
    {
        for(int32 Index=0;Index<Visuals->GetActiveCombatReadoutCountForTesting();++Index)
        {
            if(Visuals->GetCombatReadoutTextForTesting(Index)==Text) { return true; }
        }
        return false;
    };

    // The fixture starts every copy outside a different edge. Actual spawn and
    // clamping have to bring all four glyph boxes into the free map area.
    Visuals->SpawnCombatReadoutSafeAreaFixtureForTesting();
    if(!TestEqual(TEXT("The safe-area fixture presents all four corners"),
        Visuals->GetActiveCombatReadoutCountForTesting(),4)) { return false; }
    const FBox2D Safe=Visuals->GetCombatReadoutSafeScreenAreaForTesting();
    bool bAllInside=true;
    for(int32 Index=0;Index<Visuals->GetActiveCombatReadoutCountForTesting();++Index)
    {
        const FBox2D Bounds=Visuals->GetCombatReadoutScreenBoundsForTesting(Index);
        const bool bInside=Bounds.Min.X>=Safe.Min.X-.5&&Bounds.Min.Y>=Safe.Min.Y-.5
            &&Bounds.Max.X<=Safe.Max.X+.5&&Bounds.Max.Y<=Safe.Max.Y+.5;
        if(!bInside)
        {
            AddError(FString::Printf(TEXT("Readout %s escapes safe area: bounds [%.1f,%.1f]-[%.1f,%.1f], safe [%.1f,%.1f]-[%.1f,%.1f]"),
                *Visuals->GetCombatReadoutTextForTesting(Index),Bounds.Min.X,Bounds.Min.Y,Bounds.Max.X,Bounds.Max.Y,
                Safe.Min.X,Safe.Min.Y,Safe.Max.X,Safe.Max.Y));
        }
        bAllInside&=bInside;
    }
    TestTrue(TEXT("Every readout glyph box stays inside the inspector-safe viewport"),bAllInside);
    TestTrue(TEXT("The kill confirmation survives the edge clamp"),HasText(TEXT("ABSCHUSS")));
    TestTrue(TEXT("The critical hit survives the edge clamp"),HasText(TEXT("27!")));

    // Saturate the pool with expendable copies, then introduce the protected
    // tiers. A normal hit must never recycle either of them.
    Visuals->AdvancePresentationForTesting(3.f);
    if(!TestEqual(TEXT("The priority fixture starts empty"),
        Visuals->GetActiveCombatReadoutCountForTesting(),0)) { return false; }
    for(int32 Index=0;Index<APaxCampaignVisualsActor::CombatReadoutCapacity;++Index)
    {
        Visuals->SpawnCombatReadoutForTesting(Focus,FString::Printf(TEXT("N%d"),Index),
            APaxCampaignVisualsActor::EPaxCombatReadoutKind::Intercept);
    }
    TestEqual(TEXT("The pool is saturated with expendable hits"),
        Visuals->GetActiveCombatReadoutCountForTesting(),APaxCampaignVisualsActor::CombatReadoutCapacity);
    Visuals->SpawnCombatReadoutForTesting(Focus,TEXT("ABSCHUSS"),APaxCampaignVisualsActor::EPaxCombatReadoutKind::Kill);
    TestTrue(TEXT("A kill displaces only expendable copy"),HasText(TEXT("ABSCHUSS")));
    Visuals->SpawnCombatReadoutForTesting(Focus,TEXT("27!"),APaxCampaignVisualsActor::EPaxCombatReadoutKind::CriticalHit);
    TestTrue(TEXT("A critical hit also enters a saturated pool"),HasText(TEXT("27!")));
    for(int32 Index=0;Index<APaxCampaignVisualsActor::CombatReadoutCapacity;++Index)
    {
        Visuals->SpawnCombatReadoutForTesting(Focus,FString::Printf(TEXT("F%d"),Index),
            APaxCampaignVisualsActor::EPaxCombatReadoutKind::LightHit);
    }
    TestTrue(TEXT("Normal hits never recycle the kill confirmation"),HasText(TEXT("ABSCHUSS")));
    TestTrue(TEXT("Normal hits never recycle the critical hit"),HasText(TEXT("27!")));
    // Fill the pool with protected results, then ask for one more. A protected
    // result may never displace another protected result; the newcomer is dropped.
    for(int32 Index=0;Index<APaxCampaignVisualsActor::CombatReadoutCapacity;++Index)
    {
        Visuals->SpawnCombatReadoutForTesting(Focus,FString::Printf(TEXT("P%d"),Index),
            APaxCampaignVisualsActor::EPaxCombatReadoutKind::Kill);
    }
    Visuals->SpawnCombatReadoutForTesting(Focus,TEXT("EXTRA"),
        APaxCampaignVisualsActor::EPaxCombatReadoutKind::CriticalHit);
    TestTrue(TEXT("A protected newcomer cannot displace a kill"),HasText(TEXT("ABSCHUSS")));
    TestTrue(TEXT("A protected newcomer cannot displace a critical"),HasText(TEXT("27!")));
    TestFalse(TEXT("The incoming protected copy is dropped when every slot is protected"),HasText(TEXT("EXTRA")));
    TestEqual(TEXT("The bounded pool remains fixed at capacity"),
        Visuals->GetActiveCombatReadoutCountForTesting(),APaxCampaignVisualsActor::CombatReadoutCapacity);
    TestEqual(TEXT("Readout priority and clamping never mutate campaign authority"),
        Fixture.Session->GetCampaign()->StateHash(),Hash);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxCombatReadoutAnimationTest,
    "Pax.Campaign.Feedback.Visual.ReadoutAnimationSafeArea",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FPaxCombatReadoutAnimationTest::RunTest(const FString&)
{
    FCombatFeedbackVisualFixture Fixture;
    if(!Fixture.Initialize(*this,1,false,"sh_org_kokon")) { return false; }
    APaxCampaignVisualsActor* Visuals=Fixture.Visuals.Get();
    Visuals->SetBattleDistanceForTesting(20000.f);
    Visuals->SetBattleViewportRightInset(.20f);
    PaxUiMotion::SetIntensityOverrideForTesting(1.f);
    ON_SCOPE_EXIT { PaxUiMotion::SetIntensityOverrideForTesting(-1.f); };
    const FVector Focus=Visuals->GetBattleFocusWorldPosition();
    const uint64 Hash=Fixture.Session->GetCampaign()->StateHash();
    const auto HasText=[Visuals](const TCHAR* Text)
    {
        for(int32 Index=0;Index<Visuals->GetActiveCombatReadoutCountForTesting();++Index)
        {
            if(Visuals->GetCombatReadoutTextForTesting(Index)==Text) { return true; }
        }
        return false;
    };

    Visuals->SpawnCombatReadoutSafeAreaFixtureForTesting();
    if(!TestEqual(TEXT("The animated fixture presents all four edges"),
        Visuals->GetActiveCombatReadoutCountForTesting(),4)) { return false; }
    // Fill every remaining slot with the lowest tier before sampling. The kill and
    // critical fixture entries must keep their place through the whole animation.
    for(int32 Index=0;Index<APaxCampaignVisualsActor::CombatReadoutCapacity;++Index)
    {
        Visuals->SpawnCombatReadoutForTesting(Focus,FString::Printf(TEXT("N%d"),Index),
            APaxCampaignVisualsActor::EPaxCombatReadoutKind::LightHit);
    }
    if(!TestEqual(TEXT("The animated pool starts saturated"),
        Visuals->GetActiveCombatReadoutCountForTesting(),APaxCampaignVisualsActor::CombatReadoutCapacity)
        ||!TestTrue(TEXT("Both protected entries survive a saturated pool"),
            HasText(TEXT("ABSCHUSS"))&&HasText(TEXT("27!")))) { return false; }
    const FBox2D Safe=Visuals->GetCombatReadoutSafeScreenAreaForTesting();
    float MaxKillScale=0.f,MaxCriticalScale=0.f,MaxNormalScale=0.f;
    float LastKillOpacity=1.f,LastCriticalOpacity=1.f;
    bool bAllInside=true,bProtectedAlive=true,bKillSeen=false,bCriticalSeen=false;
    bool bKillRetired=false,bCriticalRetired=false;
    FString FirstFailure;
    constexpr float Step=.01f;
    // Sample the whole life cycle through retirement. Every tenth sample also asks
    // the real production spawn to recycle a normal slot, so the protected tiers
    // are under eviction pressure while entrance, hold and fade are measured.
    for(int32 Sample=0;Sample<=170;++Sample)
    {
        for(int32 Index=0;Index<Visuals->GetActiveCombatReadoutCountForTesting();++Index)
        {
            const FString Text=Visuals->GetCombatReadoutTextForTesting(Index);
            const FString Kind=Visuals->GetCombatReadoutKindNameForTesting(Index);
            const FBox2D Bounds=Visuals->GetCombatReadoutScreenBoundsForTesting(Index);
            const bool bInside=Bounds.Min.X>=Safe.Min.X-.5&&Bounds.Min.Y>=Safe.Min.Y-.5
                &&Bounds.Max.X<=Safe.Max.X+.5&&Bounds.Max.Y<=Safe.Max.Y+.5;
            if(!bInside)
            {
                bAllInside=false;
                if(FirstFailure.IsEmpty())
                {
                    FirstFailure=FString::Printf(TEXT("sample %d %s (%s): [%.1f,%.1f]-[%.1f,%.1f] outside [%.1f,%.1f]-[%.1f,%.1f]"),
                        Sample,*Text,*Kind,Bounds.Min.X,Bounds.Min.Y,Bounds.Max.X,Bounds.Max.Y,
                        Safe.Min.X,Safe.Min.Y,Safe.Max.X,Safe.Max.Y);
                }
            }
            const float Scale=Visuals->GetCombatReadoutScaleForTesting(Index);
            if(Text==TEXT("ABSCHUSS")) { MaxKillScale=FMath::Max(MaxKillScale,Scale); }
            else if(Text==TEXT("27!")) { MaxCriticalScale=FMath::Max(MaxCriticalScale,Scale); }
            else { MaxNormalScale=FMath::Max(MaxNormalScale,Scale); }
            if(Kind==TEXT("Kill")) { LastKillOpacity=Visuals->GetCombatReadoutOpacityForTesting(Index); bKillSeen=true; }
            else if(Kind==TEXT("CriticalHit")) { LastCriticalOpacity=Visuals->GetCombatReadoutOpacityForTesting(Index); bCriticalSeen=true; }
        }
        const bool bKillPresent=HasText(TEXT("ABSCHUSS"));
        const bool bCriticalPresent=HasText(TEXT("27!"));
        if(!bKillPresent&&bKillSeen) { bKillRetired=true; }
        if(!bCriticalPresent&&bCriticalSeen) { bCriticalRetired=true; }
        // Through the readable lifetime (including the fade) neither protected
        // tier may be displaced. Their eventual expiry is the clean retirement
        // sampled below, not an eviction.
        if((Sample<=135&&!bKillPresent)||(Sample<=124&&!bCriticalPresent))
        {
            bProtectedAlive=false;
            if(FirstFailure.IsEmpty())
            {
                FirstFailure=FString::Printf(TEXT("sample %d evicted a protected readout"),Sample);
            }
        }
        if(Sample>0&&Sample%10==0)
        {
            Visuals->SpawnCombatReadoutForTesting(Focus,FString::Printf(TEXT("N%d"),Sample),
                APaxCampaignVisualsActor::EPaxCombatReadoutKind::LightHit);
        }
        Visuals->AdvancePresentationVisualsOnly(Step);
    }
    TestTrue(*FString::Printf(TEXT("Every sampled glyph box stays inside the safe area (%s)"),
        FirstFailure.IsEmpty()?TEXT("no failure"):*FirstFailure),bAllInside);
    TestTrue(TEXT("Kill and critical readouts survive every eviction attempt through the fade"),bProtectedAlive);
    TestTrue(TEXT("Both protected tiers are sampled through clean retirement"),bKillRetired&&bCriticalRetired);
    TestTrue(TEXT("The kill pop is visibly stronger than an ordinary hit"),MaxKillScale>MaxNormalScale+.15f);
    TestTrue(TEXT("The critical pop is visibly stronger than an ordinary hit"),MaxCriticalScale>MaxNormalScale+.08f);
    AddInfo(FString::Printf(TEXT("readout peak scale kill %.3f critical %.3f normal %.3f, fade alpha kill %.3f critical %.3f"),
        MaxKillScale,MaxCriticalScale,MaxNormalScale,LastKillOpacity,LastCriticalOpacity));
    TestTrue(TEXT("The sampled lifetime reaches the fade phase"),
        LastKillOpacity<.98f&&LastCriticalOpacity<.90f);
    TestEqual(TEXT("Animated readouts never mutate campaign authority"),
        Fixture.Session->GetCampaign()->StateHash(),Hash);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxIncomingDamageDirectionTest,
    "Pax.Campaign.Feedback.Visual.IncomingDamageDirections",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FPaxIncomingDamageDirectionTest::RunTest(const FString&)
{
    FCombatFeedbackVisualFixture Fixture;
    if (!Fixture.Initialize(*this, 1, false)) { return false; }
    APaxCampaignVisualsActor* Visuals = Fixture.Visuals.Get();
    const auto& State = Fixture.Session->GetCampaign()->GetState();
    const int32 PlayerShip = State.Ships[0].Id, EnemyShip = State.Ships[1].Id;
    const uint64 Hash = Fixture.Session->GetCampaign()->StateHash();
    const UCameraComponent* Camera = Visuals->GetBattleCamera();
    if (!TestNotNull(TEXT("The battle lens exists for direction projection"), Camera)) { return false; }
    FVector TargetWorld;
    if (!TestTrue(TEXT("The player ship has a battle position"),
        Visuals->GetShipWorldPosition(PlayerShip, TargetWorld))) { return false; }

    const FVector Behind = Camera->GetComponentLocation() - Camera->GetForwardVector() * 3000.;
    const int32 ShieldIndex = Visuals->SpawnIncomingDamageDirectionForTesting(Behind, PlayerShip, true);
    if (!TestTrue(TEXT("An off-screen shield hit creates a direction marker"), ShieldIndex >= 0)) { return false; }
    const auto& ShieldMarker = Visuals->GetDamageDirectionMarkers()[ShieldIndex];
    TestTrue(TEXT("A shield-only hit uses the cold shield tone"), ShieldMarker.Color.Equals(FPaxUiTheme::Cyan(), .01f));
    TestTrue(TEXT("A source behind the lens is reported as off-screen"), ShieldMarker.bSourceOffScreen);
    TestTrue(TEXT("The shield marker is flagged as shield feedback"), ShieldMarker.bShield);
    TestTrue(TEXT("The direction marker has a finite lifetime"), ShieldMarker.Remaining > 0.f && ShieldMarker.Duration > 0.f);

    const int32 HullIndex = Visuals->SpawnIncomingDamageDirectionForTesting(TargetWorld, PlayerShip, false);
    if (!TestTrue(TEXT("A hull hit creates a second direction marker"), HullIndex >= 0)) { return false; }
    const auto& HullMarker = Visuals->GetDamageDirectionMarkers()[HullIndex];
    TestFalse(TEXT("A hull hit uses the hull branch"), HullMarker.bShield);
    TestTrue(TEXT("A hull hit uses the warm hull tone"), HullMarker.Color.Equals(FPaxUiTheme::Coral(), .01f));
    TestFalse(TEXT("A source at the visible target is not off-screen"), HullMarker.bSourceOffScreen);

    // Shape carries the shield/hull split without relying on the two colours
    // above. These builders are the exact geometry the overlay paints.
    const FVector2D ShapeCenter(640.f, 420.f);
    const FVector2D ShapeDirection(0.f, -1.f);
    TArray<FPaxDamageDirectionStroke> ShieldArcs, HullArcs;
    UPaxDamageDirectionWidget::BuildArcStrokes(ShapeCenter, ShapeDirection, true, ShieldArcs);
    UPaxDamageDirectionWidget::BuildArcStrokes(ShapeCenter, ShapeDirection, false, HullArcs);
    if (!TestEqual(TEXT("A shield reads as a double arc"), ShieldArcs.Num(), 2)) { return false; }
    TestFalse(TEXT("Neither shield arc uses the hull notch"),
        ShieldArcs[0].bNotched || ShieldArcs[1].bNotched);
    if (!TestEqual(TEXT("A hull reads as a single arc"), HullArcs.Num(), 1)) { return false; }
    TestTrue(TEXT("The hull arc is notched"), HullArcs[0].bNotched);
    if (!TestTrue(TEXT("The hull arc has samples on both sides of the notch"),
        HullArcs[0].Points.Num() >= 9)) { return false; }
    const float ArcEndRadius = FVector2D::Distance(HullArcs[0].Points[0], ShapeCenter);
    const float ArcNotchRadius = FVector2D::Distance(
        HullArcs[0].Points[HullArcs[0].Points.Num() / 2], ShapeCenter);
    TestTrue(TEXT("The hull notch cuts visibly toward the ship"),
        ArcNotchRadius < ArcEndRadius - 6.f);

    const FVector2D ShapeEdge(900.f, 600.f);
    TArray<FPaxDamageDirectionStroke> ShieldChevrons, HullChevrons;
    UPaxDamageDirectionWidget::BuildChevronStrokes(ShapeEdge, ShapeDirection, true, ShieldChevrons);
    UPaxDamageDirectionWidget::BuildChevronStrokes(ShapeEdge, ShapeDirection, false, HullChevrons);
    if (!TestEqual(TEXT("A shield reads as a double chevron"), ShieldChevrons.Num(), 2)) { return false; }
    TestFalse(TEXT("Neither shield chevron uses the hull notch"),
        ShieldChevrons[0].bNotched || ShieldChevrons[1].bNotched);
    if (!TestEqual(TEXT("A hull reads as a single chevron"), HullChevrons.Num(), 1)) { return false; }
    TestTrue(TEXT("The hull chevron is notched"), HullChevrons[0].bNotched);
    if (!TestTrue(TEXT("Both chevrons expose a central base vertex"),
        ShieldChevrons[0].Points.Num() == 5 && HullChevrons[0].Points.Num() == 5)) { return false; }
    const float ShieldBaseDepth = FVector2D::DotProduct(
        ShieldChevrons[0].Points[2] - ShapeEdge, ShapeDirection);
    const float HullBaseDepth = FVector2D::DotProduct(
        HullChevrons[0].Points[2] - ShapeEdge, ShapeDirection);
    TestTrue(TEXT("The hull notch sits deeper toward the tip than the shield base"),
        HullBaseDepth > ShieldBaseDepth + 2.f);

    // The overlay must stay a glanceable hint: never more than three markers,
    // even under a full crossfire. Rapid fire from one side refreshes its arc.
    const FVector Right = Camera->GetRightVector();
    for (int32 Index = 0; Index < 6; ++Index)
    {
        const FVector Source = TargetWorld + Right * (300. + Index * 250.)
            + Camera->GetUpVector() * (Index % 2 == 0 ? 120. : -120.);
        Visuals->SpawnIncomingDamageDirectionForTesting(Source, PlayerShip, Index % 2 == 0);
    }
    TestTrue(TEXT("The marker cap stays at three under crossfire"),
        Visuals->GetDamageDirectionMarkerCountForTesting() <= APaxCampaignVisualsActor::DamageDirectionMarkerCapacity);
    TestEqual(TEXT("Hostile ships are not players and receive no incoming marker"),
        Visuals->SpawnIncomingDamageDirectionForTesting(Behind, EnemyShip, true), INDEX_NONE);
    TestEqual(TEXT("Direction feedback never mutates campaign authority"),
        Fixture.Session->GetCampaign()->StateHash(), Hash);

    // The production shot path has to feed the same overlay, not only the test hook.
    Visuals->ClearDamageDirectionsForTesting();
    auto& MutableState = const_cast<FPaxCampaignState&>(State);
    const auto& Source = State.Ships[1];
    FPaxCampaignShotRecord Hit;
    Hit.Sequence = MutableState.NextCombatShotSequence++;
    Hit.FireTick = MutableState.Tick;
    Hit.BattleId = Fixture.BattleId;
    Hit.SourceShipId = Source.Id;
    Hit.SourceEmpireId = Source.OwnerEmpireId;
    Hit.TargetShipId = PlayerShip;
    Hit.TargetEmpireId = 0;
    Hit.WeaponModuleId = Fixture.KineticId;
    Hit.SourceX = Source.BattleX;
    Hit.SourceY = Source.BattleY;
    Hit.TargetX = State.Ships[0].BattleX;
    Hit.TargetY = State.Ships[0].BattleY;
    Hit.bHit = true;
    Hit.ShieldDamage = 3;
    MutableState.CombatShotJournal.push_back(Hit);
    Visuals->AdvancePresentationForTesting(.2f);
    Visuals->AdvancePresentationForTesting(.2f);
    if (!TestTrue(TEXT("A recorded hit on the player reaches the direction overlay"),
        Visuals->GetDamageDirectionMarkerCountForTesting() > 0)) { return false; }
    const auto& RealMarker = Visuals->GetDamageDirectionMarkers().Last();
    TestTrue(TEXT("The recorded shield hit keeps its cold tone"),
        RealMarker.Color.Equals(FPaxUiTheme::Cyan(), .01f));
    TestTrue(TEXT("The recorded marker points back at the real shooter"),
        RealMarker.TargetShipId == PlayerShip && !RealMarker.ScreenDirection.IsNearlyZero());
    return true;
}

namespace
{
    struct FScopedCombatImpactSettings
    {
        TStrongObjectPtr<UGameUserSettings> Previous;
        TStrongObjectPtr<UPaxUiTestSettings> Settings;
        FScopedCombatImpactSettings()
            : Previous(GEngine ? UGameUserSettings::GetGameUserSettings() : nullptr)
            , Settings(NewObject<UPaxUiTestSettings>())
        {
            Settings->SetToDefaults();
            Settings->IsolatedFile = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir()
                / TEXT("QualityUpgrade") / (TEXT("combat-impact-")
                + FGuid::NewGuid().ToString(EGuidFormats::Digits) + TEXT(".ini")));
            if (GEngine) { GEngine->GameUserSettings = Settings.Get(); }
        }
        ~FScopedCombatImpactSettings()
        {
            if (GEngine) { GEngine->GameUserSettings = Previous.Get(); }
            IFileManager::Get().Delete(*Settings->IsolatedFile, false, true);
        }
    };

    bool AddRecordedImpact(FAutomationTestBase& Test, FCombatFeedbackVisualFixture& Fixture,
        const int32 ShieldDamage, const int32 HullDamage, const bool bCritical)
    {
        auto* Campaign = const_cast<FPaxCampaign*>(Fixture.Session->GetCampaign());
        if (!Campaign) { Test.AddError(TEXT("The impact fixture has no campaign")); return false; }
        auto& State = const_cast<FPaxCampaignState&>(Campaign->GetState());
        if (State.Ships.size() < 2) { Test.AddError(TEXT("The impact fixture has no duel")); return false; }
        const auto& Player = State.Ships[0];
        const auto& Enemy = State.Ships[1];
        FPaxCampaignShotRecord Shot;
        Shot.Sequence = State.NextCombatShotSequence++;
        Shot.FireTick = State.Tick;
        Shot.BattleId = Fixture.BattleId;
        Shot.SourceShipId = Enemy.Id;
        Shot.SourceEmpireId = Enemy.OwnerEmpireId;
        Shot.TargetShipId = Player.Id;
        Shot.TargetEmpireId = Player.OwnerEmpireId;
        Shot.WeaponModuleId = Fixture.KineticId;
        Shot.SourceX = Enemy.BattleX;
        Shot.SourceY = Enemy.BattleY;
        Shot.TargetX = Player.BattleX;
        Shot.TargetY = Player.BattleY;
        Shot.bHit = true;
        Shot.ShieldDamage = ShieldDamage;
        Shot.HullDamage = HullDamage;
        Shot.bCritical = bCritical;
        State.CombatShotJournal.push_back(Shot);
        return true;
    }

    void AdvanceRecordedImpact(APaxCampaignVisualsActor* Visuals)
    {
        Visuals->AdvancePresentationForTesting(0.f);
        Visuals->AdvancePresentationForTesting(.10f);
        Visuals->AdvancePresentationForTesting(.05f);
        Visuals->AdvancePresentationForTesting(.02f);
    }
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxCombatImpactHeavyLightTest,
    "Pax.Campaign.Feedback.Impact.HeavyAndLight",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FPaxCombatImpactHeavyLightTest::RunTest(const FString&)
{
    FScopedCombatImpactSettings Preferences;
    {
        FCombatFeedbackVisualFixture Fixture;
        if (!Fixture.Initialize(*this,1,false,"sh_org_kokon")) { return false; }
        APaxCampaignVisualsActor* Visuals = Fixture.Visuals.Get();
        if (!AddRecordedImpact(*this,Fixture,20,20,false)) { return false; }
        const uint64 Hash = Fixture.Session->GetCampaign()->StateHash();
        Visuals->AdvancePresentationForTesting(0.f);
        Visuals->AdvancePresentationForTesting(.10f);
        if (Visuals->GetImpactHitStopTriggerCountForTesting() == 0)
        {
            Visuals->AdvancePresentationForTesting(.05f);
        }
        TestTrue(TEXT("A heavy hit starts the presentation shake"),
            Visuals->GetImpactShakeTriggerCountForTesting() >= 1
            && Visuals->GetBattleShakeRemainingForTesting() > 0.f
            && Visuals->GetBattleShakeAmplitudeForTesting() > 0.f);
        TestTrue(TEXT("A heavy hit starts a presentation hitstop"),
            Visuals->GetImpactHitStopTriggerCountForTesting() >= 1);
        TestTrue(TEXT("A heavy hit requests one directional pad pulse"),
            Visuals->GetIncomingHapticTriggerCountForTesting() >= 1
            && Visuals->GetLastIncomingHapticKindForTesting() == PaxHaptics::EKind::IncomingHull
            && Visuals->GetLastIncomingHapticScaleForTesting() > .2f
            && Visuals->GetLastIncomingHapticScaleForTesting() <= 1.12f);
        TestEqual(TEXT("The generic pad pulse is reserved for watched hits"),
            Visuals->GetImpactHapticTriggerCountForTesting(),0);
        TestEqual(TEXT("The heavy hit keeps its audio cue"),Visuals->GetImpactAudioTriggerCountForTesting(),1);
        TestEqual(TEXT("The heavy player hit selects the incoming hull cue"),
            Visuals->GetLastImpactAudioCueForTesting(),FString(TEXT("IncomingHull")));
        TestTrue(TEXT("The heavy hit keeps its pooled readout"),
            Visuals->GetActiveCombatReadoutCountForTesting() >= 1);
        TestTrue(TEXT("The heavy event is classified as heavy"),Visuals->GetLastImpactHeavyForTesting());
        TestEqual(TEXT("The presentation never writes campaign authority"),
            Fixture.Session->GetCampaign()->StateHash(),Hash);
        const int32 SimTick = Fixture.Session->GetCampaign()->GetState().Tick;
        const bool bHeld = Visuals->GetPresentationHitStopRemainingForTesting() > 0.f;
        TestTrue(TEXT("The heavy frame is still held when authority advances"),bHeld);
        Fixture.Session->AdvanceForTesting(.25f);
        TestTrue(TEXT("The simulation keeps ticking while presentation is held"),
            Fixture.Session->GetCampaign()->GetState().Tick > SimTick);
        Visuals->AdvancePresentationForTesting(.02f);
    }
    {
        FCombatFeedbackVisualFixture Fixture;
        if (!Fixture.Initialize(*this,1,false,"sh_org_kokon")) { return false; }
        APaxCampaignVisualsActor* Visuals = Fixture.Visuals.Get();
        if (!AddRecordedImpact(*this,Fixture,0,1,false)) { return false; }
        AdvanceRecordedImpact(Visuals);
        TestEqual(TEXT("A light hit starts no shake"),Visuals->GetImpactShakeTriggerCountForTesting(),0);
        TestEqual(TEXT("A light hit starts no hitstop"),Visuals->GetImpactHitStopTriggerCountForTesting(),0);
        TestEqual(TEXT("A light hit still gets one quiet directional pulse"),
            Visuals->GetIncomingHapticTriggerCountForTesting(),1);
        TestTrue(TEXT("A light hull hit uses the hull profile"),
            Visuals->GetLastIncomingHapticKindForTesting() == PaxHaptics::EKind::IncomingHull);
        TestEqual(TEXT("A light player hit does not add the generic pulse"),
            Visuals->GetImpactHapticTriggerCountForTesting(),0);
                TestEqual(TEXT("A light hit keeps its audio cue"),Visuals->GetImpactAudioTriggerCountForTesting(),1);
        TestEqual(TEXT("A light player hit selects the incoming hull cue"),
            Visuals->GetLastImpactAudioCueForTesting(),FString(TEXT("IncomingHull")));
        TestTrue(TEXT("A light hit keeps its pooled number"),Visuals->GetActiveCombatReadoutCountForTesting() >= 1);
        TestFalse(TEXT("A light hit is not classified as heavy"),Visuals->GetLastImpactHeavyForTesting());
        TestEqual(TEXT("A light hit leaves no hitstop behind"),
            Visuals->GetPresentationHitStopRemainingForTesting(),0.f);
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxIncomingHitHapticsTest,
    "Pax.Campaign.Feedback.Impact.IncomingHitHaptics",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FPaxIncomingHitHapticsTest::RunTest(const FString&)
{
    FScopedCombatImpactSettings Environment;
    FCombatFeedbackVisualFixture Fixture;
    if (!Fixture.Initialize(*this,1,false,"sh_org_kokon")) { return false; }
    APaxCampaignVisualsActor* Visuals=Fixture.Visuals.Get();
    int32 ExpectedCount=0;
    const auto CheckHit=[&](int32 Shield,int32 Hull,bool bCritical,PaxHaptics::EKind Expected,
        EPaxAudioCue ExpectedAudio,const TCHAR* Label)
    {
        if (!AddRecordedImpact(*this,Fixture,Shield,Hull,bCritical)) { return false; }
        const uint64 JournalHash=Fixture.Session->GetCampaign()->StateHash();
        AdvanceRecordedImpact(Visuals);
        TestEqual(TEXT("The haptic presentation never writes campaign authority"),
            Fixture.Session->GetCampaign()->StateHash(),JournalHash);
        ++ExpectedCount;
        if (!TestTrue(Label,Visuals->GetLastIncomingHapticKindForTesting()==Expected)) { return false; }
        TestEqual(TEXT("Each recorded incoming hit requests exactly one directional pulse"),
            Visuals->GetIncomingHapticTriggerCountForTesting(),ExpectedCount);
        TestEqual(TEXT("Each recorded incoming hit requests exactly one audio cue"),
            Visuals->GetImpactAudioTriggerCountForTesting(),ExpectedCount);
        TestEqual(TEXT("The incoming audio layer follows the struck material"),
            Visuals->GetLastImpactAudioCueForTesting(),
            UPaxGameAudioSubsystem::CueName(ExpectedAudio));
        TestEqual(TEXT("A player hit does not also request the generic impact pulse"),
            Visuals->GetImpactHapticTriggerCountForTesting(),0);
        TestTrue(TEXT("The incoming pulse has a finite direction and severity"),
            FMath::IsFinite(Visuals->GetLastIncomingHapticPanForTesting())
            && FMath::Abs(Visuals->GetLastIncomingHapticPanForTesting())<=1.f
            && FMath::IsFinite(Visuals->GetLastIncomingHapticScaleForTesting())
            && Visuals->GetLastIncomingHapticScaleForTesting()>0.f
            && Visuals->GetLastIncomingHapticScaleForTesting()<=1.12f);
        const auto& Markers=Visuals->GetDamageDirectionMarkers();
        if (!TestTrue(TEXT("The directional pulse has a visible source marker"),!Markers.IsEmpty())) { return false; }
        TestTrue(TEXT("The haptic pan follows the marker's screen direction"),
            FMath::IsNearlyEqual(Visuals->GetLastIncomingHapticPanForTesting(),
                Markers.Last().ScreenDirection.X,.01f));
        return true;
    };
    if (!CheckHit(6,0,false,PaxHaptics::EKind::IncomingShield,
        EPaxAudioCue::IncomingShield,TEXT("A shield-only hit selects the shield profile"))) { return false; }
    if (!CheckHit(0,4,false,PaxHaptics::EKind::IncomingHull,
        EPaxAudioCue::IncomingHull,TEXT("A hull hit selects the hull profile"))) { return false; }
    if (!CheckHit(3,5,true,PaxHaptics::EKind::IncomingCritical,
        EPaxAudioCue::IncomingCritical,TEXT("A critical hit selects the critical profile"))) { return false; }
    TestEqual(TEXT("The haptic additions leave the impact audio count untouched"),
        Visuals->GetImpactAudioTriggerCountForTesting(),3);

    Environment.Settings->SetCombatImpactEnabled(false);
    if (!AddRecordedImpact(*this,Fixture,8,0,false)) { return false; }
    AdvanceRecordedImpact(Visuals);
    TestEqual(TEXT("The master comfort switch removes the directional pulse"),
        Visuals->GetIncomingHapticTriggerCountForTesting(),3);
    TestEqual(TEXT("The master comfort switch still keeps the impact audio"),
        Visuals->GetImpactAudioTriggerCountForTesting(),4);
    TestEqual(TEXT("The silenced haptic path still leaves one material audio cue"),
        Visuals->GetLastImpactAudioCueForTesting(),FString(TEXT("IncomingShield")));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxCombatImpactComfortTogglesTest,
    "Pax.Campaign.Feedback.Impact.ComfortToggles",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FPaxCombatImpactComfortTogglesTest::RunTest(const FString&)
{
    FScopedCombatImpactSettings Environment;
    FCombatFeedbackVisualFixture Fixture;
    if (!Fixture.Initialize(*this,1,false,"sh_org_kokon")) { return false; }
    APaxCampaignVisualsActor* Visuals = Fixture.Visuals.Get();

    // Master off: the audible and numeric answer stays, all motion and the pad go.
    Environment.Settings->SetCombatImpactEnabled(false);
    if (!AddRecordedImpact(*this,Fixture,20,20,false)) { return false; }
    AdvanceRecordedImpact(Visuals);
    TestEqual(TEXT("Master off removes shake"),Visuals->GetImpactShakeTriggerCountForTesting(),0);
    TestEqual(TEXT("Master off removes hitstop"),Visuals->GetImpactHitStopTriggerCountForTesting(),0);
    TestEqual(TEXT("Master off removes the generic pad pulse"),Visuals->GetImpactHapticTriggerCountForTesting(),0);
    TestEqual(TEXT("Master off removes the directional incoming pulse"),
        Visuals->GetIncomingHapticTriggerCountForTesting(),0);
    TestEqual(TEXT("Master off keeps impact audio"),Visuals->GetImpactAudioTriggerCountForTesting(),1);
    TestTrue(TEXT("Master off keeps the pooled damage number"),
        Visuals->GetActiveCombatReadoutCountForTesting() >= 1);

    // Shake separately off: hitstop and pad remain.
    Environment.Settings->SetCombatImpactEnabled(true);
    Environment.Settings->SetCombatShakeEnabled(false);
    Environment.Settings->SetCombatHitstopEnabled(true);
    if (!AddRecordedImpact(*this,Fixture,20,20,false)) { return false; }
    Visuals->AdvancePresentationForTesting(0.f);
    Visuals->AdvancePresentationForTesting(.10f);
    if (Visuals->GetImpactHitStopTriggerCountForTesting() == 0)
    {
        Visuals->AdvancePresentationForTesting(.05f);
    }
    TestEqual(TEXT("Shake off suppresses only the camera shake"),
        Visuals->GetImpactShakeTriggerCountForTesting(),0);
    TestEqual(TEXT("Shake off leaves hitstop available"),
        Visuals->GetImpactHitStopTriggerCountForTesting(),1);
        TestEqual(TEXT("Shake off leaves the directional incoming pulse available"),
        Visuals->GetIncomingHapticTriggerCountForTesting(),1);
    TestEqual(TEXT("Shake off does not resurrect the generic player pulse"),
        Visuals->GetImpactHapticTriggerCountForTesting(),0);
    TestEqual(TEXT("Shake off keeps audio"),Visuals->GetImpactAudioTriggerCountForTesting(),2);
    TestTrue(TEXT("The live hitstop is active before the comfort change"),
        Visuals->GetPresentationHitStopRemainingForTesting() > 0.f);
    Environment.Settings->SetCombatImpactEnabled(false);
    Visuals->AdvancePresentationForTesting(0.f);
    TestEqual(TEXT("Turning the master off clears a running presentation hold immediately"),
        Visuals->GetPresentationHitStopRemainingForTesting(),0.f);

    // Hitstop separately off after clearing the previous hold.
    Environment.Settings->SetCombatImpactEnabled(true);
    Visuals->AdvancePresentationForTesting(1.f);
    Environment.Settings->SetCombatShakeEnabled(true);
    Environment.Settings->SetCombatHitstopEnabled(false);
    if (!AddRecordedImpact(*this,Fixture,20,20,false)) { return false; }
    AdvanceRecordedImpact(Visuals);
    TestEqual(TEXT("Hitstop off leaves shake available"),
        Visuals->GetImpactShakeTriggerCountForTesting(),1);
    TestEqual(TEXT("Hitstop off suppresses only the presentation hold"),
        Visuals->GetImpactHitStopTriggerCountForTesting(),1);
    TestEqual(TEXT("Hitstop off keeps audio"),Visuals->GetImpactAudioTriggerCountForTesting(),3);
    TestEqual(TEXT("Hitstop off keeps the directional incoming pulse"),
        Visuals->GetIncomingHapticTriggerCountForTesting(),2);
    TestTrue(TEXT("Hitstop off keeps the pooled number"),
        Visuals->GetActiveCombatReadoutCountForTesting() >= 1);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxTp03ReducedMotionCombatTest,
    "Pax.Spec.TP03.ReducedMotion",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FPaxTp03ReducedMotionCombatTest::RunTest(const FString&)
{
    FScopedCombatImpactSettings Environment;
    FCombatFeedbackVisualFixture Fixture;
    if (!Fixture.Initialize(*this,1,false,"sh_org_kokon")) { return false; }
    APaxCampaignVisualsActor* Visuals = Fixture.Visuals.Get();
    const int32 EffectsBefore = Visuals->GetEffectCount();

    Environment.Settings->SetReducedMenuMotion(true);
    if (!AddRecordedImpact(*this,Fixture,20,20,false)) { return false; }
    AdvanceRecordedImpact(Visuals);
    TestEqual(TEXT("Reduced motion removes the screen shake trigger"),
        Visuals->GetImpactShakeTriggerCountForTesting(),0);
    TestEqual(TEXT("Reduced motion removes the hitstop trigger"),
        Visuals->GetImpactHitStopTriggerCountForTesting(),0);
    TestEqual(TEXT("Reduced motion keeps every flash layer off"),
        Visuals->GetEffectCount(),EffectsBefore);
    TestEqual(TEXT("Reduced motion leaves no running shake"),
        Visuals->GetBattleShakeRemainingForTesting(),0.f);
    TestEqual(TEXT("Reduced motion leaves no running hitstop"),
        Visuals->GetPresentationHitStopRemainingForTesting(),0.f);
    TestEqual(TEXT("Reduced motion keeps the impact audio cue"),
        Visuals->GetImpactAudioTriggerCountForTesting(),1);
    TestTrue(TEXT("Reduced motion keeps the pooled damage number"),
        Visuals->GetActiveCombatReadoutCountForTesting() >= 1);

    Environment.Settings->SetReducedMenuMotion(false);
    if (!AddRecordedImpact(*this,Fixture,20,20,false)) { return false; }
    Visuals->AdvancePresentationForTesting(0.f);
    Visuals->AdvancePresentationForTesting(.10f);
    if (Visuals->GetImpactHitStopTriggerCountForTesting() == 0)
    {
        Visuals->AdvancePresentationForTesting(.05f);
    }
    TestTrue(TEXT("Motion on restores shake and hitstop"),
        Visuals->GetImpactShakeTriggerCountForTesting() >= 1
        && Visuals->GetImpactHitStopTriggerCountForTesting() >= 1
        && Visuals->GetBattleShakeRemainingForTesting() > 0.f
        && Visuals->GetPresentationHitStopRemainingForTesting() > 0.f);
    TestTrue(TEXT("Motion on restores the impact flash layers"),
        Visuals->GetEffectCount() > EffectsBefore);

    Environment.Settings->SetReducedMenuMotion(true);
    Visuals->AdvancePresentationForTesting(0.f);
    TestEqual(TEXT("Switching reduced motion on clears a running shake immediately"),
        Visuals->GetBattleShakeRemainingForTesting(),0.f);
    TestEqual(TEXT("Switching reduced motion on clears a running hitstop immediately"),
        Visuals->GetPresentationHitStopRemainingForTesting(),0.f);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxCombatImpactPoolBoundTest,
    "Pax.Campaign.Feedback.Impact.PoolBound",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FPaxCombatImpactPoolBoundTest::RunTest(const FString&)
{
    FScopedCombatImpactSettings Environment;
    FCombatFeedbackVisualFixture Fixture;
    if (!Fixture.Initialize(*this,1,false,"sh_org_kokon")) { return false; }
    APaxCampaignVisualsActor* Visuals = Fixture.Visuals.Get();
    const int32 Capacity = APaxCampaignVisualsActor::CombatReadoutCapacity;
    for (int32 Index = 0; Index < Capacity + 12; ++Index)
    {
        Visuals->SpawnCombatReadoutForTesting(FVector::ZeroVector,
            FString::Printf(TEXT("B%d"),Index),APaxCampaignVisualsActor::EPaxCombatReadoutKind::LightHit);
    }
    TestEqual(TEXT("The readout pool never exceeds its hard capacity"),
        Visuals->GetActiveCombatReadoutCountForTesting(),Capacity);
    Visuals->AdvancePresentationForTesting(2.f);
    TestEqual(TEXT("Every number releases itself after its lifetime"),
        Visuals->GetActiveCombatReadoutCountForTesting(),0);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxCombatImpactSettingsPersistenceTest,
    "Pax.Campaign.Feedback.Impact.SettingsPersistence",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FPaxCombatImpactSettingsPersistenceTest::RunTest(const FString&)
{
    const FString File = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir()
        / TEXT("QualityUpgrade") / (TEXT("impact-settings-")
        + FGuid::NewGuid().ToString(EGuidFormats::Digits) + TEXT(".ini")));
    {
        TStrongObjectPtr<UPaxUiTestSettings> Settings(NewObject<UPaxUiTestSettings>());
        Settings->SetToDefaults();
        TestTrue(TEXT("The master impact comfort switch defaults on"),Settings->GetCombatImpactEnabled());
        TestTrue(TEXT("The shake switch defaults on"),Settings->GetCombatShakeEnabled());
        TestTrue(TEXT("The hitstop switch defaults on"),Settings->GetCombatHitstopEnabled());
        TestTrue(TEXT("Haptic strength defaults to full"),FMath::IsNearlyEqual(Settings->GetHapticGain(),1.f));
        TestFalse(TEXT("Haptic mono defaults off"),Settings->GetHapticMono());
        Settings->SetHapticGain(2.f);
        TestTrue(TEXT("Haptic strength clamps above full"),FMath::IsNearlyEqual(Settings->GetHapticGain(),1.f));
        Settings->SetHapticGain(-1.f);
        TestTrue(TEXT("Haptic strength clamps below silence"),Settings->GetHapticGain()==0.f);
        Settings->SetCombatImpactEnabled(false);
        Settings->SetCombatShakeEnabled(false);
        Settings->SetCombatHitstopEnabled(true);
        Settings->SetHapticGain(.35f);
        Settings->SetHapticMono(true);
        Settings->SaveConfig(CPF_Config,*File);
    }
    {
        TStrongObjectPtr<UPaxUiTestSettings> Reloaded(NewObject<UPaxUiTestSettings>());
        Reloaded->SetToDefaults();
        Reloaded->LoadConfig(nullptr,*File);
        TestFalse(TEXT("Reopening keeps the master switch off"),Reloaded->GetCombatImpactEnabled());
        TestFalse(TEXT("Reopening keeps the separate shake switch off"),Reloaded->GetCombatShakeEnabled());
        TestTrue(TEXT("Reopening keeps the separately enabled hitstop"),Reloaded->GetCombatHitstopEnabled());
        TestTrue(TEXT("Reopening keeps the independent haptic strength"),
            FMath::IsNearlyEqual(Reloaded->GetHapticGain(),.35f,.001f));
        TestTrue(TEXT("Reopening keeps the haptic mono preference"),Reloaded->GetHapticMono());
        Reloaded->SetToDefaults();
        TestTrue(TEXT("Reset restores the accessible impact defaults"),
            Reloaded->GetCombatImpactEnabled()&&Reloaded->GetCombatShakeEnabled()
            &&Reloaded->GetCombatHitstopEnabled());
        TestTrue(TEXT("Reset restores full independent haptics"),
            FMath::IsNearlyEqual(Reloaded->GetHapticGain(),1.f)&&!Reloaded->GetHapticMono());
    }
    IFileManager::Get().Delete(*File,false,true);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxShieldBreakEventTest,
    "Pax.Campaign.Visual.ShieldBreakEvent",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FPaxShieldBreakEventTest::RunTest(const FString&)
{
    // The event is a state transition, not a per-tick state. A shield that is
    // already offline must not fire again, while an expiry on this exact tick is
    // online again and may break anew.
    TestTrue(TEXT("A newly offline barrier is one break"),
        APaxCampaignVisualsActor::IsShieldBreakTransition(0,16,8));
    TestFalse(TEXT("An already offline barrier is not a second break"),
        APaxCampaignVisualsActor::IsShieldBreakTransition(16,16,8));
    TestFalse(TEXT("A barrier that is online at this tick is not offline"),
        APaxCampaignVisualsActor::IsShieldBreakTransition(0,8,8));
    TestTrue(TEXT("A re-break at the recovery tick is a new break"),
        APaxCampaignVisualsActor::IsShieldBreakTransition(8,24,8));

    FScopedCombatImpactSettings Environment;
    FCombatFeedbackVisualFixture Fixture;
    if(!Fixture.Initialize(*this,1,false,"sh_org_kokon")) {return false;}
    APaxCampaignVisualsActor* Visuals=Fixture.Visuals.Get();
    const int32 EnemyShip=Fixture.Session->GetCampaign()->GetState().Ships[1].Id;
    const uint64 StateBefore=Fixture.Session->GetCampaign()->StateHash();
    Visuals->PresentShieldBreakForTesting(EnemyShip);
    TestEqual(TEXT("The shield failure presentation never writes simulation state"),
        Fixture.Session->GetCampaign()->StateHash(),StateBefore);
    TestEqual(TEXT("One break is one presentation event"),
        Visuals->GetShieldBreakTriggerCountForTesting(),1);
    TestEqual(TEXT("The break addresses the ship whose shield failed"),
        Visuals->GetLastShieldBreakShipIdForTesting(),EnemyShip);
    TestEqual(TEXT("The break owns a dedicated audio cue"),
        Visuals->GetLastShieldBreakAudioCueForTesting(),FString(TEXT("ShieldBreak")));
    TestEqual(TEXT("One break emits exactly one audio event"),
        Visuals->GetShieldBreakAudioTriggerCountForTesting(),1);
    TestEqual(TEXT("One break emits exactly one pad moment"),
        Visuals->GetShieldBreakHapticTriggerCountForTesting(),1);
    TestTrue(TEXT("The pad moment carries a real scale"),
        Visuals->GetLastShieldBreakHapticScaleForTesting() > 0.f);

    bool bFoundReadout=false;
    for(int32 Index=0;Index<Visuals->GetActiveCombatReadoutCountForTesting();++Index)
    {
        if(Visuals->GetCombatReadoutKindNameForTesting(Index)!=TEXT("ShieldBreak")) {continue;}
        bFoundReadout=true;
        TestEqual(TEXT("The break readout names the event"),
            Visuals->GetCombatReadoutTextForTesting(Index),FString(TEXT("SCHILDBRUCH")));
        TestEqual(TEXT("The break readout owns the broken-ring mark"),
            Visuals->GetCombatReadoutMarkNameForTesting(Index),FString(TEXT("ShieldBreak")));
        TestEqual(TEXT("The break readout stays on its target"),
            Visuals->GetCombatReadoutTargetShipIdForTesting(Index),EnemyShip);
    }
    TestTrue(TEXT("The break owns a protected readout, not a hit number"),bFoundReadout);
    TestTrue(TEXT("The break opens its own barrier ring"),
        Visuals->GetActiveBarrierRingCountForTesting() >= 1);

    int32 ShieldBursts=0;
    for(TActorIterator<AActor> It(Visuals->GetWorld());It;++It)
    {
        TArray<UNiagaraComponent*> Components;It->GetComponents(Components);
        for(const UNiagaraComponent* Component:Components)
        {
            if(Component&&Component->IsActive()&&Component->GetAsset()
                &&Component->GetAsset()->GetName()==TEXT("NS_Campaign_ShieldImpact")){++ShieldBursts;}
        }
    }
    TestTrue(TEXT("The break is visible through the shield Niagara layer"),ShieldBursts>=1);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxCombatTelemetryAudioHooksTest,
    "Pax.Campaign.Visual.TelemetryAudioHooks",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FPaxCombatTelemetryAudioHooksTest::RunTest(const FString&)
{
    // Transition boundaries are pure functions, so an already-offline shield is
    // not a second failure and a one-point morale drift is not a swing.
    TestTrue(TEXT("Restored shield value after the offline deadline is one recharge"),
        APaxCampaignVisualsActor::IsShieldRechargeTransition(0,1,8,8));
    TestFalse(TEXT("An offline barrier is not recharging yet"),
        APaxCampaignVisualsActor::IsShieldRechargeTransition(0,0,16,8));
    TestFalse(TEXT("An unchanged online barrier is not a recharge"),
        APaxCampaignVisualsActor::IsShieldRechargeTransition(1,1,0,8));
    TestTrue(TEXT("Cumulative DoT growth is one tick"),
        APaxCampaignVisualsActor::IsDotTick(4,9));
    TestFalse(TEXT("An unchanged DoT total is not another tick"),
        APaxCampaignVisualsActor::IsDotTick(9,9));
    TestTrue(TEXT("The last round leaving the magazine is a transition"),
        APaxCampaignVisualsActor::IsEmptyMagazineTransition(1,0));
    TestFalse(TEXT("An already empty magazine does not repeat"),
        APaxCampaignVisualsActor::IsEmptyMagazineTransition(0,0));
    TestTrue(TEXT("A lower crew count is a loss"), APaxCampaignVisualsActor::IsCrewLoss(100,94));
    TestFalse(TEXT("An unchanged crew count is not a loss"), APaxCampaignVisualsActor::IsCrewLoss(94,94));
    TestTrue(TEXT("A five-point morale move is a visible swing"),
        APaxCampaignVisualsActor::IsMoraleShift(80,75));
    TestFalse(TEXT("A four-point morale drift is below the swing threshold"),
        APaxCampaignVisualsActor::IsMoraleShift(80,76));

    FScopedCombatImpactSettings Environment;
    FCombatFeedbackVisualFixture Fixture;
    if(!Fixture.Initialize(*this,1,false,"sh_org_kokon")) {return false;}
    auto& State=const_cast<FPaxCampaignState&>(Fixture.Session->GetCampaign()->GetState());
    if(!TestTrue(TEXT("The fixture has a live player participant"),!State.Ships.empty())) {return false;}
    State.Tick+=1;
    FPaxCampaignShip& Ship=State.Ships[0];
    Ship.Shield=0;
    // The timer is a deadline: the next observed tick is exactly its expiry,
    // when the simulation restores the shield but leaves the deadline value in
    // place. This catches a recharge check that only looks for a reset timer.
    Ship.ShieldOfflineUntilTick=State.Tick+1;
    Fixture.Visuals->ObserveFeedbackEffectsForTesting();

    State.Tick+=1;
    Ship.Shield=1;
    Ship.Crew=91;
    Ship.Morale=72;
    Ship.Ammo=0;
    Ship.DotDamage=7;
    ++State.NextEventSequence;
    Fixture.Visuals->ObserveFeedbackEffectsForTesting();

    TestEqual(TEXT("A real recharge transition reaches its audio hook"),
        Fixture.Visuals->GetShieldRechargeAudioTriggerCountForTesting(),1);
    TestEqual(TEXT("A real DoT increase reaches its audio hook"),
        Fixture.Visuals->GetDotTickAudioTriggerCountForTesting(),1);
    TestEqual(TEXT("A real empty-magazine transition reaches its audio hook"),
        Fixture.Visuals->GetEmptyMagazineAudioTriggerCountForTesting(),1);
    TestEqual(TEXT("A real crew loss reaches its audio hook"),
        Fixture.Visuals->GetCrewLossAudioTriggerCountForTesting(),1);
    TestEqual(TEXT("A real morale swing reaches its audio hook"),
        Fixture.Visuals->GetMoraleShiftAudioTriggerCountForTesting(),1);
    TestEqual(TEXT("The last transition owns the diagnostic cue name"),
        Fixture.Visuals->GetLastCombatTelemetryAudioCueForTesting(),FString(TEXT("MoraleShift")));

    // Repeating the same snapshot must not replay any of the five transitions.
    State.Tick+=1;
    ++State.NextEventSequence;
    Fixture.Visuals->ObserveFeedbackEffectsForTesting();
    TestEqual(TEXT("An unchanged recharge does not repeat"),
        Fixture.Visuals->GetShieldRechargeAudioTriggerCountForTesting(),1);
    TestEqual(TEXT("An unchanged DoT total does not repeat"),
        Fixture.Visuals->GetDotTickAudioTriggerCountForTesting(),1);
    TestEqual(TEXT("An unchanged empty magazine does not repeat"),
        Fixture.Visuals->GetEmptyMagazineAudioTriggerCountForTesting(),1);
    TestEqual(TEXT("An unchanged crew does not repeat"),
        Fixture.Visuals->GetCrewLossAudioTriggerCountForTesting(),1);
    TestEqual(TEXT("An unchanged morale does not repeat"),
        Fixture.Visuals->GetMoraleShiftAudioTriggerCountForTesting(),1);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxCombatTelemetryThresholdHooksTest,
    "Pax.Campaign.Visual.TelemetryThresholdHooks",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FPaxCombatTelemetryThresholdHooksTest::RunTest(const FString&)
{
    TestTrue(TEXT("Crossing the low-ammo threshold is one warning"),
        APaxCampaignVisualsActor::IsAmmoLowTransition(30,20));
    TestFalse(TEXT("An already low magazine is not a second warning"),
        APaxCampaignVisualsActor::IsAmmoLowTransition(20,20));
    TestFalse(TEXT("A direct drop to empty belongs to EmptyMagazine, not AmmoLow"),
        APaxCampaignVisualsActor::IsAmmoLowTransition(30,0));
    TestTrue(TEXT("The first shield-learning step is audible"),
        APaxCampaignVisualsActor::IsShieldAdaptationTransition(0,5));
    TestTrue(TEXT("The 25% adaptation milestone is audible"),
        APaxCampaignVisualsActor::IsShieldAdaptationTransition(20,25));
    TestTrue(TEXT("The 50% adaptation milestone is audible"),
        APaxCampaignVisualsActor::IsShieldAdaptationTransition(45,50));
    TestFalse(TEXT("A five-point adaptation step after the first is not repeated"),
        APaxCampaignVisualsActor::IsShieldAdaptationTransition(5,10));
    TestFalse(TEXT("An unchanged adaptation is silent"),
        APaxCampaignVisualsActor::IsShieldAdaptationTransition(50,50));
    TestTrue(TEXT("Crossing the 50-point morale band is audible even on a small step"),
        APaxCampaignVisualsActor::IsMoraleShift(51,50));
    TestTrue(TEXT("Crossing the 25-point morale band is audible"),
        APaxCampaignVisualsActor::IsMoraleShift(26,25));
    TestTrue(TEXT("Crossing the 10-point morale band is audible"),
        APaxCampaignVisualsActor::IsMoraleShift(11,10));
    TestFalse(TEXT("A one-point morale drift above every band is still noise"),
        APaxCampaignVisualsActor::IsMoraleShift(80,79));

    FScopedCombatImpactSettings Environment;
    FCombatFeedbackVisualFixture Fixture;
    if(!Fixture.Initialize(*this,1,false,"sh_org_kokon")) {return false;}
    auto& State=const_cast<FPaxCampaignState&>(Fixture.Session->GetCampaign()->GetState());
    if(!TestTrue(TEXT("The fixture has a live player participant"),!State.Ships.empty())) {return false;}
    State.Tick+=1;
    FPaxCampaignShip& Ship=State.Ships[0];
    Ship.ShieldAdaptationPercent=5;
    Ship.Ammo=20;
    ++State.NextEventSequence;
    Fixture.Visuals->ObserveFeedbackEffectsForTesting();
    TestEqual(TEXT("A real shield-adaptation step reaches its audio hook"),
        Fixture.Visuals->GetShieldAdaptationAudioTriggerCountForTesting(),1);
    TestEqual(TEXT("A real low-ammo crossing reaches its audio hook"),
        Fixture.Visuals->GetAmmoLowAudioTriggerCountForTesting(),1);

    State.Tick+=1;
    ++State.NextEventSequence;
    Fixture.Visuals->ObserveFeedbackEffectsForTesting();
    TestEqual(TEXT("An unchanged adaptation does not repeat"),
        Fixture.Visuals->GetShieldAdaptationAudioTriggerCountForTesting(),1);
    TestEqual(TEXT("An unchanged low-ammo warning does not repeat"),
        Fixture.Visuals->GetAmmoLowAudioTriggerCountForTesting(),1);

    State.Tick+=1;
    Ship.ShieldAdaptationPercent=25;
    ++State.NextEventSequence;
    Fixture.Visuals->ObserveFeedbackEffectsForTesting();
    TestEqual(TEXT("The 25% adaptation milestone reaches the audio hook once"),
        Fixture.Visuals->GetShieldAdaptationAudioTriggerCountForTesting(),2);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxCombatMissAudioTest,
    "Pax.Campaign.Visual.MissAudio",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FPaxCombatMissAudioTest::RunTest(const FString&)
{
    FScopedCombatImpactSettings Environment;
    FCombatFeedbackVisualFixture Fixture;
    if(!Fixture.Initialize(*this,1,false)) {return false;}
    auto& State=const_cast<FPaxCampaignState&>(Fixture.Session->GetCampaign()->GetState());
    const auto& Source=State.Ships[0];
    const auto& Target=State.Ships[1];
    FPaxCampaignShotRecord Miss;
    Miss.Sequence=State.NextCombatShotSequence++;
    Miss.FireTick=State.Tick;Miss.BattleId=Fixture.BattleId;
    Miss.SourceShipId=Source.Id;Miss.SourceEmpireId=Source.OwnerEmpireId;
    Miss.TargetShipId=Target.Id;Miss.TargetEmpireId=Target.OwnerEmpireId;
    Miss.WeaponModuleId=Fixture.KineticId;
    Miss.SourceX=Source.BattleX;Miss.SourceY=Source.BattleY;
    Miss.TargetX=Target.BattleX;Miss.TargetY=Target.BattleY;
    Miss.bHit=false;Miss.bIntercepted=false;
    Miss.ShieldDamage=0;Miss.HullDamage=0;
    State.CombatShotJournal.push_back(Miss);
    ++State.NextEventSequence;
    Fixture.Visuals->AdvancePresentationForTesting(0.f);
    TestEqual(TEXT("A real clean miss reaches exactly one audio hook"),
        Fixture.Visuals->GetMissAudioTriggerCountForTesting(),1);
    Fixture.Visuals->AdvancePresentationForTesting(.05f);
    TestEqual(TEXT("The same miss does not repeat on the next presentation frame"),
        Fixture.Visuals->GetMissAudioTriggerCountForTesting(),1);
    return true;
}

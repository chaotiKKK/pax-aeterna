#include "Misc/AutomationTest.h"
#include "PaxGameAudioSubsystem.h"
#include "FPaxCampaign.h"

namespace
{
    float BedWeight(const TArray<FPaxAudioBedLayer>& Plan, EPaxAudioCue Cue)
    {
        for (const auto& Layer : Plan)
        {
            if (Layer.Cue == Cue) { return Layer.Weight; }
        }
        return -1.f;
    }

    bool ValidBedPlan(const TArray<FPaxAudioBedLayer>& Plan)
    {
        for (const auto& Layer : Plan)
        {
            if (!FMath::IsFinite(Layer.Weight) || Layer.Weight <= 0.f) { return false; }
            if (Layer.Bus != UPaxGameAudioSubsystem::CueBus(Layer.Cue)) { return false; }
        }
        return true;
    }
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxAdaptiveAudioThreatMixTest, "Pax.Campaign.Audio.AdaptiveThreatMix",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPaxAdaptiveAudioThreatMixTest::RunTest(const FString&)
{
    const auto Near = [](float A, float B) { return FMath::IsNearlyEqual(A, B, 1.e-4f); };
    FPaxCampaignSetup Setup;
    Setup.bExpandedCatalog = true;
    Setup.PlayerRace = *FPaxCampaignCatalog::RacePreset(2);
    FPaxCampaign Campaign;
    if (!TestTrue(TEXT("The adaptive audio campaign starts"), Campaign.NewGame(Setup).Ok()))
    {
        return false;
    }

    TestEqual(TEXT("A calm fresh campaign has no threat"), UPaxGameAudioSubsystem::EvaluateThreatLevel(Campaign, 0), 0.f);
    TestEqual(TEXT("An unknown empire never produces threat"), UPaxGameAudioSubsystem::EvaluateThreatLevel(Campaign, 99), 0.f);

    TArray<FPaxAudioBedLayer> Title, Galaxy, BattlePlan;
    UPaxGameAudioSubsystem::GetBedPlan(EPaxAudioCue::TitleSpace, Title);
    UPaxGameAudioSubsystem::GetBedPlan(EPaxAudioCue::QuietSpace, Galaxy);
    UPaxGameAudioSubsystem::GetBedPlan(EPaxAudioCue::CombatSpace, BattlePlan);
    TestEqual(TEXT("The static title plan keeps one layer"), Title.Num(), 1);
    TestEqual(TEXT("The static galaxy plan keeps two layers"), Galaxy.Num(), 2);
    TestEqual(TEXT("The static battle plan keeps three layers"), BattlePlan.Num(), 3);
    TestTrue(TEXT("The static galaxy bed keeps its authored weights"),
        Near(BedWeight(Galaxy, EPaxAudioCue::QuietSpace), .70f)
        && Near(BedWeight(Galaxy, EPaxAudioCue::MusicGalaxy), 1.f));
    TestTrue(TEXT("The static battle bed keeps its authored weights"),
        Near(BedWeight(BattlePlan, EPaxAudioCue::CombatSpace), 1.f)
        && Near(BedWeight(BattlePlan, EPaxAudioCue::MusicGalaxy), .45f)
        && Near(BedWeight(BattlePlan, EPaxAudioCue::MusicTension), 1.f));

    TArray<FPaxAudioBedLayer> ZeroGalaxy, ZeroBattle, LowGalaxy, HighGalaxy, ClampedGalaxy, NegativeGalaxy, HighBattle, HighTitle;
    UPaxGameAudioSubsystem::GetBedPlan(EPaxAudioCue::QuietSpace, ZeroGalaxy, 0.f);
    UPaxGameAudioSubsystem::GetBedPlan(EPaxAudioCue::CombatSpace, ZeroBattle, 0.f);
    TestEqual(TEXT("Zero threat preserves the static galaxy layer count"), ZeroGalaxy.Num(), 2);
    TestEqual(TEXT("Zero threat preserves the static battle layer count"), ZeroBattle.Num(), 3);
    TestTrue(TEXT("Zero threat preserves every static battle weight"),
        Near(BedWeight(ZeroBattle, EPaxAudioCue::CombatSpace), 1.f)
        && Near(BedWeight(ZeroBattle, EPaxAudioCue::MusicGalaxy), .45f)
        && Near(BedWeight(ZeroBattle, EPaxAudioCue::MusicTension), 1.f));

    UPaxGameAudioSubsystem::GetBedPlan(EPaxAudioCue::QuietSpace, LowGalaxy, .2f);
    TestEqual(TEXT("Low galaxy threat stays on the calm two-layer plan"), LowGalaxy.Num(), 2);
    TestTrue(TEXT("Low galaxy threat only eases the existing layers"),
        Near(BedWeight(LowGalaxy, EPaxAudioCue::QuietSpace), .68f)
        && Near(BedWeight(LowGalaxy, EPaxAudioCue::MusicGalaxy), .96f)
        && BedWeight(LowGalaxy, EPaxAudioCue::MusicTension) < 0.f);

    UPaxGameAudioSubsystem::GetBedPlan(EPaxAudioCue::QuietSpace, HighGalaxy, 1.f);
    TestEqual(TEXT("High galaxy threat adds the quiet tension layer"), HighGalaxy.Num(), 3);
    TestTrue(TEXT("High galaxy threat raises tension while easing the travel bed"),
        Near(BedWeight(HighGalaxy, EPaxAudioCue::QuietSpace), .60f)
        && Near(BedWeight(HighGalaxy, EPaxAudioCue::MusicGalaxy), .80f)
        && Near(BedWeight(HighGalaxy, EPaxAudioCue::MusicTension), .70f));
    TestTrue(TEXT("The high galaxy plan only uses valid positive layers"), ValidBedPlan(HighGalaxy));

    UPaxGameAudioSubsystem::GetBedPlan(EPaxAudioCue::QuietSpace, ClampedGalaxy, 5.f);
    TestTrue(TEXT("Threat above one clamps to the full threat plan"),
        ClampedGalaxy.Num() == HighGalaxy.Num()
        && Near(BedWeight(ClampedGalaxy, EPaxAudioCue::MusicTension), .70f));
    UPaxGameAudioSubsystem::GetBedPlan(EPaxAudioCue::QuietSpace, NegativeGalaxy, -3.f);
    TestTrue(TEXT("Negative threat clamps to the calm plan"),
        NegativeGalaxy.Num() == 2
        && Near(BedWeight(NegativeGalaxy, EPaxAudioCue::MusicGalaxy), 1.f));

    UPaxGameAudioSubsystem::GetBedPlan(EPaxAudioCue::CombatSpace, HighBattle, 1.f);
    TestEqual(TEXT("Full battle threat keeps all three combat layers"), HighBattle.Num(), 3);
    TestTrue(TEXT("Full battle threat raises tension and lowers the travel layer"),
        Near(BedWeight(HighBattle, EPaxAudioCue::CombatSpace), .90f)
        && Near(BedWeight(HighBattle, EPaxAudioCue::MusicGalaxy), .30f)
        && Near(BedWeight(HighBattle, EPaxAudioCue::MusicTension), 1.30f));
    TestTrue(TEXT("The full battle plan only uses valid positive layers"), ValidBedPlan(HighBattle));
    UPaxGameAudioSubsystem::GetBedPlan(EPaxAudioCue::TitleSpace, HighTitle, 1.f);
    TestEqual(TEXT("Threat never adds layers to the menu music"), HighTitle.Num(), 1);
    TestTrue(TEXT("The menu music keeps its authored weight"),
        Near(BedWeight(HighTitle, EPaxAudioCue::TitleSpace), 1.f));

    // Stage a real active battle with a living player ship. The evaluator must
    // read that state without mutating the campaign.
    auto& State = const_cast<FPaxCampaignState&>(Campaign.GetState());
    int32 PlayerShipId = 0;
    int32 PlayerShipSystem = 0;
    for (const auto& Ship : State.Ships)
    {
        if (Ship.OwnerEmpireId == 0 && Ship.Hull > 0)
        {
            PlayerShipId = Ship.Id;
            PlayerShipSystem = Ship.SystemId;
            break;
        }
    }
    if (!TestTrue(TEXT("The player starts with a living ship"), PlayerShipId > 0))
    {
        return false;
    }
    bool bOwnColony = false;
    for (const auto& Planet : State.Planets)
    {
        if (Planet.OwnerEmpireId == 0 && !Planet.bDestroyed && Planet.SystemId == PlayerShipSystem)
        {
            bOwnColony = true;
            break;
        }
    }
    for (auto& Ship : State.Ships)
    {
        if (Ship.Id == PlayerShipId)
        {
            Ship.Hull = Ship.MaxHull;
            Ship.BattleId = 9001;
            break;
        }
    }
    FPaxCampaignBattle Battle;
    Battle.Id = 9001;
    Battle.SystemId = PlayerShipSystem;
    Battle.bActive = true;
    Battle.WinnerEmpireId = -1;
    Battle.StartedTick = State.Tick;
    Battle.ShipIds = {PlayerShipId};
    State.Battles.push_back(Battle);

    const uint64 HashBefore = Campaign.StateHash();
    const float Threat = UPaxGameAudioSubsystem::EvaluateThreatLevel(Campaign, 0);
    TestTrue(TEXT("An active battle with a living player ship raises threat"), Threat >= .75f && Threat <= 1.f);
    TestTrue(TEXT("A battle over an own colony reaches the expected stage"),
        FMath::IsNearlyEqual(Threat, bOwnColony ? .85f : .75f, .001f));
    TestEqual(TEXT("Threat evaluation never mutates the campaign"), Campaign.StateHash(), HashBefore);
    return true;
}

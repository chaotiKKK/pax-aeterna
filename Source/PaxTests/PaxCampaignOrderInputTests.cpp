#include "Misc/AutomationTest.h"
#include "PaxCampaignSelection.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxCampaignSelectionInputTest, "Pax.Campaign.Input.SelectionOwnership",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPaxCampaignSelectionInputTest::RunTest(const FString& Parameters)
{
    FPaxCampaign Campaign;
    if (!Campaign.NewGame(FPaxCampaignSetup())) { AddError(TEXT("Campaign fixture failed")); return false; }
    const uint64 Before = Campaign.StateHash();
    const auto Single = PaxCampaignSelection::Select(Campaign, 0, {2}, {3, 1, 1, 999, 0}, false);
    TestTrue(TEXT("Single selection replaces the old selection with one valid owned ID"), Single == TArray<int32>{1});
    const auto Additive = PaxCampaignSelection::Select(Campaign, 0, {1, 3, 1}, {2, 4, 999}, true);
    TestTrue(TEXT("Shift selection keeps owned ships, adds owned hits and deduplicates"), Additive == TArray<int32>({1, 2}));
    TestTrue(TEXT("Empty ordinary click clears selection"), PaxCampaignSelection::Select(Campaign, 0, {1, 2}, {}, false).IsEmpty());
    TestTrue(TEXT("Empty Shift click preserves the current owned selection"), PaxCampaignSelection::Select(Campaign, 0, {1, 2}, {}, true) == TArray<int32>({1, 2}));
    TestTrue(TEXT("Another empire cannot reuse the local player's selected IDs"), PaxCampaignSelection::Select(Campaign, 1, {1, 2}, {3}, true) == TArray<int32>{3});
    TestEqual(TEXT("Input selection never changes authoritative campaign state"), Campaign.StateHash(), Before);
    if (!Campaign.DoColonize(0, 12, 2)) { AddError(TEXT("The real arche consumption fixture failed")); return false; }
    TestTrue(TEXT("Consumed/dead ships are pruned from a persistent selection"), PaxCampaignSelection::Select(Campaign, 0, {1, 2}, {}, true) == TArray<int32>{1});
    const uint64 ConsumedState = Campaign.StateHash();
    PaxCampaignSelection::Select(Campaign, 0, {1}, {1}, false);
    TestEqual(TEXT("Repeated input selection leaves authoritative state unchanged"), Campaign.StateHash(), ConsumedState);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxCampaignMarqueeInputTest, "Pax.Campaign.Input.Marquee",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPaxCampaignMarqueeInputTest::RunTest(const FString& Parameters)
{
    FPaxCampaign Campaign;
    if (!Campaign.NewGame(FPaxCampaignSetup())) { AddError(TEXT("Campaign fixture failed")); return false; }
    const TArray<FPaxProjectedCampaignShip> Ships = {
        {1, FBox2D(FVector2D(50, 60), FVector2D(90, 100)), true},
        {2, FBox2D(FVector2D(150, 60), FVector2D(190, 100)), true},
        {3, FBox2D(FVector2D(55, 65), FVector2D(85, 90)), true},
        {2, FBox2D(FVector2D(60, 65), FVector2D(80, 90)), false}};
    TestTrue(TEXT("Reverse-direction marquee selects visible owned assemblies only"),
        PaxCampaignSelection::Marquee(Campaign, 0, {}, Ships, FVector2D(110, 120), FVector2D(40, 40), false) == TArray<int32>{1});
    TestTrue(TEXT("Shift marquee adds to existing selection without enemy IDs"),
        PaxCampaignSelection::Marquee(Campaign, 0, {2}, Ships, FVector2D(40, 40), FVector2D(110, 120), true) == TArray<int32>({1, 2}));
    TestTrue(TEXT("Wide marquee selects both owned ships"),
        PaxCampaignSelection::Marquee(Campaign, 0, {}, Ships, FVector2D(40, 40), FVector2D(200, 120), false) == TArray<int32>({1, 2}));
    return true;
}

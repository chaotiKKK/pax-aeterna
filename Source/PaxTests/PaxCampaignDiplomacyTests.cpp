#include "Misc/AutomationTest.h"
#include "UObject/Package.h"
#include "Engine/GameInstance.h"
#include "Engine/Engine.h"
#include "HAL/FileManager.h"
#include "Misc/Guid.h"
#include "Misc/Paths.h"
#include "Misc/ScopeExit.h"
#include "UObject/StrongObjectPtr.h"

#include "Blueprint/WidgetTree.h"
#include "Components/ProgressBar.h"
#include "Components/ScrollBox.h"
#include "Components/TextBlock.h"
#include "PaxAppShellWidget.h"
#include "PaxCampaignBriefing.h"
#include "PaxCampaignDiplomacy.h"
#include "PaxCampaignSubsystem.h"
#include "PaxGameUserSettings.h"
#include "PaxShellActionButton.h"
#include "PaxUiTestSettings.h"
#include "PaxUiTheme.h"
#include "FPaxCampaignAbilities.h"
#include "FPaxResearchCatalog.h"

#include <algorithm>
#include <cstring>

namespace
{
FPaxCampaignSetup DiplomacySetup(int32 Seed = 7)
{
    FPaxCampaignSetup Setup;
    Setup.bExpandedCatalog = true;
    Setup.PhysicalWorldVersion = 1;
    Setup.CombatFeedbackVersion = 1;
    Setup.ResearchPacingVersion = 1;
    Setup.SalvageVersion = 1;
    Setup.AstronomicalDaysPerSimSecondMillionths = FPaxCampaignSetup::CurrentAstronomicalDaysPerSimSecondMillionths;
    Setup.FreeTravelVersion = 1;
    Setup.RangeTacticsVersion = 1;
    Setup.EscortVersion = 1;
    Setup.CombatBalanceVersion = 1;
    Setup.FreePortVersion = 1;
    Setup.GalaxyFogOfWarVersion = 1;
    Setup.Seed = Seed;
    Setup.SystemCount = 8;
    Setup.CampaignGoal = 0;
    Setup.AiDifficulty = 1;
    return Setup;
}

FPaxCampaignCommand DiplomacyAbility(int32 EmpireId, int32 TargetEmpireId, int32 AbilityId, int32 Y = 0)
{
    FPaxCampaignCommand Command;
    Command.Kind = EPaxCampaignCommandKind::Ability;
    Command.EmpireId = EmpireId;
    Command.DefinitionId = AbilityId;
    Command.X = TargetEmpireId;
    Command.Y = Y;
    return Command;
}

void GrantTechClosure(FPaxCampaignEmpire& Empire, int32 TechId)
{
    const auto* Tech = FPaxResearchCatalog::Tech(TechId);
    if (!Tech) { return; }
    for (int32 Prerequisite : Tech->Prerequisites) { GrantTechClosure(Empire, Prerequisite); }
    if (std::find(Empire.CompletedTechIds.begin(), Empire.CompletedTechIds.end(), TechId) == Empire.CompletedTechIds.end())
    {
        Empire.CompletedTechIds.push_back(TechId);
    }
}

// Diplomacy abilities sit behind the social research line; grant it with its prerequisites so
// every tested state stays valid and the tests hit the fixed rules.
void GrantDiplomacyResearch(FPaxCampaign& Game)
{
    auto* Empire = const_cast<FPaxCampaignEmpire*>(Game.FindEmpire(0));
    if (!Empire) { return; }
    for (const char* Key : { "soz_diplomatie_1", "soz_diplomatie_2", "soz_diplomatie_3", "soz_diplomatie_4", "soz_diplomatie_5" })
    {
        if (const auto* Tech = FPaxResearchCatalog::TechByKey(Key)) { GrantTechClosure(*Empire, Tech->Id); }
    }
    Game.InvalidateDerivedStats();
}

int32 CountDiplomacyEvents(const FPaxCampaignState& State)
{
    int32 Count = 0;
    for (const auto& Event : State.Events)
    {
        if (Event.Kind == EPaxCampaignEventKind::DiplomacyChanged) { ++Count; }
    }
    return Count;
}

int32 StoredFormatVersion(const std::vector<uint8_t>& Bytes)
{
    int32 Version = 0;
    if (Bytes.size() >= 12) { std::memcpy(&Version, Bytes.data() + 8, sizeof(Version)); }
    return Version;
}

FLinearColor LabelColor(const UTextBlock* Label)
{
    return Label ? Label->GetColorAndOpacity().GetSpecifiedColor() : FLinearColor::Black;
}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxCampaignDiplomacyRulesTest, "Pax.Campaign.Rules.Diplomacy",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FPaxCampaignDiplomacyRulesTest::RunTest(const FString&)
{
    FPaxCampaign Game;
    if (!TestTrue(TEXT("Diplomacy campaign starts"), Game.NewGame(DiplomacySetup()).Ok())) { return false; }
    auto& State = const_cast<FPaxCampaignState&>(Game.GetState());
    const auto* Relation = Game.FindRelation(0, 1);
    if (!TestNotNull(TEXT("The starting relation entry exists"), Relation)) { return false; }
    TestEqual(TEXT("Relation starts at war"), static_cast<int32>(Relation->Level), static_cast<int32>(EPaxCampaignRelation::War));
    TestEqual(TEXT("Relation value starts at 20"), Relation->Value, 20);
    TestEqual(TEXT("The API reads the stored relation value"), Game.GetRelationValue(0, 1), 20);
    TestEqual(TEXT("No delta at start"), Relation->LastDelta, 0);
    TestTrue(TEXT("No reason at start"), Relation->LastReason == EPaxCampaignDiplomacyReason::None);
    TestEqual(TEXT("Contact threshold is 20"), FPaxCampaign::DiplomacyThresholdFor(EPaxCampaignRelation::Contact), 20);
    TestEqual(TEXT("Trade threshold is 35"), FPaxCampaign::DiplomacyThresholdFor(EPaxCampaignRelation::Trade), 35);
    TestEqual(TEXT("Alliance threshold is 55"), FPaxCampaign::DiplomacyThresholdFor(EPaxCampaignRelation::Alliance), 55);
    TestEqual(TEXT("Federation threshold is 75"), FPaxCampaign::DiplomacyThresholdFor(EPaxCampaignRelation::Federation), 75);
    const FString Rules = PaxDiplomacy::RuleSummary();
    TestTrue(TEXT("The rule summary names all thresholds and penalties"), Rules.Contains(TEXT("Kontakt ab 20")) && Rules.Contains(TEXT("Handelsvertrag ab 35"))
        && Rules.Contains(TEXT("Bündnis ab 55")) && Rules.Contains(TEXT("Föderation ab 75")) && Rules.Contains(TEXT("Ablehnung -4")) && Rules.Contains(TEXT("Krieg -30")));

    // The social research line unlocks the treaty actions; before it the campaign rules refuse them.
    TestEqual(TEXT("Contact needs the contact research first"), static_cast<int32>(Game.CanCommand(DiplomacyAbility(0, 1, 8009)).Error), static_cast<int32>(EPaxCampaignError::Locked));
    GrantDiplomacyResearch(Game);
    TestFalse(TEXT("Trade cannot skip the contact level"), Game.CanCommand(DiplomacyAbility(0, 1, 8010)).Ok());
    TestFalse(TEXT("Alliance cannot skip the trade level"), Game.CanCommand(DiplomacyAbility(0, 1, 8011)).Ok());
    TestFalse(TEXT("Federation cannot skip the alliance level"), Game.CanCommand(DiplomacyAbility(0, 1, 8012)).Ok());
    TestTrue(TEXT("Contact can be offered at war"), Game.CanCommand(DiplomacyAbility(0, 1, 8009)).Ok());

    // Contact at 20 meets the threshold: accepted, +8, level contact.
    const int32 EventsBefore = CountDiplomacyEvents(State);
    if (!TestTrue(TEXT("Contact is accepted at 20"), Game.DoAbility(DiplomacyAbility(0, 1, 8009)).Ok())) { return false; }
    Relation = Game.FindRelation(0, 1);
    TestEqual(TEXT("Contact becomes the relation level"), static_cast<int32>(Relation->Level), static_cast<int32>(EPaxCampaignRelation::Contact));
    TestEqual(TEXT("Contact adds 8"), Relation->Value, 28);
    TestEqual(TEXT("The contact delta is recorded"), Relation->LastDelta, 8);
    TestTrue(TEXT("The contact reason is recorded"), Relation->LastReason == EPaxCampaignDiplomacyReason::ContactAccepted);
    TestEqual(TEXT("The change tick is recorded"), Relation->LastChangeTick, State.Tick);
    TestEqual(TEXT("The diplomacy change reaches the event history"), CountDiplomacyEvents(State), EventsBefore + 1);
    TestFalse(TEXT("Contact cannot be offered twice"), Game.CanCommand(DiplomacyAbility(0, 1, 8009)).Ok());
    TestFalse(TEXT("Alliance still needs the trade agreement"), Game.CanCommand(DiplomacyAbility(0, 1, 8011)).Ok());

    // Trade at 28 is below 35: declined, -4, level and reason recorded.
    const int32 InfluenceBeforeTrade = Game.FindEmpire(0)->Stock.Influence;
    if (!TestTrue(TEXT("Trade offer below the threshold can be sent"), Game.DoAbility(DiplomacyAbility(0, 1, 8010)).Ok())) { return false; }
    Relation = Game.FindRelation(0, 1);
    TestEqual(TEXT("A declined trade keeps the contact level"), static_cast<int32>(Relation->Level), static_cast<int32>(EPaxCampaignRelation::Contact));
    TestEqual(TEXT("A declined offer costs 4 relation value"), Relation->Value, 24);
    TestEqual(TEXT("The decline delta is -4"), Relation->LastDelta, -4);
    TestTrue(TEXT("The decline reason names the trade agreement"), Relation->LastReason == EPaxCampaignDiplomacyReason::TradeDeclined);
    TestEqual(TEXT("The declined offer still costs its influence"), InfluenceBeforeTrade - Game.FindEmpire(0)->Stock.Influence, 15);

    // Gift: +12, costs 25 influence, cooldown blocks a second gift.
    const int32 InfluenceBeforeGift = Game.FindEmpire(0)->Stock.Influence;
    if (!TestTrue(TEXT("Gift is accepted"), Game.DoAbility(DiplomacyAbility(0, 1, 8021)).Ok())) { return false; }
    Relation = Game.FindRelation(0, 1);
    TestEqual(TEXT("Gift adds 12"), Relation->Value, 36);
    TestEqual(TEXT("Gift delta is +12"), Relation->LastDelta, 12);
    TestTrue(TEXT("Gift reason is recorded"), Relation->LastReason == EPaxCampaignDiplomacyReason::Gift);
    TestEqual(TEXT("Gift costs 25 influence"), InfluenceBeforeGift - Game.FindEmpire(0)->Stock.Influence, 25);
    TestEqual(TEXT("A second gift waits for the cooldown"), static_cast<int32>(Game.CanCommand(DiplomacyAbility(0, 1, 8021)).Error), static_cast<int32>(EPaxCampaignError::Busy));

    // Trade now passes at 36: accepted, +12, value 48.
    if (!TestTrue(TEXT("Trade is accepted from 36"), Game.DoAbility(DiplomacyAbility(0, 1, 8010)).Ok())) { return false; }
    Relation = Game.FindRelation(0, 1);
    TestEqual(TEXT("Trade becomes the relation level"), static_cast<int32>(Relation->Level), static_cast<int32>(EPaxCampaignRelation::Trade));
    TestEqual(TEXT("Trade acceptance adds 12"), Relation->Value, 48);
    TestEqual(TEXT("The trade delta is recorded"), Relation->LastDelta, 12);
    TestTrue(TEXT("The trade reason is recorded"), Relation->LastReason == EPaxCampaignDiplomacyReason::TradeAccepted);

    // Resource trade: a completed deal raises the relation by 2.
    Game.AdvanceTicks(300);
    if (!TestTrue(TEXT("Resource trade is ready after the cooldown"), Game.DoAbility(DiplomacyAbility(0, 1, 8016, 20)).Ok())) { return false; }
    Relation = Game.FindRelation(0, 1);
    TestEqual(TEXT("A completed trade deal adds 2"), Relation->Value, 50);
    TestEqual(TEXT("The deal delta is +2"), Relation->LastDelta, 2);
    TestTrue(TEXT("The deal reason is recorded"), Relation->LastReason == EPaxCampaignDiplomacyReason::TradeDeal);

    // Alliance at 50 is below 55: declined, -4, value 46.
    if (!TestTrue(TEXT("Alliance offer below the threshold can be sent"), Game.DoAbility(DiplomacyAbility(0, 1, 8011)).Ok())) { return false; }
    Relation = Game.FindRelation(0, 1);
    TestEqual(TEXT("A declined alliance keeps the trade level"), static_cast<int32>(Relation->Level), static_cast<int32>(EPaxCampaignRelation::Trade));
    TestEqual(TEXT("The alliance decline costs 4"), Relation->Value, 46);
    TestTrue(TEXT("The decline reason names the alliance"), Relation->LastReason == EPaxCampaignDiplomacyReason::AllianceDeclined);

    // War ends the treaty and costs 30: 46 -> 16.
    if (!TestTrue(TEXT("War can be declared with a treaty"), Game.DoAbility(DiplomacyAbility(0, 1, 8014)).Ok())) { return false; }
    Relation = Game.FindRelation(0, 1);
    TestEqual(TEXT("War becomes the relation level"), static_cast<int32>(Relation->Level), static_cast<int32>(EPaxCampaignRelation::War));
    TestEqual(TEXT("War costs 30 relation value"), Relation->Value, 16);
    TestEqual(TEXT("The war delta is -30"), Relation->LastDelta, -30);
    TestTrue(TEXT("The war reason is recorded"), Relation->LastReason == EPaxCampaignDiplomacyReason::WarDeclared);
    TestEqual(TEXT("War cannot be declared twice"), static_cast<int32>(Game.CanCommand(DiplomacyAbility(0, 1, 8014)).Error), static_cast<int32>(EPaxCampaignError::Locked));

    // Declined contact offers never push the value below 0; the last recorded delta states the real floor change.
    for (int32 Index = 0; Index < 5; ++Index)
    {
        const int32 Expected = 16 - 4 * (Index + 1) > 0 ? 16 - 4 * (Index + 1) : 0;
        if (!TestTrue(TEXT("Contact offer below the threshold can be sent"), Game.DoAbility(DiplomacyAbility(0, 1, 8009)).Ok())) { return false; }
        Relation = Game.FindRelation(0, 1);
        TestEqual(TEXT("Declines clamp the relation value at zero"), Relation->Value, Expected);
        TestTrue(TEXT("A below-threshold contact offer is declined"), Relation->LastReason == EPaxCampaignDiplomacyReason::ContactDeclined);
    }
    TestEqual(TEXT("The floor decline records the real delta of zero"), Relation->LastDelta, 0);

    // A maxed relation refuses further gifts.
    Game.AdvanceTicks(40);
    const_cast<FPaxCampaignRelation*>(Game.FindRelation(0, 1))->Value = FPaxCampaign::DiplomacyMaxValue;
    TestEqual(TEXT("A gift is locked at the maximum value"), static_cast<int32>(Game.CanCommand(DiplomacyAbility(0, 1, 8021)).Error), static_cast<int32>(EPaxCampaignError::Locked));

    // A human rival does not answer by AI rules: the offer waits until it is accepted.
    FPaxCampaign Hotseat;
    if (!TestTrue(TEXT("Hotseat campaign starts"), Hotseat.NewGame(DiplomacySetup(11)).Ok())) { return false; }
    GrantDiplomacyResearch(Hotseat);
    if (!TestTrue(TEXT("The rival can be set to human control"), Hotseat.SetEmpireAI(1, false).Ok())) { return false; }
    if (!TestTrue(TEXT("Contact offer to a human is sent"), Hotseat.DoAbility(DiplomacyAbility(0, 1, 8009)).Ok())) { return false; }
    const auto* Pending = Hotseat.FindRelation(0, 1);
    if (!TestNotNull(TEXT("The hotseat relation exists"), Pending)) { return false; }
    TestTrue(TEXT("The human offer waits as a pending offer"), Pending->Level == EPaxCampaignRelation::War && Pending->PendingFromEmpireId == 0 && Pending->PendingLevel == 1);
    TestEqual(TEXT("A pending offer does not change the relation value"), Pending->Value, 20);
    if (!TestTrue(TEXT("The human accepts the pending offer"), Hotseat.DoAbility(DiplomacyAbility(1, 0, 8013)).Ok())) { return false; }
    Pending = Hotseat.FindRelation(0, 1);
    TestTrue(TEXT("The accepted offer sets the treaty level"), Pending->Level == EPaxCampaignRelation::Contact);
    TestEqual(TEXT("The accepted offer adds 8"), Pending->Value, 28);
    TestEqual(TEXT("The accepted offer records its delta"), Pending->LastDelta, 8);
    TestTrue(TEXT("The accepted offer records its reason"), Pending->LastReason == EPaxCampaignDiplomacyReason::OfferAccepted);

    // Presentation terms follow the fixed rules, including the English dictionary.
    TestEqual(TEXT("A declined alliance names its threshold"), PaxDiplomacy::ReasonText(EPaxCampaignDiplomacyReason::AllianceDeclined), FString(TEXT("Bündnis abgelehnt (nötig 55)")));
    TestEqual(TEXT("The change line carries delta and reason"), PaxDiplomacy::ChangeText(*Hotseat.FindRelation(0, 1)), FString(TEXT("Letzte Änderung: +8 · Angebot angenommen")));
    TestEqual(TEXT("Diplomacy has an English name"), FPaxLocalization::Translate(TEXT("Diplomatie"), 1), FString(TEXT("Diplomacy")));
    TestEqual(TEXT("Treaty levels have English names"), FPaxLocalization::Translate(TEXT("Handelsvertrag"), 1), FString(TEXT("Trade agreement")));
    TestEqual(TEXT("Decline phrases translate their template"), FPaxLocalization::Translate(TEXT("%s abgelehnt (nötig %d)"), 1), FString(TEXT("%s declined (needs %d)")));
    TestEqual(TEXT("The research hint translates its template"), FPaxLocalization::Translate(TEXT("Benötigt Forschung: %s (Stufe %d)."), 1), FString(TEXT("Requires research: %s (level %d).")));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxCampaignDiplomacyCodecTest, "Pax.Campaign.Rules.DiplomacyCodec",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FPaxCampaignDiplomacyCodecTest::RunTest(const FString&)
{
    FPaxCampaign Game;
    if (!TestTrue(TEXT("Campaign starts for the codec test"), Game.NewGame(DiplomacySetup()).Ok())) { return false; }
    GrantDiplomacyResearch(Game);
    if (!TestTrue(TEXT("Contact is accepted"), Game.DoAbility(DiplomacyAbility(0, 1, 8009)).Ok())) { return false; }
    Game.AdvanceTicks(10);
    if (!TestTrue(TEXT("Gift is accepted"), Game.DoAbility(DiplomacyAbility(0, 1, 8021)).Ok())) { return false; }

    // A changed relation selects format 20 and keeps every field.
    const std::vector<uint8_t> Bytes = Game.Serialize();
    if (!TestFalse(TEXT("A changed relation writes a format 20 save"), Bytes.empty())) { return false; }
    TestEqual(TEXT("A changed relation selects format 20"), StoredFormatVersion(Bytes), FPaxCampaign::DiplomacyFormatVersion);
    FPaxCampaign Loaded;
    if (!TestTrue(TEXT("Format 20 save loads"), FPaxCampaign::Deserialize(Bytes, Loaded).Ok())) { return false; }
    const auto* LoadedRelation = Loaded.FindRelation(0, 1);
    if (!TestNotNull(TEXT("The loaded relation exists"), LoadedRelation)) { return false; }
    TestTrue(TEXT("The loaded relation keeps its level"), LoadedRelation->Level == EPaxCampaignRelation::Contact);
    TestEqual(TEXT("The loaded relation keeps its value"), LoadedRelation->Value, 40);
    TestEqual(TEXT("The loaded relation keeps its delta"), LoadedRelation->LastDelta, 12);
    TestTrue(TEXT("The loaded relation keeps its reason"), LoadedRelation->LastReason == EPaxCampaignDiplomacyReason::Gift);
    TestEqual(TEXT("The loaded relation keeps its change tick"), static_cast<int32>(LoadedRelation->LastChangeTick), 10);
    TestEqual(TEXT("The roundtrip keeps the state hash"), Loaded.StateHash(), Game.StateHash());

    // Default relations keep the older save format and load with the starting value.
    FPaxCampaign Plain;
    if (!TestTrue(TEXT("Plain campaign starts"), Plain.NewGame(DiplomacySetup()).Ok())) { return false; }
    const std::vector<uint8_t> PlainBytes = Plain.Serialize();
    TestTrue(TEXT("A default campaign keeps the older save format"), !PlainBytes.empty() && StoredFormatVersion(PlainBytes) < FPaxCampaign::DiplomacyFormatVersion);
    FPaxCampaign PlainLoaded;
    if (!TestTrue(TEXT("Default save loads"), FPaxCampaign::Deserialize(PlainBytes, PlainLoaded).Ok())) { return false; }
    const auto* PlainRelation = PlainLoaded.FindRelation(0, 1);
    if (!TestNotNull(TEXT("The default relation exists"), PlainRelation)) { return false; }
    TestTrue(TEXT("Old saves load the default relation"), PlainRelation->Value == FPaxCampaign::DiplomacyStartValue
        && PlainRelation->LastDelta == 0 && PlainRelation->LastReason == EPaxCampaignDiplomacyReason::None && PlainRelation->LastChangeTick == 0);

    // Validation rejects a broken relation entry and accepts the repaired one.
    auto& BrokenRelation = const_cast<FPaxCampaignRelation&>(*Game.FindRelation(0, 1));
    BrokenRelation.Value = FPaxCampaign::DiplomacyMaxValue + 1;
    TestFalse(TEXT("A value above 100 is rejected"), Game.ValidateState().Ok());
    BrokenRelation.Value = 40;
    BrokenRelation.LastReason = static_cast<EPaxCampaignDiplomacyReason>(99);
    TestFalse(TEXT("An unknown reason is rejected"), Game.ValidateState().Ok());
    BrokenRelation.LastReason = EPaxCampaignDiplomacyReason::Gift;
    BrokenRelation.LastChangeTick = Game.GetState().Tick + 1;
    TestFalse(TEXT("A change tick in the future is rejected"), Game.ValidateState().Ok());
    BrokenRelation.LastChangeTick = 10;
    TestTrue(TEXT("The repaired relation validates"), Game.ValidateState().Ok());
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxCampaignDiplomacyCardUiTest, "Pax.Campaign.UI.DiplomacyCard",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FPaxCampaignDiplomacyCardUiTest::RunTest(const FString&)
{
    TStrongObjectPtr<UPaxUiTestSettings> Settings(NewObject<UPaxUiTestSettings>());
    Settings->SetToDefaults();
    Settings->IsolatedFile = FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("Automation"),
        FGuid::NewGuid().ToString() + TEXT("-DiplomacyCard.ini"));
    UPaxGameUserSettings* Previous = GEngine ? Cast<UPaxGameUserSettings>(GEngine->GameUserSettings) : nullptr;
    if (GEngine) { GEngine->GameUserSettings = Settings.Get(); }
    ON_SCOPE_EXIT
    {
        if (GEngine) { GEngine->GameUserSettings = Previous; }
        IFileManager::Get().Delete(*Settings->IsolatedFile, false, true);
    };
    if (!TestTrue(TEXT("Isolated settings are active"), UPaxGameUserSettings::GetPaxSettings() == Settings.Get())) { return false; }

    TStrongObjectPtr<UGameInstance> Instance(NewObject<UGameInstance>(GetTransientPackage()));
    TStrongObjectPtr<UPaxCampaignSubsystem> Session(NewObject<UPaxCampaignSubsystem>(Instance.Get()));
    TStrongObjectPtr<UPaxAppShellWidget> Shell(CreateWidget<UPaxAppShellWidget>(Instance.Get(), UPaxAppShellWidget::StaticClass()));
    if (!TestNotNull(TEXT("The campaign shell exists"), Shell.Get())) { return false; }
    Shell->BindCampaign(Session.Get());
    if (!TestTrue(TEXT("Diplomacy campaign starts"), Session->NewCampaign(DiplomacySetup()))) { return false; }
    Session->SetAutoPauseMaskForTesting(0);
    Session->SetUserPaused(true);
    GrantDiplomacyResearch(*const_cast<FPaxCampaign*>(Session->GetCampaign()));
    Shell->ShowScreen(EPaxAppScreen::Empire);
    Shell->Refresh();

    auto FindBlock = [&Shell](const TCHAR* Name) { return Cast<UTextBlock>(Shell->WidgetTree->FindWidget(Name)); };
    auto FindButton = [&Shell](const TCHAR* Name) { return Cast<UPaxShellActionButton>(Shell->WidgetTree->FindWidget(Name)); };
    const auto* Card = Shell->WidgetTree->FindWidget(TEXT("DiplomacyCard"));
    if (!TestNotNull(TEXT("The empire screen shows its own diplomacy card"), Card)) { return false; }
    TestTrue(TEXT("The diplomacy card is visible"), Card->GetVisibility() != ESlateVisibility::Collapsed);
    auto* Value = FindBlock(TEXT("DiplomacyValueText"));
    auto* Delta = FindBlock(TEXT("DiplomacyDeltaText"));
    auto* Rule = FindBlock(TEXT("DiplomacyRuleText"));
    auto* Bar = Cast<UProgressBar>(Shell->WidgetTree->FindWidget(TEXT("DiplomacyValueBar")));
    if (!TestNotNull(TEXT("The card shows the relation value"), Value) || !TestNotNull(TEXT("The card shows the last change"), Delta)
        || !TestNotNull(TEXT("The card states the fixed rules"), Rule) || !TestNotNull(TEXT("The card shows the value bar"), Bar)) { return false; }
    TestTrue(TEXT("The card names the rival and the starting relation"), Value->GetText().ToString().Contains(TEXT("20 / 100")) && Value->GetText().ToString().Contains(TEXT("Krieg")));
    TestTrue(TEXT("The value bar shows the starting relation"), FMath::IsNearlyEqual(Bar->GetPercent(), 0.2f, 0.001f));
    TestTrue(TEXT("The card explains that no change happened yet"), Delta->GetText().ToString().Contains(TEXT("Noch keine diplomatische Änderung")));
    TestTrue(TEXT("The rule line names all thresholds and penalties"), Rule->GetText().ToString().Contains(TEXT("Kontakt ab 20"))
        && Rule->GetText().ToString().Contains(TEXT("Föderation ab 75")) && Rule->GetText().ToString().Contains(TEXT("Ablehnung -4")));

    auto* Contact = FindButton(TEXT("DiplomacyOfferContact"));
    auto* Trade = FindButton(TEXT("DiplomacyOfferTrade"));
    auto* Alliance = FindButton(TEXT("DiplomacyOfferAlliance"));
    auto* Federation = FindButton(TEXT("DiplomacyOfferFederation"));
    auto* Gift = FindButton(TEXT("DiplomacyGift"));
    auto* War = FindButton(TEXT("DiplomacyWar"));
    if (!TestNotNull(TEXT("Contact button exists"), Contact) || !TestNotNull(TEXT("Trade button exists"), Trade)
        || !TestNotNull(TEXT("Alliance button exists"), Alliance) || !TestNotNull(TEXT("Federation button exists"), Federation)
        || !TestNotNull(TEXT("Gift button exists"), Gift) || !TestNotNull(TEXT("War button exists"), War)) { return false; }
    TestTrue(TEXT("The contact button targets the rival empire"), Contact->Action == FName(TEXT("DiplomacyAction")) && Contact->Id == 8009 && Contact->Aux == 1);
    TestTrue(TEXT("Contact can be offered at the start"), Contact->GetIsEnabled());
    TestFalse(TEXT("Trade is locked before contact"), Trade->GetIsEnabled());
    TestFalse(TEXT("Alliance is locked before trade"), Alliance->GetIsEnabled());
    TestFalse(TEXT("Federation is locked before the alliance"), Federation->GetIsEnabled());
    TestTrue(TEXT("The gift can be sent at the start"), Gift->GetIsEnabled());
    TestFalse(TEXT("War is locked while already at war"), War->GetIsEnabled());

    // Contact at 20 is accepted: card shows value, level, delta and reason.
    Contact->OnClicked.Broadcast();
    Shell->Refresh();
    const auto* Relation = Session->GetCampaign()->FindRelation(0, 1);
    if (!TestNotNull(TEXT("The relation exists after contact"), Relation)) { return false; }
    TestTrue(TEXT("Clicking the card button offers contact"), Relation->Level == EPaxCampaignRelation::Contact && Relation->Value == 28);
    Value = FindBlock(TEXT("DiplomacyValueText"));
    Delta = FindBlock(TEXT("DiplomacyDeltaText"));
    Bar = Cast<UProgressBar>(Shell->WidgetTree->FindWidget(TEXT("DiplomacyValueBar")));
    Trade = FindButton(TEXT("DiplomacyOfferTrade"));
    Alliance = FindButton(TEXT("DiplomacyOfferAlliance"));
    if (!TestNotNull(TEXT("The card is rebuilt after contact"), Value) || !TestNotNull(TEXT("The change line is rebuilt"), Delta)
        || !TestNotNull(TEXT("The bar is rebuilt"), Bar) || !TestNotNull(TEXT("The trade button is rebuilt"), Trade) || !TestNotNull(TEXT("The alliance button is rebuilt"), Alliance)) { return false; }
    TestTrue(TEXT("The card shows the accepted contact value and level"), Value->GetText().ToString().Contains(TEXT("28 / 100")) && Value->GetText().ToString().Contains(TEXT("Kontakt")));
    TestTrue(TEXT("The card shows the contact delta and reason"), Delta->GetText().ToString().Contains(TEXT("+8")) && Delta->GetText().ToString().Contains(TEXT("Kontakt angenommen")));
    TestTrue(TEXT("The bar follows the relation value"), FMath::IsNearlyEqual(Bar->GetPercent(), 0.28f, 0.001f));
    TestTrue(TEXT("A gain is colored as ready"), LabelColor(Delta).Equals(FPaxUiTheme::Ready(), 0.01f));
    TestTrue(TEXT("Trade is unlocked after contact"), Trade->GetIsEnabled());
    TestFalse(TEXT("Alliance is still locked before trade"), Alliance->GetIsEnabled());

    // Trade at 28 is below 35: declined, -4, card shows the penalty and the missing threshold.
    Trade->OnClicked.Broadcast();
    Shell->Refresh();
    Relation = Session->GetCampaign()->FindRelation(0, 1);
    TestTrue(TEXT("A trade offer below 35 is declined"), Relation && Relation->Level == EPaxCampaignRelation::Contact && Relation->Value == 24
        && Relation->LastDelta == -4 && Relation->LastReason == EPaxCampaignDiplomacyReason::TradeDeclined);
    Value = FindBlock(TEXT("DiplomacyValueText"));
    Delta = FindBlock(TEXT("DiplomacyDeltaText"));
    if (!TestNotNull(TEXT("The card is rebuilt after the decline"), Value) || !TestNotNull(TEXT("The change line is rebuilt after the decline"), Delta)) { return false; }
    TestTrue(TEXT("The card shows the declined value and level"), Value->GetText().ToString().Contains(TEXT("24 / 100")) && Value->GetText().ToString().Contains(TEXT("Kontakt")));
    TestTrue(TEXT("The card shows delta, reason and needed threshold"), Delta->GetText().ToString().Contains(TEXT("-4"))
        && Delta->GetText().ToString().Contains(TEXT("Handelsvertrag abgelehnt")) && Delta->GetText().ToString().Contains(TEXT("35")));
    TestTrue(TEXT("A setback is colored as a warning"), LabelColor(Delta).Equals(FPaxUiTheme::Coral(), 0.01f));

    // Gift raises 24 -> 36; trade at 36 is accepted and sets the trade level at 48.
    Gift = FindButton(TEXT("DiplomacyGift"));
    if (!TestNotNull(TEXT("The gift button survives the rebuild"), Gift)) { return false; }
    Gift->OnClicked.Broadcast();
    Shell->Refresh();
    Relation = Session->GetCampaign()->FindRelation(0, 1);
    TestTrue(TEXT("Clicking gift raises the relation by 12"), Relation && Relation->Value == 36 && Relation->LastDelta == 12 && Relation->LastReason == EPaxCampaignDiplomacyReason::Gift);
    Delta = FindBlock(TEXT("DiplomacyDeltaText"));
    TestTrue(TEXT("The card shows the gift reason"), Delta && Delta->GetText().ToString().Contains(TEXT("+12")) && Delta->GetText().ToString().Contains(TEXT("Geschenk überbracht")));
    Trade = FindButton(TEXT("DiplomacyOfferTrade"));
    if (!TestNotNull(TEXT("The trade button survives the gift rebuild"), Trade)) { return false; }
    Trade->OnClicked.Broadcast();
    // Live path: the click only marks the page dirty. The next tick must rebuild the card
    // because the relation is part of the workspace key; a gate-only refresh is not enough.
    const FGeometry Layout = FGeometry::MakeRoot(FVector2D(1920, 1080), FSlateLayoutTransform());
    for (int32 Frame = 0; Frame < 12; ++Frame) { Shell->NativeTick(Layout, 0.06f); }
    Relation = Session->GetCampaign()->FindRelation(0, 1);
    TestTrue(TEXT("Trade is accepted from 36"), Relation && Relation->Level == EPaxCampaignRelation::Trade && Relation->Value == 48 && Relation->LastReason == EPaxCampaignDiplomacyReason::TradeAccepted);
    Value = FindBlock(TEXT("DiplomacyValueText"));
    Delta = FindBlock(TEXT("DiplomacyDeltaText"));
    Alliance = FindButton(TEXT("DiplomacyOfferAlliance"));
    if (!TestNotNull(TEXT("The card is rebuilt after trade"), Value) || !TestNotNull(TEXT("The change line is rebuilt after trade"), Delta) || !TestNotNull(TEXT("The alliance button is rebuilt"), Alliance)) { return false; }
    TestTrue(TEXT("The card shows the trade value and level"), Value->GetText().ToString().Contains(TEXT("48 / 100")) && Value->GetText().ToString().Contains(TEXT("Handelsvertrag")));
    TestTrue(TEXT("The card shows the trade acceptance"), Delta->GetText().ToString().Contains(TEXT("+12")) && Delta->GetText().ToString().Contains(TEXT("Handelsvertrag angenommen")));
    TestTrue(TEXT("Alliance is unlocked after trade"), Alliance->GetIsEnabled());

    // The chronicle states value, level, delta and reason of the relation change.
    const auto Entries = PaxChronicle::Build(*Session->GetCampaign(), Session->GetPlayerEmpireId(), PaxChronicle::EPaxChronicleFilter::All, 8);
    const auto* Entry = Entries.FindByPredicate([](const PaxChronicle::FPaxChronicleEntry& Value) { return Value.Kind == EPaxCampaignEventKind::DiplomacyChanged; });
    if (!TestNotNull(TEXT("The diplomacy change is in the chronicle"), Entry)) { return false; }
    TestTrue(TEXT("The chronicle detail names rival, value, level, delta and reason"), Entry->Detail.Contains(TEXT("48 / 100")) && Entry->Detail.Contains(TEXT("Handelsvertrag"))
        && Entry->Detail.Contains(TEXT("+12")) && Entry->Detail.Contains(TEXT("Handelsvertrag angenommen")));

    // Layout guard: the overview scrolls as one page and the bounded desktop column row
    // keeps the whole card visible above the chronicle, even with chronicle entries.
    const TSharedRef<SWidget> SlateRoot = Shell->TakeWidget();
    SlateRoot->SlatePrepass(1.f);
    auto* PageScroll = Cast<UScrollBox>(Shell->WidgetTree->FindWidget(TEXT("EmpireScroll")));
    auto* RebuiltCard = Shell->WidgetTree->FindWidget(TEXT("DiplomacyCard"));
    if (!TestNotNull(TEXT("The empire overview scrolls as a page"), PageScroll)
        || !TestNotNull(TEXT("The rebuilt diplomacy card exists"), RebuiltCard) || !RebuiltCard->GetCachedWidget().IsValid()) { return false; }
    const float CardHeight = RebuiltCard->GetCachedWidget()->GetDesiredSize().Y;
    // The desktop row is 420 px high minus 24 px column frame padding; the card slot adds 10 px below.
    TestTrue(FString::Printf(TEXT("The diplomacy card fits the bounded desktop row without clipping (height %.1f of 386.0)"), CardHeight),
        CardHeight > 200.f && CardHeight + 10.f <= 420.f - 24.f);

    // Rang-2 fixes: the gift row names influence, not credits, in the card, the catalog and English.
    Gift = FindButton(TEXT("DiplomacyGift"));
    auto* GiftLabel = Gift ? Cast<UTextBlock>(Gift->GetContent()) : nullptr;
    if (!TestNotNull(TEXT("The gift button survives the layout check"), Gift) || !TestNotNull(TEXT("The gift button carries a text label"), GiftLabel)) { return false; }
    TestTrue(TEXT("The gift label names influence instead of credits"), GiftLabel->GetText().ToString().Contains(TEXT("Einfluss")) && !GiftLabel->GetText().ToString().Contains(TEXT("Credits")));
    TestEqual(TEXT("The English gift label names influence"), FPaxLocalization::Translate(FString(TEXT("Geschenk senden (+%d · %d Einfluss)")), 1), FString(TEXT("Send gift (+%d · %d influence)")));
    const auto* GiftAbility = FPaxCampaignAbilityCatalog::Find(static_cast<int32>(EPaxCampaignAbility::SendGift));
    const FString GiftDescription = GiftAbility ? FString(UTF8_TO_TCHAR(GiftAbility->Description.c_str())) : FString();
    TestTrue(TEXT("The gift catalog text names 25 influence"), GiftDescription.Contains(TEXT("25 Einfluss")) && !GiftDescription.Contains(TEXT("Credits")));

    // Live card gates: cooldown end, missing influence and regained influence change the fixed-target
    // rival row without a rebuild, because the workspace key stays equal.
    Session->SetUserPaused(false);
    const FGeometry LiveLayout = FGeometry::MakeRoot(FVector2D(1920, 1080), FSlateLayoutTransform());
    auto LiveTick = [&Shell, &Session, &LiveLayout]()
    {
        Session->OnClockChanged.Broadcast();
        for (int32 Frame = 0; Frame < 12; ++Frame) { Shell->NativeTick(LiveLayout, 0.06f); }
    };
    auto& LiveState = const_cast<FPaxCampaignState&>(Session->GetCampaign()->GetState());
    auto& LiveEmpire = const_cast<FPaxCampaignEmpire&>(*Session->GetCampaign()->FindEmpire(0));
    auto* GiftHint = FindBlock(TEXT("DiplomacyHint8021"));
    if (!TestNotNull(TEXT("The gift row carries its live hint"), GiftHint)) { return false; }
    LiveEmpire.AbilityReadyTick = LiveState.Tick;
    LiveTick();
    Gift = FindButton(TEXT("DiplomacyGift"));
    GiftHint = FindBlock(TEXT("DiplomacyHint8021"));
    if (!TestNotNull(TEXT("The gift button stays on the card"), Gift) || !TestNotNull(TEXT("The gift hint stays on the card"), GiftHint)) { return false; }
    TestTrue(TEXT("The gift button unlocks live when the cooldown ends"), Gift->GetIsEnabled());
    TestTrue(TEXT("The gift hint collapses while the gift is free"), GiftHint->GetVisibility() == ESlateVisibility::Collapsed);
    TestTrue(TEXT("The live card keeps the fixed rival target"), Gift->Aux == 1);
    const int32 SavedInfluence = LiveEmpire.Stock.Influence;
    LiveEmpire.Stock.Influence = 10;
    LiveTick();
    Gift = FindButton(TEXT("DiplomacyGift"));
    GiftHint = FindBlock(TEXT("DiplomacyHint8021"));
    TestTrue(TEXT("The gift locks live when influence is missing"), Gift && !Gift->GetIsEnabled());
    TestTrue(TEXT("The locked gift shows its reason"), GiftHint && GiftHint->GetVisibility() == ESlateVisibility::Visible && GiftHint->GetText().ToString().Contains(TEXT("Mittel")));
    LiveEmpire.Stock.Influence = SavedInfluence;
    LiveTick();
    Gift = FindButton(TEXT("DiplomacyGift"));
    GiftHint = FindBlock(TEXT("DiplomacyHint8021"));
    TestTrue(TEXT("The gift unlocks live when influence returns"), Gift && Gift->GetIsEnabled());
    TestTrue(TEXT("The gift hint collapses again"), GiftHint && GiftHint->GetVisibility() == ESlateVisibility::Collapsed);

    // Countdown: the open-offer line follows the remaining offer time without a rebuild.
    auto& LiveRelation = const_cast<FPaxCampaignRelation&>(*Session->GetCampaign()->FindRelation(0, 1));
    LiveRelation.PendingFromEmpireId = 1;
    LiveRelation.PendingLevel = static_cast<int32>(EPaxCampaignRelation::Trade);
    LiveRelation.OfferExpiresTick = LiveState.Tick + 600;
    Shell->Refresh();
    auto* Pending = FindBlock(TEXT("DiplomacyPendingText"));
    if (!TestNotNull(TEXT("An open offer shows its countdown line"), Pending)) { return false; }
    const FString OfferSender = UTF8_TO_TCHAR(Session->GetCampaign()->FindEmpire(1)->Race.Name.c_str());
    TestTrue(TEXT("The open offer names the sender, level and 60 seconds"), !OfferSender.IsEmpty() && Pending->GetText().ToString().Contains(OfferSender)
        && Pending->GetText().ToString().Contains(TEXT("Handelsvertrag")) && Pending->GetText().ToString().Contains(TEXT("60 s")));
    LiveRelation.OfferExpiresTick = LiveState.Tick + 450;
    LiveTick();
    Pending = FindBlock(TEXT("DiplomacyPendingText"));
    TestTrue(TEXT("The countdown follows the remaining offer time live"), Pending && Pending->GetText().ToString().Contains(TEXT("45 s"))
        && !Pending->GetText().ToString().Contains(TEXT("60 s")));
    return true;
}

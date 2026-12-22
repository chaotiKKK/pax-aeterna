#include "Misc/AutomationTest.h"
#include "FPaxCampaign.h"
#include "PaxAppShellWidget.h"
#include "PaxCampaignGoal.h"
#include "PaxCaptureGuard.h"
#include "PaxHelpContent.h"
#include "PaxHullPanel.h"
#include "PaxShipIdentity.h"
#include "PaxUiTheme.h"

namespace
{
FPaxCampaignSetup PolishSetup()
{
    FPaxCampaignSetup Setup;
    Setup.bExpandedCatalog = true; Setup.PhysicalWorldVersion = 1; Setup.CombatFeedbackVersion = 1;
    Setup.ResearchPacingVersion = 1; Setup.SalvageVersion = 1; Setup.FreeTravelVersion = 1;
    Setup.RangeTacticsVersion = 1; Setup.EscortVersion = 1; Setup.CombatBalanceVersion = 1;
    Setup.GalaxyFogOfWarVersion = 0;
    Setup.PlayerRace = *FPaxCampaignCatalog::RacePreset(2);
    return Setup;
}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxShipIdentityPolishTest, "Pax.Campaign.Crew.ShipIdentity",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FPaxShipIdentityPolishTest::RunTest(const FString&)
{
    const FString Call = FPaxShipIdentity::Callsign(7, 0, 2);
    TestFalse(TEXT("Callsign is not empty"), Call.IsEmpty());
    TestEqual(TEXT("Callsign is deterministic"), FPaxShipIdentity::Callsign(7, 0, 2), Call);
    TSet<FString> Names;
    for (int32 Id = 1; Id <= 12; ++Id) { Names.Add(FPaxShipIdentity::Callsign(Id, 0, 2)); }
    TestTrue(TEXT("Ships receive varied callsigns"), Names.Num() >= 4);
    TestEqual(TEXT("No battle means recruit"), static_cast<int32>(FPaxShipIdentity::VeterancyRank(0, 0, 0, 0)), static_cast<int32>(EPaxShipVeterancy::Recruit));
    TestEqual(TEXT("One battle earns seasoned"), static_cast<int32>(FPaxShipIdentity::VeterancyRank(1, 0, 0, 1)), static_cast<int32>(EPaxShipVeterancy::Seasoned));
    TestEqual(TEXT("Three battles with two wins earn veteran"), static_cast<int32>(FPaxShipIdentity::VeterancyRank(3, 2, 2, 2)), static_cast<int32>(EPaxShipVeterancy::Veteran));
    TestEqual(TEXT("Six battles with kills earn ace"), static_cast<int32>(FPaxShipIdentity::VeterancyRank(6, 4, 3, 5)), static_cast<int32>(EPaxShipVeterancy::Ace));
    FPaxCampaign Game;
    if (!TestTrue(TEXT("Campaign starts for identity checks"), Game.NewGame(PolishSetup()).Ok())) { return false; }
    int32 OwnShip = 0;
    for (const auto& Ship : Game.GetState().Ships)
    {
        if (Ship.OwnerEmpireId == 0 && Ship.Hull > 0) { OwnShip = Ship.Id; break; }
    }
    if (!TestTrue(TEXT("Player owns a ship"), OwnShip > 0)) { return false; }
    const auto Record = FPaxShipIdentity::VeteranRecord(Game, OwnShip);
    TestEqual(TEXT("Fresh ship has no recorded battle"), Record.Battles, 0);
    TestEqual(TEXT("Fresh ship starts as recruit"), static_cast<int32>(Record.Rank), static_cast<int32>(EPaxShipVeterancy::Recruit));
    const auto* Ship = Game.FindShip(OwnShip);
    const auto* Design = Ship ? Game.FindDesign(Ship->DesignId, Ship->DesignRevision) : nullptr;
    const FString ExpectedCall = FPaxShipIdentity::Callsign(OwnShip, 0, Design ? Design->HullId : 2);
    const FString Line = FPaxShipIdentity::IdentityLine(Game, OwnShip);
    TestTrue(TEXT("Identity line names the callsign"), Line.Contains(ExpectedCall));
    TestTrue(TEXT("Identity line names the recruit status"), Line.Contains(TEXT("Rekrut")));
    const FString Label = FPaxShipIdentity::Label(Game, OwnShip, TEXT("Korvette I"));
    TestTrue(TEXT("Label pairs class and callsign"), Label.Contains(TEXT("Korvette I „")));
    TestEqual(TEXT("Central resolver matches the identity line"), FPaxShipIdentity::CallsignFor(Game, OwnShip), ExpectedCall);
    // A design whose id differs from its hull id: the old split (DesignId in the
    // identity and report, HullId in the feedback list) produced two callsigns.
    bool bDesignMismatch = false;
    for (const auto& Candidate : Game.GetState().Designs)
    {
        if (Candidate.Id == Candidate.HullId) { continue; }
        const FString HullCall = FPaxShipIdentity::Callsign(OwnShip, Ship->OwnerEmpireId, Candidate.HullId);
        const FString DesignCall = FPaxShipIdentity::Callsign(OwnShip, Ship->OwnerEmpireId, Candidate.Id);
        if (HullCall == DesignCall) { continue; }
        auto* MutableShip = const_cast<FPaxCampaignShip*>(Game.FindShip(OwnShip));
        if (!MutableShip) { continue; }
        MutableShip->DesignId = Candidate.Id;
        MutableShip->DesignRevision = Candidate.Revision;
        TestEqual(TEXT("Resolver follows the design hull, not the design id"),
            FPaxShipIdentity::CallsignFor(Game, OwnShip), HullCall);
        TestNotEqual(TEXT("Old design-id lookup would give a different callsign"), DesignCall, HullCall);
        const FString MismatchLine = FPaxShipIdentity::IdentityLine(Game, OwnShip);
        const FString MismatchLabel = FPaxShipIdentity::Label(Game, OwnShip, TEXT("Korvette I"));
        TestTrue(TEXT("Identity line names the hull callsign for DesignId != HullId"),
            MismatchLine.Contains(FString::Printf(TEXT("„%s“"), *HullCall)));
        TestFalse(TEXT("Identity line never names the design-id callsign"),
            MismatchLine.Contains(FString::Printf(TEXT("„%s“"), *DesignCall)));
        TestTrue(TEXT("Label names the hull callsign for DesignId != HullId"),
            MismatchLabel.Contains(FString::Printf(TEXT("„%s“"), *HullCall)));
        TestFalse(TEXT("Label never names the design-id callsign"),
            MismatchLabel.Contains(FString::Printf(TEXT("„%s“"), *DesignCall)));
        bDesignMismatch = true;
        break;
    }
    TestTrue(TEXT("A design with Id != HullId exercises the shared resolver"), bDesignMismatch);
    TestEqual(TEXT("Rank names are translated"), FPaxLocalization::Translate(FString(TEXT("Erprobt")), 1), FString(TEXT("Seasoned")));
    TestEqual(TEXT("Veteran stat template is translated"),
        FPaxLocalization::Translate(FString(TEXT("%d Einsätze · %d Siege · %d Abschüsse · %llu Schaden")), 1),
        FString(TEXT("%d sorties · %d victories · %d kills · %llu damage")));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxCampaignGoalPolishTest, "Pax.Campaign.Crew.CampaignGoal",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FPaxCampaignGoalPolishTest::RunTest(const FString&)
{
    FPaxCampaign Game;
    if (!TestTrue(TEXT("Campaign starts for goal checks"), Game.NewGame(PolishSetup()).Ok())) { return false; }
    const auto Free = FPaxCampaignGoalTracker::Evaluate(Game, 0, EPaxCampaignGoal::Free);
    TestEqual(TEXT("Free play has no target"), Free.Target, 0);
    TestFalse(TEXT("Free play is never marked reached"), Free.bReached);
    TestTrue(TEXT("Headline names the campaign goal"), FPaxCampaignGoalTracker::Headline(Free).Contains(TEXT("Partieziel")));
    TestTrue(TEXT("Free play is named as an endless game"),
        FPaxCampaignGoalTracker::GoalName(EPaxCampaignGoal::Free).Contains(TEXT("Frei"))
        && FPaxCampaignGoalTracker::GoalName(EPaxCampaignGoal::Free).Contains(TEXT("Endlosspiel")));
    TestTrue(TEXT("Free play description names the missing victory condition"),
        FPaxCampaignGoalTracker::Description(EPaxCampaignGoal::Free).Contains(TEXT("Endlosspiel"))
        && FPaxCampaignGoalTracker::Description(EPaxCampaignGoal::Free).Contains(TEXT("Siegbedingung")));
    TestEqual(TEXT("Endless label is translated"), FPaxLocalization::Translate(FString(TEXT("Frei (Endlosspiel)")), 1), FString(TEXT("Free (Endless)")));
    TestEqual(TEXT("Endless description is translated"),
        FPaxLocalization::Translate(FString(TEXT("Endlosspiel ohne Siegbedingung.")), 1), FString(TEXT("Endless game without a victory condition.")));
    TestEqual(TEXT("Endless rule hint is translated"),
        FPaxLocalization::Translate(FString(TEXT("Endlosspiel: keine Warnstufen, kein Sieg durch ein Ziel. Die Partie endet nur durch Ausschaltung.")), 1),
        FString(TEXT("Endless game: no warning levels and no victory through a goal. The campaign ends only by elimination.")));
    TestEqual(TEXT("Rival strip format is translated"),
        FPaxLocalization::Translate(FString(TEXT("Rivale (%s): %s")), 1), FString(TEXT("Rival (%s): %s")));
    TestEqual(TEXT("Rival briefing line is translated"),
        FPaxLocalization::Translate(FString(TEXT("Gegnerisches Partieziel: Fast erreicht")), 1), FString(TEXT("Opposing campaign goal: nearly reached")));
    TestEqual(TEXT("Rival briefing critical line is translated"),
        FPaxLocalization::Translate(FString(TEXT("Gegnerisches Partieziel: Kurz vor dem Ziel")), 1), FString(TEXT("Opposing campaign goal: close to the goal")));
    TestEqual(TEXT("Rival briefing detail format is translated"),
        FPaxLocalization::Translate(FString(TEXT("%s · %s: %s (%d %%). Bei 100 %% gewinnt das gegnerische Reich.")), 1),
        FString(TEXT("%s · %s: %s (%d %%). At 100 %% the opposing empire wins.")));
    const auto Supremacy = FPaxCampaignGoalTracker::Evaluate(Game, 0, EPaxCampaignGoal::Supremacy);
    TestTrue(TEXT("Supremacy needs a majority of inhabited systems"), Supremacy.Target >= 2);
    TestTrue(TEXT("Player home system counts towards supremacy"), Supremacy.Current >= 1);
    TestTrue(TEXT("Supremacy is not reached at the start"), !Supremacy.bReached);
    TestTrue(TEXT("Supremacy fraction stays in range"), Supremacy.Fraction() > 0.f && Supremacy.Fraction() < 1.f);
    const auto Research = FPaxCampaignGoalTracker::Evaluate(Game, 0, EPaxCampaignGoal::Research);
    TestEqual(TEXT("Research goal asks for twelve technologies"), Research.Target, FPaxCampaignGoalTracker::ResearchTargetTechs);
    TestFalse(TEXT("Fresh campaign has not reached the research goal"), Research.bReached);
    TestTrue(TEXT("Research headline names the goal"), FPaxCampaignGoalTracker::Headline(Research).Contains(TEXT("Forschung:")));
    const auto Economy = FPaxCampaignGoalTracker::Evaluate(Game, 0, EPaxCampaignGoal::Economy);
    const auto* Empire = Game.FindEmpire(0);
    TestTrue(TEXT("Economy progress comes from the live stock"),
        Empire && Economy.Current == Empire->Stock.Energy + Empire->Stock.Alloys + Empire->Stock.Influence);
    TestEqual(TEXT("Economy goal asks for 4000 resources"), Economy.Target, FPaxCampaignGoalTracker::EconomyTargetResources);
    TestFalse(TEXT("Goal descriptions exist"), FPaxCampaignGoalTracker::Description(EPaxCampaignGoal::Economy).IsEmpty());
    for (const EPaxCampaignGoal Goal : {EPaxCampaignGoal::Free, EPaxCampaignGoal::Supremacy, EPaxCampaignGoal::Research, EPaxCampaignGoal::Economy})
    {
        const FString Long = FPaxCampaignGoalTracker::Description(Goal);
        const FString Short = FPaxCampaignGoalTracker::ShortDescription(Goal);
        TestFalse(TEXT("Every goal has a description"), Long.IsEmpty());
        TestFalse(TEXT("Every goal has a short description"), Short.IsEmpty());
        TestNotEqual(TEXT("Short description is not just the description"), Short, Long);
    }
    TestTrue(TEXT("Short supremacy summary matches the goal table"),
        FPaxCampaignGoalTracker::ShortDescription(EPaxCampaignGoal::Supremacy).Contains(TEXT("Mehrheit")));
    TestTrue(TEXT("Short research summary matches the goal table"),
        FPaxCampaignGoalTracker::ShortDescription(EPaxCampaignGoal::Research).Contains(TEXT("48 Technologien")));
    TestTrue(TEXT("Goal headlines show warnings from 75 percent on"),
        FPaxCampaignGoalTracker::Headline(FPaxCampaignGoalProgress{EPaxCampaignGoal::Research, 36, 48, false}).Contains(TEXT("Fast erreicht"))
        && FPaxCampaignGoalTracker::Headline(FPaxCampaignGoalProgress{EPaxCampaignGoal::Research, 44, 48, false}).Contains(TEXT("Kurz vor dem Ziel")));
    TestEqual(TEXT("Goal prefix is translated"), FPaxLocalization::Translate(FString(TEXT("Partieziel · ")), 1), FString(TEXT("Campaign goal · ")));
    TestEqual(TEXT("Goal reached suffix is translated"), FPaxLocalization::Translate(FString(TEXT(" · erreicht")), 1), FString(TEXT(" · reached")));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxHelpContentPolishTest, "Pax.Campaign.UI.HelpContent",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FPaxHelpContentPolishTest::RunTest(const FString&)
{
    TestFalse(TEXT("Help has a title"), FPaxHelpContent::Title().IsEmpty());
    TestEqual(TEXT("Help title is translated"), FPaxLocalization::Translate(FString(TEXT("Hilfe und Steuerung")), 1), FString(TEXT("Help and controls")));
    for (const EPaxAppScreen Screen : {EPaxAppScreen::Title, EPaxAppScreen::Galaxy, EPaxAppScreen::Battle, EPaxAppScreen::Research, EPaxAppScreen::Fleet, EPaxAppScreen::Empire})
    {
        const TArray<FString> Lines = FPaxHelpContent::Lines(Screen);
        TestTrue(TEXT("Help lists between three and eight lines"), Lines.Num() >= 3 && Lines.Num() <= 8);
        for (const FString& Line : Lines) { TestFalse(TEXT("Help line is not empty"), Line.IsEmpty()); }
        TestTrue(TEXT("Every view names F1 as the help key"), Lines[0].Contains(TEXT("F1")));
    }
    const TArray<FString> Galaxy = FPaxHelpContent::Lines(EPaxAppScreen::Galaxy);
    TestTrue(TEXT("Galaxy help names the pause key"), Galaxy.ContainsByPredicate([](const FString& Line) { return Line.Contains(TEXT("Leertaste")); }));
    TestTrue(TEXT("Galaxy help names the selection key"), Galaxy.ContainsByPredicate([](const FString& Line) { return Line.Contains(TEXT("Linksklick")); }));
    const TArray<FString> Battle = FPaxHelpContent::Lines(EPaxAppScreen::Battle);
    TestTrue(TEXT("Battle help names the command hotkeys"), Battle.ContainsByPredicate([](const FString& Line) { return Line.Contains(TEXT("M · Bewegen")); }));
    const TArray<FString> Title = FPaxHelpContent::Lines(EPaxAppScreen::Title);
    TestFalse(TEXT("Title help avoids simulation controls"), Title.ContainsByPredicate([](const FString& Line) { return Line.Contains(TEXT("Leertaste")); }));
    TestEqual(TEXT("Help lines are translated"), FPaxLocalization::Translate(FString(TEXT("F1 · Hilfe öffnen und schließen")), 1), FString(TEXT("F1 · Open and close help")));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxCaptureGuardPolishTest, "Pax.Campaign.UI.CaptureGuard",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FPaxCaptureGuardPolishTest::RunTest(const FString&)
{
    FPaxCaptureGuardInput GoodFx;
    GoodFx.bCombat = true; GoodFx.bBattle = true; GoodFx.bFxSeries = true;
    GoodFx.FxFrames = 8; GoodFx.FxOnScreenFrames = 8;
    GoodFx.ReadoutItems = 2; GoodFx.ImagesChecked = 9;
    GoodFx.MinNonBlackPercent = 2.208; GoodFx.MinMeanLuma = 3.19;
    TestTrue(TEXT("A visible FX series with readouts passes"), PaxEvaluateCaptureGuard(GoodFx).bValid);
    FPaxCaptureGuardInput GoodBattle;
    GoodBattle.bCombat = true; GoodBattle.bBattle = true; GoodBattle.FxActiveNow = 1; GoodBattle.FxOnScreenNow = 1;
    GoodBattle.ReadoutItems = 1; GoodBattle.bReadoutRequired = true; GoodBattle.ImagesChecked = 1;
    GoodBattle.MinNonBlackPercent = 57.391; GoodBattle.MinMeanLuma = 23.36;
    TestTrue(TEXT("A visible single battle frame passes"), PaxEvaluateCaptureGuard(GoodBattle).bValid);
    // The historic flaky kill run: frames off screen, readout rects empty, image black.
    FPaxCaptureGuardInput Black = GoodFx;
    Black.FxOnScreenFrames = 0; Black.FxActiveNow = 5; Black.FxOnScreenNow = 0;
    Black.ReadoutItems = 2; Black.ReadoutEmptyRects = 2; Black.ReadoutOutsideSafe = 2;
    Black.ImagesChecked = 9; Black.ImagesBlack = 9; Black.MinNonBlackPercent = 0.; Black.MinMeanLuma = 0.;
    const auto BlackResult = PaxEvaluateCaptureGuard(Black);
    TestFalse(TEXT("A black off-screen run is rejected"), BlackResult.bValid);
    TestTrue(TEXT("Rejection names the off-screen FX"), BlackResult.Failure.Contains(TEXT("FX")));
    // The same run fails four checks; one message must list all of them at once.
    TestTrue(TEXT("Rejection also names the FX frame count"), BlackResult.Failure.Contains(TEXT("FX systems were not on screen in every recorded frame (0/8 on screen)")));
    TestTrue(TEXT("Rejection also names the empty readout rects"), BlackResult.Failure.Contains(TEXT("Readout rects are empty (2/2)")));
    TestTrue(TEXT("Rejection also names the unsafe readout rects"), BlackResult.Failure.Contains(TEXT("Readout rects leave the safe area (2/2)")));
    TestTrue(TEXT("Rejection also names the black image"), BlackResult.Failure.Contains(TEXT("Captured image is black (9/9")));
    TestTrue(TEXT("Rejection joins the reasons with a separator"), BlackResult.Failure.Contains(TEXT("); ")));
    TestTrue(TEXT("A black image counts as black"), PaxCaptureImageIsBlack(0., 0.));
    TestFalse(TEXT("Kill frames are not black"), PaxCaptureImageIsBlack(7.722, 10.3));
    FPaxCaptureGuardInput FxOff = GoodFx; FxOff.FxOnScreenFrames = 7;
    const auto FxOffResult = PaxEvaluateCaptureGuard(FxOff);
    TestFalse(TEXT("A single off-screen FX frame is rejected"), FxOffResult.bValid);
    TestTrue(TEXT("Rejection names the FX frame count"), FxOffResult.Failure.Contains(TEXT("FX systems were not on screen")));
    FPaxCaptureGuardInput FxOffNow = GoodBattle; FxOffNow.FxOnScreenNow = 0;
    TestFalse(TEXT("Active FX outside the viewport is rejected"), PaxEvaluateCaptureGuard(FxOffNow).bValid);
    FPaxCaptureGuardInput FxRequired = GoodBattle; FxRequired.FxOnScreenNow = 0; FxRequired.FxActiveNow = 0; FxRequired.bFxRequiredNow = true;
    TestFalse(TEXT("A required FX system off screen is rejected"), PaxEvaluateCaptureGuard(FxRequired).bValid);
    FPaxCaptureGuardInput ReadoutEmpty = GoodBattle; ReadoutEmpty.ReadoutEmptyRects = 1;
    const auto ReadoutEmptyResult = PaxEvaluateCaptureGuard(ReadoutEmpty);
    TestFalse(TEXT("An empty readout rect is rejected"), ReadoutEmptyResult.bValid);
    TestTrue(TEXT("Rejection names the readout rects"), ReadoutEmptyResult.Failure.Contains(TEXT("Readout rects are empty")));
    FPaxCaptureGuardInput NoReadout = GoodBattle; NoReadout.ReadoutItems = 0;
    TestFalse(TEXT("A required readout without items is rejected"), PaxEvaluateCaptureGuard(NoReadout).bValid);
    FPaxCaptureGuardInput ReadoutOutside = GoodBattle; ReadoutOutside.ReadoutOutsideSafe = 1;
    TestFalse(TEXT("A readout rect outside the safe area is rejected"), PaxEvaluateCaptureGuard(ReadoutOutside).bValid);
    FPaxCaptureGuardInput BlackImage = GoodFx; BlackImage.ImagesBlack = 1; BlackImage.MinNonBlackPercent = 0.;
    const auto BlackImageResult = PaxEvaluateCaptureGuard(BlackImage);
    TestFalse(TEXT("A black image rejects an otherwise visible run"), BlackImageResult.bValid);
    TestTrue(TEXT("Rejection names the black image"), BlackImageResult.Failure.Contains(TEXT("black")));
    FPaxCaptureGuardInput NoImages = GoodFx; NoImages.ImagesChecked = 0;
    TestFalse(TEXT("A run without checked images is rejected"), PaxEvaluateCaptureGuard(NoImages).bValid);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxFrameTrimPolishTest, "Pax.Campaign.UI.FrameTrim",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FPaxFrameTrimPolishTest::RunTest(const FString&)
{
    // The frame trim must always stay inside the panel's own content padding, so a
    // later padding or theme edit cannot silently move the frame line onto content.
    const FVector2f Menu = PaxPanelFrameTrim(FMargin(12, 10));
    TestTrue(TEXT("Menu card frame trims inside the content padding"),
        Menu.X > 0.f && Menu.Y > 0.f && Menu.X <= 10.f && Menu.Y <= 8.f);
    const FVector2f Modal = PaxPanelFrameTrim(FMargin(18));
    TestTrue(TEXT("Help modal frame trims inside the content padding"),
        Modal.X > 0.f && Modal.Y > 0.f && Modal.X <= 16.f && Modal.Y <= 16.f);
    TestTrue(TEXT("Larger padding yields a larger frame trim"), Modal.X > Menu.X && Modal.Y > Menu.Y);
    const FVector2f Thin = PaxPanelFrameTrim(FMargin(4, 1));
    TestTrue(TEXT("Thin HUD padding falls back to the procedural plate"), Thin.X == 0.f && Thin.Y == 0.f);
    const FVector2f Zero = PaxPanelFrameTrim(FMargin(0));
    TestTrue(TEXT("Unpadded panels never draw a frame trim"), Zero.X == 0.f && Zero.Y == 0.f);
    return true;
}

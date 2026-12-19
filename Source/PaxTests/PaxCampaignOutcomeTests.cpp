#include "Misc/AutomationTest.h"
#include "UObject/Package.h"

#include "Blueprint/WidgetTree.h"
#include "Components/Button.h"
#include "Components/TextBlock.h"
#include "Engine/GameInstance.h"
#include "PaxAppShellWidget.h"
#include "PaxCampaignSubsystem.h"
#include "PaxShellActionButton.h"
#include "UObject/StrongObjectPtr.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxCampaignOutcomeControlsTest, "Pax.Campaign.UI.CampaignOutcome",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPaxCampaignOutcomeControlsTest::RunTest(const FString&)
{
    TStrongObjectPtr<UGameInstance> Instance(NewObject<UGameInstance>(GetTransientPackage()));
    TStrongObjectPtr<UPaxCampaignSubsystem> Session(NewObject<UPaxCampaignSubsystem>(Instance.Get()));
    TStrongObjectPtr<UPaxAppShellWidget> Shell(CreateWidget<UPaxAppShellWidget>(Instance.Get(), UPaxAppShellWidget::StaticClass()));
    if (!TestNotNull(TEXT("The player has a campaign shell"), Shell.Get())) { return false; }
    Shell->BindCampaign(Session.Get());

    FPaxCampaignSetup Setup;
    Setup.bExpandedCatalog = true;
    if (!TestTrue(TEXT("The current strategy campaign starts"), Session->NewCampaign(Setup))) { return false; }
    Session->SetAutoPauseMaskForTesting(0);
    Shell->ShowScreen(EPaxAppScreen::Galaxy);
    UWidget* Backdrop = Shell->GetWidgetFromName(TEXT("CampaignOutcome"));
    auto* Title = Cast<UTextBlock>(Shell->GetWidgetFromName(TEXT("CampaignOutcomeTitle")));
    auto* Review = Cast<UButton>(Shell->GetWidgetFromName(TEXT("CampaignOutcomeReview")));
    auto* Leave = Cast<UButton>(Shell->GetWidgetFromName(TEXT("CampaignOutcomeLeave")));
    auto* Highlights = Cast<UTextBlock>(Shell->GetWidgetFromName(TEXT("CampaignOutcomeHighlights")));
    UPaxShellActionButton* ResultButton = nullptr;
    Shell->WidgetTree->ForEachWidget([&ResultButton](UWidget* Widget)
    {
        auto* Action = Cast<UPaxShellActionButton>(Widget);
        if (Action && Action->Action == TEXT("Pause")) { ResultButton = Action; }
    });
    if (!TestNotNull(TEXT("Outcome backdrop"), Backdrop) || !TestNotNull(TEXT("Outcome title"), Title)
        || !TestNotNull(TEXT("Map review button"), Review)         || !TestNotNull(TEXT("Main menu button"), Leave)
        || !TestNotNull(TEXT("Outcome campaign highlights"), Highlights)
        || !TestNotNull(TEXT("Header outcome button"), ResultButton)) { return false; }
    TestFalse(TEXT("No outcome overlays the opening of a campaign"), Backdrop->IsVisible());

    // Stage the final assets lost by empire 1, then let the normal session
    // clock observe the change. The full integration replay fights this out.
    auto& State = const_cast<FPaxCampaignState&>(Session->GetCampaign()->GetState());
    for (auto& Planet : State.Planets)
    {
        if (Planet.OwnerEmpireId == 1)
        {
            Planet.OwnerEmpireId = -1;
            Planet.Population = 0;
            Planet.Buildings.clear();
        }
    }
    for (auto& Ship : State.Ships)
    {
        if (Ship.OwnerEmpireId == 1) { Ship.Hull = 0; }
    }
    Session->AdvanceForTesting(4.0);
    TestEqual(TEXT("The authority finishes on the first terminal fixed step"), State.Tick, uint64(1));
    TestTrue(TEXT("Victory appears at the end of the campaign"), Backdrop->IsVisible() && Title->GetText().ToString() == TEXT("Sieg"));
    TestTrue(TEXT("The outcome overview summarizes campaign progress"),
        Highlights->GetText().ToString().Contains(TEXT("Forschung"))
        && Highlights->GetText().ToString().Contains(TEXT("Kolonien gegründet"))
        && Highlights->GetText().ToString().Contains(TEXT("Gefechte")));
    TestFalse(TEXT("No map gestures are accepted over the overlay"), Shell->AllowsMapInput());
    TestFalse(TEXT("The result overlays the map and its input gestures"), Shell->AllowsOrderInput());

    Review->OnClicked.Broadcast();
    TestFalse(TEXT("Review dismisses the result panel"), Backdrop->IsVisible());
    TestTrue(TEXT("Review permits map inspection"), Shell->AllowsMapInput());
    TestTrue(TEXT("Review leaves selection and orbit gestures available"), Shell->AllowsOrderInput());
    FPaxCampaignCommand Late;
    Late.Kind = EPaxCampaignCommandKind::Design;
    TestFalse(TEXT("Map inspection remains read-only at the command boundary"), Session->SubmitCommand(Late));
    ResultButton->OnClicked.Broadcast();
    TestTrue(TEXT("The result can be reopened from the normal campaign header"), Backdrop->IsVisible());

    Session->SetLocalEmpireId(1);
    TestTrue(TEXT("The same state shows defeat from the other empire"), Backdrop->IsVisible()
        && Title->GetText().ToString() == TEXT("Niederlage"));
    Leave->OnClicked.Broadcast();
    TestTrue(TEXT("Main menu closes the result panel"), Shell->GetScreen() == EPaxAppScreen::Title && !Backdrop->IsVisible());
    if (!TestTrue(TEXT("A fresh campaign can start after an ending"), Session->NewCampaign(Setup))) { return false; }
    Shell->ShowScreen(EPaxAppScreen::Galaxy);
    TestFalse(TEXT("A new campaign has no stale result panel"), Backdrop->IsVisible());
    TestTrue(TEXT("A new campaign accepts map orders again"), Shell->AllowsOrderInput());
    return true;
}

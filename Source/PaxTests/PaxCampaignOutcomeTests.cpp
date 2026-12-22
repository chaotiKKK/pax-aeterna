#include "Misc/AutomationTest.h"
#include "UObject/Package.h"

#include "Blueprint/WidgetTree.h"
#include "Components/Button.h"
#include "Components/TextBlock.h"
#include "Engine/GameInstance.h"
#include "Layout/ArrangedChildren.h"
#include "PaxAppShellWidget.h"
#include "PaxCampaignSubsystem.h"
#include "PaxShellActionButton.h"
#include "UObject/StrongObjectPtr.h"
#include "Widgets/SWidget.h"

namespace
{
    bool OutcomeArrangedBounds(const TSharedRef<SWidget>& Branch, const FGeometry& Geometry,
        const TSharedRef<SWidget>& Target, FBox2D& Out, int32 Depth = 0)
    {
        if (Depth > 96) { return false; }
        if (Branch == Target)
        {
            Out = FBox2D(Geometry.GetAbsolutePosition(), Geometry.GetAbsolutePosition() + Geometry.GetAbsoluteSize());
            return true;
        }
        FArrangedChildren Children(EVisibility::Visible);
        Branch->ArrangeChildren(Geometry, Children);
        for (int32 Index = 0; Index < Children.Num(); ++Index)
        {
            const auto& Child = Children[Index];
            if (OutcomeArrangedBounds(Child.Widget, Child.Geometry, Target, Out, Depth + 1)) { return true; }
        }
        return false;
    }
}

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
    auto* Summary = Cast<UTextBlock>(Shell->GetWidgetFromName(TEXT("CampaignOutcomeSummary")));
    auto* Statistics = Cast<UTextBlock>(Shell->GetWidgetFromName(TEXT("CampaignOutcomeStatistics")));
    auto* ActionHint = Cast<UTextBlock>(Shell->GetWidgetFromName(TEXT("CampaignOutcomeActionHint")));
    UWidget* HighlightsPanel = Shell->GetWidgetFromName(TEXT("CampaignOutcomeHighlightsPanel"));
    UPaxShellActionButton* ResultButton = nullptr;
    Shell->WidgetTree->ForEachWidget([&ResultButton](UWidget* Widget)
    {
        auto* Action = Cast<UPaxShellActionButton>(Widget);
        if (Action && Action->Action == TEXT("Pause")) { ResultButton = Action; }
    });
    if (!TestNotNull(TEXT("Outcome backdrop"), Backdrop) || !TestNotNull(TEXT("Outcome title"), Title)
        || !TestNotNull(TEXT("Map review button"), Review)         || !TestNotNull(TEXT("Main menu button"), Leave)
        || !TestNotNull(TEXT("Outcome campaign highlights"), Highlights)
        || !TestNotNull(TEXT("Outcome explained verdict"), Summary)
        || !TestNotNull(TEXT("Outcome statistics"), Statistics)
        || !TestNotNull(TEXT("Outcome action hint"), ActionHint)
        || !TestNotNull(TEXT("Outcome highlights panel"), HighlightsPanel)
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
    TestTrue(TEXT("The closing verdict explains why the campaign ended"),
        Summary->GetText().ToString().Contains(TEXT("Urteil: Sieg."))
        && Summary->GetText().ToString().Contains(TEXT("keine bewohnte Kolonie")));
    TestTrue(TEXT("The closing statistics keep the campaign clock and remaining assets"),
        Statistics->GetText().ToString().Contains(TEXT("Kolonien")) && Statistics->GetText().ToString().Contains(TEXT("Schiffe")));
    TestTrue(TEXT("The outcome overview summarizes campaign progress"),
        Highlights->GetText().ToString().Contains(TEXT("Forschung"))
        && Highlights->GetText().ToString().Contains(TEXT("Kolonien gegründet"))
        && Highlights->GetText().ToString().Contains(TEXT("Gefechte")));
    int32 HighlightLineCount = 1;
    for (const TCHAR Character : Highlights->GetText().ToString()) { if (Character == TEXT('\n')) { ++HighlightLineCount; } }
    TestEqual(TEXT("The highlights are a structured five-line list"), HighlightLineCount, 5);
    TestTrue(TEXT("The highlights cover research, colonies, battles, fleet and one standout moment"),
        Highlights->GetText().ToString().Contains(TEXT("Forschung:"))
        && Highlights->GetText().ToString().Contains(TEXT("Kolonien gegründet:"))
        && Highlights->GetText().ToString().Contains(TEXT("Gefechte:"))
        && Highlights->GetText().ToString().Contains(TEXT("Flotte:"))
        && Highlights->GetText().ToString().Contains(TEXT("Höhepunkt:")));
    const auto Caption = [](const UButton* Button)
    {
        const auto* Label = Button ? Cast<UTextBlock>(Button->GetContent()) : nullptr;
        return Label ? Label->GetText().ToString() : FString();
    };
    TestEqual(TEXT("The primary action offers the read-only map review"), Caption(Review), FString(TEXT("Karte ansehen")));
    TestEqual(TEXT("The secondary action leaves to the main menu"), Caption(Leave), FString(TEXT("Hauptmenü")));
    TestTrue(TEXT("The action hint explains that the review is read-only"),
        ActionHint->GetText().ToString().Contains(TEXT("Rückblick")) && ActionHint->GetText().ToString().Contains(TEXT("gesperrt")));

    // Both target resolutions keep the highlights and the actions inside the
    // viewport, with a clear gap between the two actions.
    TSharedPtr<SWidget> SlateRoot = Shell->TakeWidget();
    for (const FVector2D Size : {FVector2D(960, 540), FVector2D(1920, 1080)})
    {
        for (int32 Frame = 0; Frame < 2; ++Frame)
        {
            Shell->NativeTick(FGeometry::MakeRoot(Size, FSlateLayoutTransform()), 0.f);
            SlateRoot->SlatePrepass(1.f);
        }
        FBox2D TitleBounds, HighlightsBounds, ReviewBounds, LeaveBounds;
        const FGeometry Geometry = FGeometry::MakeRoot(Size, FSlateLayoutTransform());
        if (!TestTrue(TEXT("The closing title, highlights and actions are arranged in the real overlay"),
            Title->GetCachedWidget().IsValid() && HighlightsPanel->GetCachedWidget().IsValid()
            && Review->GetCachedWidget().IsValid() && Leave->GetCachedWidget().IsValid()
            && OutcomeArrangedBounds(SlateRoot.ToSharedRef(), Geometry, Title->GetCachedWidget().ToSharedRef(), TitleBounds)
            && OutcomeArrangedBounds(SlateRoot.ToSharedRef(), Geometry, HighlightsPanel->GetCachedWidget().ToSharedRef(), HighlightsBounds)
            && OutcomeArrangedBounds(SlateRoot.ToSharedRef(), Geometry, Review->GetCachedWidget().ToSharedRef(), ReviewBounds)
            && OutcomeArrangedBounds(SlateRoot.ToSharedRef(), Geometry, Leave->GetCachedWidget().ToSharedRef(), LeaveBounds))) { return false; }
        const auto Inside = [&Size](const FBox2D& Bounds)
        {
            return Bounds.Min.X >= -1.f && Bounds.Min.Y >= -1.f && Bounds.Max.X <= Size.X + 1.f && Bounds.Max.Y <= Size.Y + 1.f;
        };
        TestTrue(TEXT("The closing verdict, highlights and actions stay inside the viewport"), Inside(TitleBounds) && Inside(HighlightsBounds) && Inside(ReviewBounds) && Inside(LeaveBounds));
        TestFalse(TEXT("The two closing actions never overlap"), ReviewBounds.Intersect(LeaveBounds));
    }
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
    TestTrue(TEXT("The verdict text explains the defeat from the other empire"),
        Summary->GetText().ToString().Contains(TEXT("Urteil: Niederlage."))
        && Summary->GetText().ToString().Contains(TEXT("letzte Kolonie")));
    TestTrue(TEXT("The highlights still carry a highlight line for the defeated side"),
        Highlights->GetText().ToString().Contains(TEXT("Höhepunkt:")));
    Leave->OnClicked.Broadcast();
    TestTrue(TEXT("Main menu closes the result panel"), Shell->GetScreen() == EPaxAppScreen::Title && !Backdrop->IsVisible());
    if (!TestTrue(TEXT("A fresh campaign can start after an ending"), Session->NewCampaign(Setup))) { return false; }
    Shell->ShowScreen(EPaxAppScreen::Galaxy);
    TestFalse(TEXT("A new campaign has no stale result panel"), Backdrop->IsVisible());
    TestTrue(TEXT("A new campaign accepts map orders again"), Shell->AllowsOrderInput());
    return true;
}

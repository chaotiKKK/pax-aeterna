#include "Misc/AutomationTest.h"
#include "UObject/Package.h"
#include "Engine/GameInstance.h"
#include "Blueprint/WidgetTree.h"
#include "Components/ScrollBox.h"
#include "Components/Border.h"
#include "Components/WidgetSwitcher.h"
#include "Components/Widget.h"
#include "Components/Image.h"
#include "Components/TextBlock.h"
#include "Layout/ArrangedChildren.h"
#include "Layout/Geometry.h"
#include "Widgets/SWidget.h"
#include "PaxAppShellWidget.h"
#include "PaxCampaignSubsystem.h"
#include "PaxShellActionButton.h"
#include "PaxUiTestSettings.h"
#include "Engine/Engine.h"
#include "Misc/ScopeExit.h"
#include "UObject/StrongObjectPtr.h"

namespace
{
    bool Displayed(UWidget* Widget)
    {
        for (UWidget* Branch=Widget;Branch;Branch=Branch->GetParent())
        {
            if (Branch->GetVisibility()==ESlateVisibility::Collapsed||Branch->GetVisibility()==ESlateVisibility::Hidden) {return false;}
            if (auto* Switch=Cast<UWidgetSwitcher>(Branch->GetParent())) {if (Switch->GetActiveWidget()!=Branch) {return false;}}
        }
        return true;
    }
    bool ArrangedBounds(const TSharedRef<SWidget>& Root, const FGeometry& Geometry,
        const TSharedRef<SWidget>& Target, FBox2D& Out, int32 Depth = 0)
    {
        if (Depth > 80) { return false; }
        if (Root == Target)
        {
            Out = FBox2D(Geometry.LocalToAbsolute(FVector2D::ZeroVector),
                Geometry.LocalToAbsolute(Geometry.GetLocalSize()));
            return true;
        }
        FArrangedChildren Children(EVisibility::Visible);
        Root->ArrangeChildren(Geometry, Children);
        for (int32 Index = 0; Index < Children.Num(); ++Index)
        {
            const FArrangedWidget& Child = Children[Index];
            if (ArrangedBounds(Child.Widget, Child.Geometry, Target, Out, Depth + 1)) { return true; }
        }
        return false;
    }

    bool WidgetBounds(UPaxAppShellWidget* Shell, UWidget* Widget, FBox2D& Out,
        const FVector2D& Viewport = FVector2D(1920, 1080))
    {
        if (!Widget || !Widget->GetCachedWidget().IsValid()) { return false; }
        const TSharedRef<SWidget> Root = Shell->TakeWidget();
        Root->SlatePrepass(1.f);
        return ArrangedBounds(Root, FGeometry::MakeRoot(Viewport, FSlateLayoutTransform()),
            Widget->GetCachedWidget().ToSharedRef(), Out);
    }
}

// A title action outside the viewport, a scrolling whole menu, or game chrome
// consuming the map centre must fail against the real arranged Slate hierarchy.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxAppShellInstrumentLayoutTest, "Pax.Campaign.UI.InstrumentLayout",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPaxAppShellInstrumentLayoutTest::RunTest(const FString& Parameters)
{
    UGameInstance* Instance = NewObject<UGameInstance>(GetTransientPackage());
    UPaxCampaignSubsystem* Session = NewObject<UPaxCampaignSubsystem>(Instance);
    UPaxAppShellWidget* Shell = CreateWidget<UPaxAppShellWidget>(Instance, UPaxAppShellWidget::StaticClass());
    if (!TestNotNull(TEXT("Native shell fixture"), Shell)) { return false; }
    Shell->BindCampaign(Session);
    const TSharedRef<SWidget> SlateRoot = Shell->TakeWidget();
    SlateRoot->SlatePrepass(1.f);
    UWidget* NewGame = Shell->WidgetTree->FindWidget(TEXT("TitleNew"));
    if (!TestNotNull(TEXT("Title has an actual new-game action"), NewGame)) { return false; }
    bool WholeMenuScrolls = false;
    for (UWidget* Parent = NewGame->GetParent(); Parent; Parent = Parent->GetParent())
    {
        WholeMenuScrolls |= Parent->IsA<UScrollBox>();
    }
    TestFalse(TEXT("The primary title menu stays visible without a whole-page scroll"), WholeMenuScrolls);
    UWidget* Menu = Shell->WidgetTree->FindWidget(TEXT("TitleMenu"));
    UWidget* Panorama = Shell->WidgetTree->FindWidget(TEXT("TitlePanorama"));
    if (TestNotNull(TEXT("Title menu can be measured"), Menu)
        && TestNotNull(TEXT("Distinct star-chart panorama is present"), Panorama))
    {
        FBox2D MenuRect, PanoramaRect;
        if (TestTrue(TEXT("Title menu participates in actual Slate layout"), WidgetBounds(Shell, Menu, MenuRect))
            && TestTrue(TEXT("Panorama participates in actual Slate layout"), WidgetBounds(Shell, Panorama, PanoramaRect)))
        {
            TestTrue(TEXT("Native title canvas fills the viewport behind the flat menu"), PanoramaRect.GetSize().X>=1850&&PanoramaRect.GetSize().Y>=1000);
            TestTrue(TEXT("Title actions use a compact menu instead of a large plate"),MenuRect.GetSize().X<=320);
            TestTrue(TEXT("All title actions have Full-HD space"), MenuRect.Min.Y >= 0 && MenuRect.Max.Y <= 1080);
            FBox2D QuitRect;
            UWidget* Quit=Shell->WidgetTree->FindWidget(TEXT("TitleQuit"));
            if (TestTrue(TEXT("The final title action actually participates in layout"),WidgetBounds(Shell,Quit,QuitRect)))
            {
                TestTrue(TEXT("The final title action is fully inside its menu"),QuitRect.Min.Y>=MenuRect.Min.Y&&QuitRect.Max.Y<=MenuRect.Max.Y&&QuitRect.Max.Y<=1080);
            }
        }
    }
    if (!TestTrue(TEXT("Actual campaign starts for game-layout validation"), Session->NewCampaign(FPaxCampaignSetup()))) { return false; }
    Shell->ShowScreen(EPaxAppScreen::Galaxy);
    UWidget* Header = Shell->WidgetTree->FindWidget(TEXT("ShellHeader"));
    UWidget* Navigation = Shell->WidgetTree->FindWidget(TEXT("DomainNavigation"));
    UWidget* Fleet = Shell->WidgetTree->FindWidget(TEXT("FleetTray"));
    if (TestNotNull(TEXT("Compact game header"), Header)
        && TestNotNull(TEXT("Vertical domain navigation"), Navigation)
        && TestNotNull(TEXT("Fleet tray"), Fleet))
    {
        FBox2D HeaderRect, NavigationRect, FleetRect;
        if (TestTrue(TEXT("Header has actual arranged bounds"), WidgetBounds(Shell, Header, HeaderRect))
            && TestTrue(TEXT("Navigation has actual arranged bounds"), WidgetBounds(Shell, Navigation, NavigationRect))
            && TestTrue(TEXT("Fleet has actual arranged bounds"), WidgetBounds(Shell, Fleet, FleetRect)))
        {
            const FBox2D MapCentre(FVector2D(520, 210), FVector2D(1300, 810));
            TestTrue(TEXT("Resources and tempo fit a compact header"), HeaderRect.GetSize().Y <= 112);
            TestFalse(TEXT("Navigation leaves the system map centre usable"), NavigationRect.Intersect(MapCentre));
            TestFalse(TEXT("Fleet tray leaves the system map centre usable"), FleetRect.Intersect(MapCentre));
            TestTrue(TEXT("Navigation starts below the header"), NavigationRect.Min.Y >= HeaderRect.Max.Y);
            TestTrue(TEXT("Fleet tray fits inside Full HD"), FleetRect.Max.Y <= 1080);
        }
    }
    for (EPaxAppScreen Screen:{EPaxAppScreen::Galaxy,EPaxAppScreen::Planet,EPaxAppScreen::Fleet,EPaxAppScreen::Battle})
    {
        Shell->ShowScreen(Screen);
        SlateRoot->SlatePrepass(1.f);
        TArray<UWidget*> Widgets;Shell->WidgetTree->GetAllWidgets(Widgets);
        for (UWidget* Widget:Widgets)
        {
            auto* Panel=Cast<UBorder>(Widget);
            if (!Panel||Panel->GetBrushColor().A<=.01f||!Displayed(Panel)) {continue;}
            FBox2D Bounds;
            if (WidgetBounds(Shell,Panel,Bounds))
            {
                TestFalse(FString::Printf(TEXT("World page %d leaves the map centre free of input-blocking panel %s"),static_cast<int32>(Screen),*Panel->GetName()),Bounds.Intersect(FBox2D(FVector2D(520,210),FVector2D(1300,810))));
            }
        }
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxShipyardPreviewLayoutTest,"Pax.Campaign.UI.ShipyardPreviewLayout",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)

bool FPaxShipyardPreviewLayoutTest::RunTest(const FString& Parameters)
{
    UGameInstance* Instance=NewObject<UGameInstance>(GetTransientPackage());
    UPaxCampaignSubsystem* Session=NewObject<UPaxCampaignSubsystem>(Instance);
    UPaxAppShellWidget* Shell=CreateWidget<UPaxAppShellWidget>(Instance,UPaxAppShellWidget::StaticClass());
    if (!TestNotNull(TEXT("Real shipyard fixture"),Shell)) {return false;}
    Shell->BindCampaign(Session);
    FPaxCampaignSetup Setup;Setup.bExpandedCatalog=true;
    if (!TestTrue(TEXT("Actual expanded campaign starts"),Session->NewCampaign(Setup))) {return false;}
    Shell->ShowScreen(EPaxAppScreen::Shipyard);
    const TSharedRef<SWidget> SlateRoot=Shell->TakeWidget();SlateRoot->SlatePrepass(1.f);
    auto Find=[Shell](FName Action,int32 Id)->UPaxShellActionButton*
    {
        TArray<UWidget*> Widgets;Shell->WidgetTree->GetAllWidgets(Widgets);
        for (UWidget* Widget:Widgets)
        {auto* Control=Cast<UPaxShellActionButton>(Widget);if (Control&&Control->Action==Action&&Control->Id==Id&&Displayed(Control)) {return Control;}}
        return nullptr;
    };
    TestTrue(TEXT("The design view requests a live ship preview"),Shell->WantsShipPreview());
    auto* Image=Cast<UImage>(Shell->WidgetTree->FindWidget(TEXT("CampaignShipPreview")));
    if (TestNotNull(TEXT("Actual ship preview image"),Image))
    {
        FBox2D ImageBounds;
        if (TestTrue(TEXT("Preview image participates in Full-HD Slate layout"),WidgetBounds(Shell,Image,ImageBounds)))
        {
            TestTrue(TEXT("Whole ship preview is inside the desktop viewport"),ImageBounds.Min.X>=0&&ImageBounds.Min.Y>=0&&ImageBounds.Max.X<=1920&&ImageBounds.Max.Y<=1080);
            for (UWidget* Branch=Image->GetParent();Branch;Branch=Branch->GetParent())
            {
                auto* Scroll=Cast<UScrollBox>(Branch);if (!Scroll) {continue;}
                FBox2D ClipBounds;
                if (TestTrue(TEXT("Preview's actual scrolling viewport can be measured"),WidgetBounds(Shell,Scroll,ClipBounds)))
                {
                    TestTrue(TEXT("The whole preview fits its visible panel without scrolling"),ImageBounds.Min.Y>=ClipBounds.Min.Y-.5&&ImageBounds.Max.Y<=ClipBounds.Max.Y+.5);
                }
                break;
            }
        }
    }
    auto* BuildView=Find(TEXT("ShipyardView"),1);
    if (TestNotNull(TEXT("Build and refit have a reachable local tab"),BuildView))
    {
        BuildView->OnClicked.Broadcast();
        TestFalse(TEXT("The hidden design view stops requesting captures"),Shell->WantsShipPreview());
        TestNotNull(TEXT("Actual ship command remains reachable on the build tab"),Find(TEXT("BuildShip"),0));
        UWidget* BuildPreview=Shell->WidgetTree->FindWidget(TEXT("CampaignShipPreview"));
        TestTrue(TEXT("The build view does not retain a visible preview image"),!BuildPreview||!Displayed(BuildPreview));
        auto* DesignView=Find(TEXT("ShipyardView"),0);
        if (TestNotNull(TEXT("Design is reachable again"),DesignView)) {DesignView->OnClicked.Broadcast();TestTrue(TEXT("Returning to design restores the preview request"),Shell->WantsShipPreview());}
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxCampaignFooterTest,"Pax.Campaign.UI.FooterFeedback",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)

bool FPaxCampaignFooterTest::RunTest(const FString& Parameters)
{
    if (!GEngine) { return false; }
    TStrongObjectPtr<UGameUserSettings> PreviousSettings(GEngine->GameUserSettings);
    TStrongObjectPtr<UPaxUiTestSettings> Settings(NewObject<UPaxUiTestSettings>());
    GEngine->GameUserSettings=Settings.Get();
    ON_SCOPE_EXIT { GEngine->GameUserSettings=PreviousSettings.Get(); };
    for (int32 Theme : {0,1})
    {
        Settings->SetInterfaceTheme(Theme);
        UGameInstance* Instance=NewObject<UGameInstance>(GetTransientPackage());
        UPaxCampaignSubsystem* Session=NewObject<UPaxCampaignSubsystem>(Instance);
        UPaxAppShellWidget* Shell=CreateWidget<UPaxAppShellWidget>(Instance,UPaxAppShellWidget::StaticClass());
        if (!TestNotNull(TEXT("Real selection-feedback fixture"),Shell)) {return false;}
        Shell->BindCampaign(Session);
        if (!TestTrue(TEXT("Actual campaign starts"),Session->NewCampaign(FPaxCampaignSetup()))) {return false;}
        Shell->ShowScreen(EPaxAppScreen::Galaxy);
        // UMG keeps weak Slate caches. Retain the complete hierarchy across both
        // independent geometry queries instead of destroying it after the first.
        const TSharedRef<SWidget> SlateRoot=Shell->TakeWidget();SlateRoot->SlatePrepass(1.f);
        TArray<int32> Ships;
        for (const auto& Ship:Session->GetCampaign()->GetState().Ships) {if (Ship.OwnerEmpireId==0&&Ship.Hull>0) {Ships.Add(Ship.Id);}}
        Shell->SetFleetSelection(Ships);Shell->SetOrderFeedback(TEXT("Testwegpunkt angenommen."));
        auto* Count=Cast<UTextBlock>(Shell->WidgetTree->FindWidget(TEXT("CampaignSelectionCount")));
        auto* Feedback=Cast<UTextBlock>(Shell->WidgetTree->FindWidget(TEXT("CampaignOrderFeedback")));
        if (!TestNotNull(TEXT("Selection count is part of the actual shell footer"),Count)
            ||!TestNotNull(TEXT("Order feedback is part of the actual shell footer"),Feedback)) {return false;}
        TestTrue(TEXT("The footer displays the actual selected-ship count"),Count->GetText().ToString().Contains(FString::FromInt(Ships.Num())));
        TestEqual(TEXT("Selection tooltip retains the complete selection and current order"),Count->GetToolTipText().ToString(),Count->GetText().ToString());
        TestTrue(TEXT("The live Slate selection leaf owns its complete tooltip"),Count->GetCachedWidget()->GetToolTip().IsValid());
        TestTrue(TEXT("The selection leaf itself participates in Slate hit testing"),Count->GetCachedWidget()->GetVisibility().IsHitTestVisible());
        TestEqual(TEXT("The footer displays the actual command feedback"),Feedback->GetText().ToString(),FString(TEXT("Testwegpunkt angenommen.")));
        const FString LongFeedback=TEXT("Befehl angenommen: Korvette I folgt dem ausgewählten Geleitziel im Antares-System; vollständige Rückmeldung bleibt im Tooltip erreichbar.");
        Shell->SetOrderFeedback(LongFeedback);
        TestEqual(TEXT("Ellipsis retains the complete command rather than discarding it"),Feedback->GetText().ToString(),LongFeedback);
        TestEqual(TEXT("The tooltip exposes the complete long command"),Feedback->GetToolTipText().ToString(),LongFeedback);
        TestTrue(TEXT("The live Slate status owns its tooltip"),Feedback->GetCachedWidget()->GetToolTip().IsValid());
        TestTrue(TEXT("The status leaf itself participates in Slate hit testing"),Feedback->GetCachedWidget()->GetVisibility().IsHitTestVisible());
        for (UWidget* Branch=Feedback;Branch;Branch=Branch->GetParent())
        {
            TestTrue(TEXT("Status tooltip is reachable through hit-testable descendants"),Branch->GetVisibility()!=ESlateVisibility::HitTestInvisible);
        }
        TArray<UPaxShellActionButton*> Groups;
        TArray<UWidget*> Widgets;Shell->WidgetTree->GetAllWidgets(Widgets);
        for (UWidget* Widget:Widgets)
        {
            auto* Control=Cast<UPaxShellActionButton>(Widget);
            if (Control&&Control->Action==TEXT("FleetGroup")) { Groups.Add(Control); }
        }
        TestEqual(TEXT("All nine retained fleet shortcuts are measured"),Groups.Num(),9);
        for (const FVector2D& Viewport : {FVector2D(960,540),FVector2D(1280,720),FVector2D(1920,1080)})
        {
            Shell->NativeTick(FGeometry::MakeRoot(Viewport,FSlateLayoutTransform()),0.f);
            SlateRoot->SlatePrepass(1.f);
            FBox2D CountBounds,FeedbackBounds;
            if (TestTrue(TEXT("The actual count has visible geometry"),WidgetBounds(Shell,Count,CountBounds,Viewport))
                &&TestTrue(TEXT("The actual feedback has visible geometry"),WidgetBounds(Shell,Feedback,FeedbackBounds,Viewport)))
            {
                double FirstGroupX=Viewport.X,LastGroupX=0.;
                for (auto* Control:Groups)
                {
                    FBox2D GroupBounds;
                    if (TestTrue(TEXT("Every group button has actual visible geometry"),WidgetBounds(Shell,Control,GroupBounds,Viewport)))
                    {
                        const FString Case=FString::Printf(TEXT("Theme %d at %.0fx%.0f, group %d"),Theme,Viewport.X,Viewport.Y,Control->Id);
                        TestFalse(Case+TEXT(": selection cannot cover the shortcut"),CountBounds.Intersect(GroupBounds));
                        TestFalse(Case+TEXT(": long order feedback cannot cover the shortcut"),FeedbackBounds.Intersect(GroupBounds));
                        TestTrue(Case+TEXT(": shortcut remains fully inside the viewport"),GroupBounds.Min.X>=0.&&GroupBounds.Max.X<=Viewport.X&&GroupBounds.Min.Y>=0.&&GroupBounds.Max.Y<=Viewport.Y);
                        FirstGroupX=FMath::Min(FirstGroupX,GroupBounds.Min.X);LastGroupX=FMath::Max(LastGroupX,GroupBounds.Max.X);
                    }
                }
                TestTrue(TEXT("The fleet shortcuts remain centered"),FMath::Abs((FirstGroupX+LastGroupX)*.5-Viewport.X*.5)<=1.);
                TestTrue(TEXT("Long status keeps a readable allocated width"),FeedbackBounds.GetSize().X>=100.);
                TestTrue(TEXT("Both footer lines remain inside the viewport"),CountBounds.Min.X>=0.&&FeedbackBounds.Min.X>=0.
                    &&FMath::Max(CountBounds.Max.X,FeedbackBounds.Max.X)<=Viewport.X&&FMath::Max(CountBounds.Max.Y,FeedbackBounds.Max.Y)<=Viewport.Y);
            }
            Shell->Refresh();
            TArray<UWidget*> After;Shell->WidgetTree->GetAllWidgets(After);
            int32 GroupCountAfter=0;
            for (auto* Widget:After)
            {
                const auto* Control=Cast<UPaxShellActionButton>(Widget);
                if (Control&&Control->Action==TEXT("FleetGroup")) { ++GroupCountAfter; }
            }
            TestEqual(TEXT("Footer resizing and feedback refresh retain exactly nine fleet controls"),GroupCountAfter,9);
            for (auto* Group:Groups) { TestTrue(TEXT("Footer resizing retains every fleet control instance"),After.Contains(Group)); }
            TestTrue(TEXT("Feedback resizing retains the status widget"),Shell->WidgetTree->FindWidget(TEXT("CampaignOrderFeedback"))==Feedback);
        }
    }
    return true;
}

#include "Misc/AutomationTest.h"
#include "UObject/Package.h"
#include "Engine/GameInstance.h"
#include "Blueprint/WidgetTree.h"
#include "Components/ComboBoxString.h"
#include "Components/Border.h"
#include "Components/EditableTextBox.h"
#include "Components/Image.h"
#include "Components/ScrollBox.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/WidgetSwitcher.h"
#include "Layout/ArrangedChildren.h"
#include "Layout/Geometry.h"
#include "Widgets/SWidget.h"
#include "PaxAppShellWidget.h"
#include "PaxCampaignSubsystem.h"
#include "PaxResearchGraphWidget.h"
#include "PaxShellActionButton.h"
#include "FPaxResearchCatalog.h"

namespace
{
    bool BoundsInTree(const TSharedRef<SWidget>& Root, const FGeometry& Geometry,
        const TSharedRef<SWidget>& Target, FBox2D& Bounds, int32 Depth = 0)
    {
        if (Depth > 90) { return false; }
        if (Root == Target)
        {
            Bounds = FBox2D(Geometry.LocalToAbsolute(FVector2D::ZeroVector),
                Geometry.LocalToAbsolute(Geometry.GetLocalSize()));
            return true;
        }
        FArrangedChildren Children(EVisibility::Visible);
        Root->ArrangeChildren(Geometry, Children);
        for (int32 Index = 0; Index < Children.Num(); ++Index)
        {
            const FArrangedWidget& Child = Children[Index];
            if (BoundsInTree(Child.Widget, Child.Geometry, Target, Bounds, Depth + 1)) { return true; }
        }
        return false;
    }

    bool ActualBounds(const TSharedRef<SWidget>& Root, UWidget* Target, FBox2D& Bounds, FVector2D Viewport = FVector2D(1920, 1080))
    {
        if (!Target || !Target->GetCachedWidget().IsValid()) { return false; }
        Root->SlatePrepass(1.f);
        return BoundsInTree(Root,
            FGeometry::MakeRoot(Viewport, FSlateLayoutTransform()),
            Target->GetCachedWidget().ToSharedRef(), Bounds);
    }

    UScrollBox* ScrollAncestor(UWidget* Target)
    {
        for (UWidget* Parent = Target ? Target->GetParent() : nullptr; Parent; Parent = Parent->GetParent())
        {
            if (auto* Scroll = Cast<UScrollBox>(Parent)) { return Scroll; }
        }
        return nullptr;
    }

    bool TextFits(const TSharedRef<SWidget>& Root, const FGeometry& Geometry, int32& TextCount, int32 Depth = 0)
    {
        if (Depth > 60) { return false; }
        bool Fits = true;
        if (Root->GetTypeAsString() == TEXT("STextBlock"))
        {
            ++TextCount;
            const FVector2D Desired = Root->GetDesiredSize();
            Fits = Desired.X <= Geometry.GetLocalSize().X + 1.0;
        }
        FArrangedChildren Children(EVisibility::Visible);
        Root->ArrangeChildren(Geometry, Children);
        for (int32 Index = 0; Index < Children.Num(); ++Index)
        {
            const FArrangedWidget& Child = Children[Index];
            Fits &= TextFits(Child.Widget, Child.Geometry, TextCount, Depth + 1);
        }
        return Fits;
    }

    bool ResearchWidgetDisplayed(const UWidget* Widget)
    {
        for (const UWidget* Branch = Widget; Branch; Branch = Branch->GetParent())
        {
            if (!Branch->IsVisible()) { return false; }
            if (const auto* Switch = Cast<UWidgetSwitcher>(Branch->GetParent()))
            {
                if (Switch->GetActiveWidget() != Branch) { return false; }
            }
        }
        return true;
    }

    UTextBlock* ResearchActionLabel(UPaxShellActionButton* Button)
    {
        return Button ? Cast<UTextBlock>(Button->GetContent()) : nullptr;
    }

    UPaxShellActionButton* FindResearchGoalButton(UPaxAppShellWidget* Shell, int32 TechId)
    {
        if (!Shell || !Shell->WidgetTree) { return nullptr; }
        TArray<UWidget*> Widgets;
        Shell->WidgetTree->GetAllWidgets(Widgets);
        for (UWidget* Widget : Widgets)
        {
            auto* Button = Cast<UPaxShellActionButton>(Widget);
            if (Button && Button->Action == TEXT("ResearchGoal") && Button->Id == TechId) { return Button; }
        }
        return nullptr;
    }

    bool BoxInside(const FBox2D& Inner, const FBox2D& Outer, double Tolerance = 1.0)
    {
        return Inner.Min.X >= Outer.Min.X - Tolerance && Inner.Min.Y >= Outer.Min.Y - Tolerance
            && Inner.Max.X <= Outer.Max.X + Tolerance && Inner.Max.Y <= Outer.Max.Y + Tolerance;
    }

    bool TextInsideBounds(UTextBlock* Label, const FBox2D& Bounds)
    {
        if (!Label || !Label->GetCachedWidget().IsValid()) { return false; }
        const FVector2D Desired = Label->GetCachedWidget()->GetDesiredSize();
        return Desired.X > 0. && Desired.Y > 0.
            && Desired.X <= Bounds.GetSize().X + 1. && Desired.Y <= Bounds.GetSize().Y + 1.;
    }
}

// The old ten-button category stack pushes the last filters below the panel,
// and HAlign_Fill stretches a nominally square atlas image across its column.
// Measure the real controls and image at their arranged Slate sizes.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxResearchVisibleLayoutTest,
    "Pax.Campaign.UI.ResearchVisibleLayout",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPaxResearchVisibleLayoutTest::RunTest(const FString& Parameters)
{
    UGameInstance* Instance = NewObject<UGameInstance>(GetTransientPackage());
    UPaxCampaignSubsystem* Session = NewObject<UPaxCampaignSubsystem>(Instance);
    FPaxCampaignSetup Setup; Setup.bExpandedCatalog = true;
    if (!TestTrue(TEXT("Expanded campaign fixture starts"), Session->NewCampaign(Setup))) { return false; }
    auto* Shell = CreateWidget<UPaxAppShellWidget>(Instance, UPaxAppShellWidget::StaticClass());
    if (!TestNotNull(TEXT("Native research shell"), Shell)) { return false; }
    Shell->BindCampaign(Session);
    Shell->ShowScreen(EPaxAppScreen::Research);
    const TSharedRef<SWidget> SlateRoot = Shell->TakeWidget();
    SlateRoot->SlatePrepass(1.f);
    auto* Search = Cast<UEditableTextBox>(Shell->WidgetTree->FindWidget(TEXT("ResearchSearch")));
    auto* Category = Cast<UComboBoxString>(Shell->WidgetTree->FindWidget(TEXT("ResearchCategoryChoice")));
    UComboBoxString* Line = nullptr;
    UComboBoxString* Status = nullptr;
    UImage* ProjectIcon = nullptr;
    TArray<UWidget*> Widgets;
    Shell->WidgetTree->GetAllWidgets(Widgets);
    for (UWidget* Widget : Widgets)
    {
        if (auto* Choice = Cast<UComboBoxString>(Widget))
        {
            if (Choice->GetOptionCount() && Choice->GetOptionAtIndex(0) == TEXT("Alle Linien")) { Line = Choice; }
            if (Choice->GetOptionCount() && Choice->GetOptionAtIndex(0) == TEXT("Alle Zustände")) { Status = Choice; }
        }
        if (auto* Icon = Cast<UImage>(Widget))
        {
            const UObject* Resource = Icon->GetBrush().GetResourceObject();
            if (Resource && Resource->GetFName() == FName(TEXT("T_ResearchAtlas"))) { ProjectIcon = Icon; }
        }
    }
    TestNotNull(TEXT("Compact category control replaces the tall category-button stack"), Category);
    for (const auto& Entry : TArray<TPair<FString, UWidget*>>{
        {TEXT("Search"), Search}, {TEXT("Line"), Line}, {TEXT("Status"), Status}})
    {
        if (!TestNotNull(Entry.Key + TEXT(" filter exists"), Entry.Value)) { continue; }
        FBox2D ControlRect, PanelRect;
        UWidget* Container=ScrollAncestor(Entry.Value);
        if(!Container){Container=Shell->WidgetTree->FindWidget(TEXT("ResearchFilterToolbar"));}
        if (TestTrue(Entry.Key + TEXT(" has actual arranged bounds"), ActualBounds(SlateRoot, Entry.Value, ControlRect))
            && TestTrue(Entry.Key + TEXT(" has a measured filter container"), ActualBounds(SlateRoot, Container, PanelRect)))
        {
            TestTrue(Entry.Key + TEXT(" is fully usable before scrolling"),
                ControlRect.Min.X >= PanelRect.Min.X - 1 && ControlRect.Max.X <= PanelRect.Max.X + 1
                && ControlRect.Min.Y >= PanelRect.Min.Y - 1 && ControlRect.Max.Y <= PanelRect.Max.Y + 1);
        }
    }
    if (TestNotNull(TEXT("The admitted research atlas supplies an actual detail image"), ProjectIcon))
    {
        FBox2D IconRect;
        if (TestTrue(TEXT("Research icon participates in actual Slate layout"), ActualBounds(SlateRoot, ProjectIcon, IconRect)))
        {
            TestTrue(TEXT("Research atlas cell retains a square aspect in the rendered layout"),
                FMath::Abs(IconRect.GetSize().X - IconRect.GetSize().Y) <= 1.0);
            TestTrue(TEXT("Research icon remains a compact detail symbol"),
                IconRect.GetSize().X >= 80 && IconRect.GetSize().X <= 128 && IconRect.GetSize().Y >= 80);
        }
    }
    if (Category)
    {
        TestEqual(TEXT("All canonical categories are present without hardcoded counts"), Category->GetOptionCount(),
            static_cast<int32>(FPaxResearchCatalog::Categories().size()) + 1);
        for (const TCHAR* LongName : {TEXT("Biologie & Bevölkerung"), TEXT("Gesellschaft & Wirtschaft")})
        {
            Category->SetSelectedOption(LongName);
            TestEqual(TEXT("Full category names remain selectable"), Category->GetSelectedOption(), FString(LongName));
            FBox2D CategoryRect;
            if (TestTrue(TEXT("Selected category has actual arranged bounds"), ActualBounds(SlateRoot, Category, CategoryRect)))
            {
                int32 TextCount = 0;
                const bool Fits = TextFits(Category->GetCachedWidget().ToSharedRef(),
                    FGeometry::MakeRoot(CategoryRect.GetSize(), FSlateLayoutTransform()), TextCount);
                TestTrue(TEXT("The selected full category label fits its allocated width"), TextCount > 0 && Fits);
            }
        }
    }
    const FVector2D Compact(1280., 720.);
    Shell->NativeTick(FGeometry::MakeRoot(Compact, FSlateLayoutTransform()), 0.f);
    const FPaxResearchTechDefinition* Compound = nullptr;
    for (const auto& Tech : FPaxResearchCatalog::Technologies())
    {
        if (Tech.Name.find(' ') == std::string::npos && (!Compound || Tech.Name.size() > Compound->Name.size()))
        {
            Compound = &Tech;
        }
    }
    auto* Graph = Cast<UPaxResearchGraphWidget>(Shell->WidgetTree->FindWidget(TEXT("ResearchTechTree")));
    if (!TestNotNull(TEXT("The complete graph provides a research selection route"), Graph)
        || !TestNotNull(TEXT("The catalog includes a long compound research name"), Compound)) { return false; }
    Graph->OnProjectSelected.ExecuteIfBound(Compound->Id);
    auto* ProjectTitle = Cast<UTextBlock>(Shell->WidgetTree->FindWidget(TEXT("ResearchProjectTitle")));
    if (!TestNotNull(TEXT("The selected project has its own full-width headline"), ProjectTitle)) { return false; }
    const FString Expected = UTF8_TO_TCHAR(Compound->Name.c_str());
    TestEqual(TEXT("The inspector keeps the full canonical title"), ProjectTitle->GetText().ToString(), Expected);
    FBox2D TitleRect, InspectorRect;
    if (TestTrue(TEXT("The selected headline is arranged at 1280×720"), ActualBounds(SlateRoot, ProjectTitle, TitleRect, Compact))
        && TestTrue(TEXT("The details inspector is arranged at 1280×720"), ActualBounds(SlateRoot, ScrollAncestor(ProjectTitle), InspectorRect, Compact)))
    {
        const FVector2D Desired = ProjectTitle->GetCachedWidget()->GetDesiredSize();
        const FVector2D Size = TitleRect.GetSize();
        TestTrue(TEXT("Every line of the full title fits the measured 720p slot"),
            Desired.X <= Size.X + 1. && Desired.Y <= Size.Y + 1. && Desired.Y > 0.);
        TestTrue(TEXT("The title fits within the inspector's clipping area"),
            TitleRect.Min.X >= InspectorRect.Min.X - 1. && TitleRect.Max.X <= InspectorRect.Max.X + 1.
            && TitleRect.Min.Y >= InspectorRect.Min.Y - 1. && TitleRect.Max.Y <= InspectorRect.Max.Y + 1.);
    }
    auto* CurrentResearch=Cast<UTextBlock>(Shell->WidgetTree->FindWidget(TEXT("CurrentResearchTitle")));
    if (TestNotNull(TEXT("The persistent current-research headline exists"),CurrentResearch))
    {
        TestTrue(TEXT("The current-research headline is rendered large"),CurrentResearch->GetFont().Size>=20.f);
        FBox2D BannerRect;
        if (TestTrue(TEXT("The current-research headline is arranged in the shell"),ActualBounds(SlateRoot,CurrentResearch,BannerRect,FVector2D(1920,1080))))
        {
            TestTrue(TEXT("The current-research headline is centered at the top"),
                FMath::Abs(BannerRect.GetCenter().X-960.)<=140. && BannerRect.Min.Y<140.);
        }
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxResearchBannerOpeningWidthTest,
    "Pax.Campaign.UI.ResearchBannerOpeningWidth",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FPaxResearchBannerOpeningWidthTest::RunTest(const FString&)
{
    UGameInstance* Instance=NewObject<UGameInstance>(GetTransientPackage());
    UPaxCampaignSubsystem* Session=NewObject<UPaxCampaignSubsystem>(Instance);
    FPaxCampaignSetup Setup; Setup.bExpandedCatalog=true; Setup.VisualStyle=0;
    if (!TestTrue(TEXT("A new campaign starts"),Session->NewCampaign(Setup))) {return false;}
    Session->SetAutoPauseMaskForTesting(0);
    const auto* Tech=FPaxResearchCatalog::TechByKey("antrieb_unterlicht_2");
    if (!TestNotNull(TEXT("The early nuclear drive exists"),Tech)) {return false;}
    FPaxCampaignCommand Cmd; Cmd.Kind=EPaxCampaignCommandKind::Research; Cmd.EmpireId=0; Cmd.DefinitionId=Tech->Id;
    if (!TestTrue(TEXT("The early drive is actually researchable"),Session->ApplyAuthorityCommand(Cmd,0).Ok())) {return false;}
    auto* Shell=CreateWidget<UPaxAppShellWidget>(Instance,UPaxAppShellWidget::StaticClass());
    if (!TestNotNull(TEXT("Campaign shell exists"),Shell)) {return false;}
    Shell->BindCampaign(Session); Shell->SkipStudioIntro(); Shell->ShowScreen(EPaxAppScreen::Galaxy);
    const TSharedRef<SWidget> Root=Shell->TakeWidget();
    auto* Backdrop=Cast<UBorder>(Shell->WidgetTree->FindWidget(TEXT("CurrentResearchBackdrop")));
    TestTrue(TEXT("The research headline has a visible dark backing over bright scenery"),
        Backdrop&&Backdrop->GetBrushColor().A>=.8f);
    for (const FVector2D Viewport : {FVector2D(1280,720),FVector2D(1440,810)})
    {
        const FGeometry Geometry=FGeometry::MakeRoot(Viewport,FSlateLayoutTransform());
        for (int32 Frame=0;Frame<8;++Frame) {Shell->NativeTick(Geometry,.05f);Root->SlatePrepass(1.f);}
        auto* Title=Cast<UTextBlock>(Shell->WidgetTree->FindWidget(TEXT("CurrentResearchTitle")));
        FBox2D Bounds;
        if (TestNotNull(TEXT("The active research title exists"),Title)
            && TestTrue(TEXT("The title is arranged"),ActualBounds(Root,Title,Bounds,Viewport)))
        {
            TestTrue(TEXT("The full early project name is displayed on one line at desktop sizes"),
                Title->GetText().ToString().Contains(TEXT("Nuklearer Impulsantrieb"))
                && Bounds.GetSize().Y<=40. && TextInsideBounds(Title,Bounds));
        }
    }
    return true;
}

// The locked-goal selection is repeated at the compact desktop size and at a
// 20:9 phone aspect. Measure the real button and banner text after arranging
// the shell, and scroll the inspector to prove the action can be touched.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxResearchGoalBannerLayoutTest,
    "Pax.Campaign.UI.ResearchGoalBannerLayout",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPaxResearchGoalBannerLayoutTest::RunTest(const FString& Parameters)
{
    UGameInstance* Instance = NewObject<UGameInstance>(GetTransientPackage());
    UPaxCampaignSubsystem* Session = NewObject<UPaxCampaignSubsystem>(Instance);
    FPaxCampaignSetup Setup; Setup.bExpandedCatalog = true; Setup.VisualStyle = 0;
    if (!TestTrue(TEXT("Research goal layout fixture starts"), Session->NewCampaign(Setup))) { return false; }
    Session->SetAutoPauseMaskForTesting(0);
    Session->SetEmpireAIForTesting(1, false);
    auto* Shell = CreateWidget<UPaxAppShellWidget>(Instance, UPaxAppShellWidget::StaticClass());
    if (!TestNotNull(TEXT("Research goal layout shell exists"), Shell)) { return false; }
    Shell->BindCampaign(Session);
    Shell->SkipStudioIntro();
    Shell->ShowScreen(EPaxAppScreen::Research);
    const TSharedRef<SWidget> SlateRoot = Shell->TakeWidget();
    SlateRoot->SlatePrepass(1.f);
    const auto* Goal = FPaxResearchCatalog::TechByKey("ind_bergbau_3");
    if (!TestNotNull(TEXT("Locked multi-step layout goal exists"), Goal)) { return false; }
    const auto Path = Session->GetCampaign()->GetResearchGoalPath(0, Goal->Id);
    if (!TestTrue(TEXT("Layout goal path contains several prerequisites before the target"),
        Path.size() >= 3 && Path.back() == Goal->Id)) { return false; }
    const auto* First = FPaxResearchCatalog::Tech(Path.front());
    if (!TestNotNull(TEXT("Layout goal starts with a real prerequisite"), First)) { return false; }

    for (const FVector2D& Viewport : {FVector2D(1280., 720.), FVector2D(2400., 1080.)})
    {
        const FGeometry Geometry = FGeometry::MakeRoot(Viewport, FSlateLayoutTransform());
        Shell->NativeTick(Geometry, .016f);
        SlateRoot->SlatePrepass(1.f);
        auto* Graph = Cast<UPaxResearchGraphWidget>(Shell->WidgetTree->FindWidget(TEXT("ResearchTechTree")));
        if (!TestNotNull(TEXT("The research graph is available after the viewport change"), Graph)) { continue; }
        Graph->OnProjectSelected.Execute(Goal->Id);
        Shell->NativeTick(Geometry, .016f);
        SlateRoot->SlatePrepass(1.f);
        auto* GoalButton = FindResearchGoalButton(Shell, Goal->Id);
        if (!TestNotNull(TEXT("The locked goal exposes its selection action"), GoalButton)) { continue; }
        auto* Scroll = ScrollAncestor(GoalButton);
        if (!TestNotNull(TEXT("The goal action lives in the details scroll box"), Scroll)) { continue; }
        Scroll->SetScrollOffset(0.f);
        Shell->NativeTick(Geometry, .016f);
        SlateRoot->SlatePrepass(1.f);
        GoalButton = FindResearchGoalButton(Shell, Goal->Id);
        auto* Label = ResearchActionLabel(GoalButton);
        if (!TestNotNull(TEXT("The selection action has a real text label"), Label)) { continue; }
        TestEqual(TEXT("The unset goal action shows its complete label"), Label->GetText().ToString(), FString(TEXT("Als Forschungsziel setzen")));
        TestTrue(TEXT("The goal action is displayed on the research page"), ResearchWidgetDisplayed(GoalButton));

        FBox2D ScrollRect, ButtonRect, LabelRect;
        const bool bScroll = ActualBounds(SlateRoot, Scroll, ScrollRect, Viewport);
        const bool bButton = ActualBounds(SlateRoot, GoalButton, ButtonRect, Viewport);
        const bool bLabel = ActualBounds(SlateRoot, Label, LabelRect, Viewport);
        TestTrue(TEXT("The details scroll area has arranged bounds"), bScroll);
        TestTrue(TEXT("The goal action has arranged bounds"), bButton);
        if (bScroll && bButton && bLabel)
        {
            TestTrue(TEXT("The goal action stays horizontally inside its scroll area"),
                ButtonRect.Min.X >= ScrollRect.Min.X - 1. && ButtonRect.Max.X <= ScrollRect.Max.X + 1.
                && ButtonRect.Min.X >= -1. && ButtonRect.Max.X <= Viewport.X + 1.);
            TestTrue(TEXT("The goal action has a usable touch target size"),
                ButtonRect.GetSize().Y >= 31.5 && ButtonRect.GetSize().X >= 44.);
            TestTrue(TEXT("The complete goal action label fits without ellipsis"),
                BoxInside(LabelRect, ButtonRect) && TextInsideBounds(Label, LabelRect));
        }

        // The action may sit below the fold at 720p. It must still be reachable
        // through the real inspector scroll range, not clipped out of the tree.
        if (bScroll && bButton)
        {
            const double CurrentOffset = Scroll->GetScrollOffset();
            const double MaxOffset = Scroll->GetScrollOffsetOfEnd();
            const double ContentTop = ButtonRect.Min.Y - ScrollRect.Min.Y + CurrentOffset;
            const double ContentBottom = ButtonRect.Max.Y - ScrollRect.Min.Y + CurrentOffset;
            const double ViewHeight = ScrollRect.GetSize().Y;
            const double TargetOffset = FMath::Clamp(ContentBottom - ViewHeight + 2., 0., MaxOffset);
            AddInfo(FString::Printf(TEXT("ResearchGoal %dx%d: button y %.1f..%.1f, scroll y %.1f..%.1f, offset %.1f/%.1f, target %.1f"),
                FMath::RoundToInt(Viewport.X), FMath::RoundToInt(Viewport.Y), ButtonRect.Min.Y, ButtonRect.Max.Y,
                ScrollRect.Min.Y, ScrollRect.Max.Y, CurrentOffset, MaxOffset, TargetOffset));
            TestTrue(TEXT("The scroll range can bring the entire goal action into view"),
                ViewHeight > 0. && ButtonRect.GetSize().Y <= ViewHeight + 1.
                && ContentBottom <= ViewHeight + MaxOffset + 1.);
            Scroll->SetScrollOffset(TargetOffset);
            SlateRoot->SlatePrepass(1.f);
            GoalButton = FindResearchGoalButton(Shell, Goal->Id);
            auto* ScrolledScroll = ScrollAncestor(GoalButton);
            if (TestNotNull(TEXT("The goal action survives scrolling"), GoalButton)
                && TestNotNull(TEXT("The scrolled inspector viewport exists"), ScrolledScroll))
            {
                // SScrollBox applies its scroll offset while painting, so shift
                // the arranged content bounds by the active offset.
                const double AppliedOffset = ScrolledScroll->GetScrollOffset();
                const FBox2D ScrolledButton(ButtonRect.Min - FVector2D(0., AppliedOffset),
                    ButtonRect.Max - FVector2D(0., AppliedOffset));
                AddInfo(FString::Printf(TEXT("ResearchGoal %dx%d scrolled: offset %.1f/%.1f, button y %.1f..%.1f, viewport y %.1f..%.1f"),
                    FMath::RoundToInt(Viewport.X), FMath::RoundToInt(Viewport.Y), AppliedOffset, MaxOffset,
                    ScrolledButton.Min.Y, ScrolledButton.Max.Y, ScrollRect.Min.Y, ScrollRect.Max.Y));
                TestTrue(TEXT("The requested scroll offset is applied"),
                    AppliedOffset >= TargetOffset - 1. && AppliedOffset <= MaxOffset + 1.);
                TestTrue(TEXT("The goal action is fully touch-reachable inside the scrolled viewport"),
                    BoxInside(ScrolledButton, ScrollRect, 2.) && BoxInside(ScrolledButton, FBox2D(FVector2D::ZeroVector, Viewport), 1.));
            }
        }

        GoalButton = FindResearchGoalButton(Shell, Goal->Id);
        if (!TestNotNull(TEXT("The reachable goal action can be activated"), GoalButton)
            || !TestTrue(TEXT("The locked goal action is enabled"), GoalButton->GetIsEnabled())) { continue; }
        GoalButton->OnClicked.Broadcast();
        Shell->Refresh();
        const auto* Empire = Session->GetCampaign()->FindEmpire(0);
        if (!TestTrue(TEXT("Selecting the goal stores it and starts the first prerequisite automatically"),
            Empire && Empire->ResearchGoalTechId == Goal->Id && Empire->ResearchTechId == Path.front())) { continue; }
        Shell->NativeTick(Geometry, .016f);
        SlateRoot->SlatePrepass(1.f);

        auto* Banner = Shell->WidgetTree->FindWidget(TEXT("CurrentResearchBanner"));
        auto* Title = Cast<UTextBlock>(Shell->WidgetTree->FindWidget(TEXT("CurrentResearchTitle")));
        auto* Meta = Cast<UTextBlock>(Shell->WidgetTree->FindWidget(TEXT("CurrentResearchMeta")));
        if (!TestNotNull(TEXT("The large current-research banner exists"), Banner)
            || !TestNotNull(TEXT("The banner title exists"), Title)
            || !TestNotNull(TEXT("The banner meta line exists"), Meta)) { continue; }
        TestTrue(TEXT("The banner is displayed"), ResearchWidgetDisplayed(Banner));
        TestTrue(TEXT("The banner title names the active prerequisite"),
            Title->GetText().ToString().Contains(UTF8_TO_TCHAR(First->Name.c_str())));
        TestTrue(TEXT("The banner title stays large"), Title->GetFont().Size >= 20.f);
        TestTrue(TEXT("The banner meta line names the active goal"),
            Meta->GetText().ToString().Contains(TEXT("Ziel:"))
            && Meta->GetText().ToString().Contains(UTF8_TO_TCHAR(Goal->Name.c_str())));

        FBox2D BannerRect, TitleRect, MetaRect, HeaderRect, PagesRect;
        const bool bBanner = ActualBounds(SlateRoot, Banner, BannerRect, Viewport);
        const bool bTitle = ActualBounds(SlateRoot, Title, TitleRect, Viewport);
        const bool bMeta = ActualBounds(SlateRoot, Meta, MetaRect, Viewport);
        TestTrue(TEXT("The banner has arranged bounds"), bBanner);
        TestTrue(TEXT("The banner title has arranged bounds"), bTitle);
        TestTrue(TEXT("The banner meta line has arranged bounds"), bMeta);
        if (bBanner && bTitle && bMeta)
        {
            TestTrue(TEXT("The banner stays fully inside the viewport"),
                BoxInside(BannerRect, FBox2D(FVector2D::ZeroVector, Viewport)));
            TestTrue(TEXT("The banner is centered at the top of the workspace"),
                FMath::Abs(BannerRect.GetCenter().X - Viewport.X * .5) <= 2.
                && BannerRect.Min.Y >= 0. && BannerRect.Max.Y <= 160.);
            TestTrue(TEXT("The banner title stays centered without text overflow"),
                FMath::Abs(TitleRect.GetCenter().X - Viewport.X * .5) <= 2.
                && BoxInside(TitleRect, BannerRect) && BoxInside(TitleRect, FBox2D(FVector2D::ZeroVector, Viewport))
                && TextInsideBounds(Title, TitleRect));
            TestTrue(TEXT("The banner meta line stays centered without text overflow"),
                FMath::Abs(MetaRect.GetCenter().X - Viewport.X * .5) <= 2.
                && BoxInside(MetaRect, BannerRect) && BoxInside(MetaRect, FBox2D(FVector2D::ZeroVector, Viewport))
                && TextInsideBounds(Meta, MetaRect));
            TestTrue(TEXT("The title and meta lines do not overlap each other"), MetaRect.Min.Y >= TitleRect.Max.Y - 1.);
            if (ActualBounds(SlateRoot, Shell->WidgetTree->FindWidget(TEXT("ShellHeader")), HeaderRect, Viewport)
                && ActualBounds(SlateRoot, Shell->WidgetTree->FindWidget(TEXT("ShellPages")), PagesRect, Viewport))
            {
                TestTrue(TEXT("The banner sits below the header without overlap"), BannerRect.Min.Y >= HeaderRect.Max.Y - 1.);
                TestTrue(TEXT("The banner stays above the workspace pages without overlap"), BannerRect.Max.Y <= PagesRect.Min.Y + 1.);
            }
        }

        auto* SelectedGoalButton = FindResearchGoalButton(Shell, Goal->Id);
        auto* SelectedGoalLabel = ResearchActionLabel(SelectedGoalButton);
        if (TestNotNull(TEXT("The selected goal keeps its removable action"), SelectedGoalButton)
            && TestNotNull(TEXT("The selected goal action has a real text label"), SelectedGoalLabel))
        {
            TestEqual(TEXT("The selected goal action shows its complete label"),
                SelectedGoalLabel->GetText().ToString(), FString(TEXT("Forschungsziel entfernen")));
            FBox2D SelectedButtonRect, SelectedLabelRect;
            if (TestTrue(TEXT("The selected goal action has arranged bounds"),
                ActualBounds(SlateRoot, SelectedGoalButton, SelectedButtonRect, Viewport))
                && TestTrue(TEXT("The selected goal label has arranged bounds"),
                    ActualBounds(SlateRoot, SelectedGoalLabel, SelectedLabelRect, Viewport)))
            {
                TestTrue(TEXT("The remove-goal label fits without ellipsis"),
                    BoxInside(SelectedLabelRect, SelectedButtonRect) && TextInsideBounds(SelectedGoalLabel, SelectedLabelRect));
            }
            SelectedGoalButton->OnClicked.Broadcast();
            Shell->Refresh();
            Shell->NativeTick(Geometry, .016f);
            TestEqual(TEXT("Removing the goal clears the authoritative goal before the next size"),
                Session->GetCampaign()->FindEmpire(0)->ResearchGoalTechId, 0);
        }
    }
    return true;
}

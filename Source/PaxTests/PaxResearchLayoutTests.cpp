#include "Misc/AutomationTest.h"
#include "UObject/Package.h"
#include "Engine/GameInstance.h"
#include "Blueprint/WidgetTree.h"
#include "Components/ComboBoxString.h"
#include "Components/EditableTextBox.h"
#include "Components/Image.h"
#include "Components/ScrollBox.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Layout/ArrangedChildren.h"
#include "Layout/Geometry.h"
#include "Widgets/SWidget.h"
#include "PaxAppShellWidget.h"
#include "PaxCampaignSubsystem.h"
#include "PaxResearchGraphWidget.h"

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

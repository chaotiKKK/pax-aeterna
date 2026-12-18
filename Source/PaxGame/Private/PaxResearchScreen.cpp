#include "PaxHullPanel.h"
#include "PaxAppShellWidget.h"
#include "PaxCatalogPresentation.h"
#include "PaxCampaignSubsystem.h"
#include "PaxShellActionButton.h"
#include "PaxAstrolabeWidget.h"
#include "PaxUiTheme.h"
#include "PaxChoiceRowWidget.h"
#include "PaxResearchGraphWidget.h"
#include "PaxTextBlock.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/ButtonSlot.h"
#include "Components/ComboBoxString.h"
#include "Components/EditableTextBox.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/Image.h"
#include "Components/ProgressBar.h"
#include "Components/ScrollBox.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Components/WidgetSwitcher.h"
#include "Components/WrapBox.h"
#include "Components/WrapBoxSlot.h"
#include <algorithm>

namespace
{
    FString Ui(const std::string& Value) { return UTF8_TO_TCHAR(Value.c_str()); }
    const TCHAR* StatusName(EPaxResearchViewStatus Status)
    {
        switch (Status)
        {
        case EPaxResearchViewStatus::Available:return TEXT("Bereit");
        case EPaxResearchViewStatus::Locked:return TEXT("Gesperrt");
        case EPaxResearchViewStatus::Active:return TEXT("Aktiv");
        case EPaxResearchViewStatus::Paused:return TEXT("Unterbrochen");
        case EPaxResearchViewStatus::Complete:return TEXT("Erforscht");
        default:return TEXT("Alle Zustände");
        }
    }
    uint64 StructuralSignature(const FPaxCampaign& Domain,int32 EmpireId)
    {
        uint64 Result=1469598103934665603ull;
        auto Add=[&Result](uint64 Value){Result^=Value;Result*=1099511628211ull;};
        Add(static_cast<uint64>(EmpireId)); Add(Domain.GetState().Setup.bExpandedCatalog);
        if (const auto* Empire=Domain.FindEmpire(EmpireId))
        {
            Add(Empire->ResearchTechId);Add(Empire->ResearchGoalTechId);Add(Domain.IsResearchPaused(EmpireId));
            for (int32 Id:Empire->CompletedTechIds) {Add(Id);}
        }
        return Result;
    }
}

void UPaxAppShellWidget::BuildResearch()
{
    auto* Body=Bodies[EPaxAppScreen::Research].Get();
    const auto* Domain=Campaign?Campaign->GetCampaign():nullptr;
    if (!Body||!Domain) {return;}
    Body->ClearChildren();
    ResearchList=nullptr;ResearchDetails=nullptr;ResearchProgress=nullptr;ResearchRate=nullptr;ResearchEta=nullptr;
    ResearchViews=nullptr;ResearchGraph=nullptr;ResearchGraphTab=nullptr;ResearchListTab=nullptr;ResearchProgressBar=nullptr;
    ResearchStart=nullptr;ResearchControl=nullptr;ResearchGoal=nullptr;ResearchSearch=nullptr;
    ResearchCategoryChoice=nullptr;ResearchLineChoice=nullptr;ResearchStatusChoice=nullptr;
    ResearchCategoryButtons.Reset();
    ResearchProjectButtons.Reset();ResearchCostText=nullptr;
    bResearchExpanded=Domain->GetState().Setup.bExpandedCatalog;
    bResearchBuilt=true;
    const int32 EmpireId=Campaign->GetPlayerEmpireId();
    Heading(Body,TEXT("Forschung"),bResearchExpanded?FString::Printf(TEXT("%d Projekte · %d Forschungslinien"),static_cast<int32>(FPaxResearchCatalog::Technologies().size()),static_cast<int32>(FPaxResearchCatalog::Lines().size())):TEXT("Forschungsprogramm dieses ursprünglichen Spielstands."));
    if (!bResearchExpanded)
    {
        ResearchProgress=Text(Body,TEXT(""),18);
        auto* Row=Columns(Body);
        UVerticalBox* Lists[]={Column(Row),Column(Row),Column(Row)};
        int32 Index=0;
        for (const auto& Tech:FPaxCampaignCatalog::Technologies())
        {
            if (Tech.Id>=1000) {continue;}
            auto* List=Lists[Index++%3];
            Text(List,Ui(Tech.Name),22);Text(List,CatalogDisplayDescription(Tech),16,true);
            Text(List,FString::Printf(TEXT("Forschungsbedarf: %d FP"),Tech.ResearchCost),14,true);
            for (int32 Id:Tech.Prerequisites) {Text(List,TechRequirement(Id),14,true);}
            const auto Result=Domain->CanResearch(EmpireId,Tech.Id);
            Button(List,Domain->HasTech(EmpireId,Tech.Id)?TEXT("Erforscht"):TEXT("Forschung beginnen"),TEXT("Research"),Tech.Id,0,NAME_None,Result.Ok(),Availability(Result));
        }
        ResearchSignature=StructuralSignature(*Domain,EmpireId);
        RefreshResearchProgress();return;
    }
    auto* FilterBar=WidgetTree->ConstructWidget<UWrapBox>(UWrapBox::StaticClass(),TEXT("ResearchFilterToolbar"));
    FilterBar->SetInnerSlotPadding(FVector2D(6.,4.));
    Body->AddChildToVerticalBox(FilterBar)->SetPadding(FMargin(0,0,0,6));
    auto Field=[this,FilterBar](const FString& Name,float Width)
    {auto* Column=WidgetTree->ConstructWidget<UVerticalBox>();auto* Size=WidgetTree->ConstructWidget<USizeBox>();Size->SetWidthOverride(Width);Size->SetContent(Column);FilterBar->AddChildToWrapBox(Size);Text(Column,Name,11,true);return Column;};
    auto* SearchField=Field(TEXT("Suche"),226);
    ResearchSearch=Input(SearchField,Ui(ResearchFilter.Query),TEXT("Projekt oder Quell-ID"),TEXT("ResearchSearch"));ResearchSearch->OnTextChanged.AddDynamic(this,&UPaxAppShellWidget::HandleResearchSearchChanged);
    auto* CategoryField=Field(TEXT("Bereich"),250);
    ResearchCategoryChoice=WidgetTree->ConstructWidget<UComboBoxString>(UComboBoxString::StaticClass(),TEXT("ResearchCategoryChoice"));StyleChoice(ResearchCategoryChoice);
    ResearchCategoryChoice->OnGenerateWidgetEvent.BindDynamic(this,&UPaxAppShellWidget::CreateResearchCategoryEntry);ResearchCategoryChoice->AddOption(TEXT("Alle Bereiche"));
    for(const auto& Category:FPaxResearchCatalog::Categories()){ResearchCategoryChoice->AddOption(Ui(Category.Name));}
    ResearchCategoryChoice->SetMaxListHeight(360);CategoryField->AddChildToVerticalBox(ResearchCategoryChoice);ResearchCategoryChoice->OnSelectionChanged.AddDynamic(this,&UPaxAppShellWidget::HandleResearchCategoryChanged);
    auto* LineField=Field(TEXT("Forschungslinie"),240);
    ResearchLineChoice=WidgetTree->ConstructWidget<UComboBoxString>();StyleChoice(ResearchLineChoice);ResearchLineChoice->OnGenerateWidgetEvent.BindDynamic(this,&UPaxAppShellWidget::CreateResearchCategoryEntry);LineField->AddChildToVerticalBox(ResearchLineChoice);ResearchLineChoice->OnSelectionChanged.AddDynamic(this,&UPaxAppShellWidget::HandleResearchLineChanged);
    auto* StatusField=Field(TEXT("Zustand"),180);
    ResearchStatusChoice=WidgetTree->ConstructWidget<UComboBoxString>();StyleChoice(ResearchStatusChoice);ResearchStatusChoice->OnGenerateWidgetEvent.BindDynamic(this,&UPaxAppShellWidget::CreateResearchCategoryEntry);
    for(int32 Index=0;Index<=static_cast<int32>(EPaxResearchViewStatus::Complete);++Index){ResearchStatusChoice->AddOption(StatusName(static_cast<EPaxResearchViewStatus>(Index)));}
    ResearchStatusChoice->SetSelectedIndex(static_cast<int32>(ResearchFilter.Status));StatusField->AddChildToVerticalBox(ResearchStatusChoice);ResearchStatusChoice->OnSelectionChanged.AddDynamic(this,&UPaxAppShellWidget::HandleResearchStatusChanged);
    auto* Actions = WidgetTree->ConstructWidget<UHorizontalBox>();
    Body->AddChildToVerticalBox(Actions)->SetPadding(FMargin(0, 0, 0, 2));
    const auto Tool = [this, Actions](const TCHAR* Label, FName Action, int32 Id, const TCHAR* Hint)
    {
        auto* Control = Button(nullptr, Label, Action, Id);
        FPaxUiTheme::SetToolTipText(Control, FText::FromString(Hint));
        if (auto* Caption = Cast<UTextBlock>(Control->GetContent()))
        {
            Caption->SetJustification(ETextJustify::Center);
            if (auto* Slot = Cast<UButtonSlot>(Caption->Slot)) { Slot->SetPadding(FMargin(10, 4)); }
        }
        Actions->AddChildToHorizontalBox(Control->GetParent())->SetPadding(FMargin(0, 0, 4, 0));
        return Control;
    };
    ResearchGraphTab = Tool(TEXT("Tech-Tree"), TEXT("ResearchGraphView"), 0, TEXT("Alle Projekte und ihre direkten Abhängigkeiten"));
    ResearchListTab = Tool(TEXT("Projektliste"), TEXT("ResearchGraphView"), 1, TEXT("Gefilterte Projekte in einer durchsuchbaren Liste"));
    FPaxUiTheme::ApplyButton(ResearchGraphTab, EPaxUiTone::Navigation, true);
    Tool(TEXT("Gesamt"), TEXT("ResearchGraphFocus"), 0, TEXT("Den vollständigen Forschungsbaum einpassen"));
    Tool(TEXT("Zum Projekt"), TEXT("ResearchGraphFocus"), 1, TEXT("Zum ausgewählten Projekt springen"));
    Tool(TEXT("−"), TEXT("ResearchGraphZoom"), -1, TEXT("Forschungsbaum verkleinern"));
    Tool(TEXT("+"), TEXT("ResearchGraphZoom"), 1, TEXT("Forschungsbaum vergrößern"));
    ResearchCount = Text(nullptr, TEXT(""), 12, true);
    ResearchCount->SetAutoWrapText(false);
    ResearchCount->SetTextOverflowPolicy(ETextOverflowPolicy::Ellipsis);
    auto* CountSlot = Actions->AddChildToHorizontalBox(ResearchCount);
    CountSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
    CountSlot->SetHorizontalAlignment(HAlign_Right);
    CountSlot->SetVerticalAlignment(VAlign_Center);

    auto* Row = Columns(Body);
    auto* Explorer = WidgetTree->ConstructWidget<UVerticalBox>();
    auto* ExplorerSlot = Row->AddChildToHorizontalBox(Explorer);
    ExplorerSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
    ExplorerSlot->SetPadding(FMargin(6, 0, 0, 0));
    auto* LegendSurface = WidgetTree->ConstructWidget<UPaxHullPanel>();
    FPaxUiTheme::ApplyPanel(LegendSurface,true);
    LegendSurface->SetPadding(FMargin(8, 4));
    Explorer->AddChildToVerticalBox(LegendSurface)->SetPadding(FMargin(0, 0, 0, 4));
    auto* Legend = WidgetTree->ConstructWidget<UHorizontalBox>();
    LegendSurface->SetContent(Legend);
    const auto Key = [this, Legend](const TCHAR* Caption, const FLinearColor& Color)
    {
        auto* Label = Text(nullptr, Caption, 11);
        Label->SetAutoWrapText(false);
        Label->SetColorAndOpacity(FSlateColor(Color));
        Legend->AddChildToHorizontalBox(Label)->SetPadding(FMargin(0, 0, 14, 0));
    };
    Key(TEXT("Voraussetzung →"), FPaxUiTheme::Amber());
    Key(TEXT("→ Folgeprojekt"), FPaxUiTheme::Cyan());
#if PLATFORM_ANDROID || PLATFORM_IOS
    Key(TEXT("Ziehen · Zweifinger-Zoom"), FPaxUiTheme::Secondary());
#else
    Key(TEXT("Ziehen · Mausrad zum Zoomen"), FPaxUiTheme::Secondary());
#endif

    ResearchViews = WidgetTree->ConstructWidget<UWidgetSwitcher>();
    Explorer->AddChildToVerticalBox(ResearchViews)->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
    ResearchGraph = WidgetTree->ConstructWidget<UPaxResearchGraphWidget>(UPaxResearchGraphWidget::StaticClass(), TEXT("ResearchTechTree"));
    ResearchGraph->OnProjectSelected.BindUObject(this, &UPaxAppShellWidget::SelectResearchProject);
    ResearchViews->AddChild(ResearchGraph);

    auto* ListPanel = WidgetTree->ConstructWidget<UPaxHullPanel>();
    FPaxUiTheme::ApplyPanel(ListPanel);
    auto* ListScroll = WidgetTree->ConstructWidget<UScrollBox>();
    ListScroll->SetConsumeMouseWheel(EConsumeMouseWheel::WhenScrollingPossible);
    ResearchList = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("ResearchProjectList"));
    ListScroll->AddChild(ResearchList);
    ListPanel->SetContent(ListScroll);
    ResearchViews->AddChild(ListPanel);
    ResearchViews->SetActiveWidgetIndex(0);
    ResearchDetails = Column(Row, bCompactViewport ? 318.f : 370.f);
    RefreshResearchList();
    ResearchGraph->FocusProject(SelectedResearchId);
}

UWidget* UPaxAppShellWidget::CreateResearchCategoryEntry(FString Item)
{
    auto* Row=CreateWidget<UPaxChoiceRowWidget>(this,UPaxChoiceRowWidget::StaticClass());
    if(Row){Row->Configure(Item,true);}
    return Row;
}

void UPaxAppShellWidget::RefreshResearch()
{
    const auto* Domain=Campaign?Campaign->GetCampaign():nullptr;
    if (!Domain) {return;}
    if (!bResearchBuilt||bResearchExpanded!=Domain->GetState().Setup.bExpandedCatalog) {BuildResearch();return;}
    const uint64 Signature=StructuralSignature(*Domain,Campaign->GetPlayerEmpireId());
    if (Signature!=ResearchSignature)
    {
        if (bResearchExpanded) {RefreshResearchList();}
        else {BuildResearch();}
    }
    RefreshResearchProgress();
}

void UPaxAppShellWidget::RefreshResearchList()
{
    const auto* Domain=Campaign?Campaign->GetCampaign():nullptr;
    if (!Domain||!ResearchList||!ResearchDetails) {return;}
    const int32 EmpireId=Campaign->GetPlayerEmpireId();
    const auto* Empire=Domain->FindEmpire(EmpireId);
    ResearchSignature=StructuralSignature(*Domain,EmpireId);
    ResearchStates.clear();
    for (const auto& Tech:FPaxResearchCatalog::Technologies())
    {
        EPaxResearchViewStatus Status=EPaxResearchViewStatus::Locked;
        if (Domain->HasTech(EmpireId,Tech.Id)) {Status=EPaxResearchViewStatus::Complete;}
        else if (Empire&&Empire->ResearchTechId==Tech.Id) {Status=Domain->IsResearchPaused(EmpireId)?EPaxResearchViewStatus::Paused:EPaxResearchViewStatus::Active;}
        else if (Domain->GetResearchWork(EmpireId,Tech.Id)>0) {Status=EPaxResearchViewStatus::Paused;}
        else if (Domain->CanResearch(EmpireId,Tech.Id).Ok()) {Status=EPaxResearchViewStatus::Available;}
        ResearchStates.push_back({Tech.Id,Status});
    }
    bUpdatingResearchControls=true;
    FString SelectedCategory=TEXT("Alle Bereiche");
    for (const auto& Category:FPaxResearchCatalog::Categories())
    {
        if (Category.Id==ResearchFilter.CategoryId) {SelectedCategory=Ui(Category.Name);break;}
    }
    ResearchCategoryChoice->SetSelectedOption(SelectedCategory);
    ResearchLineChoice->ClearOptions();ResearchLineChoice->AddOption(TEXT("Alle Linien"));
    FString SelectedLine=TEXT("Alle Linien");
    for (const auto& Line:FPaxResearchCatalog::Lines())
    {
        if (ResearchFilter.CategoryId&&Line.CategoryId!=ResearchFilter.CategoryId) {continue;}
        ResearchLineChoice->AddOption(Ui(Line.Name));
        if (ResearchFilter.LineId==Line.Id) {SelectedLine=Ui(Line.Name);}
    }
    ResearchLineChoice->SetSelectedOption(SelectedLine);
    ResearchStatusChoice->SetSelectedIndex(static_cast<int32>(ResearchFilter.Status));
    bUpdatingResearchControls=false;
    for (const auto& Pair:ResearchCategoryButtons) {FPaxUiTheme::ApplyButton(Pair.Value.Get(),EPaxUiTone::Navigation,Pair.Key==ResearchFilter.CategoryId);}
    ResearchVisibleIds=FPaxResearchViewModel::Filter(FPaxResearchCatalog::Technologies(),ResearchStates,ResearchFilter);
    const int32 PreviousSelection = SelectedResearchId;
    if (!SelectedResearchId&&Empire&&Empire->ResearchTechId) {SelectedResearchId=Empire->ResearchTechId;}
    SelectedResearchId=FPaxResearchViewModel::SelectVisible(ResearchVisibleIds,SelectedResearchId);
    ResearchCount->SetText(FText::FromString(FString::Printf(TEXT("%d von %d Projekten"),static_cast<int32>(ResearchVisibleIds.size()),static_cast<int32>(FPaxResearchCatalog::Technologies().size()))));
    ResearchList->ClearChildren();
    ResearchProjectButtons.Reset();
    for (int32 Id:ResearchVisibleIds)
    {
        const auto* Tech=FPaxResearchCatalog::Tech(Id);if (!Tech) {continue;}
        const auto State=std::find_if(ResearchStates.begin(),ResearchStates.end(),[Id](const FPaxResearchViewState& Value){return Value.TechId==Id;});
        const auto Status=State==ResearchStates.end()?EPaxResearchViewStatus::Locked:State->Status;
        auto* Item=Button(ResearchList,FString::Printf(TEXT("%s  ·  %s"),*Ui(Tech->Name),StatusName(Status)),TEXT("ResearchSelect"),Id);
        ResearchProjectButtons.Add(Id,Item);
        FPaxUiTheme::ApplyButton(Item,EPaxUiTone::Navigation,Id==SelectedResearchId);
        FPaxUiTheme::SetToolTipText(Item, FText::FromString(FString::Printf(TEXT("%s\nStufe %d · %d FP\n%s"),*Ui(Tech->Name),Tech->Tier,Tech->CostFP,*Ui(Tech->Key))));
    }
    if (ResearchVisibleIds.empty()) {Text(ResearchList,TEXT("Keine Projekte für diese Filter. Suchtext oder Bereich ändern."),16,true);}
    RefreshResearchGraph();
    if (ResearchGraph && SelectedResearchId && SelectedResearchId != PreviousSelection) { ResearchGraph->FocusProject(SelectedResearchId); }
    RefreshResearchDetails();
}

void UPaxAppShellWidget::RefreshResearchGraph()
{
    if (ResearchGraph) { ResearchGraph->UpdateProjects(ResearchStates, ResearchVisibleIds, SelectedResearchId); }
}

void UPaxAppShellWidget::SelectResearchProject(int32 TechId)
{
    if (!FPaxResearchCatalog::Tech(TechId) || SelectedResearchId == TechId) { return; }
    if (std::find(ResearchVisibleIds.begin(), ResearchVisibleIds.end(), TechId) == ResearchVisibleIds.end())
    {
        SelectResearch(TechId);
        return;
    }
    SelectedResearchId = TechId;
    for (const auto& Pair : ResearchProjectButtons)
    {
        FPaxUiTheme::ApplyButton(Pair.Value.Get(), EPaxUiTone::Navigation, Pair.Key == SelectedResearchId);
    }
    RefreshResearchGraph();
    RefreshResearchDetails();
}

void UPaxAppShellWidget::RefreshResearchDetails()
{
    if (!ResearchDetails) {return;}
    ResearchDetails->ClearChildren();ResearchRate=nullptr;ResearchCostText=nullptr;ResearchProgress=nullptr;ResearchProgressBar=nullptr;ResearchEta=nullptr;ResearchStart=nullptr;ResearchControl=nullptr;ResearchGoal=nullptr;
    const auto* Domain=Campaign?Campaign->GetCampaign():nullptr;
    const auto* Tech=FPaxResearchCatalog::Tech(SelectedResearchId);
    if (!Domain||!Tech) {Text(ResearchDetails,TEXT("Wähle ein Projekt im Tech-Tree oder ändere die Filter."),18,true);return;}
    auto* ProjectHeading=WidgetTree->ConstructWidget<UHorizontalBox>();
    ResearchDetails->AddChildToVerticalBox(ProjectHeading)->SetPadding(FMargin(0,0,0,12));
    auto* SymbolSize=WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass(),TEXT("ResearchIconFrame"));
    SymbolSize->SetWidthOverride(80);SymbolSize->SetHeightOverride(80);
    FSlateBrush SymbolBrush;
    if (FPaxUiTheme::TryArt(TEXT("T_ResearchAtlas"),SymbolBrush,Tech->Id-1000,32))
    {
        auto* Icon=WidgetTree->ConstructWidget<UImage>(UImage::StaticClass(),TEXT("ResearchProjectIcon"));
        SymbolBrush.ImageSize=FVector2D(96,96);Icon->SetBrush(SymbolBrush);
        Icon->SetVisibility(ESlateVisibility::HitTestInvisible);SymbolSize->SetContent(Icon);
    }
    else {auto* Symbol=WidgetTree->ConstructWidget<UPaxAstrolabeWidget>();Symbol->SetMotif(Tech->Id);SymbolSize->SetContent(Symbol);}
    auto* SymbolLayout=ProjectHeading->AddChildToHorizontalBox(SymbolSize);
    SymbolLayout->SetPadding(FMargin(0,0,16,0));SymbolLayout->SetVerticalAlignment(VAlign_Top);
    auto* TitleColumn=WidgetTree->ConstructWidget<UVerticalBox>();
    ProjectHeading->AddChildToHorizontalBox(TitleColumn)->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
    const auto& Lines = FPaxResearchCatalog::Lines();
    const auto Line = std::find_if(Lines.begin(), Lines.end(), [&](const auto& Definition) { return Definition.Id == Tech->LineId; });
    if (Line != Lines.end())
    {
        Text(TitleColumn, Ui(Line->Name), 13, true)->SetWrappingPolicy(ETextWrappingPolicy::AllowPerCharacterWrapping);
    }
    auto* ProjectTitle = WidgetTree->ConstructWidget<UPaxTextBlock>(UPaxTextBlock::StaticClass(), TEXT("ResearchProjectTitle"));
    FPaxUiTheme::ApplyText(ProjectTitle, 21, false, true);
    ProjectTitle->SetFont(FPaxUiTheme::Font(18,true,true));
    ProjectTitle->SetText(FText::FromString(Ui(Tech->Name)));
    ProjectTitle->SetWrappingPolicy(ETextWrappingPolicy::AllowPerCharacterWrapping);
    ProjectTitle->SetAutoWrapText(false);
    ProjectTitle->SetWrapTextAt(0.f);
    ProjectTitle->SetTextOverflowPolicy(ETextOverflowPolicy::Ellipsis);
    FPaxUiTheme::SetToolTipText(ProjectTitle, FText::FromString(Ui(Tech->Name)));
    ResearchDetails->AddChildToVerticalBox(ProjectTitle)->SetPadding(FMargin(0, 0, 0, 5));
    auto* Description = Text(ResearchDetails, CatalogDisplayDescription(*Tech), 16, true);
    Description->SetWrappingPolicy(ETextWrappingPolicy::AllowPerCharacterWrapping);
    Description->SetAutoWrapText(false);
    Description->SetWrapTextAt(bCompactViewport ? 260.f : 310.f);
    if (!Tech->RaceKey.empty()) {Text(ResearchDetails,TEXT("Schiffsstil: ")+Ui(Tech->RaceKey),14,true);}
    ResearchCostText=Text(ResearchDetails,TEXT(""),18);
    FPaxUiTheme::ApplyMetric(ResearchCostText, EPaxUiMetric::Research, 18);
    ResearchRate=Text(ResearchDetails,TEXT(""),16,true);
    ResearchProgress=Text(ResearchDetails,TEXT(""),16);
    ResearchProgressBar = WidgetTree->ConstructWidget<UProgressBar>();
    FPaxUiTheme::ApplyProgress(ResearchProgressBar, EPaxUiMetric::Research);
    auto* MeterHeight = WidgetTree->ConstructWidget<USizeBox>();
    MeterHeight->SetHeightOverride(10.f);
    MeterHeight->SetContent(ResearchProgressBar);
    ResearchDetails->AddChildToVerticalBox(MeterHeight)->SetPadding(FMargin(0, 0, 0, 8));
    ResearchEta=Text(ResearchDetails,TEXT(""),14,true);
    ResearchStart=Button(ResearchDetails,TEXT("Forschung beginnen"),TEXT("Research"),Tech->Id,0,TEXT("ResearchStart"));
    ResearchControl=Button(ResearchDetails,TEXT("Forschung pausieren"),TEXT("ResearchControl"),Tech->Id,0,TEXT("ResearchControl"));
    const auto* Empire=Domain->FindEmpire(Campaign->GetPlayerEmpireId());
    const bool bIsGoal=Empire&&Empire->ResearchGoalTechId==Tech->Id;
    if(Empire&&Empire->ResearchGoalTechId)
    {
        const auto* GoalTech=FPaxResearchCatalog::Tech(Empire->ResearchGoalTechId);
        const auto GoalPath=Domain->GetResearchGoalPath(Campaign->GetPlayerEmpireId(),Empire->ResearchGoalTechId);
        if(GoalTech)Text(ResearchDetails,FString::Printf(TEXT("Forschungsziel: %s · %d Schritte offen"),*Ui(GoalTech->Name),static_cast<int32>(GoalPath.size())),14,true)->SetColorAndOpacity(FSlateColor(FPaxUiTheme::Cyan()));
    }
    ResearchGoal=Button(ResearchDetails,bIsGoal?TEXT("Forschungsziel entfernen"):TEXT("Als Forschungsziel setzen"),TEXT("ResearchGoal"),Tech->Id,0,TEXT("ResearchGoal"));
    ResearchGoal->SetIsEnabled(Domain->CanResearchGoal(Campaign->GetPlayerEmpireId(),bIsGoal?0:Tech->Id).Ok()&&!Campaign->IsCommandPending());
    // Planning aid: show the complete route and duration before the goal is set,
    // and suggest a few cheap reachable starting goals while none is active.
    const int32 PlayerId=Campaign->GetPlayerEmpireId();
    const bool bEnglish=FPaxLocalization::CurrentLanguage()==1;
    if (!bIsGoal && !Domain->HasTech(PlayerId,Tech->Id))
    {
        const auto PreviewPath=Domain->GetResearchGoalPath(PlayerId,Tech->Id);
        if (!PreviewPath.empty())
        {
            int64 RemainingWork=0;
            for (int32 PathId:PreviewPath)
            {
                const int64 Cost=static_cast<int64>(Domain->GetResearchCostFP(PlayerId,PathId))*24000;
                RemainingWork+=FMath::Max<int64>(0,Cost-Domain->GetResearchWork(PlayerId,PathId));
            }
            const int64 RatePerMinute=Domain->GetResearchRateFPPerMinute(PlayerId);
            FString Preview;
            if (RatePerMinute>0&&RemainingWork>0)
            {
                const int64 GameSeconds=FMath::CeilToInt64(static_cast<double>(RemainingWork)*60.0/(static_cast<double>(RatePerMinute)*240.0));
                Preview=bEnglish
                    ?FString::Printf(TEXT("Route to goal: %d projects · about %lld:%02lld game time"),static_cast<int32>(PreviewPath.size()),GameSeconds/60,GameSeconds%60)
                    :FString::Printf(TEXT("Weg zum Ziel: %d Projekte · ca. %lld:%02lld Spielzeit"),static_cast<int32>(PreviewPath.size()),GameSeconds/60,GameSeconds%60);
            }
            else
            {
                Preview=bEnglish
                    ?FString::Printf(TEXT("Route to goal: %d projects"),static_cast<int32>(PreviewPath.size()))
                    :FString::Printf(TEXT("Weg zum Ziel: %d Projekte"),static_cast<int32>(PreviewPath.size()));
            }
            Text(ResearchDetails,Preview,13,true)->SetColorAndOpacity(FSlateColor(FPaxUiTheme::Cyan()));
            FString Steps=bEnglish?TEXT("Steps: "):TEXT("Schritte: ");
            for (int32 Index=0;Index<PreviewPath.size()&&Index<3;++Index)
            {
                if (Index) { Steps+=TEXT(" → "); }
                if (const auto* StepTech=FPaxResearchCatalog::Tech(PreviewPath[Index])) { Steps+=Ui(StepTech->Name); }
            }
            if (PreviewPath.size()>3) { Steps+=bEnglish?TEXT(" → …"):TEXT(" → …"); }
            Text(ResearchDetails,Steps,12,true)->SetColorAndOpacity(FSlateColor(FPaxUiTheme::Secondary()));
        }
    }
    if (Empire&&Empire->ResearchGoalTechId==0)
    {
        struct FGoalPick { int32 Id=0; int32 Steps=0; };
        TArray<FGoalPick> Candidates;
        for (const auto& Candidate:FPaxResearchCatalog::Technologies())
        {
            if (Candidate.Id<1000||Domain->HasTech(PlayerId,Candidate.Id)) { continue; }
            if (!Domain->CanResearchGoal(PlayerId,Candidate.Id).Ok()) { continue; }
            const auto CandidatePath=Domain->GetResearchGoalPath(PlayerId,Candidate.Id);
            if (CandidatePath.empty()||CandidatePath.size()>4) { continue; }
            Candidates.Add({Candidate.Id,static_cast<int32>(CandidatePath.size())});
        }
        Candidates.Sort([](const FGoalPick& A,const FGoalPick& B)
        {
            if (A.Steps!=B.Steps) { return A.Steps<B.Steps; }
            const auto* TA=FPaxResearchCatalog::Tech(A.Id); const auto* TB=FPaxResearchCatalog::Tech(B.Id);
            if (TA&&TB&&TA->CostFP!=TB->CostFP) { return TA->CostFP<TB->CostFP; }
            return A.Id<B.Id;
        });
        TArray<FGoalPick> Picked; TSet<int32> UsedLines;
        for (const auto& Candidate:Candidates)
        {
            const auto* T=FPaxResearchCatalog::Tech(Candidate.Id); if (!T||UsedLines.Contains(T->LineId)) { continue; }
            UsedLines.Add(T->LineId); Picked.Add(Candidate); if (Picked.Num()>=3) { break; }
        }
        for (const auto& Candidate:Candidates)
        {
            if (Picked.Num()>=3) { break; }
            if (!Picked.ContainsByPredicate([&Candidate](const FGoalPick& P){return P.Id==Candidate.Id;})) { Picked.Add(Candidate); }
        }
        if (!Picked.IsEmpty())
        {
            Text(ResearchDetails,TEXT("Empfohlene Startziele"),14,true)->SetColorAndOpacity(FSlateColor(FPaxUiTheme::Amber()));
            for (const auto& Pick:Picked)
            {
                const auto* T=FPaxResearchCatalog::Tech(Pick.Id); if (!T) { continue; }
                const FString Label=bEnglish
                    ?FString::Printf(TEXT("%s · %d %s"),*Ui(T->Name),Pick.Steps,Pick.Steps==1?TEXT("step"):TEXT("steps"))
                    :FString::Printf(TEXT("%s · %d %s"),*Ui(T->Name),Pick.Steps,Pick.Steps==1?TEXT("Schritt"):TEXT("Schritte"));
                auto* Suggestion=Button(ResearchDetails,Label,TEXT("ResearchGoal"),Pick.Id,0);
                FPaxUiTheme::ApplyButton(Suggestion,EPaxUiTone::Action);
                FPaxUiTheme::SetToolTipText(Suggestion,FText::FromString(bEnglish?TEXT("Set as research goal and work through the path automatically"):TEXT("Als Forschungsziel setzen und den Weg automatisch abarbeiten")));
            }
        }
    }
    bool bHasShownEffect = false;
    for (const auto& Value:Tech->Stats)
    {
        if (!ShowCatalogStat(Value.StatId)) {continue;}
        const auto* Stat=FPaxResearchCatalog::Stat(Value.StatId);if (!Stat) {continue;}
        if (!bHasShownEffect)
        {
            Text(ResearchDetails,TEXT("Wirkung"),20);
            bHasShownEffect = true;
        }
        const FString Amount=Stat->Kind==EPaxResearchStatKind::Flag?(Value.Value?TEXT("Freigeschaltet"):TEXT("Aus"))
            :FString::Printf(TEXT("%lld%s"),static_cast<long long>(Value.Value),Stat->Kind==EPaxResearchStatKind::Percent?TEXT(" %"):TEXT(""));
        Text(ResearchDetails,Ui(Stat->Name)+TEXT(": ")+Amount,16,true);
    }
    Text(ResearchDetails,TEXT("Voraussetzungen"),20)->SetColorAndOpacity(FSlateColor(FPaxUiTheme::Amber()));
    if (Tech->Prerequisites.empty()) {Text(ResearchDetails,TEXT("Grundlagenprojekt · keine Voraussetzungen"),14,true);}
    for (int32 Id:Tech->Prerequisites)
    {
        const auto* Prereq=FPaxResearchCatalog::Tech(Id);if (!Prereq) {continue;}
        Button(ResearchDetails,(Domain->HasTech(Campaign->GetPlayerEmpireId(),Id)?TEXT("✓ "):TEXT("→ "))+Ui(Prereq->Name),TEXT("ResearchPrerequisite"),Id);
    }
    Text(ResearchDetails, TEXT("Direkte Folgeprojekte"), 20)->SetColorAndOpacity(FSlateColor(FPaxUiTheme::Cyan()));
    int32 FollowUps = 0;
    for (const auto& Candidate : FPaxResearchCatalog::Technologies())
    {
        if (std::find(Candidate.Prerequisites.begin(), Candidate.Prerequisites.end(), Tech->Id) != Candidate.Prerequisites.end())
        {
            ++FollowUps;
            Button(ResearchDetails, TEXT("→ ") + Ui(Candidate.Name), TEXT("ResearchPrerequisite"), Candidate.Id);
        }
    }
    if (!FollowUps) { Text(ResearchDetails, TEXT("Keine direkten Folgeprojekte."), 14, true); }
    Text(ResearchDetails,TEXT("Schaltet frei"),20);
    int32 Unlocks=0;
    for (const auto& Building:FPaxResearchCatalog::Buildings())
    {
        if (Building.RequiredTechId!=Tech->Id) {continue;}++Unlocks;
        const TCHAR* Scope=Building.Scope==EPaxResearchBuildingScope::Planet?TEXT("Planet"):Building.Scope==EPaxResearchBuildingScope::Orbital?TEXT("Orbit"):TEXT("System");
        Button(ResearchDetails,FString(Scope)+TEXT(" · ")+CatalogDisplayName(Building),TEXT("ResearchBuilding"),Building.Id);
        const FString BuildingEffects=BuildingEffectText(Building);
        if(!BuildingEffects.IsEmpty()){Text(ResearchDetails,BuildingEffects,12,true)->SetColorAndOpacity(FSlateColor(FPaxUiTheme::Secondary()));}
    }
    for (const auto& Hull:FPaxResearchCatalog::Hulls())
    {
        if (Hull.RequiredTechId!=Tech->Id||(!Hull.RaceKey.empty()&&Hull.RaceKey!=Domain->GetEmpireRaceKey(Campaign->GetPlayerEmpireId()))) {continue;}++Unlocks;
        Button(ResearchDetails,TEXT("Rumpf · ")+CatalogDisplayName(Hull),TEXT("ResearchHull"),Hull.Id);
    }
    for (const auto& Module:FPaxCampaignCatalog::Modules())
    {
        if (Module.Id<1000||Module.RequiredTechId!=Tech->Id) {continue;}++Unlocks;
        Button(ResearchDetails,TEXT("Modul · ")+Ui(Module.Name),TEXT("ResearchEquipment"),Module.Id);
    }
    for (const auto& Core:FPaxCampaignCatalog::Cores())
    {
        if (Core.Id<1000||Core.RequiredTechId!=Tech->Id) {continue;}++Unlocks;
        Button(ResearchDetails,TEXT("Kern · ")+Ui(Core.Name),TEXT("ResearchEquipment"),Core.Id);
    }
    if (!Unlocks) {Text(ResearchDetails,TEXT("Keine zusätzlichen Bauoptionen."),14,true);}
    RefreshResearchProgress();
}

void UPaxAppShellWidget::RefreshResearchProgress()
{
    const auto* Domain=Campaign?Campaign->GetCampaign():nullptr;if (!Domain) {return;}
    const int32 Player=Campaign->GetPlayerEmpireId();const auto* Empire=Domain->FindEmpire(Player);if (!Empire) {return;}
    if (!bResearchExpanded)
    {
        if (ResearchProgress)
        {
            const auto* Tech=FPaxCampaignCatalog::Tech(Empire->ResearchTechId);
            ResearchProgress->SetText(FText::FromString(Tech?FString::Printf(TEXT("Aktiv: %s · %d / %d FP"),*Ui(Tech->Name),Empire->ResearchProgress,Tech->ResearchCost):TEXT("Kein Forschungsprojekt aktiv.")));
        }
        return;
    }
    for (auto& Project : ResearchStates)
    {
        const int32 Cost = Domain->GetResearchCostFP(Player, Project.TechId);
        Project.ProgressPermille = Domain->HasTech(Player, Project.TechId) ? 1000 : Cost > 0
            ? static_cast<int32>(FMath::Clamp<int64>(Domain->GetResearchWork(Player, Project.TechId) / (24LL * Cost), 0, 1000)) : 0;
        const auto* Item = ResearchProjectButtons.Find(Project.TechId);
        auto* Label = Item && Item->Get() ? Cast<UTextBlock>(Item->Get()->GetContent()) : nullptr;
        const auto* Definition = FPaxResearchCatalog::Tech(Project.TechId);
        if (Label && Definition)
        {
            const bool Running = Project.Status == EPaxResearchViewStatus::Active || Project.Status == EPaxResearchViewStatus::Paused;
            const FString Caption = Running
                ? FString::Printf(TEXT("%s · %s %d %%"), *Ui(Definition->Name), StatusName(Project.Status), Project.ProgressPermille / 10)
                : FString::Printf(TEXT("%s · %s"), *Ui(Definition->Name), StatusName(Project.Status));
            if (Label->GetText().ToString() != Caption) { Label->SetText(FText::FromString(Caption)); }
            Label->SetColorAndOpacity(Project.Status == EPaxResearchViewStatus::Complete
                ? FSlateColor(FPaxUiTheme::MetricColor(EPaxUiMetric::Food)) : FSlateColor::UseForeground());
        }
    }
    RefreshResearchGraph();
    const auto* Tech=FPaxResearchCatalog::Tech(SelectedResearchId);if (!Tech) {return;}
    const bool Complete=Domain->HasTech(Player,Tech->Id);
    const int32 ActualCost=Domain->GetResearchCostFP(Player,Tech->Id);
    if (ResearchCostText) {ResearchCostText->SetText(FText::FromString(FString::Printf(TEXT("Stufe %d · %d FP · Basis %d FP"),Tech->Tier,ActualCost,Tech->CostFP)));}
    const double Work=Complete?static_cast<double>(ActualCost):Domain->GetResearchWork(Player,Tech->Id)/24000.0;
    if (ResearchRate)
    {
        FString Rate = FString::Printf(TEXT("Forschung %.2f FP/Spielmin"), Domain->GetResearchRateFPPerMinute(Player) / 100.0);
        const uint32 AnalysisTicks = Domain->GetSalvageResearchTicksRemaining(Player);
        if (AnalysisTicks > 0)
        {
            const int32 Seconds = FMath::CeilToInt(AnalysisTicks * FPaxCampaign::TickSeconds);
            Rate += FString::Printf(TEXT("\nBergungsanalyse +%d FP/Spielmin · %d:%02d Spielzeit"),
                static_cast<int32>(FPaxCampaign::SalvageResearchRateBonus / 100), Seconds / 60, Seconds % 60);
        }
        ResearchRate->SetText(FText::FromString(Rate));
    }
    if (ResearchProgress) {ResearchProgress->SetText(FText::FromString(FString::Printf(TEXT("Fortschritt: %.2f / %d FP"),Work,ActualCost)));}
    if (ResearchProgressBar)
    {
        const float Percent = Complete ? 1.f : ActualCost > 0 ? static_cast<float>(FMath::Clamp(Work / ActualCost, 0., 1.)) : 0.f;
        ShowProgress(ResearchProgressBar, Percent);
    }
    FString Eta=Complete?TEXT("Abgeschlossen"):TEXT("Voraussetzungen für den Forschungsbeginn prüfen");
    const bool IsActiveProject=Empire->ResearchTechId==Tech->Id;
    if (!Complete&&(IsActiveProject||Domain->CanResearch(Player,Tech->Id)))
    {
        const int64 Ticks=Domain->EstimateResearchTicks(Player,Tech->Id);
        if (IsActiveProject&&Domain->IsResearchPaused(Player)) {Eta=TEXT("Forschung pausiert · Arbeit bleibt erhalten");}
        else if (Ticks<0) {Eta=TEXT("Keine aktive Forschungsausgabe · Labor prüfen");}
        else
        {
            const int64 GameSeconds=FMath::CeilToInt64(Ticks*FPaxCampaign::TickSeconds);
            const int64 WallSeconds=FMath::CeilToInt64(Ticks*FPaxCampaign::TickSeconds/FMath::Max(1,Campaign->GetSpeed()));
            Eta=FString::Printf(TEXT("%s · %lld:%02lld Spielzeit · %lld:%02lld bei %d×"),
                IsActiveProject?TEXT("Verbleibend"):TEXT("Voraussichtliche Dauer"),GameSeconds/60,GameSeconds%60,
                WallSeconds/60,WallSeconds%60,Campaign->GetSpeed());
        }
    }
    if (ResearchEta) {ResearchEta->SetText(FText::FromString(Eta));}
    if (ResearchStart)
    {
        const auto Result=Domain->CanResearch(Player,Tech->Id);
        ResearchStart->SetIsEnabled(!Complete&&Result.Ok()&&!Campaign->IsCommandPending());
        if (auto* Label=Cast<UTextBlock>(ResearchStart->GetContent()))
        {Label->SetText(FText::FromString(FPaxLocalization::Translate(Complete?TEXT("Erforscht"):Empire->ResearchTechId==Tech->Id?TEXT("Aktives Projekt"):Empire->ResearchTechId?TEXT("Zu diesem Projekt wechseln"):Work>0?TEXT("Forschung wiederaufnehmen"):TEXT("Forschung beginnen"))));}
        FPaxUiTheme::SetToolTipText(ResearchStart, FText::FromString(Availability(Result)));
    }
    if (ResearchGoal)
    {
        const bool bIsGoal=Empire->ResearchGoalTechId==Tech->Id;
        const auto Result=Domain->CanResearchGoal(Player,bIsGoal?0:Tech->Id);
        ResearchGoal->SetIsEnabled(Result.Ok()&&!Campaign->IsCommandPending());
        if (auto* Label=Cast<UTextBlock>(ResearchGoal->GetContent()))
        {Label->SetText(FText::FromString(FPaxLocalization::Translate(bIsGoal?TEXT("Forschungsziel entfernen"):TEXT("Als Forschungsziel setzen"))));}
        FPaxUiTheme::SetToolTipText(ResearchGoal, FText::FromString(bIsGoal?TEXT("Die automatische Reihenfolge für das Forschungsziel beenden."):Availability(Result)));
    }
    if (ResearchControl)
    {
        const bool Active=IsActiveProject&&!Complete;
        ResearchControl->SetVisibility(Active?ESlateVisibility::Visible:ESlateVisibility::Collapsed);
        if (ResearchControl->GetParent()) {ResearchControl->GetParent()->SetVisibility(Active?ESlateVisibility::Visible:ESlateVisibility::Collapsed);}
        ResearchControl->Aux=Domain->IsResearchPaused(Player)?1:0;
        auto Cmd=Command(EPaxCampaignCommandKind::ResearchControl);Cmd.X=ResearchControl->Aux;Cmd.DefinitionId=Tech->Id;
        const auto Result=Domain->CanCommand(Cmd);
        ResearchControl->SetIsEnabled(Active&&Result.Ok()&&!Campaign->IsCommandPending());
        if (auto* Label=Cast<UTextBlock>(ResearchControl->GetContent())) {Label->SetText(FText::FromString(FPaxLocalization::Translate(ResearchControl->Aux?TEXT("Forschung fortsetzen"):TEXT("Forschung pausieren"))));}
        FPaxUiTheme::SetToolTipText(ResearchControl, FText::FromString(Availability(Result)));
    }
}

void UPaxAppShellWidget::SelectResearch(int32 TechId)
{
    if (!FPaxResearchCatalog::Tech(TechId)) {return;}
    SelectedResearchId=TechId;ResearchFilter={};
    bUpdatingResearchControls=true;
    if (ResearchSearch) {ResearchSearch->SetText(FText::GetEmpty());}
    bUpdatingResearchControls=false;RefreshResearchList();
    if (ResearchGraph) { ResearchGraph->FocusProject(TechId); }
}

void UPaxAppShellWidget::HandleResearchSearchChanged(const FText& Value)
{
    if (bUpdatingResearchControls) {return;}
    ResearchFilter.Query=TCHAR_TO_UTF8(*Value.ToString());RefreshResearchList();
}
void UPaxAppShellWidget::HandleResearchCategoryChanged(FString Value,ESelectInfo::Type Method)
{
    if (bUpdatingResearchControls) {return;}
    ResearchFilter.CategoryId=0;ResearchFilter.LineId=0;
    for (const auto& Category:FPaxResearchCatalog::Categories())
    {
        if (Ui(Category.Name)==Value) {ResearchFilter.CategoryId=Category.Id;break;}
    }
    RefreshResearchList();
}
void UPaxAppShellWidget::HandleResearchLineChanged(FString Value,ESelectInfo::Type Method)
{
    if (bUpdatingResearchControls) {return;}
    ResearchFilter.LineId=0;
    for (const auto& Line:FPaxResearchCatalog::Lines()) {if (Ui(Line.Name)==Value) {ResearchFilter.LineId=Line.Id;break;}}
    RefreshResearchList();
}
void UPaxAppShellWidget::HandleResearchStatusChanged(FString Value,ESelectInfo::Type Method)
{
    if (bUpdatingResearchControls) {return;}
    ResearchFilter.Status=static_cast<EPaxResearchViewStatus>(ResearchStatusChoice->FindOptionIndex(Value));RefreshResearchList();
}
bool UPaxAppShellWidget::HandleResearchAction(UPaxShellActionButton* Control)
{
    if (Control->Action == TEXT("ResearchGraphView") && ResearchViews)
    {
        const bool bGraph = Control->Id == 0;
        ResearchViews->SetActiveWidgetIndex(bGraph ? 0 : 1);
        FadeWorkspace(ResearchViews, EPaxMotion::Tab);
        FPaxUiTheme::ApplyButton(ResearchGraphTab, EPaxUiTone::Navigation, bGraph);
        FPaxUiTheme::ApplyButton(ResearchListTab, EPaxUiTone::Navigation, !bGraph);
        return true;
    }
    if (Control->Action == TEXT("ResearchGraphFocus") && ResearchViews && ResearchGraph)
    {
        ResearchViews->SetActiveWidgetIndex(0);
        FPaxUiTheme::ApplyButton(ResearchGraphTab, EPaxUiTone::Navigation, true);
        FPaxUiTheme::ApplyButton(ResearchListTab, EPaxUiTone::Navigation, false);
        if (Control->Id == 0) { ResearchGraph->ShowOverview(); }
        else { ResearchGraph->FocusProject(SelectedResearchId); }
        return true;
    }
    if (Control->Action == TEXT("ResearchGraphZoom") && ResearchViews && ResearchGraph)
    {
        if (ResearchViews->GetActiveWidgetIndex() == 0)
        {
            ResearchGraph->AdjustZoom(Control->Id > 0 ? 1.22f : 1.f / 1.22f);
        }
        return true;
    }
    if (Control->Action==TEXT("ResearchCategory")) {ResearchFilter.CategoryId=Control->Id;ResearchFilter.LineId=0;RefreshResearchList();return true;}
    if (Control->Action==TEXT("ResearchSelect"))
    {
        SelectResearchProject(Control->Id);
        return true;
    }
    if (Control->Action==TEXT("ResearchPrerequisite")) {SelectResearch(Control->Id);return true;}
    if (Control->Action==TEXT("ResearchControl")) {auto Cmd=Command(EPaxCampaignCommandKind::ResearchControl);Cmd.DefinitionId=Control->Id;Cmd.X=Control->Aux;Submit(Cmd);return true;}
    if (Control->Action==TEXT("ResearchGoal"))
    {
        const auto* Domain=Campaign?Campaign->GetCampaign():nullptr;
        const auto* Empire=Domain?Domain->FindEmpire(Campaign->GetPlayerEmpireId()):nullptr;
        if(!Domain||!Empire)return true;
        auto Cmd=Command(EPaxCampaignCommandKind::ResearchControl);Cmd.DefinitionId=Control->Id;
        Cmd.X=Empire->ResearchGoalTechId==Control->Id?4:3;Submit(Cmd);return true;
    }
    if (Control->Action==TEXT("ResearchBuilding")) {NavigateUnlock(EUnlockKind::Building,Control->Id);return true;}
    if (Control->Action==TEXT("ResearchHull")) {NavigateUnlock(EUnlockKind::Hull,Control->Id);return true;}
    if (Control->Action==TEXT("ResearchEquipment"))
    {NavigateUnlock(FPaxCampaignCatalog::Core(Control->Id)?EUnlockKind::Core:EUnlockKind::Module,Control->Id);return true;}
    return false;
}

std::vector<const FPaxCampaignBuildingDefinition*> UPaxAppShellWidget::BuildingOffers() const
{
    std::vector<const FPaxCampaignBuildingDefinition*> Offers;
    const auto* Domain=Campaign?Campaign->GetCampaign():nullptr;if (!Domain) {return Offers;}
    const bool Expanded=Domain->GetState().Setup.bExpandedCatalog;
    const int32 Player=Campaign->GetPlayerEmpireId();
    for (const auto& Building:FPaxCampaignCatalog::Buildings())
    {
        if ((Building.Id>=1000)!=Expanded) {continue;}
        if (Expanded)
        {
            if (!Building.RaceKey.empty()&&Building.RaceKey!=Domain->GetEmpireRaceKey(Player)) {continue;}
            const auto* Metadata=FPaxResearchCatalog::Building(Building.Id);
            if (!Metadata||static_cast<int32>(Metadata->Scope)!=BuildingScopeFilter) {continue;}
            if (!bShowLockedBuildings&&!Domain->HasTech(Player,Building.RequiredTechId)) {continue;}
        }
        Offers.push_back(&Building);
    }
    return Offers;
}

bool UPaxAppShellWidget::NavigateUnlock(EUnlockKind Kind,int32 DefinitionId)
{
    const auto* Domain=Campaign?Campaign->GetCampaign():nullptr;if (!Domain) {return false;}
    const int32 Player=Campaign->GetPlayerEmpireId();
    if (Kind==EUnlockKind::Building)
    {
        const auto* Definition=FPaxCampaignCatalog::Building(DefinitionId);
        const auto* Metadata=FPaxResearchCatalog::Building(DefinitionId);
        if (!Definition||!Metadata) {return false;}
        if (!Definition->RaceKey.empty()&&Definition->RaceKey!=Domain->GetEmpireRaceKey(Player))
        {ShowUiFeedback(TEXT("Dieses Gebäude gehört zum Forschungsweg einer anderen Rasse."));return false;}
        const auto* Planet=Domain->FindPlanet(SelectedPlanetId);
        if (!Planet||Planet->bDestroyed||Planet->OwnerEmpireId!=Player)
        {
            Planet=nullptr;
            for (const auto& Candidate:Domain->GetState().Planets)
            {
                if (Candidate.OwnerEmpireId!=Player||Candidate.bDestroyed) {continue;}
                if (!Planet||Candidate.SystemId==SelectedSystemId) {Planet=&Candidate;}
                if (Candidate.SystemId==SelectedSystemId) {break;}
            }
        }
        if (!Planet) {ShowUiFeedback(TEXT("Für dieses Bauangebot zuerst eine eigene Kolonie wählen."));return false;}
        SelectedPlanetId=Planet->Id;SelectedSystemId=Planet->SystemId;
        BuildingScopeFilter=static_cast<int32>(Metadata->Scope);
        bShowLockedBuildings=!Domain->HasTech(Player,Definition->RequiredTechId);
        InspectedBuildingId=DefinitionId;
        const auto Offers=BuildingOffers();
        const auto Found=std::find_if(Offers.begin(),Offers.end(),[DefinitionId](const auto* Value){return Value->Id==DefinitionId;});
        BuildingPage=Found==Offers.end()?0:static_cast<int32>(Found-Offers.begin())/12;
        ShowScreen(EPaxAppScreen::Planet);return true;
    }
    const bool Valid=Kind==EUnlockKind::Hull?FPaxCampaignCatalog::Hull(DefinitionId)!=nullptr
        :Kind==EUnlockKind::Core?FPaxCampaignCatalog::Core(DefinitionId)!=nullptr:FPaxCampaignCatalog::Module(DefinitionId)!=nullptr;
    if (!Valid) {return false;}
    if(Kind==EUnlockKind::Hull)
    {
        const auto* Hull=FPaxCampaignCatalog::Hull(DefinitionId);
        if(!Hull->RaceKey.empty()&&Hull->RaceKey!=Domain->GetEmpireRaceKey(Player))
        {ShowUiFeedback(TEXT("Dieser Rumpf gehört zum Forschungsweg einer anderen Rasse."));return false;}
    }
    InspectedPartKind=Kind;InspectedPartId=DefinitionId;bShipyardBuildView=false;
    if (Kind==EUnlockKind::Module)
    {
        // The research link must reveal its exact module. Reset any role filter
        // first so the page index is computed against the list that will render.
        PartsFilter=0;
        int32 Index=0;
        for (const auto& Module:FPaxCampaignCatalog::Modules())
        {
            if ((Module.Id>=1000)!=Domain->GetState().Setup.bExpandedCatalog) {continue;}
            if (Module.Id==DefinitionId) {PartsPage=Index/12;break;}++Index;
        }
    }
    ShowScreen(EPaxAppScreen::Shipyard);return true;
}

bool UPaxAppShellWidget::ApplyInspectedPart()
{
    if (!Campaign||!Campaign->GetCampaign()||!InspectedPartId) {return false;}
    FPaxCampaignDesign Candidate=Draft;
    if (InspectedPartKind==EUnlockKind::Hull) {Candidate.HullId=InspectedPartId;}
    else if (InspectedPartKind==EUnlockKind::Core) {Candidate.CoreId=InspectedPartId;}
    else if (InspectedPartKind==EUnlockKind::Module) {Candidate.ModuleIds.push_back(InspectedPartId);}
    else {return false;}
    const auto Result=Campaign->GetCampaign()->CanDesign(Campaign->GetPlayerEmpireId(),Candidate.Name,Candidate.HullId,Candidate.CoreId,Candidate.ModuleIds,Candidate.Id);
    if (!Result.Ok())
    {
        ShowUiFeedback(TEXT("Entwurf bleibt erhalten: ")+Ui(Result.Message));
        RefreshPage();return false;
    }
    Draft=MoveTemp(Candidate);DesignNameInput=nullptr;OnDraftDesignChanged.Broadcast();RefreshPage();return true;
}

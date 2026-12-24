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
#include "Engine/Engine.h"
#include "PaxGameUserSettings.h"
#include <algorithm>

namespace
{
    float ResearchTextScale()
    {
        const auto* Settings = GEngine ? UPaxGameUserSettings::GetPaxSettings() : nullptr;
        return Settings ? Settings->GetTextScale() : 1.f;
    }
    float ResearchDetailWidth()
    {
        return 380.f * ResearchTextScale();
    }
    float ResearchDetailTextWidth()
    {
        return FMath::Max(160.f, ResearchDetailWidth() - 50.f);
    }
}

namespace
{
    FString Ui(const std::string& Value) { return UTF8_TO_TCHAR(Value.c_str()); }
    FString StatusName(EPaxResearchViewStatus Status)
    {
        switch (Status)
        {
        case EPaxResearchViewStatus::Available:return FPaxLocalization::Translate(TEXT("Bereit"));
        case EPaxResearchViewStatus::Locked:return FPaxLocalization::Translate(TEXT("Gesperrt"));
        case EPaxResearchViewStatus::Active:return FPaxLocalization::Translate(TEXT("Aktiv"));
        case EPaxResearchViewStatus::Paused:return FPaxLocalization::Translate(TEXT("Unterbrochen"));
        case EPaxResearchViewStatus::Complete:return FPaxLocalization::Translate(TEXT("Erforscht"));
        default:return FPaxLocalization::Translate(TEXT("Alle Zustände"));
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
            Add(Empire->ResearchGoalQueue.size());
            for (int32 Id:Empire->ResearchGoalQueue) {Add(Id);}
            for (int32 Id:Empire->CompletedTechIds) {Add(Id);}
        }
        return Result;
    }
    int64 ResearchStepSeconds(const FPaxCampaign& Domain,int32 EmpireId,int32 TechId,int64 RatePerMinute)
    {
        if (RatePerMinute<=0) { return 0; }
        const int64 Cost=static_cast<int64>(Domain.GetResearchCostFP(EmpireId,TechId))*24000;
        const int64 Remaining=FMath::Max<int64>(0,Cost-Domain.GetResearchWork(EmpireId,TechId));
        if (Remaining<=0) { return 0; }
        return FMath::CeilToInt64(static_cast<double>(Remaining)*60.0/(static_cast<double>(RatePerMinute)*240.0));
    }
}

void UPaxAppShellWidget::BuildResearch()
{
    auto* Body=Bodies[EPaxAppScreen::Research].Get();
    const auto* Domain=Campaign?Campaign->GetCampaign():nullptr;
    if (!Body||!Domain) {return;}
    Body->ClearChildren();
    ResearchList=nullptr;ResearchDetails=nullptr;ResearchFirstChoices=nullptr;ResearchProgress=nullptr;ResearchRate=nullptr;ResearchEta=nullptr;ResearchQueueEta=nullptr;
    ResearchViews=nullptr;ResearchGraph=nullptr;ResearchGraphTab=nullptr;ResearchListTab=nullptr;ResearchProgressBar=nullptr;
    ResearchStart=nullptr;ResearchControl=nullptr;ResearchGoal=nullptr;ResearchSearch=nullptr;
    ResearchCategoryChoice=nullptr;ResearchLineChoice=nullptr;ResearchStatusChoice=nullptr;
    ResearchCategoryButtons.Reset();
    ResearchProjectButtons.Reset();ResearchCostText=nullptr;
    bResearchExpanded=Domain->GetState().Setup.bExpandedCatalog;
    bResearchBuilt=true;
    const int32 EmpireId=Campaign->GetPlayerEmpireId();
    Heading(Body,TEXT("Forschung"),bResearchExpanded?FPaxLocalization::Format(TEXT("%d Projekte · %d Forschungslinien"),static_cast<int32>(FPaxResearchCatalog::Technologies().size()),static_cast<int32>(FPaxResearchCatalog::Lines().size())):TEXT("Forschungsprogramm dieses ursprünglichen Spielstands."));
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
            Text(List,FPaxLocalization::Format(TEXT("Forschungsbedarf: %d FP"),Tech.ResearchCost),14,true);
            for (int32 Id:Tech.Prerequisites) {Text(List,TechRequirement(Id),14,true);}
            const auto Result=Domain->CanResearch(EmpireId,Tech.Id);
            Button(List,Domain->HasTech(EmpireId,Tech.Id)?TEXT("Erforscht"):TEXT("Forschung beginnen"),TEXT("Research"),Tech.Id,0,NAME_None,Result.Ok(),Availability(Result));
        }
        ResearchSignature=StructuralSignature(*Domain,EmpireId);
        RefreshResearchProgress();return;
    }
    ResearchFirstChoices=WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(),TEXT("FirstResearchChoices"));
    Body->AddChildToVerticalBox(ResearchFirstChoices)->SetPadding(FMargin(0,0,0,4));
    auto* FilterBar=WidgetTree->ConstructWidget<UWrapBox>(UWrapBox::StaticClass(),TEXT("ResearchFilterToolbar"));
    FilterBar->SetInnerSlotPadding(FVector2D(6.,4.));
    FilterBar->SetHorizontalAlignment(HAlign_Left);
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
        FPaxUiTheme::SetToolTipText(Control, FText::FromString(FPaxLocalization::Translate(FString(Hint))));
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
    auto* Legend = WidgetTree->ConstructWidget<UWrapBox>();
    Legend->SetInnerSlotPadding(FVector2D(14, 2));
    Legend->SetHorizontalAlignment(HAlign_Left);
    LegendSurface->SetContent(Legend);
    const auto Key = [this, Legend](const TCHAR* Caption, const FLinearColor& Color)
    {
        auto* Label = Text(nullptr, Caption, 11);
        Label->SetAutoWrapText(false);
        Label->SetColorAndOpacity(FSlateColor(Color));
        Legend->AddChildToWrapBox(Label);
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
    ResearchDetails = Column(Row, ResearchDetailWidth());
    RefreshResearchList();
    ResearchGraph->FocusProject(SelectedResearchId);
}

UWidget* UPaxAppShellWidget::CreateResearchCategoryEntry(FString Item)
{
    auto* Row=CreateWidget<UPaxChoiceRowWidget>(this,UPaxChoiceRowWidget::StaticClass());
    if(Row){Row->Configure(FPaxLocalization::Translate(Item),true);}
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
    if (ResearchFirstChoices)
    {
        ResearchFirstChoices->ClearChildren();
        const bool bFirst=Empire && Domain->GetState().Setup.ResearchPacingVersion==1
            && !(Empire->OpeningMilestones & OpeningResearch) && Empire->ResearchTechId==0;
        struct FOpeningPick { const char* Key; const TCHAR* Benefit; };
        const FOpeningPick Options[]={
            {"ind_bergbau_1",TEXT("Wirtschaft · +10 % Bergbauertrag")},
            {"el_feuerleitung_1",TEXT("Flotte · +5 Pkt. Trefferchance")},
            {"bio_bevoelkerung_2",TEXT("Kolonie · +20 % Wachstum")}
        };
        const std::string Race=Domain->GetEmpireRaceKey(EmpireId);
        const FOpeningPick RaceOption = Race=="organisch"
            ? FOpeningPick{"ras_brut_1",TEXT("Organisch · Nahrung & Wachstum")}
            : Race=="kristallin"
            ? FOpeningPick{"ras_resonanz_1",TEXT("Kristallin · Planetenschutz")}
            : FOpeningPick{"ras_serie_1",TEXT("Terranisch · Produktion & Bauzeit")};
        TArray<const FOpeningPick*> Available;
        if (bFirst)
        {
            for (const auto& Option:Options)
            {
                const auto* Candidate=FPaxResearchCatalog::TechByKey(Option.Key);
                if (Candidate && Domain->CanResearch(EmpireId,Candidate->Id).Ok()) { Available.Add(&Option); }
            }
            const auto* Candidate=FPaxResearchCatalog::TechByKey(RaceOption.Key);
            if (Candidate && Domain->CanResearch(EmpireId,Candidate->Id).Ok()) { Available.Add(&RaceOption); }
        }
        ResearchFirstChoices->SetVisibility(Available.Num()>0?ESlateVisibility::SelfHitTestInvisible:ESlateVisibility::Collapsed);
        if (!Available.IsEmpty())
        {
            Text(ResearchFirstChoices,TEXT("Erste Forschung: Vorschlag wählen; rechts Details prüfen, ggf. scrollen und starten."),12,true,TEXT("FirstResearchPrompt"));
            auto* Choices=WidgetTree->ConstructWidget<UHorizontalBox>();
            ResearchFirstChoices->AddChildToVerticalBox(Choices);
            for (const auto* Option:Available)
            {
                const auto* Candidate=FPaxResearchCatalog::TechByKey(Option->Key);
                auto* Cell=WidgetTree->ConstructWidget<UVerticalBox>();
                auto* CellSlot=Choices->AddChildToHorizontalBox(Cell);
                CellSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
                CellSlot->SetPadding(FMargin(0,0,5,0));
                const FString Name=FPaxLocalization::Translate(Ui(Candidate->Name));
                const int32 Cost=Domain->GetResearchCostFP(EmpireId,Candidate->Id);
                auto* Choice=Button(Cell,FPaxLocalization::Format(TEXT("%s · %d FP"),*Name,Cost),TEXT("ResearchSelect"),Candidate->Id,0,
                    FName(*FString::Printf(TEXT("FirstResearchChoice%d"),Candidate->Id)));
                FPaxUiTheme::SetToolTipText(Choice,FText::FromString(FPaxLocalization::Translate(TEXT("Projekt ansehen; die Forschung startet erst nach deiner Bestätigung."))));
                Text(Cell,Option->Benefit,11,true,FName(*FString::Printf(TEXT("FirstResearchBenefit%d"),Candidate->Id)));
            }
        }
    }
    const int32 GoalQueueSize=Empire?(Empire->ResearchGoalQueue.empty()?(Empire->ResearchGoalTechId?1:0):static_cast<int32>(Empire->ResearchGoalQueue.size())):0;
    if (GoalQueueSize>0) {bResearchGoalCompletionSuggestion=false;}
    else if (LastResearchGoalQueueSize>0) {bResearchGoalCompletionSuggestion=true;}
    LastResearchGoalQueueSize=GoalQueueSize;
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
    ResearchCount->SetText(FText::FromString(FPaxLocalization::Format(TEXT("%d von %d Projekten"),static_cast<int32>(ResearchVisibleIds.size()),static_cast<int32>(FPaxResearchCatalog::Technologies().size()))));
    ResearchList->ClearChildren();
    ResearchProjectButtons.Reset();
    for (int32 Id:ResearchVisibleIds)
    {
        const auto* Tech=FPaxResearchCatalog::Tech(Id);if (!Tech) {continue;}
        const auto State=std::find_if(ResearchStates.begin(),ResearchStates.end(),[Id](const FPaxResearchViewState& Value){return Value.TechId==Id;});
        const auto Status=State==ResearchStates.end()?EPaxResearchViewStatus::Locked:State->Status;
        auto* Item=Button(ResearchList,FString::Printf(TEXT("%s  ·  %s"),*Ui(Tech->Name),*StatusName(Status)),TEXT("ResearchSelect"),Id);
        ResearchProjectButtons.Add(Id,Item);
        FPaxUiTheme::ApplyButton(Item,EPaxUiTone::Navigation,Id==SelectedResearchId);
        FPaxUiTheme::SetToolTipText(Item, FText::FromString(FPaxLocalization::Format(TEXT("%s\nStufe %d · %d FP\n%s"),*Ui(Tech->Name),Tech->Tier,Tech->CostFP,*Ui(Tech->Key))));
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

void UPaxAppShellWidget::BuildResearchQueuePanel()
{
    if (!ResearchDetails||!Campaign) {return;}
    const auto* Domain=Campaign->GetCampaign();
    if (!Domain||!Domain->GetState().Setup.bExpandedCatalog) {return;}
    const int32 PlayerId=Campaign->GetPlayerEmpireId();
    const auto* Empire=Domain->FindEmpire(PlayerId);
    if (!Empire||(Empire->ResearchGoalTechId==0&&Empire->ResearchGoalQueue.empty())) {return;}
    const auto Plan=Domain->GetResearchGoalQueuePlan(PlayerId);
    auto* Title=Text(ResearchDetails,TEXT("Forschungsziel-Warteschlange"),15,false,TEXT("ResearchQueueTitle"));
    if(Title) {Title->SetColorAndOpacity(FSlateColor(FPaxUiTheme::Cyan()));}
    ResearchQueueEta=Text(ResearchDetails,TEXT(""),13,false,TEXT("ResearchQueueSummary"));
    if(ResearchQueueEta) {ResearchQueueEta->SetColorAndOpacity(FSlateColor(FPaxUiTheme::Amber()));}
    Text(ResearchDetails,TEXT("Alle Zwischenschritte"),12,true,TEXT("ResearchQueueStepsTitle"));
    const int64 Rate=Domain->GetResearchRateFPPerMinute(PlayerId);
    const bool bPending=Campaign->IsCommandPending();
    int32 GlobalStep=0;
    for (int32 Index=0;Index<static_cast<int32>(Plan.size());++Index)
    {
        const auto& Entry=Plan[Index];
        const auto* GoalTech=FPaxResearchCatalog::Tech(Entry.GoalTechId);
        const FString GoalName=GoalTech?Ui(GoalTech->Name):FString::Printf(TEXT("#%d"),Entry.GoalTechId);
        FString GoalLine=FPaxLocalization::Format(TEXT("%d. %s"),Index+1,*GoalName);
        if(Index==0) {GoalLine+=TEXT(" · ")+FPaxLocalization::Translate(TEXT("Aktiv"));}
        auto* GoalText=Text(ResearchDetails,GoalLine,13,false,FName(*FString::Printf(TEXT("ResearchQueueGoal%d"),Index+1)));
        if(GoalText&&Index==0) {GoalText->SetColorAndOpacity(FSlateColor(FPaxUiTheme::Cyan()));}
        auto* Row=WidgetTree->ConstructWidget<UHorizontalBox>();
        ResearchDetails->AddChildToVerticalBox(Row)->SetPadding(FMargin(0,0,0,4));
        auto AddQueueButton=[&](const TCHAR* Label,FName Action,int32 Aux,const TCHAR* WidgetName,bool bEnabled,const TCHAR* Tip)
        {
            auto* Control=Button(nullptr,Label,Action,Entry.GoalTechId,Aux,WidgetName,bEnabled);
            if(auto* Caption=Cast<UTextBlock>(Control->GetContent()))
            {
                Caption->SetJustification(ETextJustify::Center);
                if(auto* Slot=Cast<UButtonSlot>(Caption->Slot)) {Slot->SetPadding(FMargin(6,3));}
            }
            FPaxUiTheme::SetToolTipText(Control,FText::FromString(FPaxLocalization::Translate(FString(Tip))));
            Row->AddChildToHorizontalBox(Control->GetParent())->SetPadding(FMargin(0,0,4,0));
        };
        AddQueueButton(TEXT("Ziel hoch"),TEXT("ResearchQueueMove"),-1,*FString::Printf(TEXT("ResearchQueueGoalUp%d"),Index+1),Index>0&&!bPending,TEXT("Dieses Ziel in der Warteschlange nach vorne schieben."));
        AddQueueButton(TEXT("Ziel runter"),TEXT("ResearchQueueMove"),1,*FString::Printf(TEXT("ResearchQueueGoalDown%d"),Index+1),Index+1<static_cast<int32>(Plan.size())&&!bPending,TEXT("Dieses Ziel in der Warteschlange nach hinten schieben."));
        AddQueueButton(TEXT("Ziel streichen"),TEXT("ResearchQueueRemove"),0,*FString::Printf(TEXT("ResearchQueueGoalRemove%d"),Index+1),!bPending,TEXT("Dieses Ziel aus der Warteschlange streichen."));
        if (Entry.Steps.empty())
        {
            Text(ResearchDetails,TEXT("Keine eigenen Zwischenschritte nötig."),11,true,FName(*FString::Printf(TEXT("ResearchQueueGoal%dNote"),Index+1)));
        }
        for (int32 StepId:Entry.Steps)
        {
            ++GlobalStep;
            const auto* StepTech=FPaxResearchCatalog::Tech(StepId);
            const FString StepName=StepTech?Ui(StepTech->Name):FString::Printf(TEXT("#%d"),StepId);
            const int64 StepSeconds=ResearchStepSeconds(*Domain,PlayerId,StepId,Rate);
            const FString StepText=Rate>0
                ?FPaxLocalization::Format(TEXT("%d. %s · ca. %lld:%02lld Spielzeit"),GlobalStep,*StepName,
                    static_cast<long long>(StepSeconds/60),static_cast<long long>(StepSeconds%60))
                :FPaxLocalization::Format(TEXT("%d. %s"),GlobalStep,*StepName);
            auto* StepLine=Text(ResearchDetails,StepText,11,true,FName(*FString::Printf(TEXT("ResearchQueueStep%d"),GlobalStep)));
            if(StepLine)
            {
                StepLine->SetWrappingPolicy(ETextWrappingPolicy::AllowPerCharacterWrapping);
                StepLine->SetWrapTextAt(ResearchDetailTextWidth());
                if(StepId==Empire->ResearchTechId) {StepLine->SetColorAndOpacity(FSlateColor(FPaxUiTheme::Cyan()));}
            }
        }
    }
    auto* Spacer=WidgetTree->ConstructWidget<USizeBox>();Spacer->SetHeightOverride(8.f);
    ResearchDetails->AddChildToVerticalBox(Spacer);
}

void UPaxAppShellWidget::RefreshResearchDetails()
{
    if (!ResearchDetails) {return;}
    ResearchDetails->ClearChildren();ResearchRate=nullptr;ResearchCostText=nullptr;ResearchProgress=nullptr;ResearchProgressBar=nullptr;ResearchEta=nullptr;ResearchQueueEta=nullptr;ResearchStart=nullptr;ResearchControl=nullptr;ResearchGoal=nullptr;
    const auto* Domain=Campaign?Campaign->GetCampaign():nullptr;
    const auto* Tech=FPaxResearchCatalog::Tech(SelectedResearchId);
    if (!Domain||!Tech) {if (Domain) {BuildResearchQueuePanel();RefreshResearchProgress();} Text(ResearchDetails,TEXT("Wähle ein Projekt im Tech-Tree oder ändere die Filter."),18,true);return;}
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
    ProjectTitle->SetWrapTextAt(ResearchDetailTextWidth());
    ProjectTitle->SetTextOverflowPolicy(ETextOverflowPolicy::Clip);
    FPaxUiTheme::SetToolTipText(ProjectTitle, FText::FromString(Ui(Tech->Name)));
    ResearchDetails->AddChildToVerticalBox(ProjectTitle)->SetPadding(FMargin(0, 0, 0, 5));
    if (Domain) { BuildResearchQueuePanel(); }
    auto* Description = Text(ResearchDetails, CatalogDisplayDescription(*Tech), 16, true);
    Description->SetWrappingPolicy(ETextWrappingPolicy::AllowPerCharacterWrapping);
    Description->SetAutoWrapText(false);
    Description->SetWrapTextAt(ResearchDetailTextWidth());
    if (!Tech->RaceKey.empty()) {Text(ResearchDetails,FPaxLocalization::Format(TEXT("Schiffsstil: %s"),*Ui(Tech->RaceKey)),14,true);}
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
    ResearchEta=Text(ResearchDetails,TEXT(""),14,true,TEXT("ResearchEta"));
    ResearchStart=Button(ResearchDetails,TEXT("Forschung beginnen"),TEXT("Research"),Tech->Id,0,TEXT("ResearchStart"));
    ResearchControl=Button(ResearchDetails,TEXT("Forschung pausieren"),TEXT("ResearchControl"),Tech->Id,0,TEXT("ResearchControl"));
    const int32 PlayerId=Campaign->GetPlayerEmpireId();
    const auto* Empire=Domain->FindEmpire(PlayerId);
    const bool bIsGoal=Empire&&Empire->ResearchGoalTechId==Tech->Id;
    const bool bInQueue=Empire&&(bIsGoal||std::find(Empire->ResearchGoalQueue.begin(),Empire->ResearchGoalQueue.end(),Tech->Id)!=Empire->ResearchGoalQueue.end());
    const bool bHasQueue=Empire&&(Empire->ResearchGoalTechId!=0||!Empire->ResearchGoalQueue.empty());
    if(Empire&&Empire->ResearchGoalTechId)
    {
        const auto* GoalTech=FPaxResearchCatalog::Tech(Empire->ResearchGoalTechId);
        const auto GoalPath=Domain->GetResearchGoalPath(PlayerId,Empire->ResearchGoalTechId);
        const auto GoalPlan=Domain->PlanResearchGoal(PlayerId,Empire->ResearchGoalTechId);
        if(GoalTech)
        {
            const FString GoalLine=GoalPlan.CurrentStepOrdinal>0&&GoalPlan.TotalSteps>0
                ?FPaxLocalization::Format(TEXT("Forschungsziel: %s · Schritt %d/%d · %d Schritte offen"),*Ui(GoalTech->Name),GoalPlan.CurrentStepOrdinal,GoalPlan.TotalSteps,static_cast<int32>(GoalPath.size()))
                :FPaxLocalization::Format(TEXT("Forschungsziel: %s · %d Schritte offen"),*Ui(GoalTech->Name),static_cast<int32>(GoalPath.size()));
            Text(ResearchDetails,GoalLine,14,true)->SetColorAndOpacity(FSlateColor(FPaxUiTheme::Cyan()));
        }
    }
    const FString GoalActionLabel=bIsGoal?FPaxLocalization::Translate(TEXT("Forschungsziel entfernen"))
        :bInQueue?FPaxLocalization::Translate(TEXT("Aus Warteschlange entfernen"))
        :bHasQueue?FPaxLocalization::Translate(TEXT("Zur Warteschlange hinzufügen"))
        :FPaxLocalization::Translate(TEXT("Als Forschungsziel setzen"));
    ResearchGoal=Button(ResearchDetails,GoalActionLabel,TEXT("ResearchGoal"),Tech->Id,0,TEXT("ResearchGoal"));
    auto GoalCommand=Command(EPaxCampaignCommandKind::ResearchControl);GoalCommand.DefinitionId=Tech->Id;
    GoalCommand.X=bIsGoal?4:(bInQueue?6:(bHasQueue?5:3));
    const auto GoalResult=Domain->CanCommand(GoalCommand);
    ResearchGoal->SetIsEnabled(GoalResult.Ok()&&!Campaign->IsCommandPending());
    FPaxUiTheme::SetToolTipText(ResearchGoal,FText::FromString(bInQueue?FPaxLocalization::Translate(TEXT("Das Ziel aus der Forschungsziel-Warteschlange entfernen.")):Availability(GoalResult)));
    const auto GoalPlan=Domain->PlanResearchGoal(PlayerId,Tech->Id);
    if (Domain->GetState().Setup.bExpandedCatalog && GoalPlan.Blocker!=EPaxResearchGoalBlocker::None && GoalPlan.Blocker!=EPaxResearchGoalBlocker::RulesProfile)
    {
        auto* Warning=Text(ResearchDetails,Availability(Domain->CanResearchGoal(PlayerId,Tech->Id)),13,false,TEXT("ResearchGoalUnreachable"));
        if (Warning) {Warning->SetColorAndOpacity(FSlateColor(FPaxUiTheme::Coral()));}
    }
    // Planning aid: show the complete route, including every step and its
    // estimated duration, before the goal is set. While no goal is queued,
    // suggest three to four short reachable starting goals.
    const int64 PlayerResearchRate=Domain->GetResearchRateFPPerMinute(PlayerId);
    if (!bInQueue && !Domain->HasTech(PlayerId,Tech->Id))
    {
        const auto PreviewPath=Domain->GetResearchGoalPath(PlayerId,Tech->Id);
        if (!PreviewPath.empty())
        {
            const bool bHasDuration=PlayerResearchRate>0;
            int64 TotalRemainingWork=0;
            TArray<int64> StepSeconds;
            StepSeconds.Reserve(static_cast<int32>(PreviewPath.size()));
            for (int32 PathId:PreviewPath)
            {
                const int64 Cost=static_cast<int64>(Domain->GetResearchCostFP(PlayerId,PathId))*24000;
                TotalRemainingWork+=FMath::Max<int64>(0,Cost-Domain->GetResearchWork(PlayerId,PathId));
                StepSeconds.Add(ResearchStepSeconds(*Domain,PlayerId,PathId,PlayerResearchRate));
            }
            const int64 TotalSeconds=bHasDuration
                ?FMath::CeilToInt64(static_cast<double>(TotalRemainingWork)*60.0/(static_cast<double>(PlayerResearchRate)*240.0))
                :0;
            auto* PreviewTitle=Text(ResearchDetails,TEXT("Forschungsziel-Vorschau"),13,true,TEXT("ResearchGoalPreviewTitle"));
            if(PreviewTitle) {PreviewTitle->SetColorAndOpacity(FSlateColor(FPaxUiTheme::Cyan()));}
            const bool bSingleStep=PreviewPath.size()==1;
                    const FString Preview=bHasDuration
                ?(bSingleStep
                    ?FPaxLocalization::Format(TEXT("Weg zum Ziel: %d Projekt · ca. %lld:%02lld Spielzeit"),static_cast<int32>(PreviewPath.size()),
                        static_cast<long long>(TotalSeconds/60),static_cast<long long>(TotalSeconds%60))
                    :FPaxLocalization::Format(TEXT("Weg zum Ziel: %d Projekte · ca. %lld:%02lld Spielzeit"),static_cast<int32>(PreviewPath.size()),
                        static_cast<long long>(TotalSeconds/60),static_cast<long long>(TotalSeconds%60)))
                :(bSingleStep
                    ?FPaxLocalization::Format(TEXT("Weg zum Ziel: %d Projekt"),static_cast<int32>(PreviewPath.size()))
                    :FPaxLocalization::Format(TEXT("Weg zum Ziel: %d Projekte"),static_cast<int32>(PreviewPath.size())));
            auto* Summary=Text(ResearchDetails,Preview,13,false,TEXT("ResearchGoalPreviewSummary"));

            if(Summary)
            {
                Summary->SetColorAndOpacity(FSlateColor(FPaxUiTheme::Cyan()));
                Summary->SetWrappingPolicy(ETextWrappingPolicy::AllowPerCharacterWrapping);
                Summary->SetWrapTextAt(ResearchDetailTextWidth());
            }
            Text(ResearchDetails,TEXT("Schritte:"),12,true,TEXT("ResearchGoalPreviewSteps"));
            for (int32 Index=0;Index<PreviewPath.size();++Index)
            {
                const int32 StepId=PreviewPath[Index];
                const auto* StepTech=FPaxResearchCatalog::Tech(StepId);
                const FString StepName=StepTech?Ui(StepTech->Name):FString::Printf(TEXT("#%d"),StepId);
                const int64 StepDuration=StepSeconds.IsValidIndex(Index)?StepSeconds[Index]:0;
                const FString StepText=bHasDuration
                    ?FPaxLocalization::Format(TEXT("%d. %s · ca. %lld:%02lld Spielzeit"),Index+1,*StepName,
                        static_cast<long long>(StepDuration/60),static_cast<long long>(StepDuration%60))
                    :FPaxLocalization::Format(TEXT("%d. %s"),Index+1,*StepName);
                auto* StepLine=Text(ResearchDetails,StepText,12,true,FName(*FString::Printf(TEXT("ResearchGoalPreviewStep%d"),Index+1)));
                if(StepLine)
                {
                    StepLine->SetWrappingPolicy(ETextWrappingPolicy::AllowPerCharacterWrapping);
                    StepLine->SetWrapTextAt(ResearchDetailTextWidth());
                    if(StepTech&&StepTech->Id==Tech->Id) {StepLine->SetColorAndOpacity(FSlateColor(FPaxUiTheme::Cyan()));}
                }
            }
        }
    }
    if (Empire&&Empire->ResearchGoalTechId==0 && Empire->ResearchGoalQueue.empty())
    {
        struct FGoalPick { int32 Id=0; int32 Steps=0; };
        TArray<FGoalPick> Candidates;
        for (const auto& Candidate:FPaxResearchCatalog::Technologies())
        {
            if (Candidate.Id<1000||Domain->HasTech(PlayerId,Candidate.Id)) { continue; }
            if (!Domain->CanResearchGoal(PlayerId,Candidate.Id).Ok()) { continue; }
            const auto CandidatePath=Domain->GetResearchGoalPath(PlayerId,Candidate.Id);
            if (CandidatePath.empty()) { continue; }
            Candidates.Add({Candidate.Id,static_cast<int32>(CandidatePath.size())});
        }
        Candidates.Sort([](const FGoalPick& A,const FGoalPick& B)
        {
            if (A.Steps!=B.Steps) { return A.Steps<B.Steps; }
            const auto* TA=FPaxResearchCatalog::Tech(A.Id); const auto* TB=FPaxResearchCatalog::Tech(B.Id);
            if (TA&&TB&&TA->CostFP!=TB->CostFP) { return TA->CostFP<TB->CostFP; }
            return A.Id<B.Id;
        });
        constexpr int32 MaxRecommendedGoals=4;
        TArray<FGoalPick> Picked; TSet<int32> UsedLines;
        auto AddPick=[&Picked](const FGoalPick& Candidate)
        {
            if (Picked.Num()>=MaxRecommendedGoals) { return; }
            if (Picked.ContainsByPredicate([&Candidate](const FGoalPick& P){return P.Id==Candidate.Id;})) { return; }
            Picked.Add(Candidate);
        };
        // Prefer short goals from distinct lines, then fill up to the cap if needed.
        for (const auto& Candidate:Candidates)
        {
            if (Picked.Num()>=MaxRecommendedGoals) { break; }
            if (Candidate.Steps>4) { continue; }
            const auto* T=FPaxResearchCatalog::Tech(Candidate.Id); if (!T||UsedLines.Contains(T->LineId)) { continue; }
            UsedLines.Add(T->LineId); AddPick(Candidate);
        }
        for (const auto& Candidate:Candidates)
        {
            if (Picked.Num()>=MaxRecommendedGoals) { break; }
            if (Candidate.Steps<=4) { AddPick(Candidate); }
        }
        for (const auto& Candidate:Candidates)
        {
            if (Picked.Num()>=MaxRecommendedGoals) { break; }
            AddPick(Candidate);
        }
        if (!Picked.IsEmpty())
        {
            if (bResearchGoalCompletionSuggestion)
            {
                auto* CompletedLine=Text(ResearchDetails,TEXT("Forschungsziel abgeschlossen."),13,false,TEXT("ResearchGoalNextSuggestion"));
                if(CompletedLine) {CompletedLine->SetColorAndOpacity(FSlateColor(FPaxUiTheme::Cyan()));}
            }
            auto* RecommendationTitle=Text(ResearchDetails,bResearchGoalCompletionSuggestion?TEXT("Nächster Vorschlag"):TEXT("Empfohlene Startziele"),14,true,TEXT("ResearchGoalRecommendationsTitle"));
            if(RecommendationTitle) {RecommendationTitle->SetColorAndOpacity(FSlateColor(FPaxUiTheme::Amber()));}
            int32 SuggestionIndex=0;
            for (const auto& Pick:Picked)
            {
                const auto* T=FPaxResearchCatalog::Tech(Pick.Id); if (!T) { continue; }
                const FString Label=Pick.Steps==1
                    ?FPaxLocalization::Format(TEXT("%s · %d Schritt"),*Ui(T->Name),Pick.Steps)
                    :FPaxLocalization::Format(TEXT("%s · %d Schritte"),*Ui(T->Name),Pick.Steps);
                ++SuggestionIndex;
                auto* Suggestion=Button(ResearchDetails,Label,TEXT("ResearchGoal"),Pick.Id,0,FName(*FString::Printf(TEXT("ResearchGoalSuggestion%d"),SuggestionIndex)));
                FPaxUiTheme::ApplyButton(Suggestion,EPaxUiTone::Action);
                FPaxUiTheme::SetToolTipText(Suggestion,FText::FromString(FPaxLocalization::Translate(TEXT("Als Forschungsziel setzen und den Weg automatisch abarbeiten"))));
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
        const FString Amount=Stat->Kind==EPaxResearchStatKind::Flag?(Value.Value?FPaxLocalization::Translate(TEXT("Freigeschaltet")):FPaxLocalization::Translate(TEXT("Aus")))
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
        Button(ResearchDetails,FPaxLocalization::Format(TEXT("Rumpf · %s"),*CatalogDisplayName(Hull)),TEXT("ResearchHull"),Hull.Id);
    }
    for (const auto& Module:FPaxCampaignCatalog::Modules())
    {
        if (Module.Id<1000||Module.RequiredTechId!=Tech->Id) {continue;}++Unlocks;
        Button(ResearchDetails,FPaxLocalization::Format(TEXT("Modul · %s"),*Ui(Module.Name)),TEXT("ResearchEquipment"),Module.Id);
    }
    for (const auto& Core:FPaxCampaignCatalog::Cores())
    {
        if (Core.Id<1000||Core.RequiredTechId!=Tech->Id) {continue;}++Unlocks;
        Button(ResearchDetails,FPaxLocalization::Format(TEXT("Kern · %s"),*Ui(Core.Name)),TEXT("ResearchEquipment"),Core.Id);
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
            ResearchProgress->SetText(FText::FromString(Tech?FPaxLocalization::Format(TEXT("Aktiv: %s · %d / %d FP"),*Ui(Tech->Name),Empire->ResearchProgress,Tech->ResearchCost):FPaxLocalization::Translate(TEXT("Kein Forschungsprojekt aktiv."))));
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
                ? FString::Printf(TEXT("%s · %s %d %%"), *Ui(Definition->Name), *StatusName(Project.Status), Project.ProgressPermille / 10)
                : FString::Printf(TEXT("%s · %s"), *Ui(Definition->Name), *StatusName(Project.Status));
            if (Label->GetText().ToString() != Caption) { Label->SetText(FText::FromString(Caption)); }
            Label->SetColorAndOpacity(Project.Status == EPaxResearchViewStatus::Complete
                ? FSlateColor(FPaxUiTheme::MetricColor(EPaxUiMetric::Food)) : FSlateColor::UseForeground());
        }
    }
    RefreshResearchGraph();
    if (ResearchQueueEta)
    {
        const auto Plan=Domain->GetResearchGoalQueuePlan(Player);
        int64 TotalWork=0;
        int32 StepCount=0;
        for (const auto& Entry:Plan) for (int32 StepId:Entry.Steps)
        {
            const int64 Cost=static_cast<int64>(Domain->GetResearchCostFP(Player,StepId))*24000;
            TotalWork+=FMath::Max<int64>(0,Cost-Domain->GetResearchWork(Player,StepId));
            ++StepCount;
        }
        const int64 Rate=Domain->GetResearchRateFPPerMinute(Player);
        const int32 GoalCount=static_cast<int32>(Plan.size());
        const int64 TotalSeconds=Rate>0?FMath::CeilToInt64(static_cast<double>(TotalWork)*60.0/(static_cast<double>(Rate)*240.0)):0;
        const FString Summary=Rate>0
            ?FPaxLocalization::Format(TEXT("Gesamtrestzeit: ca. %lld:%02lld Spielzeit · Ziele: %d · Schritte: %d"),
                static_cast<long long>(TotalSeconds/60),static_cast<long long>(TotalSeconds%60),GoalCount,StepCount)
            :FPaxLocalization::Format(TEXT("Gesamtrestzeit: unbekannt · Ziele: %d · Schritte: %d"),GoalCount,StepCount);
        ResearchQueueEta->SetText(FText::FromString(Summary));
    }
    const auto* Tech=FPaxResearchCatalog::Tech(SelectedResearchId);if (!Tech) {return;}
    const bool Complete=Domain->HasTech(Player,Tech->Id);
    const int32 ActualCost=Domain->GetResearchCostFP(Player,Tech->Id);
    if (ResearchCostText) {ResearchCostText->SetText(FText::FromString(FPaxLocalization::Format(TEXT("Stufe %d · %d FP · Basis %d FP"),Tech->Tier,ActualCost,Tech->CostFP)));}
    const double Work=Complete?static_cast<double>(ActualCost):Domain->GetResearchWork(Player,Tech->Id)/24000.0;
    if (ResearchRate)
    {
        FString Rate = FPaxLocalization::Format(TEXT("Forschung %.2f FP/Spielmin"), Domain->GetResearchRateFPPerMinute(Player) / 100.0);
        const uint32 AnalysisTicks = Domain->GetSalvageResearchTicksRemaining(Player);
        if (AnalysisTicks > 0)
        {
            const int32 Seconds = FMath::CeilToInt(AnalysisTicks * FPaxCampaign::TickSeconds);
            Rate += FPaxLocalization::Format(TEXT("\nBergungsanalyse +%d FP/Spielmin · %d:%02d Spielzeit"),
                static_cast<int32>(FPaxCampaign::SalvageResearchRateBonus / 100), Seconds / 60, Seconds % 60);
        }
        ResearchRate->SetText(FText::FromString(Rate));
    }
    if (ResearchProgress) {ResearchProgress->SetText(FText::FromString(FPaxLocalization::Format(TEXT("Fortschritt: %.2f / %d FP"),Work,ActualCost)));}
    if (ResearchProgressBar)
    {
        const float Percent = Complete ? 1.f : ActualCost > 0 ? static_cast<float>(FMath::Clamp(Work / ActualCost, 0., 1.)) : 0.f;
        ShowProgress(ResearchProgressBar, Percent);
    }
    const auto ResearchStartResult=Domain->CanResearch(Player,Tech->Id);
    FString Eta=FPaxLocalization::Translate(Complete?TEXT("Abgeschlossen"):TEXT("Voraussetzungen für den Forschungsbeginn prüfen"));
    const bool IsActiveProject=Empire->ResearchTechId==Tech->Id;
    if (!Complete&&!IsActiveProject&&!ResearchStartResult.Ok())
    {
        FString Missing;
        for (int32 PrerequisiteId:Tech->Prerequisites)
        {
            if (Domain->HasTech(Player,PrerequisiteId)) {continue;}
            const auto* Prerequisite=FPaxResearchCatalog::Tech(PrerequisiteId);
            const FString Name=Prerequisite?Ui(Prerequisite->Name):FString::Printf(TEXT("#%d"),PrerequisiteId);
            if (!Missing.IsEmpty()) {Missing+=TEXT(", ");}
            Missing+=Name;
        }
        Eta=!Missing.IsEmpty()
            ?FPaxLocalization::Format(TEXT("Gesperrt · Zuerst erforschen: %s"),*Missing)
            :FPaxLocalization::Format(TEXT("Gesperrt · %s"),*Availability(ResearchStartResult));
    }
    else if (!Complete&&(IsActiveProject||ResearchStartResult.Ok()))
    {
        const int64 Ticks=Domain->EstimateResearchTicks(Player,Tech->Id);
        if (IsActiveProject&&Domain->IsResearchPaused(Player)) {Eta=FPaxLocalization::Translate(TEXT("Forschung pausiert · Arbeit bleibt erhalten"));}
        else if (Ticks<0) {Eta=FPaxLocalization::Translate(TEXT("Keine aktive Forschungsausgabe · Labor prüfen"));}
        else
        {
            const int64 GameSeconds=FMath::CeilToInt64(Ticks*FPaxCampaign::TickSeconds);
            const int64 WallSeconds=FMath::CeilToInt64(Ticks*FPaxCampaign::TickSeconds/Campaign->GetSpeedFactor());
            Eta=FPaxLocalization::Format(TEXT("%s · %lld:%02lld Spielzeit · %lld:%02lld bei %s"),
                IsActiveProject?*FPaxLocalization::Translate(TEXT("Verbleibend")):*FPaxLocalization::Translate(TEXT("Voraussichtliche Dauer")),GameSeconds/60,GameSeconds%60,
                WallSeconds/60,WallSeconds%60,*UPaxCampaignSubsystem::SpeedLabel(Campaign->GetSpeed()));
        }
    }
    if (ResearchEta) {ResearchEta->SetText(FText::FromString(Eta));}
    if (ResearchStart)
    {
        const auto& Result=ResearchStartResult;
        ResearchStart->SetIsEnabled(!Complete&&Result.Ok()&&!Campaign->IsCommandPending());
        if (auto* Label=Cast<UTextBlock>(ResearchStart->GetContent()))
        {Label->SetText(FText::FromString(FPaxLocalization::Translate(Complete?TEXT("Erforscht"):Empire->ResearchTechId==Tech->Id?TEXT("Aktives Projekt"):Empire->ResearchTechId?TEXT("Zu diesem Projekt wechseln"):Work>0?TEXT("Forschung wiederaufnehmen"):TEXT("Forschung beginnen"))));}
        FPaxUiTheme::SetToolTipText(ResearchStart, FText::FromString(Availability(Result)));
    }
    if (ResearchGoal)
    {
        const bool bIsGoal=Empire->ResearchGoalTechId==Tech->Id;
        const bool bInQueue=bIsGoal||std::find(Empire->ResearchGoalQueue.begin(),Empire->ResearchGoalQueue.end(),Tech->Id)!=Empire->ResearchGoalQueue.end();
        const bool bHasQueue=Empire->ResearchGoalTechId!=0||!Empire->ResearchGoalQueue.empty();
        auto Cmd=Command(EPaxCampaignCommandKind::ResearchControl);Cmd.DefinitionId=Tech->Id;
        Cmd.X=bIsGoal?4:(bInQueue?6:(bHasQueue?5:3));
        const auto Result=Domain->CanCommand(Cmd);
        ResearchGoal->SetIsEnabled(Result.Ok()&&!Campaign->IsCommandPending());
        if (auto* Label=Cast<UTextBlock>(ResearchGoal->GetContent()))
        {Label->SetText(FText::FromString(bIsGoal?FPaxLocalization::Translate(TEXT("Forschungsziel entfernen"))
            :bInQueue?FPaxLocalization::Translate(TEXT("Aus Warteschlange entfernen"))
            :bHasQueue?FPaxLocalization::Translate(TEXT("Zur Warteschlange hinzufügen"))
            :FPaxLocalization::Translate(TEXT("Als Forschungsziel setzen"))));}
        FPaxUiTheme::SetToolTipText(ResearchGoal, FText::FromString(bInQueue?FPaxLocalization::Translate(TEXT("Das Ziel aus der Forschungsziel-Warteschlange entfernen.")):Availability(Result)));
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
    auto SetGoalOutcomeFeedback=[this](bool bEndsGoal,int32 GoalId)
    {
        const auto* Tech=FPaxResearchCatalog::Tech(GoalId);
        const FString GoalName=Tech?Ui(Tech->Name):FString();
        const FString Message=FPaxLocalization::Format(bEndsGoal?TEXT("Forschungsziel abgebrochen: %s"):TEXT("Forschungsziel entfernt: %s"),*GoalName);
        LastShellFeedback=Message;
        if (StatusText) { StatusText->SetText(FText::FromString(Message)); FPaxUiTheme::SetToolTipText(StatusText,FText::FromString(Message)); }
    };
    if (Control->Action==TEXT("ResearchControl"))
    {
        if (Control->Aux==4)
        {
            const auto* Domain=Campaign?Campaign->GetCampaign():nullptr;
            const auto* Empire=Domain?Domain->FindEmpire(Campaign->GetPlayerEmpireId()):nullptr;
            const int32 EndedGoalId=Control->Id!=0?Control->Id:(Empire?Empire->ResearchGoalTechId:0);
            const bool bEndsGoal=!Empire||Empire->ResearchGoalQueue.size()<=1;
            auto Cmd=Command(EPaxCampaignCommandKind::ResearchControl);Cmd.DefinitionId=Control->Id;Cmd.X=Control->Aux;
            if (Submit(Cmd)&&EndedGoalId!=0) { SetGoalOutcomeFeedback(bEndsGoal,EndedGoalId); }
            return true;
        }
        auto Cmd=Command(EPaxCampaignCommandKind::ResearchControl);Cmd.DefinitionId=Control->Id;Cmd.X=Control->Aux;Submit(Cmd);return true;
    }
    if (Control->Action==TEXT("ResearchGoal"))
    {
        const auto* Domain=Campaign?Campaign->GetCampaign():nullptr;
        const auto* Empire=Domain?Domain->FindEmpire(Campaign->GetPlayerEmpireId()):nullptr;
        if(!Domain||!Empire)return true;
        const bool bIsHead=Empire->ResearchGoalTechId==Control->Id;
        const bool bInQueue=bIsHead||std::find(Empire->ResearchGoalQueue.begin(),Empire->ResearchGoalQueue.end(),Control->Id)!=Empire->ResearchGoalQueue.end();
        const bool bHasQueue=Empire->ResearchGoalTechId!=0||!Empire->ResearchGoalQueue.empty();
        const bool bEndsGoal=bIsHead&&Empire->ResearchGoalQueue.size()<=1;
        auto Cmd=Command(EPaxCampaignCommandKind::ResearchControl);Cmd.DefinitionId=Control->Id;
        Cmd.X=bIsHead?4:(bInQueue?6:(bHasQueue?5:3));
        if (Submit(Cmd)&&(bIsHead||bInQueue)) { SetGoalOutcomeFeedback(bEndsGoal,Control->Id); }
        return true;
    }
    if (Control->Action==TEXT("ResearchQueueMove"))
    {
        auto Cmd=Command(EPaxCampaignCommandKind::ResearchControl);Cmd.DefinitionId=Control->Id;Cmd.X=7;Cmd.Y=Control->Aux;Submit(Cmd);return true;
    }
    if (Control->Action==TEXT("ResearchQueueRemove"))
    {
        const auto* Domain=Campaign?Campaign->GetCampaign():nullptr;
        const auto* Empire=Domain?Domain->FindEmpire(Campaign->GetPlayerEmpireId()):nullptr;
        const bool bEndsGoal=Empire&&(Empire->ResearchGoalTechId==Control->Id)&&Empire->ResearchGoalQueue.size()<=1;
        auto Cmd=Command(EPaxCampaignCommandKind::ResearchControl);Cmd.DefinitionId=Control->Id;Cmd.X=6;
        if (Submit(Cmd)) { SetGoalOutcomeFeedback(bEndsGoal,Control->Id); }
        return true;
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
        BuildingOfferToReveal.Reset();
        if (Found!=Offers.end() && !YardJobToReveal.IsSet())
        { BuildingOfferToReveal=FPlanetBuildingTarget{Planet->Id,DefinitionId}; }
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
        ShowUiFeedback(FPaxLocalization::Format(TEXT("Entwurf bleibt erhalten: %s"), *Ui(Result.Message)));
        RefreshPage();return false;
    }
    Draft=MoveTemp(Candidate);DesignNameInput=nullptr;OnDraftDesignChanged.Broadcast();RefreshPage();return true;
}

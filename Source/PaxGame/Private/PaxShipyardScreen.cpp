#include "PaxAppShellWidget.h"
#include "PaxHullPanel.h"
#include "PaxCatalogPresentation.h"
#include "PaxCampaignSubsystem.h"
#include "PaxShellActionButton.h"
#include "PaxUiTheme.h"
#include "PaxGameUserSettings.h"
#include "Engine/Engine.h"
#include "Blueprint/WidgetTree.h"
#include "Components/EditableTextBox.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/Image.h"
#include "Components/ScaleBox.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"

namespace
{
    FString Ui(const std::string& Value) {return UTF8_TO_TCHAR(Value.c_str());}
    FString Seconds(int32 Ticks) {return FString::Printf(TEXT("%.1f s"),Ticks*FPaxCampaign::TickSeconds);}
    FString PlanetName(const FPaxCampaignState& State,const FPaxCampaignPlanet& Planet)
    {
        for (const auto& System:State.Systems) {if (System.Id==Planet.SystemId) {return FString::Printf(TEXT("%s %d"),*Ui(System.Name),Planet.OrbitIndex+1);}}
        return FString::Printf(TEXT("System %d / Planet %d"),Planet.SystemId,Planet.OrbitIndex+1);
    }
    FString YardJobLabel(const FPaxCampaign& Domain,const FPaxCampaignJob& Job)
    {
        const auto* Planet=Domain.FindPlanet(Job.PlanetId);
        const FString Location=Planet ? PlanetName(Domain.GetState(),*Planet) : FString::Printf(TEXT("#%d"),Job.PlanetId);
        const FString Remaining=Seconds(Job.RemainingTicks);
        if (Job.Kind==EPaxCampaignJobKind::Building)
        {
            const auto* Building=FPaxCampaignCatalog::Building(Job.DefinitionId);
            const FString Name=Building ? Ui(Building->Name) : FString::Printf(TEXT("#%d"),Job.DefinitionId);
            return FPaxLocalization::Format(TEXT("Bau: %s · %s · %s"),*Name,*Location,*Remaining);
        }
        const auto* Design=Domain.FindDesign(Job.DesignId,Job.DesignRevision);
        const FString Name=Design ? Ui(Design->Name) : FString::Printf(TEXT("#%d"),Job.DesignId);
        return FPaxLocalization::Format(Job.Kind==EPaxCampaignJobKind::Refit
            ? TEXT("Umrüstung: %s · R%d · %s · %s") : TEXT("Neubau: %s · R%d · %s · %s"),
            *Name,Job.DesignRevision,*Location,*Remaining);
    }
}

void UPaxAppShellWidget::RefreshShipyardJobTimes()
{
    if (!Campaign || ShipyardJobReadouts.IsEmpty()) { return; }
    for (const auto& Job : Campaign->GetCampaign()->GetState().Jobs)
    {
        if (UTextBlock* Readout = ShipyardJobReadouts.FindRef(Job.Id).Get())
        {
            const FString Caption = YardJobLabel(*Campaign->GetCampaign(),Job);
            if (Readout->GetText().ToString() != Caption) { Readout->SetText(FText::FromString(Caption)); }
        }
    }
}

void UPaxAppShellWidget::BuildShipyard()
{
    ShipyardJobReadouts.Reset();
    auto* Body=Bodies[EPaxAppScreen::Shipyard].Get();
    const auto* Domain=Campaign?Campaign->GetCampaign():nullptr;if (!Domain) {return;}
    const auto& State=Domain->GetState();const int32 Player=Campaign->GetPlayerEmpireId();
    DesignNameInput=nullptr;DesignSummary=nullptr;DesignSave=nullptr;PreviewImage=nullptr;
    DesignCostValues.Reset();
    const float UiScale = GEngine && UPaxGameUserSettings::GetPaxSettings() ? UPaxGameUserSettings::GetPaxSettings()->GetTextScale() : 1.f;
    const float LayoutW = LastLayoutSize.X > 400.f ? static_cast<float>(LastLayoutSize.X) : (bCompactViewport ? 1129.f : 1506.f);
    const float BaseCol = bCompactViewport ? 270.f : 290.f;
    const float PreviewNeed = 280.f * UiScale;
    const float PairAvailable = FMath::Max(BaseCol * 1.8f, LayoutW - 105.f - PreviewNeed);
    const float ColumnScale = UiScale > 1.f ? FMath::Clamp(FMath::Min(UiScale, (PairAvailable * .5f - 12.f) / BaseCol), .9f, UiScale) : 1.f;
    const auto WrapButtonLabel = [](UPaxShellActionButton* Control, float WrapWidth)
    {
        if (!Control) { return; }
        if (auto* Label = Cast<UTextBlock>(Control->GetContent()))
        {
            Label->SetAutoWrapText(false);
            Label->SetWrappingPolicy(ETextWrappingPolicy::AllowPerCharacterWrapping);
            Label->SetWrapTextAt(FMath::Max(120.f, WrapWidth));
            Label->SetTextOverflowPolicy(ETextOverflowPolicy::Clip);
        }
    };
    const float EditorWidth = (bCompactViewport ? 270.f : 290.f) * ColumnScale;
    const float PartsWidth = (bCompactViewport ? 270.f : 290.f) * ColumnScale;
    const float EditorWrapWidth = EditorWidth - 56.f;
    const float PartsWrapWidth = PartsWidth - 56.f;
    const float PreviewWrapWidth = FMath::Max(160.f, static_cast<float>(LastLayoutSize.X) - 190.f - EditorWidth - PartsWidth);
    Heading(Body,TEXT("Werft & Schiffsentwürfe"),TEXT("Entwurf und Auftragsverwaltung haben eigene Arbeitsflächen. Angenommene Bauaufträge behalten ihre gespeicherte Revision."));
    auto* Tabs=WidgetTree->ConstructWidget<UHorizontalBox>();
    Body->AddChildToVerticalBox(Tabs)->SetPadding(FMargin(0,0,0,4));
    for (int32 Index=0;Index<2;++Index)
    {
        auto* Cell=WidgetTree->ConstructWidget<UVerticalBox>();
        auto* TabLayout=Tabs->AddChildToHorizontalBox(Cell);TabLayout->SetSize(FSlateChildSize(ESlateSizeRule::Fill));TabLayout->SetPadding(FMargin(Index?6:0,0,Index?0:6,0));
        auto* Tab=Button(Cell,Index?TEXT("Bau & Umrüstung"):TEXT("Entwurf"),TEXT("ShipyardView"),Index);
        FPaxUiTheme::ApplyButton(Tab,EPaxUiTone::Navigation,bShipyardBuildView==(Index==1));
    }
    if (bShipyardBuildView)
    {
        auto* BuildRow = Columns(Body);
        auto* Yard = Column(BuildRow, (bCompactViewport?250.f:270.f)*ColumnScale);
        Heading(Yard, TEXT("Standort"), TEXT("Der Auftrag gehört dem ausgewählten Planeten."));
        Text(Yard,FString::Printf(TEXT("Effektive Werftkapazität: %d Slots"),Domain->GetShipyardMaxHullSlots(Player,SelectedPlanetId)),16,true);
        for (const auto& Planet : State.Planets)
        {
            if (Planet.OwnerEmpireId == Player) { Button(Yard, (Planet.Id == SelectedPlanetId ? TEXT("✓ ") : TEXT("")) + PlanetName(State, Planet), TEXT("YardPlanet"), Planet.Id); }
        }
        auto* Orders = Column(BuildRow);
        Heading(Orders, TEXT("Gespeicherte Revision auswählen"), TEXT("Ein Bauauftrag bindet genau die hier angegebene Revision."));
        for (const auto& Design : State.Designs)
        {
            if (Design.OwnerEmpireId != Player) { continue; }
            Button(Orders, FString::Printf(TEXT("%s%s · #%d / R%d"), Design.Id == SelectedDesignId && Design.Revision == SelectedDesignRevision ? TEXT("✓ ") : TEXT(""), *Ui(Design.Name), Design.Id, Design.Revision), TEXT("SelectDesign"), Design.Id, Design.Revision);
        }
        auto ShipCommand = Command(EPaxCampaignCommandKind::Ship);
        const auto BuildResult = Domain->CanCommand(ShipCommand);
        if (const auto* Chosen = Domain->FindDesign(SelectedDesignId, SelectedDesignRevision))
        {
            AddCostReadout(Orders, Domain->DesignCost(*Chosen));
        }
        auto* Build = Button(Orders, TEXT("Schiff bauen"), TEXT("BuildShip"), 0, 0, NAME_None, BuildResult.Ok(), Availability(BuildResult));
        BindWorkspaceGate(Build, ShipCommand, Text(Orders, Availability(BuildResult), 14, true));
        auto* Refit = Column(BuildRow, (bCompactViewport?280.f:300.f)*ColumnScale);
        Heading(Refit, TEXT("Eigene Schiffe umrüsten"), TEXT("Nur eigene Schiffe am Standort mit passendem Rumpf."));
        for (const auto& Ship : State.Ships)
        {
            if (Ship.OwnerEmpireId != Player || Ship.Hull <= 0) { continue; }
            auto Cmd = Command(EPaxCampaignCommandKind::Refit);
            Cmd.ShipId = Ship.Id;
            const auto Result = Domain->CanCommand(Cmd);
            auto* RefitShip = Button(Refit, FString::Printf(TEXT("Schiff #%d · R%d umrüsten"), Ship.Id, Ship.DesignRevision),
                TEXT("Refit"), Ship.Id, 0, NAME_None, Result.Ok(), Availability(Result));
            BindWorkspaceGate(RefitShip, Cmd, Text(Refit, Availability(Result), 14, true));
        }
        for (const auto& Job : State.Jobs)
        {
            if (Job.OwnerEmpireId != Player) { continue; }
            ShipyardJobReadouts.Add(Job.Id, Text(Orders, YardJobLabel(*Domain,Job), 14, true,
                FName(*FString::Printf(TEXT("ShipyardJob%d"),Job.Id))));
            if (State.Setup.ColonyManagementVersion == 1)
            {
                auto CancelCmd = Command(EPaxCampaignCommandKind::CancelJob);
                CancelCmd.PlanetId = 0; CancelCmd.DefinitionId = Job.Id;
                const auto CancelResult = Domain->CanCommand(CancelCmd);
                const auto Refund = Domain->GetCancelRefund(Job.Id);
                const FString Reason = CancelResult.Ok()
                    ? FPaxLocalization::Format(TEXT("Erstattung: %d Energie · %d Legierungen · %d Credits"), Refund.Energy, Refund.Alloys, Refund.Influence)
                    : Availability(CancelResult);
                Button(Orders, TEXT("Auftrag stornieren"), TEXT("CancelJob"), Job.Id, 0, NAME_None, CancelResult.Ok(), Reason);
            }
        }
        return;
    }
    auto* Row = Columns(Body);
    UVerticalBox* EditorHeader=nullptr;
    auto* Editor = Column(Row, EditorWidth, &EditorHeader);
    Heading(EditorHeader, Draft.Id ? TEXT("Entwurfsrevision") : TEXT("Neuer Entwurf"), Draft.Id ? FString::Printf(TEXT("Entwurf #%d · bearbeitete Vorlage Revision %d"), Draft.Id, Draft.Revision) : TEXT("Eigener Name, Rumpf, separater Kern und Module."));
    DesignNameInput = Input(EditorHeader, Ui(Draft.Name), TEXT("Name des Entwurfs"), TEXT("CampaignDesignName"));
    DesignNameInput->OnTextCommitted.AddDynamic(this, &UPaxAppShellWidget::HandleDesignNameCommitted);
    DesignSave = Button(EditorHeader, Draft.Id ? TEXT("Neue Revision speichern") : TEXT("Entwurf speichern"), TEXT("SaveDesign"), 0, 0, TEXT("CampaignSaveDesign"));
    WrapButtonLabel(DesignSave, EditorWrapWidth);
    Text(Editor, TEXT("Module im Entwurf"), 20);
    for (int32 Index = 0; Index < static_cast<int32>(Draft.ModuleIds.size()); ++Index)
    {
        const auto* Module = FPaxCampaignCatalog::Module(Draft.ModuleIds[Index]);
        auto* RemoveButton = Button(Editor, FString::Printf(TEXT("%d · %s entfernen"), Index + 1, Module ? *Ui(Module->Name) : TEXT("Unbekannt")), TEXT("RemoveModule"), Index);
        WrapButtonLabel(RemoveButton, EditorWrapWidth);
    }
    if (Draft.ModuleIds.empty()) { Text(Editor, TEXT("Noch keine Module ausgewählt."), 14, true); }
    DesignSummary = Text(Editor, TEXT(""));
    auto* MainCosts = WidgetTree->ConstructWidget<UHorizontalBox>();
    Editor->AddChildToVerticalBox(MainCosts);
    DesignCostValues.Add(AddMetric(MainCosts, TEXT("Energie"), EPaxUiMetric::Energy, 16, true));
    DesignCostValues.Add(AddMetric(MainCosts, TEXT("Legierungen"), EPaxUiMetric::Alloys, 16, true));
    auto* ExtraCosts = WidgetTree->ConstructWidget<UHorizontalBox>();
    Editor->AddChildToVerticalBox(ExtraCosts);
    DesignCostValues.Add(AddMetric(ExtraCosts, CampaignCurrencyCaption(), EPaxUiMetric::Influence, 16, true,
        TEXT("ShipyardCurrencyCostValue"), TEXT("ShipyardCurrencyCostLabel")));
    DesignCostValues.Add(AddMetric(ExtraCosts, TEXT("Forschung"), EPaxUiMetric::Research, 16, true));
    if(!DesignComparisonText)
    {DesignComparisonText=Text(Editor,TEXT(""),14,true);DesignComparisonText->Rename(TEXT("DesignComparison"),WidgetTree.Get());}
    else {DesignComparisonText->RemoveFromParent();Editor->AddChildToVerticalBox(DesignComparisonText);}
    auto* NewDesignButton = Button(Editor, TEXT("Leeren Entwurf beginnen"), TEXT("NewDesign"));
    WrapButtonLabel(NewDesignButton, EditorWrapWidth);
    if(bHasPreservedWorkingDraft) {auto* RestoreButton = Button(Editor,TEXT("Vorherigen Entwurf wiederherstellen"),TEXT("RestoreWorkingDraft")); WrapButtonLabel(RestoreButton, EditorWrapWidth);}
    auto* Preview = Column(Row);
    Heading(Preview, TEXT("Schiffsvorschau"), TEXT("Vorschau drehen und zoomen. Die aktuelle Ausrüstung wird bei Änderungen neu dargestellt."));
    PreviewImage = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass(), TEXT("CampaignShipPreview"));
    PreviewImage->SetVisibility(ESlateVisibility::HitTestInvisible);
    auto* PreviewSize = WidgetTree->ConstructWidget<USizeBox>();
    PreviewSize->SetHeightOverride(bCompactViewport?280:410);
    auto* PreviewScale = WidgetTree->ConstructWidget<UScaleBox>();
    PreviewScale->SetStretch(EStretch::ScaleToFit);
    PreviewScale->SetContent(PreviewImage);
    auto* PreviewFrame=WidgetTree->ConstructWidget<UPaxHullPanel>(UPaxHullPanel::StaticClass(),TEXT("ShipyardPreviewBay"));
    FPaxUiTheme::ApplyPanel(PreviewFrame,true);
    PreviewFrame->SetPadding(FMargin(4));
    PreviewFrame->SetContent(PreviewScale);
    PreviewSize->SetContent(PreviewFrame);
    Preview->AddChildToVerticalBox(PreviewSize);
    SetShipPreview(PreviewTexture);
    const auto AddPreviewControl=[this,Preview](const FString& Label,FName Action,int32 Value)
    {
        Button(Preview,Label,Action,Value);
    };
    if (UiScale > 1.1f)
    {
        // Large text stacks the orbit controls so every caption stays readable
        // inside the remaining preview column.
        AddPreviewControl(TEXT("↶ Drehen"),TEXT("PreviewRotate"),-20);
        AddPreviewControl(TEXT("Drehen ↷"),TEXT("PreviewRotate"),20);
        AddPreviewControl(TEXT("Näher"),TEXT("PreviewZoom"),1);
        AddPreviewControl(TEXT("Weiter"),TEXT("PreviewZoom"),-1);
    }
    else
    {
        auto* PreviewControls=WidgetTree->ConstructWidget<UHorizontalBox>();
        Preview->AddChildToVerticalBox(PreviewControls)->SetPadding(FMargin(-3,0,-3,0));
        auto AddControl=[this,PreviewControls](const FString& Label,FName Action,int32 Value)
        {
            auto* Cell=WidgetTree->ConstructWidget<UVerticalBox>();
            auto* ControlLayout=PreviewControls->AddChildToHorizontalBox(Cell);
            ControlLayout->SetSize(FSlateChildSize(ESlateSizeRule::Fill));ControlLayout->SetPadding(FMargin(3,0));
            Button(Cell,Label,Action,Value);
        };
        AddControl(TEXT("↶ Drehen"),TEXT("PreviewRotate"),-20);
        AddControl(TEXT("Drehen ↷"),TEXT("PreviewRotate"),20);
        AddControl(TEXT("Näher"),TEXT("PreviewZoom"),1);
        AddControl(TEXT("Weiter"),TEXT("PreviewZoom"),-1);
    }
    Text(Preview, TEXT("Gespeicherte Entwürfe"), 21);
    for (const auto& Design : State.Designs)
    {
        if (Design.OwnerEmpireId != Player || Domain->FindDesign(Design.Id)->Revision != Design.Revision) { continue; }
        auto* EditButton = Button(Preview, FString::Printf(TEXT("%s · #%d / R%d"), *Ui(Design.Name), Design.Id, Design.Revision), TEXT("EditDesign"), Design.Id, Design.Revision);
        WrapButtonLabel(EditButton, PreviewWrapWidth);
    }
    UVerticalBox* PartsHeader = nullptr;
    auto* Parts = Column(Row, PartsWidth, &PartsHeader);
    Heading(PartsHeader, TEXT("Bauteile"), TEXT("Gesperrte Forschung bleibt sichtbar."));
    const auto MatchesFilter=[](EPaxCampaignModuleKind Kind,int32 Filter)
    {
        switch(Filter)
        {
        case 1: return Kind==EPaxCampaignModuleKind::Weapon;
        case 2: return Kind==EPaxCampaignModuleKind::Shield||Kind==EPaxCampaignModuleKind::Armour;
        case 3: return Kind==EPaxCampaignModuleKind::Engine;
        case 4: return Kind==EPaxCampaignModuleKind::Command||Kind==EPaxCampaignModuleKind::Sensor;
        default: return true;
        }
    };
    const TCHAR* FilterLabels[]={TEXT("Alle"),TEXT("Waffen"),TEXT("Schutz"),TEXT("Antrieb"),TEXT("Spezial")};
    int32 FilterCounts[5]={};
    for (const auto& Module:FPaxCampaignCatalog::Modules())
    {
        if ((Module.Id>=1000)!=State.Setup.bExpandedCatalog) {continue;}
        ++FilterCounts[0];
        for (int32 Filter=1;Filter<5;++Filter) {if (MatchesFilter(Module.Kind,Filter)) {++FilterCounts[Filter];}}
    }
    PartsFilter=FMath::Clamp(PartsFilter,0,4);
    PartsPage=FMath::Clamp(PartsPage,0,FMath::Max(0,(FilterCounts[PartsFilter]-1)/12));
    // The role filter is a pinned toolbar: it stays visible while the parts
    // catalog scrolls, so the module list never loses its active filter context.
    const auto AddFilterRow=[&](const TArray<int32>& Filters)
    {
        auto* FilterRow=WidgetTree->ConstructWidget<UHorizontalBox>();
        PartsHeader->AddChildToVerticalBox(FilterRow)->SetPadding(FMargin(0,0,0,2));
        for (const int32 Filter:Filters)
        {
            auto* Cell=WidgetTree->ConstructWidget<UVerticalBox>();
            auto* CellLayout=FilterRow->AddChildToHorizontalBox(Cell);
            CellLayout->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
            CellLayout->SetPadding(FMargin(2,0));
            const FString Label=FString::Printf(TEXT("%s %d"),FilterLabels[Filter],FilterCounts[Filter]);
            const FString Hint=FString::Printf(TEXT("Filter: %s · %d Module im Katalog. Gesperrte Forschung bleibt sichtbar."),FilterLabels[Filter],FilterCounts[Filter]);
            auto* Choice=Button(Cell,Label,TEXT("PartsFilter"),Filter,0,NAME_None,true,Hint);
            WrapButtonLabel(Choice, FMath::Max(80.f, (PartsWidth - 52.f) * .5f));
            FPaxUiTheme::ApplyButton(Choice,EPaxUiTone::Navigation,PartsFilter==Filter);
        }
    };
    AddFilterRow({0,1});
    AddFilterRow({2,3});
    AddFilterRow({4});
    if (InspectedPartId)
    {
        FString Name;
        if (InspectedPartKind==EUnlockKind::Hull) {if (const auto* Part=FPaxCampaignCatalog::Hull(InspectedPartId)) {Name=CatalogDisplayName(*Part);}}
        else if (InspectedPartKind==EUnlockKind::Core) {if (const auto* Part=FPaxCampaignCatalog::Core(InspectedPartId)) {Name=Ui(Part->Name);}}
        else if (const auto* Part=FPaxCampaignCatalog::Module(InspectedPartId)) {Name=Ui(Part->Name);}
        Text(Parts,TEXT("Aus Forschung: ")+Name,17,true);
        WrapButtonLabel(Button(Parts,TEXT("In Entwurf übernehmen"),TEXT("ApplyInspectedPart"),InspectedPartId), PartsWrapWidth);
        if(InspectedPartKind==EUnlockKind::Hull)
        {
            const auto* TargetHull=FPaxCampaignCatalog::Hull(InspectedPartId);
            const bool Known=TargetHull&&Domain->HasTech(Player,TargetHull->RequiredTechId)&&!bHasPreservedWorkingDraft;
            WrapButtonLabel(Button(Parts,TEXT("Neuen Entwurf mit diesem Rumpf"),TEXT("NewHullDraft"),InspectedPartId,0,NAME_None,Known,TargetHull?TechRequirement(TargetHull->RequiredTechId):TEXT("Rumpf fehlt")), PartsWrapWidth);
        }
        Text(Parts,TEXT("Bisherige Teile bleiben erhalten. Bei fehlender Forschung oder unpassender Ausstattung bleibt der Entwurf unverändert."),13,true);
    }
    Text(Parts, TEXT("Rümpfe"), 21);
    const auto PlayerRaceKey=Domain->GetEmpireRaceKey(Player);
    for (const auto& Hull : FPaxCampaignCatalog::Hulls(State.Setup.CombatBalanceVersion))
    {
        if ((Hull.Id>=1000)!=State.Setup.bExpandedCatalog) {continue;}
        if (State.Setup.bExpandedCatalog&&!Hull.RaceKey.empty()&&Hull.RaceKey!=PlayerRaceKey) {continue;}
        const auto HullGate=Domain->CanDesign(Player,Draft.Name,Hull.Id,Draft.CoreId,{},Draft.Id);
        auto* HullChoice=Button(Parts, (Draft.HullId == Hull.Id ? TEXT("✓ ") : TEXT("")) + CatalogDisplayName(Hull), TEXT("Hull"), Hull.Id, 0, NAME_None,HullGate.Ok(),Availability(HullGate));
        WrapButtonLabel(HullChoice, PartsWrapWidth);
        if (InspectedPartKind==EUnlockKind::Hull&&InspectedPartId==Hull.Id) {FPaxUiTheme::ApplyButton(HullChoice,EPaxUiTone::Navigation,true);}
        FPaxUiTheme::SetToolTipText(HullChoice, FText::FromString(FString::Printf(TEXT("%s\n%d Modulplätze · Masse %d\n%s\n%s"),*CatalogDisplayDescription(Hull),Hull.ModuleSlots,Hull.Mass,*TechRequirement(Hull.RequiredTechId),*Availability(HullGate))));
    }
    Text(Parts, TEXT("Kerne · eigener Platz"), 21);
    for (const auto& Core : FPaxCampaignCatalog::Cores())
    {
        if ((Core.Id>=1000)!=State.Setup.bExpandedCatalog) {continue;}
        auto* CoreChoice=Button(Parts, (Draft.CoreId == Core.Id ? TEXT("✓ ") : TEXT("")) + Ui(Core.Name), TEXT("Core"), Core.Id, 0, NAME_None, Domain->HasTech(Player, Core.RequiredTechId), TechRequirement(Core.RequiredTechId));
        WrapButtonLabel(CoreChoice, PartsWrapWidth);
        if (InspectedPartKind==EUnlockKind::Core&&InspectedPartId==Core.Id) {FPaxUiTheme::ApplyButton(CoreChoice,EPaxUiTone::Navigation,true);}
        Text(Parts, FString::Printf(TEXT("Leistung %d · %s"), Core.PowerOutput, *TechRequirement(Core.RequiredTechId)), 14, true);
    }
    Text(Parts, TEXT("Module hinzufügen"), 21);
    const int32 VisibleModuleCount=FilterCounts[PartsFilter];
    if (VisibleModuleCount==0)
    {
        Text(Parts,FString::Printf(TEXT("Keine Module im Filter %s."),FilterLabels[PartsFilter]),14,true,TEXT("ShipyardPartsSummary"));
    }
    else
    {
        Text(Parts,FString::Printf(TEXT("Module %d–%d von %d · Filter %s"),PartsPage*12+1,FMath::Min((PartsPage+1)*12,VisibleModuleCount),VisibleModuleCount,FilterLabels[PartsFilter]),14,true,TEXT("ShipyardPartsSummary"));
    }
    int32 ModuleIndex=0;
    for (const auto& Module : FPaxCampaignCatalog::Modules())
    {
        if ((Module.Id>=1000)!=State.Setup.bExpandedCatalog||!MatchesFilter(Module.Kind,PartsFilter)) {continue;}
        const int32 ThisIndex=ModuleIndex++;
        if (ThisIndex<PartsPage*12||ThisIndex>=(PartsPage+1)*12) {continue;}
        auto Candidate = Draft.ModuleIds;
        Candidate.push_back(Module.Id);
        const auto Result = Domain->CanDesign(Player, Draft.Name, Draft.HullId, Draft.CoreId, Candidate, Draft.Id);
        auto* ModuleChoice=Button(Parts, TEXT("+ ") + Ui(Module.Name), TEXT("Module"), Module.Id, 0, NAME_None, Result.Ok(), Availability(Result));
        WrapButtonLabel(ModuleChoice, PartsWrapWidth);
        if (InspectedPartKind==EUnlockKind::Module&&InspectedPartId==Module.Id) {FPaxUiTheme::ApplyButton(ModuleChoice,EPaxUiTone::Navigation,true);}
        Text(Parts, FString::Printf(TEXT("Verbrauch %d · %s"), Module.PowerDraw, *TechRequirement(Module.RequiredTechId)), 14, true);
        Text(Parts, CatalogDisplayDescription(Module) + TEXT(" · ") + Availability(Result), 14, true);
    }
    if (VisibleModuleCount>12)
    {
        Button(Parts,TEXT("Vorherige Module"),TEXT("PartsPage"),-1,0,NAME_None,PartsPage>0);
        Button(Parts,TEXT("Weitere Module"),TEXT("PartsPage"),1,0,NAME_None,(PartsPage+1)*12<VisibleModuleCount);
    }
    RefreshDraftSummary();

}

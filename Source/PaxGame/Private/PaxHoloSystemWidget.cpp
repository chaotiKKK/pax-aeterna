#include "PaxHoloSystemWidget.h"
#include "PaxHullPanel.h"
#include "PaxCampaignSubsystem.h"
#include "PaxGalaxyMapActor.h"
#include "PaxGalaxyPlayerController.h"
#include "PaxOrbitCamera.h"
#include "PaxCampaignVisualsActor.h"
#include "PaxHoloTableActor.h"
#include "PaxSolarAppearance.h"
#include "PaxShellActionButton.h"
#include "PaxUiTheme.h"
#include "PaxInterfacePaint.h"
#include "PaxTextBlock.h"
#include "PaxSystemProjection.h"
#include "Blueprint/WidgetTree.h"
#include "Blueprint/WidgetLayoutLibrary.h"
#include "Blueprint/SlateBlueprintLibrary.h"
#include "Components/Border.h"
#include "Components/ButtonSlot.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/CheckBox.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/Image.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Components/WidgetSwitcher.h"
#include "Engine/GameViewportClient.h"
#include "Engine/LocalPlayer.h"
#include "GameFramework/PlayerController.h"
#include "Rendering/DrawElements.h"
#include "SceneView.h"

namespace
{
    FString Ui(const std::string& Value) {return UTF8_TO_TCHAR(Value.c_str());}
    FVector2D NearestPoint(const FBox2D& Box,const FVector2D& Point)
    {
        return FVector2D(FMath::Clamp(Point.X,Box.Min.X,Box.Max.X),FMath::Clamp(Point.Y,Box.Min.Y,Box.Max.Y));
    }
    bool Displayed(const UWidget* Widget)
    {
        for (const UWidget* Branch=Widget;Branch;Branch=Branch->GetParent())
        {
            if (!Branch->IsVisible()) {return false;}
            const auto* Switch=Cast<UWidgetSwitcher>(Branch->GetParent());
            if (Switch&&Switch->GetActiveWidget()!=Branch) {return false;}
        }
        return true;
    }
    FCheckBoxStyle LayerStyle()
    {
        FCheckBoxStyle Style;Style.CheckBoxType=ESlateCheckBoxType::ToggleButton;
        const FButtonStyle Row = FPaxUiTheme::ButtonStyle(EPaxUiTone::Navigation);
        Style.UncheckedImage=Row.Normal;Style.UncheckedHoveredImage=Row.Hovered;Style.UncheckedPressedImage=Row.Pressed;
        Style.CheckedImage=FPaxUiTheme::PanelBrush();Style.CheckedImage.TintColor=FSlateColor(FPaxUiTheme::Steel());
        Style.CheckedImage.OutlineSettings.Color=FSlateColor(FPaxUiTheme::Cyan());Style.CheckedImage.OutlineSettings.Width=1.5f;
        Style.CheckedHoveredImage=Style.CheckedImage;Style.CheckedPressedImage=Style.CheckedImage;
        Style.CheckedForeground=FSlateColor(FPaxUiTheme::Ivory());Style.CheckedHoveredForeground=Style.CheckedForeground;Style.CheckedPressedForeground=Style.CheckedForeground;Style.Padding=FMargin(5,3);return Style;
    }
}

TSharedRef<SWidget> UPaxHoloSystemWidget::RebuildWidget()
{
    SetVisibility(ESlateVisibility::SelfHitTestInvisible);
    if (WidgetTree&&!WidgetTree->RootWidget) {BuildInstruments();}
    return Super::RebuildWidget();
}
UTextBlock* UPaxHoloSystemWidget::Label(const FString& Value,int32 Size,bool bSecondary)
{
    auto* Text=WidgetTree->ConstructWidget<UPaxTextBlock>();FPaxUiTheme::ApplyText(Text,Size,bSecondary);
    Text->SetText(FText::FromString(Value));Text->SetAutoWrapText(true);return Text;
}
UBorder* UPaxHoloSystemWidget::Panel()
{
    auto* Frame=WidgetTree->ConstructWidget<UPaxHullPanel>();FPaxUiTheme::ApplyPanel(Frame);
    Frame->SetPadding(FMargin(4));Panels.Add(Frame);return Frame;
}
UPaxShellActionButton* UPaxHoloSystemWidget::Action(const FString& Value,FName Kind,int32 Id,FName WidgetName)
{
    auto* Control=WidgetTree->ConstructWidget<UPaxShellActionButton>(UPaxShellActionButton::StaticClass(),WidgetName);
    FPaxUiTheme::ApplyButton(Control);Control->InitializeAction(Kind,Id);Control->Activated.BindUObject(this,&UPaxHoloSystemWidget::HandleAction);
    auto* Text=Label(Value,12);Text->SetAutoWrapText(false);Text->SetTextOverflowPolicy(ETextOverflowPolicy::Ellipsis);Text->SetJustification(ETextJustify::Center);
    Text->SetColorAndOpacity(FSlateColor::UseForeground());
    Control->SetContent(Text);
    if (Kind==TEXT("Camera"))
    {if (auto* ContentLayout=Cast<UButtonSlot>(Text->Slot)) {ContentLayout->SetPadding(FMargin(3,4));ContentLayout->SetHorizontalAlignment(HAlign_Fill);ContentLayout->SetVerticalAlignment(VAlign_Center);}}
    FPaxUiTheme::SetToolTipText(Control, FText::FromString(Value));return Control;
}
void UPaxHoloSystemWidget::BuildInstruments()
{
    Instruments=WidgetTree->ConstructWidget<UCanvasPanel>();WidgetTree->RootWidget=Instruments;
    Instruments->SetVisibility(ESlateVisibility::SelfHitTestInvisible);SetClipping(EWidgetClipping::ClipToBounds);
    auto Place=[this](UWidget* Widget,FVector2D Anchor,FVector2D Alignment,FVector2D Position)
    {auto* Layout=Instruments->AddChildToCanvas(Widget);Layout->SetAnchors(FAnchors(Anchor.X,Anchor.Y));Layout->SetAlignment(Alignment);Layout->SetPosition(Position);Layout->SetAutoSize(true);};
    StarInspector=Panel();StarInspector->SetPadding(FMargin(8));auto* InspectorSize=WidgetTree->ConstructWidget<USizeBox>();InspectorSize->SetWidthOverride(276);InspectorSize->SetContent(StarInspector);
    Place(InspectorSize,FVector2D(1,0),FVector2D(1,0),FVector2D(-4,4));
    auto* Facts=WidgetTree->ConstructWidget<UVerticalBox>();StarInspector->SetContent(Facts);
    StarName=WidgetTree->ConstructWidget<UPaxTextBlock>(UPaxTextBlock::StaticClass(),TEXT("HoloStarName"));FPaxUiTheme::ApplyText(StarName,20);StarName->SetAutoWrapText(true);Facts->AddChildToVerticalBox(StarName);
    StarFacts=Label(TEXT(""),12);StarFacts->SetWrapTextAt(258);Facts->AddChildToVerticalBox(StarFacts)->SetPadding(FMargin(0,6));
    Facts->AddChildToVerticalBox(Action(TEXT("Schließen"),TEXT("CloseStar"),0,TEXT("HoloCloseStar")));
    auto* ModePanel=Panel();auto* ModeSize=WidgetTree->ConstructWidget<USizeBox>();ModeSize->SetMinDesiredWidth(192);ModeSize->SetContent(ModePanel);Place(ModeSize,FVector2D(0,0),FVector2D(0,0),FVector2D(4,4));
    auto* Modes=WidgetTree->ConstructWidget<UVerticalBox>();ModePanel->SetContent(Modes);ScaleLabel=WidgetTree->ConstructWidget<UPaxTextBlock>(UPaxTextBlock::StaticClass(),TEXT("HoloScaleLabel"));FPaxUiTheme::ApplyText(ScaleLabel,11,true);ScaleLabel->SetAutoWrapText(true);Modes->AddChildToVerticalBox(ScaleLabel);
    auto* CameraPanel=Panel();auto* CameraSize=WidgetTree->ConstructWidget<USizeBox>();CameraSize->SetWidthOverride(244);CameraSize->SetContent(CameraPanel);Place(CameraSize,FVector2D(0,1),FVector2D(0,1),FVector2D(4,-4));
    auto* Cameras=WidgetTree->ConstructWidget<UHorizontalBox>();CameraPanel->SetContent(Cameras);
    const TCHAR* CameraNames[]={TEXT("Stern"),TEXT("Draufsicht"),TEXT("3D")};
    const TCHAR* CameraHints[]={TEXT("Zentralstern"),TEXT("Draufsicht"),TEXT("3D-Perspektive")};
    for(int32 Index=0;Index<3;++Index)
    {
        auto* Button=Action(CameraNames[Index],TEXT("Camera"),Index,FName(*FString::Printf(TEXT("HoloCamera%d"),Index)));
        FPaxUiTheme::SetToolTipText(Button, FText::FromString(CameraHints[Index]));
        CameraButtons.Add(Button);
        FPaxUiTheme::ApplyButton(Button,EPaxUiTone::Navigation,Index==ActivePreset);
        auto* TouchSize=WidgetTree->ConstructWidget<USizeBox>();
        TouchSize->SetMinDesiredHeight(PLATFORM_ANDROID ? FPaxUiTheme::AndroidTouchTarget : 32.f);
        TouchSize->SetContent(Button);
        auto* Cell=Cameras->AddChildToHorizontalBox(TouchSize);
        Cell->SetSize(FSlateChildSize(Index==1?ESlateSizeRule::Automatic:ESlateSizeRule::Fill));
        Cell->SetPadding(FMargin(3,0));
    }
    // Real action next to the close-up card: the planet itself remains clickable,
    // but the reduced telemetry card must still advertise where construction lives.
    PlanetBuildAction=Action(TEXT("Bau & Ausbau öffnen"),TEXT("PlanetBuild"),0,TEXT("HoloPlanetBuild"));
    FPaxUiTheme::SetToolTipText(PlanetBuildAction, FText::FromString(TEXT("Öffnet die Bau- und Ausbauoptionen des fokussierten Planeten.")));
    auto* BuildSize=WidgetTree->ConstructWidget<USizeBox>();
    BuildSize->SetWidthOverride(PLATFORM_ANDROID ? 236.f : 208.f);
    BuildSize->SetMinDesiredHeight(PLATFORM_ANDROID ? FPaxUiTheme::AndroidTouchTarget : 32.f);
    BuildSize->SetContent(PlanetBuildAction);
    Place(BuildSize,FVector2D(0,1),FVector2D(0,1),FVector2D(4,-52));
    PlanetBuildAction->SetVisibility(ESlateVisibility::Collapsed);
    auto* PlanetPanel=Panel();auto* PlanetSize=WidgetTree->ConstructWidget<USizeBox>();PlanetSize->SetWidthOverride(PLATFORM_ANDROID ? 352.f : 248.f);PlanetSize->SetContent(PlanetPanel);Place(PlanetSize,FVector2D(.5,1),FVector2D(.5,1),FVector2D(0,-4));
    PlanetRow=WidgetTree->ConstructWidget<UHorizontalBox>();PlanetPanel->SetContent(PlanetRow);
    // Reserve the existing maximum 300px ship inspector plus a 20px gap.
    // Both the launcher and its popup must stay outside that overlay.
    constexpr float LayerRightInset=320.f;
    auto* LayerActionPanel=Panel();LayerActionPanel->SetContent(Action(TEXT("Anzeige"),TEXT("LayerMenu"),0,TEXT("HoloLayerMenu")));Place(LayerActionPanel,FVector2D(1,1),FVector2D(1,1),FVector2D(-LayerRightInset,-4));
    LayerMenuPanel=Panel();auto* LayerSize=WidgetTree->ConstructWidget<USizeBox>();LayerSize->SetWidthOverride(280);LayerSize->SetContent(LayerMenuPanel);Place(LayerSize,FVector2D(1,1),FVector2D(1,1),FVector2D(-LayerRightInset,-48));
    auto* LayerRows=WidgetTree->ConstructWidget<UVerticalBox>();LayerMenuPanel->SetContent(LayerRows);
    const TCHAR* LayerNames[]={TEXT("Orbits"),TEXT("Ressourcen"),TEXT("Sensoren"),TEXT("Bewegungsvektoren")};
    for(int32 Row=0;Row<2;++Row)
    {auto* Line=WidgetTree->ConstructWidget<UHorizontalBox>();LayerRows->AddChildToVerticalBox(Line);
        for(int32 Column=0;Column<2;++Column)
        {const int32 Index=Row*2+Column;auto* Toggle=WidgetTree->ConstructWidget<UCheckBox>(UCheckBox::StaticClass(),FName(*FString::Printf(TEXT("HoloLayer%d"),Index)));Toggle->SetWidgetStyle(LayerStyle());Toggle->SetCursor(EMouseCursor::Hand);Toggle->SetContent(Label(LayerNames[Index],11));Toggle->SetIsChecked(bLayers[Index]);LayerControls.Add(Toggle);auto* Cell=Line->AddChildToHorizontalBox(Toggle);Cell->SetSize(FSlateChildSize(ESlateSizeRule::Fill));Cell->SetPadding(FMargin(1));}}
    LayerMenuPanel->SetVisibility(ESlateVisibility::Collapsed);
    LayerControls[0]->OnCheckStateChanged.AddDynamic(this,&UPaxHoloSystemWidget::ChangeOrbits);LayerControls[1]->OnCheckStateChanged.AddDynamic(this,&UPaxHoloSystemWidget::ChangeResources);LayerControls[2]->OnCheckStateChanged.AddDynamic(this,&UPaxHoloSystemWidget::ChangeSensors);LayerControls[3]->OnCheckStateChanged.AddDynamic(this,&UPaxHoloSystemWidget::ChangeVectors);
}
void UPaxHoloSystemWidget::ApplyTheme()
{
    for(UBorder* Frame:Panels){if(Frame){Frame->SetBrush(FPaxUiTheme::PanelBrush());}}
    for(int32 Index=0;Index<CameraButtons.Num();++Index){FPaxUiTheme::ApplyButton(CameraButtons[Index],EPaxUiTone::Navigation,Index==ActivePreset);}
    for(UCheckBox* Toggle:LayerControls){Toggle->SetWidgetStyle(LayerStyle());if(auto* Text=Cast<UTextBlock>(Toggle->GetContent())){Text->SetColorAndOpacity(FSlateColor(FPaxUiTheme::Ivory()));}}
    if(StarName){StarName->SetColorAndOpacity(FSlateColor(FPaxUiTheme::Ivory()));}if(StarFacts){StarFacts->SetColorAndOpacity(FSlateColor(FPaxUiTheme::Ivory()));}if(ScaleLabel){ScaleLabel->SetColorAndOpacity(FSlateColor(FPaxUiTheme::Secondary()));}
}
void UPaxHoloSystemWidget::SetContext(UPaxCampaignSubsystem* Session,APaxGalaxyMapActor* GalaxyMap,
    UPaxOrbitCameraComponent* Camera,APaxCampaignVisualsActor* ShipVisuals)
{
    const bool ContextChanged=Campaign!=Session||Map!=GalaxyMap||Orbit!=Camera||Visuals!=ShipVisuals;
    if (!ContextChanged&&bCampaignBound) {RefreshContext(false);return;}
    if (Campaign) {Campaign->OnCampaignChanged.RemoveAll(this);Campaign->OnCampaignReplaced.RemoveAll(this);}
    Campaign=Session;Map=GalaxyMap;Orbit=Camera;Visuals=ShipVisuals;
    if (ContextChanged) {CurrentSystemId=0;LastStructure=0;LastTick=MAX_uint64;LastScaleSystemId=0;}
    bCampaignBound=Campaign!=nullptr;
    if (Campaign) {Campaign->OnCampaignChanged.AddUObject(this,&UPaxHoloSystemWidget::Refresh);Campaign->OnCampaignReplaced.AddUObject(this,&UPaxHoloSystemWidget::HandleCampaignReplaced);}
    Refresh();
}
void UPaxHoloSystemWidget::SetWorldOverlay(APaxHoloTableActor* Overlay) {WorldOverlay=Overlay;}
void UPaxHoloSystemWidget::SelectStar(bool bSelected) {bStarSelected=bSelected;Refresh();RefreshFacts();}
bool UPaxHoloSystemWidget::IsActiveSystem() const
{
    return Campaign&&Campaign->HasActiveGame()&&Campaign->IsNetworkSynchronized()&&Campaign->GetCampaign()->GetState().Setup.bExpandedCatalog
        &&IsValid(Map)&&!Map->IsHidden()&&Map->GetFocusedSystemId()>0;
}
int32 UPaxHoloSystemWidget::GetContextSystemId() const {return IsActiveSystem()?Map->GetFocusedSystemId():0;}
void UPaxHoloSystemWidget::Refresh() {RefreshContext(true);}
void UPaxHoloSystemWidget::RefreshContext(bool bCheckPlanetStructure)
{
    if (!WidgetTree) {return;}if (!WidgetTree->RootWidget) {TakeWidget();}
    const int32 SystemId=GetContextSystemId();
    const auto InstrumentVisibility=SystemId?ESlateVisibility::SelfHitTestInvisible:ESlateVisibility::Collapsed;
    if(Instruments->GetVisibility()!=InstrumentVisibility) {Instruments->SetVisibility(InstrumentVisibility);}
    if(!SystemId) {CurrentSystemId=0;LastStructure=0;LastScaleSystemId=0;Callouts.Reset();PreviousCallouts.Reset();return;}
    const auto& Domain=*Campaign->GetCampaign();const auto& State=Domain.GetState();
    const uint64 Generation=Campaign->GetPresentationGeneration();
    if(bCheckPlanetStructure||CurrentSystemId!=SystemId||LastScaleGeneration!=Generation)
    {
        uint64 Signature=static_cast<uint64>(SystemId);
        for (const auto& Planet:State.Planets)
        {if (Planet.SystemId==SystemId) {Signature=Signature*1099511628211ULL+static_cast<uint64>(Planet.Id*17+Planet.TypeId*3+Planet.OwnerEmpireId+2+Planet.bDestroyed*8191);}}
        if(CurrentSystemId!=SystemId||LastStructure!=Signature||LastScaleGeneration!=Generation)
        {
            if (CurrentSystemId!=SystemId||LastScaleGeneration!=Generation) { Callouts.Reset(); PreviousCallouts.Reset(); }
            CurrentSystemId=SystemId;LastStructure=Signature;RebuildPlanetButtons();LastTick=MAX_uint64;
        }
    }
    const auto InspectorVisibility=bStarSelected?ESlateVisibility::Visible:ESlateVisibility::Collapsed;
    if(StarInspector->GetVisibility()!=InspectorVisibility) {StarInspector->SetVisibility(InspectorVisibility);}
    if (PlanetBuildAction)
    {
        const ESlateVisibility BuildVisibility=GetDetailPlanetId()>0?ESlateVisibility::Visible:ESlateVisibility::Collapsed;
        if (PlanetBuildAction->GetVisibility()!=BuildVisibility) {PlanetBuildAction->SetVisibility(BuildVisibility);}
    }
    if (ScaleLabel && (LastScaleSystemId != SystemId || LastScaleGeneration != Generation))
    {
        const auto* System=Domain.FindSystem(SystemId);
        const FString SystemName=System?Ui(System->Name):FString(TEXT("System"));
        ScaleLabel->SetText(FText::FromString(SystemName + (Map->IsPhysicalSystemModel() ? TEXT("") : TEXT(" · schematisch"))));
        LastScaleSystemId=SystemId;LastScaleGeneration=Generation;
    }
    if (LastTick!=State.Tick) {LastTick=State.Tick;RefreshFacts();}
}
void UPaxHoloSystemWidget::RebuildPlanetButtons()
{
    PlanetRow->ClearChildren();const auto* Domain=Campaign->GetCampaign();const auto* System=Domain->FindSystem(CurrentSystemId);if (!System) {return;}
    const TCHAR* Types[]={TEXT("Gesteinswelt"),TEXT("Ozeanwelt"),TEXT("Gasriese")};
    for (const auto& Planet:Domain->GetState().Planets)
    {
        if (Planet.SystemId!=CurrentSystemId||Planet.bDestroyed) {continue;}
        const FString Name=FString::Printf(TEXT("%s %d"),*Ui(System->Name),Planet.OrbitIndex+1);
        auto* Button=Action(Name,TEXT("Planet"),Planet.Id,FName(*FString::Printf(TEXT("HoloPlanet%d"),Planet.Id)));
        auto* OrbitNumber=Label(FString::FromInt(Planet.OrbitIndex+1),12);
        OrbitNumber->SetAutoWrapText(false);
        OrbitNumber->SetJustification(ETextJustify::Center);
        FPaxUiTheme::ApplyMetric(OrbitNumber, FPaxUiTheme::PlanetMetric(Planet.TypeId), 12);
        Button->SetContent(OrbitNumber);
        if(auto* Cell=Cast<UButtonSlot>(OrbitNumber->Slot)){Cell->SetPadding(FMargin(4,3));Cell->SetHorizontalAlignment(HAlign_Center);}
        FString Hint=Name+TEXT(" · ")+Types[FMath::Clamp(Planet.TypeId,0,2)]+TEXT(" · Kamera folgen lassen");
        if(Domain->GetState().Setup.PhysicalWorldVersion==1)
        {Hint+=FString::Printf(TEXT("\nBahn %.3f AU · Radius %lld km\nMasse %.3f M⊕ · Dichte %d kg/m³"),Planet.Physical.Orbit.SemiMajorAxisAuMillionths/1000000.,static_cast<long long>(Planet.Physical.RadiusKm),Planet.Physical.MassEarthMillionths/1000000.,Planet.Physical.BulkDensityKgPerCubicMeter);}
        FPaxUiTheme::SetToolTipText(Button, FText::FromString(Hint));
        auto* TouchSize=WidgetTree->ConstructWidget<USizeBox>();
        TouchSize->SetMinDesiredHeight(PLATFORM_ANDROID ? FPaxUiTheme::AndroidTouchTarget : 32.f);
        TouchSize->SetContent(Button);
        auto* Layout=PlanetRow->AddChildToHorizontalBox(TouchSize);Layout->SetSize(FSlateChildSize(ESlateSizeRule::Fill));Layout->SetPadding(FMargin(1,0));
    }
}
void UPaxHoloSystemWidget::RefreshFacts()
{
    if (!IsActiveSystem()||!StarName||!StarFacts) {return;}
    const auto* Domain=Campaign->GetCampaign();const auto& State=Domain->GetState();const auto* System=Domain->FindSystem(GetContextSystemId());if (!System) {return;}
    const FText Name=FText::FromString(Ui(System->Name));
    if (!StarName->GetText().EqualTo(Name)) { StarName->SetText(Name); }
    const int32 Player=Campaign->GetPlayerEmpireId();
    int32 Planets=0,Colonies=0,Completed=0,Jobs=0,EnergyPlanet=0;TMap<int32,int32> SolarLevels;
    for (const auto& Planet:State.Planets)
    {
        if (Planet.SystemId!=System->Id||Planet.bDestroyed) {continue;}++Planets;
        if (Planet.OwnerEmpireId>=0) {++Colonies;}if (Planet.OwnerEmpireId==Player&&!EnergyPlanet) {EnergyPlanet=Planet.Id;}
        for (const auto& Building:Planet.Buildings)
        {
            Completed+=Building.Level;const auto* Definition=FPaxResearchCatalog::Building(Building.TypeId);
            if (Planet.OwnerEmpireId==Player&&Definition&&(Definition->Key=="sb_energie_1"||Definition->Key=="sb_energie_2"))
            {int32& Level=SolarLevels.FindOrAdd(Building.TypeId);Level=FMath::Max(Level,Building.Level);}
        }
        for (const auto& Job:State.Jobs) {if (Job.PlanetId==Planet.Id) {++Jobs;}}
    }
    int32 SolarCount=0;for (const auto& Pair:SolarLevels) {SolarCount+=Pair.Value;}
    const FString Energy=EnergyPlanet?FString::Printf(TEXT("Lokaler Energieeffekt: %lld"),static_cast<long long>(Domain->GetEffectiveStat(Player,"energie",EnergyPlanet))):TEXT("Kein eigener Energiestandort");
    FString Stellar;
    if(State.Setup.PhysicalWorldVersion==1)
    {const auto& P=System->Physical;Stellar=FString::Printf(TEXT("%d K · %.2f M☉\n%.2f R☉ · %.2f L☉\nHZ %.2f–%.2f AU (Modell)\nAstronomie: %.2f Tage/s"),P.TemperatureKelvin,P.MassSolarMillionths/1000000.,P.RadiusSolarMillionths/1000000.,P.LuminositySolarMillionths/1000000.,P.HzInnerAuMillionths/1000000.,P.HzOuterAuMillionths/1000000.,State.Setup.AstronomicalDaysPerSimSecondMillionths/1000000.);}
    else{Stellar=FString::Printf(TEXT("Spektralmodell: %s\nDarstellung aus Systemseed"),PaxSolarAppearance::SpectralModel(State.Setup.Seed,System->Id));}
    const FText Facts=FText::FromString(Stellar+FString::Printf(TEXT("\n\n%d Planeten · %d besiedelt\n%d Baustufen · %d Aufträge\nNebel: %d / 100\n%s\nSolaranlagen: %d"),Planets,Colonies,Completed,Jobs,System->NebulaDensity,*Energy,SolarCount));
    if (!StarFacts->GetText().EqualTo(Facts)) { StarFacts->SetText(Facts); }
}
void UPaxHoloSystemWidget::HandleAction(UPaxShellActionButton* Control)
{
    if (!Control||!IsActiveSystem()) {return;}
    if (Control->Action==TEXT("Camera"))
    {
        ActivePreset=Control->Id;for (int32 Index=0;Index<CameraButtons.Num();++Index) {FPaxUiTheme::ApplyButton(CameraButtons[Index],EPaxUiTone::Navigation,Index==ActivePreset);}
        if (ActivePreset==0) {SelectStar(true);}OnCameraPreset.Broadcast(ActivePreset);
    }
    else if (Control->Action==TEXT("Planet")) {SelectStar(false);OnPlanetFocus.Broadcast(Control->Id);}
    else if (Control->Action==TEXT("PlanetBuild")) {const int32 PlanetId=GetDetailPlanetId();if (PlanetId>0) {OnPlanetBuild.Broadcast(PlanetId);}}
    else if(Control->Action==TEXT("LayerMenu")){bLayerMenuOpen=!bLayerMenuOpen;LayerMenuPanel->SetVisibility(bLayerMenuOpen?ESlateVisibility::Visible:ESlateVisibility::Collapsed);}
    else if (Control->Action==TEXT("CloseStar")) {SelectStar(false);}
}
void UPaxHoloSystemWidget::SetLayer(int32 Index,bool bEnabled)
{bLayers[Index]=bEnabled;OnLayersChanged.Broadcast(bLayers[0],bLayers[1],bLayers[2],bLayers[3]);}
void UPaxHoloSystemWidget::ChangeOrbits(bool bEnabled) {SetLayer(0,bEnabled);}
void UPaxHoloSystemWidget::ChangeResources(bool bEnabled) {SetLayer(1,bEnabled);}
void UPaxHoloSystemWidget::ChangeSensors(bool bEnabled) {SetLayer(2,bEnabled);}
void UPaxHoloSystemWidget::ChangeVectors(bool bEnabled) {SetLayer(3,bEnabled);}
bool UPaxHoloSystemWidget::IsPointerOverControls(const FVector2D& AbsolutePosition) const
{
    if (!IsActiveSystem()||!Displayed(this)) {return false;}
    for (const auto& Frame:Panels) {if (Frame&&Displayed(Frame)&&Frame->GetCachedGeometry().IsUnderLocation(AbsolutePosition)) {return true;}}
    return false;
}
int32 UPaxHoloSystemWidget::GetDetailPlanetId() const
{
    if (!IsActiveSystem()||!Orbit) {return 0;}
    const double DetailDistance=Map->IsPhysicalSystemModel()?Map->GetSystemCameraDistance()*.25:2800.;
    if(Orbit->GetDistance()>DetailDistance){return 0;}
    double Best=1200.*1200.;int32 Id=0;
    for (const auto& Planet:Campaign->GetCampaign()->GetState().Planets)
    {
        if (Planet.SystemId!=GetContextSystemId()||Planet.bDestroyed) {continue;}
        FVector World;if (!Map->GetPlanetPosition(Planet.Id,World)) {continue;}
        const double Distance=FVector::DistSquared(World,Orbit->GetTarget());if (Distance<Best) {Best=Distance;Id=Planet.Id;}
    }
    return Id;
}
bool UPaxHoloSystemWidget::GetPlanetDetails(int32 PlanetId,FPaxHoloPlanetDetails& Out) const
{
    Out={};if (!IsActiveSystem()) {return false;}
    const auto* Domain=Campaign->GetCampaign();const auto* Planet=Domain->FindPlanet(PlanetId);
    const auto* System=Domain->FindSystem(GetContextSystemId());
    if (!Planet||!System||Planet->SystemId!=System->Id||Planet->bDestroyed) {return false;}
    Out.PlanetId=PlanetId;Out.TypeId=Planet->TypeId;Out.OwnerEmpireId=Planet->OwnerEmpireId;
    Out.Title=FString::Printf(TEXT("%s %d"),*Ui(System->Name),Planet->OrbitIndex+1);
    const int32 Player=Campaign->GetPlayerEmpireId();
    Out.bKnown=Planet->OwnerEmpireId==Player||(Planet->AnalysisMask&(1u<<Player));
    if (!Out.bKnown) {Out.Text=TEXT("Nicht analysiert");return true;}
    Out.Population=Planet->Population;Out.Defense=Planet->Defense;Out.MaxDefense=Planet->MaxDefense;
    const TCHAR* Types[]={TEXT("Gesteinswelt"),TEXT("Ozeanwelt"),TEXT("Gasriese")};
    FString Owner=TEXT("Unbesiedelt");
    if (Planet->OwnerEmpireId==Player) {Owner=TEXT("Eigenes Reich");}
    else if (const auto* Empire=Domain->FindEmpire(Planet->OwnerEmpireId)) {Owner=Ui(Empire->Race.Name);}
    Out.Text=FString::Printf(TEXT("%s · %s\nBevölkerung %d\nVerteidigung %d / %d"),
        Types[FMath::Clamp(Planet->TypeId,0,2)],*Owner,Out.Population,Out.Defense,Out.MaxDefense);
    return true;
}
void UPaxHoloSystemWidget::UpdateCallouts(const FGeometry& Geometry)
{
    Swap(Callouts,PreviousCallouts);
    Callouts.Reset();
    APlayerController* PC=GetOwningPlayer();if (!PC||!IsActiveSystem()||!Orbit) {return;}
    const bool PhysicalModel=Map->IsPhysicalSystemModel();
    const double DetailDistance=PhysicalModel?Map->GetSystemCameraDistance()*.25:2800.;
    const double CameraDistance=Orbit->GetDistance();
    const bool Wide=PhysicalModel&&CameraDistance>DetailDistance;
    if(!PhysicalModel&&CameraDistance>19000){return;}
    const auto* Domain=Campaign->GetCampaign();const int32 SystemId=Map->GetFocusedSystemId();
    const auto* System=Domain->FindSystem(SystemId);if (!System) {return;}
    const int32 DetailPlanet=CameraDistance<=DetailDistance?GetDetailPlanetId():0;
    const int32 Player=Campaign->GetPlayerEmpireId();
    const FString SystemName=Ui(System->Name);

    const ULocalPlayer* LocalPlayer=PC->GetLocalPlayer();
    const UGameViewportClient* ViewportClient=LocalPlayer?LocalPlayer->ViewportClient:nullptr;
    FSceneViewProjectionData Projection;
    if(!ViewportClient||!ViewportClient->Viewport||!LocalPlayer->GetProjectionData(ViewportClient->Viewport,Projection)) {return;}
    FVector2D ViewportSize;
    ViewportClient->GetViewportSize(ViewportSize);
    const FGeometry Viewport=UWidgetLayoutLibrary::GetViewportWidgetGeometry(this);
    if(ViewportSize.X<=0||ViewportSize.Y<=0||Viewport.GetLocalSize().IsNearlyZero()) {return;}
    const FVector2D ViewportUnitsPerPixel=Viewport.GetLocalSize()/ViewportSize;
    const FVector2D LocalSize=Geometry.GetLocalSize();
    auto ToLocal=[&](const FVector2D& Pixel)
    {
        return Geometry.AbsoluteToLocal(Viewport.LocalToAbsolute(Pixel*ViewportUnitsPerPixel));
    };
    const FMatrix ViewProjection=Projection.ComputeViewProjectionMatrix();
    const FIntRect& ViewRect=Projection.GetConstrainedViewRect();
    auto ProjectLocal=[&](const FVector& World,FVector2D& Local)
    {
        FVector2D Pixel;
        if(!FSceneView::ProjectWorldToScreen(World,ViewRect,ViewProjection,Pixel)) {return false;}
        PC->PostProcessWorldToScreen(World,Pixel,false);
        Local=ToLocal(FVector2D(FMath::RoundToDouble(Pixel.X),FMath::RoundToDouble(Pixel.Y)));
        return true;
    };

    TArray<FBox2D,TInlineAllocator<6>> PanelBounds;
    for(UBorder* Frame:Panels)
    {
        if(!Frame||!Displayed(Frame)) {continue;}
        const FGeometry& Bounds=Frame->GetCachedGeometry();
        if(Bounds.GetLocalSize().IsNearlyZero()) {continue;}
        PanelBounds.Emplace(Geometry.AbsoluteToLocal(Bounds.LocalToAbsolute(FVector2D::ZeroVector)),
            Geometry.AbsoluteToLocal(Bounds.LocalToAbsolute(Bounds.GetLocalSize())));
    }
    TArray<FBox2D,TInlineAllocator<8>> BodyBounds;
    const FBox2D Workspace(FVector2D::ZeroVector,LocalSize);
    const FVector2D LocalUnitsPerPixel=(ToLocal(FVector2D(1,1))-ToLocal(FVector2D::ZeroVector)).GetAbs();
    const FVector2D LensScale=LocalUnitsPerPixel*FVector2D(
        .5*ViewRect.Width()*FMath::Abs(Projection.ProjectionMatrix.M[0][0]),
        .5*ViewRect.Height()*FMath::Abs(Projection.ProjectionMatrix.M[1][1]));
    auto ProtectDisc=[&](const FVector& World,const FVector2D& Local,double Radius)
    {
        FVector2D Extent=LensScale*Radius;
        if(Projection.IsPerspectiveProjection())
        {
            const FVector View=Projection.ViewRotationMatrix.TransformVector(World-Projection.ViewOrigin);
            if(View.Z<=Radius)
            {
                BodyBounds.Add(Workspace);
                return Workspace;
            }
            const double TangentDenominator=FMath::Square(View.Z)-FMath::Square(Radius);
            auto TangentExtent=[&](double Axis)
            {
                // The two sphere tangents shift away from the lens centre
                // off-axis. Include the farther one around the projected anchor.
                const double Spread=Radius*FMath::Sqrt(TangentDenominator+FMath::Square(Axis));
                const double Shift=FMath::Abs(Axis)*FMath::Square(Radius)/View.Z;
                return (Spread+Shift)/TangentDenominator;
            };
            Extent=LensScale*FVector2D(TangentExtent(View.X),TangentExtent(View.Y));
        }
        // At physical scale a sub-pixel mesh still has a visible map marker.
        Extent=FVector2D(FMath::Max(6.,Extent.X+1.),FMath::Max(6.,Extent.Y+1.));
        const FBox2D Body(Local-Extent,Local+Extent);
        if(Body.Intersect(Workspace)) {BodyBounds.Add(Body);}
        return Body;
    };
    const FVector Star=Map->FindStarPositionById(SystemId);
    FVector2D StarLocal;
    if(ProjectLocal(Star,StarLocal)) {ProtectDisc(Star,StarLocal,Map->GetSystemStarRadius());}

    struct FFocusedPlanet
    {
        const FPaxCampaignPlanet* Planet=nullptr;
        FVector World;
        FVector2D Local;
        double Radius=0.;
        FBox2D Body{ForceInit};
    };
    TArray<FFocusedPlanet,TInlineAllocator<8>> Planets;
    for (const auto& Planet:Domain->GetState().Planets)
    {
        if (Planet.SystemId!=SystemId||Planet.bDestroyed) {continue;}
        FVector World;if(!Map->GetPlanetPosition(Planet.Id,World)) {continue;}
        FFocusedPlanet& Entry=Planets.AddDefaulted_GetRef();
        Entry.Planet=&Planet;Entry.World=World;Entry.Radius=Map->GetPlanetDisplayRadius(Planet.Id);
        if(ProjectLocal(World,Entry.Local)) {Entry.Body=ProtectDisc(World,Entry.Local,Entry.Radius);}
    }

    auto Add=[&](const FVector2D& Local,const FString& Title,const FString& Detail,bool Close=false,int32 PlanetId=0,
        FLinearColor Mark=FLinearColor::White,bool ForceCompact=false,const FBox2D* OwnBody=nullptr,uint64 Key=0,int32 ShipId=0)
    {
        if (PlanetId>0) { Key=static_cast<uint64>(PlanetId); }
        const bool Compact=(Wide||ForceCompact)&&!Close;
        TArray<FString> Lines;
        if(!Compact) {Detail.ParseIntoArrayLines(Lines);}
        const FVector2D Size(Compact?FMath::Clamp(FMath::Max(Title.Len()*8.+20.,Detail.Len()*6.8+16.),96.,228.):Close?320:224,
            Compact?34:30+FMath::Max(1,Lines.Num())*16);
        if(LocalSize.X<Size.X+16||LocalSize.Y<Size.Y+140) {return;}

        const double Right=OwnBody?FMath::Max(16.,OwnBody->Max.X-Local.X+7.):16.;
        const double Left=-Size.X-(OwnBody?FMath::Max(16.,Local.X-OwnBody->Min.X+7.):16.);
        const double Above=OwnBody?FMath::Min(-Size.Y-8.,OwnBody->Min.Y-Local.Y-Size.Y-7.):-Size.Y-8.;
        const double Below=OwnBody?FMath::Max(22.,OwnBody->Max.Y-Local.Y+7.):22.;
        const FVector2D CompactOffsets[]={
            {Right,-18},{Left,-18},{Right,Below},{Left,Below},
            {-Size.X*.5,Above},{-Size.X*.5,Below},
            {Right,Above},{Left,Above},{Right,Below+40},{Left,Below+40},
            {Right,Above-40},{Left,Above-40},{Right,Below+80},{Left,Below+80},
            {-Size.X*.5,Above-40},{-Size.X*.5,Below+40}
        };
        const int32 CandidateCount=Compact?UE_ARRAY_COUNT(CompactOffsets):1;
        const auto* Previous=Compact&&Key?PreviousCallouts.FindByPredicate([Key](const FCallout& Candidate)
        { return Candidate.bCompact&&Candidate.Key==Key; }):nullptr;
        const int32 Stable=Previous?Previous->Placement:0;
        for(int32 Attempt=0;Attempt<CandidateCount;++Attempt)
        {
            // Try the existing side first, then the normal priority order. Crossing
            // a candidate's edge can move a label once without immediately switching it back.
            const int32 Index=Attempt==0?Stable:Attempt<=Stable?Attempt-1:Attempt;
            FVector2D Position=Local+(Compact?CompactOffsets[Index]:FVector2D(Close?110.:22.,-52.));
            if(Close){Position.X=FMath::Clamp(Position.X,8.,LocalSize.X-Size.X-8);Position.Y=FMath::Clamp(Position.Y,8.,LocalSize.Y-Size.Y-44);}
            if(Position.X<8||Position.Y<8||Position.X+Size.X>LocalSize.X-8||Position.Y+Size.Y>LocalSize.Y-44){continue;}
            const FBox2D Card(Position,Position+Size);
            const FBox2D Padded=Card.ExpandBy(3.);
            const auto Intersects=[&](const FBox2D& Bounds){return Padded.Intersect(Bounds);};
            if(PanelBounds.ContainsByPredicate(Intersects)||(Compact&&BodyBounds.ContainsByPredicate(Intersects))
                ||Callouts.ContainsByPredicate([&](const FCallout& Existing){return Padded.Intersect(FBox2D(Existing.Position,Existing.Position+Existing.Size));}))
            {
                continue;
            }
            FVector2D Anchor=Local;
            if(Compact&&OwnBody)
            {
                // Begin the leader at the visible edge of its planet marker.
                const FVector2D Direction=NearestPoint(Card,Local)-Local;
                auto Exit=[](double Delta,double Min,double Max,double Origin)
                {return FMath::IsNearlyZero(Delta)?TNumericLimits<double>::Max():((Delta>0?Max:Min)-Origin)/Delta;};
                Anchor+=Direction*FMath::Clamp(FMath::Min(Exit(Direction.X,OwnBody->Min.X,OwnBody->Max.X,Local.X),
                    Exit(Direction.Y,OwnBody->Min.Y,OwnBody->Max.Y,Local.Y)),0.,1.);
            }
            Callouts.Add({Anchor,Position,Size,Title,Detail,PlanetId,Compact,Mark,Key,Index,ShipId});return;
        }
    };
    for (const auto& Entry:Planets)
    {
        if(!Entry.Body.bIsValid) {continue;}
        const auto& Planet=*Entry.Planet;
        if (DetailPlanet)
        {if (Planet.Id==DetailPlanet) {FPaxHoloPlanetDetails Details;if (GetPlanetDetails(Planet.Id,Details)) {Add(Entry.Local,Details.Title,Details.Text,true,Planet.Id);}}continue;}
        if (CameraDistance<DetailDistance) {continue;}
        if(Wide)
        {const TCHAR* Types[]={TEXT("Fels"),TEXT("Ozean"),TEXT("Gas")};const int32 Kind=FMath::Clamp(Planet.TypeId,0,2);
            FString Badge=Types[Kind];
            if(Planet.OwnerEmpireId==Player) {Badge+=TEXT(" · eigene Kolonie");}
            else if(Planet.OwnerEmpireId>=0){Badge+=TEXT(" · Kolonie");}
            Add(Entry.Local,FString::Printf(TEXT("%s %d"),*SystemName,Planet.OrbitIndex+1),Badge,false,Planet.Id,
                FPaxUiTheme::MetricColor(FPaxUiTheme::PlanetMetric(Kind)),false,&Entry.Body);continue;}
        FString Detail=Planet.OwnerEmpireId==Player?TEXT("Eigene Kolonie"):Planet.OwnerEmpireId<0?TEXT("Unbesiedelt"):TEXT("Fremde Kolonie");
        if (bLayers[1])
        {Detail+=(Planet.OwnerEmpireId==Player||(Planet.AnalysisMask&(1u<<Player)))?FString::Printf(TEXT(" · Erz %d"),Planet.OreReserve):TEXT(" · nicht analysiert");}
        Add(Entry.Local,FString::Printf(TEXT("%s %d"),*SystemName,Planet.OrbitIndex+1),Detail,false,Planet.Id);
    }
    if (!DetailPlanet && bLayers[0] && WorldOverlay)
    {
        FVector Anchor;
        FVector2D Local;
        if (WorldOverlay->GetAsteroidAnchor(Anchor) && ProjectLocal(Anchor, Local))
        {
            Add(Local, TEXT("Asteroidengürtel"), TEXT("Gesteinsfragmente"), false, 0,
                FPaxUiTheme::Secondary(), true, nullptr, 1ULL << 32);
        }
    }
    if (!DetailPlanet&&Visuals)
    {
        TSet<int32> InFleet;
        for (const auto& Fleet:Domain->GetState().Fleets)
            for (int32 Id:Fleet.ShipIds) {InFleet.Add(Id);}

        const auto* Controller = Cast<APaxGalaxyPlayerController>(PC);
        const TArray<int32> NoSelection;
        const TArray<int32>& Selected = Controller ? Controller->GetCampaignSelectedShips() : NoSelection;
        int32 ShipLabels=0;
        const auto AddShipCallout = [&](const FPaxCampaignShip& Ship, bool bSelected)
        {
            const bool Own=Ship.OwnerEmpireId==Player;
            if ((!Own&&!Domain->IsHostile(Player,Ship.OwnerEmpireId))||Ship.Hull<=0||Ship.SystemId!=System->Id||Ship.TransitTicks||Ship.BattleId||InFleet.Contains(Ship.Id)) {return;}
            FVector World;FVector2D Local;if (!Visuals->GetShipWorldPosition(Ship.Id,World)||!ProjectLocal(World,Local)) {return;}
            const auto* Design=Domain->FindDesign(Ship.DesignId,Ship.DesignRevision);
            FString Detail=Own?TEXT("Eigenes Schiff"):TEXT("Feindkontakt");
            if (Own&&bLayers[2]) {Detail=FString::Printf(TEXT("Sensorreichweite %d"),Domain->GetShipSensorRange(Ship.Id));}
            FLinearColor Mark=Own?FPaxUiTheme::Cyan():FPaxUiTheme::Coral();
            if (Own && bSelected && Ship.OrderKind == EPaxCampaignOrderKind::Navigate)
            {
                const auto* Destination = Domain->FindPlanet(Ship.NavigationPlanetId);
                const bool bArrived = Ship.bNavigationArrived;
                if (Destination && !Destination->bDestroyed && Destination->SystemId == SystemId)
                {
                    Detail = FString::Printf(TEXT("%s · %s %d"), bArrived ? TEXT("Orbit") : TEXT("Anflug"),
                        *SystemName, Destination->OrbitIndex + 1);
                    Mark = bArrived ? FPaxUiTheme::Ready() : FPaxUiTheme::Amber();
                }
                else if (Ship.NavigationPlanetId == 0)
                {
                    Detail = bArrived ? TEXT("Wegpunkt erreicht") : TEXT("Anflug · Wegpunkt");
                    Mark = bArrived ? FPaxUiTheme::Ready() : FPaxUiTheme::Amber();
                }
            }
            const int32 Before=Callouts.Num();
            Add(Local,Design?Ui(Design->Name):FString::Printf(TEXT("Schiff #%d"),Ship.Id),Detail,false,0,
                Mark,true,nullptr,(3ULL<<32)|static_cast<uint64>(Ship.Id),Ship.Id);
            if (Callouts.Num() > Before) { ++ShipLabels; }
        };

        // Fill the existing ship-card budget with selected contacts first, so
        // a crowded system cannot hide the order behind idle contacts.
        for (int32 ShipId : Selected)
        {
            if (ShipLabels >= 4) { break; }
            if (const auto* Ship = Domain->FindShip(ShipId)) { AddShipCallout(*Ship, true); }
        }
        for (const auto& Ship : Domain->GetState().Ships)
        {
            if (ShipLabels >= 4) { break; }
            if (!Selected.Contains(Ship.Id)) { AddShipCallout(Ship, false); }
        }
    }
}
void UPaxHoloSystemWidget::NativeTick(const FGeometry& Geometry,float DeltaSeconds)
{Super::NativeTick(Geometry,DeltaSeconds);RefreshContext(false);UpdateCallouts(Geometry);}
int32 UPaxHoloSystemWidget::PickShipCallout(const FVector2D& ScreenPosition) const
{
    if(!IsActiveSystem()||!Displayed(this)||!Visuals||GetCachedGeometry().GetLocalSize().IsNearlyZero())return 0;
    FVector2D Absolute;
    USlateBlueprintLibrary::ScreenToWidgetAbsolute(this,ScreenPosition,Absolute);
    const FVector2D Local=GetCachedGeometry().AbsoluteToLocal(Absolute);
    const auto& Domain=*Campaign->GetCampaign();
    for(const auto& Card:Callouts)
    {
        if(Card.ShipId<=0||!FBox2D(Card.Position,Card.Position+Card.Size).IsInsideOrOn(Local))continue;
        const auto* Ship=Domain.FindShip(Card.ShipId);FVector World;
        // A painted card may outlive a simulation or screen transition by one
        // frame. Revalidate its identity and visibility before routing input.
        if(Ship&&Ship->Hull>0&&Ship->SystemId==GetContextSystemId()&&!Ship->TransitTicks&&!Ship->BattleId
            &&Domain.CanDetectGalaxyShip(Campaign->GetPlayerEmpireId(),*Ship)
            &&Visuals->GetShipWorldPosition(Ship->Id,World))return Ship->Id;
    }
    return 0;
}
int32 UPaxHoloSystemWidget::PickPlanetCallout(const FVector2D& ScreenPosition) const
{
    if(!IsActiveSystem()||!Displayed(this)||GetCachedGeometry().GetLocalSize().IsNearlyZero())return 0;
    const auto& Domain=*Campaign->GetCampaign();const int32 SystemId=GetContextSystemId();
    if(!Domain.IsSystemDiscovered(Campaign->GetPlayerEmpireId(),SystemId))return 0;
    FVector2D Absolute;USlateBlueprintLibrary::ScreenToWidgetAbsolute(this,ScreenPosition,Absolute);
    const FVector2D Local=GetCachedGeometry().AbsoluteToLocal(Absolute);
    for(const auto& Card:Callouts)
    {
        if(Card.PlanetId<=0||!FBox2D(Card.Position,Card.Position+Card.Size).IsInsideOrOn(Local))continue;
        const auto* Planet=Domain.FindPlanet(Card.PlanetId);
        if(Planet&&!Planet->bDestroyed&&Planet->SystemId==SystemId)return Planet->Id;
    }
    return 0;
}
TArray<int32> UPaxHoloSystemWidget::GetVisiblePlanetLabelIds() const
{TArray<int32> Ids;for(const auto& Callout:Callouts){if(Callout.PlanetId>0){Ids.AddUnique(Callout.PlanetId);}}return Ids;}
#if WITH_DEV_AUTOMATION_TESTS
TArray<FString> UPaxHoloSystemWidget::GetVisibleCalloutTexts() const
{
    TArray<FString> Texts;Texts.Reserve(Callouts.Num());
    for(const auto& Callout:Callouts){Texts.Add(Callout.Title+TEXT("\n")+Callout.Detail);}
    return Texts;
}
#endif
#if WITH_DEV_AUTOMATION_TESTS
TArray<FBox2D> UPaxHoloSystemWidget::GetVisibleCompactCalloutBounds() const
{
    TArray<FBox2D> Bounds;Bounds.Reserve(Callouts.Num());
    for(const auto& Callout:Callouts)
    {
        if(Callout.bCompact) {Bounds.Emplace(Callout.Position,Callout.Position+Callout.Size);}
    }
    return Bounds;
}
#endif
int32 UPaxHoloSystemWidget::NativePaint(const FPaintArgs& Args,const FGeometry& Geometry,const FSlateRect& CullingRect,
    FSlateWindowElementList& Elements,int32 LayerId,const FWidgetStyle& Style,bool bParentEnabled) const
{
    const int32 Base=Super::NativePaint(Args,Geometry,CullingRect,Elements,LayerId,Style,bParentEnabled);
    if (!IsActiveSystem()) {return Base;}
    const auto& Panel = FPaxUiTheme::PanelBrush();
    const FLinearColor PanelTint = Panel.GetTint(Style) * Style.GetColorAndOpacityTint();
    TArray<FSlateVertex> Vertices;
    TArray<SlateIndex> Indices;
    Vertices.Reserve(Callouts.Num()*42);
    Indices.Reserve(Callouts.Num()*120);
    const auto Card = [&](const FCallout& Callout)
    {
        const auto Surface=Geometry.MakeChild(Callout.Size,FSlateLayoutTransform(Callout.Position));
        const FVector2f Extent(Callout.Size);
        const FLinearColor Rail=Callout.Mark.CopyWithNewOpacity(.78f);
        PaxInterfacePaint::AppendFill(Vertices,Indices,Surface,PaxInterfacePaint::Outline(Extent,0,6),
            Rail,FPaxUiTheme::Steel(),Extent.Y);
        PaxInterfacePaint::AppendFill(Vertices,Indices,Surface,PaxInterfacePaint::Outline(Extent,1.5f,4),
            PanelTint,FPaxUiTheme::Ink().CopyWithNewOpacity(PanelTint.A),Extent.Y);
    };
    for (const auto& Callout:Callouts)
    {
        if(Callout.bCompact)
        {
            const TArray<FVector2D> Leader={Callout.Anchor,NearestPoint(FBox2D(Callout.Position,Callout.Position+Callout.Size),Callout.Anchor)};
            FSlateDrawElement::MakeLines(Elements,Base,Geometry.ToPaintGeometry(),Leader,ESlateDrawEffect::None,Callout.Mark,true,1.f);
            Card(Callout);
            FSlateDrawElement::MakeBox(Elements,Base+2,Geometry.ToPaintGeometry(FVector2D(5,5),FSlateLayoutTransform(Callout.Position+FVector2D(3,6))),&FPaxUiTheme::SolidBrush(),ESlateDrawEffect::None,Callout.Mark);
            const int32 Capacity=FMath::Max(9,FMath::FloorToInt((Callout.Size.X-16.)/7.4));
            const FString Title=Callout.Title.Len()>Capacity?Callout.Title.Left(Capacity-1)+TEXT("…"):Callout.Title;
            FSlateDrawElement::MakeText(Elements,Base+2,Geometry.ToPaintGeometry(FSlateLayoutTransform(Callout.Position+FVector2D(11,1))),Title,FPaxUiTheme::Font(12),ESlateDrawEffect::None,FPaxUiTheme::Ivory());
            FSlateDrawElement::MakeText(Elements,Base+2,Geometry.ToPaintGeometry(FSlateLayoutTransform(Callout.Position+FVector2D(11,18))),Callout.Detail,FPaxUiTheme::Font(10),ESlateDrawEffect::None,Callout.Mark);continue;
        }
        const TArray<FVector2D> Points={Callout.Anchor,Callout.Position+FVector2D(0,24),Callout.Position+FVector2D(14,24)};
        FSlateDrawElement::MakeLines(Elements,Base+1,Geometry.ToPaintGeometry(),Points,ESlateDrawEffect::None,FPaxUiTheme::Cyan(),true,1.f);
        Card(Callout);
        FSlateDrawElement::MakeText(Elements,Base+2,Geometry.ToPaintGeometry(FSlateLayoutTransform(Callout.Position+FVector2D(8,4))),Callout.Title,FPaxUiTheme::Font(14),ESlateDrawEffect::None,FPaxUiTheme::Ivory());
        TArray<FString> Lines;Callout.Detail.ParseIntoArrayLines(Lines);
        for (int32 Index=0;Index<Lines.Num();++Index)
        {
            const int32 Limit=Callout.Size.X>250?46:32;const FString Text=Lines[Index].Len()>Limit?Lines[Index].Left(Limit-1)+TEXT("…"):Lines[Index];
            FSlateDrawElement::MakeText(Elements,Base+2,Geometry.ToPaintGeometry(FSlateLayoutTransform(Callout.Position+FVector2D(8,26+Index*16))),Text,FPaxUiTheme::Font(11),ESlateDrawEffect::None,FPaxUiTheme::Cyan());
        }
    }
    PaxInterfacePaint::Submit(Elements,Base+1,Vertices,Indices);
    return Callouts.IsEmpty()?Base:Base+2;
}
void UPaxHoloSystemWidget::HandleCampaignReplaced() {CurrentSystemId=0;LastStructure=0;LastTick=MAX_uint64;LastScaleSystemId=0;bStarSelected=false;Refresh();}
void UPaxHoloSystemWidget::NativeConstruct()
{Super::NativeConstruct();SetContext(Campaign,Map,Orbit,Visuals);}
void UPaxHoloSystemWidget::NativeDestruct()
{if (Campaign) {Campaign->OnCampaignChanged.RemoveAll(this);Campaign->OnCampaignReplaced.RemoveAll(this);}bCampaignBound=false;Super::NativeDestruct();}

#include "Misc/AutomationTest.h"
#include "Tests/AutomationEditorCommon.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/Button.h"
#include "Components/CheckBox.h"
#include "Components/TextBlock.h"
#include "Layout/ArrangedChildren.h"
#include "Widgets/SWidget.h"
#include "PaxCampaignSubsystem.h"
#include "PaxGalaxyMapActor.h"
#include "PaxOrbitCamera.h"
#include "PaxCampaignVisualsActor.h"
#include "PaxHoloSystemWidget.h"
#include "PaxAppShellWidget.h"
#include "PaxUiStyle.h"
#include "PaxUiTestSettings.h"
#include "Engine/Engine.h"
#include "HAL/FileManager.h"
#include "Misc/ScopeExit.h"
#include "Misc/Guid.h"
#include "Misc/Paths.h"
#include "UObject/StrongObjectPtr.h"

namespace
{
    bool HoloBounds(const TSharedRef<SWidget>& Root,const FGeometry& Geometry,const TSharedRef<SWidget>& Target,FBox2D& Out,int32 Depth=0)
    {
        if (Depth>80) {return false;}
        if (Root==Target) {Out=FBox2D(Geometry.LocalToAbsolute(FVector2D::ZeroVector),Geometry.LocalToAbsolute(Geometry.GetLocalSize()));return true;}
        FArrangedChildren Children(EVisibility::Visible);Root->ArrangeChildren(Geometry,Children);
        for (int32 Index=0;Index<Children.Num();++Index)
        {const auto& Child=Children[Index];if (HoloBounds(Child.Widget,Child.Geometry,Target,Out,Depth+1)) {return true;}}
        return false;
    }
    bool HoloWidgetBounds(const TSharedRef<SWidget>& Root,UWidget* Target,FBox2D& Out)
    {
        if (!Target||!Target->GetCachedWidget().IsValid()) {return false;}
        Root->SlatePrepass(1.f);
        return HoloBounds(Root,FGeometry::MakeRoot(FVector2D(1680,800),FSlateLayoutTransform()),Target->GetCachedWidget().ToSharedRef(),Out);
    }
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxNativeHoloSystemTest,"Pax.Campaign.UI.HoloSystemInstruments",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)

bool FPaxNativeHoloSystemTest::RunTest(const FString& Parameters)
{
    UWorld* World=FAutomationEditorCommonUtils::CreateNewMap();if (!World) {return false;}
    UGameInstance* Instance=NewObject<UGameInstance>(GetTransientPackage());
    UPaxCampaignSubsystem* Session=NewObject<UPaxCampaignSubsystem>(Instance);
    FPaxCampaignSetup Setup;Setup.bExpandedCatalog=true;
    if (!TestTrue(TEXT("Real expanded campaign starts"),Session->NewCampaign(Setup))) {return false;}
    auto* Map=World->SpawnActor<APaxGalaxyMapActor>();Map->BuildGalaxy(Setup.Seed,Setup.SystemCount);Map->BindCampaign(Session);Map->UpdateSystemDetail(1,12000);
    auto* Rig=World->SpawnActor<APaxGalaxyCameraRig>();
    auto* Visuals=World->SpawnActor<APaxCampaignVisualsActor>();Visuals->BindCampaign(Session,Map);
    auto* Holo=CreateWidget<UPaxHoloSystemWidget>(Instance,UPaxHoloSystemWidget::StaticClass());
    if (!TestNotNull(TEXT("Native holotable widget"),Holo)) {return false;}
    Holo->SetContext(Session,Map,Rig->GetOrbitComponent(),Visuals);
    const TSharedRef<SWidget> SlateRoot=Holo->TakeWidget();Holo->Refresh();
    const uint64 StateBefore=Session->GetCampaign()->StateHash();
    TestTrue(TEXT("Focused expanded system enables the native instruments"),Holo->IsActiveSystem());
    TestEqual(TEXT("Instruments use the map's actual focused system"),Holo->GetContextSystemId(),Map->GetFocusedSystemId());
    TArray<int32> Presets;TArray<int32> FocusedPlanets;int32 LayerChanges=0;
    Holo->OnCameraPreset.AddLambda([&Presets](int32 Id){Presets.Add(Id);});
    Holo->OnPlanetFocus.AddLambda([&FocusedPlanets](int32 Id){FocusedPlanets.Add(Id);});
    Holo->OnLayersChanged.AddLambda([&LayerChanges](bool,bool,bool,bool){++LayerChanges;});
    const TCHAR* PresetNames[]={TEXT("Stern"),TEXT("Draufsicht"),TEXT("3D")};
    const TCHAR* PresetHints[]={TEXT("Zentralstern"),TEXT("Draufsicht"),TEXT("3D-Perspektive")};
    for (int32 Preset=0;Preset<3;++Preset)
    {
        auto* Button=Cast<UButton>(Holo->WidgetTree->FindWidget(FName(*FString::Printf(TEXT("HoloCamera%d"),Preset))));
        if (TestNotNull(TEXT("Actual camera preset action"),Button))
        {
            auto* Caption=Cast<UTextBlock>(Button->GetContent());
            if (TestNotNull(TEXT("Preset has an actual native text caption"),Caption))
            {
                TestEqual(TEXT("Preset has the compact caption"),Caption->GetText().ToString(),FString(PresetNames[Preset]));
                TestEqual(TEXT("Preset keeps the full accessible tooltip"),Button->GetToolTipText().ToString(),FString(PresetHints[Preset]));
                FBox2D ButtonRect,TextRect;
                if (TestTrue(TEXT("Preset button has actual arranged geometry"),HoloWidgetBounds(SlateRoot,Button,ButtonRect))
                    &&TestTrue(TEXT("Preset caption has actual arranged geometry"),HoloWidgetBounds(SlateRoot,Caption,TextRect)))
                {
                    TestTrue(TEXT("Each preset text rectangle stays inside its own button"),TextRect.Min.X>=ButtonRect.Min.X&&TextRect.Max.X<=ButtonRect.Max.X&&TextRect.Min.Y>=ButtonRect.Min.Y&&TextRect.Max.Y<=ButtonRect.Max.Y);
                    const double DesiredWidth=Caption->GetCachedWidget()->GetDesiredSize().X;
                    const FString CaptionMetrics=FString::Printf(TEXT("Preset '%s': desired text %.2fpx, arranged text %.2fpx, button %.2fpx"),PresetNames[Preset],DesiredWidth,TextRect.GetSize().X,ButtonRect.GetSize().X);
                    AddInfo(CaptionMetrics);
                    TestTrue(*FString::Printf(TEXT("The complete preset caption fits without ellipsis or clipping (%s)"),*CaptionMetrics),DesiredWidth<=TextRect.GetSize().X+.5);
                }
            }
            Button->OnClicked.Broadcast();
        }
    }
    TestTrue(TEXT("Camera preset buttons emit each typed preset exactly once"),Presets==TArray<int32>({0,1,2}));
    int32 PlanetCount=0;
    for (const auto& Planet:Session->GetCampaign()->GetState().Planets)
    {
        if (Planet.SystemId!=Map->GetFocusedSystemId()||Planet.bDestroyed) {continue;}++PlanetCount;
        auto* Button=Cast<UButton>(Holo->WidgetTree->FindWidget(FName(*FString::Printf(TEXT("HoloPlanet%d"),Planet.Id))));
        if (TestNotNull(TEXT("Each actual live planet has a focus action"),Button)) {Button->OnClicked.Broadcast();}
    }
    TestEqual(TEXT("Planet actions emit actual domain IDs"),FocusedPlanets.Num(),PlanetCount);
    for (int32 Id:FocusedPlanets)
    {const auto* Planet=Session->GetCampaign()->FindPlanet(Id);TestTrue(TEXT("Focus action cannot name a fabricated planet"),Planet&&Planet->SystemId==Map->GetFocusedSystemId()&&!Planet->bDestroyed);}
    for (int32 Layer=0;Layer<4;++Layer)
    {
        auto* Toggle=Cast<UCheckBox>(Holo->WidgetTree->FindWidget(FName(*FString::Printf(TEXT("HoloLayer%d"),Layer))));
        if (TestNotNull(TEXT("Actual typed holotable layer control"),Toggle))
        {
            const auto& Style=Toggle->GetWidgetStyle();auto* Caption=Cast<UTextBlock>(Toggle->GetContent());
            if (TestNotNull(TEXT("Layer has a real text caption"),Caption))
            {
                const FLinearColor TextColor=Caption->GetColorAndOpacity().GetSpecifiedColor();
                for (const FSlateBrush* Brush:{&Style.CheckedImage,&Style.CheckedHoveredImage,&Style.CheckedPressedImage})
                {
                    const FLinearColor Fill=Brush->TintColor.GetSpecifiedColor();
                    TestTrue(TEXT("Checked layer text remains readable in normal, hover and pressed states"),UPaxUiStyleLibrary::ContrastRatio(TextColor,Fill)>=4.5f);
                    TestTrue(TEXT("Checked layers retain a visible contrasting outline"),Brush->OutlineSettings.Width>=1.f&&UPaxUiStyleLibrary::ContrastRatio(Brush->OutlineSettings.Color.GetSpecifiedColor(),Fill)>=3.f);
                }
            }
            const bool Checked=!Toggle->IsChecked();Toggle->SetIsChecked(Checked);Toggle->OnCheckStateChanged.Broadcast(Checked);
        }
    }
    TestEqual(TEXT("Layer controls emit real presentation changes"),LayerChanges,4);
    Holo->SelectStar(true);Holo->Refresh();
    auto* StarName=Cast<UTextBlock>(Holo->WidgetTree->FindWidget(TEXT("HoloStarName")));
    const FPaxCampaignSystem* System=nullptr;
    for (const auto& Candidate:Session->GetCampaign()->GetState().Systems)
    {if (Candidate.Id==Map->GetFocusedSystemId()) {System=&Candidate;break;}}
    if (TestNotNull(TEXT("Selecting the star shows its inspector"),StarName)&&TestNotNull(TEXT("Actual focused system exists"),System))
    {TestEqual(TEXT("Star inspector uses the authoritative system name"),StarName->GetText().ToString(),FString(UTF8_TO_TCHAR(System->Name.c_str())));}
    TArray<UWidget*> Widgets;Holo->WidgetTree->GetAllWidgets(Widgets);
    int32 Panels=0;
    for (UWidget* Widget:Widgets)
    {
        if (const auto* Text=Cast<UTextBlock>(Widget))
        {TestFalse(TEXT("Reference-only stellar data is never presented as campaign fact"),Text->GetText().ToString().Contains(TEXT("G2V"))||Text->GetText().ToString().Contains(TEXT("Nova Roma")));}
        auto* Panel=Cast<UBorder>(Widget);if (!Panel||Panel->GetBrushColor().A<=.01f||!Panel->IsVisible()) {continue;}
        FBox2D Bounds;
        if (TestTrue(TEXT("Holotable panel has actual arranged bounds"),HoloWidgetBounds(SlateRoot,Panel,Bounds)))
        {
            ++Panels;
            TestFalse(TEXT("Holotable instruments preserve the central RTS area"),Bounds.Intersect(FBox2D(FVector2D(340,100),FVector2D(1160,600))));
            TestTrue(TEXT("Holotable panels fit the available native workspace"),Bounds.Min.X>=0&&Bounds.Min.Y>=0&&Bounds.Max.X<=1680&&Bounds.Max.Y<=800);
        }
    }
    TestTrue(TEXT("Native holotable supplies actual compact panels"),Panels>=2);
    TestTrue(TEXT("Instrument selection and layer changes never mutate the campaign"),StateBefore==Session->GetCampaign()->StateHash());
    const FPaxCampaignPlanet* Home=nullptr;
    for (const auto& Planet:Session->GetCampaign()->GetState().Planets) {if (Planet.OwnerEmpireId==0&&Planet.SystemId==Map->GetFocusedSystemId()) {Home=&Planet;break;}}
    const auto* Farm=FPaxResearchCatalog::BuildingByKey("pb_farm_1");
    if (TestNotNull(TEXT("Own planet for actual close-zoom telemetry"),Home)&&TestNotNull(TEXT("Actual unbuilt farm"),Farm))
    {
        const int32 HomeId=Home->Id;FPaxCampaignCommand Build;Build.Kind=EPaxCampaignCommandKind::Building;Build.EmpireId=0;Build.PlanetId=HomeId;Build.DefinitionId=Farm->Id;
        TestTrue(TEXT("A real paid construction supplies close-zoom progress"),Session->SubmitCommand(Build));
        FVector Position;
        if (TestTrue(TEXT("Actual own planet has a world position"),Map->GetPlanetPosition(HomeId,Position)))
        {
            Rig->GetOrbitComponent()->Focus(Position,2000);
            TestEqual(TEXT("A real planet focus at 2000 keeps its close-zoom callout"),Holo->GetDetailPlanetId(),HomeId);
            FPaxHoloPlanetDetails Details;
            if (TestTrue(TEXT("Close-zoom details come from the actual planet"),Holo->GetPlanetDetails(HomeId,Details)))
            {
                Home=Session->GetCampaign()->FindPlanet(HomeId);
                TestTrue(TEXT("Own details are available without fabricated analysis"),Details.bKnown);
                TestEqual(TEXT("Close callout reports actual population"),Details.Population,Home->Population);
                TestEqual(TEXT("Close callout reports actual defense"),Details.Defense,Home->Defense);
                TestEqual(TEXT("Close callout reports the actual planet type"),Details.TypeId,Home->TypeId);
                TestEqual(TEXT("Close callout reports the actual owner"),Details.OwnerEmpireId,Home->OwnerEmpireId);
                TestTrue(TEXT("Close callout names the owning empire"),Details.Text.Contains(TEXT("Eigenes Reich")));
                TestTrue(TEXT("Close callout names the planet type"),Details.Text.Contains(TEXT("Ozeanwelt"))||Details.Text.Contains(TEXT("Gesteinswelt"))||Details.Text.Contains(TEXT("Gasriese")));
                TestFalse(TEXT("Close callout no longer lists building counts"),Details.Text.Contains(TEXT("Gebäude"))||Details.Text.Contains(TEXT("Baustufen")));
                TestFalse(TEXT("Close callout no longer lists construction projects"),Details.Text.Contains(TEXT("Bauprojekt"))||Details.Text.Contains(TEXT("Bauprojekte"))||Details.Text.Contains(FString(UTF8_TO_TCHAR(Farm->Name.c_str()))));
            }
            for (const FString& CalloutText : Holo->GetVisibleCalloutTexts())
            {
                TestFalse(TEXT("World callouts never reintroduce building counters"),CalloutText.Contains(TEXT("Anlagen"))||CalloutText.Contains(TEXT("Baustufen")));
            }
            int32 BuildRequests=0,RequestedPlanet=0;
            Holo->OnPlanetBuild.AddLambda([&BuildRequests,&RequestedPlanet](int32 PlanetId){++BuildRequests;RequestedPlanet=PlanetId;});
            auto* BuildButton=Cast<UButton>(Holo->WidgetTree->FindWidget(TEXT("HoloPlanetBuild")));
            if (TestNotNull(TEXT("The reduced close-up exposes a real build action"),BuildButton))
            {
                Holo->Refresh();
                TestTrue(TEXT("The build action is visible while a planet close-up is focused"),BuildButton->IsVisible());
                BuildButton->OnClicked.Broadcast();
                TestEqual(TEXT("The build action opens exactly the focused planet"),RequestedPlanet,HomeId);
                TestEqual(TEXT("The build action fires once per activation"),BuildRequests,1);
            }
        }
    }
    FPaxCampaignSetup Legacy;Legacy.bExpandedCatalog=false;
    if (!TestTrue(TEXT("Legacy campaign can replace the expanded fixture"),Session->NewCampaign(Legacy))) {return false;}
    Map->BindCampaign(Session);Map->UpdateSystemDetail(1,12000);Holo->Refresh();
    TestFalse(TEXT("Original rulesets retain their original presentation"),Holo->IsActiveSystem());
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxHoloShellPlacementTest,"Pax.Campaign.UI.HoloShellPlacement",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)

bool FPaxHoloShellPlacementTest::RunTest(const FString& Parameters)
{
    UWorld* World=FAutomationEditorCommonUtils::CreateNewMap();if (!World) {return false;}
    UGameInstance* Instance=NewObject<UGameInstance>(GetTransientPackage());
    auto* Session=NewObject<UPaxCampaignSubsystem>(Instance);
    FPaxCampaignSetup Setup;Setup.bExpandedCatalog=true;if (!Session->NewCampaign(Setup)) {return false;}
    auto* Map=World->SpawnActor<APaxGalaxyMapActor>();Map->BuildGalaxy(Setup.Seed,Setup.SystemCount);Map->BindCampaign(Session);Map->UpdateSystemDetail(1,12000);
    auto* Rig=World->SpawnActor<APaxGalaxyCameraRig>();
    auto* Visuals=World->SpawnActor<APaxCampaignVisualsActor>();Visuals->BindCampaign(Session,Map);
    auto* Shell=CreateWidget<UPaxAppShellWidget>(Instance,UPaxAppShellWidget::StaticClass());
    if (!TestNotNull(TEXT("Actual campaign shell for holotable integration"),Shell)) {return false;}
    Shell->BindCampaign(Session);Shell->ShowScreen(EPaxAppScreen::Galaxy);Shell->SetHoloContext(Map,Rig->GetOrbitComponent(),Visuals,nullptr);
    auto* Holo=Shell->GetHoloSystemWidget();if (!TestNotNull(TEXT("The shell owns the native holotable"),Holo)) {return false;}
    TestTrue(TEXT("The holotable belongs to the galaxy page instead of a second viewport HUD"),Holo->GetParent()!=nullptr);
    const TSharedRef<SWidget> Root=Shell->TakeWidget();Root->SlatePrepass(1.f);
    UPanelWidget* OriginalParent=Holo->GetParent();
    UWidget* OriginalPlanet=Holo->WidgetTree->FindWidget(TEXT("HoloPlanet11"));
    for (int32 Index=0;Index<5;++Index) {Shell->Refresh();}
    TestTrue(TEXT("Periodic shell refresh keeps the same holotable parent"),OriginalParent==Holo->GetParent());
    TestTrue(TEXT("Periodic shell refresh keeps live planet controls stable"),OriginalPlanet&&OriginalPlanet==Holo->WidgetTree->FindWidget(TEXT("HoloPlanet11")));
    auto Bounds=[&Root](UWidget* Widget,FBox2D& Out)
    {
        return Widget&&Widget->GetCachedWidget().IsValid()&&HoloBounds(Root,FGeometry::MakeRoot(FVector2D(1920,1080),FSlateLayoutTransform()),Widget->GetCachedWidget().ToSharedRef(),Out);
    };
    FBox2D HoloRect,HeaderRect,NavigationRect,FleetRect,FooterRect;
    if (TestTrue(TEXT("The actual holotable has arranged native bounds"),Bounds(Holo,HoloRect))
        &&TestTrue(TEXT("Actual shell header has bounds"),Bounds(Shell->WidgetTree->FindWidget(TEXT("ShellHeader")),HeaderRect))
        &&TestTrue(TEXT("Actual domain navigation has bounds"),Bounds(Shell->WidgetTree->FindWidget(TEXT("DomainNavigation")),NavigationRect))
        &&TestTrue(TEXT("Actual fleet tray has bounds"),Bounds(Shell->WidgetTree->FindWidget(TEXT("FleetTray")),FleetRect))
        &&TestTrue(TEXT("Actual selection footer has bounds"),Bounds(Shell->WidgetTree->FindWidget(TEXT("CampaignSelectionCount")),FooterRect)))
    {
        AddInfo(FString::Printf(TEXT("Actual HoloRect=(%.2f,%.2f)-(%.2f,%.2f), FooterRect=(%.2f,%.2f)-(%.2f,%.2f), FleetRect=(%.2f,%.2f)-(%.2f,%.2f)"),HoloRect.Min.X,HoloRect.Min.Y,HoloRect.Max.X,HoloRect.Max.Y,FooterRect.Min.X,FooterRect.Min.Y,FooterRect.Max.X,FooterRect.Max.Y,FleetRect.Min.X,FleetRect.Min.Y,FleetRect.Max.X,FleetRect.Max.Y));
        TArray<UWidget*> Instruments;Holo->WidgetTree->GetAllWidgets(Instruments);
        for(auto* Instrument:Instruments)
        {auto* Panel=Cast<UBorder>(Instrument);FBox2D PanelRect;if(Panel&&Panel->IsVisible()&&Panel->GetBrushColor().A>.01f&&Bounds(Panel,PanelRect)){AddInfo(FString::Printf(TEXT("Holo panel %s=(%.2f,%.2f)-(%.2f,%.2f), intersectsFooter=%d"),*Panel->GetName(),PanelRect.Min.X,PanelRect.Min.Y,PanelRect.Max.X,PanelRect.Max.Y,PanelRect.Intersect(FooterRect)));}}
        TestTrue(TEXT("Holotable starts to the right of domain navigation"),HoloRect.Min.X>=NavigationRect.Max.X);
        TestTrue(TEXT("Holotable starts beneath resources and clock"),HoloRect.Min.Y>=HeaderRect.Max.Y);
        TestTrue(TEXT("Holotable ends before the fleet tray"),HoloRect.Max.Y<=FleetRect.Min.Y);
        auto PositiveOverlap=[](const FBox2D& A,const FBox2D& B)
        {return FMath::Min(A.Max.X,B.Max.X)>FMath::Max(A.Min.X,B.Min.X)&&FMath::Min(A.Max.Y,B.Max.Y)>FMath::Max(A.Min.Y,B.Min.Y);};
        TestFalse(TEXT("Holotable cannot cover any positive area of the selection footer"),PositiveOverlap(HoloRect,FooterRect));
        for(auto* Instrument:Instruments)
        {auto* Panel=Cast<UBorder>(Instrument);FBox2D Rect;if(Panel&&Panel->IsVisible()&&Panel->GetBrushColor().A>.01f&&Bounds(Panel,Rect)){TestFalse(TEXT("Every actual visible holotable panel leaves the footer uncovered"),PositiveOverlap(Rect,FooterRect));}}
    }
    Shell->ShowScreen(EPaxAppScreen::Research);
    TestFalse(TEXT("An inactive galaxy-page instrument cannot block research input"),Holo->IsPointerOverControls(FVector2D(500,800)));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxLegacyHoloViewModeTest,"Pax.Campaign.UI.LegacyHoloViewMode",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FPaxLegacyHoloViewModeTest::RunTest(const FString& Parameters)
{
    if(!GEngine){return false;}TStrongObjectPtr<UGameUserSettings> Previous(GEngine->GameUserSettings);
    TStrongObjectPtr<UPaxUiTestSettings> Settings(NewObject<UPaxUiTestSettings>());Settings->SetToDefaults();Settings->SetPhysicalScaleView(true);
    Settings->IsolatedFile=FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir()/TEXT("QualityUpgrade")/(TEXT("legacy-view-")+FGuid::NewGuid().ToString(EGuidFormats::Digits)+TEXT(".ini")));
    GEngine->GameUserSettings=Settings.Get();ON_SCOPE_EXIT{GEngine->GameUserSettings=Previous.Get();IFileManager::Get().Delete(*Settings->IsolatedFile,false,true);};
    auto* World=FAutomationEditorCommonUtils::CreateNewMap();if(!World){return false;}
    auto* Instance=NewObject<UGameInstance>(GetTransientPackage());auto* Session=NewObject<UPaxCampaignSubsystem>(Instance);
    FPaxCampaignSetup Setup;Setup.bExpandedCatalog=true;Setup.PhysicalWorldVersion=0;if(!Session->NewCampaign(Setup)){return false;}
    auto* Map=World->SpawnActor<APaxGalaxyMapActor>();Map->BuildGalaxy(Setup.Seed,Setup.SystemCount);Map->BindCampaign(Session);Map->UpdateSystemDetail(1,12000);
    Map->SetSystemViewMode(EPaxSystemViewMode::PhysicalScale);
    TestFalse(TEXT("An old expanded campaign cannot acquire physical data by changing a presentation preference"),Map->IsPhysicalSystemModel());
    auto* Rig=World->SpawnActor<APaxGalaxyCameraRig>();auto* Visuals=World->SpawnActor<APaxCampaignVisualsActor>();Visuals->BindCampaign(Session,Map);
    auto* Holo=CreateWidget<UPaxHoloSystemWidget>(Instance,UPaxHoloSystemWidget::StaticClass());if(!Holo){return false;}
    Holo->SetContext(Session,Map,Rig->GetOrbitComponent(),Visuals);const auto Root=Holo->TakeWidget();Holo->Refresh();
    TestTrue(TEXT("The old expanded campaign still has its real tactical instruments"),Holo->IsActiveSystem());
    auto* Label=Cast<UTextBlock>(Holo->WidgetTree->FindWidget(TEXT("HoloScaleLabel")));
    TestNull(TEXT("Old and new campaigns expose one system view without a scale toggle"), Holo->WidgetTree->FindWidget(TEXT("HoloViewMode")));
    TestTrue(TEXT("Loading the old display preference leaves its settings intact"), Settings->GetPhysicalScaleView());
    TestEqual(TEXT("The system view never writes the obsolete preference"), Settings->SaveCount, 0);
    if(TestNotNull(TEXT("Scale classification is a real displayed label"),Label))
    {TestTrue(TEXT("Legacy scale is explicitly described as schematic"),Label->GetText().ToString().Contains(TEXT("schematisch")));TestFalse(TEXT("A legacy preference never claims a physical scale"),Label->GetText().ToString().Contains(TEXT("Maßstäblich")));}
    return true;
}

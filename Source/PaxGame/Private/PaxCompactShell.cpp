#include "PaxHullPanel.h"
#include "PaxTacticalHud.h"
#include "PaxAppShellWidget.h"
#include "PaxScrollFadeOverlay.h"
#include "PaxCampaignSubsystem.h"
#include "PaxShellActionButton.h"
#include "PaxHoloSystemWidget.h"
#include "PaxUiTheme.h"
#include "PaxUiGlyph.h"
#include "PaxTextBlock.h"
#include "PaxGameUserSettings.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/ButtonSlot.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/EditableTextBox.h"
#include "Components/ComboBoxString.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/Image.h"
#include "Components/Overlay.h"
#include "Components/OverlaySlot.h"
#include "Components/ProgressBar.h"
#include "Components/ScrollBox.h"
#include "Components/ScaleBox.h"
#include "Components/ScaleBoxSlot.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Components/WidgetSwitcher.h"
#include "Components/WrapBox.h"
#include "GeneralProjectSettings.h"
#include "Engine/Texture2D.h"
#include "Misc/PackageName.h"
#include "Brushes/SlateColorBrush.h"

namespace
{
    FString Credit() {return GetDefault<UGeneralProjectSettings>()->CompanyName;}
    FString Version() {return GetDefault<UGeneralProjectSettings>()->ProjectVersion;}
    UTextBlock* DirectText(UWidgetTree* Tree,const FString& RawValue,int32 Size,FName Name=NAME_None)
    {auto* Text=Tree->ConstructWidget<UPaxTextBlock>(UPaxTextBlock::StaticClass(),Name);FPaxUiTheme::ApplyText(Text,Size);Text->SetText(FText::FromString(FPaxLocalization::Translate(RawValue)));return Text;}
    void StyleTitleAction(UButton* Button)
    {
        const FName Name = Button->GetFName();
        const auto Tone = Name == TEXT("TitleNew") || Name == TEXT("TitleResume")
            ? EPaxUiTone::Action : Name == TEXT("TitleQuit") ? EPaxUiTone::Danger : EPaxUiTone::Navigation;
        FPaxUiTheme::ApplyButton(Button, Tone);
        TArray<UWidget*> Children;if(auto* Panel=Cast<UPanelWidget>(Button->GetContent())){for(auto* Child:Panel->GetAllChildren()){Children.Add(Child);}}else{Children.Add(Button->GetContent());}
        for(auto* Child:Children)
        {
            if(auto* Text=Cast<UTextBlock>(Child))
            {
                Text->SetJustification(ETextJustify::Left);
                Text->SetFont(FPaxUiTheme::Font(17,true,true));
                Text->SetText(FText::FromString(Text->GetText().ToString().ToUpper()));
            }
        }
    }
}

void UPaxAppShellWidget::BuildShell()
{
    Setup.bExpandedCatalog=true;Setup.PhysicalWorldVersion=1;Setup.CombatFeedbackVersion=1;Setup.ResearchPacingVersion=1;Setup.SalvageVersion=1;
    Setup.AstronomicalDaysPerSimSecondMillionths = FPaxCampaignSetup::CurrentAstronomicalDaysPerSimSecondMillionths;
    Setup.FreeTravelVersion = 1;
    Setup.RangeTacticsVersion = 1;
    Setup.EscortVersion = 1;
    Setup.CombatBalanceVersion = 1;
    // The frontier colony is an optional scenario, not part of the default
    // one-home-world start. The New Game page exposes it explicitly.
    Setup.FrontierSectorVersion = 0;
    Setup.FreePortVersion = 1;
    if(const auto* Race=FPaxCampaignCatalog::RacePreset(2)){Setup.PlayerRace=*Race;Setup.VisualStyle=0;}
    if(Draft.Name.empty()){Draft.Name="Spitze I";Draft.ModuleIds={1};}
    auto* Overlay=WidgetTree->ConstructWidget<UOverlay>(UOverlay::StaticClass(),TEXT("AppShellRoot"));WidgetTree->RootWidget=Overlay;
    Overlay->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
    FSlateBrush MenuBackground;
    if(FPaxUiTheme::MeshyMenuBackground(MenuBackground))
    {
        MenuBackdrop=WidgetTree->ConstructWidget<UImage>(UImage::StaticClass(),TEXT("MeshyMenuBackdrop"));
        MenuBackdrop->SetBrush(MenuBackground);
        MenuBackdrop->SetColorAndOpacity(FLinearColor(1.f,1.f,1.f,.90f));
        MenuBackdrop->SetVisibility(ESlateVisibility::HitTestInvisible);
        auto* BackdropLayout=Overlay->AddChildToOverlay(MenuBackdrop);
        BackdropLayout->SetHorizontalAlignment(HAlign_Fill);
        BackdropLayout->SetVerticalAlignment(VAlign_Fill);
    }
    auto* Margin=WidgetTree->ConstructWidget<UPaxHullPanel>();Margin->SetBrushColor(FLinearColor::Transparent);Margin->SetPadding(FMargin(8,6));Margin->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
    auto* Main=WidgetTree->ConstructWidget<UVerticalBox>();Main->SetVisibility(ESlateVisibility::SelfHitTestInvisible);Margin->SetContent(Main);
    auto* MainLayout=Overlay->AddChildToOverlay(Margin);MainLayout->SetHorizontalAlignment(HAlign_Fill);MainLayout->SetVerticalAlignment(VAlign_Fill);
    auto* HeaderFrame=WidgetTree->ConstructWidget<UPaxHullPanel>(UPaxHullPanel::StaticClass(),TEXT("ShellHeader"));FPaxUiTheme::ApplyPanel(HeaderFrame);HeaderFrame->SetPadding(FMargin(8,3));
    Header=WidgetTree->ConstructWidget<UVerticalBox>();HeaderFrame->SetContent(Header);Main->AddChildToVerticalBox(HeaderFrame)->SetPadding(FMargin(0,0,0,4));
    auto* Top=WidgetTree->ConstructWidget<UHorizontalBox>();Header->AddChildToVerticalBox(Top);
    ResourceBand = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(), TEXT("CampaignResources"));
    ResourceBand->SetClipping(EWidgetClipping::ClipToBounds);
    auto* ResourceLayout = Top->AddChildToHorizontalBox(ResourceBand);
    ResourceLayout->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
    ResourceLayout->SetVerticalAlignment(VAlign_Center);
    ResourceValues.Add(AddMetric(ResourceBand, TEXT("Energie"), EPaxUiMetric::Energy, 13, false, TEXT("CampaignEnergyValue")));
    ResourceValues.Add(AddMetric(ResourceBand, TEXT("Legierungen"), EPaxUiMetric::Alloys, 13, false, TEXT("CampaignAlloysValue")));
    ResourceValues.Add(AddMetric(ResourceBand, TEXT("Credits"), EPaxUiMetric::Influence, 13, false,
        TEXT("CampaignInfluenceValue"), TEXT("CampaignCurrencyLabel")));
    CurrencyLabel = Cast<UTextBlock>(WidgetTree->FindWidget(TEXT("CampaignCurrencyLabel")));
    ResourceValues.Add(AddMetric(ResourceBand, TEXT("Forschung"), EPaxUiMetric::Research, 13, false, TEXT("CampaignResearchValue")));
    ResourceFlyout=DirectText(WidgetTree,TEXT(""),14,TEXT("ResourceFlyout"));
    ResourceFlyout->SetFont(FPaxUiTheme::NumberFont(14));
    ResourceFlyout->SetVisibility(ESlateVisibility::Collapsed);
    ResourceFlyout->SetAutoWrapText(false);
    auto* FlyoutLayout=Overlay->AddChildToOverlay(ResourceFlyout);
    FlyoutLayout->SetHorizontalAlignment(HAlign_Center);
    FlyoutLayout->SetVerticalAlignment(VAlign_Top);
    FlyoutLayout->SetPadding(FMargin(0,42,0,0));
    ClockText=DirectText(WidgetTree,TEXT(""),12);ClockText->SetFont(FPaxUiTheme::NumberFont(12));ClockText->SetAutoWrapText(false);ClockText->SetTextOverflowPolicy(ETextOverflowPolicy::Ellipsis);
    auto* ClockLayout=Top->AddChildToHorizontalBox(ClockText);ClockLayout->SetVerticalAlignment(VAlign_Center);ClockLayout->SetPadding(FMargin(6,0));
    auto TopAction=[this,Top](const FString& Label,FName Action,float Width)
    {
        auto* Cell=WidgetTree->ConstructWidget<UVerticalBox>();
        auto* Size=WidgetTree->ConstructWidget<USizeBox>();Size->SetWidthOverride(Width);Size->SetContent(Cell);
        Top->AddChildToHorizontalBox(Size)->SetPadding(FMargin(2,0));
        auto* Control = Button(Cell,Label,Action);
        if (auto* Caption = Cast<UTextBlock>(Control->GetContent())) { Caption->SetJustification(ETextJustify::Center); }
        return Control;
    };
    PauseButton=TopAction(TEXT("Pause"),TEXT("Pause"),94);TempoButton=TopAction(TEXT("1×"),TEXT("Speed"),40);FPaxUiTheme::SetToolTipText(TempoButton, FText::FromString(TEXT("Simulationstempo 1× / 2× / 4×")));
    OrbitButton=TopAction(TEXT("Bahn 30×"),TEXT("OrbitScale"),76);FPaxUiTheme::SetToolTipText(OrbitButton, FText::FromString(TEXT("Orbitaler Zeitraffer 1× / 30× / 120×. Nur Darstellung – Simulation, Spielstand und Balance bleiben unverändert.")));
    FPaxUiTheme::SetToolTipText(TopAction(TEXT("Auswahl"),TEXT("Inspector"),72), FText::FromString(TEXT("Inspektor für die Kartenauswahl öffnen oder schließen")));
    // The banner is a real button so a click opens the research workspace. The
    // transparent style keeps the large centered text as the only visible face.
    auto* ResearchBanner=WidgetTree->ConstructWidget<UPaxShellActionButton>(UPaxShellActionButton::StaticClass(),TEXT("CurrentResearchBanner"));
    ResearchBanner->InitializeAction(TEXT("Route"),static_cast<int32>(EPaxAppScreen::Research),0);
    ResearchBanner->Activated.BindUObject(this,&UPaxAppShellWidget::HandleAction);
    ResearchBanner->SetStyle(FPaxUiTheme::TransparentButtonStyle());
    FPaxUiTheme::SetToolTipText(ResearchBanner,FText::FromString(TEXT("Zur Forschung wechseln")));
    CurrentResearchBanner=ResearchBanner;
    auto* ResearchBannerSlot=Main->AddChildToVerticalBox(ResearchBanner);
    ResearchBannerSlot->SetHorizontalAlignment(HAlign_Center);
    ResearchBannerSlot->SetPadding(FMargin(0,2,0,2));
    auto* ResearchBannerContent=WidgetTree->ConstructWidget<UVerticalBox>();
    ResearchBanner->SetContent(ResearchBannerContent);
    CurrentResearchTitle=DirectText(WidgetTree,TEXT("Keine Forschung aktiv"),24,TEXT("CurrentResearchTitle"));
    CurrentResearchTitle->SetFont(FPaxUiTheme::Font(24,true,true));
    CurrentResearchTitle->SetJustification(ETextJustify::Center);
    CurrentResearchTitle->SetColorAndOpacity(FSlateColor(FPaxUiTheme::MetricColor(EPaxUiMetric::Research)));
    CurrentResearchTitle->SetAutoWrapText(false);
    CurrentResearchTitle->SetTextOverflowPolicy(ETextOverflowPolicy::Ellipsis);
    ResearchBannerContent->AddChildToVerticalBox(CurrentResearchTitle)->SetHorizontalAlignment(HAlign_Center);
    CurrentResearchMeta=DirectText(WidgetTree,TEXT(""),12,TEXT("CurrentResearchMeta"));
    CurrentResearchMeta->SetJustification(ETextJustify::Center);
    CurrentResearchMeta->SetAutoWrapText(false);
    CurrentResearchMeta->SetTextOverflowPolicy(ETextOverflowPolicy::Ellipsis);
    ResearchBannerContent->AddChildToVerticalBox(CurrentResearchMeta)->SetHorizontalAlignment(HAlign_Center);
    auto* Workspace=WidgetTree->ConstructWidget<UHorizontalBox>();Workspace->SetVisibility(ESlateVisibility::SelfHitTestInvisible);Main->AddChildToVerticalBox(Workspace)->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
    NavigationFrame=WidgetTree->ConstructWidget<UPaxHullPanel>(UPaxHullPanel::StaticClass(),TEXT("DomainNavigation"));FPaxUiTheme::ApplyPanel(NavigationFrame);NavigationFrame->SetPadding(FMargin(4,6));
    auto* Nav=WidgetTree->ConstructWidget<UVerticalBox>();NavigationFrame->SetContent(Nav);
    NavigationSize=WidgetTree->ConstructWidget<USizeBox>();NavigationSize->SetWidthOverride(88);NavigationSize->SetContent(NavigationFrame);
    auto* NavigationSlot=Workspace->AddChildToHorizontalBox(NavigationSize);
    NavigationSlot->SetPadding(FMargin(0,0,6,0));
    NavigationSlot->SetVerticalAlignment(VAlign_Top);
    struct FRoute { const TCHAR* Name; const TCHAR* Caption; EPaxAppScreen Screen; EPaxUiGlyph Glyph; FName Action; FName WidgetName; };
    const FRoute Routes[] = {
        {TEXT("Zum vorherigen Arbeitsbereich"),TEXT("Zurück"),EPaxAppScreen::Galaxy,EPaxUiGlyph::Back,TEXT("WorkspaceBack"),TEXT("WorkspaceBackNav")},
        {TEXT("Galaxiekarte"),TEXT("Galaxie"),EPaxAppScreen::Galaxy,EPaxUiGlyph::Galaxy,TEXT("Route"),TEXT("GalaxyMapNav")},
        {TEXT("Systemkarte"),TEXT("System"),EPaxAppScreen::Galaxy,EPaxUiGlyph::System,TEXT("SystemMap"),TEXT("SystemMapNav")},
        {TEXT("Planetenverwaltung öffnen"),TEXT("Planeten"),EPaxAppScreen::Planet,EPaxUiGlyph::Planet,TEXT("PlanetDirectory"),TEXT("PlanetDirectoryNav")},
        {TEXT("Forschung"),TEXT("Forschung"),EPaxAppScreen::Research,EPaxUiGlyph::Research,TEXT("Route"),NAME_None},
        {TEXT("Schiffswerft"),TEXT("Werft"),EPaxAppScreen::Shipyard,EPaxUiGlyph::Shipyard,TEXT("Route"),NAME_None},
        {TEXT("Flotten"),TEXT("Flotte"),EPaxAppScreen::Fleet,EPaxUiGlyph::Fleet,TEXT("Route"),NAME_None},
        {TEXT("Gefecht"),TEXT("Kampf"),EPaxAppScreen::Battle,EPaxUiGlyph::Battle,TEXT("Route"),NAME_None},
        {TEXT("Reich"),TEXT("Reich"),EPaxAppScreen::Empire,EPaxUiGlyph::Empire,TEXT("Route"),NAME_None},
        {TEXT("Hauptmenü"),TEXT("Menü"),EPaxAppScreen::Title,EPaxUiGlyph::Options,TEXT("Route"),NAME_None}};
    for (const auto& Route : Routes)
    {
        auto* Control = Button(Nav, Route.Name, Route.Action, static_cast<int32>(Route.Screen), 0, Route.WidgetName);
        if (Route.Action == TEXT("WorkspaceBack")) { WorkspaceBackNav = Control; }
        else if (Route.Action == TEXT("SystemMap")) { SystemMapNav = Control; }
        else if (Route.Action == TEXT("PlanetDirectory")) { PlanetDirectoryNav = Control; }
        else { NavigationButtons.Add(static_cast<int32>(Route.Screen), Control); }
        auto* Contents = WidgetTree->ConstructWidget<UVerticalBox>();
        const FName Role = GlyphColorRole(Route.Action, static_cast<int32>(Route.Screen));
        auto* Glyph=PixelGlyph(Route.Glyph,FPaxUiTheme::ActionColor(Role),16);
        Contents->AddChildToVerticalBox(Glyph)->SetHorizontalAlignment(HAlign_Center);
        auto* Caption = DirectText(WidgetTree,Route.Caption,12);
        Caption->SetColorAndOpacity(FSlateColor::UseForeground());
        Caption->SetJustification(ETextJustify::Center);
        Caption->SetFont(FPaxUiTheme::Font(12,true,true));
        auto* CaptionFit = WidgetTree->ConstructWidget<UScaleBox>();
        CaptionFit->SetStretch(EStretch::ScaleToFit);
        CaptionFit->SetStretchDirection(EStretchDirection::DownOnly);
        CaptionFit->SetContent(Caption);
        Contents->AddChildToVerticalBox(CaptionFit)->SetPadding(FMargin(0,2,0,0));
        Control->SetContent(Contents);
        if (auto* ContentLayout=Cast<UButtonSlot>(Contents->Slot))
        {
            ContentLayout->SetPadding(FMargin(3,5));
            ContentLayout->SetHorizontalAlignment(HAlign_Fill);
        }
        FPaxUiTheme::SetToolTipText(Control, FText::FromString(Route.Name));
    }
    auto* ViewColumn=WidgetTree->ConstructWidget<UVerticalBox>();ViewColumn->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
    Workspace->AddChildToHorizontalBox(ViewColumn)->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
    EventRail=WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(),TEXT("CampaignEventRail"));
    EventRail->SetVisibility(ESlateVisibility::Collapsed);ViewColumn->AddChildToVerticalBox(EventRail)->SetPadding(FMargin(0,0,0,4));
    auto* View = WidgetTree->ConstructWidget<UOverlay>();
    View->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
    ViewColumn->AddChildToVerticalBox(View)->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
    Pages=WidgetTree->ConstructWidget<UWidgetSwitcher>(UWidgetSwitcher::StaticClass(),TEXT("ShellPages"));
    Pages->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
    auto* PageLayer = View->AddChildToOverlay(Pages);
    PageLayer->SetHorizontalAlignment(HAlign_Fill);
    PageLayer->SetVerticalAlignment(VAlign_Fill);
    PlanetDirectoryFrame = WidgetTree->ConstructWidget<UPaxHullPanel>(UPaxHullPanel::StaticClass(), TEXT("PlanetDirectoryPanel"));
    FPaxUiTheme::ApplyPanel(PlanetDirectoryFrame, true);
    PlanetDirectoryFrame->SetPadding(FMargin(10));
    auto* DirectoryBody = WidgetTree->ConstructWidget<UVerticalBox>();
    PlanetDirectoryFrame->SetContent(DirectoryBody);
    PlanetDirectoryHeading = Text(DirectoryBody, TEXT("Planeten"), 21);
    auto* DirectoryScroll = WidgetTree->ConstructWidget<UScrollBox>();
    DirectoryScroll->SetConsumeMouseWheel(EConsumeMouseWheel::Always);
    PlanetDirectoryList = WidgetTree->ConstructWidget<UVerticalBox>();
    DirectoryScroll->AddChild(PlanetDirectoryList);
    auto* ScrollSize = WidgetTree->ConstructWidget<USizeBox>();
    ScrollSize->SetMaxDesiredHeight(260);
    ScrollSize->SetContent(DirectoryScroll);
    DirectoryBody->AddChildToVerticalBox(ScrollSize);
    auto* DirectorySize = WidgetTree->ConstructWidget<USizeBox>();
    DirectorySize->SetWidthOverride(230);
    DirectorySize->SetContent(PlanetDirectoryFrame);
    auto* DirectoryLayer = View->AddChildToOverlay(DirectorySize);
    DirectoryLayer->SetHorizontalAlignment(HAlign_Left);
    DirectoryLayer->SetVerticalAlignment(VAlign_Top);
    DirectoryLayer->SetPadding(FMargin(1, 108, 0, 0));
    PlanetDirectoryFrame->SetVisibility(ESlateVisibility::Collapsed);
    const FName Names[]={TEXT("TitlePage"),TEXT("NewGamePage"),TEXT("SavePage"),TEXT("LoadPage"),TEXT("MultiplayerPage"),TEXT("OptionsPage"),TEXT("GalaxyPage"),TEXT("PlanetPage"),TEXT("ResearchPage"),TEXT("ShipyardPage"),TEXT("FleetPage"),TEXT("BattlePage"),TEXT("EmpirePage")};
    for(int32 Index=0;Index<UE_ARRAY_COUNT(Names);++Index){NewPage(static_cast<EPaxAppScreen>(Index),Names[Index]);}
    HoloSystemWidget=WidgetTree->ConstructWidget<UPaxHoloSystemWidget>(UPaxHoloSystemWidget::StaticClass(),TEXT("SystemHoloHud"));
    // The two equal fill cells keep the fleet tray centered while the status
    // receives only the space to its left. Neither can paint over the other.
    auto* FooterRow=WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(),TEXT("CampaignFooterRow"));
    FooterRow->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
    Main->AddChildToVerticalBox(FooterRow)->SetPadding(FMargin(0,3,0,0));
    FooterFrame=WidgetTree->ConstructWidget<UPaxHullPanel>();FooterFrame->SetBrushColor(FLinearColor::Transparent);
    FooterFrame->SetPadding(FMargin(96,0,8,0));FooterFrame->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
    auto* Feedback=WidgetTree->ConstructWidget<UVerticalBox>();FooterFrame->SetContent(Feedback);
    FleetSelectionText=DirectText(WidgetTree,TEXT(""),11,TEXT("CampaignSelectionCount"));Feedback->AddChildToVerticalBox(FleetSelectionText);
    FleetSelectionText->SetAutoWrapText(false);
    FleetSelectionText->SetTextOverflowPolicy(ETextOverflowPolicy::Ellipsis);
    StatusText=DirectText(WidgetTree,TEXT("Bereit."),12,TEXT("CampaignOrderFeedback"));
    StatusText->SetAutoWrapText(false);StatusText->SetTextOverflowPolicy(ETextOverflowPolicy::Ellipsis);
    FPaxUiTheme::SetToolTipText(StatusText, FText::FromString(TEXT("Bereit.")));Feedback->AddChildToVerticalBox(StatusText);
    FeedbackSize=WidgetTree->ConstructWidget<USizeBox>();FeedbackSize->SetContent(FooterFrame);
    FeedbackSize->SetClipping(EWidgetClipping::ClipToBounds);
    auto* FeedbackLayout=FooterRow->AddChildToHorizontalBox(FeedbackSize);FeedbackLayout->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
    FeedbackLayout->SetVerticalAlignment(VAlign_Center);
    auto* FleetFrame=WidgetTree->ConstructWidget<UPaxHullPanel>();FPaxUiTheme::ApplyPanel(FleetFrame);FleetFrame->SetPadding(FMargin(4,1));
    FooterRow->AddChildToHorizontalBox(FleetFrame)->SetVerticalAlignment(VAlign_Center);
    FleetTray=WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(),TEXT("FleetTray"));FleetFrame->SetContent(FleetTray);
    for(int32 Number=1;Number<=9;++Number)
    {
        auto* Cell=WidgetTree->ConstructWidget<UVerticalBox>();auto* Size=WidgetTree->ConstructWidget<USizeBox>();Size->SetWidthOverride(PLATFORM_ANDROID ? FPaxUiTheme::AndroidTouchTarget : 34.f);Size->SetContent(Cell);FleetTray->AddChildToHorizontalBox(Size)->SetPadding(FMargin(1,0));
        auto* Group=Button(Cell,FString::FromInt(Number),TEXT("FleetGroup"),Number,0,NAME_None,false);
        if(auto* Label=Cast<UTextBlock>(Group->GetContent())){Label->SetFont(FPaxUiTheme::Font(11));Label->SetJustification(ETextJustify::Center);}
        if(auto* ContentLayout=Cast<UButtonSlot>(Group->GetContent()->Slot)){ContentLayout->SetPadding(FMargin(2,4));}
        FPaxUiTheme::SetToolTipText(Group, FText::FromString(FString::Printf(TEXT("Flotte %d · %d abrufen · Strg+%d zuweisen · Umschalt+Klick zuweisen"),Number,Number,Number)));FleetGroupButtons.Add(Number,Group);
    }
    auto* FooterBalance=WidgetTree->ConstructWidget<USizeBox>();
    FooterBalance->SetVisibility(ESlateVisibility::HitTestInvisible);
    FooterRow->AddChildToHorizontalBox(FooterBalance)->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
    BuildPaxTacticalHud(this,Overlay,Campaign);
    ModalLayer = WidgetTree->ConstructWidget<UOverlay>(UOverlay::StaticClass(), TEXT("ShellConfirmationLayer"));
    auto* ConfirmationLayout = Overlay->AddChildToOverlay(ModalLayer);
    ConfirmationLayout->SetHorizontalAlignment(HAlign_Fill);
    ConfirmationLayout->SetVerticalAlignment(VAlign_Fill);
    auto* Dimmer = WidgetTree->ConstructWidget<UImage>();
    Dimmer->SetBrush(FSlateColorBrush(FLinearColor(0.f, 0.f, 0.f, .72f)));
    auto* DimmerLayout = ModalLayer->AddChildToOverlay(Dimmer);
    DimmerLayout->SetHorizontalAlignment(HAlign_Fill);
    DimmerLayout->SetVerticalAlignment(VAlign_Fill);
    ModalFrame = WidgetTree->ConstructWidget<UPaxHullPanel>(UPaxHullPanel::StaticClass(), TEXT("ShellConfirmation"));
    FPaxUiTheme::ApplyPanel(ModalFrame, true);
    ModalFrame->SetPadding(FMargin(18));
    ModalHost = WidgetTree->ConstructWidget<UVerticalBox>();
    ModalFrame->SetContent(ModalHost);
    ModalWidth = WidgetTree->ConstructWidget<USizeBox>();
    ModalWidth->SetWidthOverride(440);
    ModalWidth->SetContent(ModalFrame);
    auto* ModalLayout = ModalLayer->AddChildToOverlay(ModalWidth);
    ModalLayout->SetHorizontalAlignment(HAlign_Center);
    ModalLayout->SetVerticalAlignment(VAlign_Center);
    ModalFrame->SetVisibility(ESlateVisibility::Collapsed);
    ModalLayer->SetVisibility(ESlateVisibility::Collapsed);
    BuildCampaignOutcomeOverlay(Overlay);
    StudioFrame=WidgetTree->ConstructWidget<UPaxHullPanel>(UPaxHullPanel::StaticClass(),TEXT("StudioIntro"));
    StudioFrame->SetBrush(FSlateColorBrush(FLinearColor::White));StudioFrame->SetBrushColor(FLinearColor::Black);StudioFrame->SetPadding(FMargin(0));
    StudioFrame->SetHorizontalAlignment(HAlign_Fill);StudioFrame->SetVerticalAlignment(VAlign_Fill);
    auto* Studio=WidgetTree->ConstructWidget<UOverlay>();StudioFrame->SetContent(Studio);
    auto* IntroFit=WidgetTree->ConstructWidget<UScaleBox>(UScaleBox::StaticClass(),TEXT("StudioIntroFit"));
    IntroFit->SetStretch(EStretch::ScaleToFit);IntroFit->SetStretchDirection(EStretchDirection::Both);
    auto* FitLayout=Studio->AddChildToOverlay(IntroFit);FitLayout->SetHorizontalAlignment(HAlign_Fill);FitLayout->SetVerticalAlignment(VAlign_Fill);
    StudioIntroLogo=WidgetTree->ConstructWidget<UImage>(UImage::StaticClass(),TEXT("StudioIntroLogo"));StudioIntroLogo->SetColorAndOpacity(FLinearColor::White);
    auto* LogoLayout=Cast<UScaleBoxSlot>(IntroFit->AddChild(StudioIntroLogo));LogoLayout->SetHorizontalAlignment(HAlign_Center);LogoLayout->SetVerticalAlignment(VAlign_Center);
    const FString LogoPackage=TEXT("/Game/Pax/UserAssets/20261117/UI/T_ChaotiKKK_StudioLogo");
    UTexture2D* LogoTexture=FPackageName::DoesPackageExist(LogoPackage)?LoadObject<UTexture2D>(nullptr,*(LogoPackage+TEXT(".T_ChaotiKKK_StudioLogo"))):nullptr;
    // UImage owns its brush resource; matching the source dimensions also
    // completes this texture's pending editor compilation before its first use.
    StudioIntroLogo->SetBrushFromTexture(LogoTexture,true);
    FSlateBrush LogoBrush=StudioIntroLogo->GetBrush();LogoBrush.TintColor=FLinearColor::White;StudioIntroLogo->SetBrush(LogoBrush);
    StudioIntroLogo->SetVisibility(LogoTexture?ESlateVisibility::HitTestInvisible:ESlateVisibility::Collapsed);
    auto* Fallback=DirectText(WidgetTree,Credit(),24,TEXT("StudioIntroName"));
    auto* FallbackLayout=Studio->AddChildToOverlay(Fallback);FallbackLayout->SetHorizontalAlignment(HAlign_Center);FallbackLayout->SetVerticalAlignment(VAlign_Center);
    Fallback->SetVisibility(LogoTexture?ESlateVisibility::Collapsed:ESlateVisibility::HitTestInvisible);
    auto* IntroLayout=Overlay->AddChildToOverlay(StudioFrame);IntroLayout->SetHorizontalAlignment(HAlign_Fill);IntroLayout->SetVerticalAlignment(VAlign_Fill);
    ScrollFadeOverlay=WidgetTree->ConstructWidget<UPaxScrollFadeOverlay>(UPaxScrollFadeOverlay::StaticClass(),TEXT("PaxScrollFades"));
    ScrollFadeOverlay->SetVisibility(ESlateVisibility::HitTestInvisible);
    auto* ScrollFadeLayout=Overlay->AddChildToOverlay(ScrollFadeOverlay);ScrollFadeLayout->SetHorizontalAlignment(HAlign_Fill);ScrollFadeLayout->SetVerticalAlignment(VAlign_Fill);
    FocusOverlay=WidgetTree->ConstructWidget<UPaxFocusOverlay>(UPaxFocusOverlay::StaticClass(),TEXT("PaxFocusOverlay"));
    FocusOverlay->SetVisibility(ESlateVisibility::HitTestInvisible);
    auto* FocusLayout=Overlay->AddChildToOverlay(FocusOverlay);FocusLayout->SetHorizontalAlignment(HAlign_Fill);FocusLayout->SetVerticalAlignment(VAlign_Fill);
    BuildTitle();BuildNewGame();Pages->SetActiveWidgetIndex(0);RefreshHeader();
}

void UPaxAppShellWidget::BuildTitle()
{
    ResetMenuDensityTracking();
    MenuScrollOwner = nullptr;
    MenuScrollCard = nullptr;
    MenuScrollFade = nullptr;
    MenuScrollMask = nullptr;
    MenuScrollCardCap = -1.f;
    auto* Body=Bodies[EPaxAppScreen::Title].Get();Body->ClearChildren();
    auto* Canvas=WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(),TEXT("TitlePanorama"));Canvas->SetVisibility(ESlateVisibility::SelfHitTestInvisible);Body->AddChildToVerticalBox(Canvas)->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
    auto* Branding=WidgetTree->ConstructWidget<UVerticalBox>();
    auto* Name = DirectText(WidgetTree,TEXT("PAX\nAETERNA"),44,TEXT("TitleName"));
    FSlateFontInfo TitleFont = FPaxUiTheme::Font(44,false,true);
    TitleFont.LetterSpacing = 80;
    Name->SetFont(TitleFont);
    Name->SetShadowOffset(FVector2D(0,2));
    Name->SetShadowColorAndOpacity(FLinearColor(0,0,0,.85f));
    Branding->AddChildToVerticalBox(Name);
    Branding->AddChildToVerticalBox(DirectText(WidgetTree,Credit(),12,TEXT("TitleStudio")))->SetPadding(FMargin(3,12,0,0));
    auto* BrandLayout=Canvas->AddChildToCanvas(Branding);BrandLayout->SetPosition(FVector2D(40,34));BrandLayout->SetAutoSize(true);
    auto* Frame=WidgetTree->ConstructWidget<UPaxHullPanel>(UPaxHullPanel::StaticClass(),TEXT("TitleMenu"));
    FPaxUiTheme::ApplyPanel(Frame);
    Frame->SetBrushColor(FLinearColor(1.f,1.f,1.f,.82f));
    Frame->SetPadding(FMargin(12));
    auto* Menu=WidgetTree->ConstructWidget<UVerticalBox>();Frame->SetContent(Menu);auto* Size=WidgetTree->ConstructWidget<USizeBox>();Size->SetWidthOverride(280);Size->SetContent(Frame);
    auto* MenuLayout=Canvas->AddChildToCanvas(Size);MenuLayout->SetAnchors(FAnchors(0,.53f));MenuLayout->SetAlignment(FVector2D(0,.30));MenuLayout->SetPosition(FVector2D(40,0));MenuLayout->SetAutoSize(true);
    TitleResume=Button(Menu,TEXT("Fortsetzen"),TEXT("Resume"),0,0,TEXT("TitleResume"));
    Button(Menu,TEXT("Neues Spiel"),TEXT("Route"),static_cast<int32>(EPaxAppScreen::NewGame),0,TEXT("TitleNew"));
    Button(Menu,TEXT("Sector Survival"),TEXT("SurvivalMenu"),0,0,TEXT("TitleSurvival"));
    Button(Menu,TEXT("Spiel laden"),TEXT("Route"),static_cast<int32>(EPaxAppScreen::Load),0,TEXT("TitleLoad"));
    TitleSave=Button(Menu,TEXT("Spiel speichern"),TEXT("Route"),static_cast<int32>(EPaxAppScreen::Save),0,TEXT("TitleSave"),false);
    Button(Menu,TEXT("Mehrspieler · LAN"),TEXT("Route"),static_cast<int32>(EPaxAppScreen::Multiplayer));Button(Menu,TEXT("Optionen"),TEXT("Route"),static_cast<int32>(EPaxAppScreen::Options));Button(Menu,TEXT("Beenden"),TEXT("AskQuit"),0,0,TEXT("TitleQuit"));
    for(UWidget* Child:Menu->GetAllChildren())
    {if(auto* SizeBox=Cast<USizeBox>(Child)){if(auto* Action=Cast<UButton>(SizeBox->GetContent())){SizeBox->SetMinDesiredHeight(PLATFORM_ANDROID ? FPaxUiTheme::AndroidTouchTarget : 40.f);StyleTitleAction(Action);}}}
    auto* Release=DirectText(WidgetTree,TEXT("Version ")+Version(),12,TEXT("TitleVersion"));auto* ReleaseLayout=Canvas->AddChildToCanvas(Release);ReleaseLayout->SetAnchors(FAnchors(0,1));ReleaseLayout->SetAlignment(FVector2D(0,1));ReleaseLayout->SetPosition(FVector2D(42,-18));ReleaseLayout->SetAutoSize(true);

    // Update panel: always visible on the title screen so a newer GitHub release is one action away.
    auto* UpdateFrame=WidgetTree->ConstructWidget<UPaxHullPanel>(UPaxHullPanel::StaticClass(),TEXT("TitleUpdatePanel"));
    FPaxUiTheme::ApplyPanel(UpdateFrame);
    UpdateFrame->SetBrushColor(FLinearColor(1.f,1.f,1.f,.86f));
    UpdateFrame->SetPadding(FMargin(12,10));
    auto* UpdateBox=WidgetTree->ConstructWidget<UVerticalBox>();
    UpdateFrame->SetContent(UpdateBox);
    UpdateStatus=DirectText(WidgetTree,TEXT("Nach Updates suchen"),12,TEXT("UpdateStatus"));
    UpdateStatus->SetAutoWrapText(true);
    UpdateBox->AddChildToVerticalBox(UpdateStatus)->SetPadding(FMargin(0,0,0,6));
    // Created only while a download runs so other pages keep their own progress bars unambiguous.
    UpdateProgressHost=WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(),TEXT("UpdateProgressHost"));
    UpdateProgressHost->SetVisibility(ESlateVisibility::Collapsed);
    UpdateBox->AddChildToVerticalBox(UpdateProgressHost);
    UpdateCheckButton=Button(UpdateBox,TEXT("Nach Updates suchen"),TEXT("UpdateCheck"),0,0,TEXT("UpdateCheck"));
    UpdatePrimaryButton=Button(UpdateBox,TEXT("Update herunterladen"),TEXT("UpdatePrimary"),0,0,TEXT("UpdatePrimary"),true);
    StyleTitleAction(UpdateCheckButton);
    StyleTitleAction(UpdatePrimaryButton);
    UpdatePrimaryButton->SetVisibility(ESlateVisibility::Collapsed);
    if(UWidget* PrimaryCell=UpdatePrimaryButton->GetParent()){PrimaryCell->SetVisibility(ESlateVisibility::Collapsed);}
    auto* UpdateSize=WidgetTree->ConstructWidget<USizeBox>();
    UpdateSize->SetWidthOverride(320);
    UpdateSize->SetContent(UpdateFrame);
    auto* UpdateLayout=Canvas->AddChildToCanvas(UpdateSize);
    UpdateLayout->SetAnchors(FAnchors(1,1));
    UpdateLayout->SetAlignment(FVector2D(1,1));
    UpdateLayout->SetPosition(FVector2D(-40,-24));
    UpdateLayout->SetAutoSize(true);
}

void UPaxAppShellWidget::UpdateCompactLayout(const FVector2D& Size)
{
    // Reflow can change which scroll boxes overflow; refresh the observed set too.
    bScrollAreasDirty = true;
    LastLayoutSize=Size;const bool Small=Size.X<1550.;
    if(NavigationSize){NavigationSize->SetWidthOverride(Small?64:88);}if(InspectorSize){InspectorSize->SetWidthOverride(Small?264:300);}
    if (NewGameMenuDeck) { NewGameMenuDeck->SetWrapSize(MenuWrapWidth()); }
    if (OptionsMenuDeck) { OptionsMenuDeck->SetWrapSize(MenuWrapWidth()); }
    for (const auto& Deck : {SaveMenuDeck, LoadMenuDeck, LanMenuDeck})
    { if (auto* Visible = Deck.Get()) { Visible->SetWrapSize(MenuWrapWidth()); } }
    if (ModalWidth) { ModalWidth->SetWidthOverride(FMath::Clamp(static_cast<float>(Size.X) - 40.f, 236.f, 440.f)); }
    if(Small!=bCompactViewport)
    {
        bCompactViewport=Small;
        ApplyCompactMenuDensity();
        if(CurrentScreen==EPaxAppScreen::Research||CurrentScreen==EPaxAppScreen::Shipyard||CurrentScreen==EPaxAppScreen::Planet||CurrentScreen==EPaxAppScreen::Battle){RefreshPage();}
    }
    RefreshFeedbackRail();
}

void UPaxAppShellWidget::BuildGalaxy()
{
    auto* Body = Bodies[EPaxAppScreen::Galaxy].Get();
    const auto* Domain = Campaign ? Campaign->GetCampaign() : nullptr;
    if (!Domain || !Campaign->HasActiveGame()) { return; }
    const auto& State=Domain->GetState();const int32 Player=Campaign->GetPlayerEmpireId();
    const bool bSystemVisible = HoloSystemWidget && HoloSystemWidget->IsActiveSystem();
    const uint64 Generation = Campaign->GetPresentationGeneration();
    if (!GalaxyView || GalaxyViewGeneration != Generation)
    {
        GalaxyViewGeneration = Generation;
        GalaxyInspectorKey.Reset();
        Body->ClearChildren();
        GalaxyView = WidgetTree->ConstructWidget<UOverlay>();
        GalaxyView->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
        Body->AddChildToVerticalBox(GalaxyView)->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
        if (HoloSystemWidget)
        {
            HoloSystemWidget->RemoveFromParent();
            auto* Layout = GalaxyView->AddChildToOverlay(HoloSystemWidget);
            Layout->SetHorizontalAlignment(HAlign_Fill);
            Layout->SetVerticalAlignment(VAlign_Fill);
        }
        BuildSalvage(GalaxyView);
        InspectorFrame=WidgetTree->ConstructWidget<UPaxHullPanel>(UPaxHullPanel::StaticClass(),TEXT("CampaignInspector"));FPaxUiTheme::ApplyPanel(InspectorFrame);InspectorFrame->SetPadding(FMargin(8));
        auto* Scroll=WidgetTree->ConstructWidget<UScrollBox>();Scroll->SetConsumeMouseWheel(EConsumeMouseWheel::WhenScrollingPossible);
        Scrolls.Add(EPaxAppScreen::Galaxy, Scroll);
        GalaxyStandardContent=WidgetTree->ConstructWidget<UVerticalBox>();Scroll->AddChild(GalaxyStandardContent);InspectorFrame->SetContent(Scroll);
        InspectorSize=WidgetTree->ConstructWidget<USizeBox>();InspectorSize->SetWidthOverride(bCompactViewport?264:300);InspectorSize->SetContent(InspectorFrame);
        auto* InspectorLayout=GalaxyView->AddChildToOverlay(InspectorSize);InspectorLayout->SetHorizontalAlignment(HAlign_Right);InspectorLayout->SetVerticalAlignment(VAlign_Fill);
        OpeningGoalsFrame = nullptr;
        OpeningGoalsToggle = nullptr;
        OpeningGoalsDetails = nullptr;
        OpeningGoalButtons.Reset();
        OpeningGoalStatus.Reset();
    }
    if (!bSystemVisible) { BuildOpeningGoals(GalaxyView); }
    const bool bHasShipContext = bShipInspector && (!HoloSystemWidget || !HoloSystemWidget->IsStarSelected());
    const auto InspectorVisibility = bInspectorExpanded && (!bSystemVisible || bHasShipContext)
        ? ESlateVisibility::Visible : ESlateVisibility::Collapsed;
    if (InspectorFrame->GetVisibility() != InspectorVisibility) { InspectorFrame->SetVisibility(InspectorVisibility); }
    if (InspectorVisibility == ESlateVisibility::Collapsed) { return; }

    const auto* Ship = Domain->FindShip(SelectedShipId);
    const bool bShowShip = bHasShipContext && Ship && Ship->OwnerEmpireId == Player && Ship->Hull > 0;
    TArray<int32> Key{Player, SelectedSystemId, bShowShip ? SelectedShipId : 0, bShowShip ? SelectedFleetNumber : 0};
    if (bShowShip) { Key.Append({Ship->DesignId, Ship->DesignRevision}); }
    for (const auto& Planet : State.Planets)
    {
        const bool bOwn = Planet.OwnerEmpireId == Player;
        if (Planet.bDestroyed || (!bOwn && (bShowShip || Planet.SystemId != SelectedSystemId))) { continue; }
        Key.Add(Planet.Id);
        Key.Add(bOwn ? 1 : 0);
    }
    if (GalaxyInspectorKey == Key) { RefreshGalaxyOrderActions(); return; }
    GalaxyInspectorKey = MoveTemp(Key);
    GalaxyStandardContent->ClearChildren();
    GalaxyDefenseButtons.Reset();
    GalaxyFleetTacticButtons.Reset();
    ShipInspectorTitle = nullptr;
    ShipInspectorStatus = nullptr;
    ShipInspectorOrderText = nullptr;
    RouteStatusText = nullptr;
    RouteWaypointList = nullptr;
    RoutePlanButton = nullptr;
    RouteStartButton = nullptr;
    RouteDiscardButton = nullptr;
    RouteResumeButton = nullptr;
    RouteCancelButton = nullptr;
    RoutePanelSignature = 0;
    auto* Content=GalaxyStandardContent.Get();Heading(Content,TEXT("Auswahl"),TEXT(""));
    if (bShowShip)
    {
        const auto* Design=Domain->FindDesign(Ship->DesignId,Ship->DesignRevision);ShipInspectorTitle=Text(Content,Design?UTF8_TO_TCHAR(Design->Name.c_str()):TEXT("Schiff"),20);
        ShipInspectorStatus=Text(Content,FString::Printf(TEXT("Hülle %d/%d · Schirm %d/%d"),Ship->Hull,Ship->MaxHull,Ship->Shield,Ship->MaxShield),13);
        ShipInspectorOrderText=Text(Content,DescribeShipOrder(*Ship)+TEXT("\n")+DescribeTactic(Ship->Tactic),13,true);
        Button(Content,TEXT("Flotteninspektor öffnen"),TEXT("Route"),static_cast<int32>(EPaxAppScreen::Fleet));
        if (SelectedFleetNumber > 0)
        {
            const TCHAR* Tactics[] = {TEXT("Halten"), TEXT("Durchbruch"), TEXT("Schirm")};
            for (int32 Index = 0; Index < UE_ARRAY_COUNT(Tactics); ++Index)
            { GalaxyFleetTacticButtons.Add(Index, Button(Content, Tactics[Index], TEXT("FleetTactic"), Index)); }
        }
        for (const auto& Planet : State.Planets)
        {
            if (Planet.OwnerEmpireId != Player || Planet.bDestroyed) { continue; }
            GalaxyDefenseButtons.Add(Planet.Id, Button(Content, FString::Printf(TEXT("Orbit %d verteidigen"), Planet.OrbitIndex + 1),
                TEXT("DefendOrbit"), Planet.Id));
        }
        if (SelectedFleetNumber > 0) { BuildRoutePanel(Content); }
        RefreshGalaxyOrderActions();
        return;
    }
    FString SystemName;
    for(const auto& System:State.Systems){if(System.Id==SelectedSystemId){SystemName=UTF8_TO_TCHAR(System.Name.c_str());break;}}
    if(!SystemName.IsEmpty())
    {Text(Content,SystemName,20);for(const auto& Planet:State.Planets){if(Planet.SystemId==SelectedSystemId&&!Planet.bDestroyed){Button(Content,FString::Printf(TEXT("%s %d"),*SystemName,Planet.OrbitIndex+1),TEXT("Planet"),Planet.Id);}}}
    Text(Content,TEXT("Kolonien"),20);
    for(const auto& Planet:State.Planets)
    {if(Planet.OwnerEmpireId!=Player||Planet.bDestroyed){continue;}FString Name;for(const auto& System:State.Systems){if(System.Id==Planet.SystemId){Name=UTF8_TO_TCHAR(System.Name.c_str());break;}}Button(Content,FString::Printf(TEXT("%s %d"),*Name,Planet.OrbitIndex+1),TEXT("Planet"),Planet.Id);}
    Text(Content,TEXT("Systeme"),20);for(const auto& System:State.Systems){Button(Content,UTF8_TO_TCHAR(System.Name.c_str()),TEXT("System"),System.Id);}
}

void UPaxAppShellWidget::RefreshGalaxyOrderActions()
{
    const auto* Domain = Campaign ? Campaign->GetCampaign() : nullptr;
    if (!Domain || !bShipInspector || !InspectorFrame || !InspectorFrame->IsVisible()) { return; }
    const auto Update = [](UPaxShellActionButton* Control, bool bEnabled, const FString& Hint)
    {
        if (Control->GetIsEnabled() != bEnabled) { Control->SetIsEnabled(bEnabled); }
        if (Control->GetToolTipText().ToString() != Hint) { FPaxUiTheme::SetToolTipText(Control, FText::FromString(Hint)); }
    };
    for (const auto& Pair : GalaxyDefenseButtons)
    {
        if (auto* Control = Pair.Value.Get())
        {
            const auto Gate = Domain->CanCommand(MakeOrbitDefenseCommand(Pair.Key));
            const auto* Label = Cast<UTextBlock>(Control->GetContent());
            Update(Control, Gate.Ok(), (Label ? Label->GetText().ToString() + TEXT("\n") : FString()) + Availability(Gate));
        }
    }
    const auto* Group = SelectedFleetNumber > 0 ? Domain->GetFleet(Campaign->GetPlayerEmpireId(), SelectedFleetNumber) : nullptr;
    for (const auto& Pair : GalaxyFleetTacticButtons)
    {
        if (auto* Control = Pair.Value.Get())
        {
            auto Order = Command(EPaxCampaignCommandKind::FleetTactic);
            Order.DefinitionId = SelectedFleetNumber;
            Order.Tactic = static_cast<EPaxCampaignTactic>(Pair.Key);
            const auto Gate = Domain->CanCommand(Order);
            Update(Control, Gate.Ok(), Gate.Ok() ? DescribeTactic(Order.Tactic) : Availability(Gate));
            const bool bSelected = Group && Group->Tactic == Order.Tactic;
            if (bSelected != Control->IsSelectionMarked())
            { FPaxUiTheme::ApplyButton(Control, EPaxUiTone::Navigation, bSelected); }
        }
    }
}

void UPaxAppShellWidget::ApplyInterfaceTheme(const FLinearColor& PreviousIvory, const FLinearColor& PreviousSecondary)
{
    if(!WidgetTree){return;}TArray<UWidget*> Widgets;WidgetTree->GetAllWidgets(Widgets);
    // Nested user widgets own separate trees. Restyle retained tactical controls
    // and open mode menus too, rather than requiring their reconstruction.
    TSet<UWidget*> Seen;for(auto* Widget:Widgets)Seen.Add(Widget);
    for(int32 Index=0;Index<Widgets.Num();++Index)
        if(auto* User=Cast<UUserWidget>(Widgets[Index]);User&&User!=this&&User->WidgetTree)
        {
            TArray<UWidget*> Nested;User->WidgetTree->GetAllWidgets(Nested);
            for(auto* Widget:Nested)if(!Seen.Contains(Widget)){Seen.Add(Widget);Widgets.Add(Widget);}
        }
    for(auto* Widget:Widgets)
    {
        if(auto* Label=Cast<UTextBlock>(Widget))
        {
            const FSlateColor Color = Label->GetColorAndOpacity();
            if (Color.IsColorSpecified() && !FPaxUiTheme::IsMetricColor(Color.GetSpecifiedColor()))
            {
                const auto& Old = Color.GetSpecifiedColor();
                if (Old.Equals(PreviousSecondary, .002f)) { Label->SetColorAndOpacity(FSlateColor(FPaxUiTheme::Secondary())); }
                else if (Old.Equals(PreviousIvory, .002f)) { Label->SetColorAndOpacity(FSlateColor(FPaxUiTheme::Ivory())); }
            }
        }
        if(auto* Frame=Cast<UBorder>(Widget);Frame&&Frame!=StudioFrame.Get()&&Frame!=OutcomeBackdrop.Get()&&Frame->GetBrushColor().A>.01f)
        {
            // UE 5.8 exposes no read accessor for the UBorder background brush.
            PRAGMA_DISABLE_DEPRECATION_WARNINGS
            const bool Solid=Frame->Background.TintColor.GetSpecifiedColor().A>.999f;
            PRAGMA_ENABLE_DEPRECATION_WARNINGS
            Frame->SetBrush(Solid?FPaxUiTheme::SolidBrush():FPaxUiTheme::PanelBrush());
        }
        if(auto* Control=Cast<UPaxShellActionButton>(Widget))
        {const FName A=Control->Action;
            if(A==TEXT("RadarSystem")||A==TEXT("RadarShip"))
            {
                auto Style=FPaxUiTheme::ButtonStyle(EPaxUiTone::Quiet);
                Style.Normal.DrawAs=Style.Pressed.DrawAs=Style.Disabled.DrawAs=ESlateBrushDrawType::NoDrawType;
                Style.NormalPadding=Style.PressedPadding=FMargin(0);Control->SetStyle(Style);continue;
            }
            FPaxUiTheme::ApplyButton(Control, FPaxUiTheme::ToneForAction(A), Control->IsSelectionMarked());
            for(UWidget* Parent=Control->GetParent();Parent;Parent=Parent->GetParent()){if(Parent->GetFName()==TEXT("TitleMenu")){StyleTitleAction(Control);break;}}}
        if (auto* Glyph = Cast<UPaxUiGlyph>(Widget))
        {
            for (UWidget* Parent = Glyph->GetParent(); Parent; Parent = Parent->GetParent())
            {
                if (auto* Action = Cast<UPaxShellActionButton>(Parent))
                { Glyph->SetTint(FPaxUiTheme::ActionColor(GlyphColorRole(Action->Action, Action->Id))); break; }
            }
        }
        if(auto* Edit=Cast<UEditableTextBox>(Widget)){FPaxUiTheme::ApplyInput(Edit);}
        if(auto* Choice=Cast<UComboBoxString>(Widget)){FPaxUiTheme::ApplyChoice(Choice);}
    }
    if(auto* Title=Cast<UTextBlock>(WidgetTree->FindWidget(TEXT("TitleName"))))
    {
        FSlateFontInfo Font = FPaxUiTheme::Font(44,false,true);
        Font.LetterSpacing = 80;
        Title->SetFont(Font);
    }
    // The generic border pass above treats the row-stop as a card. Give it back
    // its theme-matched mask brush after that pass, so a live theme switch never
    // leaves a black strip on the warmer palette.
    if (MenuScrollMask)
    {
        if (auto* MaskBorder = Cast<UBorder>(MenuScrollMask->GetContent()))
        {
            MaskBorder->SetBrush(FSlateColorBrush(FPaxUiTheme::MenuRowMaskColor()));
            MaskBorder->SetBrushColor(FLinearColor::White);
        }
    }
    if (PlanetDirectoryFrame) { FPaxUiTheme::ApplyPanel(PlanetDirectoryFrame, true); }
    if(HoloSystemWidget){HoloSystemWidget->ApplyTheme();}
    if (ResearchProgressBar) { FPaxUiTheme::ApplyProgress(ResearchProgressBar, EPaxUiMetric::Research); }
    for (const auto& Job : PlanetJobReadouts)
    { if (auto* Progress = Job.Progress.Get()) { FPaxUiTheme::ApplyProgress(Progress, EPaxUiMetric::Work); } }
    RefreshHeader();
}

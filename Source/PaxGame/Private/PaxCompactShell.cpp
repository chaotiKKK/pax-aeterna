#include "PaxHullPanel.h"
#include "PaxTacticalHud.h"
#include "PaxTacticalHudWidget.h"
#include "PaxAppShellWidget.h"
#include "PaxScrollFadeOverlay.h"
#include "PaxCampaignSubsystem.h"
#include "PaxShellActionButton.h"
#include "PaxHoloSystemWidget.h"
#include "PaxUiTheme.h"
#include "PaxShipIdentity.h"
#include "PaxUiGlyph.h"
#include "PaxTextBlock.h"
#include "PaxGameUserSettings.h"
#include "PaxStartupGuard.h"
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
#include "Components/Spacer.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Components/WidgetSwitcher.h"
#include "Components/WrapBox.h"
#include "Components/WrapBoxSlot.h"
#include "GeneralProjectSettings.h"
#include "Engine/Texture2D.h"
#include "Misc/PackageName.h"
#include "Brushes/SlateColorBrush.h"
#include "Brushes/SlateRoundedBoxBrush.h"

namespace
{
    FString Credit() {return GetDefault<UGeneralProjectSettings>()->CompanyName;}
    FString Version() {return GetDefault<UGeneralProjectSettings>()->ProjectVersion;}
    UTextBlock* DirectText(UWidgetTree* Tree,const FString& RawValue,int32 Size,FName Name=NAME_None)
    {auto* Text=Tree->ConstructWidget<UPaxTextBlock>(UPaxTextBlock::StaticClass(),Name);FPaxUiTheme::ApplyText(Text,Size);Text->SetText(FText::FromString(FPaxLocalization::Translate(RawValue)));return Text;}
    FSlateFontInfo TitleWordmarkFont()
    {
        auto Font=FPaxUiTheme::Font(48,true,true);
        Font.Size=48.f;
        Font.LetterSpacing=96;
        return Font;
    }

    void StyleTitlePanel(UBorder& Panel)
    {
        Panel.SetBrush(FSlateRoundedBoxBrush(FLinearColor(.009f,.018f,.033f,.94f),
            6.f,FLinearColor(.16f,.29f,.42f,.78f),1.f));
        Panel.SetBrushColor(FLinearColor::White);
    }

    void StyleTitleAction(UPaxShellActionButton* Button)
    {
        const FName Name=Button->GetFName();
        const bool bPrimary=Name==TEXT("TitleNew") || Name==TEXT("TitleResume") || Name==TEXT("UpdatePrimary");
        const bool bUpdate=Name==TEXT("UpdatePrimary") || Name==TEXT("UpdateCheck");
        const EPaxUiTone Tone=bPrimary?EPaxUiTone::Action:
            Name==TEXT("TitleQuit")?EPaxUiTone::Danger:EPaxUiTone::Navigation;
        Button->UseMeshyFace(false);
        FPaxUiTheme::ApplyButton(Button,Tone);
        auto StyleLabel=[bPrimary,bUpdate](UWidget* Widget)
        {
            if (auto* Text=Cast<UTextBlock>(Widget))
            {
                auto Font=FPaxUiTheme::Font(bUpdate?13:16,bPrimary);
                Font.LetterSpacing=25;
                Text->SetFont(Font);
            }
        };
        if (auto* Row=Cast<UPanelWidget>(Button->GetContent()))
        {
            for (auto* Child:Row->GetAllChildren()) {StyleLabel(Child);}
        }
        else {StyleLabel(Button->GetContent());}
        if (auto* Slot=Cast<UButtonSlot>(Button->GetContent()->Slot))
        {
            Slot->SetPadding(FMargin(bUpdate?10.f:13.f,4.f));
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
    Setup.DecisionEventsVersion = 1;
    Setup.ColonyManagementVersion = 1;
    Setup.DiscoveryVersion = 1;
    Setup.StandingOrdersVersion = 1;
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
    // The header flows on two lines when text is large or the viewport is narrow.
    auto* HeaderFlow=WidgetTree->ConstructWidget<UWrapBox>(UWrapBox::StaticClass(),TEXT("ShellHeaderFlow"));
    HeaderFlow->SetExplicitWrapSize(true);
    HeaderFlow->SetWrapSize(1800.f);
    HeaderFlow->SetHorizontalAlignment(HAlign_Left);
    HeaderFlow->SetInnerSlotPadding(FVector2D(6,2));
    Header->AddChildToVerticalBox(HeaderFlow);
    ResourceBand = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(), TEXT("CampaignResources"));
    ResourceBand->SetClipping(EWidgetClipping::ClipToBounds);
    if (auto* ResourceLayout = HeaderFlow->AddChildToWrapBox(ResourceBand)) { ResourceLayout->SetVerticalAlignment(VAlign_Center); }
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
    ClockText=DirectText(WidgetTree,TEXT(""),12);ClockText->SetFont(FPaxUiTheme::NumberFont(12));ClockText->SetAutoWrapText(false);ClockText->SetTextOverflowPolicy(ETextOverflowPolicy::Clip);
    if (auto* ClockLayout=HeaderFlow->AddChildToWrapBox(ClockText)) { ClockLayout->SetVerticalAlignment(VAlign_Center); ClockLayout->SetPadding(FMargin(4,0)); }
    auto* HeaderActions=WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(),TEXT("ShellHeaderActions"));
    if (auto* ActionsLayout=HeaderFlow->AddChildToWrapBox(HeaderActions)) { ActionsLayout->SetVerticalAlignment(VAlign_Center); }
    const float HeaderScale = GEngine && UPaxGameUserSettings::GetPaxSettings() ? UPaxGameUserSettings::GetPaxSettings()->GetTextScale() : 1.f;
    auto TopAction=[this,HeaderActions,HeaderScale](const FString& Label,FName Action,float Width)
    {
        auto* Cell=WidgetTree->ConstructWidget<UVerticalBox>();
        auto* Size=WidgetTree->ConstructWidget<USizeBox>();Size->SetMinDesiredWidth(FMath::RoundToFloat(Width*FMath::Max(1.f,HeaderScale)));Size->SetContent(Cell);
        HeaderActions->AddChildToHorizontalBox(Size)->SetPadding(FMargin(2,0));
        auto* Control = Button(Cell,Label,Action);
        if (auto* Caption = Cast<UTextBlock>(Control->GetContent())) { Caption->SetJustification(ETextJustify::Center); }
        return Control;
    };
    PauseButton=TopAction(TEXT("Pause"),TEXT("Pause"),94);TempoButton=TopAction(TEXT("1×"),TEXT("Speed"),40);FPaxUiTheme::SetToolTipText(TempoButton, FText::FromString(TEXT("Simulationstempo 0,5× / 1× / 2× / 4×")));
    OrbitButton=TopAction(TEXT("Bahn 30×"),TEXT("OrbitScale"),76);FPaxUiTheme::SetToolTipText(OrbitButton, FText::FromString(TEXT("Orbitaler Zeitraffer 1× / 30× / 120×. Nur Darstellung – Simulation, Spielstand und Balance bleiben unverändert.")));
    FPaxUiTheme::SetToolTipText(TopAction(TEXT("Auswahl"),TEXT("Inspector"),72), FText::FromString(TEXT("Inspektor für die Kartenauswahl öffnen oder schließen")));
    // The banner remains a real research shortcut. A dark backing keeps its
    // text readable even when a bright star passes behind it.
    auto* ResearchBanner=WidgetTree->ConstructWidget<UPaxShellActionButton>(UPaxShellActionButton::StaticClass(),TEXT("CurrentResearchBanner"));
    ResearchBanner->InitializeAction(TEXT("Route"),static_cast<int32>(EPaxAppScreen::Research),0);
    ResearchBanner->Activated.BindUObject(this,&UPaxAppShellWidget::HandleAction);
    ResearchBanner->SetStyle(FPaxUiTheme::TransparentButtonStyle());
    FPaxUiTheme::SetToolTipText(ResearchBanner,FText::FromString(FPaxLocalization::Translate(TEXT("Zur Forschung wechseln"))));
    CurrentResearchBanner=ResearchBanner;
    auto* ResearchBannerSlot=Main->AddChildToVerticalBox(ResearchBanner);
    ResearchBannerSlot->SetHorizontalAlignment(HAlign_Center);
    ResearchBannerSlot->SetPadding(FMargin(0,2,0,2));
    auto* ResearchBannerContent=WidgetTree->ConstructWidget<UVerticalBox>();
    ResearchBannerContent->SetVisibility(ESlateVisibility::HitTestInvisible);
    auto* ResearchBackdrop=WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(),TEXT("CurrentResearchBackdrop"));
    ResearchBackdrop->SetBrush(FSlateRoundedBoxBrush(FLinearColor(.006f,.012f,.024f,1.f),4.f));
    ResearchBackdrop->SetBrushColor(FLinearColor(1.f,1.f,1.f,.86f));
    ResearchBackdrop->SetPadding(FMargin(10,2));
    ResearchBackdrop->SetVisibility(ESlateVisibility::HitTestInvisible);
    ResearchBackdrop->SetContent(ResearchBannerContent);
    ResearchBanner->SetContent(ResearchBackdrop);
    CurrentResearchTitle=DirectText(WidgetTree,TEXT("Keine Forschung aktiv"),24,TEXT("CurrentResearchTitle"));
    CurrentResearchTitle->SetVisibility(ESlateVisibility::HitTestInvisible);
    CurrentResearchTitle->SetFont(FPaxUiTheme::Font(24,true,true));
    CurrentResearchTitle->SetJustification(ETextJustify::Center);
    CurrentResearchTitle->SetColorAndOpacity(FSlateColor(FPaxUiTheme::MetricColor(EPaxUiMetric::Research)));
    // Use the explicit viewport wrap width below. Auto-wrap can feed the
    // previous narrow allocation back into the desired size on every tick.
    CurrentResearchTitle->SetAutoWrapText(false);
    CurrentResearchTitle->SetWrapTextAt(900.f);
    CurrentResearchTitle->SetTextOverflowPolicy(ETextOverflowPolicy::Clip);
    ResearchBannerContent->AddChildToVerticalBox(CurrentResearchTitle)->SetHorizontalAlignment(HAlign_Center);
    CurrentResearchMeta=DirectText(WidgetTree,TEXT(""),12,TEXT("CurrentResearchMeta"));
    CurrentResearchMeta->SetVisibility(ESlateVisibility::HitTestInvisible);
    CurrentResearchMeta->SetJustification(ETextJustify::Center);
    CurrentResearchMeta->SetAutoWrapText(false);
    CurrentResearchMeta->SetWrapTextAt(900.f);
    CurrentResearchMeta->SetTextOverflowPolicy(ETextOverflowPolicy::Clip);
    ResearchBannerContent->AddChildToVerticalBox(CurrentResearchMeta)->SetHorizontalAlignment(HAlign_Center);
    auto* ResearchProgressSize=WidgetTree->ConstructWidget<USizeBox>();
    ResearchProgressSize->SetWidthOverride(320.f);
    ResearchProgressSize->SetHeightOverride(7.f);
    ResearchProgressSize->SetVisibility(ESlateVisibility::HitTestInvisible);
    CurrentResearchProgress=WidgetTree->ConstructWidget<UProgressBar>(UProgressBar::StaticClass(),TEXT("CurrentResearchProgress"));
    CurrentResearchProgress->SetVisibility(ESlateVisibility::HitTestInvisible);
    CurrentResearchProgress->SetPercent(0.f);
    CurrentResearchProgress->SetToolTip(nullptr);
    FPaxUiTheme::ApplyProgress(CurrentResearchProgress,EPaxUiMetric::Research);
    ResearchProgressSize->SetContent(CurrentResearchProgress);
    if (auto* ProgressSlot=ResearchBannerContent->AddChildToVerticalBox(ResearchProgressSize))
    {
        ProgressSlot->SetHorizontalAlignment(HAlign_Center);
        ProgressSlot->SetPadding(FMargin(0,3,0,0));
    }
    // Slim campaign-goal strip under the research banner. It is built once and
    // filled by RefreshCampaignGoalStrip; the simulation owns the goal rule.
    CampaignGoalStrip=WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass(),TEXT("CampaignGoalStrip"));
    CampaignGoalStrip->SetWidthOverride(660.f);
    CampaignGoalStrip->SetVisibility(ESlateVisibility::Collapsed);
    if (auto* GoalStripSlot=Main->AddChildToVerticalBox(CampaignGoalStrip))
    {
        GoalStripSlot->SetHorizontalAlignment(HAlign_Center);
        GoalStripSlot->SetPadding(FMargin(0,0,0,3));
    }
    auto* GoalStripPanel=WidgetTree->ConstructWidget<UPaxHullPanel>(UPaxHullPanel::StaticClass(),TEXT("CampaignGoalStripPanel"));
    FPaxUiTheme::ApplyPanel(GoalStripPanel,true);
    GoalStripPanel->SetPadding(FMargin(12,4));
    CampaignGoalStrip->SetContent(GoalStripPanel);
    auto* GoalStripLayout=WidgetTree->ConstructWidget<UVerticalBox>();
    GoalStripLayout->SetVisibility(ESlateVisibility::HitTestInvisible);
    GoalStripPanel->SetContent(GoalStripLayout);
    auto* GoalStripRow=WidgetTree->ConstructWidget<UHorizontalBox>();
    GoalStripRow->SetVisibility(ESlateVisibility::HitTestInvisible);
    GoalStripLayout->AddChildToVerticalBox(GoalStripRow);
    CampaignGoalTitle=DirectText(WidgetTree,TEXT(""),12,TEXT("CampaignGoalStripTitle"));
    CampaignGoalTitle->SetVisibility(ESlateVisibility::HitTestInvisible);
    CampaignGoalTitle->SetFont(FPaxUiTheme::Font(12,true,true));
    CampaignGoalTitle->SetAutoWrapText(false);
    CampaignGoalTitle->SetTextOverflowPolicy(ETextOverflowPolicy::Clip);
    GoalStripRow->AddChildToHorizontalBox(CampaignGoalTitle);
    auto* GoalStripSpacer=WidgetTree->ConstructWidget<USpacer>();
    GoalStripSpacer->SetVisibility(ESlateVisibility::HitTestInvisible);
    if (auto* SpacerSlot=GoalStripRow->AddChildToHorizontalBox(GoalStripSpacer)) { SpacerSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill)); }
    CampaignGoalStatus=DirectText(WidgetTree,TEXT(""),12,TEXT("CampaignGoalStripProgress"));
    CampaignGoalStatus->SetVisibility(ESlateVisibility::HitTestInvisible);
    CampaignGoalStatus->SetFont(FPaxUiTheme::Font(12,true,false));
    CampaignGoalStatus->SetAutoWrapText(false);
    CampaignGoalStatus->SetTextOverflowPolicy(ETextOverflowPolicy::Clip);
    CampaignGoalStatus->SetJustification(ETextJustify::Right);
    GoalStripRow->AddChildToHorizontalBox(CampaignGoalStatus);
    CampaignGoalRivalStatus=DirectText(WidgetTree,TEXT(""),12,TEXT("CampaignGoalStripRival"));
    CampaignGoalRivalStatus->SetVisibility(ESlateVisibility::HitTestInvisible);
    CampaignGoalRivalStatus->SetFont(FPaxUiTheme::Font(12,false,false));
    CampaignGoalRivalStatus->SetAutoWrapText(false);
    CampaignGoalRivalStatus->SetTextOverflowPolicy(ETextOverflowPolicy::Clip);
    CampaignGoalRivalStatus->SetJustification(ETextJustify::Left);
    if (auto* GoalRivalSlot=GoalStripLayout->AddChildToVerticalBox(CampaignGoalRivalStatus)) { GoalRivalSlot->SetPadding(FMargin(0,2,0,0)); }
    CampaignGoalProgress=WidgetTree->ConstructWidget<UProgressBar>(UProgressBar::StaticClass(),TEXT("CampaignGoalBar"));
    CampaignGoalProgress->SetVisibility(ESlateVisibility::HitTestInvisible);
    CampaignGoalProgress->SetPercent(0.f);
    CampaignGoalProgress->SetToolTip(nullptr);
    FPaxUiTheme::ApplyProgress(CampaignGoalProgress,EPaxUiMetric::Research);
    auto* GoalBarSize=WidgetTree->ConstructWidget<USizeBox>();
    GoalBarSize->SetHeightOverride(4.f);
    GoalBarSize->SetVisibility(ESlateVisibility::HitTestInvisible);
    GoalBarSize->SetContent(CampaignGoalProgress);
    if (auto* GoalBarSlot=GoalStripLayout->AddChildToVerticalBox(GoalBarSize)) { GoalBarSlot->SetPadding(FMargin(0,3,0,0)); }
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
        auto* CaptionBox = WidgetTree->ConstructWidget<USizeBox>();
        CaptionBox->SetHeightOverride(15.f);
        CaptionBox->SetContent(CaptionFit);
        if (auto* CaptionLayout=Contents->AddChildToVerticalBox(CaptionBox)) { CaptionLayout->SetPadding(FMargin(0,1,0,0)); }
        Control->SetContent(Contents);
        if (auto* ContentLayout=Cast<UButtonSlot>(Contents->Slot))
        {
            ContentLayout->SetPadding(FMargin(3,1));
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
    Pages->SetClipping(EWidgetClipping::ClipToBounds);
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
        FPaxUiTheme::SetToolTipText(Group, FText::FromString(FPaxLocalization::Format(TEXT("Flotte %d · %d abrufen · Strg+%d zuweisen · Umschalt+Klick zuweisen"),Number,Number,Number)));FleetGroupButtons.Add(Number,Group);
    }
    auto* FooterBalance=WidgetTree->ConstructWidget<USizeBox>();
    FooterBalance->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
    FooterRow->AddChildToHorizontalBox(FooterBalance)->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
    auto* FooterRight=WidgetTree->ConstructWidget<UHorizontalBox>();
    FooterRight->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
    auto* FooterSpacer=WidgetTree->ConstructWidget<USpacer>();
    FooterRight->AddChildToHorizontalBox(FooterSpacer)->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
    auto* QuickJumpCell=WidgetTree->ConstructWidget<UVerticalBox>();
    QuickJumpCell->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
    auto* QuickJumpSize=WidgetTree->ConstructWidget<USizeBox>();
    QuickJumpSize->SetWidthOverride(92.f);
    QuickJumpSize->SetContent(QuickJumpCell);
    QuickJumpFooterHost=QuickJumpSize;
    FooterRight->AddChildToHorizontalBox(QuickJumpSize)->SetVerticalAlignment(VAlign_Center);
    auto* QuickJumpButton=Button(QuickJumpCell,TEXT("Suchen"),TEXT("QuickJump"),0,0,TEXT("QuickJumpOpen"));
    if (auto* Caption=Cast<UTextBlock>(QuickJumpButton->GetContent())) { Caption->SetJustification(ETextJustify::Center); }
    FPaxUiTheme::SetToolTipText(QuickJumpButton,FText::FromString(FPaxLocalization::Translate(TEXT("Schnellzugriff öffnen · Strg+K"))));
    auto* HelpCell=WidgetTree->ConstructWidget<UVerticalBox>();
    HelpCell->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
    auto* HelpSize=WidgetTree->ConstructWidget<USizeBox>();
    HelpSize->SetWidthOverride(36.f);
    HelpSize->SetContent(HelpCell);
    HelpFooterHost=HelpSize;
    FooterRight->AddChildToHorizontalBox(HelpSize)->SetVerticalAlignment(VAlign_Center);
    auto* HelpButton=Button(HelpCell,TEXT("?"),TEXT("Help"),0,0,TEXT("HelpOpen"));
    if (auto* Caption=Cast<UTextBlock>(HelpButton->GetContent())) { Caption->SetJustification(ETextJustify::Center); }
    FPaxUiTheme::SetToolTipText(HelpButton,FText::FromString(FPaxLocalization::Translate(TEXT("Hilfe und Steuerung öffnen · F1"))));
    FooterBalance->SetContent(FooterRight);
    BuildPaxTacticalHud(this,Overlay,Campaign);
    BuildPlanningPause(Overlay);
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

static FString StartupGuardDiagnosisText(const FPaxStartupDiagnosis& Diagnosis)
{
        FString Text;
        if (Diagnosis.bIncomplete)
        {
            Text = FPaxLocalization::Translate(TEXT("Der letzte Start wurde nicht ordnungsgemäß beendet. Die Startdiagnose ist unvollständig."));
        }
        else if (Diagnosis.bAbortedDuringStartup)
        {
            Text = FPaxLocalization::Translate(TEXT("Der letzte Start wurde während der Initialisierung abgebrochen."));
        }
        else
        {
            Text = FPaxLocalization::Translate(TEXT("Die letzte Sitzung wurde unerwartet beendet."));
        }
        FString Phase = FPaxLocalization::Translate(TEXT("Unbekannt"));
        if (Diagnosis.Previous.Phase == TEXT("Starting")) { Phase = FPaxLocalization::Translate(TEXT("Initialisierung")); }
        else if (Diagnosis.Previous.Phase == TEXT("Ready")) { Phase = FPaxLocalization::Translate(TEXT("Titel erreicht")); }
        Text += TEXT("\n") + FPaxLocalization::Format(TEXT("Phase: %s · Abgebrochene Starts in Folge: %d"), *Phase, Diagnosis.ConsecutiveAborts);
        if (!Diagnosis.bIncomplete)
        {
            TArray<FString> GraphicsParts;
            const bool bHasResolution = !Diagnosis.Previous.Resolution.IsEmpty();
            const bool bHasMode = !Diagnosis.Previous.WindowMode.IsEmpty();
            const bool bHasQuality = Diagnosis.Previous.Quality >= 0;
            const bool bHasFrameRate = Diagnosis.Previous.FrameRate > 0.f;
            if (bHasResolution || bHasMode || bHasQuality || bHasFrameRate)
            {
                GraphicsParts.Add(bHasResolution ? Diagnosis.Previous.Resolution : FPaxLocalization::Translate(TEXT("Unbekannt")));
                if (bHasMode)
                {
                    FString Mode = FPaxLocalization::Translate(TEXT("Unbekannt"));
                    if (Diagnosis.Previous.WindowMode == TEXT("Fullscreen")) { Mode = FPaxLocalization::Translate(TEXT("Vollbild")); }
                    else if (Diagnosis.Previous.WindowMode == TEXT("WindowedFullscreen")) { Mode = FPaxLocalization::Translate(TEXT("Randlos")); }
                    else if (Diagnosis.Previous.WindowMode == TEXT("Windowed")) { Mode = FPaxLocalization::Translate(TEXT("Fenster")); }
                    GraphicsParts.Add(Mode);
                }
                if (bHasQuality) { GraphicsParts.Add(FPaxLocalization::Format(TEXT("Qualitätsstufe %d"), Diagnosis.Previous.Quality)); }
                if (bHasFrameRate)
                {
                    const FString Fps = FString::Printf(TEXT("%.0f"), Diagnosis.Previous.FrameRate);
                    GraphicsParts.Add(FString::Printf(TEXT("%s FPS"), *Fps));
                }
            }
            const FString GraphicsSummary = GraphicsParts.Num() > 0 ? FString::Join(GraphicsParts, TEXT(" · ")) : FPaxLocalization::Translate(TEXT("Unbekannt"));
            Text += TEXT("\n") + FPaxLocalization::Format(TEXT("Grafik: %s"), *GraphicsSummary);
            TArray<FString> SystemParts;
            if (!Diagnosis.Previous.RHI.IsEmpty()) { SystemParts.Add(Diagnosis.Previous.RHI); }
            if (!Diagnosis.Previous.Adapter.IsEmpty()) { SystemParts.Add(Diagnosis.Previous.Adapter); }
            if (!Diagnosis.Previous.Driver.IsEmpty()) { SystemParts.Add(FPaxLocalization::Format(TEXT("Treiber %s"), *Diagnosis.Previous.Driver)); }
            const FString SystemSummary = SystemParts.Num() > 0 ? FString::Join(SystemParts, TEXT(" · ")) : FPaxLocalization::Translate(TEXT("Unbekannt"));
            Text += TEXT("\n") + FPaxLocalization::Format(TEXT("Grafiksystem: %s"), *SystemSummary);
            if (Diagnosis.Previous.bSafeMode)
            {
                Text += TEXT("\n") + FPaxLocalization::Translate(TEXT("Sicherer Grafikmodus war beim letzten Start aktiv."));
            }
        }
    Text += TEXT("\n") + FPaxLocalization::Translate(TEXT("Sicherer Grafikmodus: 1280×720 im Fenster, Qualitätsstufe 0, VSync, 60 FPS. Die gespeicherten Einstellungen bleiben erhalten."));
    return Text;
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
    auto* Canvas=WidgetTree->ConstructWidget<UOverlay>(UOverlay::StaticClass(),TEXT("TitlePanorama"));Canvas->SetVisibility(ESlateVisibility::SelfHitTestInvisible);Body->AddChildToVerticalBox(Canvas)->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
    TitleFallbackBackdrop=nullptr;
    FSlateBrush Panorama;
    if (FPaxUiTheme::TryArt(TEXT("T_TitlePanorama"),Panorama))
    {
        auto* Image=WidgetTree->ConstructWidget<UImage>();
        Image->SetBrush(Panorama);
        auto* Fill=WidgetTree->ConstructWidget<UScaleBox>(UScaleBox::StaticClass(),TEXT("TitleFallbackBackdrop"));
        Fill->SetStretch(EStretch::ScaleToFill);
        Fill->SetClipping(EWidgetClipping::ClipToBounds);
        Fill->SetContent(Image);
        Fill->SetVisibility(bTitleSceneVisible?ESlateVisibility::Collapsed:ESlateVisibility::HitTestInvisible);
        auto* Artwork=Canvas->AddChildToOverlay(Fill);
        Artwork->SetHorizontalAlignment(HAlign_Fill);
        Artwork->SetVerticalAlignment(VAlign_Fill);
        TitleFallbackBackdrop=Fill;
    }
    auto* LeftColumn=WidgetTree->ConstructWidget<UVerticalBox>();
    if (auto* LeftLayout=Canvas->AddChildToOverlay(LeftColumn))
    {
        LeftLayout->SetHorizontalAlignment(HAlign_Left);
        LeftLayout->SetVerticalAlignment(VAlign_Fill);
        LeftLayout->SetPadding(FMargin(40,28,0,18));
    }
    auto* Branding=WidgetTree->ConstructWidget<UVerticalBox>();
    auto* Name = DirectText(WidgetTree,TEXT("PAX\nAETERNA"),44,TEXT("TitleName"));
    Name->SetFont(TitleWordmarkFont());
    Name->SetShadowOffset(FVector2D(0,3));
    Name->SetLineHeightPercentage(.92f);
    Name->SetShadowColorAndOpacity(FLinearColor(0,0,0,.85f));
    Branding->AddChildToVerticalBox(Name);
    Branding->AddChildToVerticalBox(DirectText(WidgetTree,Credit(),12,TEXT("TitleStudio")))->SetPadding(FMargin(3,6,0,0));
    LeftColumn->AddChildToVerticalBox(Branding);
    auto* Frame=WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(),TEXT("TitleMenu"));
    StyleTitlePanel(*Frame);
    Frame->SetPadding(FMargin(10));
    auto* Menu=WidgetTree->ConstructWidget<UVerticalBox>();Frame->SetContent(Menu);auto* Size=WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass(),TEXT("TitleMenuSize"));Size->SetWidthOverride(304);Size->SetContent(Frame);
    if (auto* MenuLayout=LeftColumn->AddChildToVerticalBox(Size))
    {
        MenuLayout->SetHorizontalAlignment(HAlign_Left);
        MenuLayout->SetPadding(FMargin(0,14,0,0));
    }
    TitleResume=Button(Menu,TEXT("Fortsetzen"),TEXT("Resume"),0,0,TEXT("TitleResume"));
    Button(Menu,TEXT("Neues Spiel"),TEXT("Route"),static_cast<int32>(EPaxAppScreen::NewGame),0,TEXT("TitleNew"));
    Button(Menu,TEXT("Spiel laden"),TEXT("Route"),static_cast<int32>(EPaxAppScreen::Load),0,TEXT("TitleLoad"));
    TitleSave=Button(Menu,TEXT("Spiel speichern"),TEXT("Route"),static_cast<int32>(EPaxAppScreen::Save),0,TEXT("TitleSave"),false);
    Button(Menu,TEXT("Mehrspieler · LAN"),TEXT("Route"),static_cast<int32>(EPaxAppScreen::Multiplayer));Button(Menu,TEXT("Optionen"),TEXT("Route"),static_cast<int32>(EPaxAppScreen::Options));Button(Menu,TEXT("Beenden"),TEXT("AskQuit"),0,0,TEXT("TitleQuit"));
    for (auto* Child:Menu->GetAllChildren())
    {
        if (auto* Row=Cast<USizeBox>(Child))
        {
            Row->SetMinDesiredHeight(PLATFORM_ANDROID ? FPaxUiTheme::AndroidTouchTarget : 40.f);
            StyleTitleAction(CastChecked<UPaxShellActionButton>(Row->GetContent()));
        }
    }
    auto* Spacer=WidgetTree->ConstructWidget<UVerticalBox>();
    if(auto* SpacerSlot=LeftColumn->AddChildToVerticalBox(Spacer)){SpacerSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));}
    auto* Release=DirectText(WidgetTree,TEXT("Version ")+Version(),12,TEXT("TitleVersion"));
    if(auto* ReleaseLayout=LeftColumn->AddChildToVerticalBox(Release)){ReleaseLayout->SetHorizontalAlignment(HAlign_Left);ReleaseLayout->SetPadding(FMargin(2,0,0,0));}

    // Update panel: always visible on the title screen so a newer GitHub release is one action away.
    auto* UpdateFrame=WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(),TEXT("TitleUpdatePanel"));
    StyleTitlePanel(*UpdateFrame);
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
    auto* UpdateSize=WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass(),TEXT("TitleUpdateSize"));
    UpdateSize->SetWidthOverride(256);
    UpdateSize->SetContent(UpdateFrame);
    if(auto* UpdateLayout=Canvas->AddChildToOverlay(UpdateSize))
    {
        UpdateLayout->SetHorizontalAlignment(HAlign_Right);
        UpdateLayout->SetVerticalAlignment(VAlign_Bottom);
        UpdateLayout->SetPadding(FMargin(0,0,40,24));
    }
    if (FPaxStartupGuard::HasPendingIncident())
    {
        auto* GuardFrame=WidgetTree->ConstructWidget<UPaxHullPanel>(UPaxHullPanel::StaticClass(),TEXT("StartupGuardPanel"));
        FPaxUiTheme::ApplyPanel(GuardFrame);
        GuardFrame->SetBrushColor(FLinearColor(1.f,1.f,1.f,.90f));
        GuardFrame->SetPadding(FMargin(14,12));
        auto* GuardBox=WidgetTree->ConstructWidget<UVerticalBox>();
        GuardFrame->SetContent(GuardBox);
        auto* GuardTitle=DirectText(WidgetTree,TEXT("Startwächter · Sicherer Grafikmodus"),16,TEXT("StartupGuardTitle"));
        GuardTitle->SetFont(FPaxUiTheme::Font(16,true,true));
        GuardBox->AddChildToVerticalBox(GuardTitle)->SetPadding(FMargin(0,0,0,6));
        auto* GuardBody=DirectText(WidgetTree,StartupGuardDiagnosisText(FPaxStartupGuard::GetDiagnosis()),12,TEXT("StartupGuardDiagnosis"));
        GuardBody->SetAutoWrapText(true);
        GuardBody->SetWrapTextAt(400);
        GuardBox->AddChildToVerticalBox(GuardBody)->SetPadding(FMargin(0,0,0,8));
        Button(GuardBox,TEXT("Sicheren Grafikmodus starten"),TEXT("StartupSafeGraphics"),0,0,TEXT("StartupSafeGraphics"));
        Button(GuardBox,TEXT("Normal starten"),TEXT("StartupDismiss"),0,0,TEXT("StartupDismiss"));
        auto* GuardSize=WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass(),TEXT("TitleStartupGuardSize"));
        GuardSize->SetWidthOverride(420);
        GuardSize->SetContent(GuardFrame);
        if(auto* GuardLayout=Canvas->AddChildToOverlay(GuardSize))
        {
            GuardLayout->SetHorizontalAlignment(HAlign_Right);
            GuardLayout->SetVerticalAlignment(VAlign_Top);
            GuardLayout->SetPadding(FMargin(0,22,40,0));
        }
    }
}

void UPaxAppShellWidget::UpdateCompactLayout(const FVector2D& Size)
{
    // Reflow can change which scroll boxes overflow; refresh the observed set too.
    bScrollAreasDirty = true;
    LastLayoutSize=Size;const bool Small=Size.X<1550.;
    if(NavigationSize){NavigationSize->SetWidthOverride(Small?64:88);}
    const float Scale = GEngine && UPaxGameUserSettings::GetPaxSettings() ? UPaxGameUserSettings::GetPaxSettings()->GetTextScale() : 1.f;
        if (InspectorSize){InspectorSize->SetWidthOverride(FMath::RoundToFloat((Small?264.f:300.f)*Scale));}
    if (auto* Tactical = Cast<UPaxTacticalHudWidget>(WidgetTree ? WidgetTree->FindWidget(TEXT("CampaignTacticalHud")) : nullptr))
    { Tactical->ApplyOverlayLayout(Size.X, Size.Y, Scale); }
    if (auto* HeaderFlow = Cast<UWrapBox>(WidgetTree ? WidgetTree->FindWidget(TEXT("ShellHeaderFlow")) : nullptr))
    { HeaderFlow->SetWrapSize(MenuWrapWidth()); }
    if (auto* MenuSize = Cast<USizeBox>(WidgetTree ? WidgetTree->FindWidget(TEXT("TitleMenuSize")) : nullptr))
    { MenuSize->SetWidthOverride(FMath::Clamp(FMath::RoundToFloat(304.f * Scale), 304.f, FMath::Max(304.f, static_cast<float>(Size.X) - 120.f))); }
    if (auto* UpdateSize = Cast<USizeBox>(WidgetTree ? WidgetTree->FindWidget(TEXT("TitleUpdateSize")) : nullptr))
    { UpdateSize->SetWidthOverride(FMath::Clamp(FMath::RoundToFloat(256.f * Scale), 256.f, FMath::Max(256.f, static_cast<float>(Size.X) - 200.f))); }
    if (auto* GuardSize = Cast<USizeBox>(WidgetTree ? WidgetTree->FindWidget(TEXT("TitleStartupGuardSize")) : nullptr))
    {
        const float GuardWidth = FMath::Clamp(FMath::RoundToFloat(420.f * Scale), 300.f, FMath::Max(300.f, static_cast<float>(Size.X) - 80.f));
        GuardSize->SetWidthOverride(GuardWidth);
        if (auto* GuardBody = Cast<UTextBlock>(WidgetTree->FindWidget(TEXT("StartupGuardDiagnosis"))))
        { GuardBody->SetWrapTextAt(FMath::Max(240.f, GuardWidth - 28.f)); }
    }
    if (auto* PauseSize = Cast<USizeBox>(WidgetTree ? WidgetTree->FindWidget(TEXT("PlanningPauseSize")) : nullptr))
    { PauseSize->SetWidthOverride(FMath::Clamp(FMath::RoundToFloat(620.f * Scale), 300.f, FMath::Max(300.f, static_cast<float>(Size.X) - 56.f))); }
    if (auto* QuickJumpBox = Cast<USizeBox>(QuickJumpFooterHost)) { QuickJumpBox->SetWidthOverride(FMath::RoundToFloat(92.f * Scale)); }
    if (auto* HelpBox = Cast<USizeBox>(HelpFooterHost)) { HelpBox->SetWidthOverride(FMath::RoundToFloat(36.f * Scale)); }
    if (CurrentResearchTitle) { CurrentResearchTitle->SetWrapTextAt(FMath::Max(240.f, static_cast<float>(Size.X) - 120.f)); }
    if (CurrentResearchMeta) { CurrentResearchMeta->SetWrapTextAt(FMath::Max(200.f, static_cast<float>(Size.X) - 160.f)); }
    for (const auto& Pair : FleetGroupButtons)
    {
        if (UButton* Group = Pair.Value.Get())
        {
            if (UWidget* Cell = Group->GetParent(); Cell && Cell->GetParent())
            {
                if (auto* Box = Cast<USizeBox>(Cell->GetParent()))
                { Box->SetWidthOverride(FMath::Clamp(FMath::RoundToFloat(34.f * Scale), 34.f, 44.f)); }
            }
        }
    }
    if (NewGameMenuDeck) { NewGameMenuDeck->SetWrapSize(MenuWrapWidth()); }
    if (OptionsMenuDeck)
    {
        OptionsMenuDeck->SetWrapSize(MenuWrapWidth());
        if (OptionsMenuDeck->GetChildrenCount() > 0)
        {
            if (auto* Card = Cast<USizeBox>(OptionsMenuDeck->GetChildAt(0)))
            { Card->SetWidthOverride(MenuWrapWidth()); }
        }
    }
    for (const auto& Deck : {SaveMenuDeck, LoadMenuDeck, LanMenuDeck})
    { if (auto* Visible = Deck.Get()) { Visible->SetWrapSize(MenuWrapWidth()); } }
    if (ModalWidth) { ModalWidth->SetWidthOverride(FMath::Clamp(static_cast<float>(Size.X) - 40.f, 236.f, 440.f)); }
    if(Small!=bCompactViewport)
    {
        bCompactViewport=Small;
        ApplyCompactMenuDensity();
        if(CurrentScreen==EPaxAppScreen::Research||CurrentScreen==EPaxAppScreen::Shipyard||CurrentScreen==EPaxAppScreen::Planet||CurrentScreen==EPaxAppScreen::Battle||CurrentScreen==EPaxAppScreen::Fleet||CurrentScreen==EPaxAppScreen::Empire){RefreshPage();}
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
        BuildDiscovery(GalaxyView);
        InspectorFrame=WidgetTree->ConstructWidget<UPaxHullPanel>(UPaxHullPanel::StaticClass(),TEXT("CampaignInspector"));FPaxUiTheme::ApplyPanel(InspectorFrame);InspectorFrame->SetPadding(FMargin(8));
        auto* Scroll=WidgetTree->ConstructWidget<UScrollBox>();Scroll->SetConsumeMouseWheel(EConsumeMouseWheel::WhenScrollingPossible);
        Scrolls.Add(EPaxAppScreen::Galaxy, Scroll);
        GalaxyStandardContent=WidgetTree->ConstructWidget<UVerticalBox>();Scroll->AddChild(GalaxyStandardContent);InspectorFrame->SetContent(Scroll);
        const float InspectorScale = GEngine && UPaxGameUserSettings::GetPaxSettings() ? UPaxGameUserSettings::GetPaxSettings()->GetTextScale() : 1.f;
        InspectorSize=WidgetTree->ConstructWidget<USizeBox>();InspectorSize->SetWidthOverride(FMath::RoundToFloat((bCompactViewport?264.f:300.f)*InspectorScale));InspectorSize->SetContent(InspectorFrame);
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
    GalaxyAutoExploreButton = nullptr;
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
        const auto* Design=Domain->FindDesign(Ship->DesignId,Ship->DesignRevision);ShipInspectorTitle=Text(Content,Design?FPaxShipIdentity::Label(*Domain,Ship->Id,UTF8_TO_TCHAR(Design->Name.c_str())):FPaxLocalization::Translate(TEXT("Schiff")),20);
        ShipInspectorStatus=Text(Content,FPaxLocalization::Format(TEXT("Hülle %d/%d · Schirm %d/%d"),Ship->Hull,Ship->MaxHull,Ship->Shield,Ship->MaxShield),13);
        ShipInspectorOrderText=Text(Content,DescribeShipOrder(*Ship)+TEXT("\n")+DescribeTacticCompact(Ship->Tactic),13,true);
        GalaxyAutoExploreButton=Button(Content,TEXT("Auto-Erkundung: AUS"),TEXT("AutoExplore"),Ship->Id,0,TEXT("AutoExploreGalaxy"));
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
            GalaxyDefenseButtons.Add(Planet.Id, Button(Content, FPaxLocalization::Format(TEXT("Orbit %d verteidigen"), Planet.OrbitIndex + 1),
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

void UPaxAppShellWidget::RefreshAutoExploreButton(UPaxShellActionButton* Control, int32 ShipId)
{
    if (!Control || !Campaign) { return; }
    const auto* Domain = Campaign->GetCampaign();
    if (!Domain) { return; }
    const bool bActive = Campaign->IsAutoExploreEnabled(ShipId);
    FString Reason;
    const bool bCanExplore = Campaign->CanAutoExplore(ShipId, &Reason);
    const bool bEnabled = bActive || bCanExplore;
    if (Control->GetIsEnabled() != bEnabled) { Control->SetIsEnabled(bEnabled); }
    if (bActive != Control->IsSelectionMarked())
    {
        FPaxUiTheme::ApplyButton(Control, EPaxUiTone::Navigation, bActive);
    }
    if (auto* Label = Cast<UTextBlock>(Control->GetContent()))
    {
        const FString TextValue = FPaxLocalization::Translate(bActive
            ? TEXT("Auto-Erkundung: AN") : TEXT("Auto-Erkundung: AUS"));
        if (Label->GetText().ToString() != TextValue) { Label->SetText(FText::FromString(TextValue)); }
    }
    FString Hint;
    if (bActive)
    {
        const int32 NextId = Campaign->GetAutoExploreNextSystem(ShipId);
        const auto* NextSystem = NextId > 0 ? Domain->FindSystem(NextId) : nullptr;
        Hint = NextSystem
            ? FPaxLocalization::Format(TEXT("Nächstes Ziel: %s. Erkundet selbstständig, bis alle Systeme bekannt sind."),
                UTF8_TO_TCHAR(NextSystem->Name.c_str()))
            : FPaxLocalization::Translate(TEXT("Alle Systeme erforscht. Die Auto-Erkundung schaltet sich ab."));
    }
    else if (!bCanExplore) { Hint = Reason; }
    else { Hint = FPaxLocalization::Translate(TEXT("Erkundet selbstständig das nächste unbekannte System.")); }
    if (Control->GetToolTipText().ToString() != Hint)
    {
        FPaxUiTheme::SetToolTipText(Control, FText::FromString(Hint));
    }
}

void UPaxAppShellWidget::RefreshGalaxyOrderActions()
{
    const auto* Domain = Campaign ? Campaign->GetCampaign() : nullptr;
    if (!Domain || !bShipInspector || !InspectorFrame || !InspectorFrame->IsVisible()) { return; }
    if (GalaxyAutoExploreButton) { RefreshAutoExploreButton(GalaxyAutoExploreButton.Get(), SelectedShipId); }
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
            if (Frame->GetFName()==TEXT("TitleMenu") || Frame->GetFName()==TEXT("TitleUpdatePanel"))
            {
                continue;
            }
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
            for(UWidget* Parent=Control->GetParent();Parent;Parent=Parent->GetParent()){if((Parent->GetFName()==TEXT("TitleMenu")||Parent->GetFName()==TEXT("TitleUpdatePanel"))){StyleTitleAction(Control);break;}}}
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

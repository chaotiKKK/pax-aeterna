#include "PaxTacticalHudWidget.h"
#include "PaxAppShellWidget.h"
#include "PaxCampaignSubsystem.h"
#include "PaxGalaxyPlayerController.h"
#include "PaxHoloSystemWidget.h"
#include "PaxHullPanel.h"
#include "PaxShellActionButton.h"
#include "PaxTacticalContacts.h"
#include "PaxUiTheme.h"
#include "PaxUiGlyph.h"
#include "PaxGameUserSettings.h"
#include "Engine/Engine.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/ButtonSlot.h"
#include "Components/ComboBoxString.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/Overlay.h"
#include "Components/OverlaySlot.h"
#include "Components/ScaleBox.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "InputCoreTypes.h"
#include "Widgets/Input/SComboBox.h"

namespace
{
bool Over(const UWidget* Widget,const FVector2D& Point)
{return Widget&&Widget->IsVisible()&&Widget->GetCachedGeometry().IsUnderLocation(Point);}
void Tooltip(UWidget* Widget,const FString& Value){if(Widget->GetToolTipText().ToString()!=Value)FPaxUiTheme::SetToolTipText(Widget, FText::FromString(Value));}
void TextValue(UTextBlock* Widget,const FString& Value){if(Widget->GetText().ToString()!=Value)Widget->SetText(FText::FromString(Value));}
const TCHAR* OrderName(EPaxTacticalOrder Kind)
{
    switch(Kind)
    {case EPaxTacticalOrder::Move:return TEXT("Bewegen");case EPaxTacticalOrder::Attack:return TEXT("Angreifen");
     case EPaxTacticalOrder::Colonize:return TEXT("Kolonisieren");case EPaxTacticalOrder::Orbit:return TEXT("Orbit verteidigen");
     case EPaxTacticalOrder::Escort:return TEXT("Geleitschutz");default:return TEXT("Befehl");}
}
const TCHAR* MoraleState(int32 Value)
{
    if(Value<=10) {return TEXT("RÜCKZUG");}
    if(Value<=25) {return TEXT("KRITISCH");}
    if(Value<=50) {return TEXT("ANGESCHLAGEN");}
    return TEXT("STABIL");
}
const TCHAR* CrewState(int32 Value)
{
    if(Value<=25) {return TEXT("KRITISCH");}
    if(Value<=50) {return TEXT("DÜNN");}
    return TEXT("VOLL");
}
const TCHAR* AmmoState(int32 Value)
{
    if(Value<=0) {return TEXT("LEER");}
    if(Value<=25) {return TEXT("KNAPP");}
    if(Value<=50) {return TEXT("REDUZIERT");}
    return TEXT("VOLL");
}
const TCHAR* AdaptationState(int32 Value)
{
    if(Value<=0) {return TEXT("KEINE");}
    if(Value<25) {return TEXT("LERNEND");}
    if(Value<50) {return TEXT("ADAPTIERT");}
    return TEXT("RESISTENT");
}
int32 ReadinessSeverity(int32 Morale,int32 Crew,int32 Ammo,bool bShieldOffline)
{
    if(Morale<=10||Crew<=25||Ammo<=0||bShieldOffline) {return 2;}
    if(Morale<=25||Crew<=50||Ammo<=25) {return 1;}
    return 0;
}
}
TSharedRef<SWidget> UPaxTacticalHudWidget::RebuildWidget()
{
    if(!WidgetTree)WidgetTree=NewObject<UWidgetTree>(this);
    if(!WidgetTree->RootWidget)
    {
        auto* Root=WidgetTree->ConstructWidget<UOverlay>();Root->SetVisibility(ESlateVisibility::SelfHitTestInvisible);WidgetTree->RootWidget=Root;
        const auto Text=[this](const FString& Value,int32 Size)
        {auto* Label=WidgetTree->ConstructWidget<UTextBlock>();FPaxUiTheme::ApplyText(Label,Size);Label->SetText(FText::FromString(Value));return Label;};
        const auto Button=[this,&Text](const FString& Value,FName Action,FName Name=NAME_None)
        {
            auto* Control=WidgetTree->ConstructWidget<UPaxShellActionButton>(UPaxShellActionButton::StaticClass(),Name);
            Control->InitializeAction(Action);Control->Activated.BindUObject(this,&ThisClass::Activate);FPaxUiTheme::ApplyButton(Control);
            if (!Value.IsEmpty())
            {
                auto* Label=Text(Value,12);
                Label->SetColorAndOpacity(FSlateColor::UseForeground());
                Label->SetJustification(ETextJustify::Center);
                Control->SetContent(Label);
            }
            return Control;
        };
        RadarPanel=WidgetTree->ConstructWidget<UPaxHullPanel>(UPaxHullPanel::StaticClass(),TEXT("TacticalRadarPanel"));
        FPaxUiTheme::ApplyPanel(RadarPanel,true);RadarPanel->SetPadding(FMargin(8,6));
        auto* RadarBody=WidgetTree->ConstructWidget<UVerticalBox>();RadarPanel->SetContent(RadarBody);
        RadarCaption=Text(TEXT("GALAXIE-RADAR"),13);RadarBody->AddChildToVerticalBox(RadarCaption);
        Radar=WidgetTree->ConstructWidget<UPaxTacticalRadarWidget>(UPaxTacticalRadarWidget::StaticClass(),TEXT("TacticalRadar"));
        Radar->SetContext(Shell,Campaign);Radar->OnBattlePoint.BindUObject(this,&ThisClass::MoveToBattlePoint);
        auto* RadarSize=WidgetTree->ConstructWidget<USizeBox>();RadarSize->SetWidthOverride(176);RadarSize->SetHeightOverride(176);RadarSize->SetContent(Radar);RadarBody->AddChildToVerticalBox(RadarSize);
        auto* Tools=WidgetTree->ConstructWidget<UHorizontalBox>();RadarBody->AddChildToVerticalBox(Tools);
        for(const auto& Entry:{TPair<FName,const TCHAR*>(TEXT("RadarOut"),TEXT("−")),TPair<FName,const TCHAR*>(TEXT("RadarIn"),TEXT("+")),TPair<FName,const TCHAR*>(TEXT("RadarFocus"),TEXT("Fokus"))})
        {auto* Control=Button(Entry.Value,Entry.Key);Tools->AddChildToHorizontalBox(Control)->SetSize(FSlateChildSize(ESlateSizeRule::Fill));Cards.Add(Entry.Key,Control);}
        auto* Legend=Text(TEXT("Eigen · Verbündet · Kontakt"),10);Legend->SetColorAndOpacity(FPaxUiTheme::Secondary());RadarBody->AddChildToVerticalBox(Legend);
        auto* RadarSlot=Root->AddChildToOverlay(RadarPanel);RadarSlot->SetHorizontalAlignment(HAlign_Left);RadarSlot->SetVerticalAlignment(VAlign_Bottom);RadarSlot->SetPadding(FMargin(104,0,0,48));

        auto* CenterBody=WidgetTree->ConstructWidget<UVerticalBox>();CenterBody->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
        auto* CenterSlot=Root->AddChildToOverlay(CenterBody);CenterSlot->SetHorizontalAlignment(HAlign_Center);CenterSlot->SetVerticalAlignment(VAlign_Bottom);
        // The existing fleet-group strip remains beneath the optional cards.
        CenterSlot->SetPadding(FMargin(0,0,0,58));
        TargetPanel=WidgetTree->ConstructWidget<UPaxHullPanel>(UPaxHullPanel::StaticClass(),TEXT("TacticalTargetPanel"));
        FPaxUiTheme::ApplyPanel(TargetPanel,true);TargetPanel->SetPadding(FMargin(10,8));
        TargetCardSize=WidgetTree->ConstructWidget<USizeBox>();TargetCardSize->SetWidthOverride(384);TargetCardSize->SetContent(TargetPanel);
        CenterBody->AddChildToVerticalBox(TargetCardSize)->SetPadding(FMargin(0,0,0,6));
        auto* TargetBody=WidgetTree->ConstructWidget<UVerticalBox>();TargetPanel->SetContent(TargetBody);
        TargetTitle=Text(TEXT("Ziel wählen"),15);TargetBody->AddChildToVerticalBox(TargetTitle);
        TargetChoice=WidgetTree->ConstructWidget<UComboBoxString>(UComboBoxString::StaticClass(),TEXT("TacticalTargetChoice"));FPaxUiTheme::ApplyChoice(TargetChoice);
        TargetChoice->SetMaxListHeight(250);TargetChoice->OnSelectionChanged.AddDynamic(this,&ThisClass::TargetChanged);TargetBody->AddChildToVerticalBox(TargetChoice)->SetPadding(FMargin(0,6));
        auto* ConfirmRow=WidgetTree->ConstructWidget<UHorizontalBox>();TargetBody->AddChildToVerticalBox(ConfirmRow);
        Confirm=Button(TEXT("Befehl erteilen"),TEXT("DockConfirm"),TEXT("TacticalConfirm"));
        ConfirmRow->AddChildToHorizontalBox(Confirm)->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
        ConfirmRow->AddChildToHorizontalBox(Button(TEXT("Abbrechen"),TEXT("DockCancel")))->SetPadding(FMargin(8,0,0,0));
        TargetPanel->SetVisibility(ESlateVisibility::Collapsed);

        CommandPanel=WidgetTree->ConstructWidget<UPaxHullPanel>(UPaxHullPanel::StaticClass(),TEXT("TacticalCommandPanel"));
        FPaxUiTheme::ApplyPanel(CommandPanel,true);CommandPanel->SetPadding(FMargin(8,5));CenterBody->AddChildToVerticalBox(CommandPanel);
        auto* Commands=WidgetTree->ConstructWidget<UVerticalBox>();CommandPanel->SetContent(Commands);
        Status=Text(TEXT("Eigene Schiffe auswählen"),11);Status->SetColorAndOpacity(FPaxUiTheme::Secondary());Status->SetAutoWrapText(false);Status->SetTextOverflowPolicy(ETextOverflowPolicy::Ellipsis);
        auto* StatusSize=WidgetTree->ConstructWidget<USizeBox>();StatusSize->SetMaxDesiredWidth(360);StatusSize->SetContent(Status);Commands->AddChildToVerticalBox(StatusSize)->SetPadding(FMargin(2,0,0,3));
        Readiness=Text(FString(),10);Readiness->Rename(TEXT("TacticalReadiness"),WidgetTree.Get());Readiness->SetColorAndOpacity(FPaxUiTheme::Ready());Readiness->SetAutoWrapText(true);
        Readiness->SetTextOverflowPolicy(ETextOverflowPolicy::Ellipsis);Readiness->SetVisibility(ESlateVisibility::Collapsed);
        Tooltip(Readiness,TEXT("MORAL: ab 51 stabil, 26–50 angeschlagen, 11–25 kritisch, ≤10 Rückzug.\n")
            TEXT("CREW: ab 51 voll, 26–50 dünn, ≤25 kritisch.\n")
            TEXT("MUNITION: ab 51 voll, 26–50 reduziert, 1–25 knapp, 0 leer.\n")
            TEXT("SCHILDADAPTION: 0 keine, 1–24 lernend, 25–49 adaptiert, ≥50 resistent.\n")
            TEXT("SCHILD OFFLINE zeigt die verbleibende Kampagnenzeit bis zur Reaktivierung."));
        auto* ReadinessSize=WidgetTree->ConstructWidget<USizeBox>();ReadinessSize->SetMaxDesiredWidth(360);ReadinessSize->SetContent(Readiness);
        Commands->AddChildToVerticalBox(ReadinessSize)->SetPadding(FMargin(2,0,0,3));
        auto* Row=WidgetTree->ConstructWidget<UHorizontalBox>();Commands->AddChildToVerticalBox(Row);
        const struct FCard {const TCHAR* Action;const TCHAR* Key;const TCHAR* Label;EPaxUiGlyph Glyph;} Items[]={
            {TEXT("DockMove"),TEXT("M"),TEXT("Bewegen"),EPaxUiGlyph::Galaxy},{TEXT("DockAttack"),TEXT("A"),TEXT("Angriff"),EPaxUiGlyph::Battle},
            {TEXT("DockColonize"),TEXT("C"),TEXT("Kolonie"),EPaxUiGlyph::Planet},{TEXT("DockOrbit"),TEXT("O"),TEXT("Orbit"),EPaxUiGlyph::System},
            {TEXT("DockEscort"),TEXT("E"),TEXT("Geleit"),EPaxUiGlyph::Defense},{TEXT("DockYard"),TEXT("B"),TEXT("Werft"),EPaxUiGlyph::Shipyard}};
        for(const auto& Item:Items)
        {
            auto* Control=Button(FString(),Item.Action,FName(Item.Action));
            auto* Face=WidgetTree->ConstructWidget<UVerticalBox>();
            Face->SetVisibility(ESlateVisibility::HitTestInvisible);
            Control->SetContent(Face);
            auto* Header=WidgetTree->ConstructWidget<UOverlay>();
            Face->AddChildToVerticalBox(Header)->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
            auto* Icon=WidgetTree->ConstructWidget<UPaxUiGlyph>();
            Icon->SetGlyph(Item.Glyph);
            Icon->SetTint(FPaxUiTheme::ActionColor(Item.Action));
            Icon->SetVisibility(ESlateVisibility::HitTestInvisible);
            auto* IconSlot=Header->AddChildToOverlay(Icon);
            IconSlot->SetHorizontalAlignment(HAlign_Center);IconSlot->SetVerticalAlignment(VAlign_Center);
            auto* Key=Text(Item.Key,9);Key->SetColorAndOpacity(FPaxUiTheme::Secondary());
            auto* KeySlot=Header->AddChildToOverlay(Key);
            KeySlot->SetHorizontalAlignment(HAlign_Right);KeySlot->SetVerticalAlignment(VAlign_Top);
            auto* Caption=Text(Item.Label,11);
            Caption->SetJustification(ETextJustify::Center);
            Caption->SetColorAndOpacity(FSlateColor::UseForeground());
            Caption->SetClipping(EWidgetClipping::ClipToBounds);
            Caption->SetTextOverflowPolicy(ETextOverflowPolicy::Ellipsis);
            auto* CaptionFit=WidgetTree->ConstructWidget<UScaleBox>();
            CaptionFit->SetStretch(EStretch::ScaleToFit);
            CaptionFit->SetStretchDirection(EStretchDirection::DownOnly);
            CaptionFit->SetContent(Caption);
            Face->AddChildToVerticalBox(CaptionFit)->SetHorizontalAlignment(HAlign_Fill);
            if(auto* Content=Cast<UButtonSlot>(Face->Slot))
            {
                Content->SetHorizontalAlignment(HAlign_Fill);
                Content->SetVerticalAlignment(VAlign_Fill);
                Content->SetPadding(FMargin(2,3));
            }
            auto* Size=WidgetTree->ConstructWidget<USizeBox>();Size->SetWidthOverride(56);Size->SetHeightOverride(54);Size->SetContent(Control);
            Row->AddChildToHorizontalBox(Size)->SetPadding(FMargin(2,0));Cards.Add(Item.Action,Control);
        }
    }
    SetVisibility(ESlateVisibility::SelfHitTestInvisible);Refresh();return Super::RebuildWidget();
}
void UPaxTacticalHudWidget::SetContext(UPaxAppShellWidget* InShell,UPaxCampaignSubsystem* Session)
{
    if(Shell)Shell->OnScreenChanged.RemoveAll(this);Shell=InShell;Campaign=Session;
    if(Shell)Shell->OnScreenChanged.AddUObject(this,&ThisClass::ScreenChanged);
    if(Radar)Radar->SetContext(Shell,Campaign);Refresh();
}
void UPaxTacticalHudWidget::NativeDestruct()
{if(Shell)Shell->OnScreenChanged.RemoveAll(this);Super::NativeDestruct();}
void UPaxTacticalHudWidget::ScreenChanged(EPaxAppScreen){DismissTargetPicker();Refresh();}
void UPaxTacticalHudWidget::UpdateControlVisibility()
{
    if (!Shell || !RadarPanel) { return; }
    const auto Screen = Shell->GetScreen();
    const bool bMap = Screen == EPaxAppScreen::Galaxy || Screen == EPaxAppScreen::Battle;
    const bool bVisible = bMap && Campaign && Campaign->GetCampaign() && Campaign->HasActiveGame();
    const auto* Holo = Shell->WidgetTree ? Cast<UPaxHoloSystemWidget>(Shell->WidgetTree->FindWidget(TEXT("SystemHoloHud"))) : nullptr;
    const bool bSystem = Screen == EPaxAppScreen::Galaxy && Holo && Holo->IsActiveSystem();
    const auto CommandVisibility = bVisible && !bSystem ? ESlateVisibility::Visible : ESlateVisibility::Collapsed;
    const auto RadarVisibility = bVisible && !bSystem && !bRadarSuppressed ? ESlateVisibility::Visible : ESlateVisibility::Collapsed;
    if (CommandPanel && CommandPanel->GetVisibility() != CommandVisibility) { CommandPanel->SetVisibility(CommandVisibility); }
    if (RadarPanel->GetVisibility() != RadarVisibility) { RadarPanel->SetVisibility(RadarVisibility); }
}
void UPaxTacticalHudWidget::ApplyOverlayLayout(float ViewportWidth, float ViewportHeight, float TextScale)
{
    // The opening signal now explains both choices. On medium-height windows
    // its card needs the left column that the bottom-left radar used to cover.
    const bool bTight = ViewportWidth < 1550.f || ViewportHeight < 900.f || TextScale > 1.1f;
    // The battle roster is present even before a ship has been selected.
    const bool bBattle = Shell && Shell->GetScreen() == EPaxAppScreen::Battle;
    const bool bInspectorOpen = Shell && (Shell->IsInspectorExpanded() || bBattle);
    // Battle has no opening-goal column. At medium widths the left margin
    // clears both the roster and the ships beneath the former right-side radar.
    const bool bBattleRadarLeft = bBattle && bTight && ViewportWidth >= 1280.f && TextScale <= 1.1f;
    bool bBesideInspector = false;
    bRadarSuppressed = false;
    if (bTight && bInspectorOpen && !bBattleRadarLeft)
    {
        // Keep the focused star and the opening goals clear. Place the radar
        // beside the inspector only if there is enough room; otherwise hide it.
        const float ScaleDelta = FMath::Max(0.f, TextScale - 1.f);
        const float RadarWidthEstimate = 192.f + 174.f * ScaleDelta;
        const float Right = 300.f * TextScale + 16.f;
        const float Left = ViewportWidth - Right - RadarWidthEstimate;
        const bool bFitsHorizontally = Left >= FMath::Max(ViewportWidth * .5f + 44.f, 106.f + 256.f * TextScale);
        const bool bFitsVertically = ViewportHeight >= 518.f + 208.f * ScaleDelta;
        bBesideInspector = bFitsHorizontally && bFitsVertically;
        bRadarSuppressed = !bBesideInspector;
    }
    if (RadarPanel && RadarPanel->Slot)
    {
        if (auto* RadarOverlaySlot = Cast<UOverlaySlot>(RadarPanel->Slot))
        {
            if (bBesideInspector)
            {
                float CommandHeight = CommandPanel ? static_cast<float>(CommandPanel->GetCachedGeometry().GetLocalSize().Y) : 0.f;
                if (CommandHeight < 20.f) { CommandHeight = 88.f + 18.f * FMath::Max(0.f, TextScale - 1.f); }
                const float Bottom = 58.f + CommandHeight + 6.f;
                const float Right = 300.f * TextScale + 16.f;
                if (RadarOverlaySlot->GetHorizontalAlignment() != HAlign_Right || RadarOverlaySlot->GetVerticalAlignment() != VAlign_Bottom)
                {
                    RadarOverlaySlot->SetHorizontalAlignment(HAlign_Right);
                    RadarOverlaySlot->SetVerticalAlignment(VAlign_Bottom);
                }
                if (!FMath::IsNearlyEqual(static_cast<float>(RadarOverlaySlot->GetPadding().Bottom), Bottom, .5f)
                    || !FMath::IsNearlyEqual(static_cast<float>(RadarOverlaySlot->GetPadding().Right), Right, .5f)
                    || RadarOverlaySlot->GetPadding().Left > .5f)
                { RadarOverlaySlot->SetPadding(FMargin(0.f, 0.f, Right, Bottom)); }
            }
            else if (bTight && !bBattleRadarLeft)
            {
                // Bottom-right keeps the center caption and the start-goal column free.
                if (RadarOverlaySlot->GetHorizontalAlignment() != HAlign_Right || RadarOverlaySlot->GetVerticalAlignment() != VAlign_Bottom)
                {
                    RadarOverlaySlot->SetHorizontalAlignment(HAlign_Right);
                    RadarOverlaySlot->SetVerticalAlignment(VAlign_Bottom);
                }
                if (!FMath::IsNearlyEqual(static_cast<float>(RadarOverlaySlot->GetPadding().Right), 8.f, .5f)
                    || !FMath::IsNearlyEqual(static_cast<float>(RadarOverlaySlot->GetPadding().Bottom), 48.f, .5f)
                    || RadarOverlaySlot->GetPadding().Left > .5f)
                { RadarOverlaySlot->SetPadding(FMargin(0.f, 0.f, 8.f, 48.f)); }
            }
            else
            {
                if (RadarOverlaySlot->GetHorizontalAlignment() != HAlign_Left || RadarOverlaySlot->GetVerticalAlignment() != VAlign_Bottom)
                {
                    RadarOverlaySlot->SetHorizontalAlignment(HAlign_Left);
                    RadarOverlaySlot->SetVerticalAlignment(VAlign_Bottom);
                }
                if (!FMath::IsNearlyEqual(static_cast<float>(RadarOverlaySlot->GetPadding().Left), 104.f, .5f)
                    || !FMath::IsNearlyEqual(static_cast<float>(RadarOverlaySlot->GetPadding().Bottom), 48.f, .5f))
                { RadarOverlaySlot->SetPadding(FMargin(104.f, 0.f, 0.f, 48.f)); }
            }
        }
    }
    UpdateControlVisibility();
}
void UPaxTacticalHudWidget::NativeTick(const FGeometry& Geometry,float Delta)
{
    Super::NativeTick(Geometry,Delta);
    {
        const float Scale = GEngine && UPaxGameUserSettings::GetPaxSettings() ? UPaxGameUserSettings::GetPaxSettings()->GetTextScale() : 1.f;
        const FVector2D Size = Geometry.GetLocalSize();
        ApplyOverlayLayout(static_cast<float>(Size.X), static_cast<float>(Size.Y), Scale);
    }
    if (TargetCardSize)
    {
        const float Width = FMath::Clamp(static_cast<float>(Geometry.GetLocalSize().X) * .38f, 264.f, 384.f);
        if (!FMath::IsNearlyEqual(TargetCardSize->GetWidthOverride(), Width)) { TargetCardSize->SetWidthOverride(Width); }
    }
    RefreshSeconds += Delta;
    if(RefreshSeconds>=.2f){RefreshSeconds=0.f;Refresh();}
}
TArray<int32> UPaxTacticalHudWidget::SelectedShips() const
{
    TArray<int32> Result;if(!Shell||!Campaign||!Campaign->GetCampaign())return Result;
    const auto* PC=Cast<APaxGalaxyPlayerController>(Shell->GetOwningPlayer());if(!PC)return Result;
    const auto* Battle=Shell->GetScreen()==EPaxAppScreen::Battle?Campaign->GetCampaign()->FindBattle(Shell->GetSelectedBattleId()):nullptr;
    if(Shell->GetScreen()==EPaxAppScreen::Battle&&(!Battle||!Battle->bActive))return Result;
    for(int32 Id:PC->GetCampaignSelectedShips())
    {
        const auto* Ship=Campaign->GetCampaign()->FindShip(Id);
        if(Ship&&Ship->Hull>0&&Ship->OwnerEmpireId==Campaign->GetPlayerEmpireId()
            &&(!Battle||(Ship->BattleId==Battle->Id&&!Ship->bRetreating)))Result.Add(Id);
    }
    return Result;
}
FPaxCampaignCommand UPaxTacticalHudWidget::MakeCommand(int32 TargetId) const
{
    FPaxCampaignCommand Command;Command.EmpireId=Campaign?Campaign->GetPlayerEmpireId():0;
    const auto Sources=SelectedShips();for(int32 Id:Sources)Command.ShipIds.push_back(Id);
    switch(Order)
    {
    case EPaxTacticalOrder::Move:Command.Kind=EPaxCampaignCommandKind::Navigate;Command.DestinationSystemId=TargetId;break;
    case EPaxTacticalOrder::Attack:Command.Kind=EPaxCampaignCommandKind::Attack;Command.TargetShipId=TargetId;break;
    case EPaxTacticalOrder::Colonize:Command.Kind=EPaxCampaignCommandKind::Colonize;Command.PlanetId=TargetId;Command.ShipIds.clear();Command.ShipId=Sources.Num()==1?Sources[0]:0;break;
    case EPaxTacticalOrder::Orbit:Command.Kind=EPaxCampaignCommandKind::DefendOrbit;Command.PlanetId=TargetId;break;
    case EPaxTacticalOrder::Escort:Command.Kind=EPaxCampaignCommandKind::EscortShip;Command.TargetShipId=TargetId;Command.ShipIds.clear();Command.ShipId=Sources.Num()==1?Sources[0]:0;Command.DefinitionId=Shell?Shell->GetSelectedBattleId():0;break;
    default:break;
    }
    return Command;
}
FString UPaxTacticalHudWidget::ReadinessSummary(const FPaxCampaignState& State,const TArray<int32>& ShipIds)
{
    const FPaxCampaignShip* Lead=nullptr;int32 Count=0;TSet<int32> Seen;
    // Selection order is command order: the first live selected ship is the lead,
    // not whichever ship happens to appear first in the state array.
    for(const int32 Id:ShipIds)
    {
        if(Seen.Contains(Id)) {continue;}
        Seen.Add(Id);
        const FPaxCampaignShip* Ship=nullptr;
        for(const FPaxCampaignShip& Candidate:State.Ships)
        {
            if(Candidate.Id==Id) {Ship=&Candidate;break;}
        }
        if(!Ship||Ship->Hull<=0) {continue;}
        if(!Lead) {Lead=Ship;}
        ++Count;
    }
    if(!Lead) {return {};}
    const bool bShieldOffline=Lead->ShieldOfflineUntilTick>State.Tick;
    const int32 Severity=ReadinessSeverity(Lead->Morale,Lead->Crew,Lead->Ammo,bShieldOffline);
    const TCHAR* Header=Severity>=2?TEXT("KRITISCH"):Severity==1?TEXT("WARNUNG"):TEXT("BEREIT");
    const FString Formation=Count>1?FString::Printf(TEXT(" +%d"),Count-1):FString();
    FString Result=FString::Printf(TEXT("#%d %s%s\nMORAL %d %s · CREW %d %s · AMMO %d %s · ADAPT %d%% %s"),
        Lead->Id,Header,*Formation,Lead->Morale,MoraleState(Lead->Morale),Lead->Crew,CrewState(Lead->Crew),
        Lead->Ammo,AmmoState(Lead->Ammo),Lead->ShieldAdaptationPercent,AdaptationState(Lead->ShieldAdaptationPercent));
    if(bShieldOffline)
    {
        const double Seconds=double(Lead->ShieldOfflineUntilTick-State.Tick)*FPaxCampaign::TickSeconds;
        Result+=FString::Printf(TEXT(" · SCHILD OFFLINE %.1f s"),Seconds);
    }
    return Result;
}

FString UPaxTacticalHudWidget::ShieldBreakHint(const FPaxCampaignState& State,const int32 BattleId,
    const int32 PlayerEmpireId)
{
    if(BattleId<=0) {return {};}
    uint64 Latest=0;
    int32 Count=0,ShipId=0;
    for(const FPaxCampaignShip& Ship:State.Ships)
    {
        if(Ship.Hull<=0||Ship.BattleId!=BattleId||Ship.OwnerEmpireId!=PlayerEmpireId
            ||Ship.ShieldOfflineUntilTick<=State.Tick) {continue;}
        ++Count;
        ShipId=Ship.Id;
        if(Ship.ShieldOfflineUntilTick>Latest) {Latest=Ship.ShieldOfflineUntilTick;}
    }
    if(Count==0) {return {};}
    // Seconds are campaign time, not wall time: the hint matches the round clock
    // that actually decides when the barrier comes back.
    const double Seconds=double(Latest-State.Tick)*FPaxCampaign::TickSeconds;
    return Count==1
        ?FString::Printf(TEXT("SCHILDBRUCH · Schiff #%d · %.1f s"),ShipId,Seconds)
        :FString::Printf(TEXT("SCHILDBRUCH · %d Schiffe · %.1f s"),Count,Seconds);
}

FString UPaxTacticalHudWidget::GetStatusTextForTesting() const
{
    return Status?Status->GetText().ToString():FString();
}

void UPaxTacticalHudWidget::Refresh()
{
    if(!Shell||!Radar||!Status)return;
    if(Campaign!=Shell->GetCampaignSession()){Campaign=Shell->GetCampaignSession();Radar->SetContext(Shell,Campaign);}
    const auto Screen=Shell->GetScreen();const bool bMap=Screen==EPaxAppScreen::Galaxy||Screen==EPaxAppScreen::Battle;
    const bool bVisible=bMap&&Campaign&&Campaign->GetCampaign()&&Campaign->HasActiveGame();
    const auto HudVisibility = bVisible?ESlateVisibility::SelfHitTestInvisible:ESlateVisibility::Collapsed;
    if (GetVisibility()!=HudVisibility) { SetVisibility(HudVisibility); }
    if(!bVisible)return;
    const auto* Holo=Shell->WidgetTree?Cast<UPaxHoloSystemWidget>(Shell->WidgetTree->FindWidget(TEXT("SystemHoloHud"))):nullptr;
    const bool bSystem=Screen==EPaxAppScreen::Galaxy&&Holo&&Holo->IsActiveSystem();
    UpdateControlVisibility();
    if(bSystem){DismissTargetPicker();return;}
    Radar->Refresh();const auto Sources=SelectedShips();const bool bCanOrder=!Sources.IsEmpty()&&!Campaign->HasEnded()&&Campaign->IsNetworkSynchronized()&&!Campaign->IsCommandPending();
    const auto* Battle=Screen==EPaxAppScreen::Battle?Campaign->GetCampaign()->FindBattle(Shell->GetSelectedBattleId()):nullptr;
    const bool bBattle=Battle&&Battle->bActive;
    TextValue(RadarCaption,FString::Printf(TEXT("%s · %d×"),bBattle?TEXT("GEFECHTSRADAR"):TEXT("GALAXIE-RADAR"),1<<RadarZoom));
    for(const TCHAR* Name:{TEXT("DockMove"),TEXT("DockAttack"),TEXT("DockColonize"),TEXT("DockOrbit"),TEXT("DockEscort")})
    {
        auto* Control=Cards.FindRef(FName(Name)).Get();if(!Control)continue;
        bool Enabled=bCanOrder&&(!(Screen==EPaxAppScreen::Battle)||bBattle);
        if(FName(Name)==TEXT("DockColonize"))Enabled&=Sources.Num()==1&&!bBattle;
        if(FName(Name)==TEXT("DockOrbit"))Enabled&=!bBattle;
        if(FName(Name)==TEXT("DockEscort"))Enabled&=Sources.Num()==1&&bBattle&&Campaign->GetCampaign()->GetState().Setup.EscortVersion==1;
        if(Control->GetIsEnabled()!=Enabled)Control->SetIsEnabled(Enabled);Tooltip(Control,Enabled?TEXT("Ziel wählen. Verfügbarkeit und Kosten werden vor dem Befehl geprüft."):TEXT("Eine passende eigene Auswahl und einen aktiven Einsatz wählen."));
    }
    const auto Enable = [this](FName Action, bool bEnabled)
    {
        if (auto* Control=Cards.FindRef(Action).Get(); Control&&Control->GetIsEnabled()!=bEnabled)
        { Control->SetIsEnabled(bEnabled); }
    };
    Enable(TEXT("DockYard"),Campaign->IsNetworkSynchronized());
    Enable(TEXT("RadarFocus"),!bBattle);
    Enable(TEXT("RadarOut"),RadarZoom>0);
    Enable(TEXT("RadarIn"),RadarZoom<2);
    if(Readiness)
    {
        const FString ReadinessText=bBattle?ReadinessSummary(Campaign->GetCampaign()->GetState(),Sources):FString();
        TextValue(Readiness,ReadinessText);
        Readiness->SetVisibility(ReadinessText.IsEmpty()?ESlateVisibility::Collapsed:ESlateVisibility::Visible);
        const bool bCritical=ReadinessText.Contains(TEXT("KRITISCH"))||ReadinessText.Contains(TEXT("RÜCKZUG"))
            ||ReadinessText.Contains(TEXT("LEER"))||ReadinessText.Contains(TEXT("SCHILD OFFLINE"));
        const bool bWarning=!bCritical&&(ReadinessText.Contains(TEXT("WARNUNG"))
            ||ReadinessText.Contains(TEXT("ANGESCHLAGEN"))||ReadinessText.Contains(TEXT("DÜNN"))
            ||ReadinessText.Contains(TEXT("KNAPP"))||ReadinessText.Contains(TEXT("REDUZIERT")));
        Readiness->SetColorAndOpacity(bCritical?FPaxUiTheme::Coral():bWarning?FPaxUiTheme::Amber():FPaxUiTheme::Ready());
    }
    if(Order==EPaxTacticalOrder::None)
    {
        const FString BreakHint=bBattle?ShieldBreakHint(Campaign->GetCampaign()->GetState(),
            Shell->GetSelectedBattleId(),Campaign->GetPlayerEmpireId()):FString();
        TextValue(Status,BreakHint.IsEmpty()
            ?(Sources.IsEmpty()?TEXT("Eigene Schiffe auswählen"):FString::Printf(TEXT("%d Schiffe · Rechtsklick: direkter Befehl"),Sources.Num()))
            :BreakHint);
        Status->SetColorAndOpacity(BreakHint.IsEmpty()?FPaxUiTheme::Secondary():FPaxUiTheme::Amber());
    }
    else TargetChanged(FString(),ESelectInfo::Direct);
}
void UPaxTacticalHudWidget::Activate(UPaxShellActionButton* Control)
{
    if(!Control||!Control->GetIsEnabled()||!Shell)return;
    const FName Name=Control->Action;
    if(Name==TEXT("RadarIn")||Name==TEXT("RadarOut")){RadarZoom=FMath::Clamp(RadarZoom+(Name==TEXT("RadarIn")?1:-1),0,2);Radar->SetZoom(RadarZoom);Refresh();return;}
    if(Name==TEXT("RadarFocus")){if(auto* PC=Cast<APaxGalaxyPlayerController>(Shell->GetOwningPlayer())){if(Shell->GetSelectedSystemId()>0)PC->ShowCampaignSystem(Shell->GetSelectedSystemId());else PC->RequestCampaignHome();}return;}
    if(Name==TEXT("DockCancel")){DismissTargetPicker();Refresh();return;}
    if(Name==TEXT("DockConfirm")){ConfirmTarget();return;}
    if(Name==TEXT("DockYard")){DismissTargetPicker();Shell->ShowScreen(EPaxAppScreen::Shipyard);return;}
    if(Name==TEXT("DockMove"))OpenTargets(EPaxTacticalOrder::Move);
    else if(Name==TEXT("DockAttack"))OpenTargets(EPaxTacticalOrder::Attack);
    else if(Name==TEXT("DockColonize"))OpenTargets(EPaxTacticalOrder::Colonize);
    else if(Name==TEXT("DockOrbit"))OpenTargets(EPaxTacticalOrder::Orbit);
    else if(Name==TEXT("DockEscort"))OpenTargets(EPaxTacticalOrder::Escort);
}
void UPaxTacticalHudWidget::OpenTargets(EPaxTacticalOrder Kind)
{
    if(!Campaign||!Campaign->GetCampaign()||SelectedShips().IsEmpty())return;
    Order=Kind;Targets.Reset();TargetChoice->ClearOptions();const auto& Domain=*Campaign->GetCampaign();const int32 Player=Campaign->GetPlayerEmpireId();
    const auto* Battle=Shell->GetScreen()==EPaxAppScreen::Battle?Domain.FindBattle(Shell->GetSelectedBattleId()):nullptr;
    const bool bBattle=Battle&&Battle->bActive;
    const auto Add=[this](int32 Id,const FString& Name){Targets.Add(FTarget{Id,Name});TargetChoice->AddOption(Name);};
    if(Kind==EPaxTacticalOrder::Move&&!bBattle)
        for(const auto& System:Domain.GetState().Systems)Add(System.Id,FString::Printf(TEXT("%s · #%d"),UTF8_TO_TCHAR(System.Name.c_str()),System.Id));
    if(Kind==EPaxTacticalOrder::Colonize||Kind==EPaxTacticalOrder::Orbit)
        for(const auto& Planet:Domain.GetState().Planets)
        {
            if(Planet.bDestroyed||(Kind==EPaxTacticalOrder::Colonize?Planet.OwnerEmpireId!=-1:Planet.OwnerEmpireId!=Player))continue;
            const auto* System=Domain.FindSystem(Planet.SystemId);if(System)Add(Planet.Id,FString::Printf(TEXT("%s · Orbit %d · #%d"),UTF8_TO_TCHAR(System->Name.c_str()),Planet.OrbitIndex+1,Planet.Id));
        }
    if(Kind==EPaxTacticalOrder::Attack||Kind==EPaxTacticalOrder::Escort)
        for(const auto& Ship:Domain.GetState().Ships)
        {
            if(!PaxTacticalContacts::Visible(Domain,Player,Ship,bBattle?Battle->Id:0))continue;
            if(Kind==EPaxTacticalOrder::Attack&&!Domain.IsHostile(Player,Ship.OwnerEmpireId))continue;
            if(Kind==EPaxTacticalOrder::Escort&&(Ship.OwnerEmpireId!=Player||Ship.BattleId!=(bBattle?Battle->Id:0)||SelectedShips().Contains(Ship.Id)))continue;
            const auto* Empire=Domain.FindEmpire(Ship.OwnerEmpireId);
            Add(Ship.Id,FString::Printf(TEXT("Schiff #%d · %s"),Ship.Id,Empire?UTF8_TO_TCHAR(Empire->Race.Name.c_str()):TEXT("Kontakt")));
        }
    TargetTitle->SetText(FText::FromString(FString(OrderName(Kind))+(Kind==EPaxTacticalOrder::Move&&bBattle?TEXT(" · Ziel im Radar antippen"):TEXT(" · Ziel wählen"))));
    const bool bPoint=Kind==EPaxTacticalOrder::Move&&bBattle;TargetChoice->SetVisibility(bPoint?ESlateVisibility::Collapsed:ESlateVisibility::Visible);
    Confirm->SetVisibility(bPoint?ESlateVisibility::Collapsed:ESlateVisibility::Visible);Radar->SetMovementTargeting(bPoint);
    TargetPanel->SetVisibility(ESlateVisibility::Visible);if(!Targets.IsEmpty())TargetChoice->SetSelectedIndex(0);TargetChanged(FString(),ESelectInfo::Direct);
}
void UPaxTacticalHudWidget::TargetChanged(FString,ESelectInfo::Type)
{
    if(!Campaign||!Campaign->GetCampaign()||Order==EPaxTacticalOrder::None)return;
    const int32 Index=TargetChoice->GetSelectedIndex();bool Enabled=false;FString Hint=TEXT("Kein passendes sichtbares Ziel.");
    if(Targets.IsValidIndex(Index))
    {
        const auto Gate=Campaign->GetCampaign()->CanCommand(MakeCommand(Targets[Index].Id));
        Enabled=Gate.Ok()&&!SelectedShips().IsEmpty()&&!Campaign->IsCommandPending()&&!Campaign->HasEnded()&&Campaign->IsNetworkSynchronized();Hint=Gate?TEXT("Befehl bereit · Kosten und Zustand autoritativ geprüft."):UTF8_TO_TCHAR(Gate.Message.c_str());
        if(Order==EPaxTacticalOrder::Attack)
        {
            const auto* Target=Campaign->GetCampaign()->FindShip(Targets[Index].Id);
            const int32 BattleId=Shell->GetScreen()==EPaxAppScreen::Battle?Shell->GetSelectedBattleId():0;
            if(!Target||!PaxTacticalContacts::Visible(*Campaign->GetCampaign(),Campaign->GetPlayerEmpireId(),*Target,BattleId)){Enabled=false;Hint=TEXT("Kontakt nicht mehr erfasst.");}
        }
    }
    if(Order==EPaxTacticalOrder::Move&&Shell->GetScreen()==EPaxAppScreen::Battle)Hint=TEXT("Manöverpunkt im Radar wählen · Auswahl bleibt die Befehlsquelle.");
    if(Confirm->GetIsEnabled()!=Enabled)Confirm->SetIsEnabled(Enabled);Tooltip(Confirm,Hint);TextValue(Status,Hint);
}
void UPaxTacticalHudWidget::ConfirmTarget()
{
    const int32 Index=TargetChoice->GetSelectedIndex();if(!Campaign||!Campaign->GetCampaign()||!Targets.IsValidIndex(Index)||SelectedShips().IsEmpty()||Campaign->HasEnded()||!Campaign->IsNetworkSynchronized())return;
    TargetChanged(FString(),ESelectInfo::Direct);if(!Confirm->GetIsEnabled())return;
    const auto Command=MakeCommand(Targets[Index].Id);const auto Gate=Campaign->GetCampaign()->CanCommand(Command);
    if(!Gate){Status->SetText(FText::FromString(UTF8_TO_TCHAR(Gate.Message.c_str())));return;}
    const bool Accepted=Campaign->SubmitCommand(Command);if(Accepted)DismissTargetPicker();
    if(Shell)Shell->SetOrderFeedback(Accepted?TEXT("Befehl erteilt."):Campaign->GetLastError());Refresh();
}
void UPaxTacticalHudWidget::MoveToBattlePoint(int32 X,int32 Y)
{
    if(Order!=EPaxTacticalOrder::Move||!Campaign||!Campaign->GetCampaign()||!Shell)return;
    const auto* Battle=Campaign->GetCampaign()->FindBattle(Shell->GetSelectedBattleId());if(!Battle||!Battle->bActive)return;
    auto Command=MakeCommand(0);Command.Kind=EPaxCampaignCommandKind::BattleMove;Command.X=X;Command.Y=Y;
    if(Command.ShipIds.empty())return;const auto Gate=Campaign->GetCampaign()->CanCommand(Command);
    if(!Gate){Status->SetText(FText::FromString(UTF8_TO_TCHAR(Gate.Message.c_str())));return;}
    const bool Accepted=Campaign->SubmitCommand(Command);if(Accepted)DismissTargetPicker();
    Shell->SetOrderFeedback(Accepted?TEXT("Manöverziel erteilt."):Campaign->GetLastError());Refresh();
}
bool UPaxTacticalHudWidget::DismissTargetPicker()
{
    const bool Open=TargetPanel&&TargetPanel->GetVisibility()!=ESlateVisibility::Collapsed;
    if(TargetChoice)if(auto Combo=StaticCastSharedPtr<SComboBox<TSharedPtr<FString>>>(TargetChoice->GetCachedWidget()))Combo->SetIsOpen(false);
    Order=EPaxTacticalOrder::None;if(TargetPanel)TargetPanel->SetVisibility(ESlateVisibility::Collapsed);if(Radar)Radar->SetMovementTargeting(false);return Open;
}
bool UPaxTacticalHudWidget::IsPointerOverControls(const FVector2D& Point) const
{return IsVisible()&&((TargetChoice&&TargetChoice->IsOpen())||Over(RadarPanel,Point)||Over(CommandPanel,Point)||Over(TargetPanel,Point));}
void UPaxTacticalHudWidget::CollectVisibleHudBounds(TArray<FBox2D>& OutBounds) const
{
    if(!IsVisible()) {return;}
    for(const UWidget* Panel:{RadarPanel.Get(),CommandPanel.Get(),TargetPanel.Get()})
    {
        bool bDisplayed=Panel!=nullptr;
        for(const UWidget* Branch=Panel;bDisplayed&&Branch;Branch=Branch->GetParent())
        {bDisplayed=Branch->IsVisible()&&Branch->GetRenderOpacity()>0.f;}
        if(!bDisplayed) {continue;}
        const auto& Geometry=Panel->GetCachedGeometry();const FVector2D Extent=Geometry.GetLocalSize();
        if(Extent.X<=0.||Extent.Y<=0.) {continue;}
        FBox2D Bounds(ForceInit);
        for(const FVector2D Corner:{FVector2D::ZeroVector,FVector2D(Extent.X,0),Extent,FVector2D(0,Extent.Y)})
        {Bounds+=Geometry.LocalToAbsolute(Corner);}
        OutBounds.Add(Bounds);
    }
}
bool UPaxTacticalHudWidget::HasEditingInteraction() const
{return IsVisible()&&TargetPanel&&TargetPanel->GetVisibility()!=ESlateVisibility::Collapsed;}
bool UPaxTacticalHudWidget::HandleHotkey(const FKeyEvent& Event)
{
    if(!IsVisible()||!CommandPanel||!CommandPanel->IsVisible()||Event.IsRepeat()||Event.IsControlDown()||Event.IsAltDown()||Event.IsShiftDown())return false;
    const FKey Key=Event.GetKey();FName Name;
    if(Key==EKeys::M)Name=TEXT("DockMove");else if(Key==EKeys::A)Name=TEXT("DockAttack");else if(Key==EKeys::C)Name=TEXT("DockColonize");
    else if(Key==EKeys::O)Name=TEXT("DockOrbit");else if(Key==EKeys::E)Name=TEXT("DockEscort");else if(Key==EKeys::B)Name=TEXT("DockYard");
    if(auto* Card=Cards.FindRef(Name).Get())if(Card->GetIsEnabled()){Activate(Card);return true;}return false;
}

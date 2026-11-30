#include "PaxSectorSurvivalWidget.h"
#include "PaxHullPanel.h"
#include "PaxSurvivalDangerFeedback.h"
#include "PaxSectorSurvivalPlayerController.h"
#include "PaxSectorSurvivalGameState.h"
#include "PaxShellActionButton.h"
#include "PaxUiTheme.h"
#include "PaxUiGlyph.h"
#include "PaxPlayerProfileSubsystem.h"
#include "PaxSurvivalCatalogPresentation.h"
#include "PaxCampaignSubsystem.h"
#include "PaxLocalCoopSubsystem.h"
#include "PaxGamepadSubsystem.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "FPaxSectorSurvival.h"
#include "Blueprint/WidgetTree.h"
#include "Blueprint/WidgetLayoutLibrary.h"
#include "Components/Border.h"
#include "Components/ButtonSlot.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/Overlay.h"
#include "Components/OverlaySlot.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Components/SizeBox.h"
#include "Components/ScrollBox.h"
#include "Components/ProgressBar.h"
#include "Components/TextBlock.h"
#include "Kismet/GameplayStatics.h"
#include "InputCoreTypes.h"
#include "Rendering/DrawElements.h"

namespace
{
FString Label(const char* Value) {return UTF8_TO_TCHAR(Value);}
void Set(UTextBlock* Widget,const FString& Value)
{
    if(Widget&&Widget->GetText().ToString()!=Value)Widget->SetText(FText::FromString(Value));
}
void Show(UWidget* Widget,ESlateVisibility Visibility)
{
    if(Widget&&Widget->GetVisibility()!=Visibility)Widget->SetVisibility(Visibility);
}
void Enable(UWidget* Widget,bool bEnabled)
{
    if(Widget&&Widget->GetIsEnabled()!=bEnabled)Widget->SetIsEnabled(bEnabled);
}
int32 SecondsRemaining(const APaxSectorSurvivalGameState& State)
{
    constexpr int32 Rate=FPaxSectorSurvival::TicksPerSecond;
    return (State.PhaseTicksRemaining+Rate-1)/Rate;
}
FString WeaponName(int32 Id)
{
    const auto* Definition=FPaxSurvivalCatalog::Weapon(Id);
    return Definition?Label(Definition->Name):TEXT("Leer");
}
FString InputHelp()
{
#if PLATFORM_ANDROID
    return TEXT("Links ziehen bewegen · rechts ziehen zielen · Fähigkeit mit LB auslösen");
#else
    return TEXT("WASD / linker Stick bewegen · Maus / rechter Stick zielen · Q / LB Fähigkeit · Esc Menü");
#endif
}
}
UTextBlock* UPaxSectorSurvivalWidget::Text(const FString& Value,int32 Size)
{
    auto* Result=WidgetTree->ConstructWidget<UTextBlock>();
    FPaxUiTheme::ApplyText(Result,Size);
    Result->SetText(FText::FromString(Value));
    Result->SetAutoWrapText(true);
    return Result;
}
UPaxShellActionButton* UPaxSectorSurvivalWidget::Button(const FString& Caption,FName Action,int32 Id,UTextBlock*& OutLabel)
{
    auto* Result=WidgetTree->ConstructWidget<UPaxShellActionButton>();
    Result->InitializeAction(Action,Id);
    Result->Activated.BindUObject(this,&ThisClass::Activate);
    FPaxUiTheme::ApplyButton(Result,FPaxUiTheme::ToneForAction(Action));
    OutLabel=Text(Caption,14);
    Result->AddChild(OutLabel);
    if(auto* Content=Cast<UButtonSlot>(OutLabel->Slot))
    {Content->SetHorizontalAlignment(HAlign_Fill);Content->SetPadding(FMargin(10,8));}
    OutLabel->SetJustification(ETextJustify::Left);
    return Result;
}
UPaxUiGlyph* UPaxSectorSurvivalWidget::Glyph(EPaxUiGlyph Kind,const FLinearColor& Color)
{
    auto* Result=WidgetTree->ConstructWidget<UPaxUiGlyph>();
    Result->SetGlyph(Kind);Result->SetTint(Color);Result->SetVisibility(ESlateVisibility::HitTestInvisible);
    return Result;
}
TSharedRef<SWidget> UPaxSectorSurvivalWidget::RebuildWidget()
{
    if(!WidgetTree) WidgetTree=NewObject<UWidgetTree>(this,TEXT("SurvivalWidgetTree"));
    if(!WidgetTree->RootWidget)
    {
        auto* Root=WidgetTree->ConstructWidget<UOverlay>();
        WidgetTree->RootWidget=Root;
        auto* TouchSurface=WidgetTree->ConstructWidget<UPaxHullPanel>();
        TouchSurface->SetBrushColor(FLinearColor::Transparent);
        auto* TouchSlot=Root->AddChildToOverlay(TouchSurface);
        TouchSlot->SetHorizontalAlignment(HAlign_Fill);TouchSlot->SetVerticalAlignment(VAlign_Fill);
        auto* PilotMarkers=WidgetTree->ConstructWidget<UCanvasPanel>();
        PilotMarkers->SetVisibility(ESlateVisibility::HitTestInvisible);
        auto* PilotMarkerLayer=Root->AddChildToOverlay(PilotMarkers);
        PilotMarkerLayer->SetHorizontalAlignment(HAlign_Fill);PilotMarkerLayer->SetVerticalAlignment(VAlign_Fill);
        FirstPilotMarker=Text(TEXT("P1"),16);FirstPilotMarker->SetColorAndOpacity(FPaxUiTheme::Cyan());
        SecondPilotMarker=Text(TEXT("P2"),16);SecondPilotMarker->SetColorAndOpacity(FPaxUiTheme::Amber());
        for(auto* Marker:{FirstPilotMarker.Get(),SecondPilotMarker.Get()})
        {
            Marker->SetVisibility(ESlateVisibility::Collapsed);
            Marker->SetShadowColorAndOpacity(FLinearColor::Black);Marker->SetShadowOffset(FVector2D(1,1));
            auto* MarkerSlot=PilotMarkers->AddChildToCanvas(Marker);
            MarkerSlot->SetAutoSize(true);MarkerSlot->SetAlignment(FVector2D(.5,1.));
        }
        auto* TopFrame=WidgetTree->ConstructWidget<UPaxHullPanel>();
        FPaxUiTheme::ApplyPanel(TopFrame);
        TopFrame->SetPadding(FMargin(12,8));
        auto* TopSlot=Root->AddChildToOverlay(TopFrame);
        TopSlot->SetHorizontalAlignment(HAlign_Left);TopSlot->SetVerticalAlignment(VAlign_Top);TopSlot->SetPadding(FMargin(12));
        auto* Top=WidgetTree->ConstructWidget<UHorizontalBox>();TopFrame->SetContent(Top);
        auto* Readout=WidgetTree->ConstructWidget<UVerticalBox>();
        Top->AddChildToHorizontalBox(Readout)->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
        auto* PhaseHeading=WidgetTree->ConstructWidget<UHorizontalBox>();Readout->AddChildToVerticalBox(PhaseHeading);
        PhaseHeading->AddChildToHorizontalBox(Glyph(EPaxUiGlyph::Battle,FPaxUiTheme::Violet()))->SetPadding(FMargin(0,0,8,0));
        PhaseLabel=Text(TEXT("SECTOR SURVIVAL"),18);PhaseLabel->SetAutoWrapText(false);
        FPaxUiTheme::ApplyText(PhaseLabel,18,false,true);
        PhaseHeading->AddChildToHorizontalBox(PhaseLabel)->SetVerticalAlignment(VAlign_Center);
        TimerLabel=WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(),TEXT("SurvivalWaveClock"));
        FPaxUiTheme::ApplyText(TimerLabel,16);TimerLabel->SetColorAndOpacity(FPaxUiTheme::Amber());
        TimerLabel->SetFont(FPaxUiTheme::NumberFont(16));TimerLabel->SetAutoWrapText(false);
        PhaseHeading->AddChildToHorizontalBox(TimerLabel)->SetPadding(FMargin(14,0,0,0));
        VitalsLabel=Text(TEXT(""),14);Readout->AddChildToVerticalBox(VitalsLabel);
        VitalsRow=WidgetTree->ConstructWidget<UHorizontalBox>();Readout->AddChildToVerticalBox(VitalsRow)->SetPadding(FMargin(0,5,0,0));
        const auto Meter=[&](EPaxUiGlyph Kind,EPaxUiMetric Metric,FName Name,TObjectPtr<UTextBlock>& Value,TObjectPtr<UProgressBar>& Bar)
        {
            auto* Instrument=WidgetTree->ConstructWidget<UVerticalBox>();
            VitalsRow->AddChildToHorizontalBox(Instrument)->SetPadding(FMargin(0,0,12,0));
            auto* Title=WidgetTree->ConstructWidget<UHorizontalBox>();Instrument->AddChildToVerticalBox(Title);
            auto* Icon=Glyph(Kind,FPaxUiTheme::MetricColor(Metric));
            if(Metric==EPaxUiMetric::Health)HealthGlyph=Icon;
            Title->AddChildToHorizontalBox(Icon)->SetPadding(FMargin(0,0,5,0));
            Value=WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(),Name);
            FPaxUiTheme::ApplyMetric(Value,Metric,13);
            Title->AddChildToHorizontalBox(Value)->SetVerticalAlignment(VAlign_Center);
            Bar=WidgetTree->ConstructWidget<UProgressBar>();FPaxUiTheme::ApplyProgress(Bar,Metric);
            auto* BarSize=WidgetTree->ConstructWidget<USizeBox>();BarSize->SetHeightOverride(8.f);BarSize->SetMinDesiredWidth(96.f);
            BarSize->SetContent(Bar);Instrument->AddChildToVerticalBox(BarSize)->SetPadding(FMargin(0,2,0,0));
        };
        Meter(EPaxUiGlyph::Health,EPaxUiMetric::Health,TEXT("SurvivalHealthValue"),HealthValue,HealthBar);
        Meter(EPaxUiGlyph::Shield,EPaxUiMetric::Shield,TEXT("SurvivalShieldValue"),ShieldValue,ShieldBar);
        Meter(EPaxUiGlyph::Experience,EPaxUiMetric::Experience,TEXT("SurvivalExperienceValue"),ExperienceValue,ExperienceBar);
        FirstPilotStatus=Text(TEXT(""),14);FirstPilotStatus->SetColorAndOpacity(FPaxUiTheme::Cyan());
        SecondPilotStatus=Text(TEXT(""),14);SecondPilotStatus->SetColorAndOpacity(FPaxUiTheme::Amber());
        for(auto* Pilot:{FirstPilotStatus.Get(),SecondPilotStatus.Get()})
        {Pilot->SetVisibility(ESlateVisibility::Collapsed);Readout->AddChildToVerticalBox(Pilot);}
        auto* CommandFrame=WidgetTree->ConstructWidget<UPaxHullPanel>();FPaxUiTheme::ApplyPanel(CommandFrame);
        CommandFrame->SetPadding(FMargin(10,8));
        auto* CommandAnchor=Root->AddChildToOverlay(CommandFrame);CommandAnchor->SetHorizontalAlignment(HAlign_Right);
        CommandAnchor->SetVerticalAlignment(VAlign_Top);CommandAnchor->SetPadding(FMargin(12));
        auto* Commands=WidgetTree->ConstructWidget<UHorizontalBox>();CommandFrame->SetContent(Commands);
        auto* Budget=WidgetTree->ConstructWidget<UVerticalBox>();
        auto* BudgetSlot=Commands->AddChildToHorizontalBox(Budget);BudgetSlot->SetPadding(FMargin(0,0,9,0));
        BudgetSlot->SetVerticalAlignment(VAlign_Center);
        auto* BudgetRow=WidgetTree->ConstructWidget<UHorizontalBox>();Budget->AddChildToVerticalBox(BudgetRow);
        BudgetRow->AddChildToHorizontalBox(Glyph(EPaxUiGlyph::Alloys,FPaxUiTheme::Amber()))->SetPadding(FMargin(0,0,6,0));
        EconomyLabel=Text(TEXT(""),15);
        EconomyLabel->SetFont(FPaxUiTheme::NumberFont(15));EconomyLabel->SetColorAndOpacity(FPaxUiTheme::Amber());
        EconomyLabel->SetAutoWrapText(false);
        BudgetRow->AddChildToHorizontalBox(EconomyLabel)->SetVerticalAlignment(VAlign_Center);
        KillsLabel=Text(TEXT(""),12);FPaxUiTheme::ApplyText(KillsLabel,12,true);
        Budget->AddChildToVerticalBox(KillsLabel)->SetPadding(FMargin(0,2,0,0));
        UTextBlock* ReturnLabel=nullptr;
        AbilityButton=Button(TEXT("FÄHIGKEIT · Q / LB"),TEXT("Ability"),0,AbilityLabel);
        AbilityButton->RemoveChild(AbilityLabel);
        auto* AbilityContent=WidgetTree->ConstructWidget<UVerticalBox>();AbilityButton->SetContent(AbilityContent);
        AbilityLabel->SetJustification(ETextJustify::Center);AbilityLabel->SetAutoWrapText(false);
        AbilityContent->AddChildToVerticalBox(AbilityLabel);
        AbilityCooldownBar=WidgetTree->ConstructWidget<UProgressBar>();
        FPaxUiTheme::ApplyProgress(AbilityCooldownBar,EPaxUiMetric::Shield);
        auto* AbilityMeter=WidgetTree->ConstructWidget<USizeBox>();AbilityMeter->SetHeightOverride(4.f);AbilityMeter->SetMinDesiredWidth(112.f);
        AbilityMeter->SetContent(AbilityCooldownBar);
        AbilityContent->AddChildToVerticalBox(AbilityMeter)->SetPadding(FMargin(4,4,4,0));
        auto* AbilitySize=WidgetTree->ConstructWidget<USizeBox>();AbilitySize->SetMinDesiredWidth(156.f);AbilitySize->SetContent(AbilityButton);
        auto* AbilitySlot=Commands->AddChildToHorizontalBox(AbilitySize);AbilitySlot->SetPadding(FMargin(0,0,4,0));AbilitySlot->SetVerticalAlignment(VAlign_Center);
        PauseButton=Button(TEXT("Pause"),TEXT("Pause"),0,PauseLabel);
        auto* PauseLayout=Commands->AddChildToHorizontalBox(PauseButton);PauseLayout->SetPadding(FMargin(0,0,4,0));PauseLayout->SetVerticalAlignment(VAlign_Center);
        auto* ReturnLayout=Commands->AddChildToHorizontalBox(Button(TEXT("Menü"),TEXT("Menu"),0,ReturnLabel));ReturnLayout->SetVerticalAlignment(VAlign_Center);

        PhasePanel=WidgetTree->ConstructWidget<UPaxHullPanel>();
        FPaxUiTheme::ApplyPanel(PhasePanel,true);PhasePanel->SetPadding(FMargin(16,12));
        PhasePanel->SetVisibility(ESlateVisibility::Collapsed);
        auto* Center=Root->AddChildToOverlay(PhasePanel);
        Center->SetHorizontalAlignment(HAlign_Center);Center->SetVerticalAlignment(VAlign_Center);
        Center->SetPadding(FMargin(16,74,16,66));
        PhaseSize=WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass(),TEXT("SurvivalPhaseSize"));
        PhaseSize->SetWidthOverride(660);PhaseSize->SetMaxDesiredHeight(450);PhasePanel->SetContent(PhaseSize);
        auto* Body=WidgetTree->ConstructWidget<UVerticalBox>();PhaseSize->SetContent(Body);
        PanelTitle=Text(TEXT(""),22);FPaxUiTheme::ApplyText(PanelTitle,22,false,true);Body->AddChildToVerticalBox(PanelTitle);
        PanelDetail=Text(TEXT(""),13);FPaxUiTheme::ApplyText(PanelDetail,13,true);Body->AddChildToVerticalBox(PanelDetail)->SetPadding(FMargin(0,4));
        TeamLabel=Text(TEXT(""),13);Body->AddChildToVerticalBox(TeamLabel)->SetPadding(FMargin(0,4));
        auto* ShopSeats=WidgetTree->ConstructWidget<UHorizontalBox>();Body->AddChildToVerticalBox(ShopSeats);
        UTextBlock* SeatLabel=nullptr;
        FirstShopSeat=Button(TEXT("Pilot 1"),TEXT("ShopSeat"),1,SeatLabel);
        SecondShopSeat=Button(TEXT("Pilot 2"),TEXT("ShopSeat"),2,SeatLabel);
        ShopSeats->AddChildToHorizontalBox(FirstShopSeat)->SetPadding(FMargin(0,0,6,0));
        ShopSeats->AddChildToHorizontalBox(SecondShopSeat)->SetPadding(FMargin(0,0,12,0));
        FirstShopSeat->SetVisibility(ESlateVisibility::Collapsed);SecondShopSeat->SetVisibility(ESlateVisibility::Collapsed);
        ShopSeatCaption=Text(TEXT(""),14);ShopSeatCaption->SetColorAndOpacity(FPaxUiTheme::Amber());ShopSeatCaption->SetVisibility(ESlateVisibility::Collapsed);
        ShopSeats->AddChildToHorizontalBox(ShopSeatCaption)->SetVerticalAlignment(VAlign_Center);
        auto* MidPanel=WidgetTree->ConstructWidget<UOverlay>();
        Body->AddChildToVerticalBox(MidPanel)->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
        OffersScroll=WidgetTree->ConstructWidget<UScrollBox>();BuildScroll=WidgetTree->ConstructWidget<UScrollBox>();
        for(auto* Scroll:{OffersScroll.Get(),BuildScroll.Get()})
        {
            Scroll->SetAllowOverscroll(false);
            Scroll->SetAnimateWheelScrolling(FPaxUiTheme::MotionEnabled());
            Scroll->SetScrollWhenFocusChanges(EScrollWhenFocusChanges::InstantScroll);
            auto* ScrollAnchor=MidPanel->AddChildToOverlay(Scroll);
            ScrollAnchor->SetHorizontalAlignment(HAlign_Fill);ScrollAnchor->SetVerticalAlignment(VAlign_Fill);
            Scroll->SetVisibility(ESlateVisibility::Collapsed);
        }
        auto* OffersBody=WidgetTree->ConstructWidget<UVerticalBox>();OffersScroll->AddChild(OffersBody);
        auto* BuildBody=WidgetTree->ConstructWidget<UVerticalBox>();BuildScroll->AddChild(BuildBody);
        BuildPilot=Text(TEXT(""),14);BuildPilot->SetColorAndOpacity(FPaxUiTheme::Cyan());
        BuildBody->AddChildToVerticalBox(BuildPilot)->SetPadding(FMargin(0,4,0,8));
        BuildWeapons=WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(),TEXT("SurvivalBuildWeapons"));
        FPaxUiTheme::ApplyText(BuildWeapons,14);BuildWeapons->SetAutoWrapText(true);
        BuildBody->AddChildToVerticalBox(BuildWeapons)->SetPadding(FMargin(0,0,0,12));
        BuildDetails=Text(TEXT(""),14);BuildDetails->SetColorAndOpacity(FPaxUiTheme::Violet());
        BuildBody->AddChildToVerticalBox(BuildDetails);
        for(int32 I=0;I<6;++I)
        {
            UTextBlock* OfferText=nullptr;
            auto* Offer=Button(TEXT(""),TEXT("Buy"),0,OfferText);
            Offer->RemoveChild(OfferText);
            auto* OfferRow=WidgetTree->ConstructWidget<UHorizontalBox>();Offer->SetContent(OfferRow);
            if(auto* OfferContent=Cast<UButtonSlot>(OfferRow->Slot))
            {OfferContent->SetHorizontalAlignment(HAlign_Fill);OfferContent->SetPadding(FMargin(10,6));}
            auto* Type=Glyph(EPaxUiGlyph::Work,FPaxUiTheme::Violet());OfferGlyphs.Add(Type);
            auto* TypeSlot=OfferRow->AddChildToHorizontalBox(Type);TypeSlot->SetPadding(FMargin(0,1,9,0));TypeSlot->SetVerticalAlignment(VAlign_Top);
            auto* OfferCopy=WidgetTree->ConstructWidget<UVerticalBox>();
            OfferRow->AddChildToHorizontalBox(OfferCopy)->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
            FPaxUiTheme::ApplyText(OfferText,14,false,true);OfferCopy->AddChildToVerticalBox(OfferText);
            auto* Effect=Text(TEXT(""),12);FPaxUiTheme::ApplyText(Effect,12,true);OfferEffects.Add(Effect);
            OfferCopy->AddChildToVerticalBox(Effect);
            auto* Price=Text(TEXT(""),14);Price->SetFont(FPaxUiTheme::NumberFont(14));
            Price->SetColorAndOpacity(FPaxUiTheme::Amber());Price->SetAutoWrapText(false);OfferPrices.Add(Price);
            auto* PriceSlot=OfferRow->AddChildToHorizontalBox(Price);PriceSlot->SetPadding(FMargin(12,1,0,0));PriceSlot->SetVerticalAlignment(VAlign_Top);
            OfferButtons.Add(Offer);OfferLabels.Add(OfferText);
            auto* Row=OffersBody->AddChildToVerticalBox(Offer);Row->SetPadding(FMargin(0,3));
        }
        auto* Actions=WidgetTree->ConstructWidget<UHorizontalBox>();Body->AddChildToVerticalBox(Actions)->SetPadding(FMargin(0,8,0,0));
        RerollButton=Button(TEXT("Neue Angebote"),TEXT("Reroll"),0,RerollLabel);
        Actions->AddChildToHorizontalBox(RerollButton)->SetPadding(FMargin(0,0,12,0));
        BuildButton=Button(TEXT("Build ansehen"),TEXT("Build"),0,BuildLabel);
        Actions->AddChildToHorizontalBox(BuildButton)->SetPadding(FMargin(0,0,12,0));
        ReadyButton=Button(TEXT("Bereit"),TEXT("Ready"),0,ReadyLabel);
        Actions->AddChildToHorizontalBox(ReadyButton)->SetSize(FSlateChildSize(ESlateSizeRule::Fill));

        auto* BottomFrame=WidgetTree->ConstructWidget<UPaxHullPanel>();FPaxUiTheme::ApplyPanel(BottomFrame);
        BottomFrame->SetPadding(FMargin(10,6));
        auto* BottomSlot=Root->AddChildToOverlay(BottomFrame);BottomSlot->SetHorizontalAlignment(HAlign_Center);BottomSlot->SetVerticalAlignment(VAlign_Bottom);BottomSlot->SetPadding(FMargin(12));
        auto* Bottom=WidgetTree->ConstructWidget<UVerticalBox>();BottomFrame->SetContent(Bottom);
        FeedbackLabel=Text(InputHelp(),12);FPaxUiTheme::ApplyText(FeedbackLabel,12,true);
        Bottom->AddChildToVerticalBox(FeedbackLabel);
        auto* Loadout=WidgetTree->ConstructWidget<UHorizontalBox>();Bottom->AddChildToVerticalBox(Loadout);
        for(int32 I=0;I<6;++I)
        {
            UTextBlock* WeaponText=nullptr;
            auto* Weapon=Button(FString::Printf(TEXT("%d · —"),I+1),TEXT("Sell"),I,WeaponText);
            Weapon->RemoveChild(WeaponText);
            auto* WeaponReadout=WidgetTree->ConstructWidget<UVerticalBox>();Weapon->SetContent(WeaponReadout);
            if(auto* WeaponContent=Cast<UButtonSlot>(WeaponReadout->Slot))
            {WeaponContent->SetHorizontalAlignment(HAlign_Fill);WeaponContent->SetPadding(FMargin(6,5));}
            auto* Rank=Text(TEXT(""),12);FPaxUiTheme::ApplyText(Rank,12,true);
            for(auto* Line:{WeaponText,Rank})
            {
                Line->SetAutoWrapText(false);Line->SetTextOverflowPolicy(ETextOverflowPolicy::Ellipsis);
                Line->SetClipping(EWidgetClipping::ClipToBounds);WeaponReadout->AddChildToVerticalBox(Line);
            }
            WeaponButtons.Add(Weapon);WeaponLabels.Add(WeaponText);
            WeaponRanks.Add(Rank);
            auto* Cell=WidgetTree->ConstructWidget<USizeBox>();Cell->SetWidthOverride(112.f);
            Cell->SetMinDesiredHeight(34.f);Cell->SetClipping(EWidgetClipping::ClipToBounds);Cell->SetContent(Weapon);WeaponSizes.Add(Cell);
            auto* CellSlot=Loadout->AddChildToHorizontalBox(Cell);CellSlot->SetPadding(FMargin(2,3));
        }
        // Retained local pause menu, above the HUD/shop. Only confirmation travels.
        MenuLayer=WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(),TEXT("SurvivalMenuLayer"));
        MenuLayer->SetBrushColor(FPaxUiTheme::Ink().CopyWithNewOpacity(.86f));
        auto* LayerSlot=Root->AddChildToOverlay(MenuLayer);LayerSlot->SetHorizontalAlignment(HAlign_Fill);LayerSlot->SetVerticalAlignment(VAlign_Fill);
        MenuLayer->SetHorizontalAlignment(HAlign_Center);MenuLayer->SetVerticalAlignment(VAlign_Center);MenuLayer->SetPadding(FMargin(24));
        MenuSize=WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass(),TEXT("SurvivalPauseSize"));
        MenuSize->SetWidthOverride(440.f);MenuLayer->SetContent(MenuSize);
        MenuPanel=WidgetTree->ConstructWidget<UPaxHullPanel>(UPaxHullPanel::StaticClass(),TEXT("SurvivalPauseMenu"));
        FPaxUiTheme::ApplyPanel(MenuPanel);MenuPanel->SetPadding(FMargin(22,18));MenuSize->SetContent(MenuPanel);
        auto* MenuBody=WidgetTree->ConstructWidget<UVerticalBox>();MenuPanel->SetContent(MenuBody);
        auto* MenuHeading=WidgetTree->ConstructWidget<UHorizontalBox>();MenuBody->AddChildToVerticalBox(MenuHeading);
        MenuHeading->AddChildToHorizontalBox(Glyph(EPaxUiGlyph::Pause,FPaxUiTheme::Violet()))->SetPadding(FMargin(0,0,10,0));
        MenuTitle=WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(),TEXT("SurvivalPauseTitle"));
        FPaxUiTheme::ApplyText(MenuTitle,22,false,true);
        MenuTitle->SetAutoWrapText(false);MenuTitle->SetClipping(EWidgetClipping::ClipToBounds);
        MenuTitle->SetTextOverflowPolicy(ETextOverflowPolicy::Ellipsis);
        auto* MenuTitleSlot=MenuHeading->AddChildToHorizontalBox(MenuTitle);
        MenuTitleSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));MenuTitleSlot->SetVerticalAlignment(VAlign_Center);
        MenuDetail=Text(TEXT(""),14);MenuBody->AddChildToVerticalBox(MenuDetail)->SetPadding(FMargin(0,10,0,16));
        UTextBlock* Caption=nullptr;
        MenuContinue=Button(TEXT("Fortsetzen"),TEXT("MenuContinue"),0,Caption);
        MenuBody->AddChildToVerticalBox(MenuContinue)->SetPadding(FMargin(0,3));
        MenuLeave=Button(TEXT("Zum Hauptmenü …"),TEXT("MenuLeave"),0,Caption);
        MenuBody->AddChildToVerticalBox(MenuLeave)->SetPadding(FMargin(0,3));
        MenuCancel=Button(TEXT("Im Sektor bleiben"),TEXT("MenuCancelLeave"),0,Caption);
        MenuBody->AddChildToVerticalBox(MenuCancel)->SetPadding(FMargin(0,3));
        MenuConfirm=Button(TEXT("Lauf verlassen"),TEXT("MenuLeaveConfirm"),0,Caption);
        FPaxUiTheme::ApplyButton(MenuConfirm,EPaxUiTone::Danger);
        MenuBody->AddChildToVerticalBox(MenuConfirm)->SetPadding(FMargin(0,3));
        RefreshMenu();
    }
    SetIsFocusable(true);
    return Super::RebuildWidget();
}
void UPaxSectorSurvivalWidget::InitWithController(APaxSectorSurvivalPlayerController* Controller)
{
    OwnerController=Controller;
    if(auto* Instance=GetGameInstance())if(auto* Coop=Instance->GetSubsystem<UPaxLocalCoopSubsystem>())
        SeatHandle=Coop->OnActiveMenuSeatChanged.AddUObject(this,&ThisClass::RefreshView);
    BindSnapshot();
    RefreshView();
}
void UPaxSectorSurvivalWidget::NativeDestruct()
{
    ResetTouchInput();
    if(auto* Previous=SnapshotSource.Get())Previous->OnSnapshotChanged.Remove(SnapshotHandle);
    if(auto* Instance=GetGameInstance())if(auto* Coop=Instance->GetSubsystem<UPaxLocalCoopSubsystem>())
        Coop->OnActiveMenuSeatChanged.Remove(SeatHandle);
    SnapshotSource.Reset();
    SnapshotHandle.Reset();SeatHandle.Reset();
    Super::NativeDestruct();
}
void UPaxSectorSurvivalWidget::BindSnapshot()
{
    const auto* World=OwnerController?OwnerController->GetWorld():nullptr;
    auto* State=World?World->GetGameState<APaxSectorSurvivalGameState>():nullptr;
    if(State==SnapshotSource.Get())return;
    if(auto* Previous=SnapshotSource.Get())Previous->OnSnapshotChanged.Remove(SnapshotHandle);
    SnapshotSource=State;
    if(State)SnapshotHandle=State->OnSnapshotChanged.AddUObject(this,&ThisClass::SnapshotChanged);
    LastView.Reset();LastOfferView.Reset();LastBuildView.Reset();
    SnapshotChanged();
}
void UPaxSectorSurvivalWidget::SnapshotChanged()
{
    bViewDirty=true;
    if((MovePointer!=INDEX_NONE||AimPointer!=INDEX_NONE)&&!CanTouchSteer())ResetTouchInput();
}
APaxSectorSurvivalPlayerController* UPaxSectorSurvivalWidget::GetShopController() const
{
    const auto* State=OwnerController?OwnerController->GetSurvivalState():nullptr;
    if(State&&State->bLocalCoop&&State->Phase==EPaxSurvivalNetPhase::Shop)
        if(auto* Instance=GetGameInstance())if(auto* Coop=Instance->GetSubsystem<UPaxLocalCoopSubsystem>())
            if(auto* Seat=Coop->GetSeatController(Coop->GetActiveMenuSeat()))return Seat;
    return OwnerController.Get();
}
void UPaxSectorSurvivalWidget::NativeTick(const FGeometry& Geometry,float DeltaTime)
{
    Super::NativeTick(Geometry,DeltaTime);
    BindSnapshot();
    if(const auto* State=SnapshotSource.Get();State&&State->bLocalCoop)
    {
        const auto* Pads=GetGameInstance()?GetGameInstance()->GetSubsystem<UPaxGamepadSubsystem>():nullptr;
        const int32 Mask=Pads?(int32(Pads->GetSeatInput(1).bConnected)|int32(Pads->GetSeatInput(2).bConnected)*2):0;
        int32 ActiveSeat=1;
        if(auto* Instance=GetGameInstance())
            if(auto* Coop=Instance->GetSubsystem<UPaxLocalCoopSubsystem>())ActiveSeat=FMath::Clamp(Coop->GetActiveMenuSeat(),1,2);
        if(Mask!=ConnectedPadMask||ActiveSeat!=ActiveAbilitySeat)
        {ConnectedPadMask=Mask;ActiveAbilitySeat=ActiveSeat;bViewDirty=true;}
    }
    if(bViewDirty)RefreshView();
    UpdateCoopPilotMarkers();
    UpdateMotion(DeltaTime);
    const FVector2D Size=Geometry.GetLocalSize();
    if(PhaseSize&&Size!=LastLayoutSize)
    {
        LastLayoutSize=Size;
        const float CardWidth=FMath::Clamp(float(Size.X)-64.f,240.f,668.f);
        PhaseSize->SetWidthOverride(CardWidth);
        PhaseSize->SetMaxDesiredHeight(FMath::Clamp(float(Size.Y)-158.f,160.f,494.f));
        MenuSize->SetWidthOverride(FMath::Clamp(float(Size.X)-48.f,1.f,440.f));
        for(const auto& Cell:WeaponSizes)Cell->SetWidthOverride(FMath::Clamp((float(Size.X)-68.f)/6.f,50.f,124.f));
    }
}
bool UPaxSectorSurvivalWidget::RefreshStamp(const APaxSectorSurvivalGameState& State,const APaxSectorSurvivalPlayerController& ShopController)
{
    const int64 Header[]={static_cast<int64>(State.Phase),State.bLobby,State.bLocalCoop,State.bSoloPaused,ActiveAbilitySeat,
        State.RunGeneration,State.Wave,SecondsRemaining(State),State.CompletedWaves,ConnectedPadMask,
        OwnerController->GetLocalSurvivalPlayerId(),ShopController.GetLocalSurvivalPlayerId(),
        OwnerController->CanSubmitAction(),ShopController.CanSubmitAction(),bBuildView,bMenuOpen,bConfirmLeave,bMenuClosing};
    FViewStamp Next;Next.Append(Header,UE_ARRAY_COUNT(Header));
    for(const auto& Pilot:State.Players)
    {
        const int64 Vitals[]={Pilot.Id,Pilot.ArchetypeId,Pilot.Health,Pilot.MaxHealth,Pilot.Shield,Pilot.MaxShield,Pilot.XP,
            Pilot.Level,Pilot.Currency,Pilot.Kills,Pilot.bReady,Pilot.bConnected,Pilot.bWaitingToJoin,Pilot.bDowned,
            Pilot.AbilityCooldownTicks,Pilot.ShopRevision,GetTypeHash(Pilot.Name)};
        Next.Append(Vitals,UE_ARRAY_COUNT(Vitals));
    }
    const auto* Own=State.FindPlayer(ShopController.GetLocalSurvivalPlayerId());
    if(Own)
    {
        Next.Add(Own->Weapons.Num());
        for(const auto& Weapon:Own->Weapons){Next.Add(Weapon.WeaponId);Next.Add(Weapon.Tier);Next.Add(Weapon.SellPrice);}
        if(bBuildView){Next.Add(Own->Items.Num());for(int32 Item:Own->Items)Next.Add(Item);}
        Next.Add(Own->RerollPrice);
    }
    if(State.Phase==EPaxSurvivalNetPhase::Shop)
        for(const auto& Offer:State.Shop)if(Own&&Offer.PlayerId==Own->Id)
        {
            const int64 OfferValues[]={Offer.Id,Offer.DefinitionId,Offer.Kind,Offer.Tier,Offer.Price,Offer.bSold};
            Next.Append(OfferValues,UE_ARRAY_COUNT(OfferValues));
        }
    if(auto* Instance=GetGameInstance())
    {
        if(State.bLobby&&State.bLocalCoop)
            if(const auto* Coop=Instance->GetSubsystem<UPaxLocalCoopSubsystem>())Next.Add(GetTypeHash(Coop->GetLastError()));
        if(State.Phase==EPaxSurvivalNetPhase::Victory||State.Phase==EPaxSurvivalNetPhase::Defeat)
            if(const auto* Profile=Instance->GetSubsystem<UPaxPlayerProfileSubsystem>())Next.Add(GetTypeHash(Profile->GetProfileError()));
    }
    const auto& Error=ShopController.GetLastSurvivalError();
    if(Next==LastView&&Error==LastActionError)return false;
    LastView=MoveTemp(Next);LastActionError=Error;
    return true;
}
void UPaxSectorSurvivalWidget::UpdateMotion(float DeltaTime)
{
    if(!PhasePanel||!MenuPanel)return;
    if(PhaseFadeAge>=.16f&&MenuFadeAge>=.16f&&HealthBar->GetPercent()==HealthTarget
        &&ShieldBar->GetPercent()==ShieldTarget&&ExperienceBar->GetPercent()==ExperienceTarget)return;
    const bool bAnimate=FPaxUiTheme::MotionEnabled();
    const float Delta=FMath::Clamp(DeltaTime,0.f,.1f);
    const auto Fade=[bAnimate,Delta](UWidget* Panel,float& Age)
    {
        if(Age>=.16f)return;
        Age=bAnimate?FMath::Min(.16f,Age+Delta):.16f;
        Panel->SetRenderOpacity(FMath::InterpEaseOut(.45f,1.f,Age/.16f,2.f));
    };
    Fade(PhasePanel,PhaseFadeAge);Fade(MenuPanel,MenuFadeAge);
    const auto Meter=[bAnimate,Delta](UProgressBar* Bar,float Target)
    {
        const float Current=Bar->GetPercent();
        if(Current==Target)return;
        const float Fill=bAnimate?FMath::FInterpTo(Current,Target,Delta,16.f):Target;
        Bar->SetPercent(FMath::IsNearlyEqual(Fill,Target,.002f)?Target:Fill);
    };
    Meter(HealthBar,HealthTarget);Meter(ShieldBar,ShieldTarget);Meter(ExperienceBar,ExperienceTarget);
}
void UPaxSectorSurvivalWidget::UpdateCoopPilotMarkers()
{
    if(!FirstPilotMarker||!SecondPilotMarker)return;
    const auto* State=OwnerController?OwnerController->GetSurvivalState():nullptr;
    const bool bShow=State&&State->bLocalCoop&&State->Phase==EPaxSurvivalNetPhase::Wave&&!bMenuOpen;
    const auto* Coop=bShow&&GetGameInstance()?GetGameInstance()->GetSubsystem<UPaxLocalCoopSubsystem>():nullptr;
    FVector2D Positions[2];
    bool Visible[2]={false,false};
    if(Coop)
        for(int32 Index=0;Index<2;++Index)
        {
            const auto* Seat=Coop->GetSeatController(Index+1);
            const auto* Pilot=Seat?State->FindPlayer(Seat->GetLocalSurvivalPlayerId()):nullptr;
            const auto* Ship=Seat?Seat->GetPawn().Get():nullptr;
            if(Pilot&&Ship&&Pilot->bConnected&&!Pilot->bDowned&&!Pilot->bWaitingToJoin&&Pilot->Health>0)
                Visible[Index]=UWidgetLayoutLibrary::ProjectWorldLocationToWidgetPosition(
                    OwnerController,Ship->GetActorLocation(),Positions[Index],false);
        }
    if(Visible[0]&&Visible[1]&&FVector2D::DistSquared(Positions[0],Positions[1])<1600.)
    {
        Positions[0].X-=15.;Positions[1].X+=15.;
    }
    UTextBlock* Markers[]={FirstPilotMarker.Get(),SecondPilotMarker.Get()};
    for(int32 Index=0;Index<2;++Index)
    {
        Show(Markers[Index],Visible[Index]?ESlateVisibility::HitTestInvisible:ESlateVisibility::Collapsed);
        if(Visible[Index])
            if(auto* MarkerSlot=Cast<UCanvasPanelSlot>(Markers[Index]->Slot))
            {
                const FVector2D Position=Positions[Index]+FVector2D(0.,-22.);
                if(MarkerSlot->GetPosition()!=Position)MarkerSlot->SetPosition(Position);
            }
    }
}
void UPaxSectorSurvivalWidget::RefreshView()
{
    if(!PhaseLabel||!OwnerController) return;
    bViewDirty=false;
    const auto* State=OwnerController->GetSurvivalState();
    if(!State){Set(PhaseLabel,TEXT("Verbinde mit Sektor …"));return;}
    auto* ShopController=GetShopController();
    const auto* Player=State->FindPlayer(ShopController->GetLocalSurvivalPlayerId());
    const bool bShop=State->Phase==EPaxSurvivalNetPhase::Shop;
    const int32 ShopPlayerId=bShop&&Player?Player->Id:0;
    if(ShopPlayerId!=ShownShopPlayerId)
    {
        ShownShopPlayerId=ShopPlayerId;bBuildView=false;
        FPaxUiTheme::ApplyButton(FirstShopSeat,EPaxUiTone::Navigation,ShopPlayerId==1);
        FPaxUiTheme::ApplyButton(SecondShopSeat,EPaxUiTone::Navigation,ShopPlayerId==2);
    }
    const bool bWaitingForShop=Player&&Player->bWaitingToJoin;
    if(!bShop||bWaitingForShop)bBuildView=false;
    if(!RefreshStamp(*State,*ShopController))return;
    const bool bEnded=State->Phase==EPaxSurvivalNetPhase::Victory||State->Phase==EPaxSurvivalNetPhase::Defeat;
    const bool bPanel=(State->bLobby||bShop||bEnded||State->bSoloPaused)&&!bMenuOpen;
    const bool bOpenedPanel=bPanel&&!bPanelWasVisible;
    bPanelWasVisible=bPanel;
    Show(PhasePanel,bPanel?ESlateVisibility::Visible:ESlateVisibility::Collapsed);
    if(bOpenedPanel)
    {
        PhaseFadeAge=FPaxUiTheme::MotionEnabled()?0.f:1.f;
        PhasePanel->SetRenderOpacity(PhaseFadeAge==0.f?.45f:1.f);
    }
    const bool bWave=State->Phase==EPaxSurvivalNetPhase::Wave&&!State->bLobby;
    int32 AbilitySeat=1;
    if(State->bLocalCoop)
        if(auto* Instance=GetGameInstance())
            if(auto* Coop=Instance->GetSubsystem<UPaxLocalCoopSubsystem>())AbilitySeat=FMath::Clamp(Coop->GetActiveMenuSeat(),1,2);
    const APaxSectorSurvivalPlayerController* AbilityController=OwnerController.Get();
    if(State->bLocalCoop)
        if(auto* Instance=GetGameInstance())
            if(auto* Coop=Instance->GetSubsystem<UPaxLocalCoopSubsystem>())
                if(auto* Seat=Coop->GetSeatController(AbilitySeat))AbilityController=Seat;
    const auto* AbilityPilot=State->FindPlayer(AbilityController?AbilityController->GetLocalSurvivalPlayerId():OwnerController->GetLocalSurvivalPlayerId());
    const int32 AbilityId=AbilityPilot?FPaxSurvivalCatalog::AbilityIdForArchetype(AbilityPilot->ArchetypeId):0;
    const auto* Ability=FPaxSurvivalCatalog::Ability(AbilityId);
    Show(AbilityButton,bWave?ESlateVisibility::Visible:ESlateVisibility::Collapsed);
    if(Ability&&AbilityPilot)
    {
        const int32 Cooldown=FMath::Max(0,AbilityPilot->AbilityCooldownTicks);
        const FString Hotkey=State->bLocalCoop?TEXT("LB"):TEXT("Q / LB");
        const FString Status=Cooldown>0?FString::Printf(TEXT("%.1f s"),float(Cooldown)/FPaxSectorSurvival::TicksPerSecond):Hotkey;
        Set(AbilityLabel,FString::Printf(TEXT("%s · %s"),*Label(Ability->Name),*Status));
        AbilityCooldownBar->SetPercent(1.f-FMath::Clamp(float(Cooldown)/FMath::Max(1,Ability->CooldownTicks),0.f,1.f));
        const auto Race=FPaxSurvivalCatalog::Archetype(AbilityPilot->ArchetypeId)->Race;
        const FLinearColor Tint=Race==EPaxSurvivalRace::Terran?FPaxUiTheme::Cyan():Race==EPaxSurvivalRace::Organic
            ?FLinearColor(.28f,.94f,.59f):FPaxUiTheme::Violet();
        AbilityLabel->SetColorAndOpacity(Tint);AbilityCooldownBar->SetFillColorAndOpacity(Tint);
        Enable(AbilityButton,bWave&&!bMenuOpen&&AbilityPilot->bConnected&&!AbilityPilot->bDowned
            &&!AbilityPilot->bWaitingToJoin&&AbilityPilot->Health>0&&Cooldown==0&&AbilityController&&AbilityController->CanSubmitAction());
        FPaxUiTheme::SetToolTipText(AbilityButton,FText::FromString(Label(Ability->Description)));
    }
    else Enable(AbilityButton,false);
    Set(PhaseLabel,State->bLobby?(State->bLocalCoop?TEXT("COUCH-KOOP"):TEXT("LAN-LOBBY")):bShop?
        FString::Printf(TEXT("WERFT · WELLE %02d"),State->Wave):bEnded?
        (State->Phase==EPaxSurvivalNetPhase::Victory?FString(TEXT("SEKTOR GESICHERT")):FString(TEXT("MISSION BEENDET"))):
        FString::Printf(TEXT("WELLE %02d / %02d"),State->Wave,FPaxSectorSurvival::WaveCount));
    PhaseLabel->SetColorAndOpacity(State->Phase==EPaxSurvivalNetPhase::Defeat?FPaxUiTheme::Coral():
        State->Phase==EPaxSurvivalNetPhase::Victory?FPaxUiTheme::Ready():bShop?FPaxUiTheme::Violet():FPaxUiTheme::Ivory());
    Show(TimerLabel,bWave?ESlateVisibility::Visible:ESlateVisibility::Collapsed);
    const int32 Seconds=SecondsRemaining(*State);
    if(bWave)Set(TimerLabel,FString::Printf(TEXT("%02d:%02d%s"),Seconds/60,Seconds%60,
        State->bSoloPaused?TEXT(" · PAUSE"):TEXT("")));
    Show(VitalsRow,Player&&!bWaitingForShop&&!State->bLocalCoop?ESlateVisibility::Visible:ESlateVisibility::Collapsed);
    Show(VitalsLabel,bWaitingForShop?ESlateVisibility::Visible:ESlateVisibility::Collapsed);
    if(bWaitingForShop)
    {
        Set(VitalsLabel,bEnded?TEXT("Zuschauermodus"):TEXT("Zuschauermodus · Einstieg in der nächsten Werftpause"));
        Set(EconomyLabel,FString());Set(KillsLabel,FString());
        HealthTarget=ShieldTarget=ExperienceTarget=0.f;
    }
    else if(Player)
    {
        Set(HealthValue,FString::Printf(TEXT("Hülle %d/%d"),Player->Health,Player->MaxHealth));
        Set(ShieldValue,FString::Printf(TEXT("Schild %d/%d"),Player->Shield,Player->MaxShield));
        Set(ExperienceValue,FString::Printf(TEXT("Stufe %d · %d XP"),Player->Level,Player->XP));
        HealthTarget=Player->MaxHealth?FMath::Clamp(float(Player->Health)/Player->MaxHealth,0.f,1.f):0.f;
        const FLinearColor HealthColor=FPaxUiTheme::MetricColor(EPaxUiMetric::Health);
        const FLinearColor HullColor=FPaxSurvivalDangerFeedback::HealthTint(HealthColor,HealthTarget,FPaxUiTheme::Coral());
        if(HealthBar)HealthBar->SetFillColorAndOpacity(HullColor);
        // The icon, number and bar share one danger tone; a healthy green heart
        // next to a warning-coloured hull value reads as contradictory.
        if(HealthGlyph)HealthGlyph->SetTint(HullColor);
        if(HealthValue)HealthValue->SetColorAndOpacity(HullColor);
        ShieldTarget=Player->MaxShield?FMath::Clamp(float(Player->Shield)/Player->MaxShield,0.f,1.f):0.f;
        const int32 Level=FMath::Clamp(Player->Level,1,FPaxSectorSurvival::MaxLevel);
        const int32 PriorThreshold=FPaxSectorSurvival::ExperienceThreshold(Level-1);
        const int32 NextThreshold=FPaxSectorSurvival::ExperienceThreshold(Level);
        ExperienceTarget=Level>=FPaxSectorSurvival::MaxLevel?1.f:
            FMath::Clamp((float(Player->XP)-PriorThreshold)/(NextThreshold-PriorThreshold),0.f,1.f);
        Set(EconomyLabel,FString::Printf(TEXT("%d Schrott"),Player->Currency));
        Set(KillsLabel,FString::Printf(TEXT("%d Abschüsse"),Player->Kills));
        if(bWave&&Player->bDowned&&!State->bLocalCoop&&State->Players.ContainsByPredicate([Player](const FPaxSurvivalNetPlayer& Ally)
            {return Ally.Id!=Player->Id&&Ally.bConnected&&!Ally.bWaitingToJoin&&!Ally.bDowned&&Ally.Health>0;}))
        {
            Show(VitalsLabel,ESlateVisibility::Visible);
            Set(VitalsLabel,TEXT("Ausgefallen · Verbündete können dich wiederbeleben."));
        }
    }
    Show(FirstPilotStatus,State->bLocalCoop?ESlateVisibility::Visible:ESlateVisibility::Collapsed);
    Show(SecondPilotStatus,State->bLocalCoop?ESlateVisibility::Visible:ESlateVisibility::Collapsed);
    if(State->bLocalCoop)
    {
        const auto* Pads=GetGameInstance()?GetGameInstance()->GetSubsystem<UPaxGamepadSubsystem>():nullptr;
        const auto PilotLine=[State,Pads](int32 Id)
        {
            const auto* Pilot=State->FindPlayer(Id);
            if(!Pilot||!Pilot->bConnected)return FString::Printf(TEXT("P%d · wartet auf Einstieg"),Id);
            FString AbilityReadout;
            if(State->Phase==EPaxSurvivalNetPhase::Wave)
                if(const auto* Ability=FPaxSurvivalCatalog::Ability(FPaxSurvivalCatalog::AbilityIdForArchetype(Pilot->ArchetypeId)))
                    AbilityReadout=Pilot->AbilityCooldownTicks>0
                        ?FString::Printf(TEXT(" · %s %d s"),*Label(Ability->Name),(Pilot->AbilityCooldownTicks+FPaxSectorSurvival::TicksPerSecond-1)/FPaxSectorSurvival::TicksPerSecond)
                        :FString::Printf(TEXT(" · %s bereit"),*Label(Ability->Name));
            const TCHAR* Device=Pads&&Pads->GetSeatInput(Id).bConnected?TEXT("Controller verbunden"):
                Id==1?TEXT("Tastatur / Maus"):TEXT("Controller zuweisen");
            if(State->bLobby)return FString::Printf(TEXT("P%d · %s · %s"),Id,
                Pilot->bReady?TEXT("eingetragen"):TEXT("wird eingetragen"),Device);
            return FString::Printf(TEXT("P%d · Hülle %d/%d · Schild %d/%d%s%s"),Id,Pilot->Health,Pilot->MaxHealth,
                Pilot->Shield,Pilot->MaxShield,Pilot->bDowned?TEXT(" · ausgefallen"):
                Id==2&&(!Pads||!Pads->GetSeatInput(2).bConnected)?TEXT(" · Controller fehlt"):TEXT(""),*AbilityReadout);
        };
        Set(FirstPilotStatus,PilotLine(1));Set(SecondPilotStatus,PilotLine(2));
        // Couch co-op shares one screen, so each pilot's own hull entry carries the
        // same danger tone as the solo meter instead of leaving one seat unmarked.
        const auto PilotTint=[State](int32 Id,const FLinearColor& Authored)
        {
            const auto* Pilot=State->FindPlayer(Id);
            const float Hull=Pilot&&Pilot->MaxHealth>0?FMath::Clamp(float(Pilot->Health)/Pilot->MaxHealth,0.f,1.f):1.f;
            return FPaxSurvivalDangerFeedback::HealthTint(Authored,Hull,FPaxUiTheme::Coral());
        };
        FirstPilotStatus->SetColorAndOpacity(PilotTint(1,FPaxUiTheme::Cyan()));
        SecondPilotStatus->SetColorAndOpacity(PilotTint(2,FPaxUiTheme::Amber()));
        Set(EconomyLabel,Player?FString::Printf(TEXT("P%d · %d Schrott"),Player->Id,Player->Currency):FString());
        const auto* Wing=State->FindPlayer(2);
        Set(KillsLabel,Wing&&!bShop?FString::Printf(TEXT("P2 · %d Schrott"),Wing->Currency):
            Player?FString::Printf(TEXT("%d Abschüsse"),Player->Kills):FString());
        KillsLabel->SetColorAndOpacity(Wing&&!bShop?FPaxUiTheme::Amber():FPaxUiTheme::Secondary());
    }
    Set(PanelTitle,State->bLobby?TEXT("Mannschaft bereitmachen"):bShop?(bBuildView?TEXT("Dein aktueller Build"):TEXT("Versorgung zwischen den Wellen")):
        State->Phase==EPaxSurvivalNetPhase::Victory?TEXT("Sektor gesichert"):
        State->Phase==EPaxSurvivalNetPhase::Defeat?TEXT("Mission beendet"):TEXT("Pause"));
    PanelTitle->SetColorAndOpacity(State->Phase==EPaxSurvivalNetPhase::Defeat?FPaxUiTheme::Coral():
        State->Phase==EPaxSurvivalNetPhase::Victory?FPaxUiTheme::Ready():FPaxUiTheme::Violet());
    FString PanelMessage;
    if(bEnded)
    {
        PanelMessage=FString::Printf(TEXT("%d von %d Wellen abgeschlossen."),State->CompletedWaves,FPaxSectorSurvival::WaveCount);
        if(Player&&!bWaitingForShop)PanelMessage+=FString::Printf(TEXT("\n%d Abschüsse · Stufe %d"),Player->Kills,Player->Level);
        if(bWaitingForShop)PanelMessage+=TEXT(" Der Host kann einen neuen Lauf starten.");
        else if(const auto* Profile=GetGameInstance()?GetGameInstance()->GetSubsystem<UPaxPlayerProfileSubsystem>():nullptr)
            if(!Profile->GetProfileError().IsEmpty())PanelMessage+=TEXT("\n")+Profile->GetProfileError();
    }
    else if(State->bLobby&&State->bLocalCoop)
    {
        PanelMessage=TEXT("Zwei Schiffe auf einem Bildschirm. Bewegt je einen Controller-Stick zur Zuordnung. Spieler 1 startet die Mission.");
        if(auto* Instance=GetGameInstance())if(const auto* Coop=Instance->GetSubsystem<UPaxLocalCoopSubsystem>())
            if(!Coop->GetLastError().IsEmpty())PanelMessage+=TEXT("\n")+Coop->GetLastError();
    }
    else if(State->bLobby)PanelMessage=TEXT("Weitere Spieler können über die LAN-Adresse beitreten. Der Host startet die Mission.");
    else if(bShop)PanelMessage=bWaitingForShop?TEXT("Dein Startschiff wird für diese Werftpause vorbereitet."):
        TEXT("Gleiche Waffen verbessern ihren Rang. Die nächste Welle startet, sobald alle bereit sind.");
    else PanelMessage=TEXT("Die Arena wartet. Fortsetzen setzt den unveränderten Lauf fort.");
    Set(PanelDetail,PanelMessage);
    FString Team;
    for(const auto& Member:State->Players)
    {
        if(!Member.bConnected&&!Member.bWaitingToJoin) continue;
        const auto* Archetype=FPaxSurvivalCatalog::Archetype(Member.ArchetypeId);
        const FString PilotName=State->bLocalCoop?FString::Printf(TEXT("P%d"),Member.Id):
            Member.Id==OwnerController->GetLocalSurvivalPlayerId()?TEXT("Du"):Member.Name;
        Team+=FString::Printf(TEXT("%s%s · %s · %s"),Team.IsEmpty()?TEXT(""):TEXT("\n"),*PilotName,
            Archetype?*Label(Archetype->Name):TEXT("Ankunft"),Member.bWaitingToJoin?TEXT("Wartet auf Werft"):Member.bReady?TEXT("Bereit"):TEXT("Verbunden"));
    }
    Show(TeamLabel,State->bLobby||bShop||bEnded?ESlateVisibility::Visible:ESlateVisibility::Collapsed);
    Set(TeamLabel,Team);
    const auto ShopSeatVisibility=bShop&&State->bLocalCoop?ESlateVisibility::Visible:ESlateVisibility::Collapsed;
    Show(FirstShopSeat,ShopSeatVisibility);Show(SecondShopSeat,ShopSeatVisibility);
    Show(ShopSeatCaption,ShopSeatVisibility);
    Set(ShopSeatCaption,Player?FString::Printf(TEXT("Werft P%d · %d Schrott"),Player->Id,Player->Currency):FString());
    Show(BuildButton,bShop&&!bWaitingForShop?ESlateVisibility::Visible:ESlateVisibility::Collapsed);
    Set(BuildLabel,bBuildView?TEXT("Angebote"):TEXT("Build ansehen"));
    Show(BuildScroll,bShop&&bBuildView?ESlateVisibility::Visible:ESlateVisibility::Collapsed);
    Show(OffersScroll,bShop&&!bBuildView&&!bWaitingForShop?ESlateVisibility::Visible:ESlateVisibility::Collapsed);
    Show(BuildDetails,bShop&&bBuildView?ESlateVisibility::Visible:ESlateVisibility::Collapsed);
    if(bShop&&bBuildView&&Player)
    {
        FViewStamp BuildStamp{Player->Id,Player->ArchetypeId,Player->ShopRevision,Player->Weapons.Num()};
        for(const auto& Weapon:Player->Weapons){BuildStamp.Add(Weapon.WeaponId);BuildStamp.Add(Weapon.Tier);}
        for(int32 Item:Player->Items)BuildStamp.Add(Item);
        if(BuildStamp!=LastBuildView)
        {
            LastBuildView=MoveTemp(BuildStamp);
            FString Pilot;
            if(const auto* Archetype=FPaxSurvivalCatalog::Archetype(Player->ArchetypeId))
            {
                Pilot=Label(Archetype->Name)+TEXT("\n")+FPaxSurvivalCatalogPresentation::Modifier(Archetype->Trait,Archetype->TraitValue);
                const FString Tradeoff=FPaxSurvivalCatalogPresentation::Modifier(Archetype->Tradeoff,Archetype->TradeoffValue);
                if(!Tradeoff.IsEmpty())Pilot+=TEXT(" · ")+Tradeoff;
            }
            FString Weapons=TEXT("WAFFEN\nPro zusätzlichem Rang +32 % Waffenschaden. Grundwerte vor Build-Boni.");
            for(const auto& Weapon:Player->Weapons)
                Weapons+=FString::Printf(TEXT("\n\n%s · Rang %d\n%s"),*WeaponName(Weapon.WeaponId),Weapon.Tier,
                    *FPaxSurvivalCatalogPresentation::WeaponBasics(Weapon.WeaponId));
            FString Modules=FString::Printf(TEXT("MODULE · %d"),Player->Items.Num());
            TMap<int32,int32> Counts;
            for(int32 Id:Player->Items)++Counts.FindOrAdd(Id);
            TArray<int32> Keys;Counts.GenerateKeyArray(Keys);Keys.Sort();
            for(int32 Id:Keys)if(const auto* Item=FPaxSurvivalCatalog::Item(Id))
                Modules+=FString::Printf(TEXT("\n\n%s ×%d\n%s"),UTF8_TO_TCHAR(Item->Name.c_str()),Counts[Id],
                    *FPaxSurvivalCatalogPresentation::ItemEffects(Id));
            if(Player->Items.IsEmpty())Modules+=TEXT("\n\nDiese Ausrüstung hat noch keine Module.");
            Set(BuildPilot,Pilot);Set(BuildWeapons,Weapons);Set(BuildDetails,Modules);
        }
    }
    TArray<const FPaxSurvivalNetOffer*,TInlineAllocator<6>> Offers;
    FViewStamp OfferStamp{ShopPlayerId,bShop,bBuildView,Player?Player->ShopRevision:0,Player?Player->Currency:0,
        Player&&Player->bReady,bWaitingForShop,ShopController->CanSubmitAction()};
    if(bShop&&Player)
        for(const auto& Offer:State->Shop)if(Offer.PlayerId==Player->Id)
        {
            Offers.Add(&Offer);
            const int64 Values[]={Offer.Id,Offer.DefinitionId,Offer.Kind,Offer.Price,Offer.Tier,Offer.bSold};
            OfferStamp.Append(Values,UE_ARRAY_COUNT(Values));
        }
    if(OfferStamp!=LastOfferView)
    {
        LastOfferView=MoveTemp(OfferStamp);
        for(int32 I=0;I<OfferButtons.Num();++I)
        {
            UPaxShellActionButton* ButtonWidget=OfferButtons[I];
            const auto* Offer=Offers.IsValidIndex(I)?Offers[I]:nullptr;
            Show(ButtonWidget,bShop&&!bWaitingForShop&&!bBuildView&&Offer?ESlateVisibility::Visible:ESlateVisibility::Collapsed);
            if(!Offer) continue;
            FString Name,Description,Effect;
            EPaxUiGlyph Type=EPaxUiGlyph::Health;
            FLinearColor Accent=FPaxUiTheme::MetricColor(EPaxUiMetric::Health);
            if(Offer->Kind==static_cast<uint8>(EPaxSurvivalOfferKind::Weapon))
            {
                Type=EPaxUiGlyph::Battle;Accent=FPaxUiTheme::Cyan();
                const auto* Def=FPaxSurvivalCatalog::Weapon(Offer->DefinitionId);
                Name=WeaponName(Offer->DefinitionId);if(Def)Description=Label(Def->Description);
                Effect=FPaxSurvivalCatalogPresentation::WeaponBasics(Offer->DefinitionId);
            }
            else if(Offer->Kind==static_cast<uint8>(EPaxSurvivalOfferKind::Item))
            {
                Type=EPaxUiGlyph::Work;Accent=FPaxUiTheme::Violet();
                const auto* Def=FPaxSurvivalCatalog::Item(Offer->DefinitionId);
                if(Def){Name=UTF8_TO_TCHAR(Def->Name.c_str());Description=UTF8_TO_TCHAR(Def->Description.c_str());}
                Effect=FPaxSurvivalCatalogPresentation::ItemEffects(Offer->DefinitionId);
            }
            else
            {
                Name=TEXT("Hüllenreparatur");Description=TEXT("Beschädigte Hülle wiederherstellen");Effect=Description;
            }
            OfferGlyphs[I]->SetGlyph(Type);OfferGlyphs[I]->SetTint(Accent);
            if(Type!=EPaxUiGlyph::Health)Name+=FString::Printf(TEXT(" · Rang %d"),Offer->Tier);
            if(Offer->bSold)Name+=TEXT(" · gekauft");
            Set(OfferLabels[I],Name);
            Set(OfferPrices[I],FString::Printf(TEXT("%d Schrott"),Offer->Price));
            Set(OfferEffects[I],Effect);
            ButtonWidget->Id=Offer->Id;
            Enable(ButtonWidget,Player&&!Player->bReady&&!Offer->bSold&&Player->Currency>=Offer->Price&&ShopController->CanSubmitAction());
            FPaxUiTheme::SetToolTipText(ButtonWidget, FText::FromString(Description));
        }
    }
    for(int32 I=0;I<6;++I)
    {
        const bool bEquipped=Player&&!bWaitingForShop&&Player->Weapons.IsValidIndex(I);
        const int32 SellPrice=bEquipped?Player->Weapons[I].SellPrice:-1;
        const FString Name=bEquipped?WeaponName(Player->Weapons[I].WeaponId):FString();
        Set(WeaponLabels[I],FString::Printf(TEXT("%d · %s"),I+1,bEquipped?*Name:TEXT("—")));
        FString Rank=bEquipped?FString::Printf(TEXT("Rang %d"),Player->Weapons[I].Tier):FString();
        if(bShop&&SellPrice>=0)Rank+=FString::Printf(TEXT(" · +%d"),SellPrice);
        Set(WeaponRanks[I],Rank);
        if(bShop&&bEquipped)
            FPaxUiTheme::SetToolTipText(WeaponButtons[I], FText::FromString(SellPrice>=0?
                FString::Printf(TEXT("%s · Verkauf +%d Schrott"),*Name,SellPrice):Name+TEXT(" · Letzte Waffe")));
        else FPaxUiTheme::SetToolTipText(WeaponButtons[I], FText::FromString(Name));
        WeaponLabels[I]->SetColorAndOpacity(bEquipped?FPaxUiTheme::Cyan():FPaxUiTheme::Secondary());
        Enable(WeaponButtons[I],bEquipped);
        const bool bCanSell=bShop&&bEquipped&&!Player->bReady&&SellPrice>=0&&ShopController->CanSubmitAction();
        Show(WeaponButtons[I],bCanSell?ESlateVisibility::Visible:ESlateVisibility::HitTestInvisible);
    }
    Show(RerollButton,bShop&&!bBuildView&&!bWaitingForShop?ESlateVisibility::Visible:ESlateVisibility::Collapsed);
    Set(RerollLabel,Player&&Player->RerollPrice>=0?FString::Printf(TEXT("Neue Angebote · %d Schrott"),Player->RerollPrice):TEXT("Lieferungen erschöpft"));
    Enable(RerollButton,Player&&!Player->bReady&&Player->RerollPrice>=0&&Player->Currency>=Player->RerollPrice&&ShopController->CanSubmitAction());
    const bool bHostAction=State->bLobby||bEnded;
    bool bCrewRegistered=true;
    for(const auto& Member:State->Players)if(Member.bConnected&&!Member.bReady&&State->bLobby)bCrewRegistered=false;
    if(State->bLocalCoop&&State->bLobby)bCrewRegistered&=State->FindPlayer(1)!=nullptr&&State->FindPlayer(2)!=nullptr;
    auto* ReadyController=bHostAction||State->bSoloPaused?OwnerController.Get():ShopController;
    Enable(ReadyButton,!bWaitingForShop&&(!bHostAction||(OwnerController->HasAuthority()&&bCrewRegistered))&&ReadyController->CanSubmitAction());
    Set(ReadyLabel,State->bLobby?TEXT("Mission starten"):bEnded?TEXT("Neuer Lauf"):
        State->bSoloPaused?TEXT("Fortsetzen"):Player&&Player->bReady?TEXT("Bereitschaft zurücknehmen"):TEXT("Bereit für nächste Welle"));
    Show(PauseButton,OwnerController->GetNetMode()==NM_Standalone&&!State->bLobby&&!bEnded&&!bMenuOpen?ESlateVisibility::Visible:ESlateVisibility::Collapsed);
    Set(PauseLabel,State->bSoloPaused?TEXT("Fortsetzen"):TEXT("Pause"));
    const FString Error=ShopController->GetLastSurvivalError();
    const bool bShowHelp=bWave&&State->Wave==1&&State->ServerTick<180;
    Show(FeedbackLabel,bShowHelp||!Error.IsEmpty()?ESlateVisibility::Visible:ESlateVisibility::Collapsed);
    FeedbackLabel->SetColorAndOpacity(Error.IsEmpty()?FPaxUiTheme::Secondary():FPaxUiTheme::Coral());
    Set(FeedbackLabel,Error.IsEmpty()?InputHelp():Error);
    RefreshMenu();
    if(bOpenedPanel&&!bMenuOpen&&IsInViewport()&&OwnerController->GetLocalPlayer())ReadyButton->SetUserFocus(OwnerController);
}
void UPaxSectorSurvivalWidget::Activate(UPaxShellActionButton* Action)
{
    if(!OwnerController) return;
    const auto* State=OwnerController->GetSurvivalState();if(!State) return;
    auto* ShopController=GetShopController();
    const auto* Player=State->FindPlayer(ShopController->GetLocalSurvivalPlayerId());
    if(Action->Action==TEXT("Menu")){ToggleMenu();return;}
    if(Action->Action==TEXT("MenuContinue")){SetMenuOpen(false);return;}
    if(Action->Action==TEXT("MenuLeave")){if(bMenuOpen){bConfirmLeave=true;RefreshMenu();if(IsInViewport())MenuCancel->SetUserFocus(OwnerController);}return;}
    if(Action->Action==TEXT("MenuCancelLeave")){bConfirmLeave=false;RefreshMenu();if(IsInViewport())MenuContinue->SetUserFocus(OwnerController);return;}
    if(Action->Action==TEXT("MenuLeaveConfirm")){if(bMenuOpen&&bConfirmLeave)ReturnToTitle();return;}
    if(bMenuOpen)return;
    if(Action->Action==TEXT("ShopSeat"))
    {
        if(State->bLocalCoop&&State->Phase==EPaxSurvivalNetPhase::Shop)
            if(auto* Instance=GetGameInstance())if(auto* Coop=Instance->GetSubsystem<UPaxLocalCoopSubsystem>())
                Coop->SetActiveMenuSeat(Action->Id);
        return;
    }
    if(Action->Action==TEXT("Build")){bBuildView=!bBuildView;RefreshView();return;}
    if(Action->Action==TEXT("Ability"))
    {
        int32 Seat=1;
        if(State->bLocalCoop)
            if(auto* Instance=GetGameInstance())if(auto* Coop=Instance->GetSubsystem<UPaxLocalCoopSubsystem>())Seat=Coop->GetActiveMenuSeat();
        OwnerController->HandleControllerAbility(Seat);RefreshView();return;
    }
    if(Action->Action==TEXT("Buy")) ShopController->SubmitAction(EPaxSurvivalAction::Buy,Action->Id);
    else if(Action->Action==TEXT("Sell")) ShopController->SubmitAction(EPaxSurvivalAction::Sell,0,Action->Id);
    else if(Action->Action==TEXT("Reroll")) ShopController->SubmitAction(EPaxSurvivalAction::Reroll);
    else if(Action->Action==TEXT("Pause")) OwnerController->SubmitAction(EPaxSurvivalAction::PauseSolo,!State->bSoloPaused);
    else if(Action->Action==TEXT("Ready"))
    {
        if(State->bLobby) OwnerController->SubmitAction(EPaxSurvivalAction::StartMission);
        else if(State->bSoloPaused) OwnerController->SubmitAction(EPaxSurvivalAction::PauseSolo,0);
        else if(State->Phase==EPaxSurvivalNetPhase::Victory||State->Phase==EPaxSurvivalNetPhase::Defeat)
            OwnerController->SubmitAction(EPaxSurvivalAction::RestartMission);
        else ShopController->SubmitAction(EPaxSurvivalAction::Ready,Player&&!Player->bReady);
    }
    RefreshView();
}
void UPaxSectorSurvivalWidget::ToggleMenu()
{
    if(bMenuOpen&&bConfirmLeave)
    {
        bConfirmLeave=false;RefreshMenu();
        if(IsInViewport()&&OwnerController&&OwnerController->GetLocalPlayer())MenuContinue->SetUserFocus(OwnerController);
        return;
    }
    SetMenuOpen(!bMenuOpen);
}
void UPaxSectorSurvivalWidget::HandleControllerBack()
{
    if(bMenuOpen)ToggleMenu();
    else if(bBuildView){bBuildView=false;RefreshView();}
}
void UPaxSectorSurvivalWidget::SetMenuOpen(bool bOpen)
{
    if(!OwnerController||bOpen==bMenuOpen)return;
    const auto* State=OwnerController->GetSurvivalState();if(!State)return;
    if(!bOpen&&bPausedByMenu&&State->bSoloPaused)
    {
        // The local acknowledgement refreshes the HUD synchronously. It must
        // not interpret this deliberate resume as an unpaused open menu.
        bMenuClosing=true;
        const bool bSent=OwnerController->SubmitAction(EPaxSurvivalAction::PauseSolo,0);
        bMenuClosing=false;
        if(!bSent||State->bSoloPaused)return;
    }
    bMenuOpen=bOpen;bConfirmLeave=false;
    auto* Coop=GetGameInstance()?GetGameInstance()->GetSubsystem<UPaxLocalCoopSubsystem>():nullptr;
    if(Coop&&Coop->IsActive())Coop->SetSharedMenuOpen(bOpen);
    else OwnerController->SetLocalMenuOpen(bOpen);
    ResetTouchInput();
    if(bOpen)
    {
        MenuFadeAge=FPaxUiTheme::MotionEnabled()?0.f:1.f;
        if(MenuPanel)MenuPanel->SetRenderOpacity(MenuFadeAge==0.f?.45f:1.f);
        bPausedByMenu=false;
        if(OwnerController->GetNetMode()==NM_Standalone&&!State->bLobby&&!State->bSoloPaused&&
           State->Phase!=EPaxSurvivalNetPhase::Victory&&State->Phase!=EPaxSurvivalNetPhase::Defeat)
            bPausedByMenu=OwnerController->SubmitAction(EPaxSurvivalAction::PauseSolo,1)&&State->bSoloPaused;
    }
    else bPausedByMenu=false;
    RefreshView();
    if(bOpen&&IsInViewport()&&OwnerController->GetLocalPlayer())MenuContinue->SetUserFocus(OwnerController);
}
void UPaxSectorSurvivalWidget::RefreshMenu()
{
    if(!MenuLayer)return;
    // Opening during profile registration or an acknowledged action must still
    // pause the solo arena as soon as authority admits the regular pause action.
    const auto* State=OwnerController?OwnerController->GetSurvivalState():nullptr;
    if(bMenuOpen&&!bMenuClosing&&State&&OwnerController->GetNetMode()==NM_Standalone&&!State->bLobby&&!State->bSoloPaused&&
       State->Phase!=EPaxSurvivalNetPhase::Victory&&State->Phase!=EPaxSurvivalNetPhase::Defeat)
        bPausedByMenu|=OwnerController->SubmitAction(EPaxSurvivalAction::PauseSolo,1)&&State->bSoloPaused;
    const auto SetShown=[](UWidget* Widget,bool bVisible){Show(Widget,bVisible?ESlateVisibility::Visible:ESlateVisibility::Collapsed);};
    SetShown(MenuLayer,bMenuOpen);SetShown(MenuPanel,bMenuOpen);
    SetShown(MenuContinue,!bConfirmLeave);SetShown(MenuLeave,!bConfirmLeave);SetShown(MenuConfirm,bConfirmLeave);SetShown(MenuCancel,bConfirmLeave);
    const bool bLan=OwnerController&&OwnerController->GetNetMode()!=NM_Standalone;
    Set(MenuTitle,bConfirmLeave?TEXT("LAUF VERLASSEN?"):TEXT("SECTOR SURVIVAL · MENÜ"));
    Set(MenuDetail,bConfirmLeave?(bLan&&OwnerController->HasAuthority()?
        TEXT("Du beendest als Host auch die Verbindung der Mitspieler. Den laufenden Build verlierst du."):
        TEXT("Du verlässt diese Mission und verlierst den laufenden Build. Bereits gespeicherte Freischaltungen bleiben erhalten.")):
        bLan?TEXT("Die LAN-Mission läuft weiter. Dein Schiff hält an; die Steuerung wird mit Fortsetzen wieder freigegeben."):
        TEXT("Die Mission bleibt hier erhalten. Fortsetzen bringt dich in denselben Sektor und denselben Lauf zurück."));
}
void UPaxSectorSurvivalWidget::ReturnToTitle()
{
    if(OwnerController){OwnerController->SetMoveInput(FVector2D::ZeroVector);OwnerController->SetAimInput(FVector2D::ZeroVector,false);}
    if(auto* Instance=GetGameInstance())if(auto* Coop=Instance->GetSubsystem<UPaxLocalCoopSubsystem>())Coop->EndSession();
    if(GetGameInstance())if(auto* Campaign=GetGameInstance()->GetSubsystem<UPaxCampaignSubsystem>())Campaign->SetAuxiliaryModeActive(false);
    UGameplayStatics::OpenLevel(this,FName(TEXT("/Game/Pax/Maps/Galaxy")));
}
FReply UPaxSectorSurvivalWidget::NativeOnKeyDown(const FGeometry& Geometry,const FKeyEvent& Event)
{
    return Super::NativeOnKeyDown(Geometry,Event);
}
bool UPaxSectorSurvivalWidget::CanTouchSteer() const
{
    return OwnerController&&!bMenuOpen&&OwnerController->CanSendSurvivalInput();
}
void UPaxSectorSurvivalWidget::ResetTouchInput()
{
    if(OwnerController&&MovePointer!=INDEX_NONE)OwnerController->SetMoveInput(FVector2D::ZeroVector);
    if(OwnerController&&AimPointer!=INDEX_NONE)OwnerController->SetAimInput(FVector2D::ZeroVector,false);
    MovePointer=AimPointer=INDEX_NONE;
    MovePadDelta=AimPadDelta=FVector2D::ZeroVector;
}
bool UPaxSectorSurvivalWidget::UpdateTouch(const FGeometry& Geometry,const FPointerEvent& Event)
{
    if(!CanTouchSteer())
    {
        ResetTouchInput();
        return false;
    }
    const FVector2D Point=Geometry.AbsoluteToLocal(Event.GetScreenSpacePosition());
    if(Event.GetPointerIndex()==MovePointer)
    {
        FVector2D Value=(Point-MoveOrigin)/85.f;
        if(Value.SizeSquared()>1)Value.Normalize();
        MovePadDelta=Value;
        OwnerController->SetMoveInput(FVector2D(-Value.Y,Value.X));return true;
    }
    if(Event.GetPointerIndex()==AimPointer)
    {
        FVector2D Value=(Point-AimOrigin)/85.f;
        if(Value.SizeSquared()>1)Value.Normalize();
        AimPadDelta=Value;
        OwnerController->SetAimInput(FVector2D(-Value.Y,Value.X),Value.SizeSquared()>.06);return true;
    }
    return false;
}
FReply UPaxSectorSurvivalWidget::NativeOnTouchStarted(const FGeometry& Geometry,const FPointerEvent& Event)
{
    if(bMenuOpen)return FReply::Handled();
    if(!CanTouchSteer())return FReply::Unhandled();
    const FVector2D Point=Geometry.AbsoluteToLocal(Event.GetScreenSpacePosition());
    const int32 Pointer=Event.GetPointerIndex();
    if(Pointer==MovePointer||Pointer==AimPointer)return FReply::Handled();
    const bool bMove=Point.X<Geometry.GetLocalSize().X*.5f;
    if(bMove&&MovePointer==INDEX_NONE){MovePointer=Pointer;MoveOrigin=Point;}
    else if(!bMove&&AimPointer==INDEX_NONE){AimPointer=Pointer;AimOrigin=Point;}
    return UpdateTouch(Geometry,Event)?FReply::Handled().CaptureMouse(TakeWidget()):FReply::Unhandled();
}
FReply UPaxSectorSurvivalWidget::NativeOnTouchMoved(const FGeometry& Geometry,const FPointerEvent& Event)
{return UpdateTouch(Geometry,Event)?FReply::Handled():FReply::Unhandled();}
FReply UPaxSectorSurvivalWidget::NativeOnTouchEnded(const FGeometry&,const FPointerEvent& Event)
{
    if(!OwnerController||(Event.GetPointerIndex()!=MovePointer&&Event.GetPointerIndex()!=AimPointer))return FReply::Unhandled();
    if(Event.GetPointerIndex()==MovePointer)
    {MovePointer=INDEX_NONE;MovePadDelta=FVector2D::ZeroVector;OwnerController->SetMoveInput(FVector2D::ZeroVector);}
    else
    {AimPointer=INDEX_NONE;AimPadDelta=FVector2D::ZeroVector;OwnerController->SetAimInput(FVector2D::ZeroVector,false);}
    return FReply::Handled().ReleaseMouseCapture();
}
void UPaxSectorSurvivalWidget::NativeOnMouseCaptureLost(const FCaptureLostEvent& Event)
{
    Super::NativeOnMouseCaptureLost(Event);
    if(!OwnerController)return;
    if(Event.PointerIndex==MovePointer){MovePointer=INDEX_NONE;MovePadDelta=FVector2D::ZeroVector;OwnerController->SetMoveInput(FVector2D::ZeroVector);}
    if(Event.PointerIndex==AimPointer){AimPointer=INDEX_NONE;AimPadDelta=FVector2D::ZeroVector;OwnerController->SetAimInput(FVector2D::ZeroVector,false);}
}
int32 UPaxSectorSurvivalWidget::NativePaint(const FPaintArgs& Args,const FGeometry& Geometry,const FSlateRect& CullingRect,FSlateWindowElementList& Elements,int32 LayerId,const FWidgetStyle& Style,bool bParentEnabled) const
{
    const int32 Base=Super::NativePaint(Args,Geometry,CullingRect,Elements,LayerId,Style,bParentEnabled);
    auto Ring=[&](const FVector2D& Center,float Radius,FLinearColor Color)
    {
        TArray<FVector2D> Points;
        Points.Reserve(33);
        for(int32 Step=0;Step<=32;++Step)
        {
            const double Angle=2.*PI*Step/32.;
            Points.Add(Center+FVector2D(FMath::Cos(Angle),FMath::Sin(Angle))*Radius);
        }
        FSlateDrawElement::MakeLines(Elements,Base+1,Geometry.ToPaintGeometry(),Points,ESlateDrawEffect::None,Color,true,1.5f);
    };
    auto Pad=[&](const FVector2D& Origin,const FVector2D& Delta,FLinearColor Tint)
    {
        Tint.A=.45f;Ring(Origin,45.f,Tint);
        Tint.A=.9f;Ring(Origin+Delta*28.,12.f,Tint);
    };
    if(MovePointer!=INDEX_NONE)Pad(MoveOrigin,MovePadDelta,FPaxUiTheme::Cyan());
    if(AimPointer!=INDEX_NONE)Pad(AimOrigin,AimPadDelta,FPaxUiTheme::Amber());
    return Base+1;
}

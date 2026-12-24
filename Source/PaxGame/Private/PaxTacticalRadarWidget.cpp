#include "PaxTacticalHudWidget.h"
#include "PaxAppShellWidget.h"
#include "PaxCampaignSubsystem.h"
#include "PaxGalaxyPlayerController.h"
#include "PaxShellActionButton.h"
#include "PaxTacticalContacts.h"
#include "PaxUiTheme.h"
#include "Blueprint/WidgetTree.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/ButtonSlot.h"
#include "Components/TextBlock.h"
#include "InputCoreTypes.h"
#include "Rendering/DrawElements.h"

namespace
{
void SetRadarVisibility(UWidget* Widget,ESlateVisibility Value){if(Widget->GetVisibility()!=Value)Widget->SetVisibility(Value);}
void Tooltip(UWidget* Widget,const FString& Value){if(Widget->GetToolTipText().ToString()!=Value)FPaxUiTheme::SetToolTipText(Widget, FText::FromString(Value));}
void PlaceMarker(UWidget* Marker,const FVector2D& Position)
{
    auto* Slot=CastChecked<UCanvasPanelSlot>(Marker->Slot);
    if (!Slot->GetPosition().Equals(Position,.25)) { Slot->SetPosition(Position); }
}
}

TSharedRef<SWidget> UPaxTacticalRadarWidget::RebuildWidget()
{
    if(!WidgetTree)WidgetTree=NewObject<UWidgetTree>(this);
    if(!Canvas)
    {
        Canvas=WidgetTree->ConstructWidget<UCanvasPanel>();Canvas->SetClipping(EWidgetClipping::ClipToBounds);
        WidgetTree->RootWidget=Canvas;
    }
    Refresh();return Super::RebuildWidget();
}
void UPaxTacticalRadarWidget::SetContext(UPaxAppShellWidget* InShell,UPaxCampaignSubsystem* Session)
{Shell=InShell;Campaign=Session;Refresh();}
void UPaxTacticalRadarWidget::SetZoom(int32 Level){Zoom=FMath::Clamp(Level,0,2);Refresh();}
void UPaxTacticalRadarWidget::SetMovementTargeting(bool bEnabled){bMovementTargeting=bEnabled;Refresh();}
FVector2D UPaxTacticalRadarWidget::Project(FVector2D Point) const
{
    const FVector2D Size=MapBounds.GetSize();
    return FVector2D(8.+(Point.X-MapBounds.Min.X)/FMath::Max(1.e-6,Size.X)*160.,168.-(Point.Y-MapBounds.Min.Y)/FMath::Max(1.e-6,Size.Y)*160.);
}
void UPaxTacticalRadarWidget::Refresh()
{
    if(!Canvas||!Shell||!Campaign||!Campaign->GetCampaign())return;
    const auto& Domain=*Campaign->GetCampaign();const auto& State=Domain.GetState();const int32 Player=Campaign->GetPlayerEmpireId();
    const auto* Battle=Shell->GetScreen()==EPaxAppScreen::Battle?Domain.FindBattle(Shell->GetSelectedBattleId()):nullptr;
    ActiveBattle=Battle&&Battle->bActive?Battle->Id:0;
    SetCursor(bMovementTargeting&&ActiveBattle?EMouseCursor::Crosshairs:EMouseCursor::Default);
    FBox2D Bounds(ForceInit);
    if(ActiveBattle)
    {for(const auto& Ship:State.Ships)if(PaxTacticalContacts::Visible(Domain,Player,Ship,ActiveBattle))Bounds+=FVector2D(Ship.BattleX,Ship.BattleY);}
    else for(const auto& System:State.Systems)Bounds+=FVector2D(System.X,System.Y);
    if(!Bounds.bIsValid)Bounds=FBox2D(FVector2D(-1,-1),FVector2D(1,1));
    FVector2D Center=Bounds.GetCenter();double Extent=FMath::Max(Bounds.GetExtent().GetMax()*1.15,ActiveBattle?1200.:.05);
    if(Zoom>0&&!ActiveBattle)if(const auto* System=Domain.FindSystem(Shell->GetSelectedSystemId()))Center=FVector2D(System->X,System->Y);
    Extent/=double(1<<Zoom);MapBounds=FBox2D(Center-FVector2D(Extent),Center+FVector2D(Extent));
    const auto Marker=[this](TMap<int32,TObjectPtr<UPaxShellActionButton>>& Pool,int32 Id,bool bShip)
    {
        if(auto* Existing=Pool.Find(Id))return Existing->Get();
        const FName Name(*FString::Printf(TEXT("%s%d"),bShip?TEXT("RadarShip"):TEXT("RadarSystem"),Id));
        auto* Button=WidgetTree->ConstructWidget<UPaxShellActionButton>(UPaxShellActionButton::StaticClass(),Name);
        Button->InitializeAction(bShip?TEXT("RadarShip"):TEXT("RadarSystem"),Id);Button->Activated.BindUObject(this,&ThisClass::Pick);
        auto* Text=WidgetTree->ConstructWidget<UTextBlock>();FPaxUiTheme::ApplyText(Text,11);Text->SetText(FText::FromString(bShip?TEXT("◆"):TEXT("•")));Text->SetJustification(ETextJustify::Center);Button->SetContent(Text);
        if(auto* Slot=Cast<UButtonSlot>(Text->Slot))Slot->SetPadding(FMargin(0));
        auto Style=FPaxUiTheme::ButtonStyle(EPaxUiTone::Quiet);
        Style.Normal.DrawAs=ESlateBrushDrawType::NoDrawType;
        Style.Pressed.DrawAs=ESlateBrushDrawType::NoDrawType;
        Style.Disabled.DrawAs=ESlateBrushDrawType::NoDrawType;
        Style.NormalPadding=FMargin(0);Style.PressedPadding=FMargin(0);Button->SetStyle(Style);
        Canvas->AddChildToCanvas(Button)->SetSize(FVector2D(16,16));Pool.Add(Id,Button);return Button;
    };
    TSet<int32> VisibleSystems,VisibleShips;
    if(!ActiveBattle)
    {
        TSet<int32> OwnedSystems;
        for (const auto& Ship : State.Ships)
        { if (Ship.OwnerEmpireId==Player&&Ship.Hull>0) { OwnedSystems.Add(Ship.SystemId); } }
        for (const auto& Planet : State.Planets)
        { if (Planet.OwnerEmpireId==Player&&!Planet.bDestroyed) { OwnedSystems.Add(Planet.SystemId); } }
        for(const auto& System:State.Systems)
        {
            auto* Button=Marker(SystemButtons,System.Id,false);const FVector2D Point=Project(FVector2D(System.X,System.Y));
            if(Point.X<0||Point.Y<0||Point.X>176||Point.Y>176)continue;
            VisibleSystems.Add(System.Id);PlaceMarker(Button,Point-FVector2D(8));SetRadarVisibility(Button,ESlateVisibility::Visible);
            const bool bSelected=System.Id==Shell->GetSelectedSystemId();
            Button->SetColorAndOpacity(bSelected?FPaxUiTheme::Amber():OwnedSystems.Contains(System.Id)?FPaxUiTheme::Cyan():FPaxUiTheme::Secondary());
            Tooltip(Button,FString(UTF8_TO_TCHAR(System.Name.c_str()))+TEXT(" · System öffnen"));
        }
    }
    else
    {
        for(const auto& Ship:State.Ships)
        {
            if(!PaxTacticalContacts::Visible(Domain,Player,Ship,ActiveBattle))continue;
            auto* Button=Marker(ShipButtons,Ship.Id,true);const FVector2D Point=Project(FVector2D(Ship.BattleX,Ship.BattleY));
            if(Point.X<0||Point.Y<0||Point.X>176||Point.Y>176)continue;
            VisibleShips.Add(Ship.Id);PlaceMarker(Button,Point-FVector2D(8));
            SetRadarVisibility(Button,Ship.OwnerEmpireId==Player||bMovementTargeting?ESlateVisibility::Visible:ESlateVisibility::HitTestInvisible);
            Button->SetColorAndOpacity(PaxTacticalContacts::Color(Domain,Player,Ship.OwnerEmpireId));
            Tooltip(Button,FString::Printf(TEXT("Schiff #%d%s"),Ship.Id,Ship.OwnerEmpireId==Player?TEXT(" · auswählen"):TEXT(" · Sensorkontakt")));
        }
    }
    for(auto& Pair:SystemButtons)if(!VisibleSystems.Contains(Pair.Key))SetRadarVisibility(Pair.Value.Get(),ESlateVisibility::Collapsed);
    for(auto& Pair:ShipButtons)if(!VisibleShips.Contains(Pair.Key))SetRadarVisibility(Pair.Value.Get(),ESlateVisibility::Collapsed);
    Tooltip(this,bMovementTargeting&&ActiveBattle?TEXT("Manöverziel im Radar antippen."):TEXT("Stern öffnen · eigenes Gefechtsschiff auswählen."));
}
void UPaxTacticalRadarWidget::Pick(UPaxShellActionButton* Button)
{
    if(!Shell||!Campaign||!Campaign->GetCampaign()||!Button)return;
    auto* PC=Cast<APaxGalaxyPlayerController>(Shell->GetOwningPlayer());if(!PC)return;
    if(Button->Action==TEXT("RadarSystem"))
    {if(Campaign->GetCampaign()->FindSystem(Button->Id))PC->ShowCampaignSystem(Button->Id);return;}
    const auto* Ship=Campaign->GetCampaign()->FindShip(Button->Id);
    if(!Ship||!PaxTacticalContacts::Visible(*Campaign->GetCampaign(),Campaign->GetPlayerEmpireId(),*Ship,ActiveBattle))return;
    if(bMovementTargeting&&ActiveBattle){OnBattlePoint.ExecuteIfBound(Ship->BattleX,Ship->BattleY);return;}
    if(Ship->OwnerEmpireId==Campaign->GetPlayerEmpireId())PC->SelectCampaignShips({Ship->Id});
}
FReply UPaxTacticalRadarWidget::NativeOnMouseButtonDown(const FGeometry& Geometry,const FPointerEvent& Event)
{
    if(bMovementTargeting&&ActiveBattle&&Event.GetEffectingButton()==EKeys::LeftMouseButton)
    {
        const auto Point=Geometry.AbsoluteToLocal(Event.GetScreenSpacePosition());
        const double X=FMath::Clamp((Point.X-8.)/160.,0.,1.),Y=FMath::Clamp((168.-Point.Y)/160.,0.,1.);
        OnBattlePoint.ExecuteIfBound(FMath::RoundToInt(MapBounds.Min.X+X*MapBounds.GetSize().X),FMath::RoundToInt(MapBounds.Min.Y+Y*MapBounds.GetSize().Y));
        return FReply::Handled();
    }
    return Super::NativeOnMouseButtonDown(Geometry,Event);
}
int32 UPaxTacticalRadarWidget::NativePaint(const FPaintArgs& Args,const FGeometry& Geometry,const FSlateRect& Rect,FSlateWindowElementList& Elements,int32 Layer,const FWidgetStyle& Style,bool bEnabled) const
{
    const int32 Base=Super::NativePaint(Args,Geometry,Rect,Elements,Layer,Style,bEnabled);
    const FLinearColor Grid=FPaxUiTheme::Secondary().CopyWithNewOpacity(.18f);
    for(float Position:{8.f,48.f,88.f,128.f,168.f})
    {
        FSlateDrawElement::MakeLines(Elements,Base,Geometry.ToPaintGeometry(),{FVector2D(Position,8),FVector2D(Position,168)},ESlateDrawEffect::None,Grid,true,1.f);
        FSlateDrawElement::MakeLines(Elements,Base,Geometry.ToPaintGeometry(),{FVector2D(8,Position),FVector2D(168,Position)},ESlateDrawEffect::None,Grid,true,1.f);
    }
    const FLinearColor Mark=bMovementTargeting?FPaxUiTheme::Amber():FPaxUiTheme::Cyan();
    FSlateDrawElement::MakeLines(Elements,Base+1,Geometry.ToPaintGeometry(),{FVector2D(80,88),FVector2D(96,88)},ESlateDrawEffect::None,Mark,true,1.f);
    FSlateDrawElement::MakeLines(Elements,Base+1,Geometry.ToPaintGeometry(),{FVector2D(88,80),FVector2D(88,96)},ESlateDrawEffect::None,Mark,true,1.f);
    return Base+1;
}
FReply UPaxTacticalRadarWidget::NativeOnTouchStarted(const FGeometry& Geometry,const FPointerEvent& Event)
{
    if(bMovementTargeting&&ActiveBattle)
    {
        const auto Point=Geometry.AbsoluteToLocal(Event.GetScreenSpacePosition());
        const double X=FMath::Clamp((Point.X-8.)/160.,0.,1.),Y=FMath::Clamp((168.-Point.Y)/160.,0.,1.);
        OnBattlePoint.ExecuteIfBound(FMath::RoundToInt(MapBounds.Min.X+X*MapBounds.GetSize().X),FMath::RoundToInt(MapBounds.Min.Y+Y*MapBounds.GetSize().Y));
        return FReply::Handled();
    }
    return Super::NativeOnTouchStarted(Geometry,Event);
}

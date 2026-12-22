#include "PaxHullPanel.h"
#include "PaxInterfacePaint.h"
#include "PaxUiMotion.h"
#include "PaxUiTheme.h"
#include "Components/BorderSlot.h"
#include "Framework/Application/SlateApplication.h"
#include "Widgets/Layout/SBorder.h"

namespace
{
class SPaxHullPanel final : public SBorder
{
public:
    void Construct(const SBorder::FArguments& Args,UPaxHullPanel* InOwner)
    {
        Owner=InOwner;SBorder::Construct(Args);SetCanTick(false);
    }
    virtual void OnMouseEnter(const FGeometry& Geometry,const FPointerEvent& Event) override
    {
        SBorder::OnMouseEnter(Geometry,Event);
        if(Owner.IsValid()&&Owner->IsHoverReactive()){AimHover(true);}
    }
    virtual void OnMouseLeave(const FPointerEvent& Event) override
    {
        SBorder::OnMouseLeave(Event);
        if(Owner.IsValid()&&Owner->IsHoverReactive()){AimHover(false);}
    }
    /** Context light is dimmer than hover; the stronger of the two wins. */
    void SetFocusContext(bool bValue)
    {
        if(bContext==bValue)return;
        bContext=bValue;
        if(ContextFade.Aim(bValue,PaxUiMotion::MotionEnabled(),FSlateApplication::Get().GetCurrentTime())){EnsureTicking();}
        Invalidate(EInvalidateWidgetReason::Paint);
    }
    virtual int32 OnPaint(const FPaintArgs& Args,const FGeometry& Geometry,const FSlateRect& Culling,
        FSlateWindowElementList& Out,int32 Layer,const FWidgetStyle& Style,bool bParentEnabled) const override
    {
        const auto* Brush=GetBorderImage();
        if(!Brush||Brush->DrawAs!=ESlateBrushDrawType::RoundedBox||Brush->OutlineSettings.Width<=0)
            return SBorder::OnPaint(Args,Geometry,Culling,Out,Layer,Style,bParentEnabled);
        const bool bAnimated=PaxUiMotion::MotionEnabled();
        const float Pulse=ValuePulse();
        const float Glow=FMath::Max3(Fade.Pose(bAnimated),ContextFade.Pose(bAnimated)*.55f,Pulse);
        const FLinearColor Tint=GetBorderBackgroundColor().GetColor(Style)*Style.GetColorAndOpacityTint();
        const FLinearColor Edge=Brush->OutlineSettings.Color.GetColor(Style)*Tint;
        const FLinearColor EdgePulse=FMath::Lerp(Edge,FPaxUiTheme::Cyan()*Tint,FMath::Clamp(Pulse*.8f,0.f,1.f));
        const FLinearColor Fill=Brush->TintColor.GetColor(Style)*Tint;
        const bool bEnabled=ShouldBeEnabled(bParentEnabled);
        FSlateBrush Frame;
        const bool bMeshyFrame=FPaxUiTheme::MeshyArt(TEXT("T_MeshyPanelFrame"),Frame);
        // Draw the frame art as a slim trim inside the panel's own padding so the
        // frame line always encloses the content instead of scaling with the panel
        // size. Panels with very thin padding keep the procedural hull plate.
        const FVector2f Trim=PaxPanelFrameTrim(Owner.IsValid()?Owner->GetPadding():FMargin(0.f));
        const bool bTrimmedFrame=bMeshyFrame&&Trim.X>0.f;
        const int32 ContentLayer=bTrimmedFrame
            ?PaxInterfacePaint::MeshyPlate(Out,Layer,Geometry,Frame,bEnabled?Tint:FLinearColor(.55f,.60f,.66f,Tint.A*.55f),
                EdgePulse,false,false,Glow,Pulse,true,1.f,0.f,Trim.X,Trim.Y)
            :PaxInterfacePaint::Hull(Out,Layer,Geometry,Fill,EdgePulse,false,false,bEnabled,true,&PaintCache,1.f,0.f,Glow);
        return SCompoundWidget::OnPaint(Args,Geometry,Culling,Out,ContentLayer,Style,bParentEnabled);
    }
private:
    /** The shared fades own the poses; this class only owns their tick. */
    void AimHover(bool bForward)
    {
        if(Fade.Aim(bForward,PaxUiMotion::MotionEnabled(),FSlateApplication::Get().GetCurrentTime())){EnsureTicking();}
        Invalidate(EInvalidateWidgetReason::Paint);
    }
    EActiveTimerReturnType AdvancePaint(double Now,float)
    {
        const bool bAnimated=PaxUiMotion::MotionEnabled();
        const bool bHover=Fade.Advance(Now,bAnimated);
        const bool bContextRunning=ContextFade.Advance(Now,bAnimated);
        const bool bPulse=PulseStart>=0.&&Now-PulseStart<PaxUiMotion::ValuePulseSeconds();
        if(PulseStart>=0.&&!bPulse){PulseStart=-1.;}
        Invalidate(EInvalidateWidgetReason::Paint);
        if(bHover||bContextRunning||bPulse){return EActiveTimerReturnType::Continue;}
        PaintTimer.Reset();
        return EActiveTimerReturnType::Stop;
    }
    void EnsureTicking()
    {
        if(!PaintTimer.IsValid())PaintTimer=RegisterActiveTimer(0.f,FWidgetActiveTimerDelegate::CreateSP(this,&SPaxHullPanel::AdvancePaint));
    }
public:
    void PulseValue()
    {
        PulseStart=FSlateApplication::Get().GetCurrentTime();
        EnsureTicking();
        Invalidate(EInvalidateWidgetReason::Paint);
    }
    bool IsPulsing() const { return PulseStart>=0.; }
private:
    float ValuePulse() const
    {
        if(PulseStart<0.){return 0.f;}
        const double Now=FSlateApplication::Get().GetCurrentTime();
        return Now-PulseStart<PaxUiMotion::ValuePulseSeconds()?PaxUiMotion::ValuePulseBlend(Now-PulseStart):0.f;
    }
public:
    TWeakObjectPtr<UPaxHullPanel> Owner;
    PaxUiMotion::FPaxHoverFade Fade,ContextFade;
    double PulseStart=-1.;
    bool bContext=false;
    TWeakPtr<FActiveTimerHandle> PaintTimer;
    mutable PaxInterfacePaint::FHullPaintCache PaintCache;
};
}
namespace
{
/** Gap between the frame trim and the content rect, in slate units. */
constexpr float PaxPanelFrameClearance = 2.f;
/** Below this thickness the frame art is not readable; the procedural plate is used. */
constexpr float PaxPanelFrameMinTrim = 6.f;
}

FVector2f PaxPanelFrameTrim(const FMargin& Padding)
{
    const float X=FMath::Min(Padding.Left,Padding.Right)-PaxPanelFrameClearance;
    const float Y=FMath::Min(Padding.Top,Padding.Bottom)-PaxPanelFrameClearance;
    return X>=PaxPanelFrameMinTrim&&Y>=PaxPanelFrameMinTrim?FVector2f(X,Y):FVector2f(0.f,0.f);
}

void UPaxHullPanel::PulseValue()
{
    if(auto* Hull=static_cast<SPaxHullPanel*>(MyBorder.Get())){Hull->PulseValue();}
}

bool UPaxHullPanel::IsValuePulseActive() const
{
    const auto* Hull=static_cast<const SPaxHullPanel*>(MyBorder.Get());
    return Hull&&Hull->IsPulsing();
}

void UPaxHullPanel::SetFocusContext(bool bValue)
{
    if(bFocusContext==bValue)return;
    bFocusContext=bValue;
    if(auto* Hull=static_cast<SPaxHullPanel*>(MyBorder.Get())){Hull->SetFocusContext(bValue);}
}

TSharedRef<SWidget> UPaxHullPanel::RebuildWidget()
{
    MyBorder=SNew(SPaxHullPanel,this);
    if(GetChildrenCount()>0)CastChecked<UBorderSlot>(GetContentSlot())->BuildSlot(MyBorder.ToSharedRef());
    return MyBorder.ToSharedRef();
}

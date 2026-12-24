#include "PaxShellActionButton.h"
#include "PaxAppShellWidget.h"
#include "PaxGameAudioSubsystem.h"
#include "PaxInterfacePaint.h"
#include "PaxUiMotion.h"
#include "PaxUiTheme.h"
#include "Components/ButtonSlot.h"
#include "Widgets/Input/SButton.h"
#include "Input/CursorReply.h"

namespace
{
class SPaxHullButton final : public SButton
{
public:
    void Construct(const SButton::FArguments& Args,UPaxShellActionButton* InOwner)
    {
        Owner=InOwner;SButton::Construct(Args);SetCanTick(false);
    }
    virtual FCursorReply OnCursorQuery(const FGeometry& Geometry,const FPointerEvent& Event) const override
    {
        if(const UPaxShellActionButton* Button=Owner.Get())
        {
            const TOptional<EMouseCursor::Type> Override=Button->GetCursorOverride();
            if(Override.IsSet()){return FCursorReply::Cursor(Override.GetValue());}
        }
        return FCursorReply::Cursor(IsEnabled()?EMouseCursor::Hand:EMouseCursor::SlashedCircle);
    }
    virtual void OnMouseEnter(const FGeometry& Geometry,const FPointerEvent& Event) override
    {SButton::OnMouseEnter(Geometry,Event);Animate(true);}
    virtual void OnMouseLeave(const FPointerEvent& Event) override
    {SButton::OnMouseLeave(Event);Animate(HasKeyboardFocus());}
    virtual FReply OnMouseButtonDown(const FGeometry& Geometry,const FPointerEvent& Event) override
    {
        FReply Reply=SButton::OnMouseButtonDown(Geometry,Event);
        // Pointer and touch use the same command as a focused keyboard/gamepad
        // press. Move the shared focus to that row so the next D-pad/arrow step
        // continues from the control the player actually touched.
        if(IsEnabled()&&Reply.IsEventHandled()&&(Event.IsTouchEvent()||Event.GetEffectingButton()==EKeys::LeftMouseButton))
        {
            // A rail row survives the screen change and reclaims focus from the
            // shell root; content rows keep the ordinary direct pointer focus.
            if(Owner.IsValid())
            {
                if(auto* Shell=Owner->GetTypedOuter<UPaxAppShellWidget>(); Shell&&Shell->IsNavigationButton(Owner.Get()))
                { Shell->ArmPointerFocus(Owner.Get()); }
            }
            return Reply.SetUserFocus(SharedThis(this),EFocusCause::Mouse);
        }
        return Reply;
    }
    virtual FReply OnKeyDown(const FGeometry& Geometry,const FKeyEvent& Event) override
    {
        // Held Enter/Space repeats must never re-activate the row. Only the initial
        // press counts; the shell then decides between running and holding it.
        if(Event.IsRepeat()&&(Event.GetKey()==EKeys::Enter||Event.GetKey()==EKeys::SpaceBar))
        {return FReply::Handled();}
        return SButton::OnKeyDown(Geometry,Event);
    }
    virtual FReply OnFocusReceived(const FGeometry& Geometry,const FFocusEvent& Event) override
    {
        const FReply Reply=SButton::OnFocusReceived(Geometry,Event);Animate(true);
        // Mouse focus already has hover and click; Navigation is the gamepad/keyboard
        // path and must sound even when the cursor sits over another surface.
        if(Event.GetCause()==EFocusCause::Navigation&&Owner.IsValid()){Owner->NotifyFocus();}
        return Reply;
    }
    virtual void OnFocusLost(const FFocusEvent& Event) override
    {
        SButton::OnFocusLost(Event);Animate(IsHovered());
        // Clear the card context only when focus left the interface entirely; moving to
        // another row re-lights its own card, so a same-card move never flickers.
        if(Owner.IsValid()&&!FSlateApplication::Get().GetKeyboardFocusedWidget().IsValid())
        {
            if(auto* Shell=Owner->GetTypedOuter<UPaxAppShellWidget>()){Shell->FocusCardOf(nullptr);}
        }
    }
    virtual int32 OnPaint(const FPaintArgs& Args,const FGeometry& Geometry,const FSlateRect& Culling,
        FSlateWindowElementList& Out,int32 Layer,const FWidgetStyle& PaintStyle,bool bParentEnabled) const override
    {
        const auto* Button=Owner.Get();
        const bool bEnabled=ShouldBeEnabled(bParentEnabled);
        const auto* Brush=!bEnabled&&Button?&Button->GetStyle().Disabled:GetBorderImage();
        if(!Brush||Brush->DrawAs!=ESlateBrushDrawType::RoundedBox)
            return SButton::OnPaint(Args,Geometry,Culling,Out,Layer,PaintStyle,bParentEnabled);
        const FLinearColor Tint=GetBorderBackgroundColor().GetColor(PaintStyle)*PaintStyle.GetColorAndOpacityTint();
        const bool bHovered=IsHovered()||HasKeyboardFocus();
        const bool bAnimated=PaxUiMotion::MotionEnabled();
        const float Blend=Fade.Pose(bAnimated);
        const float PressBlend=PressFade.Pose(bAnimated);
        // A released button keeps its press pose until the fade has unwound.
        const bool bPressing=IsPressed()||PressBlend>.001f;
        const auto& Normal=Button?Button->GetStyle().Normal:*Brush;
        const auto& Hover=Button?Button->GetStyle().Hovered:*Brush;
        const FLinearColor Fill=!bEnabled||IsPressed()?Brush->TintColor.GetColor(PaintStyle):FMath::Lerp(Normal.TintColor.GetColor(PaintStyle),Hover.TintColor.GetColor(PaintStyle),Blend);
        const FLinearColor Edge=!bEnabled||IsPressed()?Brush->OutlineSettings.Color.GetColor(PaintStyle):FMath::Lerp(Normal.OutlineSettings.Color.GetColor(PaintStyle),Hover.OutlineSettings.Color.GetColor(PaintStyle),Blend);
        // The value pulse is a brightness/edge flash on the existing plate: no layout,
        // no scale, and it fades out on the shared curve.
        const float Pulse=ValuePulse();
        const FLinearColor FillPulse=Fill*Tint*(1.f+.16f*Pulse);
        const FLinearColor EdgePulse=FMath::Lerp(Edge*Tint,FPaxUiTheme::Cyan()*Tint,FMath::Clamp(Pulse*.9f,0.f,1.f));
        // Interaction feedback from the shared table: the plate grows and lifts on
        // hover, sinks on press, stays neutral when motion is reduced or disabled.
        const float PlateScale=PaxUiMotion::StateScale(bHovered,bPressing,bEnabled,Blend,PressBlend);
        const float PlateLift=PaxUiMotion::StateLift(bHovered,bPressing,bEnabled,Blend,PressBlend);
        const bool bFocused=HasKeyboardFocus();
        FSlateBrush Plate;
        const bool bMeshyPlate=Button&&Button->UsesMeshyFace()&&FPaxUiTheme::MeshyArt(TEXT("T_MeshyButtonFace"),Plate);
        const FLinearColor PlateTint=bEnabled?Tint:FillPulse;
        const FLinearColor PlateEdge=bEnabled?EdgePulse:FillPulse;
        // The face art carries a square console frame (rim, internal line, corner
        // sparks). Stretched across a wide row its internal line lands inside the
        // caption, so it is nine-sliced into a slim trim inside the shell's own caption
        // inset (same rule as the panel frame, shared constants in the header): all
        // ornament ink stays in the outer ~3.5 px horizontally and ~2 px vertically,
        // and captions start on clean plate at every button width. The panel-only
        // centre markers are left off.
        const int32 ContentLayer=bMeshyPlate
            ?PaxInterfacePaint::MeshyPlate(Out,Layer,Geometry,Plate,PlateTint,PlateEdge,bPressing,bFocused,
                Blend,Pulse,false,PlateScale,PlateLift,PaxShellButtonFaceTrimX,PaxShellButtonFaceTrimY,false)
            :PaxInterfacePaint::Hull(Out,Layer,Geometry,FillPulse,EdgePulse,bPressing,
                bEnabled&&(Blend>.01f||bFocused||Pulse>.01f||Brush->OutlineSettings.Width>1.25f),bEnabled,false,&PaintCache,
                PlateScale,PlateLift,FMath::Max(Blend,Pulse),bFocused);
        // Icons live in retained layout slots, never on top of labels.
        FWidgetStyle ContentStyle=PaintStyle;
        if(!bEnabled)ContentStyle.BlendColorAndOpacityTint(FLinearColor(1,1,1,.4f));
        return SCompoundWidget::OnPaint(Args,Geometry,Culling,Out,ContentLayer,ContentStyle,bEnabled);
    }
private:
    /** Two shared fades own the poses; this class only owns their tick. */
    void Animate(bool bForward)
    {
        if(Fade.Aim(bForward&&IsEnabled(),PaxUiMotion::MotionEnabled(),FSlateApplication::Get().GetCurrentTime())){EnsureTicking();}
        Invalidate(EInvalidateWidgetReason::Paint);
    }
public:
    void AnimatePress(bool bDown)
    {
        if(PressFade.Aim(bDown,PaxUiMotion::MotionEnabled(),FSlateApplication::Get().GetCurrentTime(),EPaxMotion::Press)){EnsureTicking();}
        Invalidate(EInvalidateWidgetReason::Paint);
    }
    /** A held control pulses once per real change; this start time never stacks. */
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
    EActiveTimerReturnType AdvancePaint(double Now,float)
    {
        const bool bAnimated=PaxUiMotion::MotionEnabled();
        const bool bHover=Fade.Advance(Now,bAnimated);
        const bool bPress=PressFade.Advance(Now,bAnimated);
        const bool bPulse=PulseStart>=0.&&Now-PulseStart<PaxUiMotion::ValuePulseSeconds();
        if(PulseStart>=0.&&!bPulse){PulseStart=-1.;}
        // Explicitly dirty only this control, including with global invalidation.
        Invalidate(EInvalidateWidgetReason::Paint);
        if(bHover||bPress||bPulse){return EActiveTimerReturnType::Continue;}
        PaintTimer.Reset();
        return EActiveTimerReturnType::Stop;
    }
    void EnsureTicking()
    {
        if(!PaintTimer.IsValid())PaintTimer=RegisterActiveTimer(0.f,FWidgetActiveTimerDelegate::CreateSP(this,&SPaxHullButton::AdvancePaint));
    }
    TWeakObjectPtr<UPaxShellActionButton> Owner;
    PaxUiMotion::FPaxHoverFade Fade,PressFade;
    double PulseStart=-1.;
    TWeakPtr<FActiveTimerHandle> PaintTimer;
    mutable PaxInterfacePaint::FHullPaintCache PaintCache;
};
}
TSharedRef<SWidget> UPaxShellActionButton::RebuildWidget()
{
    MyButton=SNew(SPaxHullButton,this)
        .OnClicked(FOnClicked::CreateUObject(this,&UPaxShellActionButton::SlateHandleUserClicked))
        .OnPressed(BIND_UOBJECT_DELEGATE(FSimpleDelegate,SlateHandlePressed))
        .OnReleased(BIND_UOBJECT_DELEGATE(FSimpleDelegate,SlateHandleReleased))
        .OnHovered_UObject(this,&ThisClass::SlateHandleHovered)
        .OnUnhovered_UObject(this,&ThisClass::SlateHandleUnhovered)
        .OnReceivedFocus_UObject(this,&ThisClass::SlateHandleOnReceivedFocus)
        .OnLostFocus_UObject(this,&ThisClass::SlateHandleOnLostFocus)
        .OnSlateButtonDragDetected(BIND_UOBJECT_DELEGATE(FOnDragDetected,SlateHandleDragDetected))
        .OnSlateButtonDragEnter(BIND_UOBJECT_DELEGATE(FOnDragEnter,SlateHandleDragEnter))
        .OnSlateButtonDragLeave(BIND_UOBJECT_DELEGATE(FOnDragLeave,SlateHandleDragLeave))
        .OnSlateButtonDragOver(BIND_UOBJECT_DELEGATE(FOnDragOver,SlateHandleDragOver))
        .OnSlateButtonDrop(BIND_UOBJECT_DELEGATE(FOnDrop,SlateHandleDrop))
        .ButtonStyle(&GetStyle()).ClickMethod(GetClickMethod()).TouchMethod(GetTouchMethod())
        .PressMethod(GetPressMethod()).IsFocusable(GetIsFocusable()).AllowDragDrop(bAllowDragDrop);
    if(GetChildrenCount()>0)CastChecked<UButtonSlot>(GetContentSlot())->BuildSlot(MyButton.ToSharedRef());
    return MyButton.ToSharedRef();
}

void UPaxShellActionButton::InitializeAction(FName InAction, int32 InId, int32 InAux)
{
    Action = InAction;
    Id = InId;
    Aux = InAux;
    OnClicked.AddUniqueDynamic(this, &UPaxShellActionButton::DispatchAction);
    OnHovered.AddUniqueDynamic(this, &UPaxShellActionButton::DispatchHover);
    OnPressed.AddUniqueDynamic(this, &UPaxShellActionButton::DispatchPressDown);
    OnReleased.AddUniqueDynamic(this, &UPaxShellActionButton::DispatchPressUp);
}

void UPaxShellActionButton::DispatchPressDown()
{
    if(auto* Hull=static_cast<SPaxHullButton*>(MyButton.Get())){Hull->AnimatePress(true);}
}

void UPaxShellActionButton::DispatchPressUp()
{
    if(auto* Hull=static_cast<SPaxHullButton*>(MyButton.Get())){Hull->AnimatePress(false);}
}

void UPaxShellActionButton::PulseValue()
{
    if(auto* Hull=static_cast<SPaxHullButton*>(MyButton.Get())){Hull->PulseValue();}
}

bool UPaxShellActionButton::IsValuePulseActive() const
{
    const auto* Hull=static_cast<const SPaxHullButton*>(MyButton.Get());
    return Hull&&Hull->IsPulsing();
}

FReply UPaxShellActionButton::SlateHandleUserClicked()
{
    auto* Shell=GetTypedOuter<UPaxAppShellWidget>();
    if(Shell)
    {
        if(Shell->BufferUserPress(this)){return FReply::Handled();}
    }
    OnClicked.Broadcast();
    // A pointer press focuses this row before the action runs. A front-end
    // screen change can leave that focus on the shell root, where the ordinary
    // D-pad navigation has no starting row. Keep the shared focus on the row the
    // player actually touched, but never steal it back from a modal or from the
    // strategy viewport, which deliberately owns focus on map/battle screens.
    if(Shell&&Shell->GetScreen()<EPaxAppScreen::Galaxy&&MyButton.IsValid()&&GetIsEnabled()&&IsVisible()
        &&FSlateApplication::Get().GetKeyboardFocusedWidget()==Shell->TakeWidget())
    {
        FSlateApplication::Get().SetKeyboardFocus(MyButton,EFocusCause::Mouse);
    }
    return FReply::Handled();
}

void UPaxShellActionButton::BroadcastUserAction()
{
    OnClicked.Broadcast();
}

void UPaxShellActionButton::DispatchAction()
{
    if(auto* Audio=UPaxGameAudioSubsystem::Get(this)){Audio->NotifyClick(Action,Id);}
    if(auto* Shell=GetTypedOuter<UPaxAppShellWidget>()){Shell->PlayHaptic(PaxHaptics::EKind::Confirm);}
    Activated.ExecuteIfBound(this);
}

void UPaxShellActionButton::DispatchHover()
{
    if(GetIsEnabled()){if(auto* Audio=UPaxGameAudioSubsystem::Get(this)){Audio->NotifyHover(Action,Id);}}
}

void UPaxShellActionButton::NotifyFocus()
{
    if(GetIsEnabled()){if(auto* Audio=UPaxGameAudioSubsystem::Get(this)){Audio->NotifyFocus(Action,Id);}}
    // Navigation focus is the input path worth remembering and worth lighting the
    // parent card for; pointer focus already has hover feedback.
    if(auto* Shell=GetTypedOuter<UPaxAppShellWidget>())
    {
        Shell->RememberFocusedRow(this);
        Shell->FocusCardOf(this);
        Shell->PlayHaptic(PaxHaptics::EKind::Focus);
        Shell->RevealFocusedRow(this);
    }
}

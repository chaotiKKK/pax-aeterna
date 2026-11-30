#include "Misc/AutomationTest.h"

#include "PaxShellActionButton.h"
#include "PaxUiTestSettings.h"
#include "PaxUiTheme.h"
#include "Components/ButtonSlot.h"
#include "Components/TextBlock.h"
#include "Engine/Engine.h"
#include "Framework/Application/SlateApplication.h"
#include "Input/Events.h"
#include "InputCoreTypes.h"
#include "Misc/ScopeExit.h"
#include "Rendering/DrawElements.h"
#include "SlateGlobals.h"
#include "UObject/StrongObjectPtr.h"
#include "Widgets/SVirtualWindow.h"

namespace
{
struct FButtonPaintFrame
{
    TArray<FColor> Colors;
    int32 HullDrawCount=0;
    bool bCached=false;

    void Read(const FSlateDrawElementMap& Elements)
    {
        for(const auto& Hull:Elements.Get<static_cast<uint8>(EElementType::ET_CustomVerts)>())
        {
            ++HullDrawCount;
            for(const auto& Vertex:Hull.Vertices)Colors.Add(Vertex.Color);
        }
    }
};

FButtonPaintFrame ReadButtonPaint(const SWindow& Window,const SWidget& Button)
{
    FButtonPaintFrame Result;
    for(const auto& Cached:Window.GetCachedElements().GetCachedElementLists())
    {
        if(!Cached||Cached->OwningWidget!=&Button)continue;
        Result.bCached=true;
        Result.Read(Cached->DrawElements);
    }
    return Result;
}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxRetroButtonPaintTest,"Pax.Campaign.UI.RetroButtonPaintAndFocus",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FPaxRetroButtonPaintTest::RunTest(const FString&)
{
    if(!GEngine||!FSlateApplication::IsInitialized())return false;
    auto& Slate=FSlateApplication::Get();
    if(!TestTrue(TEXT("Standalone Slate paint on the game thread"),IsInGameThread()&&!Slate.IsTicking()&&Slate.GetRenderer()!=nullptr))return false;

    TStrongObjectPtr<UGameUserSettings> PreviousSettings(GEngine->GameUserSettings);
    TStrongObjectPtr<UPaxUiTestSettings> Settings(NewObject<UPaxUiTestSettings>());
    GEngine->GameUserSettings=Settings.Get();
    Settings->SetInterfaceTheme(0);
    Settings->SetReducedMenuMotion(false);
    const bool bPreviousInvalidation=GSlateEnableGlobalInvalidation;
    const auto PreviousFocus=Slate.GetKeyboardFocusedWidget();
    ON_SCOPE_EXIT
    {
        Slate.ClearKeyboardFocus();
        Slate.ToggleGlobalInvalidation(bPreviousInvalidation);
        GEngine->GameUserSettings=PreviousSettings.Get();
        if(PreviousFocus)Slate.SetKeyboardFocus(PreviousFocus);
    };
    Slate.ToggleGlobalInvalidation(true);

    TStrongObjectPtr<UPaxShellActionButton> Button(NewObject<UPaxShellActionButton>());
    Button->InitializeAction(TEXT("Ready"),9);
    FPaxUiTheme::ApplyButton(Button.Get(),EPaxUiTone::Action);
    auto* Label=NewObject<UTextBlock>(Button.Get());
    Label->SetText(FText::FromString(TEXT("Bereit")));
    Label->SetJustification(ETextJustify::Left);
    FPaxUiTheme::ApplyText(Label,14);
    Button->SetContent(Label);
    auto* Content=CastChecked<UButtonSlot>(Button->GetContentSlot());
    Content->SetHorizontalAlignment(HAlign_Fill);
    Content->SetPadding(FMargin(10,6));
    const auto SlateButton=Button->TakeWidget();
    const auto Window=SNew(SVirtualWindow).Size(FVector2D(280,48));
    Window->SetContent(SlateButton);
    Window->SetAllowFastUpdate(true);
    Slate.RegisterVirtualWindow(Window);
    ON_SCOPE_EXIT {Slate.ClearKeyboardFocus();Slate.UnregisterVirtualWindow(Window);};

    // Mark public Slate timers ready without advancing the app clock. The two
    // virtual paints exercise cache invalidation on the next frame with stable
    // timestamps, without a sleep or a GPU readback.
    const double Start=Slate.GetCurrentTime();
    auto Paint=[&](double Offset)
    {
        Slate.Tick(ESlateTickType::Widgets);
        Window->ProcessWindowInvalidation();
        Window->SlatePrepass(1.f);
        FSlateWindowElementList Elements(Window);
        Window->PaintWindow(Start+Offset,.016f,Elements,FWidgetStyle(),true);
        return ReadButtonPaint(Window.Get(),SlateButton.Get());
    };
    const auto Idle=Paint(0.);
    if(!TestTrue(TEXT("The real button submitted a cached hull for Slate to render"),
        Idle.bCached&&Idle.HullDrawCount==1&&!Idle.Colors.IsEmpty()))return false;
    const FVector2D Desired(SlateButton->GetDesiredSize());
    const FVector2D Allotted(SlateButton->GetCachedGeometry().GetLocalSize());
    const FVector2D LabelPlacement(Label->GetCachedGeometry().GetAbsolutePosition());

    const TSet<FKey> NoButtons;
    const FPointerEvent Pointer(FSlateApplicationBase::CursorPointerIndex,FVector2D(24,24),FVector2D(24,24),
        NoButtons,FKey(),0.f,FModifierKeysState());
    const auto PointerEnter=[&]{SlateButton->OnMouseEnter(SlateButton->GetCachedGeometry(),Pointer);};
    const auto PointerLeave=[&]{SlateButton->OnMouseLeave(Pointer);};
    PointerEnter();
    TestTrue(TEXT("Mouse hover starts an active paint timer"),SlateButton->IsHovered()&&SlateButton->HasActiveTimers());
    Paint(0.);
    Paint(.040);
    const auto Middle=Paint(.041);
    Paint(.170);
    const auto Hovered=Paint(.171);
    TestTrue(TEXT("Hover repaints intermediate and finished geometry through the Slate cache"),
        Middle.bCached&&Hovered.bCached&&!Middle.Colors.IsEmpty()&&!Hovered.Colors.IsEmpty()
        &&Idle.Colors!=Middle.Colors&&Middle.Colors!=Hovered.Colors);
    TestEqual(TEXT("A wide left-aligned text action draws only its hull"),Hovered.HullDrawCount,1);
    TestFalse(TEXT("The hover timer stops after its paint transition"),SlateButton->HasActiveTimers());

    Settings->SetReducedMenuMotion(true);
    PointerLeave();
    const auto ReducedIdle=Paint(.180);
    PointerEnter();
    const auto ReducedHover=Paint(.181);
    TestTrue(TEXT("Reduced motion reaches the same rendered idle and hover colors immediately"),
        ReducedIdle.Colors==Idle.Colors&&ReducedHover.Colors==Hovered.Colors&&!SlateButton->HasActiveTimers());
    PointerLeave();
    TestTrue(TEXT("The button accepts real keyboard focus"),Slate.SetKeyboardFocus(SlateButton,EFocusCause::SetDirectly));
    const auto Focused=Paint(.183);
    TestTrue(TEXT("Focus visibly paints the same button without changing its layout"),
        !Focused.Colors.IsEmpty()&&Focused.Colors!=Idle.Colors&&Slate.GetKeyboardFocusedWidget()==SlateButton
        &&FVector2D(SlateButton->GetDesiredSize())==Desired&&FVector2D(SlateButton->GetCachedGeometry().GetLocalSize())==Allotted
        &&FVector2D(Label->GetCachedGeometry().GetAbsolutePosition())==LabelPlacement);
    Slate.ClearKeyboardFocus();
    const auto Unfocused=Paint(.184);
    TestTrue(TEXT("Focus loss restores the previous normal appearance"),Unfocused.Colors==Idle.Colors);

    // Vary only the disabled style. Actual draw output must follow that style
    // when disabled and ignore both variations when enabled.
    auto DisabledStyle=Button->GetStyle();
    DisabledStyle.Disabled.TintColor=FSlateColor(FLinearColor(.80f,.02f,.02f));
    Button->SetStyle(DisabledStyle);
    const auto EnabledA=Paint(.185);
    Button->SetIsEnabled(false);
    const auto DisabledA=Paint(.186);
    DisabledStyle.Disabled.TintColor=FSlateColor(FLinearColor(.02f,.80f,.02f));
    Button->SetStyle(DisabledStyle);
    const auto DisabledB=Paint(.187);
    Button->SetIsEnabled(true);
    const auto EnabledB=Paint(.188);
    TestTrue(TEXT("Disabled paint uses the disabled brush and the enabled paint stays independent"),
        !DisabledA.Colors.IsEmpty()&&!DisabledB.Colors.IsEmpty()&&DisabledA.Colors!=DisabledB.Colors
        &&EnabledA.Colors==Idle.Colors&&EnabledB.Colors==Idle.Colors);
    TestTrue(TEXT("All button states retain the same desired size and hit area"),
        FVector2D(SlateButton->GetDesiredSize())==Desired&&FVector2D(SlateButton->GetCachedGeometry().GetLocalSize())==Allotted);
    return true;
}

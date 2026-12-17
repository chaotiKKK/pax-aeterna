#include "PaxAppShellWidget.h"

#include "Blueprint/WidgetTree.h"
#include "Components/CheckBox.h"
#include "Components/ComboBoxString.h"
#include "Components/EditableTextBox.h"
#include "Components/Slider.h"
#include "Engine/GameInstance.h"
#include "Framework/Application/SlateApplication.h"
#include "PaxFocusOverlay.h"
#include "PaxGamepadSubsystem.h"
#include "PaxGameAudioSubsystem.h"
#include "PaxGameUserSettings.h"
#include "PaxHullPanel.h"
#include "PaxNativeCueBinder.h"

namespace
{
    /**
     * The engine controls a menu can contain without a Pax wrapper. They all take
     * keyboard focus themselves; this is the whole list the focus language covers.
     */
    bool IsNativeFocusControl(const UWidget* Widget)
    {
        return Widget && (Widget->IsA<UComboBoxString>() || Widget->IsA<UCheckBox>()
            || Widget->IsA<USlider>() || Widget->IsA<UEditableTextBox>());
    }

    /** Focus the player put there with a pad or the keyboard, not a passing programmatic set. */
    bool HasInteractiveFocus(const UWidget* Widget)
    {
        return Widget && (Widget->HasAnyUserFocus() || Widget->HasFocusedDescendants());
    }
}

void UPaxAppShellWidget::NoteNativeCue()
{
    ++NativeCueCount;
}

double UPaxAppShellWidget::CueNow() const
{
    return CueClock >= 0. ? CueClock : FPlatformTime::Seconds();
}

void UPaxAppShellWidget::PlayHaptic(PaxHaptics::EKind Kind, float Scale)
{
    const int32 Index = static_cast<int32>(Kind);
    if (Index < 0 || Index >= static_cast<int32>(PaxHaptics::EKind::Count)) { return; }
    // Navigation can change focus every few frames with a held stick; each kind has
    // its own window so a fast list does not rumble continuously.
    if (!HapticThrottles[Index].Consume(CueNow(), PaxHaptics::ThrottleSeconds(Kind))) { return; }
    ++HapticCount;
    if (HapticSink) { HapticSink(Kind, Scale); return; }
    if (auto* Instance = GetGameInstance())
    {
        if (auto* Pads = Instance->GetSubsystem<UPaxGamepadSubsystem>()) { Pads->PlayHaptic(Kind, Scale); }
    }
}

void UPaxAppShellWidget::PlayAndroidSelectionOrderHaptic(PaxHaptics::EKind Kind, float Scale)
{
    const bool bAndroid = AndroidHapticPlatformOverride >= 0
        ? AndroidHapticPlatformOverride != 0 : PLATFORM_ANDROID != 0;
    const UPaxGameUserSettings* Preferences = UPaxGameUserSettings::GetPaxSettings();
    const bool bSwitchOn = Preferences == nullptr || Preferences->GetCombatImpactEnabled();
    const float Gain = Preferences ? Preferences->GetHapticGain() : 1.f;
    if (!PaxHaptics::SelectionOrderEnabled(bAndroid, bSwitchOn, Gain)) { return; }
    PlayHaptic(Kind, Scale);
}

/**
 * Native controls draw their own focus state, and their default one is invisible at
 * this scale. This mirrors the row/card language: a one pixel ring at a two pixel
 * gap, painted by a separate full-screen leaf, plus the same context light on the
 * enclosing card. Slate focus is polled once per change, never per widget, so the
 * whole page costs one pointer compare per frame.
 */
void UPaxAppShellWidget::TickFocusLanguage()
{
    if (!WidgetTree) { return; }

    const TSharedPtr<SWidget> Focused = FSlateApplication::IsInitialized()
        ? FSlateApplication::Get().GetKeyboardFocusedWidget() : nullptr;

    if (Focused != LastFocusWidget.Pin())
    {
        LastFocusWidget = Focused;
        FocusedNativeControl.Reset();

        if (Focused.IsValid())
        {
            TArray<UWidget*> All;
            WidgetTree->GetAllWidgets(All);
            for (UWidget* Widget : All)
            {
                if (!IsNativeFocusControl(Widget)) { continue; }
                if (Widget->GetCachedWidget() == Focused || HasInteractiveFocus(Widget))
                {
                    FocusedNativeControl = Widget;
                    break;
                }
            }
        }

        if (UWidget* Control = FocusedNativeControl.Get())
        {
            BindNativeCue(Control);
            FocusCardOf(Control);
            bHadNativeFocus = true;
            if (auto* Audio = UPaxGameAudioSubsystem::Get(this))
            {
                Audio->NotifyFocus(Focused->GetType(), 0);
            }
            NoteNativeCue();
            PlayHaptic(PaxHaptics::EKind::Focus);
            // Keyboard/gamepad focus reveals the control; a pointer that already sits
            // on it does not need the deck to move.
            if (!Control->IsHovered()) { RevealFocusedRow(Control); }
        }
        else if (bHadNativeFocus)
        {
            // Only the light this path placed is cleared; a Pax row owns its own.
            FocusCardOf(nullptr);
            bHadNativeFocus = false;
        }
    }

    if (UWidget* Control = FocusedNativeControl.Get())
    {
        if (!Control->IsVisible()) { FocusedNativeControl.Reset(); }
    }

    if (!FocusOverlay) { return; }
    if (UWidget* Control = FocusedNativeControl.Get())
    {
        FocusOverlay->SetTarget(Control->GetCachedGeometry());
    }
    else
    {
        FocusOverlay->ClearTarget();
    }
}

void UPaxAppShellWidget::BindNativeCue(UWidget* Control)
{
    if (!Control || CueBoundControls.Contains(Control)) { return; }
    CueBoundControls.Add(Control);
    auto* Binder = NewObject<UPaxNativeCueBinder>(this);
    Binder->Bind(Control, this);
    NativeCueBinders.Add(Binder);
}

/**
 * Called only by a binder whose own control is focused, so a page rebuild that
 * assigns a combo option or a checkbox state can never cue or pulse a row.
 */
void UPaxAppShellWidget::NoteNativeValue(UWidget* Control, FName Cue)
{
    if (auto* Audio = UPaxGameAudioSubsystem::Get(this)) { Audio->NotifyClick(Cue, 0); }
    NoteNativeCue();
    PlayHaptic(PaxHaptics::EKind::Value);
    ++NativeValuePulseCount;
    for (UWidget* Parent = Control ? Control->GetParent() : nullptr; Parent; Parent = Parent->GetParent())
    {
        if (auto* Panel = Cast<UPaxHullPanel>(Parent))
        {
            Panel->PulseValue();
            break;
        }
    }
}

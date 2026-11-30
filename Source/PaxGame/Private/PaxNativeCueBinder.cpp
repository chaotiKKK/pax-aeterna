#include "PaxNativeCueBinder.h"

#include "PaxAppShellWidget.h"
#include "Components/CheckBox.h"
#include "Components/ComboBoxString.h"
#include "Components/EditableTextBox.h"
#include "Components/Slider.h"

void UPaxNativeCueBinder::Bind(UWidget* InControl, UPaxAppShellWidget* InShell)
{
    Control = InControl;
    Shell = InShell;
    if (auto* Check = Cast<UCheckBox>(InControl))
    {
        Check->OnCheckStateChanged.AddUniqueDynamic(this, &UPaxNativeCueBinder::HandleCheck);
    }
    else if (auto* Combo = Cast<UComboBoxString>(InControl))
    {
        Combo->OnSelectionChanged.AddUniqueDynamic(this, &UPaxNativeCueBinder::HandleChoice);
    }
    else if (auto* Slider = Cast<USlider>(InControl))
    {
        Slider->OnValueChanged.AddUniqueDynamic(this, &UPaxNativeCueBinder::HandleSlide);
    }
    else if (auto* Text = Cast<UEditableTextBox>(InControl))
    {
        Text->OnTextCommitted.AddUniqueDynamic(this, &UPaxNativeCueBinder::HandleText);
    }
}

bool UPaxNativeCueBinder::IsInteracting() const
{
    return Control && Control->IsVisible()
        && (Control->HasAnyUserFocus() || Control->HasFocusedDescendants());
}

void UPaxNativeCueBinder::HandleCheck(bool)
{
    if (IsInteracting() && Shell) { Shell->NoteNativeValue(Control, TEXT("Option")); }
}

void UPaxNativeCueBinder::HandleChoice(FString, ESelectInfo::Type)
{
    if (IsInteracting() && Shell) { Shell->NoteNativeValue(Control, TEXT("Option")); }
}

void UPaxNativeCueBinder::HandleText(const FText&, ETextCommit::Type)
{
    if (IsInteracting() && Shell) { Shell->NoteNativeValue(Control, TEXT("Option")); }
}

void UPaxNativeCueBinder::HandleSlide(float)
{
    if (!IsInteracting() || !Shell) { return; }
    // A held stick changes the value every frame; one cue and one pulse per window.
    if (!Throttle.Consume(Shell->CueNow())) { return; }
    Shell->NoteNativeValue(Control, TEXT("Slider"));
}

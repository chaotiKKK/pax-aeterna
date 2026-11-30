#include "PaxAppShellWidget.h"

#include "PaxInputBuffer.h"
#include "PaxShellActionButton.h"

void UPaxAppShellWidget::BlockUserInputFor(float Seconds)
{
    if (Seconds <= 0.f) { return; }
    InputAcceptAfter = FMath::Max(InputAcceptAfter, CueNow() + Seconds);
}

bool UPaxAppShellWidget::CanAcceptUserPress(double Now, const UPaxShellActionButton* Button) const
{
    // A pending screen switch is a blocking transition: presses wait for the commit.
    // An open overlay is not a lock: rows inside it (e.g. the pad text entry's Apply)
    // must still answer immediately; Slate already owns what can be hit.
    if (Now < InputAcceptAfter || bScreenSwitchPending) { return false; }
    if (const double* Ready = PressReadyAt.Find(Button)) { return Now >= *Ready; }
    return true;
}

bool UPaxAppShellWidget::BufferUserPress(UPaxShellActionButton* Button)
{
    if (!Button) { return false; }
    const double Now = CueNow();
    ++UserPressCount;
    if (!CanAcceptUserPress(Now, Button))
    {
        InputBuffer.Press(++PressSerial, Now);
        PendingPressButton = Button;
        PendingPressScreen = CurrentScreen;
        ++BufferedPressCount;
        return true;
    }
    // Every accepted row opens its own short cooldown, so a double tap on the same
    // row becomes a buffered press instead of two activations. Other rows stay live.
    PressReadyAt.Add(Button, Now + FPaxInputBuffer::ActionLockSeconds());
    return false;
}

void UPaxAppShellWidget::TickInputBuffer()
{
    const double Now = CueNow();
    if (!InputBuffer.HasPending(Now))
    {
        PendingPressButton.Reset();
        return;
    }
    UPaxShellActionButton* Button = PendingPressButton.Get();
    if (!CanAcceptUserPress(Now, Button)) { return; }

    const int32 Serial = InputBuffer.Take(Now);
    const bool bSameScreen = PendingPressScreen == CurrentScreen;
    PendingPressButton.Reset();
    // A press belongs to the page it was made on. If that page went away while the
    // press waited, running it would fire an action the player never aimed at.
    if (Serial == 0 || !Button || !bSameScreen) { return; }
    if (!Button->IsVisible() || !Button->GetIsEnabled()) { return; }

    PressReadyAt.Add(Button, Now + FPaxInputBuffer::ActionLockSeconds());
    ++ExecutedPressCount;
    Button->BroadcastUserAction();
}

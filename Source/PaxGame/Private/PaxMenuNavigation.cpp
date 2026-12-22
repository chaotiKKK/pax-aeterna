#include "PaxAppShellWidget.h"

#include "Blueprint/WidgetTree.h"
#include "Blueprint/WidgetNavigation.h"
#include "Components/ScrollBox.h"
#include "Components/VerticalBox.h"
#include "PaxShellActionButton.h"
#include "PaxUiMotion.h"

TArray<UPaxShellActionButton*> UPaxAppShellWidget::GetMenuNavigationRowsForTesting() const
{
    TArray<UPaxShellActionButton*> Rows;
    Rows.Reserve(MenuNavigationRows.Num());
    for (const TWeakObjectPtr<UPaxShellActionButton>& Row : MenuNavigationRows)
    {
        if (UPaxShellActionButton* Live = Row.Get()) { Rows.Add(Live); }
    }
    return Rows;
}

void UPaxAppShellWidget::ConfigureMenuNavigation()
{
    // Restore the previous boundary rows to Slate's own spatial navigation before
    // a new page (or a rebuilt deck) installs its own wrap.
    if (UPaxShellActionButton* Previous = WrappedFirstRow.Get())
    {
        Previous->SetNavigationRuleBase(EUINavigation::Up, EUINavigationRule::Escape);
    }
    if (UPaxShellActionButton* Previous = WrappedLastRow.Get())
    {
        Previous->SetNavigationRuleBase(EUINavigation::Down, EUINavigationRule::Escape);
    }
    WrappedFirstRow.Reset();
    WrappedLastRow.Reset();
    MenuNavigationRows.Reset();

    // Only the front-end menu decks get an explicit wrap. Game workspaces keep
    // their own spatial navigation, where wrapping would fight the map.
    if (CurrentScreen <= EPaxAppScreen::Title || CurrentScreen >= EPaxAppScreen::Galaxy || !WidgetTree) { return; }
    UWidget* Body = Bodies.FindRef(CurrentScreen).Get();
    if (!Body) { return; }
    // Every page keeps its own section scroll; the last built page must not own
    // the reveal for the page that is actually shown.
    MenuScrollOwner = MenuScrollByScreen.FindRef(CurrentScreen).Get();

    UWidgetTree::ForWidgetAndChildren(Body, [this](UWidget* Widget)
    {
        auto* Row = Cast<UPaxShellActionButton>(Widget);
        if (Row && Row->GetIsEnabled() && Row->IsVisible() && Row->GetCachedWidget().IsValid())
        {
            MenuNavigationRows.Add(Row);
        }
    });
    if (MenuNavigationRows.Num() < 2) { return; }

    UPaxShellActionButton* First = MenuNavigationRows[0].Get();
    UPaxShellActionButton* Last = MenuNavigationRows.Last().Get();
    if (!First || !Last || First == Last) { return; }

    // The ends of a long deck wrap around instead of dead-ending. The interior keeps
    // Slate's spatial choice, so columns and side-by-side footers still navigate the
    // way they look.
    First->SetNavigationRuleExplicit(EUINavigation::Up, Last);
    Last->SetNavigationRuleExplicit(EUINavigation::Down, First);
    WrappedFirstRow = First;
    WrappedLastRow = Last;
}

void UPaxAppShellWidget::RevealFocusedRow(UWidget* Row)
{
    if (!Row || !Row->GetCachedWidget().IsValid()) { return; }
    if (!MenuScrollOwner && !DecisionEventScrollOwner.IsValid()) { return; }
    PendingFocusReveal = Row;
    FocusRevealAttempts = 0;
}

namespace
{
/** Real Slate arrangement, used when no window has painted the tree yet. */
bool FindArrangedGeometry(const TSharedRef<SWidget>& Widget, const FGeometry& Geometry,
    const SWidget* Target, FGeometry& Out, int32 Depth = 0)
{
    if (&Widget.Get() == Target) { Out = Geometry; return true; }
    if (Depth > 64) { return false; }
    FArrangedChildren Children(EVisibility::Visible);
    Widget->ArrangeChildren(Geometry, Children);
    for (int32 Index = 0; Index < Children.Num(); ++Index)
    {
        if (FindArrangedGeometry(Children[Index].Widget, Children[Index].Geometry, Target, Out, Depth + 1))
        { return true; }
    }
    return false;
}
}

void UPaxAppShellWidget::TickFocusReveal()
{
    const double Now = CueNow();

    if (UScrollBox* Scroll = FocusReveal.Scroll.Get())
    {
        const float Duration = FMath::Max(PaxUiMotion::FocusRevealSeconds(), .001f);
        const float Alpha = FMath::Clamp(static_cast<float>((Now - FocusReveal.Start) / Duration), 0.f, 1.f);
        const float Eased = 1.f - (1.f - Alpha) * (1.f - Alpha);
        Scroll->SetScrollOffset(FMath::Lerp(FocusReveal.From, FocusReveal.To, Eased));
        if (Alpha >= 1.f) { FocusReveal = {}; }
    }

    UWidget* Row = PendingFocusReveal.Get();
    if (!Row) { return; }
    UScrollBox* Scroll = nullptr;
    for (UWidget* Parent = Row->GetParent(); Parent; Parent = Parent->GetParent())
    {
        if (auto* Found = Cast<UScrollBox>(Parent)) { Scroll = Found; break; }
    }
    // Only the one interactive section scroll (or the decision card's own scroll) may
    // move. The page-level deck is a clipped viewport whose offset the compact fold
    // contract measures.
    const bool bOwnedScroll = Scroll && (Scroll == MenuScrollOwner || Scroll == DecisionEventScrollOwner.Get());
    if (!bOwnedScroll || Scroll->GetScrollOffsetOfEnd() <= 1.f)
    {
        PendingFocusReveal.Reset();
        return;
    }

    FGeometry ScrollGeometry = Scroll->GetCachedGeometry();
    FGeometry RowGeometry = Row->GetCachedGeometry();
    bool bArrangedGeometry = false;
    if (ScrollGeometry.GetLocalSize().Y <= 1.f || RowGeometry.GetLocalSize().Y <= 1.f)
    {
        // Not painted yet (headless pin, or the page changed this frame): arrange the
        // real Slate tree from the tick geometry instead of giving up.
        const FGeometry RootGeometry = LastTickGeometry.GetLocalSize().X > 1.f
            ? LastTickGeometry : FGeometry::MakeRoot(FVector2D(960.f, 540.f), FSlateLayoutTransform());
        const TSharedRef<SWidget> Root = TakeWidget();
        Root->SlatePrepass(1.f);
        bArrangedGeometry = FindArrangedGeometry(Root, RootGeometry, Scroll->GetCachedWidget().Get(), ScrollGeometry);
        bArrangedGeometry &= FindArrangedGeometry(Root, RootGeometry, Row->GetCachedWidget().Get(), RowGeometry);
    }
    if (ScrollGeometry.GetLocalSize().Y <= 1.f || RowGeometry.GetLocalSize().Y <= 1.f)
    {
        // The row exists but has not been arranged yet; retry briefly, then give up.
        if (++FocusRevealAttempts > 3) { PendingFocusReveal.Reset(); }
        return;
    }
    PendingFocusReveal.Reset();

    const float Margin = PaxUiMotion::FocusRevealPadding();
    const float View = ScrollGeometry.GetLocalSize().Y;
    // Arranged geometry is content space; the scroll offset only shows up when the
    // window paints cached geometry. Shift it here so both paths measure the view.
    const FVector2D TopAbs = RowGeometry.GetAbsolutePosition()
        - FVector2D(0.f, bArrangedGeometry ? Scroll->GetScrollOffset() : 0.f);
    const float Top = ScrollGeometry.AbsoluteToLocal(TopAbs).Y;
    const float Bottom = ScrollGeometry.AbsoluteToLocal(TopAbs + RowGeometry.GetAbsoluteSize()).Y;
    const float Offset = Scroll->GetScrollOffset();

    float Target = Offset;
    if (Top < Margin) { Target = Offset - (Margin - Top); }
    else if (Bottom > View - Margin) { Target = Offset + (Bottom - (View - Margin)); }
    if (FMath::Abs(Target - Offset) < 1.f) { return; }

    Target = FMath::Clamp(Target, 0.f, Scroll->GetScrollOffsetOfEnd());
    ++FocusRevealCount;
    if (!PaxUiMotion::MotionEnabled())
    {
        FocusReveal = {};
        Scroll->SetScrollOffset(Target);
        return;
    }
    FocusReveal.Scroll = Scroll;
    FocusReveal.From = Offset;
    FocusReveal.To = Target;
    FocusReveal.Start = Now;
    Scroll->SetScrollOffset(Offset);
}

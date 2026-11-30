#include "PaxAppShellWidget.h"

#include "Blueprint/WidgetTree.h"
#include "Components/ScrollBox.h"
#include "Components/VerticalBox.h"
#include "PaxHullPanel.h"
#include "PaxScrollFadeOverlay.h"
#include "PaxShellActionButton.h"

/**
 * Every scroll box on the page is observed from one paint-only overlay. The overlay
 * owns no slot inside a box, so offsets, padding and the visible content are never
 * touched; a box whose content fits reports a zero scroll range and gets no band.
 */
void UPaxAppShellWidget::CollectScrollAreas()
{
    ScrollAreas.Reset();
    if (!WidgetTree) { return; }
    TArray<UWidget*> All;
    WidgetTree->GetAllWidgets(All);
    for (UWidget* Widget : All)
    {
        if (auto* Scroll = Cast<UScrollBox>(Widget)) { ScrollAreas.Add(Scroll); }
    }
}

void UPaxAppShellWidget::TickScrollFades()
{
    if (!ScrollFadeOverlay) { return; }
    if (bScrollAreasDirty) { CollectScrollAreas(); bScrollAreasDirty = false; }

    // Pages are retained in a switcher, so a hidden page's scroll box still carries the
    // geometry it had when it was last painted. Only the active body may paint a fade.
    const UWidget* ActiveBody = Bodies.FindRef(CurrentScreen).Get();
    const auto IsOnActivePage = [ActiveBody](const UWidget* Widget)
    {
        for (const UWidget* Parent = Widget; Parent; Parent = Parent->GetParent())
        {
            if (Parent == ActiveBody) { return true; }
        }
        return false;
    };

    TArray<FPaxScrollFadeEdge> Edges;
    int32 Mask = 0;
    for (const TWeakObjectPtr<UScrollBox>& Entry : ScrollAreas)
    {
        UScrollBox* Scroll = Entry.Get();
        if (!Scroll || !Scroll->IsVisible() || !IsOnActivePage(Scroll)) { continue; }
        const FGeometry Geometry = Scroll->GetCachedGeometry();
        const FVector2D Size = Geometry.GetAbsoluteSize();
        if (Size.X < 4.f || Size.Y < 4.f) { continue; }

        // GetScrollOffsetOfEnd is the maximum offset: zero means the content fits.
        const float End = Scroll->GetScrollOffsetOfEnd();
        if (End <= 1.f) { continue; }
        const float Offset = Scroll->GetScrollOffset();
        if (Scroll->GetOrientation() == Orient_Vertical)
        {
            if (Offset > 1.f) { Edges.Add({Geometry.GetAbsolutePosition(), Size, 0}); Mask |= 1; }
            if (Offset < End - 1.f) { Edges.Add({Geometry.GetAbsolutePosition(), Size, 1}); Mask |= 2; }
        }
        else
        {
            if (Offset > 1.f) { Edges.Add({Geometry.GetAbsolutePosition(), Size, 2}); Mask |= 4; }
            if (Offset < End - 1.f) { Edges.Add({Geometry.GetAbsolutePosition(), Size, 3}); Mask |= 8; }
        }
    }
    ScrollFadeMask = Mask;
    ScrollFadeOverlay->SetEdges(Edges);
}

void UPaxAppShellWidget::PulseOptionValue(UPaxShellActionButton* Control)
{
    if (!Control) { return; }
    Control->PulseValue();
    ++ValuePulseCount;
}


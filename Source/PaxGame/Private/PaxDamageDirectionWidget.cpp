#include "PaxDamageDirectionWidget.h"

#include "Blueprint/WidgetTree.h"
#include "Components/CanvasPanel.h"
#include "GameFramework/PlayerController.h"
#include "PaxAppShellWidget.h"
#include "PaxCampaignVisualsActor.h"
#include "PaxGalaxyPlayerController.h"
#include "Rendering/DrawElements.h"

namespace
{
	constexpr float SafeMargin = 24.f;
	constexpr float ArcRadius = 44.f;
	constexpr float ShieldArcOuterRadius = 51.f;
	constexpr float ArcHalfAngle = .58f;
	constexpr int32 ArcSegments = 10;
	constexpr float ArcNotchDepth = 9.f;
	constexpr float ArcNotchShoulderDepth = 3.5f;
	constexpr float ChevronTipDistance = 11.f;
	constexpr float ChevronBackDistance = 5.f;
	constexpr float ChevronHalfWidth = 6.f;
	constexpr float HullChevronNotchDepth = 4.5f;
	constexpr float ShieldChevronSpacing = 12.f;

	void AppendArc(TArray<FVector2D>& OutPoints, const FVector2D& Center, const float Radius,
		const float CenterAngle, const bool bNotched)
	{
		OutPoints.Reset(ArcSegments + 1);
		for (int32 Segment = 0; Segment <= ArcSegments; ++Segment)
		{
			const float Angle = CenterAngle - ArcHalfAngle
				+ (2.f * ArcHalfAngle) * static_cast<float>(Segment) / ArcSegments;
			// One central V, not a second stroke: the hull arc stays a single
			// shape while the shield's two full arcs remain concentric.
			float SegmentRadius = Radius;
			if (bNotched)
			{
				const int32 Distance = FMath::Abs(Segment - ArcSegments / 2);
				if (Distance == 0) { SegmentRadius -= ArcNotchDepth; }
				else if (Distance == 1) { SegmentRadius -= ArcNotchShoulderDepth; }
			}
			OutPoints.Add(Center + FVector2D(FMath::Cos(Angle), FMath::Sin(Angle)) * SegmentRadius);
		}
	}

	void AppendChevron(TArray<FVector2D>& OutPoints, const FVector2D& Edge, const FVector2D& Direction,
		const FVector2D& Side, const float TipDistance, const float BackDistance,
		const float HalfWidth, const float NotchDepth)
	{
		const FVector2D Tip = Edge + Direction * TipDistance;
		const FVector2D Back = Edge - Direction * BackDistance;
		// The middle vertex is the notch. Moving it toward the tip deepens the
		// V; at zero it leaves the shallow base of a normal chevron.
		const FVector2D Notch = Edge + Direction * NotchDepth;
		OutPoints.Reset(5);
		OutPoints.Add(Tip);
		OutPoints.Add(Back + Side * HalfWidth);
		OutPoints.Add(Notch);
		OutPoints.Add(Back - Side * HalfWidth);
		OutPoints.Add(Tip);
	}
}

TSharedRef<SWidget> UPaxDamageDirectionWidget::RebuildWidget()
{
	if (WidgetTree && !WidgetTree->RootWidget)
	{
		UCanvasPanel* Root = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(),
			TEXT("DamageDirectionRoot"));
		Root->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
		WidgetTree->RootWidget = Root;
	}
	return Super::RebuildWidget();
}

void UPaxDamageDirectionWidget::SetVisuals(APaxCampaignVisualsActor* InVisuals)
{
	Visuals = InVisuals;
	SetVisibility(ESlateVisibility::HitTestInvisible);
}

void UPaxDamageDirectionWidget::BuildArcStrokes(const FVector2D& TargetScreen,
	const FVector2D& Direction, const bool bShield, TArray<FPaxDamageDirectionStroke>& OutStrokes)
{
	OutStrokes.Reset();
	if (Direction.IsNearlyZero()) { return; }
	const float CenterAngle = FMath::Atan2(Direction.Y, Direction.X);

	FPaxDamageDirectionStroke& Main = OutStrokes.AddDefaulted_GetRef();
	AppendArc(Main.Points, TargetScreen, ArcRadius, CenterAngle, !bShield);
	Main.Thickness = bShield ? 2.f : 2.2f;
	Main.Opacity = bShield ? .64f : .76f;
	Main.LayerOffset = 1;
	Main.bNotched = !bShield;

	if (bShield)
	{
		FPaxDamageDirectionStroke& Outer = OutStrokes.AddDefaulted_GetRef();
		AppendArc(Outer.Points, TargetScreen, ShieldArcOuterRadius, CenterAngle, false);
		Outer.Thickness = 1.5f;
		Outer.Opacity = .42f;
		Outer.LayerOffset = 0;
	}
}

void UPaxDamageDirectionWidget::BuildChevronStrokes(const FVector2D& Edge,
	const FVector2D& Direction, const bool bShield, TArray<FPaxDamageDirectionStroke>& OutStrokes)
{
	OutStrokes.Reset();
	if (Direction.IsNearlyZero()) { return; }
	const FVector2D Side(-Direction.Y, Direction.X);

	FPaxDamageDirectionStroke& Front = OutStrokes.AddDefaulted_GetRef();
	AppendChevron(Front.Points, Edge, Direction, Side, ChevronTipDistance, ChevronBackDistance,
		ChevronHalfWidth, bShield ? 0.f : HullChevronNotchDepth);
	Front.Thickness = 2.4f;
	Front.Opacity = .94f;
	Front.LayerOffset = 1;
	Front.bNotched = !bShield;

	if (bShield)
	{
		const FVector2D RearEdge = Edge - Direction * ShieldChevronSpacing;
		FPaxDamageDirectionStroke& Rear = OutStrokes.AddDefaulted_GetRef();
		AppendChevron(Rear.Points, RearEdge, Direction, Side, ChevronTipDistance - 1.5f,
			ChevronBackDistance - 1.f, ChevronHalfWidth - 1.2f, 0.f);
		Rear.Thickness = 1.7f;
		Rear.Opacity = .58f;
		Rear.LayerOffset = 0;
	}
}

int32 UPaxDamageDirectionWidget::NativePaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry,
	const FSlateRect& MyCullingRect, FSlateWindowElementList& OutDrawElements,
	int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	const int32 BaseLayer = Super::NativePaint(Args, AllottedGeometry, MyCullingRect,
		OutDrawElements, LayerId, InWidgetStyle, bParentEnabled);
	const APaxCampaignVisualsActor* Actor = Visuals.Get();
	if (!Actor || Actor->GetDamageDirectionMarkers().IsEmpty()) { return BaseLayer; }

	APlayerController* PC = GetOwningPlayer();
	if (!PC) { return BaseLayer; }
	const FVector2D Size = AllottedGeometry.GetLocalSize();
	if (Size.X < 120.f || Size.Y < 120.f) { return BaseLayer; }

	FVector2D SafeMin(SafeMargin, SafeMargin);
	FVector2D SafeMax(Size.X - SafeMargin, Size.Y - SafeMargin);
	if (const auto* CampaignPC = Cast<APaxGalaxyPlayerController>(PC);
		CampaignPC && CampaignPC->GetAppShell()
		&& CampaignPC->GetAppShell()->GetScreen() == EPaxAppScreen::Battle)
	{
		// Battle chrome owns the left rail and the top bar; the inspector owns the
		// right edge. Directions point at the playable window, never into a panel.
		SafeMin.X += 100.f;
		SafeMin.Y += 44.f;
		const float Inset = CampaignPC->GetAppShell()->GetBattleViewportRightInsetFraction() * Size.X;
		SafeMax.X = FMath::Min(SafeMax.X, Size.X - Inset - SafeMargin);
	}
	if (SafeMax.X <= SafeMin.X + 80.f || SafeMax.Y <= SafeMin.Y + 80.f) { return BaseLayer; }

	const int32 PaintLayer = BaseLayer + 1;
	for (const APaxCampaignVisualsActor::FPaxDamageDirectionMarker& Marker : Actor->GetDamageDirectionMarkers())
	{
		if (Marker.Duration <= 0.f || Marker.Remaining <= 0.f) { continue; }
		const float Alpha = FMath::Clamp(Marker.Remaining / Marker.Duration, 0.f, 1.f);
		FVector2D TargetScreen;
		const bool bTargetProjected = PC->ProjectWorldLocationToScreen(Marker.TargetWorld, TargetScreen, false);
		FVector2D SourceScreen;
		const bool bSourceProjected = PC->ProjectWorldLocationToScreen(Marker.SourceWorld, SourceScreen, false);

		FVector2D Direction = Marker.ScreenDirection;
		if (bTargetProjected && bSourceProjected)
		{
			Direction = (SourceScreen - TargetScreen).GetSafeNormal();
		}
		if (Direction.IsNearlyZero()) { Direction = FVector2D(0.f, -1.f); }

		FVector2D Origin = bTargetProjected ? TargetScreen : (SafeMin + SafeMax) * .5f;
		Origin.X = FMath::Clamp(Origin.X, SafeMin.X, SafeMax.X);
		Origin.Y = FMath::Clamp(Origin.Y, SafeMin.Y, SafeMax.Y);
		const bool bOffScreen = Marker.bSourceOffScreen || !bSourceProjected
			|| SourceScreen.X < SafeMin.X || SourceScreen.X > SafeMax.X
			|| SourceScreen.Y < SafeMin.Y || SourceScreen.Y > SafeMax.Y;

		// The arc sits on the hull that was hit, so the player can connect the
		// damage number to a direction without another full-screen widget.
		if (bTargetProjected)
		{
			// Shape is the readable channel; the tint only reinforces it. A
			// shield gets two concentric arcs, a hull one arc with a central V.
			TArray<FPaxDamageDirectionStroke> Strokes;
			BuildArcStrokes(TargetScreen, Direction, Marker.bShield, Strokes);
			for (const FPaxDamageDirectionStroke& Stroke : Strokes)
			{
				FSlateDrawElement::MakeLines(OutDrawElements, PaintLayer + Stroke.LayerOffset,
					AllottedGeometry.ToPaintGeometry(), Stroke.Points, ESlateDrawEffect::None,
					Marker.Color.CopyWithNewOpacity(Alpha * Stroke.Opacity), true, Stroke.Thickness);
			}
		}

		if (!bOffScreen) { continue; }

		// Intersect the source direction with the safe rectangle. The chevron
		// points outward, and its short base keeps it legible at a glance.
		float Distance = TNumericLimits<float>::Max();
		if (Direction.X > KINDA_SMALL_NUMBER) { Distance = FMath::Min(Distance, (SafeMax.X - Origin.X) / Direction.X); }
		if (Direction.X < -KINDA_SMALL_NUMBER) { Distance = FMath::Min(Distance, (SafeMin.X - Origin.X) / Direction.X); }
		if (Direction.Y > KINDA_SMALL_NUMBER) { Distance = FMath::Min(Distance, (SafeMax.Y - Origin.Y) / Direction.Y); }
		if (Direction.Y < -KINDA_SMALL_NUMBER) { Distance = FMath::Min(Distance, (SafeMin.Y - Origin.Y) / Direction.Y); }
		if (!FMath::IsFinite(Distance) || Distance <= 0.f) { Distance = 32.f; }
		FVector2D Edge = Origin + Direction * Distance;
		Edge.X = FMath::Clamp(Edge.X, SafeMin.X, SafeMax.X);
		Edge.Y = FMath::Clamp(Edge.Y, SafeMin.Y, SafeMax.Y);

		// A shield stacks two nested chevrons at the edge; a hull keeps one
		// chevron with a deep notch in its trailing edge.
		TArray<FPaxDamageDirectionStroke> Strokes;
		BuildChevronStrokes(Edge, Direction, Marker.bShield, Strokes);
		for (const FPaxDamageDirectionStroke& Stroke : Strokes)
		{
			FSlateDrawElement::MakeLines(OutDrawElements, PaintLayer + Stroke.LayerOffset,
				AllottedGeometry.ToPaintGeometry(), Stroke.Points, ESlateDrawEffect::None,
				Marker.Color.CopyWithNewOpacity(Alpha * Stroke.Opacity), true, Stroke.Thickness);
		}
	}
	return PaintLayer + 2;
}

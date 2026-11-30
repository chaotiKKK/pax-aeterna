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
	constexpr float ArcHalfAngle = .58f;
	constexpr int32 ArcSegments = 10;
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
		const FVector2D Side(-Direction.Y, Direction.X);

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
			const float CenterAngle = FMath::Atan2(Direction.Y, Direction.X);
			TArray<FVector2D> Arc;
			Arc.Reserve(ArcSegments + 1);
			for (int32 Segment = 0; Segment <= ArcSegments; ++Segment)
			{
				const float Angle = CenterAngle - ArcHalfAngle
					+ (2.f * ArcHalfAngle) * static_cast<float>(Segment) / ArcSegments;
				Arc.Add(TargetScreen + FVector2D(FMath::Cos(Angle), FMath::Sin(Angle)) * ArcRadius);
			}
			FLinearColor ArcColor = Marker.Color.CopyWithNewOpacity(Alpha * .62f);
			FSlateDrawElement::MakeLines(OutDrawElements, PaintLayer, AllottedGeometry.ToPaintGeometry(),
				Arc, ESlateDrawEffect::None, ArcColor, true, 2.f);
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

		const FVector2D Tip = Edge + Direction * 11.f;
		const FVector2D Back = Edge - Direction * 5.f;
		const FVector2D Left = Back + Side * 6.f;
		const FVector2D Right = Back - Side * 6.f;
		TArray<FVector2D> Chevron{Tip, Left, Edge, Right, Tip};
		const FLinearColor ChevronColor = Marker.Color.CopyWithNewOpacity(Alpha * .92f);
		FSlateDrawElement::MakeLines(OutDrawElements, PaintLayer + 1, AllottedGeometry.ToPaintGeometry(),
			Chevron, ESlateDrawEffect::None, ChevronColor, true, 2.4f);
	}
	return PaintLayer + 2;
}

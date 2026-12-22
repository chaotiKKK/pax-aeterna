#include "PaxCampaignVisualsActor.h"

#include "Camera/CameraComponent.h"
#include "Components/WidgetComponent.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "PaxCampaignSubsystem.h"
#include "PaxCombatReadoutWidget.h"
#include "PaxUiMotion.h"
#include "PaxUiTheme.h"

namespace
{
using EReadoutKind = APaxCampaignVisualsActor::EPaxCombatReadoutKind;

constexpr float ReadoutSizeShare = .052f;
constexpr float ReadoutFadeStart = .72f;
// A salvo lands many numbers in one tick. Each fresh hit takes a small beat
// after the previous one, so the eye can read the sequence instead of a wall of
// simultaneous digits. The cap keeps a large salvo from becoming a queue.
constexpr float ReadoutHitStaggerSeconds = .05f;
constexpr float ReadoutHitStaggerCap = .15f;
constexpr float ReadoutHitFreshSeconds = .10f;
// A fast salvo on one target becomes one readable total. The window is measured
// from the last merged hit, so sustained fire keeps one live number instead of
// stacking digits; a critical or kill always starts its own protected copy.
constexpr float ReadoutAggregateWindow = .18f;
constexpr uint64 ReadoutAggregateFireTickWindow = 8;
constexpr float ReadoutAggregatePulseSeconds = .55f;
constexpr float ReadoutAggregatePulseAmount = .12f;
// The entrance overshoot, second beat and drift are authored per kind in the
// style table. A kill is not merely a larger number: it gets the strongest pop,
// the longest settle and its own second beat. Critical shares that language at
// a lower amplitude, while ordinary hits stay on the short shared curve.
// Hits that land within this share of the framing belong to the same cluster
// and must take different lanes. Separate ships keep the centre lane.
constexpr double ReadoutClusterShare = .30;
// One lane step is wide enough for a three-digit hit at every zoom, and the
// projection keeps it a constant screen distance across the whole zoom band.
constexpr double ReadoutLaneShare = .12;
constexpr int32 ReadoutLaneCount = 5;
// Pull the copy in front of the hull and its debris, not just in front of the
// hull centre, so a close kill cannot cover the killing blow's number.
constexpr double ReadoutEyeShare = .06;
// The Slate text is screen-space, so its anchor is not enough: the glyph box has
// to stay inside the same free map area as the battle camera. Right inset is
// the live inspector width; the other three guards clear the nav rail, header
// and command deck at the authored 16:9 layout.
constexpr float ReadoutScreenRightMarginShare = .02f;
constexpr float ReadoutScreenLeftMarginShare = .075f;
constexpr float ReadoutScreenTopMarginShare = .12f;
// The bottom guard includes the command deck and the radar card. A fixed pixel
// margin is wrong on 720p, where those panels occupy a larger share of the view.
constexpr float ReadoutScreenBottomMarginShare = .17f;
constexpr float ReadoutScreenTextPadding = 18.f;
// Extra breathing room beyond the measured safe rectangle. The HUD has a few
// irregular overlays (radar card, command deck) and Slate can round the bold
// glyph box by a pixel or two; this keeps the copy visibly clear of both.
constexpr float ReadoutScreenClampPadding = 48.f;

// One row owns every presentation value for one readout kind. Add a new kind
// once here instead of threading five more parameters through every call site.
struct FReadoutStyle
{
	float Life = .9f;
	float WorldScale = 1.f;
	int32 FontSize = 28;
	float Delay = 0.f;
	float IntroSeconds = .10f;
	float StartScale = .82f;
	float RiseShare = .040f;
	float Overshoot = 1.08f;
	float EmphasisDelay = 0.f;
	float EmphasisSeconds = 0.f;
	float EmphasisAmount = 0.f;
};

// Keep this table aligned with EPaxCombatReadoutKind. The peak of every row is
// reserved by the safe-area clamp, so the visible overshoot can never grow a
// glyph through the inspector or the frame edge.
constexpr FReadoutStyle ReadoutStyles[] =
{
	/* Intercept */ {.80f, .72f, 23, .00f, .08f, .88f, .035f, 1.04f, .00f, .00f, .000f},
	/* ShieldHit */ {.82f, .94f, 25, .00f, .08f, .86f, .035f, 1.05f, .00f, .00f, .000f},
	/* LightHit  */ {.90f, 1.00f, 26, .00f, .10f, .82f, .045f, 1.06f, .00f, .00f, .000f},
	/* HeavyHit  */ {.95f, 1.06f, 28, .00f, .11f, .72f, .045f, 1.12f, .00f, .00f, .000f},
	/* Critical  */ {1.25f, 1.12f, 29, .00f, .14f, .60f, .030f, 1.22f, .24f, .22f, .080f},
	// A failed barrier is a result, not a bigger hit: it opens cold and wide, then
	// holds long enough to read the word before it fades.
	/* ShieldBreak */ {1.30f, 1.10f, 30, .02f, .15f, .58f, .028f, 1.28f, .28f, .22f, .070f},
	// The kill word stays the loudest copy but steps one size down from the old
	// billboard: the burst and the wreck should dominate the frame, not the label.
	/* Kill      */ {1.35f, 1.30f, 32, .16f, .20f, .52f, .018f, 1.34f, .32f, .16f, .050f},
};
static_assert(UE_ARRAY_COUNT(ReadoutStyles) == static_cast<int32>(EReadoutKind::Kill) + 1,
	"Readout style table must cover every kind");

const FReadoutStyle& StyleFor(const EReadoutKind Kind)
{
	const int32 Index = FMath::Clamp(static_cast<int32>(Kind), 0,
		static_cast<int32>(UE_ARRAY_COUNT(ReadoutStyles)) - 1);
	return ReadoutStyles[Index];
}

bool IsKillReadout(const EReadoutKind Kind)
{
	return Kind == EReadoutKind::Kill;
}

bool IsProtectedReadout(const EReadoutKind Kind)
{
	return Kind == EReadoutKind::Kill || Kind == EReadoutKind::CriticalHit
		|| Kind == EReadoutKind::ShieldBreak;
}

float ReadoutPeakScale(const EReadoutKind Kind)
{
	const FReadoutStyle& Style = StyleFor(Kind);
	const float Base = Style.Overshoot + Style.EmphasisAmount;
	const bool bAggregatable = Kind == EReadoutKind::ShieldHit || Kind == EReadoutKind::LightHit
		|| Kind == EReadoutKind::HeavyHit;
	// The salvo pulse can add its own short scale bump on top of an ordinary hit.
	return bAggregatable ? Base * (1.f + ReadoutAggregatePulseAmount) : Base;
}

bool IsAggregatableReadout(const EReadoutKind Kind)
{
	return Kind == EReadoutKind::ShieldHit || Kind == EReadoutKind::LightHit
		|| Kind == EReadoutKind::HeavyHit;
}

// Lower wins. Kill and critical are the protected tier: a normal hit can never
// recycle either one, even when the bounded pool is already full.
int32 ReadoutPriorityValue(const EReadoutKind Kind)
{
	switch (Kind)
	{
	case EReadoutKind::Kill: return 0;
	case EReadoutKind::ShieldBreak: return 1;
	case EReadoutKind::CriticalHit: return 2;
	case EReadoutKind::HeavyHit: return 3;
	case EReadoutKind::LightHit: return 4;
	case EReadoutKind::ShieldHit: return 5;
	case EReadoutKind::Intercept: return 6;
	default: return 3;
	}
}

FIntPoint ReadoutViewportSize(const UWorld* World)
{
	FVector2D Size=FVector2D::ZeroVector;
	if (World)
	{
		if (UGameViewportClient* Viewport=World->GetGameViewport())
		{
			Viewport->GetViewportSize(Size);
		}
	}
	// Automation and the headless fixture have no game viewport. The authored
	// 16:9 frame is the stable fallback used by the rest of the capture contract.
	return Size.X>1.&&Size.Y>1.
		? FIntPoint(FMath::RoundToInt(Size.X),FMath::RoundToInt(Size.Y))
		: FIntPoint(1920,1080);
}

// Glyph-box estimate used for the safe-area contract. It is deliberately a
// little wider than the authored bold font so a long kill word cannot clip at
// the inspector edge; the actual Slate widget remains centred on this anchor.
FVector2D ReadoutHalfExtent(const FString& Label,const EReadoutKind Kind,
	const UWidgetComponent* Widget=nullptr,float Scale=1.f)
{
	// Slate knows the real bold-font box once the copy has been arranged. Scale is
	// the sample being measured: peak while clamping, current while reporting.
	const float FontSize=float(StyleFor(Kind).FontSize);
	const float EstimateWidth=FMath::Clamp(FontSize*.90f*FMath::Max(1,Label.Len())+ReadoutScreenTextPadding,
		40.f,620.f);
	const float EstimateHeight=FMath::Clamp(FontSize*1.50f+12.f,28.f,84.f);
	FVector2D Half(FMath::Max(20.f,EstimateWidth*.5f*Scale),FMath::Max(14.f,EstimateHeight*.5f*Scale));
	if (Widget)
	{
		if (const auto* User=Cast<UPaxCombatReadoutWidget>(Widget->GetUserWidgetObject()))
		{
			const FVector2D Desired=User->GetDesiredSize();
			if (FMath::IsFinite(Desired.X)&&FMath::IsFinite(Desired.Y)&&Desired.X>1.&&Desired.Y>1.)
			{
				// DesiredSize follows the current font. Keep it as a floor, but never
				// let the intro-sized glyph shrink the box that the peak has to reserve.
				Half.X=FMath::Max(Half.X,Desired.X*.5f);
				Half.Y=FMath::Max(Half.Y,Desired.Y*.5f);
			}
		}
	}
	return Half;
}

FBox2D ReadoutSafeScreenArea(const APaxCampaignVisualsActor& Visuals)
{
	const FIntPoint Size=ReadoutViewportSize(Visuals.GetWorld());
	const double Inset=FMath::Clamp(double(Visuals.GetBattleViewportRightInset()),0.,.30);
	const double Left=FMath::Max(64.,double(Size.X)*ReadoutScreenLeftMarginShare);
	const double Right=FMath::Max(Left+2.,double(Size.X)*(1.-Inset)
		-FMath::Max(18.,double(Size.X)*ReadoutScreenRightMarginShare));
	const double Top=FMath::Max(52.,double(Size.Y)*ReadoutScreenTopMarginShare);
	const double Bottom=FMath::Max(Top+2.,double(Size.Y)*(1.-ReadoutScreenBottomMarginShare));
	return FBox2D(FVector2D(Left,Top),FVector2D(Right,Bottom));
}

FVector2D ClampReadoutScreenPoint(const FVector2D& Pixel,const FVector2D& Half,const FBox2D& Safe,const FIntPoint& Size)
{
	const double Pad=ReadoutScreenClampPadding;
	const double MinX=Safe.Min.X+Half.X+Pad;
	const double MaxX=Safe.Max.X-Half.X-Pad;
	const double MinY=Safe.Min.Y+Half.Y+Pad;
	const double MaxY=Safe.Max.Y-Half.Y-Pad;
	const double X=FMath::Clamp(Pixel.X,MaxX>=MinX?MinX:(Safe.Min.X+Safe.Max.X)*.5,
		MaxX>=MinX?MaxX:(Safe.Min.X+Safe.Max.X)*.5);
	const double Y=FMath::Clamp(Pixel.Y,MaxY>=MinY?MinY:(Safe.Min.Y+Safe.Max.Y)*.5,
		MaxY>=MinY?MaxY:(Safe.Min.Y+Safe.Max.Y)*.5);
	// The radar card occupies the lower-left HUD corner. A rectangle-only guard
	// would still hide a number there; lift the whole glyph box above the card
	// (or, when there is no vertical room, move it to the card's right).
	const double RadarRight=double(Size.X)*.18;
	const double RadarTop=double(Size.Y)*.68;
	const double RadarBottom=double(Size.Y)*.94;
	if (X+Half.X>0.&&X-Half.X<RadarRight&&Y+Half.Y>RadarTop&&Y-Half.Y<RadarBottom)
	{
		const double Above=RadarTop-Half.Y-Pad;
		if (Above>=MinY) { return FVector2D(X,Above); }
		return FVector2D(RadarRight+Half.X+Pad,Y);
	}
	return FVector2D(X,Y);
}

struct FReadoutScreenProjection
{
	FVector Eye=FVector::ZeroVector,Forward=FVector::ForwardVector,Right=FVector::RightVector,Up=FVector::UpVector;
	FVector2D Pixel=FVector2D::ZeroVector;
	FIntPoint Viewport=FIntPoint(1920,1080);
	double Depth=0.,TanHorizontal=0.,TanVertical=0.;
};

bool ProjectReadoutWorld(const APaxCampaignVisualsActor& Visuals,const FVector& World,FReadoutScreenProjection& Out)
{
	const UCameraComponent* Camera=Visuals.GetBattleCamera();
	if (!Camera) { return false; }
	const FIntPoint Size=ReadoutViewportSize(Visuals.GetWorld());
	if (Size.X<2||Size.Y<2) { return false; }
	const double TanHorizontal=FMath::Max(FMath::Tan(FMath::DegreesToRadians(double(Camera->FieldOfView)*.5)),.01);
	const double TanVertical=TanHorizontal/(double(Size.X)/double(Size.Y));
	const FVector Eye=Camera->GetComponentLocation();
	const FVector Forward=Camera->GetForwardVector();
	const FVector Right=Camera->GetRightVector();
	const FVector Up=Camera->GetUpVector();
	const FVector Relative=World-Eye;
	const double Depth=Relative|Forward;
	if (!FMath::IsFinite(Depth)||Depth<=1.) { return false; }
	const double X=(Relative|Right)/(Depth*TanHorizontal);
	const double Y=(Relative|Up)/(Depth*TanVertical);
	if (!FMath::IsFinite(X)||!FMath::IsFinite(Y)) { return false; }
	Out.Eye=Eye;Out.Forward=Forward;Out.Right=Right;Out.Up=Up;
	Out.Viewport=Size;Out.Depth=Depth;Out.TanHorizontal=TanHorizontal;Out.TanVertical=TanVertical;
	Out.Pixel=FVector2D((X*.5+.5)*Size.X,(.5-Y*.5)*Size.Y);
	return true;
}

FVector ClampReadoutWorldToSafeArea(const APaxCampaignVisualsActor& Visuals,const FVector& World,
	const FString& Label,const EReadoutKind Kind,const UWidgetComponent* Widget=nullptr)
{
	FReadoutScreenProjection Projection;
	if (!ProjectReadoutWorld(Visuals,World,Projection)) { return World; }
	// Reserve the highest glyph box the animation can ever reach, not the intro
	// pose. This is the hard boundary that makes the overshoot safe by design.
	const FVector2D Half=ReadoutHalfExtent(Label,Kind,Widget,ReadoutPeakScale(Kind));
	const FBox2D Safe=ReadoutSafeScreenArea(Visuals);
	const FVector2D Clamped=ClampReadoutScreenPoint(Projection.Pixel,Half,Safe,Projection.Viewport);
	if (FMath::IsNearlyEqual(Clamped.X,Projection.Pixel.X,.01)
		&&FMath::IsNearlyEqual(Clamped.Y,Projection.Pixel.Y,.01))
	{
		return World;
	}
	const double NdcX=(Clamped.X/double(Projection.Viewport.X))*2.-1.;
	const double NdcY=1.-(Clamped.Y/double(Projection.Viewport.Y))*2.;
	return Projection.Eye+Projection.Forward*Projection.Depth
		+Projection.Right*(NdcX*Projection.Depth*Projection.TanHorizontal)
		+Projection.Up*(NdcY*Projection.Depth*Projection.TanVertical);
}

float ReadoutEaseOut(float Alpha)
{
	const float Clamped = FMath::Clamp(Alpha, 0.f, 1.f);
	return 1.f - FMath::Pow(1.f - Clamped, 3.f);
}

float ReadoutPunchScale(const FReadoutStyle& Style, const float LocalAge)
{
	const float Intro = FMath::Max(Style.IntroSeconds, .01f);
	if (LocalAge < Intro)
	{
		const float U = ReadoutEaseOut(LocalAge / Intro);
		return FMath::Lerp(Style.StartScale, Style.Overshoot, U);
	}
	const float Settle = ReadoutEaseOut((LocalAge - Intro) / .10f);
	float Scale = FMath::Lerp(Style.Overshoot, 1.f, Settle);
	if (Style.EmphasisSeconds > 0.f && LocalAge > Style.EmphasisDelay)
	{
		const float Pulse = FMath::Clamp(
			(LocalAge - Style.EmphasisDelay) / Style.EmphasisSeconds, 0.f, 1.f);
		Scale += Style.EmphasisAmount * FMath::Sin(Pulse * UE_PI);
	}
	return Scale;
}
}

void APaxCampaignVisualsActor::EnsureCombatReadouts()
{
	if (!CombatReadoutWidgets.IsEmpty()) { return; }
	CombatReadouts.SetNum(CombatReadoutCapacity);
	for (int32 Index = 0; Index < CombatReadoutCapacity; ++Index)
	{
		auto* Widget = NewObject<UWidgetComponent>(this,
			*FString::Printf(TEXT("CombatReadout_%d"), Index));
		Widget->SetupAttachment(GetRootComponent());
		Widget->SetMobility(EComponentMobility::Movable);
		Widget->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Widget->SetGenerateOverlapEvents(false);
		Widget->SetWidgetSpace(EWidgetSpace::Screen);
		Widget->SetWidgetClass(UPaxCombatReadoutWidget::StaticClass());
		// Screen space plus desired size: the copy keeps one readable size while the
		// world anchor follows the ship, and Slate keeps it out of scene exposure.
		Widget->SetDrawAtDesiredSize(true);
		Widget->SetPivot(FVector2D(.5f, .5f));
		Widget->SetTwoSided(true);
		Widget->SetBlendMode(EWidgetBlendMode::Transparent);
		Widget->SetTickWhenOffscreen(false);
		Widget->SetVisibility(false);
		Widget->RegisterComponent();
		Widget->InitWidget();
		CombatReadoutWidgets.Add(Widget);
	}
}

void APaxCampaignVisualsActor::SpawnCombatReadout(const FVector& Position, const FString& Label,
	const FLinearColor& Color, const EPaxCombatReadoutKind Kind,const int32 TargetShipId,
	const int32 Damage,const uint64 FireTick,const EPaxCombatReadoutMark Mark)
{
	if (Position.ContainsNaN() || Label.IsEmpty()) { return; }
	// In large fights, many off-screen impacts used to be clamped to the same
	// edge and cover the radar with a stack of numbers. The impact, audio and
	// authoritative battle journal still run; only off-screen floating copy is
	// omitted. On-screen hits retain the existing safe-area and priority rules.
	const FPaxCampaign* Domain = IsValid(Campaign) ? Campaign->GetCampaign() : nullptr;
	const FPaxCampaignBattle* Battle = Domain ? Domain->FindBattle(SelectedBattleId) : nullptr;
	if (TargetShipId > 0 && Battle && Battle->ShipIds.size() >= 12)
	{
		FReadoutScreenProjection Projection;
		if (ProjectReadoutWorld(*this, Position, Projection)
			&& !ReadoutSafeScreenArea(*this).IsInside(Projection.Pixel)) { return; }
	}
	EnsureCombatReadouts();
	if (CombatReadouts.IsEmpty()) { return; }
	const FReadoutStyle& Style = StyleFor(Kind);
	const bool bKillLane = IsKillReadout(Kind);
	const bool bMotion = PaxUiMotion::MotionEnabled();
	const int32 IncomingPriority = ReadoutPriorityValue(Kind);
	const double Framing = FMath::Max(1., CurrentFraming());

	// Fast normal hits on one target grow one existing number. The merge happens
	// before slot allocation, so the salvo cannot consume four protected slots or
	// fan out into a wall of separate digits. Criticals, kills and interceptions
	// are deliberately excluded from this path.
	if (Damage > 0 && TargetShipId > 0 && IsAggregatableReadout(Kind))
	{
		for (int32 Index = 0; Index < CombatReadouts.Num(); ++Index)
		{
			FCombatReadout& Existing = CombatReadouts[Index];
			if (!Existing.bActive || Existing.TargetShipId != TargetShipId) { continue; }
			if (!IsAggregatableReadout(Existing.Kind) || Existing.Damage <= 0) { continue; }
			// Prefer authority time: the shot journal is consumed late by the
			// presentation layer, so two fast shots can arrive many rendered frames
			// apart while still belonging to the same salvo. Fall back to presentation
			// age only for direct/test spawns that have no fire tick.
			if (FireTick > 0 && Existing.LastShotTick > 0)
			{
				if (FireTick < Existing.LastShotTick
					|| FireTick - Existing.LastShotTick > ReadoutAggregateFireTickWindow) { continue; }
			}
			else if (Existing.Age > ReadoutAggregateWindow) { continue; }
			Existing.Damage += Damage;
			Existing.LastShotTick = FireTick > 0 ? FireTick : Existing.LastShotTick;
			Existing.Label = FString::Printf(TEXT("%d"), Existing.Damage);
			Existing.Color = Color;
			// Once a salvo has reached the hull, its total cannot turn back into a
			// shield-only copy just because the newest fragment hit the barrier.
			Existing.Mark = Existing.Mark == EPaxCombatReadoutMark::HullBrackets
				? Existing.Mark : Mark;
			Existing.Kind = Existing.Damage >= 30 ? EReadoutKind::HeavyHit
				: Kind == EReadoutKind::ShieldHit ? EReadoutKind::ShieldHit : EReadoutKind::LightHit;
			const FReadoutStyle& MergeStyle = StyleFor(Existing.Kind);
			// Enter at the overshoot pose on every merge, not at the tiny intro pose:
			// the hit pulse is the visible answer to the new damage.
			Existing.Age = Existing.Delay + MergeStyle.IntroSeconds;
			Existing.CurrentScale = bMotion
				? MergeStyle.Overshoot * (1.f + ReadoutAggregatePulseAmount) : 1.f;
			Existing.CurrentOpacity = 1.f;
			Existing.HitPulse = 1.f;
			if (auto* Widget = CombatReadoutWidgets.IsValidIndex(Index) ? CombatReadoutWidgets[Index].Get() : nullptr)
			{
				if (auto* User = Cast<UPaxCombatReadoutWidget>(Widget->GetUserWidgetObject()))
				{
					User->SetReadout(Existing.Label, Existing.Color, MergeStyle.FontSize);
					User->SetReadoutEmphasis(false);
					User->SetReadoutMark(Existing.Mark);
					User->SetReadoutFontSize(FMath::RoundToInt(MergeStyle.FontSize * Existing.CurrentScale));
					User->SetReadoutOpacity(1.f);
				}
				Existing.Position = ClampReadoutWorldToSafeArea(*this, Existing.SourcePosition,
					Existing.Label, Existing.Kind, Widget);
				Widget->SetWorldLocation(Existing.Position);
				Widget->SetVisibility(true);
			}
			return;
		}
	}
	// One bounded pool. Prefer a free slot; only when all 16 are live does the
	// outgoing copy have to lose. The victim must be at least as expendable as the
	// incoming copy, so a normal hit can never recycle a kill or critical hit.
	int32 SlotIndex = INDEX_NONE;
	for (int32 Index = 0; Index < CombatReadouts.Num(); ++Index)
	{
		if (!CombatReadouts[Index].bActive) { SlotIndex = Index; break; }
	}
	if (SlotIndex == INDEX_NONE)
	{
		int32 VictimPriority = -1;
		float VictimAge = -1.f;
		for (int32 Index = 0; Index < CombatReadouts.Num(); ++Index)
		{
			const FCombatReadout& Candidate = CombatReadouts[Index];
			if (!Candidate.bActive) { continue; }
			const int32 CandidatePriority = ReadoutPriorityValue(Candidate.Kind);
			if (CandidatePriority < IncomingPriority) { continue; }
			// A protected copy is never the victim of another protected copy. If the
			// pool is completely full of protected results, the new one is dropped;
			// the player keeps the results already on screen. Normal tiers still
			// recycle their own slots below.
			if (IsProtectedReadout(Candidate.Kind) && IsProtectedReadout(Kind)) { continue; }
			// Within one priority tier, retire the oldest copy first. This keeps a
			// fresh normal hit visible instead of immediately replacing it with another
			// normal hit.
			if (CandidatePriority > VictimPriority
				|| (CandidatePriority == VictimPriority && Candidate.Age > VictimAge))
			{
				VictimPriority = CandidatePriority;
				VictimAge = Candidate.Age;
				SlotIndex = Index;
			}
		}
		// Every live copy is more important than the incoming one. Drop the copy,
		// not a protected readout; the impact itself still gets its full VFX/audio.
		if (SlotIndex == INDEX_NONE) { return; }
	}
	FCombatReadout& Slot = CombatReadouts[SlotIndex];
	// Recycle before the lane scan, so the old occupant cannot claim a lane or
	// count as a fresh hit for the copy that is about to replace it.
	Slot.bActive = false;
	FVector Spawn = Position;
	FVector ToEye = FVector::ForwardVector;
	FVector Right = FVector::RightVector;
	if (IsValid(BattleCamera.Get()))
	{
		const FVector Eye = BattleCamera->GetComponentLocation();
		ToEye = (Eye - Position).GetSafeNormal();
		Right = BattleCamera->GetRightVector();
		if (!ToEye.IsNearlyZero())
		{
			Spawn += ToEye * FMath::Max(240., Framing * ReadoutEyeShare);
		}
	}
	// A salvo on one ship used to land every number on the same spot. Occupied
	// lanes are derived from the live copies of this cluster, so the second and
	// third hits step sideways instead of drawing into the first number. The
	// preferred side is the open side of the battle frame: a hit near the right
	// inspector fans left, not under the panel.
	int32 Lane = 0;
	float Delay = Style.Delay;
	if (!bKillLane)
	{
		bool UsedLanes[ReadoutLaneCount] = {};
		const double ClusterSq = FMath::Square(Framing * ReadoutClusterShare);
		for (const FCombatReadout& Other : CombatReadouts)
		{
			if (!Other.bActive || IsKillReadout(Other.Kind)) { continue; }
			if (FVector::DistSquared(Other.SourcePosition, Spawn) > ClusterSq) { continue; }
			if (Other.Lane >= 0 && Other.Lane < ReadoutLaneCount) { UsedLanes[Other.Lane] = true; }
		}
		const bool bBaseLeft = ((Spawn - GetBattleFocusWorldPosition()) | Right) < 0.;
		const int32 Order[ReadoutLaneCount] = {
			0, bBaseLeft ? 1 : 2, bBaseLeft ? 2 : 1, bBaseLeft ? 3 : 4, bBaseLeft ? 4 : 3 };
		Lane = 0;
		for (const int32 Candidate : Order)
		{
			if (!UsedLanes[Candidate]) { Lane = Candidate; break; }
		}
		const int32 Side = (Lane + 1) / 2;
		const double Sign = (Lane & 1) ? 1. : -1.;
		Spawn += Right * (Sign * Side * Framing * ReadoutLaneShare);
		// Numbers from the same salvo enter one after another. Count only fresh
		// copies in this cluster: a hit arriving a second later starts immediately.
		int32 FreshHits = 0;
		for (const FCombatReadout& Other : CombatReadouts)
		{
			if (!Other.bActive || IsKillReadout(Other.Kind) || Other.Age >= ReadoutHitFreshSeconds) { continue; }
			if (FVector::DistSquared(Other.SourcePosition, Spawn) > ClusterSq) { continue; }
			++FreshHits;
		}
		Delay += FMath::Min(FreshHits * ReadoutHitStaggerSeconds, ReadoutHitStaggerCap);
	}
	const FVector Source=Spawn;
	Slot.Label = Label;
	Slot.SourcePosition = Source;
	Slot.Position = ClampReadoutWorldToSafeArea(*this,Source,Label,Kind);
	Slot.Color = Color;
	Slot.Age = 0.f;
	Slot.Delay = FMath::Max(0.f, Delay);
	Slot.FramingCm = float(Framing);
	Slot.Lane = Lane;
	Slot.Kind = Kind;
	Slot.Mark = Mark;
	Slot.TargetShipId = TargetShipId;
	Slot.Damage = Damage;
	Slot.LastShotTick = FireTick;
	Slot.HitPulse = 0.f;
	Slot.CurrentScale = bMotion ? Style.StartScale : 1.f;
	Slot.CurrentOpacity = bMotion && Slot.Delay > 0.f ? 0.f : 1.f;
	Slot.bActive = true;
	if (auto* Widget = CombatReadoutWidgets.IsValidIndex(SlotIndex) ? CombatReadoutWidgets[SlotIndex].Get() : nullptr)
	{
		if (Widget->GetUserWidgetObject() == nullptr) { Widget->InitWidget(); }
		if (auto* User = Cast<UPaxCombatReadoutWidget>(Widget->GetUserWidgetObject()))
		{
			User->SetReadout(Label, Color, Style.FontSize);
			User->SetReadoutEmphasis(IsProtectedReadout(Kind));
			User->SetReadoutMark(Mark);
			// Spawn already in the entrance pose, so the first rendered frame does
			// not flash the final size before the punch starts (or reveal the kill
			// word before its damage beat has landed).
			User->SetReadoutFontSize(FMath::RoundToInt(Style.FontSize * Slot.CurrentScale));
			User->SetReadoutOpacity(Slot.CurrentOpacity);
			// The arranged Slate box is authoritative for the clamp. The spawn-time
			// estimate is only the first frame before this widget has measured itself.
			Slot.Position=ClampReadoutWorldToSafeArea(*this,Source,Label,Kind,Widget);
		}
		Widget->SetWorldLocation(Slot.Position);
		Widget->SetVisibility(true);
	}
}

void APaxCampaignVisualsActor::LayoutLargeBattleReadouts()
{
	const FPaxCampaign* Domain = IsValid(Campaign) ? Campaign->GetCampaign() : nullptr;
	const FPaxCampaignBattle* Battle = Domain ? Domain->FindBattle(SelectedBattleId) : nullptr;
	if (!Battle || Battle->ShipIds.size() < 12 || CombatReadouts.IsEmpty()) { return; }
	const FBox2D Safe = ReadoutSafeScreenArea(*this);
	TArray<int32> Order;
	for (int32 Index = 0; Index < CombatReadouts.Num(); ++Index)
		if (CombatReadouts[Index].bActive && CombatReadoutWidgets.IsValidIndex(Index)
			&& CombatReadoutWidgets[Index]) { Order.Add(Index); }
	Order.StableSort([this](int32 A, int32 B)
	{
		return ReadoutPriorityValue(CombatReadouts[A].Kind) < ReadoutPriorityValue(CombatReadouts[B].Kind);
	});
	TArray<FBox2D> Occupied;
	constexpr double Gap = 6.;
	for (int32 Index : Order)
	{
		FCombatReadout& Readout = CombatReadouts[Index];
		auto* Widget = CombatReadoutWidgets[Index].Get();
		FVector Anchor = Readout.SourcePosition;
		const float LocalAge = Readout.Age - Readout.Delay;
		if (PaxUiMotion::MotionEnabled() && LocalAge > 0.f)
			Anchor.Z += Readout.FramingCm * StyleFor(Readout.Kind).RiseShare
				* ReadoutEaseOut(FMath::Min(LocalAge / .30f, 1.f));
		Anchor = ClampReadoutWorldToSafeArea(*this, Anchor, Readout.Label, Readout.Kind, Widget);
		FReadoutScreenProjection Projection;
		if (!ProjectReadoutWorld(*this, Anchor, Projection)) { Widget->SetVisibility(false); continue; }
		const FVector2D Half = ReadoutHalfExtent(Readout.Label, Readout.Kind, Widget, ReadoutPeakScale(Readout.Kind));
		const double StepX = FMath::Max(48., Half.X + Gap);
		const double StepY = FMath::Max(36., Half.Y + Gap);
		bool Found = false;
		FVector2D Chosen;
		for (int32 Ring = 0; Ring <= 10 && !Found; ++Ring)
		{
			for (int32 Y = -Ring; Y <= Ring && !Found; ++Y)
			for (int32 X = -Ring; X <= Ring && !Found; ++X)
			{
				if (FMath::Max(FMath::Abs(X), FMath::Abs(Y)) != Ring) { continue; }
				const FVector2D Candidate = ClampReadoutScreenPoint(Projection.Pixel + FVector2D(X * StepX, Y * StepY),
					Half, Safe, Projection.Viewport);
				const FBox2D Box(Candidate - Half, Candidate + Half);
				bool Free = true;
				for (const FBox2D& Other : Occupied)
					if (Box.Min.X < Other.Max.X + Gap && Box.Max.X + Gap > Other.Min.X
						&& Box.Min.Y < Other.Max.Y + Gap && Box.Max.Y + Gap > Other.Min.Y)
					{ Free = false; break; }
				if (Free) { Chosen = Candidate; Occupied.Add(Box); Found = true; }
			}
		}
		if (!Found) { Widget->SetVisibility(false); continue; }
		const double NdcX = Chosen.X / double(Projection.Viewport.X) * 2. - 1.;
		const double NdcY = 1. - Chosen.Y / double(Projection.Viewport.Y) * 2.;
		Readout.Position = Projection.Eye + Projection.Forward * Projection.Depth
			+ Projection.Right * (NdcX * Projection.Depth * Projection.TanHorizontal)
			+ Projection.Up * (NdcY * Projection.Depth * Projection.TanVertical);
		Widget->SetWorldLocation(Readout.Position);
		Widget->SetVisibility(true);
	}
}

void APaxCampaignVisualsActor::AdvanceCombatReadouts(float DeltaSeconds)
{
	if (DeltaSeconds <= 0.f) { return; }
	const bool bMotion = PaxUiMotion::MotionEnabled();
	for (int32 Index = 0; Index < CombatReadouts.Num(); ++Index)
	{
		FCombatReadout& Readout = CombatReadouts[Index];
		if (!Readout.bActive) { continue; }
		auto* Widget = CombatReadoutWidgets.IsValidIndex(Index) ? CombatReadoutWidgets[Index].Get() : nullptr;
		Readout.Age += DeltaSeconds;
		const FReadoutStyle& Style = StyleFor(Readout.Kind);
		if (Readout.Age >= Readout.Delay + Style.Life || Widget == nullptr)
		{
			Readout.bActive = false;
			Readout.CurrentOpacity = 0.f;
			if (Widget != nullptr) { Widget->SetVisibility(false); }
			continue;
		}
		const float LocalAge = Readout.Age - Readout.Delay;
		if (LocalAge < 0.f)
		{
			Readout.CurrentScale = bMotion ? Style.StartScale : 1.f;
			Readout.CurrentOpacity = 0.f;
			if (auto* User = Cast<UPaxCombatReadoutWidget>(Widget->GetUserWidgetObject()))
			{
				User->SetReadoutOpacity(0.f);
			}
			continue;
		}
		const float Alpha = LocalAge / FMath::Max(Style.Life, .01f);
		FVector Location = Readout.SourcePosition;
		if (bMotion)
		{
			// A short eased lift, not a linear float: the copy leaves the impact and
			// settles into its lane within a beat, then holds still while it fades.
			const float Drift = ReadoutEaseOut(FMath::Min(LocalAge / .30f, 1.f));
			Location.Z += Readout.FramingCm * Style.RiseShare * Drift;
		}
		// Camera pans, zoom and the inspector inset can change during the copy's
		// lifetime. Re-clamp the glyph box every presentation tick, not only once at
		// spawn, so a live readout cannot slide under the inspector afterwards.
		Location = ClampReadoutWorldToSafeArea(*this,Location,Readout.Label,Readout.Kind,Widget);
		Readout.Position = Location;
		Widget->SetWorldLocation(Location);
		const float FadeT = FMath::Clamp((Alpha - ReadoutFadeStart) / (1.f - ReadoutFadeStart), 0.f, 1.f);
		const float Opacity = 1.f - FadeT * FadeT * (3.f - 2.f * FadeT);
		const float Pulse = bMotion ? 1.f + Readout.HitPulse * ReadoutAggregatePulseAmount : 1.f;
		const float Scale = (bMotion ? ReadoutPunchScale(Style, LocalAge) : 1.f) * Pulse;
		Readout.CurrentScale = Scale;
		Readout.CurrentOpacity = Opacity;
		Readout.HitPulse = FMath::Max(0.f, Readout.HitPulse - DeltaSeconds / ReadoutAggregatePulseSeconds);
		if (auto* User = Cast<UPaxCombatReadoutWidget>(Widget->GetUserWidgetObject()))
		{
			User->SetReadoutFontSize(FMath::RoundToInt(Style.FontSize * Scale));
			User->SetReadoutOpacity(Opacity);
		}
	}
}

void APaxCampaignVisualsActor::ClearCombatReadouts()
{
	for (int32 Index = 0; Index < CombatReadouts.Num(); ++Index)
	{
		CombatReadouts[Index].bActive = false;
		CombatReadouts[Index].SourcePosition = FVector::ZeroVector;
		CombatReadouts[Index].Lane = 0;
		CombatReadouts[Index].Delay = 0.f;
		CombatReadouts[Index].FramingCm = 0.f;
		CombatReadouts[Index].CurrentScale = 1.f;
		CombatReadouts[Index].CurrentOpacity = 0.f;
		CombatReadouts[Index].TargetShipId = 0;
		CombatReadouts[Index].Damage = 0;
		CombatReadouts[Index].LastShotTick = 0;
		CombatReadouts[Index].HitPulse = 0.f;
		CombatReadouts[Index].Kind = EPaxCombatReadoutKind::LightHit;
		CombatReadouts[Index].Mark = EPaxCombatReadoutMark::None;
		if (CombatReadoutWidgets.IsValidIndex(Index))
		{
			if (auto* Widget = CombatReadoutWidgets[Index].Get()) { Widget->SetVisibility(false); }
		}
	}
}

bool APaxCampaignVisualsActor::IsPlayerShip(int32 ShipId) const
{
	if (!IsValid(Campaign) || !Campaign->HasActiveGame() || ShipId <= 0) { return false; }
	const auto* Domain = Campaign->GetCampaign();
	const auto* Ship = Domain != nullptr ? Domain->FindShip(ShipId) : nullptr;
	return Ship != nullptr && Ship->OwnerEmpireId == Campaign->GetPlayerEmpireId();
}

int32 APaxCampaignVisualsActor::KillingEmpireFor(int32 TargetShipId) const
{
	// Empire ids are zero-based, so "no attributed killer" must be INDEX_NONE.
	if (!IsValid(Campaign) || !Campaign->HasActiveGame() || TargetShipId <= 0) { return INDEX_NONE; }
	const auto& Journal = Campaign->GetCampaign()->GetCombatShotJournal();
	for (int32 Index = static_cast<int32>(Journal.size()) - 1; Index >= 0; --Index)
	{
		const auto& Shot = Journal[Index];
		if (Shot.TargetShipId != TargetShipId || Shot.BattleId != SelectedBattleId) { continue; }
		if (!Shot.bHit || Shot.HullDamage <= 0) { continue; }
		return Shot.SourceEmpireId;
	}
	return INDEX_NONE;
}

int32 APaxCampaignVisualsActor::GetActiveCombatReadoutCountForTesting() const
{
	int32 Count = 0;
	for (const FCombatReadout& Readout : CombatReadouts) { if (Readout.bActive) { ++Count; } }
	return Count;
}

const APaxCampaignVisualsActor::FCombatReadout* APaxCampaignVisualsActor::ActiveCombatReadout(int32 Index) const
{
	if (Index < 0) { return nullptr; }
	for (const FCombatReadout& Readout : CombatReadouts)
	{
		if (!Readout.bActive) { continue; }
		if (Index-- == 0) { return &Readout; }
	}
	return nullptr;
}

FString APaxCampaignVisualsActor::GetCombatReadoutTextForTesting(int32 Index) const
{
	const FCombatReadout* Readout = ActiveCombatReadout(Index);
	return Readout != nullptr ? Readout->Label : FString();
}

FLinearColor APaxCampaignVisualsActor::GetCombatReadoutColorForTesting(int32 Index) const
{
	const FCombatReadout* Readout = ActiveCombatReadout(Index);
	return Readout != nullptr ? Readout->Color : FLinearColor::Transparent;
}

float APaxCampaignVisualsActor::GetCombatReadoutWorldSizeForTesting(int32 Index) const
{
	const FCombatReadout* Readout = ActiveCombatReadout(Index);
	if (Readout == nullptr) { return 0.f; }
	// Test/lane proxy, not a render size: the glyph is screen-space. Keeping the
	// proxy derived from the spawn framing avoids storing a second size field.
	return float(FMath::Clamp(double(Readout->FramingCm) * ReadoutSizeShare, 18., 1500.))
		* StyleFor(Readout->Kind).WorldScale;
}

int32 APaxCampaignVisualsActor::GetCombatReadoutFontSizeForTesting(int32 Index) const
{
	const FCombatReadout* Readout = ActiveCombatReadout(Index);
	return Readout != nullptr ? StyleFor(Readout->Kind).FontSize : 0;
}

float APaxCampaignVisualsActor::GetCombatReadoutScaleForTesting(int32 Index) const
{
	const FCombatReadout* Readout = ActiveCombatReadout(Index);
	return Readout != nullptr ? Readout->CurrentScale : 0.f;
}

float APaxCampaignVisualsActor::GetCombatReadoutOpacityForTesting(int32 Index) const
{
	const FCombatReadout* Readout = ActiveCombatReadout(Index);
	return Readout != nullptr ? Readout->CurrentOpacity : 0.f;
}

float APaxCampaignVisualsActor::GetCombatReadoutHitPulseForTesting(int32 Index) const
{
	const FCombatReadout* Readout = ActiveCombatReadout(Index);
	return Readout != nullptr ? Readout->HitPulse : 0.f;
}

int32 APaxCampaignVisualsActor::GetCombatReadoutTargetShipIdForTesting(int32 Index) const
{
	const FCombatReadout* Readout = ActiveCombatReadout(Index);
	return Readout != nullptr ? Readout->TargetShipId : 0;
}

int32 APaxCampaignVisualsActor::GetCombatReadoutDamageForTesting(int32 Index) const
{
	const FCombatReadout* Readout = ActiveCombatReadout(Index);
	return Readout != nullptr ? Readout->Damage : 0;
}

uint64 APaxCampaignVisualsActor::GetCombatReadoutLastShotTickForTesting(int32 Index) const
{
	const FCombatReadout* Readout = ActiveCombatReadout(Index);
	return Readout != nullptr ? Readout->LastShotTick : 0;
}

FString APaxCampaignVisualsActor::GetCombatReadoutKindNameForTesting(int32 Index) const
{
	const FCombatReadout* Readout = ActiveCombatReadout(Index);
	if (Readout == nullptr) { return FString(); }
	switch (Readout->Kind)
	{
	case EPaxCombatReadoutKind::Intercept: return TEXT("Intercept");
	case EPaxCombatReadoutKind::ShieldHit: return TEXT("ShieldHit");
	case EPaxCombatReadoutKind::LightHit: return TEXT("LightHit");
	case EPaxCombatReadoutKind::HeavyHit: return TEXT("HeavyHit");
	case EPaxCombatReadoutKind::CriticalHit: return TEXT("CriticalHit");
	case EPaxCombatReadoutKind::ShieldBreak: return TEXT("ShieldBreak");
	case EPaxCombatReadoutKind::Kill: return TEXT("Kill");
	default: return TEXT("Unknown");
	}
}

FString APaxCampaignVisualsActor::GetCombatReadoutMarkNameForTesting(int32 Index) const
{
	const FCombatReadout* Readout = ActiveCombatReadout(Index);
	if (Readout == nullptr) { return FString(); }
	for (int32 Slot = 0; Slot < CombatReadouts.Num(); ++Slot)
	{
		if (&CombatReadouts[Slot] != Readout) { continue; }
		const auto* Widget = CombatReadoutWidgets.IsValidIndex(Slot) ? CombatReadoutWidgets[Slot].Get() : nullptr;
		const auto* User = Widget != nullptr ? Cast<UPaxCombatReadoutWidget>(Widget->GetUserWidgetObject()) : nullptr;
		return User != nullptr ? User->GetReadoutMarkNameForTesting()
			: PaxCombatReadoutMarkName(Readout->Mark);
	}
	return PaxCombatReadoutMarkName(Readout->Mark);
}

FVector APaxCampaignVisualsActor::GetCombatReadoutPositionForTesting(int32 Index) const
{
	const FCombatReadout* Readout = ActiveCombatReadout(Index);
	if (Readout == nullptr) { return FVector::ZeroVector; }
	for (int32 Slot = 0; Slot < CombatReadouts.Num(); ++Slot)
	{
		if (&CombatReadouts[Slot] != Readout) { continue; }
		const auto* Widget = CombatReadoutWidgets.IsValidIndex(Slot) ? CombatReadoutWidgets[Slot].Get() : nullptr;
		return Widget != nullptr ? Widget->GetComponentLocation() : Readout->Position;
	}
	return Readout->Position;
}

FBox2D APaxCampaignVisualsActor::GetCombatReadoutSafeScreenAreaForTesting() const
{
	return ReadoutSafeScreenArea(*this);
}

FBox2D APaxCampaignVisualsActor::GetCombatReadoutScreenBoundsForTesting(int32 Index) const
{
	const FCombatReadout* Readout = ActiveCombatReadout(Index);
	if (Readout == nullptr) { return FBox2D(ForceInit); }
	FVector World=Readout->Position;
	for (int32 Slot = 0; Slot < CombatReadouts.Num(); ++Slot)
	{
		if (&CombatReadouts[Slot] != Readout) { continue; }
		const auto* Widget = CombatReadoutWidgets.IsValidIndex(Slot) ? CombatReadoutWidgets[Slot].Get() : nullptr;
		if (Widget != nullptr)
		{
			// A hidden copy paints nothing, so it has no screen rectangle. The capture
			// guard rejects empty readout rectangles.
			if (!Widget->IsVisible()) { return FBox2D(ForceInit); }
			World=Widget->GetComponentLocation();
		}
		break;
	}
	FReadoutScreenProjection Projection;
	if (!ProjectReadoutWorld(*this,World,Projection)) { return FBox2D(ForceInit); }
	const UWidgetComponent* Widget=nullptr;
	for (int32 Slot = 0; Slot < CombatReadouts.Num(); ++Slot)
	{
		if (&CombatReadouts[Slot] != Readout) { continue; }
		Widget=CombatReadoutWidgets.IsValidIndex(Slot) ? CombatReadoutWidgets[Slot].Get() : nullptr;
		break;
	}
	const FVector2D Half=ReadoutHalfExtent(Readout->Label,Readout->Kind,Widget,
		Readout->CurrentScale);
	return FBox2D(Projection.Pixel-Half,Projection.Pixel+Half);
}

void APaxCampaignVisualsActor::SpawnCombatReadoutForTesting(const FVector& Position,const FString& Label,
	const EPaxCombatReadoutKind Kind,const int32 TargetShipId,const int32 Damage,
	const FLinearColor& Color)
{
	const FLinearColor EffectiveColor=Color.Equals(FLinearColor::Transparent,.001f)
		? (Kind==EPaxCombatReadoutKind::Kill?FPaxUiTheme::Ready()
			:Kind==EPaxCombatReadoutKind::CriticalHit?FPaxUiTheme::Amber()
			:Kind==EPaxCombatReadoutKind::ShieldBreak?FLinearColor(.56f,.92f,1.f,1.f)
			:Kind==EPaxCombatReadoutKind::ShieldHit||Kind==EPaxCombatReadoutKind::Intercept
			?FPaxUiTheme::Cyan():FPaxUiTheme::Amber())
		: Color;
	// The test hook mirrors the production branch: a shield-only copy owns the ring,
	// a copy that reached the hull owns brackets. The fill colour is independent.
	const EPaxCombatReadoutMark Mark=Kind==EPaxCombatReadoutKind::ShieldHit
		? EPaxCombatReadoutMark::ShieldRing
		: Kind==EPaxCombatReadoutKind::ShieldBreak ? EPaxCombatReadoutMark::ShieldBreak
		: Kind==EPaxCombatReadoutKind::LightHit||Kind==EPaxCombatReadoutKind::HeavyHit
			||Kind==EPaxCombatReadoutKind::CriticalHit
		? EPaxCombatReadoutMark::HullBrackets : EPaxCombatReadoutMark::None;
	SpawnCombatReadout(Position,Label,EffectiveColor,Kind,TargetShipId,Damage,0,Mark);
	LayoutLargeBattleReadouts();
}

void APaxCampaignVisualsActor::SpawnCombatReadoutSafeAreaFixtureForTesting()
{
	if (!IsValid(BattleCamera)) { return; }
	// The fixture deliberately starts outside every safe edge. The production
	// spawn and per-tick clamp are the only things that move these copies inward.
	const FVector Focus=GetBattleFocusWorldPosition();
	const FVector Eye=BattleCamera->GetComponentLocation();
	const FVector Forward=BattleCamera->GetForwardVector();
	const FVector Right=BattleCamera->GetRightVector();
	const FVector Up=BattleCamera->GetUpVector();
	const FIntPoint Viewport=ReadoutViewportSize(GetWorld());
	const double Depth=FMath::Max(1.,double((Focus-Eye)|Forward));
	const double TanHorizontal=FMath::Max(FMath::Tan(FMath::DegreesToRadians(double(BattleCamera->FieldOfView)*.5)),.01);
	const double TanVertical=TanHorizontal/(double(Viewport.X)/double(Viewport.Y));
	const auto At=[&](float NdcX,float NdcY)
	{
		return Eye+Forward*Depth+Right*(NdcX*Depth*TanHorizontal)+Up*(NdcY*Depth*TanVertical);
	};
	SpawnCombatReadoutForTesting(At(1.35f,.55f),TEXT("ABSCHUSS"),EPaxCombatReadoutKind::Kill);
	SpawnCombatReadoutForTesting(At(1.45f,-1.15f),TEXT("27!"),EPaxCombatReadoutKind::CriticalHit);
	SpawnCombatReadoutForTesting(At(-1.30f,1.20f),TEXT("14"),EPaxCombatReadoutKind::LightHit);
	SpawnCombatReadoutForTesting(At(-1.45f,-1.25f),TEXT("SCHILD"),EPaxCombatReadoutKind::ShieldHit);
}

void APaxCampaignVisualsActor::HideCombatReadoutWidgetsForTesting()
{
	for (int32 Index = 0; Index < CombatReadouts.Num(); ++Index)
	{
		if (!CombatReadouts[Index].bActive) { continue; }
		if (auto* Widget = CombatReadoutWidgets.IsValidIndex(Index) ? CombatReadoutWidgets[Index].Get() : nullptr)
		{
			Widget->SetVisibility(false);
		}
	}
}

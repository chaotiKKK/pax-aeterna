#include "PaxCampaignVisualsActor.h"
#include "Camera/CameraComponent.h"
#include "Engine/GameViewportClient.h"
#include "PaxCampaignSubsystem.h"

namespace
{
    constexpr int32 AdaptiveThreatCount = 3;
    constexpr float AdaptiveCameraTravelSeconds = .58f;

    // Quintic ease-in/ease-out: zero velocity at both endpoints and strictly
    // monotone in between, so the lens cannot overshoot or snap back at rest.
    float EaseCameraTravel(float Alpha)
    {
        Alpha = FMath::Clamp(Alpha, 0.f, 1.f);
        return Alpha * Alpha * Alpha * (Alpha * (Alpha * 6.f - 15.f) + 10.f);
    }
}

float APaxCampaignVisualsActor::GetBattleZoomScale() const
{
    return FMath::Clamp(BattleZoomBaseDistance / FMath::Max(BattleDistance, 1.f),
        MinBattleZoomScale, MaxBattleZoomScale);
}

void APaxCampaignVisualsActor::ZoomBattle(float Steps)
{
    if(SelectedBattleId<=0 || !FMath::IsFinite(Steps))return;
    CancelBattleCameraTravel();
    bBattleCameraPinned=true;bAutomaticBattleFraming=false;bAdaptiveBattleFraming=false;
    bNeedsAdaptiveBattleFraming=false;
    const float CurrentScale = FMath::Clamp(BattleZoomBaseDistance / FMath::Max(BattleDistance, 1.f),
        MinBattleZoomScale, MaxBattleZoomScale);
    const float NextScale = FMath::Clamp(CurrentScale * FMath::Pow(.85f, -Steps),
        MinBattleZoomScale, MaxBattleZoomScale);
    BattleDistance = FMath::Clamp(BattleZoomBaseDistance / NextScale, 700.f, 90000.f);
    UpdateBattleCamera();
}

void APaxCampaignVisualsActor::ZoomBattleByRatio(float Ratio)
{
    if(SelectedBattleId<=0 || !FMath::IsFinite(Ratio) || Ratio<=0.f)return;
    CancelBattleCameraTravel();
    bBattleCameraPinned=true;bAutomaticBattleFraming=false;bAdaptiveBattleFraming=false;
    bNeedsAdaptiveBattleFraming=false;
    const float CurrentScale = FMath::Clamp(BattleZoomBaseDistance / FMath::Max(BattleDistance, 1.f),
        MinBattleZoomScale, MaxBattleZoomScale);
    const float NextScale = FMath::Clamp(CurrentScale * Ratio, MinBattleZoomScale, MaxBattleZoomScale);
    BattleDistance = FMath::Clamp(BattleZoomBaseDistance / NextScale, 700.f, 90000.f);
    UpdateBattleCamera();
}
void APaxCampaignVisualsActor::OrbitBattle(float YawDelta,float PitchDelta)
{
    if(SelectedBattleId<=0 || !FMath::IsFinite(YawDelta) || !FMath::IsFinite(PitchDelta))return;
    CancelBattleCameraTravel();
    bBattleCameraPinned=true;bAutomaticBattleFraming=false;bAdaptiveBattleFraming=false;
    bNeedsAdaptiveBattleFraming=false;
    BattleYaw=FMath::Fmod(BattleYaw+YawDelta,360.f);BattlePitch=FMath::Clamp(BattlePitch+PitchDelta,10.f,80.f);UpdateBattleCamera();
}
FVector2D APaxCampaignVisualsActor::BattlePanWorldFromPixels(const FVector2D& PixelDelta,
    const FVector2D& ViewportSize, float FieldOfViewDegrees, float DistanceCm, float PitchDegrees)
{
    if (!FMath::IsFinite(PixelDelta.X) || !FMath::IsFinite(PixelDelta.Y) || !FMath::IsFinite(ViewportSize.X)
        || ViewportSize.X <= 0.0 || !FMath::IsFinite(FieldOfViewDegrees) || !FMath::IsFinite(DistanceCm)
        || DistanceCm <= 0.0f || !FMath::IsFinite(PitchDegrees)) { return FVector2D::ZeroVector; }
    const double FocalPixels = double(ViewportSize.X) / (2.0 * FMath::Tan(FMath::DegreesToRadians(double(FieldOfViewDegrees) * 0.5)));
    if (FocalPixels <= 0.0) { return FVector2D::ZeroVector; }
    const double Distance = double(DistanceCm);
    const double PitchRadians = FMath::DegreesToRadians(FMath::Abs(double(PitchDegrees)));
    const double RightWorld = double(PixelDelta.X) * Distance / FocalPixels;
    const double ForwardWorld = double(PixelDelta.Y) * Distance
        / (FocalPixels * FMath::Max(FMath::Sin(PitchRadians), 0.15));
    return FVector2D(RightWorld, ForwardWorld);
}

void APaxCampaignVisualsActor::PanBattlePixels(const FVector2D& PixelDelta, const FVector2D& ViewportSize)
{
    if (SelectedBattleId <= 0 || !BattleCamera) { return; }
    const FVector2D World = BattlePanWorldFromPixels(PixelDelta, ViewportSize,
        BattleCamera->FieldOfView, BattleDistance, BattlePitch);
    if (World.IsNearlyZero()) { return; }
    PanBattle(float(World.X), float(World.Y));
}

void APaxCampaignVisualsActor::PanBattle(float RightDelta,float ForwardDelta)
{
    if(SelectedBattleId<=0 || !FMath::IsFinite(RightDelta) || !FMath::IsFinite(ForwardDelta))return;
    CancelBattleCameraTravel();
    bBattleCameraPinned=true;bAutomaticBattleFraming=false;bAdaptiveBattleFraming=false;
    bNeedsAdaptiveBattleFraming=false;
    FVector Forward=BattleCamera->GetForwardVector();Forward.Z=0;Forward.Normalize();
    BattlePan+=BattleCamera->GetRightVector()*RightDelta+Forward*ForwardDelta;
    ClampBattlePan();
    UpdateBattleCamera();
}

void APaxCampaignVisualsActor::SetBattleFramingAspectRatioForTesting(float AspectRatio)
{
    BattleFramingAspectRatioForTesting = FMath::IsFinite(AspectRatio) && AspectRatio >= .5f
        ? FMath::Clamp(AspectRatio, .5f, 4.f) : 0.f;
    if (bAutomaticBattleFraming && !bBattleCameraPinned)
    {
		if (bAdaptiveBattleFraming) { FrameAdaptiveBattleForCombat(false); }
        else { FrameBattleForObservation(); }
    }
}

double APaxCampaignVisualsActor::BattleViewportAspect() const
{
    if (FMath::IsFinite(BattleFramingAspectRatioForTesting) && BattleFramingAspectRatioForTesting >= .5f)
    {
        return FMath::Clamp(double(BattleFramingAspectRatioForTesting), .5, 4.);
    }
    double Aspect = 16. / 9.;
    if (UWorld* World = GetWorld())
    {
        if (UGameViewportClient* Viewport = World->GetGameViewport())
        {
            FVector2D ViewportSize = FVector2D::ZeroVector;
            Viewport->GetViewportSize(ViewportSize);
            if (ViewportSize.X > 1. && ViewportSize.Y > 1.)
            {
                Aspect = ViewportSize.X / ViewportSize.Y;
            }
        }
    }
    return FMath::Clamp(Aspect, .5, 4.);
}

bool APaxCampaignVisualsActor::BuildAdaptiveBattleFrame(TArray<int32>& OutShips, int32& OutTargetShipId,
    TArray<int32>& OutThreatShipIds) const
{
    OutShips.Reset();
    OutThreatShipIds.Reset();
    OutTargetShipId = 0;
    if (SelectedBattleId <= 0 || !IsValid(Campaign) || !Campaign->HasActiveGame()) { return false; }
    const FPaxCampaign* Domain = Campaign->GetCampaign();
    const FPaxCampaignBattle* Battle = Domain ? Domain->FindBattle(SelectedBattleId) : nullptr;
    if (Battle == nullptr) { return false; }

    const int32 FocusEmpire = ObserverEmpireOverride >= 0
        ? ObserverEmpireOverride : Domain->GetState().PlayerEmpireId;
    TArray<int32> FriendShipIds, HostileShipIds;
    TSet<int32> FriendSet, HostileSet;
    for (const int32 ShipId : Battle->ShipIds)
    {
        const FPaxCampaignShip* Ship = Domain->FindShip(ShipId);
        if (Ship == nullptr || Ship->Hull <= 0 || Ship->BattleId != SelectedBattleId) { continue; }
        if (Ship->OwnerEmpireId == FocusEmpire)
        {
            FriendShipIds.Add(ShipId);
            FriendSet.Add(ShipId);
        }
        else if (Domain->IsHostile(FocusEmpire, Ship->OwnerEmpireId))
        {
            HostileShipIds.Add(ShipId);
            HostileSet.Add(ShipId);
        }
    }

    // A spectator with no surviving own hull still receives a complete frame
    // rather than an empty camera or a stale ship-only shot.
    if (FriendShipIds.IsEmpty())
    {
        for (const int32 ShipId : Battle->ShipIds)
        {
            const FPaxCampaignShip* Ship = Domain->FindShip(ShipId);
            if (Ship && Ship->Hull > 0 && Ship->BattleId == SelectedBattleId) { OutShips.AddUnique(ShipId); }
        }
        return !OutShips.IsEmpty();
    }

    auto FindShip = [Domain](int32 ShipId) -> const FPaxCampaignShip*
    {
        return ShipId > 0 ? Domain->FindShip(ShipId) : nullptr;
    };
    const auto IsHostileContact = [&](int32 ShipId)
    {
        const FPaxCampaignShip* Ship = FindShip(ShipId);
        return Ship != nullptr && Ship->Hull > 0 && Ship->BattleId == SelectedBattleId
            && HostileSet.Contains(ShipId);
    };

    int32 PrimaryShipId = 0;
    for (const int32 ShipId : SelectedShipIds)
    {
        if (FriendSet.Contains(ShipId)) { PrimaryShipId = ShipId; break; }
    }
    if (PrimaryShipId == 0)
    {
        // Prefer a friendly ship that is actually engaging a valid enemy, so the
        // target and the next threats share one coherent player viewpoint.
        for (const int32 ShipId : FriendShipIds)
        {
            const FPaxCampaignShip* Ship = FindShip(ShipId);
            if (Ship && (IsHostileContact(Ship->AttackTargetShipId) || IsHostileContact(Ship->TargetShipId)))
            {
                PrimaryShipId = ShipId;
                break;
            }
        }
    }
    if (PrimaryShipId == 0) { PrimaryShipId = FriendShipIds[0]; }
    const FPaxCampaignShip* Primary = FindShip(PrimaryShipId);
    if (Primary == nullptr) { return false; }

    // The live fire-control target is the visible "Ziel"; the explicit attack
    // order is only a fallback while fire control has not acquired a contact.
    if (IsHostileContact(Primary->TargetShipId)) { OutTargetShipId = Primary->TargetShipId; }
    else if (IsHostileContact(Primary->AttackTargetShipId)) { OutTargetShipId = Primary->AttackTargetShipId; }

    const FVector PrimaryPosition = SystemPosition(Battle->SystemId)
        + FVector(Primary->BattleX, Primary->BattleY, 0.);
    auto DistanceToPrimary = [&](const FPaxCampaignShip& Ship)
    {
        return FVector::DistSquared2D(PrimaryPosition,
            SystemPosition(Battle->SystemId) + FVector(Ship.BattleX, Ship.BattleY, 0.));
    };
    if (OutTargetShipId == 0)
    {
        double BestDistance = TNumericLimits<double>::Max();
        for (const int32 ShipId : HostileShipIds)
        {
            const FPaxCampaignShip* Ship = FindShip(ShipId);
            if (Ship == nullptr) { continue; }
            const double Distance = DistanceToPrimary(*Ship);
            if (Distance < BestDistance || (Distance == BestDistance && ShipId < OutTargetShipId))
            {
                BestDistance = Distance;
                OutTargetShipId = ShipId;
            }
        }
    }

    for (const int32 ShipId : FriendShipIds) { OutShips.AddUnique(ShipId); }
    if (OutTargetShipId > 0) { OutShips.AddUnique(OutTargetShipId); }

    // Directly engaging enemies come first, then nearest threats. The target is
    // excluded because it already owns the frame; this array is the "next" band.
    TArray<int32> ThreatCandidates;
    for (const int32 ShipId : HostileShipIds)
    {
        if (ShipId != OutTargetShipId && !FriendSet.Contains(ShipId)) { ThreatCandidates.Add(ShipId); }
    }
    ThreatCandidates.Sort([&](const int32 A, const int32 B)
    {
        const FPaxCampaignShip* ShipA = FindShip(A);
        const FPaxCampaignShip* ShipB = FindShip(B);
        if (ShipA == nullptr || ShipB == nullptr) { return A < B; }
        const bool bThreatA = FriendSet.Contains(ShipA->TargetShipId)
            || FriendSet.Contains(ShipA->AttackTargetShipId);
        const bool bThreatB = FriendSet.Contains(ShipB->TargetShipId)
            || FriendSet.Contains(ShipB->AttackTargetShipId);
        if (bThreatA != bThreatB) { return bThreatA; }
        const double DistanceA = DistanceToPrimary(*ShipA);
        const double DistanceB = DistanceToPrimary(*ShipB);
        if (!FMath::IsNearlyEqual(DistanceA, DistanceB)) { return DistanceA < DistanceB; }
        return A < B;
    });
    for (const int32 ShipId : ThreatCandidates)
    {
        if (OutThreatShipIds.Num() >= AdaptiveThreatCount) { break; }
        OutThreatShipIds.Add(ShipId);
        OutShips.AddUnique(ShipId);
    }
    return !OutShips.IsEmpty();
}

bool APaxCampaignVisualsActor::FrameAdaptiveBattleForCombat(bool bAnimate)
{
    if (bBattleCameraPinned) { return false; }
    TArray<int32> FramedShipIds, ThreatShipIds;
    int32 TargetShipId = 0;
    if (!BuildAdaptiveBattleFrame(FramedShipIds, TargetShipId, ThreatShipIds)) { return false; }
    const FPaxCampaign* Domain = Campaign->GetCampaign();
    const FPaxCampaignBattle* Battle = Domain ? Domain->FindBattle(SelectedBattleId) : nullptr;
    if (Battle == nullptr || !IsValid(BattleCamera)) { return false; }

    FBox Bounds(ForceInit);
    for (const int32 ShipId : FramedShipIds)
    {
        const FPaxCampaignShip* Ship = Domain->FindShip(ShipId);
        if (Ship == nullptr) { continue; }
        const FVector BattlePosition = SystemPosition(Battle->SystemId)
            + FVector(Ship->BattleX, Ship->BattleY, 2000.);
        FBox VisualBounds(ForceInit);
        if (GetShipWorldBounds(ShipId, VisualBounds))
        {
            Bounds += VisualBounds;
        }
        else
        {
            // The observer may not see a hostile hull, but its authoritative
            // position still belongs to the safe frame.
            Bounds += FBox(BattlePosition - FVector(900., 900., 700.),
                BattlePosition + FVector(900., 900., 700.));
        }
    }
    if (!Bounds.IsValid) { return false; }
    const double Span = Bounds.GetExtent().GetMax();
    Bounds = Bounds.ExpandBy(FMath::Clamp(Span * .06, 500., 2000.));

    // The current target owns the composition: the union fit still holds every
    // friendly hull and every next threat, but the camera focus leans toward the
    // target so a real target switch is a visible, legible camera move even when
    // both contacts already belonged to the previous threat envelope.
    FVector Centre = Bounds.GetCenter();
    if (TargetShipId > 0)
    {
        FVector TargetWorld;
        if (GetShipWorldPosition(TargetShipId, TargetWorld))
        {
            Centre = FMath::Lerp(Centre, TargetWorld, .35);
        }
    }
    const FVector SystemOrigin = SystemPosition(Battle->SystemId);
    FVector TargetPan(Centre.X - SystemOrigin.X, Centre.Y - SystemOrigin.Y, 0.);
    TargetPan.X = FMath::Clamp(TargetPan.X, -14000., 14000.);
    TargetPan.Y = FMath::Clamp(TargetPan.Y, -14000., 14000.);
    TargetPan.Z = 0.;
    const FVector Focus(SystemOrigin.X + TargetPan.X, SystemOrigin.Y + TargetPan.Y, SystemOrigin.Z + 2000.);

    const double Aspect = BattleViewportAspect();
    const FVector ViewDirection = FRotator(BattlePitch, BattleYaw, 0.).Vector();
    const FMatrix ViewBasis = FRotationMatrix((-ViewDirection).Rotation());
    const FVector Right = ViewBasis.GetUnitAxis(EAxis::Y);
    const FVector Up = ViewBasis.GetUnitAxis(EAxis::Z);
    const double TanHorizontal = FMath::Tan(FMath::DegreesToRadians(double(BattleCamera->FieldOfView) * .5));
    const double TanVertical = TanHorizontal / FMath::Max(Aspect, .5);
    const double SafeHorizontal = FMath::Clamp(1. - double(BattleViewportLeftInset)
        - double(BattleViewportRightInset), .5, 1.);
    constexpr double SafeVertical = .86;
    double NeededDistance = 0.;
    for (int32 Corner = 0; Corner != 8; ++Corner)
    {
        const FVector Point((Corner & 1) ? Bounds.Max.X : Bounds.Min.X,
            (Corner & 2) ? Bounds.Max.Y : Bounds.Min.Y,
            (Corner & 4) ? Bounds.Max.Z : Bounds.Min.Z);
        const FVector Relative = Point - Focus;
        const double Along = Relative | ViewDirection;
        NeededDistance = FMath::Max(NeededDistance,
            FMath::Abs(Relative | Right) / (TanHorizontal * SafeHorizontal) + Along);
        NeededDistance = FMath::Max(NeededDistance,
            FMath::Abs(Relative | Up) / (TanVertical * SafeVertical) + Along);
    }
    const float TargetDistance = FMath::Clamp(static_cast<float>(NeededDistance), 12000.f, 45000.f);

    // Keep the old frame in the travel envelope. A target switch usually makes
    // one former threat the new target, but the crossing shot can also carry
    // both contacts; fitting their union at both ends is what keeps every
    // intermediate sample inside the safe area.
    FBox TravelBounds = Bounds;
    const bool bHasPreviousFrame = bAdaptiveBattleFraming && bHasAdaptiveFramingBounds
        && LastFramedTargetShipId != INDEX_NONE;
    if (bHasPreviousFrame) { TravelBounds += LastAdaptiveFramingBounds; }
    const FVector StartFocus = GetBattleFocusWorldPosition();
    const FVector EndFocus(SystemOrigin.X + TargetPan.X, SystemOrigin.Y + TargetPan.Y,
        SystemOrigin.Z + 2000.);
    const float TravelSafeDistance = static_cast<float>(ComputeBattleTravelSafeDistance(
        TravelBounds, StartFocus, EndFocus, Aspect));
    const float EndDistance = FMath::Clamp(FMath::Max(TargetDistance, TravelSafeDistance),
        12000.f, 45000.f);

    bAutomaticBattleFraming = true;
    bAdaptiveBattleFraming = true;
    bNeedsAdaptiveBattleFraming = false;
    LastFramedTargetShipId = TargetShipId;
    LastFramedThreatShipIds = MoveTemp(ThreatShipIds);
    LastAdaptiveFramingBounds = Bounds;
    bHasAdaptiveFramingBounds = true;

    const bool bAlreadyAtTarget = !bBattleCameraTravelActive
        && FMath::IsNearlyEqual(TargetPan.X, BattlePan.X, .01)
        && FMath::IsNearlyEqual(TargetPan.Y, BattlePan.Y, .01)
        && FMath::IsNearlyEqual(EndDistance, BattleDistance, .01f);
    if (!bAnimate && !bBattleCameraTravelActive)
    {
        CancelBattleCameraTravel();
        BattlePan = TargetPan;
        BattleDistance = EndDistance;
        BattleZoomBaseDistance = BattleDistance;
        BurstDistanceScale = static_cast<float>(DistanceScaleFor(BattleDistance));
        UpdateBattleCamera();
        return true;
    }
    if (bAlreadyAtTarget && !bBattleCameraTravelActive)
    {
        BattlePan = TargetPan;
        BattleDistance = EndDistance;
        BattleZoomBaseDistance = BattleDistance;
        BurstDistanceScale = static_cast<float>(DistanceScaleFor(BattleDistance));
        UpdateBattleCamera();
        return true;
    }

    BattleCameraTravelStartFocusWorld = StartFocus;
    BattleCameraTravelEndFocusWorld = EndFocus;
    BeginBattleCameraTravel(TargetPan, EndDistance, TravelSafeDistance);
    return true;
}


void APaxCampaignVisualsActor::BeginBattleCameraTravel(const FVector& TargetPan, float TargetDistance,
    float TravelSafeDistance)
{
    BattleCameraTravelStartPan = BattlePan;
    BattleCameraTravelEndPan = TargetPan;
    BattleCameraTravelStartDistance = BattleDistance;
    // Avoid imperceptible zoom-in corrections that can make repeated target
    // changes tremble. Staying slightly farther out also preserves safe framing.
    BattleCameraTravelEndDistance = TargetDistance < BattleDistance && BattleDistance - TargetDistance < 10.f
        ? BattleDistance : TargetDistance;
    BattleCameraTravelSafeDistance = TravelSafeDistance;
    BattleCameraTravelStartFocusWorld = GetBattleFocusWorldPosition();
    BattleCameraTravelElapsed = 0.f;
    BattleCameraTravelDuration = AdaptiveCameraTravelSeconds;
    bBattleCameraTravelActive = true;
    UpdateBattleCamera();
}

void APaxCampaignVisualsActor::AdvanceBattleCameraTravel(float DeltaSeconds)
{
    if (!bBattleCameraTravelActive || SelectedBattleId <= 0) { return; }
    BattleCameraTravelElapsed = FMath::Clamp(BattleCameraTravelElapsed + FMath::Max(0.f, DeltaSeconds),
        0.f, BattleCameraTravelDuration);
    const float Alpha = EaseCameraTravel(BattleCameraTravelDuration > 0.f
        ? BattleCameraTravelElapsed / BattleCameraTravelDuration : 1.f);
    BattlePan = FMath::Lerp(BattleCameraTravelStartPan, BattleCameraTravelEndPan, Alpha);
    ClampBattlePan();
    BattleDistance = FMath::Lerp(BattleCameraTravelStartDistance, BattleCameraTravelEndDistance, Alpha);
    BurstDistanceScale = static_cast<float>(DistanceScaleFor(BattleDistance));
    if (BattleCameraTravelElapsed >= BattleCameraTravelDuration)
    {
        // Finish on the exact endpoints. The quintic already arrives with zero
        // velocity; this assignment only removes floating-point residue and
        // deliberately has no separate correction tween that could rebound.
        BattlePan = BattleCameraTravelEndPan;
        BattleDistance = BattleCameraTravelEndDistance;
        BattleZoomBaseDistance = BattleDistance;
        bBattleCameraTravelActive = false;
    }
    UpdateBattleCamera();
}

void APaxCampaignVisualsActor::CancelBattleCameraTravel()
{
    bBattleCameraTravelActive = false;
    BattleCameraTravelElapsed = 0.f;
}

double APaxCampaignVisualsActor::ComputeBattleTravelSafeDistance(const FBox& Bounds,
    const FVector& StartFocus, const FVector& EndFocus, double Aspect) const
{
    if (!Bounds.IsValid || !IsValid(BattleCamera)) { return 0.; }
    const FVector ViewDirection = FRotator(BattlePitch, BattleYaw, 0.).Vector();
    const FMatrix ViewBasis = FRotationMatrix((-ViewDirection).Rotation());
    const FVector Right = ViewBasis.GetUnitAxis(EAxis::Y);
    const FVector Up = ViewBasis.GetUnitAxis(EAxis::Z);
    const double TanHorizontal = FMath::Tan(FMath::DegreesToRadians(double(BattleCamera->FieldOfView) * .5));
    const double TanVertical = TanHorizontal / FMath::Max(Aspect, .5);
    const double SafeHorizontal = FMath::Clamp(1. - double(BattleViewportLeftInset)
        - double(BattleViewportRightInset), .5, 1.);
    constexpr double SafeVertical = .86;
    double NeededDistance = 0.;
    // Fit each point against both endpoint focuses. Perpendicular and depth
    // terms are linear along the focus segment, so their endpoint maxima bound
    // every intermediate focus. The resulting distance is a safe envelope for
    // the whole eased move, not a sample-specific correction.
    for (int32 Corner = 0; Corner != 8; ++Corner)
    {
        const FVector Point((Corner & 1) ? Bounds.Max.X : Bounds.Min.X,
            (Corner & 2) ? Bounds.Max.Y : Bounds.Min.Y,
            (Corner & 4) ? Bounds.Max.Z : Bounds.Min.Z);
        const FVector RelativeStart = Point - StartFocus;
        const FVector RelativeEnd = Point - EndFocus;
        const double Along = FMath::Max(RelativeStart | ViewDirection, RelativeEnd | ViewDirection);
        const double Horizontal = FMath::Max(FMath::Abs(RelativeStart | Right),
            FMath::Abs(RelativeEnd | Right));
        const double Vertical = FMath::Max(FMath::Abs(RelativeStart | Up),
            FMath::Abs(RelativeEnd | Up));
        NeededDistance = FMath::Max(NeededDistance, Horizontal / (TanHorizontal * SafeHorizontal) + Along);
        NeededDistance = FMath::Max(NeededDistance, Vertical / (TanVertical * SafeVertical) + Along);
    }
    return NeededDistance;
}

float APaxCampaignVisualsActor::GetBattleCameraTravelProgressForTesting() const
{
    return BattleCameraTravelDuration > 0.f
        ? FMath::Clamp(BattleCameraTravelElapsed / BattleCameraTravelDuration, 0.f, 1.f) : 1.f;
}

void APaxCampaignVisualsActor::AdvanceBattleCameraForTesting(float DeltaSeconds)
{
    AdvanceBattleCameraTravel(DeltaSeconds);
}

void APaxCampaignVisualsActor::SettleBattleCameraForTesting()
{
    if (bBattleCameraTravelActive) { AdvanceBattleCameraTravel(BattleCameraTravelDuration); }
    else { UpdateBattleCamera(); }
}

void APaxCampaignVisualsActor::UpdateAdaptiveBattleFraming()
{
    if (SelectedBattleId <= 0 || !IsValid(Campaign) || !Campaign->HasActiveGame()) { return; }
    if (bBattleCameraPinned || bNeedsObserverBattleFraming) { return; }
    // The observer fit is intentionally wider than the combat fit. Do not
    // replace it with a player/target crop while that mode owns the lens.
    if (bAutomaticBattleFraming && !bAdaptiveBattleFraming) { return; }
    TArray<int32> FramedShipIds, ThreatShipIds;
    int32 TargetShipId = 0;
    if (!BuildAdaptiveBattleFrame(FramedShipIds, TargetShipId, ThreatShipIds)) { return; }
    if (!bNeedsAdaptiveBattleFraming && TargetShipId == LastFramedTargetShipId) { return; }
    FrameAdaptiveBattleForCombat(true);
}

bool APaxCampaignVisualsActor::TryFrameBattleForObservation()
{
    if (!bNeedsObserverBattleFraming) { return false; }
    if (SelectedBattleId <= 0 || !IsValid(Campaign) || !Campaign->HasActiveGame()) { return false; }
    // A pinned camera is an explicit contract (capture, test or manual orbit).
    // The observer switch must not silently undo it.
    if (bBattleCameraPinned) { bNeedsObserverBattleFraming = false; return false; }
    bNeedsObserverBattleFraming = false;
    return FrameBattleForObservation();
}

bool APaxCampaignVisualsActor::FrameBattleForObservation()
{
    if (SelectedBattleId <= 0 || !IsValid(Campaign) || !Campaign->HasActiveGame()) { return false; }
    CancelBattleCameraTravel();
    const FPaxCampaign* Domain = Campaign->GetCampaign();
    const FPaxCampaignBattle* Battle = Domain ? Domain->FindBattle(SelectedBattleId) : nullptr;
    if (Battle == nullptr || !IsValid(BattleCamera)) { return false; }

    // Frame the participants, not the system centre. The old extent-only fit
    // could leave one fleet under the inspector while the other sat in the
    // middle; the union includes both sides and their real hull bounds when the
    // fog perspective exposes them.
    FBox Bounds(ForceInit);
    int32 ParticipantCount = 0;
    for (const int32 ShipId : Battle->ShipIds)
    {
        const FPaxCampaignShip* Ship = Domain->FindShip(ShipId);
        if (Ship == nullptr || Ship->Hull <= 0 || Ship->BattleId != SelectedBattleId) { continue; }
        const FVector BattlePosition = SystemPosition(Battle->SystemId)
            + FVector(Ship->BattleX, Ship->BattleY, 2000.);
        FBox VisualBounds(ForceInit);
        if (GetShipWorldBounds(ShipId, VisualBounds))
        {
            Bounds += VisualBounds;
        }
        else
        {
            // The observer may not see the other side (fog perspective), but its
            // domain coordinates still define the envelope the camera must hold.
            Bounds += FBox(BattlePosition - FVector(900., 900., 700.),
                BattlePosition + FVector(900., 900., 700.));
        }
        ++ParticipantCount;
    }
    if (ParticipantCount == 0 || !Bounds.IsValid) { return false; }
    const double Span = Bounds.GetExtent().GetMax();
    Bounds = Bounds.ExpandBy(FMath::Clamp(Span * .06, 500., 2000.));

    const FVector Centre = Bounds.GetCenter();
    const FVector SystemOrigin = SystemPosition(Battle->SystemId);
    BattlePan = FVector(Centre.X - SystemOrigin.X, Centre.Y - SystemOrigin.Y, 0.);
    ClampBattlePan();
    const FVector Focus(Centre.X, Centre.Y, SystemOrigin.Z + 2000.);

    // Fit the world AABB to the safe half-angles of the actual viewport. The
    // horizontal band shrinks by the inspector inset; the vertical band keeps a
    // small breathing room for the top bar and the bottom command deck.
    const double Aspect = BattleViewportAspect();
    const FVector ViewDirection = FRotator(BattlePitch, BattleYaw, 0.).Vector();
    const FMatrix ViewBasis = FRotationMatrix((-ViewDirection).Rotation());
    const FVector Right = ViewBasis.GetUnitAxis(EAxis::Y);
    const FVector Up = ViewBasis.GetUnitAxis(EAxis::Z);
    const double TanHorizontal = FMath::Tan(FMath::DegreesToRadians(double(BattleCamera->FieldOfView) * .5));
    const double TanVertical = TanHorizontal / FMath::Max(Aspect, .5);
    const double SafeHorizontal = FMath::Clamp(1. - double(BattleViewportLeftInset)
        - double(BattleViewportRightInset), .5, 1.);
    constexpr double SafeVertical = .86;
    double NeededDistance = 0.;
    for (int32 Corner = 0; Corner != 8; ++Corner)
    {
        const FVector Point((Corner & 1) ? Bounds.Max.X : Bounds.Min.X,
            (Corner & 2) ? Bounds.Max.Y : Bounds.Min.Y,
            (Corner & 4) ? Bounds.Max.Z : Bounds.Min.Z);
        const FVector Relative = Point - Focus;
        const double Along = Relative | ViewDirection;
        NeededDistance = FMath::Max(NeededDistance,
            FMath::Abs(Relative | Right) / (TanHorizontal * SafeHorizontal) + Along);
        NeededDistance = FMath::Max(NeededDistance,
            FMath::Abs(Relative | Up) / (TanVertical * SafeVertical) + Along);
    }
    BattleDistance = FMath::Clamp(static_cast<float>(NeededDistance), 12000.f, 45000.f);
    BattleZoomBaseDistance = BattleDistance;
    BurstDistanceScale = static_cast<float>(DistanceScaleFor(BattleDistance));
    bAutomaticBattleFraming = true;
    bAdaptiveBattleFraming = false;
    bNeedsAdaptiveBattleFraming = false;
    UpdateBattleCamera();
    return true;
}

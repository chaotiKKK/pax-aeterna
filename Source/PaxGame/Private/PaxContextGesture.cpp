#include "PaxContextGesture.h"

void FPaxContextGesture::Begin(bool bDirectOrbit)
{
    Cancel(); bActive = true; bOrbiting = bDirectOrbit;
}
bool FPaxContextGesture::Move(const FVector2D& Delta)
{
    if (!bActive) { return false; }
    if (!FMath::IsFinite(Delta.X) || !FMath::IsFinite(Delta.Y)) { Cancel(); return false; }
    Travel += Delta;
    bOrbiting |= Travel.SizeSquared() >= 36.;
    return bOrbiting;
}
void FPaxContextGesture::BeginAt(const FVector2D& Position,bool bDirectOrbit)
{
    Begin(bDirectOrbit);
    if (!FMath::IsFinite(Position.X) || !FMath::IsFinite(Position.Y)) {Cancel();return;}
    LastPosition=Position;
}
bool FPaxContextGesture::MoveTo(const FVector2D& Position)
{
    const FVector2D Delta=Position-LastPosition;LastPosition=Position;
    return Move(Delta);
}
EPaxContextGestureResult FPaxContextGesture::Release()
{
    const auto Result = !bActive ? EPaxContextGestureResult::None
        : bOrbiting ? EPaxContextGestureResult::OrbitDrag : EPaxContextGestureResult::ContextClick;
    Cancel(); return Result;
}
void FPaxContextGesture::Cancel() { bActive = bOrbiting = false; Travel = FVector2D::ZeroVector; }

void FPaxTouchCommandGesture::Begin(const FVector2D& Position, double Seconds)
{
    Cancel();
    Start = Position;
    Started = Seconds;
    bActive = FMath::IsFinite(Position.X) && FMath::IsFinite(Position.Y) && FMath::IsFinite(Seconds);
}

bool FPaxTouchCommandGesture::MoveTo(const FVector2D& Position)
{
    if (!FMath::IsFinite(Position.X) || !FMath::IsFinite(Position.Y)) { Cancel(); }
    if (!bActive) { return false; }
    constexpr double DragDistancePixels = 16.;
    bDragged |= FVector2D::DistSquared(Start, Position) >= FMath::Square(DragDistancePixels);
    return bDragged;
}

EPaxTouchCommandResult FPaxTouchCommandGesture::ReleaseAt(const FVector2D& Position, double Seconds)
{
    MoveTo(Position);
    const bool bStationary = bActive && !bDragged;
    const double HoldSeconds = Seconds - Started;
    Cancel();
    if (!bStationary || !FMath::IsFinite(HoldSeconds) || HoldSeconds < 0.) { return EPaxTouchCommandResult::None; }
    return HoldSeconds >= .5 ? EPaxTouchCommandResult::Order : EPaxTouchCommandResult::Select;
}

void FPaxTouchCommandGesture::Cancel()
{
    bActive = false;
    bDragged = false;
}

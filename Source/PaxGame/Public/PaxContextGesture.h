#pragma once

#include "CoreMinimal.h"

enum class EPaxContextGestureResult : uint8 { None, ContextClick, OrbitDrag };

/** Local pointer classification. A command is possible only after a short release. */
class PAXGAME_API FPaxContextGesture
{
public:
    void Begin(bool bDirectOrbit = false);
    void BeginAt(const FVector2D& Position, bool bDirectOrbit = false);
    bool Move(const FVector2D& Delta);
    bool MoveTo(const FVector2D& Position);
    EPaxContextGestureResult Release();
    void Cancel();
    bool IsActive() const { return bActive; }
    bool IsOrbiting() const { return bOrbiting; }
private:
    bool bActive = false;
    bool bOrbiting = false;
    FVector2D Travel = FVector2D::ZeroVector;
    FVector2D LastPosition = FVector2D::ZeroVector;
};

enum class EPaxTouchCommandResult : uint8 { None, Select, Order };

/** Classifies a single contact. The controller cancels it on pinch or HUD capture. */
class PAXGAME_API FPaxTouchCommandGesture
{
public:
    void Begin(const FVector2D& Position, double Seconds);
    bool MoveTo(const FVector2D& Position);
    EPaxTouchCommandResult ReleaseAt(const FVector2D& Position, double Seconds);
    void Cancel();

private:
    FVector2D Start = FVector2D::ZeroVector;
    double Started = 0.;
    bool bActive = false;
    bool bDragged = false;
};

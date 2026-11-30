#include "PaxSurvivalSharedCamera.h"
#include "FPaxSectorSurvival.h"

namespace
{
constexpr double MinimumWidth=8000.;
// Framing allowance for a rotating 280 cm assembly and its 150 cm team ring.
// This never changes the domain collision or movement radius.
constexpr double ShipPadding=210.;
struct FViewportSafety
{
    double Aspect,HorizontalFraction,VerticalFraction;
    explicit FViewportSafety(FIntPoint Size)
    {
        if(Size.X<=0||Size.Y<=0)Size=FIntPoint(1920,1080);
        Aspect=double(Size.X)/Size.Y;
        HorizontalFraction=FMath::Clamp(1.-40./Size.X,.5,.99);
        // Reserve the Wave HUD's top/bottom strips plus 20 physical pixels.
        VerticalFraction=FMath::Clamp(1.-.24-40./Size.Y,.4,.76);
    }
};
double VerticalFactor(){return FMath::Sin(FMath::DegreesToRadians(88.));}
double ClampAxis(double Center,double HalfView,double HalfArena,double VisualRim)
{
    if(HalfView>=HalfArena)return 0.;
    return FMath::Clamp(Center,-HalfArena-VisualRim+HalfView,HalfArena+VisualRim-HalfView);
}
FVector ClampCenter(const FVector& Center,double Width,const FViewportSafety& Safe)
{
    const double HalfX=Width/(2.*Safe.Aspect*VerticalFactor()),HalfY=Width*.5;
    // The deliberate visual rim keeps full ships on-screen at the physical
    // boundary. The exact outline and separate backdrop expose that boundary;
    // the play floor, collision and domain movement remain unchanged.
    const double RimX=ShipPadding+(1.-Safe.VerticalFraction)*HalfX;
    const double RimY=ShipPadding+(1.-Safe.HorizontalFraction)*HalfY;
    return FVector(ClampAxis(Center.X,HalfX,FPaxSectorSurvival::ArenaHalfWidth,RimX),
        ClampAxis(Center.Y,HalfY,FPaxSectorSurvival::ArenaHalfHeight,RimY),0.);
}
double RequiredWidth(const TArray<FVector>& Positions,const FVector& Center,const FViewportSafety& Safe)
{
    double HalfX=0.,HalfY=0.;
    for(const FVector& Point:Positions)
    {HalfX=FMath::Max(HalfX,FMath::Abs(Point.X-Center.X));HalfY=FMath::Max(HalfY,FMath::Abs(Point.Y-Center.Y));}
    return FMath::Max3(MinimumWidth,2.*(HalfY+ShipPadding)/Safe.HorizontalFraction,
        2.*(HalfX*VerticalFactor()+ShipPadding)*Safe.Aspect/Safe.VerticalFraction);
}
FPaxSurvivalSharedCameraFrame FitClamped(const TArray<FVector>& Positions,FVector Center,double Width,const FViewportSafety& Safe)
{
    // A clamp can move the center away from a target. Refit after clamping;
    // neither pilot gets an invisible movement leash or a clipped ship.
    for(int32 Iteration=0;Iteration<10;++Iteration)
    {
        const FVector Clamped=ClampCenter(Center,Width,Safe);
        const double Needed=RequiredWidth(Positions,Clamped,Safe);
        if(Needed<=Width+.01)return {Clamped,float(Width)};
        Width=Needed;
    }
    const double WholeArena=RequiredWidth({FVector(FPaxSectorSurvival::ArenaHalfWidth,FPaxSectorSurvival::ArenaHalfHeight,0.),
        FVector(-FPaxSectorSurvival::ArenaHalfWidth,-FPaxSectorSurvival::ArenaHalfHeight,0.)},FVector::ZeroVector,Safe);
    Width=FMath::Max(Width,WholeArena);
    return {ClampCenter(Center,Width,Safe),float(Width)};
}
}

FPaxSurvivalSharedCameraFrame FPaxSurvivalSharedCamera::Solo(const FVector& Position,FIntPoint Size)
{return {ClampCenter(Position,MinimumWidth,FViewportSafety(Size)),float(MinimumWidth)};}

FPaxSurvivalSharedCameraFrame FPaxSurvivalSharedCamera::Fit(const TArray<FVector>& Positions,FIntPoint Size,
    const FPaxSurvivalSharedCameraFrame& Previous,float DeltaSeconds,bool bReset)
{
    const FViewportSafety Safe(Size);
    if(Positions.Num()<2)return Solo(Positions.IsEmpty()?Previous.Center:Positions[0],Size);
    FBox Bounds(ForceInit);for(const FVector& Point:Positions)Bounds+=Point;
    const FVector DesiredCenter(Bounds.GetCenter().X,Bounds.GetCenter().Y,0.);
    const auto Desired=FitClamped(Positions,DesiredCenter,RequiredWidth(Positions,DesiredCenter,Safe),Safe);
    if(bReset||!FMath::IsFinite(Previous.OrthoWidth)||Previous.OrthoWidth<MinimumWidth)return Desired;
    const float Delta=FMath::Clamp(DeltaSeconds,0.f,.1f);
    const FVector Center=FMath::VInterpTo(Previous.Center,Desired.Center,Delta,5.f);
    const double Width=FMath::FInterpTo(double(Previous.OrthoWidth),double(Desired.OrthoWidth),double(Delta),4.);
    // Zoom-in/pan are smooth. Zoom-out can outrun interpolation only when the
    // safety rectangle would otherwise lose a living local ship.
    return FitClamped(Positions,Center,Width,Safe);
}

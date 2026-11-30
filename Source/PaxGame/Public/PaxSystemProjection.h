#pragma once

#include "CoreMinimal.h"

/** A view choice only: neither mode changes authoritative navigation coordinates. */
enum class EPaxSystemViewMode : uint8 { TacticalOverview, PhysicalScale };
enum class EPaxAstralBodyKind : uint8 { Star, RockyPlanet, GasGiant };

/** One invertible coordinate contract shared by bodies, orders, markers and camera bounds. */
struct PAXGAME_API FPaxSystemProjection
{
    EPaxSystemViewMode Mode=EPaxSystemViewMode::TacticalOverview;
    double NavigationUnitsPerAU=1000.;
    double WorldUnitsPerAU=100000.;
    double InnerOrbitAU=.1;
    double OuterOrbitAU=10.;
    double StarRadiusKm=695700.;
    static constexpr double OverviewInnerRadius=1690.;
    static constexpr double OverviewOuterRadius=6000.;
    FVector ToLocalWorld(const FVector& Navigation) const;
    FVector ToNavigation(const FVector& LocalWorld) const;
    double RadiusForAU(double RadiusAU) const;
    double BodyRadius(double RadiusKm,EPaxAstralBodyKind Kind) const;
    double OuterWorldRadius() const;
    double ReferenceCameraDistance() const;
};

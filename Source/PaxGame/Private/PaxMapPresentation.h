#pragma once

#include <algorithm>
#include <cstdint>

namespace PaxMapPresentation
{
enum class ERelation { Unclaimed, Own, Contact, Hostile, Contested };

struct FRgb
{
    std::uint8_t Red, Green, Blue;
};

constexpr ERelation Relation(int Owner, int Viewer, bool bHostile)
{
    if (Owner < 0) return ERelation::Unclaimed;
    if (Owner == Viewer) return ERelation::Own;
    return bHostile ? ERelation::Hostile : ERelation::Contact;
}

constexpr FRgb ColorFor(ERelation Type)
{
    switch (Type)
    {
    case ERelation::Own: return {111, 229, 247};
    case ERelation::Contact: return {199, 196, 244};
    case ERelation::Hostile: return {255, 163, 129};
    case ERelation::Contested: return {252, 209, 130};
    default: return {144, 173, 198};
    }
}

constexpr double ElevationTip(double Floor, double Center, double Radius)
{
    return Center >= Floor ? std::max(Floor, Center - Radius) : std::min(Floor, Center + Radius);
}

struct FTransitWake
{
    double Near = 0., Seam = 0., Far = 0.;
    constexpr bool Visible() const { return Far > Near; }
};

constexpr FTransitWake TransitWake(double Travelled, double UnitsPerPixel, double MarkerSize)
{
    const double Gap = MarkerSize * .85;
    const double Length = std::min(Travelled - Gap, UnitsPerPixel * 32.);
    if (UnitsPerPixel <= 0. || Length < UnitsPerPixel * 2.) return {};
    return {Gap, Gap + Length * .44, Gap + Length};
}
}

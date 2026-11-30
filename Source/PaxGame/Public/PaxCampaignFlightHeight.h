#pragma once
#include "CoreMinimal.h"

namespace PaxCampaignFlightHeight
{
    /** Presentation-only altitude: preserve authoritative XY while clearing the photosphere. */
    inline double ForExpanded(double X,double Y)
    {
        constexpr double Base=240.,StellarClearance=1100.;
        if (!FMath::IsFinite(X)||!FMath::IsFinite(Y)) {return Base;}
        return FMath::Max(Base,FMath::Sqrt(FMath::Max(0.,StellarClearance*StellarClearance-X*X-Y*Y)));
    }
}

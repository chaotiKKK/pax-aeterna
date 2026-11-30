#pragma once
#include "CoreMinimal.h"
#include "Math/RandomStream.h"

/** Shared deterministic presentation model, not a simulated stellar-physics measurement. */
namespace PaxSolarAppearance
{
    inline int32 NormalizeSeed(int32 Seed) {return Seed!=0?Seed:42;}
    inline float Spectrum(int32 Seed,int32 SystemId)
    {
        // Match the map ISM's stable, one-based PerInstanceRandom stream.
        FRandomStream Stream(NormalizeSeed(Seed));float Fraction=.5f;
        for (int32 Index=0;Index<SystemId;++Index) {Fraction=Stream.GetFraction();}
        return .5f+(Fraction-.5f)*.6f;
    }
    inline const TCHAR* SpectralModel(int32 Seed,int32 SystemId)
    {
        const float Value=Spectrum(Seed,SystemId);
        return Value<.4f?TEXT("K"):Value>.6f?TEXT("F"):TEXT("G");
    }
}

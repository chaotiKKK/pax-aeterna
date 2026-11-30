#pragma once
#include "CoreMinimal.h"
#include "PaxGameAudioSubsystem.h"

/** Shared campaign/arena effect identity. Ordering matches the retained campaign pools. */
enum class EPaxSharedCombatKind : uint8 { Kinetic,Energy,Plasma,Torpedo,Shield,Hull,Explosion,Engine };
struct FPaxSharedCombatStyle
{
    FLinearColor Color;
    float Intensity;
    EPaxAudioCue Cue;
};
class PAXGAME_API FPaxSharedCombatPresentation
{
public:
    static FPaxSharedCombatStyle Style(EPaxSharedCombatKind Kind);
    static EPaxSharedCombatKind WeaponFamily(const FString& Family);
    /** Hull accent per empire: the same colour the ship material carries. */
    static FLinearColor FactionAccent(int32 EmpireId);
    /** Accent lifted for an additive ring so the ripple keeps the hull identity. */
    static FLinearColor ShieldRippleTint(int32 EmpireId);
};

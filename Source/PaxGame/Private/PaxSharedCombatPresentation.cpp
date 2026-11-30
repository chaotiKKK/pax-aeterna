#include "PaxSharedCombatPresentation.h"

FPaxSharedCombatStyle FPaxSharedCombatPresentation::Style(EPaxSharedCombatKind Kind)
{
    switch(Kind)
    {
    case EPaxSharedCombatKind::Kinetic:return {{1.f,.68f,.20f},4.f,EPaxAudioCue::FireKinetic};
    case EPaxSharedCombatKind::Energy:return {{.22f,.70f,1.f},4.f,EPaxAudioCue::FireEnergy};
    case EPaxSharedCombatKind::Plasma:return {{.48f,1.f,.24f},4.f,EPaxAudioCue::FirePlasma};
    case EPaxSharedCombatKind::Torpedo:return {{1.f,.30f,.10f},4.f,EPaxAudioCue::FireTorpedo};
    case EPaxSharedCombatKind::Shield:return {{.18f,.62f,1.f},4.f,EPaxAudioCue::ShieldImpact};
    case EPaxSharedCombatKind::Hull:return {{1.f,.76f,.30f},4.f,EPaxAudioCue::HullImpact};
    case EPaxSharedCombatKind::Explosion:return {{1.f,.32f,.08f},4.f,EPaxAudioCue::ShipExplosion};
    case EPaxSharedCombatKind::Engine:return {{.16f,.75f,1.f},2.2f,EPaxAudioCue::EnginePulse};
    }
    return {{.22f,.70f,1.f},4.f,EPaxAudioCue::FireEnergy};
}
EPaxSharedCombatKind FPaxSharedCombatPresentation::WeaponFamily(const FString& Family)
{
    if(Family==TEXT("kinetik"))return EPaxSharedCombatKind::Kinetic;
    if(Family==TEXT("plasma"))return EPaxSharedCombatKind::Plasma;
    if(Family==TEXT("torpedo")||Family==TEXT("jaeger")||Family==TEXT("bomber"))return EPaxSharedCombatKind::Torpedo;
    return EPaxSharedCombatKind::Energy;
}

FLinearColor FPaxSharedCombatPresentation::FactionAccent(int32 EmpireId)
{
    return EmpireId%2==0?FLinearColor(.15f,.65f,1.f):FLinearColor(1.f,.35f,.09f);
}
FLinearColor FPaxSharedCombatPresentation::ShieldRippleTint(int32 EmpireId)
{
    // Lifted from the hull accent: the front is additive, so the authored accent
    // would lose its hue over black space at ring width.
    return EmpireId%2==0?FLinearColor(.18f,.72f,1.f):FLinearColor(1.f,.52f,.22f);
}

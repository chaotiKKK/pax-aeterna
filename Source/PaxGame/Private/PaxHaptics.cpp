#include "PaxHaptics.h"

PaxHaptics::FProfile PaxHaptics::Profile(EKind Kind)
{
    switch (Kind)
    {
    case EKind::Focus:   return {.045f, .20f, 120.f};
    case EKind::Value:   return {.035f, .28f, 110.f};
    case EKind::Confirm: return {.070f, .55f, 90.f};
    case EKind::Reject:  return {.110f, .70f, 60.f};
    case EKind::Impact:  return {.165f, .90f, 55.f};
    // Longer, harder and lower than a hit: the barrier fails rather than deflects.
    case EKind::ShieldBreak: return {.220f, 1.f, 42.f};
    // Incoming fire: a crisp shield tick, a heavy hull thud, then the longest
    // and lowest critical answer. Shape and frequency separate them even when
    // the player cannot tell the two colours apart.
    case EKind::IncomingShield:   return {.080f, .42f, 112.f};
    case EKind::IncomingHull:     return {.180f, .84f, 52.f};
    case EKind::IncomingCritical: return {.300f, 1.f, 34.f};
    // The card calls for a 20 ms Android pulse on selection and order, not a
    // second combat sting. Keep both events equally short and visibly distinct.
    case EKind::Selection: return {.020f, .32f, 115.f};
    case EKind::Order:     return {.020f, .48f, 85.f};
    default:             return {};
    }
}

double PaxHaptics::ThrottleSeconds(EKind Kind)
{
    switch (Kind)
    {
    case EKind::Focus:   return .060;
    case EKind::Value:   return .090;
    case EKind::Confirm: return .120;
    case EKind::Reject:  return .120;
    case EKind::Impact:  return .140;
    case EKind::ShieldBreak: return .260;
    case EKind::IncomingShield: return .090;
    case EKind::IncomingHull: return .150;
    case EKind::IncomingCritical: return .220;
    case EKind::Selection: return .050;
    case EKind::Order:     return .080;
    default:             return .120;
    }
}

bool PaxHaptics::SelectionOrderEnabled(const bool bIsAndroid, const bool bSwitchOn, const float Gain)
{
    return bIsAndroid && bSwitchOn && FMath::IsFinite(Gain) && Gain > 0.f;
}

PaxHaptics::FChannelMix PaxHaptics::MixChannels(const float Pan, const float Scale,
    const float Gain, const bool bMono)
{
    FChannelMix Mix;
    const float SafeScale = FMath::IsFinite(Scale) ? FMath::Max(0.f, Scale) : 0.f;
    const float SafeGain = FMath::IsFinite(Gain) ? FMath::Clamp(Gain, 0.f, 1.f) : 1.f;
    const float Level = FMath::Min(1.f, SafeScale * SafeGain);
    if (bMono || FMath::IsNearlyZero(Pan)) { Mix.Left = Mix.Right = Level; return Mix; }

    // Keep the far motor alive instead of silencing it: the lean is unmistakable
    // at .35/1, but a failed read never turns the whole device off.
    const float Direction = FMath::IsFinite(Pan) ? FMath::Clamp(Pan, -1.f, 1.f) : 0.f;
    Mix.Left = Level * (Direction > 0.f ? 1.f - .65f * Direction : 1.f);
    Mix.Right = Level * (Direction < 0.f ? 1.f + .65f * Direction : 1.f);
    return Mix;
}

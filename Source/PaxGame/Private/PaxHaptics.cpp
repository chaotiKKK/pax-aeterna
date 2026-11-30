#include "PaxHaptics.h"

PaxHaptics::FProfile PaxHaptics::Profile(EKind Kind)
{
    switch (Kind)
    {
    case EKind::Focus:   return {.045f, .20f, 120.f};
    case EKind::Value:   return {.035f, .28f, 110.f};
    case EKind::Confirm: return {.070f, .55f, 90.f};
    case EKind::Reject:  return {.110f, .70f, 60.f};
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
    default:             return .120;
    }
}

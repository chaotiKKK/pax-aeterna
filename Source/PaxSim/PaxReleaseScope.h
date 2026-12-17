#pragma once

#include <cstdint>

/**
 * TP-01 scope contract for Release 1.x (Specification sections 2 and 5-7).
 *
 * Release 1.x contains the eight primary mechanics plus AI factions, victory
 * conditions and events. Espionage, trade routes and internal politics are P3
 * and stay outside Release 1.x. This header carries no gameplay logic; it is a
 * small, testable scope baseline used by the TP-01 acceptance tests and report.
 */
namespace PaxReleaseScope
{
inline constexpr int32_t PrimaryMechanicCount = 8;
inline constexpr const char* PrimaryMechanics[PrimaryMechanicCount] = {
    "Galaxiekarte",
    "Exploration",
    "Kolonisierung",
    "Wirtschaft",
    "Forschung",
    "Diplomatie",
    "Flottenkampf",
    "Schiffdesign"
};

inline constexpr bool IncludesAIFactions = true;
inline constexpr bool IncludesVictoryConditions = true;
inline constexpr bool IncludesEvents = true;

inline constexpr int32_t PostReleaseFeatureCount = 3;
inline constexpr const char* PostReleaseFeatures[PostReleaseFeatureCount] = {
    "Spionage",
    "Handelsrouten",
    "Innenpolitik"
};
inline constexpr bool IncludesPostReleaseFeatures = false;
}

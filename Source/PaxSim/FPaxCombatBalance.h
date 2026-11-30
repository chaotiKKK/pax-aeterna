#pragma once

#include <cstdint>
#include <string>
#include <vector>

#ifndef PAXSIM_API
#define PAXSIM_API
#endif

/** Generated 0.7.0 combat balance overlay. Never part of the frozen research catalog. */
namespace FPaxCombatBalance
{
constexpr int32_t Version = 1;

struct FHull
{
    std::string Key;
    int32_t Hull = 0, Shield = 0, Armour = 0;
    int32_t EvasionPercent = 0, BattleSpeed = 0, Initiative = 0;
};
struct FModule
{
    std::string Key;
    int32_t Damage = 0, Range = 0, CooldownTicks = 0, Salvos = 0;
    int32_t HitBonusPercent = 0, ShieldPenetrationPercent = 0, ArmourPenetrationPercent = 0;
    // -1 means "not a shield/armour module"; otherwise the final strength.
    int32_t ShieldStrength = -1, ArmourStrength = -1;
};
struct FFamily
{
    std::string Key, Name, Profile;
    int32_t DamagePermille = 0, RangePermille = 0, HitBonusPercent = 0;
    int32_t CooldownTicks = 0, SalvoDelta = 0;
    int32_t ShieldPenetrationPercent = 0, ArmourPenetrationPercent = 0;
};
struct FBudget
{
    int32_t TtkRounds = 0, BaseHitPercent = 0, ArmourConstant = 0;
    int32_t ShieldHullPermille = 0, ShieldRegenerationPercent = 0, DotRounds = 0;
};

PAXSIM_API const std::vector<FHull>& Hulls();
PAXSIM_API const FHull* Hull(const std::string& Key);
PAXSIM_API const std::vector<FModule>& Modules();
PAXSIM_API const FModule* Module(const std::string& Key);
PAXSIM_API const std::vector<FFamily>& Families();
PAXSIM_API const FFamily* Family(const std::string& Key);
PAXSIM_API const FBudget& Budget();
/** SHA-256 of the normalized balance payload; 64 lowercase hex characters. */
PAXSIM_API const char* BalanceHash();
PAXSIM_API bool Validate(std::string* Error = nullptr);
}

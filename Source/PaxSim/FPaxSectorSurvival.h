#pragma once

#include <array>
#include <cstdint>
#include <string>
#include <vector>

#ifndef PAXSIM_API
#define PAXSIM_API
#endif

enum class EPaxSurvivalPhase : int32_t { Inactive, Wave, Shop, Victory, Defeat };
enum class EPaxSurvivalRace : int32_t { Terran, Organic, Crystalline };
enum class EPaxSurvivalOfferKind : int32_t { Weapon, Item, Repair };
enum class EPaxSurvivalError : int32_t { None, InvalidSetup, InvalidPlayer, InvalidInput, WrongPhase, Unavailable, Funds, Slots, AlreadyReady, Cooldown };
enum class EPaxSurvivalEventKind : int32_t
{
    WaveStarted, ShopOpened, Shot, Hit, Kill, Pickup, LevelUp, Downed, Revived, Purchase, Victory, Defeat, AbilityActivated
};
enum class EPaxSurvivalWeaponPattern : int32_t
{
    Bolt, Burst, Fan, Beam, Arc, Torpedo, Mine, Orbit, Plasma, Cryo, Ricochet, Well, Homing, Disruptor, Nova
};
enum class EPaxSurvivalStat : int32_t
{
    Hull, Shield, Speed, Damage, Cadence, Range, ProjectileSpeed, Armour, Evasion, Pickup, Salvage, Regeneration,
    Critical, Area, Chains, Pierce, Slow, Drones, Revive, BossDamage, ShieldOnKill, HullOnKill, MovingDamage,
    LowHullDamage, Bounty, ShopDiscount, RerollDiscount, CounterPulse, Homing, Experience, Count
};

struct FPaxSurvivalResult
{
    EPaxSurvivalError Error = EPaxSurvivalError::None;
    std::string Message;
    bool Ok() const { return Error == EPaxSurvivalError::None; }
    explicit operator bool() const { return Ok(); }
};
struct FPaxSurvivalPoint { int32_t X = 0, Y = 0; };
struct FPaxSurvivalInput
{
    int32_t MoveX = 0, MoveY = 0, AimX = 0, AimY = 0;
    bool bManualAim = false;
};
struct FPaxSurvivalSetup
{
    uint64_t Seed = 42;
    int32_t PlayerCount = 1;
    std::array<int32_t,4> ArchetypeIds{1,11,21,1};
    std::array<std::vector<int32_t>,4> UnlockedIds;
};
struct FPaxSurvivalWeaponDefinition
{
    int32_t Id;
    const char* Key;
    const char* Name;
    const char* Description;
    EPaxSurvivalWeaponPattern Pattern;
    int32_t Damage, CooldownTicks, Range, ProjectileSpeed, Radius, Price;
};
struct FPaxSurvivalEnemyDefinition
{
    int32_t Id;
    const char* Key;
    const char* Name;
    int32_t Health, Speed, Radius, Damage, FirstWave, Currency;
};
struct FPaxSurvivalAbilityDefinition
{
    int32_t Id;
    const char* Key;
    const char* Name;
    const char* Description;
    int32_t CooldownTicks, Radius, Power, DurationTicks;
};
struct FPaxSurvivalArchetypeDefinition
{
    int32_t Id;
    EPaxSurvivalRace Race;
    const char* Name;
    const char* Role;
    const char* Description;
    int32_t Health, Shield, Speed, WeaponId;
    EPaxSurvivalStat Trait, Tradeoff;
    int32_t TraitValue, TradeoffValue;
    bool bStarter;
};
struct FPaxSurvivalItemDefinition
{
    int32_t Id, FamilyId, Tier, FirstWave, Price;
    std::string Name, Description;
    EPaxSurvivalStat Stat, Tradeoff;
    int32_t Value, TradeoffValue;
};

class PAXSIM_API FPaxSurvivalCatalog
{
public:
    static const std::vector<FPaxSurvivalArchetypeDefinition>& Archetypes();
    static const std::vector<FPaxSurvivalWeaponDefinition>& Weapons();
    static const std::vector<FPaxSurvivalItemDefinition>& Items();
    static const std::vector<FPaxSurvivalEnemyDefinition>& Enemies();
    static const std::vector<FPaxSurvivalAbilityDefinition>& Abilities();
    static const FPaxSurvivalArchetypeDefinition* Archetype(int32_t Id);
    static const FPaxSurvivalWeaponDefinition* Weapon(int32_t Id);
    static const FPaxSurvivalItemDefinition* Item(int32_t Id);
    static const FPaxSurvivalEnemyDefinition* Enemy(int32_t Id);
    static const FPaxSurvivalAbilityDefinition* Ability(int32_t Id);
    static int32_t AbilityIdForArchetype(int32_t ArchetypeId);
};

struct FPaxSurvivalWeaponSlot { int32_t WeaponId = 0, Tier = 1, CooldownTicks = 0; };
struct FPaxSurvivalOffer
{
    int32_t Id = 0, DefinitionId = 0, Tier = 1, Price = 0;
    EPaxSurvivalOfferKind Kind = EPaxSurvivalOfferKind::Item;
    bool bSold = false;
};
struct FPaxSurvivalPlayer
{
    int32_t Id = 0, ArchetypeId = 0;
    FPaxSurvivalPoint Position;
    int32_t Health = 0, MaxHealth = 0, Shield = 0, MaxShield = 0;
    int32_t Currency = 0, XP = 0, Level = 1, Kills = 0, ReviveTicks = 0;
    bool bConnected = true, bDowned = false, bReady = false;
    std::vector<FPaxSurvivalWeaponSlot> Weapons;
    std::vector<int32_t> Items;
    std::vector<FPaxSurvivalOffer> Offers;
    std::array<int32_t,static_cast<int32_t>(EPaxSurvivalStat::Count)> Modifiers{};
    int32_t InvulnerableTicks = 0, AbilityCooldownTicks = 0, Rerolls = 0, LastDamageTick = 0;
    bool bParticipationStarted = false;
    int32_t GetModifier(EPaxSurvivalStat Stat) const { return Modifiers[static_cast<int32_t>(Stat)]; }
};
struct FPaxSurvivalEnemy
{
    int32_t Id = 0, DefinitionId = 0;
    FPaxSurvivalPoint Position;
    int32_t Health = 0, MaxHealth = 0;
    int32_t AttackTicks = 0, SlowTicks = 0, MarkTicks = 0;
    int32_t SpawnGraceTicks = 0;
    int32_t AttackWindupTicks = 0;
    FPaxSurvivalPoint AttackDirection;
};
struct FPaxSurvivalSpawnTelegraph
{
    int32_t Id = 0, DefinitionId = 0;
    FPaxSurvivalPoint Position;
    uint64_t ArrivalTick = 0;
    int32_t Health = 0;
};
struct FPaxSurvivalProjectile
{
    int32_t Id = 0, OwnerPlayerId = 0, DefinitionId = 0;
    FPaxSurvivalPoint Position, Velocity;
    int32_t Radius = 0;
    bool bHostile = false;
    int32_t LifeTicks = 0, Damage = 0, RemainingHits = 1, LastEnemyId = 0, Age = 0;
};
struct FPaxSurvivalPickup
{
    int32_t Id = 0;
    FPaxSurvivalPoint Position;
    int32_t Currency = 0, XP = 0;
    int32_t LifeTicks = 0;
};
struct FPaxSurvivalEvent
{
    uint64_t Sequence = 0, ServerTick = 0;
    EPaxSurvivalEventKind Kind = EPaxSurvivalEventKind::WaveStarted;
    int32_t PlayerId = 0, EntityId = 0, DefinitionId = 0;
    FPaxSurvivalPoint Position, OtherPosition;
    int32_t Amount = 0;
    bool bHeavy = false;
};
struct FPaxSurvivalState
{
    EPaxSurvivalPhase Phase = EPaxSurvivalPhase::Inactive;
    int32_t Wave = 0, PhaseTicksRemaining = 0, CompletedWaves = 0;
    uint64_t ElapsedTicks = 0;
    std::vector<FPaxSurvivalPlayer> Players;
    std::vector<FPaxSurvivalEnemy> Enemies;
    std::vector<FPaxSurvivalSpawnTelegraph> SpawnTelegraphs;
    std::vector<FPaxSurvivalProjectile> Projectiles;
    std::vector<FPaxSurvivalPickup> Pickups;
};

class PAXSIM_API FPaxSectorSurvival
{
public:
    static constexpr int32_t RulesVersion = 4;
    static constexpr int32_t TicksPerSecond = 30;
    static constexpr int32_t AutoAcquireRange = 2200;
    static constexpr int32_t SpawnTelegraphTicks = 21;
    static constexpr int32_t SpawnArrivalGraceTicks = 8;
    static constexpr int32_t SpawnTelegraphCap = 48;
    static constexpr int32_t MaxPlayers = 4;
    static constexpr int32_t MaxWeapons = 6;
    static constexpr int32_t MaxLevel = 80;
    static constexpr int32_t WaveCount = 24;
    static constexpr int32_t ArenaHalfWidth = 8192;
    static constexpr int32_t ArenaHalfHeight = 6144;
    static constexpr int32_t EnemyCap = 192;
    static constexpr int32_t ProjectileCap = 288;
    static constexpr int32_t PickupCap = 144;
    static constexpr int32_t EventCap = 192;
    static int32_t WaveDurationSeconds(int32_t Wave);
    static int32_t ExperienceThreshold(int32_t Level);
    static int32_t GetAutoAcquireRange(EPaxSurvivalWeaponPattern Pattern,int32_t Range,int32_t Radius);

    FPaxSurvivalResult Start(const FPaxSurvivalSetup& Setup);
    FPaxSurvivalResult SetInput(int32_t PlayerId,const FPaxSurvivalInput& Input);
    FPaxSurvivalResult ActivateAbility(int32_t PlayerId);
    void AdvanceTicks(uint32_t Count = 1);
    FPaxSurvivalResult Buy(int32_t PlayerId,int32_t OfferId);
    FPaxSurvivalResult Reroll(int32_t PlayerId);
    FPaxSurvivalResult SellWeapon(int32_t PlayerId,int32_t Slot);
    FPaxSurvivalResult SetReady(int32_t PlayerId,bool bReady);
    FPaxSurvivalResult SetConnected(int32_t PlayerId,bool bConnected);
    FPaxSurvivalResult SetJoiningArchetype(int32_t PlayerId,int32_t ArchetypeId,const std::vector<int32_t>& UnlockedIds={});
    int32_t GetMoveSpeed(int32_t PlayerId) const;
    int32_t GetRerollPrice(int32_t PlayerId) const;
    int32_t GetWeaponSellPrice(int32_t PlayerId,int32_t Slot) const;
    const FPaxSurvivalState& GetState() const { return State; }
    const std::vector<FPaxSurvivalEvent>& GetEvents() const { return Events; }
    std::vector<int32_t> GetEarnedUnlockIds(int32_t PlayerId) const;
    uint64_t StateHash() const;

private:
    FPaxSurvivalState State;
    std::array<FPaxSurvivalInput,MaxPlayers> Inputs{};
    std::vector<FPaxSurvivalEvent> Events;
    uint64_t Seed = 0, RandomState = 0, NextEventSequence = 1;
    int32_t NextEntityId = 1, NextOfferId = 1, SpawnTicks = 0, SpawnedThisWave = 0;

    FPaxSurvivalPlayer* Player(int32_t Id);
    const FPaxSurvivalPlayer* Player(int32_t Id) const;
    uint32_t Roll(uint32_t Bound);
    void Emit(FPaxSurvivalEvent Event);
    void Recalculate(FPaxSurvivalPlayer& Player);
    void StartWave();
    void FinishWave();
    void TryAdvanceShop();
    void MakeOffers(FPaxSurvivalPlayer& Player);
    FPaxSurvivalResult CheckShop(int32_t Id) const;
    void Step();
    int32_t ConnectedCount() const;
    void ActivateSpawnTelegraphs();
    void SpawnEnemies();
    void AdvancePlayers();
    void AdvanceEnemies();
    void AdvanceProjectiles();
    void AdvancePickups();
    FPaxSurvivalEnemy* SelectEnemy(FPaxSurvivalPoint Position,int32_t Range,int32_t ExcludeId = 0);
    void Shoot(FPaxSurvivalPlayer& Player,FPaxSurvivalWeaponSlot& Slot);
    bool AddProjectile(FPaxSurvivalProjectile Projectile);
    void Impact(FPaxSurvivalPlayer& Player,FPaxSurvivalEnemy& Enemy,int32_t Damage,int32_t WeaponId,bool bHeavy);
    void Splash(FPaxSurvivalPlayer& Player,FPaxSurvivalPoint Position,int32_t Radius,int32_t Damage,int32_t WeaponId,bool bHeavy);
    void HurtPlayer(FPaxSurvivalPlayer& Player,int32_t Damage,FPaxSurvivalPoint From);
};

#pragma once
#include "CoreMinimal.h"
#include "Engine/NetSerialization.h"
#include "PaxSectorSurvivalTypes.generated.h"

UENUM(BlueprintType)
enum class EPaxSurvivalNetPhase : uint8 { Inactive, Wave, Shop, Victory, Defeat };
UENUM(BlueprintType)
enum class EPaxSurvivalAction : uint8 { Buy, Reroll, Sell, Ready, PauseSolo, StartMission, RestartMission, Ability };

USTRUCT()
struct PAXGAME_API FPaxSurvivalNetWeapon
{
    GENERATED_BODY()
    UPROPERTY() int32 WeaponId=0;
    UPROPERTY() int32 Tier=1;
    UPROPERTY() int32 SellPrice=-1;
};
USTRUCT()
struct PAXGAME_API FPaxSurvivalNetPlayer
{
    GENERATED_BODY()
    UPROPERTY() int32 Id=0;
    UPROPERTY() int32 ArchetypeId=0;
    UPROPERTY() FString Name;
    UPROPERTY() FVector_NetQuantize10 Position=FVector::ZeroVector;
    UPROPERTY() int32 Health=0;
    UPROPERTY() int32 MaxHealth=0;
    UPROPERTY() int32 Shield=0;
    UPROPERTY() int32 MaxShield=0;
    UPROPERTY() int32 Currency=0;
    UPROPERTY() int32 XP=0;
    UPROPERTY() int32 Level=1;
    UPROPERTY() int32 Kills=0;
    UPROPERTY() int32 ReviveTicks=0;
    UPROPERTY() int32 MoveSpeed=0;
    UPROPERTY() int32 AbilityCooldownTicks=0;
    UPROPERTY() int32 RerollPrice=-1;
    UPROPERTY() int32 ShopRevision=0;
    UPROPERTY() uint32 InputSequence=0;
    UPROPERTY() bool bConnected=false;
    UPROPERTY() bool bDowned=false;
    UPROPERTY() bool bReady=false;
    UPROPERTY() bool bWaitingToJoin=false;
    UPROPERTY() TArray<FPaxSurvivalNetWeapon> Weapons;
    UPROPERTY() TArray<int32> Items;
};
USTRUCT()
struct PAXGAME_API FPaxSurvivalNetEnemy
{
    GENERATED_BODY()
    UPROPERTY() int32 Id=0;
    UPROPERTY() int32 DefinitionId=0;
    UPROPERTY() FVector_NetQuantize10 Position=FVector::ZeroVector;
    UPROPERTY() int32 Health=0;
    UPROPERTY() int32 MaxHealth=0;
    UPROPERTY() int32 AttackWindupTicks=0;
    UPROPERTY() FVector_NetQuantize10 AttackDirection=FVector::ZeroVector;
};
USTRUCT()
struct PAXGAME_API FPaxSurvivalNetSpawnTelegraph
{
    GENERATED_BODY()
    UPROPERTY() int32 Id=0;
    UPROPERTY() int32 DefinitionId=0;
    UPROPERTY() FVector_NetQuantize10 Position=FVector::ZeroVector;
    UPROPERTY() uint64 ArrivalTick=0;
};
USTRUCT()
struct PAXGAME_API FPaxSurvivalNetProjectile
{
    GENERATED_BODY()
    UPROPERTY() int32 Id=0;
    UPROPERTY() int32 OwnerPlayerId=0;
    UPROPERTY() int32 DefinitionId=0;
    UPROPERTY() FVector_NetQuantize10 Position=FVector::ZeroVector;
    UPROPERTY() FVector_NetQuantize10 Velocity=FVector::ZeroVector;
    UPROPERTY() int32 Radius=0;
    UPROPERTY() bool bHostile=false;
};
USTRUCT()
struct PAXGAME_API FPaxSurvivalNetLoot
{
    GENERATED_BODY()
    UPROPERTY() int32 Id=0;
    UPROPERTY() FVector_NetQuantize10 Position=FVector::ZeroVector;
    UPROPERTY() int32 Currency=0;
    UPROPERTY() int32 XP=0;
};
USTRUCT()
struct PAXGAME_API FPaxSurvivalNetOffer
{
    GENERATED_BODY()
    UPROPERTY() int32 PlayerId=0;
    UPROPERTY() int32 Id=0;
    UPROPERTY() int32 DefinitionId=0;
    UPROPERTY() int32 Tier=1;
    UPROPERTY() int32 Price=0;
    UPROPERTY() uint8 Kind=0;
    UPROPERTY() bool bSold=false;
};
USTRUCT()
struct PAXGAME_API FPaxSurvivalNetEvent
{
    GENERATED_BODY()
    UPROPERTY() uint64 Sequence=0;
    UPROPERTY() uint64 ServerTick=0;
    UPROPERTY() uint8 Kind=0;
    UPROPERTY() int32 PlayerId=0;
    UPROPERTY() int32 EntityId=0;
    UPROPERTY() int32 DefinitionId=0;
    UPROPERTY() FVector_NetQuantize10 Position=FVector::ZeroVector;
    UPROPERTY() FVector_NetQuantize10 OtherPosition=FVector::ZeroVector;
    UPROPERTY() int32 Amount=0;
    UPROPERTY() bool bHeavy=false;
};
USTRUCT()
struct PAXGAME_API FPaxSurvivalInputPacket
{
    GENERATED_BODY()
    UPROPERTY() uint32 Sequence=0;
    UPROPERTY() float MoveX=0.f;
    UPROPERTY() float MoveY=0.f;
    UPROPERTY() float AimX=0.f;
    UPROPERTY() float AimY=0.f;
    UPROPERTY() bool bManualAim=false;
};

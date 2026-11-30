#pragma once

#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "PaxLocalCoopSubsystem.generated.h"

class APlayerController;
class APaxSectorSurvivalPlayerController;
class UGameViewportClient;
class ULocalPlayer;
class UWorld;
struct FWorldContext;

/** Owns the additional local Survival player for exactly one arena visit. */
UCLASS()
class PAXGAME_API UPaxLocalCoopSubsystem : public UGameInstanceSubsystem
{
    GENERATED_BODY()
public:
    void Initialize(FSubsystemCollectionBase& Collection) override;
    void Deinitialize() override;

    bool EnterArena(int32 GuestArchetypeId);
    void EndSession();
    bool IsActive() const { return ArenaWorld.IsValid(); }
    int32 GetGuestArchetype() const { return GuestArchetype; }
    const FString& GetLastError() const { return LastError; }

    APaxSectorSurvivalPlayerController* GetSeatController(int32 Seat) const;
    bool IsGuest(const APlayerController* Controller) const;
    int32 GetActiveMenuSeat() const { return ActiveMenuSeat; }
    void SetActiveMenuSeat(int32 Seat);
    void SetSharedMenuOpen(bool bOpen);
    FSimpleMulticastDelegate OnActiveMenuSeatChanged;

private:
    UPROPERTY() TObjectPtr<ULocalPlayer> GuestPlayer;
    TWeakObjectPtr<UWorld> ArenaWorld;
    TWeakObjectPtr<UGameViewportClient> SharedViewport;
    FDelegateHandle PreLoadHandle;
    int32 ActiveMenuSeat=1;
    int32 GuestArchetype=11;
    bool bPreviousSplitscreenOverride=false;
    FString LastError;

    void BeforeMapLoad(const FWorldContext& Context,const FString& MapName);
};

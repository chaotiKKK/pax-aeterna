#include "PaxLocalCoopSubsystem.h"

#include "PaxPlayerProfileSubsystem.h"
#include "PaxSectorSurvivalPlayerController.h"
#include "FPaxSectorSurvival.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/GameViewportClient.h"
#include "Engine/LocalPlayer.h"
#include "Engine/World.h"
#include "UObject/UObjectGlobals.h"

void UPaxLocalCoopSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
    Super::Initialize(Collection);
    PreLoadHandle=FCoreUObjectDelegates::PreLoadMapWithContext.AddUObject(this,&ThisClass::BeforeMapLoad);
}

void UPaxLocalCoopSubsystem::Deinitialize()
{
    FCoreUObjectDelegates::PreLoadMapWithContext.Remove(PreLoadHandle);
    EndSession();
    Super::Deinitialize();
}

bool UPaxLocalCoopSubsystem::EnterArena(int32 GuestArchetypeId)
{
    auto* Instance=GetGameInstance();
    auto* World=Instance?Instance->GetWorld():nullptr;
    if(IsActive()&&ArenaWorld.Get()==World)return GuestPlayer!=nullptr;
    EndSession();
    LastError.Reset();
    auto* Viewport=Instance?Instance->GetGameViewportClient():nullptr;
    if(!World||World->GetNetMode()!=NM_Standalone||!Viewport||Instance->GetNumLocalPlayers()!=1)
    {
        LastError=TEXT("Der lokale Koop braucht einen freien zweiten Pilotenplatz.");
        return false;
    }
    const auto* Profile=Instance->GetSubsystem<UPaxPlayerProfileSubsystem>();
    const auto* Choice=FPaxSurvivalCatalog::Archetype(GuestArchetypeId);
    if(!Choice||(!Choice->bStarter&&(!Profile||!Profile->GetUnlockedArchetypes().Contains(GuestArchetypeId))))
    {
        LastError=TEXT("Die Startoption für Spieler 2 ist gesperrt.");
        return false;
    }
    const auto PrimaryUser=Instance->GetFirstGamePlayer()->GetPlatformUserId();
    const auto GuestUser=FPlatformUserId::CreateFromInternalId(PrimaryUser.GetInternalId()==0?1:0);
    GuestArchetype=GuestArchetypeId;
    ArenaWorld=World;
    SharedViewport=Viewport;
    bPreviousSplitscreenOverride=Viewport->IsSplitscreenForceDisabled();
    Viewport->SetForceDisableSplitscreen(true);
    FString EngineError;
    GuestPlayer=Instance->CreateLocalPlayer(GuestUser,EngineError,true);
    if(!GuestPlayer)
    {
        EndSession();
        LastError=TEXT("Spieler 2 konnte nicht hinzugefügt werden. ")+EngineError;
        return false;
    }
    return true;
}

void UPaxLocalCoopSubsystem::EndSession()
{
    auto* Instance=GetGameInstance();
    if(Instance&&GuestPlayer&&Instance->GetLocalPlayers().Contains(GuestPlayer.Get()))
        Instance->RemoveLocalPlayer(GuestPlayer.Get());
    GuestPlayer=nullptr;
    if(auto* Viewport=SharedViewport.Get())Viewport->SetForceDisableSplitscreen(bPreviousSplitscreenOverride);
    SharedViewport.Reset();
    ArenaWorld.Reset();
    ActiveMenuSeat=1;
}

APaxSectorSurvivalPlayerController* UPaxLocalCoopSubsystem::GetSeatController(int32 Seat) const
{
    const auto* Instance=GetGameInstance();
    if(!IsActive()||!Instance||Seat<1||Seat>2)return nullptr;
    const auto& Players=Instance->GetLocalPlayers();
    return Players.IsValidIndex(Seat-1)&&Players[Seat-1]
        ? Cast<APaxSectorSurvivalPlayerController>(Players[Seat-1]->PlayerController) : nullptr;
}

bool UPaxLocalCoopSubsystem::IsGuest(const APlayerController* Controller) const
{
    const auto* Instance=GetGameInstance();
    return IsActive()&&Instance&&Controller&&Controller->GetLocalPlayer()
        &&Controller->GetLocalPlayer()!=Instance->GetFirstGamePlayer();
}

void UPaxLocalCoopSubsystem::SetActiveMenuSeat(int32 Seat)
{
    if(Seat==ActiveMenuSeat||!GetSeatController(Seat))return;
    ActiveMenuSeat=Seat;
    OnActiveMenuSeatChanged.Broadcast();
}

void UPaxLocalCoopSubsystem::SetSharedMenuOpen(bool bOpen)
{
    for(int32 Seat:{1,2})if(auto* Controller=GetSeatController(Seat))
        Controller->SetLocalMenuOpen(bOpen);
}

void UPaxLocalCoopSubsystem::BeforeMapLoad(const FWorldContext& Context,const FString&)
{
    if(Context.OwningGameInstance==GetGameInstance())EndSession();
}

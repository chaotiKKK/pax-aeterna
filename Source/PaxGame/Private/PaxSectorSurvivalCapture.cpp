#include "PaxSectorSurvivalCapture.h"
#include "CoreGlobals.h"
#include "FPaxSectorSurvival.h"
#include "PaxPlayerProfileSubsystem.h"
#include "PaxGamepadSubsystem.h"
#include "PaxLocalCoopSubsystem.h"
#include "PaxSectorSurvivalGameMode.h"
#include "PaxSectorSurvivalGameState.h"
#include "PaxSectorSurvivalPlayerController.h"
#include "PaxSectorSurvivalVisuals.h"
#include "PaxSectorSurvivalWidget.h"
#include "PaxShellActionButton.h"
#include "PaxSurvivalCatalogPresentation.h"
#include "PaxSectorSurvivalSceneDiagnostics.h"
#include "Blueprint/WidgetBlueprintLibrary.h"
#include "Blueprint/WidgetTree.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/PanelWidget.h"
#include "Components/TextBlock.h"
#include "Containers/Ticker.h"
#include "Engine/GameInstance.h"
#include "Engine/GameViewportClient.h"
#include "Engine/LocalPlayer.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Pawn.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformMisc.h"
#include "HAL/PlatformTime.h"
#include "Input/Events.h"
#include "InputCoreTypes.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "Particles/ParticleSystemComponent.h"
#include "Serialization/Archive.h"
#include "UnrealClient.h"
#include "UObject/UObjectIterator.h"

#include <array>
#include <cmath>

namespace PaxSurvivalCapture
{
enum class EMode { Wave, Shop, Run, Performance };

constexpr bool PermitsEventCombatProof(EPaxSurvivalWeaponPattern Pattern)
{
    using WeaponPattern=EPaxSurvivalWeaponPattern;
    switch(Pattern)
    {
    case WeaponPattern::Beam:
    case WeaponPattern::Arc:
    case WeaponPattern::Orbit:
    case WeaponPattern::Cryo:
    case WeaponPattern::Nova:
        return true;
    default:
        return false;
    }
}

static_assert(!PermitsEventCombatProof(EPaxSurvivalWeaponPattern::Bolt));
static_assert(PermitsEventCombatProof(EPaxSurvivalWeaponPattern::Arc));
static_assert(PermitsEventCombatProof(EPaxSurvivalWeaponPattern::Beam));

const TCHAR* ModeName(EMode Mode)
{
    switch(Mode)
    {
    case EMode::Wave: return TEXT("Wave");
    case EMode::Shop: return TEXT("Shop");
    case EMode::Run: return TEXT("Run");
    case EMode::Performance: return TEXT("Performance");
    }
    return TEXT("Unknown");
}

FVector2D Steer(const APaxSectorSurvivalGameState& State,const FPaxSurvivalNetPlayer& Ship)
{
    static const FVector2D Headings[]={
        {1,0},{.924,.383},{.707,.707},{.383,.924},{0,1},{-.383,.924},{-.707,.707},{-.924,.383},
        {-1,0},{-.924,-.383},{-.707,-.707},{-.383,-.924},{0,-1},{.383,-.924},{.707,-.707},{.924,-.383},{0,0}};
    const FVector2D Origin(Ship.Position.X,Ship.Position.Y);
    FVector2D BestHeading=FVector2D::ZeroVector;
    double BestScore=-1.e30;
    for(const FVector2D& Heading:Headings)
    {
        const auto Probe=[&](double Distance){
            const FVector2D Candidate=Origin+Heading*Distance;
            return FVector2D(FMath::Clamp(Candidate.X,-8052.,8052.),FMath::Clamp(Candidate.Y,-6004.,6004.));
        };
        const FVector2D Next=Probe(850.);
        double Score=Heading.IsNearlyZero()?0.:280.;
        Score-=FVector2D::DistSquared(Next,FVector2D(Ship.Id==2?1000.:-1000.,0.))/100000.;
        for(const auto& Opponent:State.Enemies)
        {
            const FVector2D Position(Opponent.Position.X,Opponent.Position.Y);
            const double Distance=FVector2D::DistSquared(Next,Position);
            if(Distance>=3000.*3000.)continue;
            if(Distance<710.*710.)Score-=140000.;
            const bool bRanged=Opponent.DefinitionId==3||Opponent.DefinitionId==6||Opponent.DefinitionId==7;
            Score-=(bRanged?110000000.:420000000.)/FMath::Max(9000.,Distance);
        }
        for(const auto& Projectile:State.Projectiles)
        {
            const FVector2D Position(Projectile.Position.X,Projectile.Position.Y);
            if(!Projectile.bHostile||FVector2D::DistSquared(Origin,Position)>4700.*4700.)continue;
            const FVector2D Velocity(Projectile.Velocity.X,Projectile.Velocity.Y);
            for(const double Ticks:{3.,6.,9.,12.})
            {
                const double Distance=FVector2D::DistSquared(Probe(82.*Ticks),Position+Velocity*Ticks);
                if(Distance<410.*410.)Score-=80000.;
                else if(Distance<950.*950.)Score-=285000000./Distance;
            }
        }
        double Toward=3800.*3800., Current=Toward;
        for(const auto& Pickup:State.Loot)
        {
            const FVector2D Position(Pickup.Position.X,Pickup.Position.Y);
            Toward=FMath::Min(Toward,FVector2D::DistSquared(Next,Position));
            Current=FMath::Min(Current,FVector2D::DistSquared(Origin,Position));
        }
        Score+=(Current-Toward)/380.;
        if(Score>BestScore){BestScore=Score;BestHeading=Heading;}
    }
    return BestHeading;
}

const FPaxSurvivalNetOffer* ChoosePurchase(const APaxSectorSurvivalGameState& State,const FPaxSurvivalNetPlayer& Player)
{
    const FPaxSurvivalNetOffer* Repair=nullptr;
    const FPaxSurvivalNetOffer* Weapon=nullptr;
    const FPaxSurvivalNetOffer* Item=nullptr;
    for(const auto& Offer:State.Shop)
    {
        if(Offer.PlayerId!=Player.Id||Offer.bSold||Offer.Price>Player.Currency)continue;
        switch(static_cast<EPaxSurvivalOfferKind>(Offer.Kind))
        {
        case EPaxSurvivalOfferKind::Repair:
            if(Player.Health+24<Player.MaxHealth)Repair=&Offer;
            break;
        case EPaxSurvivalOfferKind::Weapon:
            if(Player.Weapons.Num()<FPaxSectorSurvival::MaxWeapons||Player.Weapons.ContainsByPredicate([&](const auto& Slot){
                return Slot.WeaponId==Offer.DefinitionId&&Slot.Tier==Offer.Tier&&Slot.Tier<5;
            }))Weapon=&Offer;
            break;
        case EPaxSurvivalOfferKind::Item:
            if(Player.Items.Num()<96&&!Item)Item=&Offer;
            break;
        }
    }
    if(Repair)return Repair;
    return Weapon?Weapon:Item;
}

bool ReadPngDimensions(const FString& Path,FIntPoint& Size)
{
    TUniquePtr<FArchive> File(IFileManager::Get().CreateFileReader(*Path,FILEREAD_Silent));
    if(!File||File->TotalSize()<1024)return false;
    uint8 Bytes[24]{};
    File->Serialize(Bytes,UE_ARRAY_COUNT(Bytes));
    constexpr uint8 Signature[]={137,80,78,71,13,10,26,10};
    if(File->IsError()||FMemory::Memcmp(Bytes,Signature,UE_ARRAY_COUNT(Signature))!=0
        ||FMemory::Memcmp(Bytes+12,"IHDR",4)!=0)return false;
    const auto ReadDimension=[&](int32 Offset){
        return static_cast<int32>((uint32(Bytes[Offset])<<24)|(uint32(Bytes[Offset+1])<<16)
            |(uint32(Bytes[Offset+2])<<8)|Bytes[Offset+3]);
    };
    Size={ReadDimension(16),ReadDimension(20)};
    return Size.X>=64&&Size.Y>=64;
}

int32 CountLiveWeaponPaths(UWorld* World,FName ComponentName)
{
    int32 Count=0;
    for(TActorIterator<APaxSectorSurvivalVisuals> Visuals(World);Visuals;++Visuals)
    {
        if(Visuals->IsHidden())continue;
        TInlineComponentArray<UInstancedStaticMeshComponent*> Components;
        Visuals->GetComponents(Components);
        for(const auto* Component:Components)
            if(Component->GetFName()==ComponentName&&Component->IsRegistered()&&Component->IsVisible()&&Component->GetStaticMesh())
                Count+=Component->GetInstanceCount();
    }
    return Count;
}

struct FFrameTiming
{
    static constexpr double BucketMs=0.1;
    static constexpr int32 MaxBucket=40000;

    std::array<int32,MaxBucket+1> Histogram{};
    int32 Samples=0;
    int32 OverflowSamples=0;
    double WorstMs=0.;

    void Add(double IntervalMs)
    {
        const double CeilingMs=MaxBucket*BucketMs;
        const int32 Bucket=IntervalMs>=CeilingMs?MaxBucket:static_cast<int32>(std::lround(IntervalMs/BucketMs));
        ++Histogram[Bucket];
        ++Samples;
        if(IntervalMs>CeilingMs)++OverflowSamples;
        if(IntervalMs>WorstMs)WorstMs=IntervalMs;
    }

    double Percentile(double Fraction) const
    {
        if(Samples==0)return 0.;
        int32 Remaining=static_cast<int32>(std::ceil(Samples*Fraction));
        for(int32 Index=0;Index<=MaxBucket;++Index)
        {
            Remaining-=Histogram[Index];
            if(Remaining<=0)return Index*BucketMs;
        }
        return MaxBucket*BucketMs;
    }
};

int32 CountOwnedModule(const FPaxSurvivalNetPlayer& Player,int32 ItemId)
{
    int32 Owned=0;
    for(int32 Id:Player.Items)if(Id==ItemId)++Owned;
    return Owned;
}

bool IsLaidOutAndVisible(const UWidget& Widget)
{
    const FVector2D Size=Widget.GetCachedGeometry().GetLocalSize();
    if(Size.X<=0.||Size.Y<=0.)return false;
    for(const UWidget* Ancestor=&Widget;Ancestor;Ancestor=Ancestor->GetParent())
        if(!Ancestor->IsVisible())return false;
    return true;
}

UPaxSectorSurvivalWidget* FindLiveSurvivalWidget(APaxSectorSurvivalPlayerController& PC)
{
    TArray<UUserWidget*> Found;
    UWidgetBlueprintLibrary::GetAllWidgetsOfClass(&PC,Found,UPaxSectorSurvivalWidget::StaticClass(),true);
    for(auto* Candidate:Found)
        if(auto* HUD=Cast<UPaxSectorSurvivalWidget>(Candidate);HUD&&HUD->GetOwningPlayer()==&PC&&HUD->IsInViewport()&&HUD->WidgetTree)
            return HUD;
    return nullptr;
}

struct FCouchProof
{
    const FInputDeviceId PrimaryDevice=FInputDeviceId::CreateFromInternalId(29101);
    const FInputDeviceId GuestDevice=FInputDeviceId::CreateFromInternalId(29102);
    int32 LocalPlayers=0,PrimaryId=0,GuestId=0;
    bool bRequested=false,bSyntheticEvents=false,bUniquePlatformUsers=false,bStartRequested=false;
    bool bIndependentMovement=false,bSharedHud=false,bShopOwnership=false,bGuestPurchaseAck=false;
    uint64 FirstInputTick=0;
    double PrimaryFromX=0.,GuestFromX=0.,PrimaryDeltaX=0.,GuestDeltaX=0.;
    uint32 PrimaryAck=0,GuestAck=0;
    int32 GuestOffer=0,GuestItem=0,GuestPrice=0,PrimaryCashBefore=0,PrimaryCashAfter=0;
    int32 GuestCashBefore=0,GuestCashAfter=0,GuestItemsBefore=0,GuestItemsAfter=0;
    int32 GuestRevisionBefore=0,GuestRevisionAfter=0;

    bool RouteMove(UPaxGamepadSubsystem& Pad,FInputDeviceId Device,int32 Seat,FVector2D Move)
    {
        constexpr uint32 Code=0;
        const auto Send=[&](FKey Key,double Value)
        {
            return Pad.RouteAnalogEvent(FAnalogInputEvent(Key,FModifierKeysState(),Device,false,Code,Code,float(Value),TOptional<int32>(0)));
        };
        return Send(EKeys::Gamepad_LeftY,Move.X)==Seat&&Send(EKeys::Gamepad_LeftX,Move.Y)==Seat;
    }

    const TCHAR* AdvanceWave(const APaxSectorSurvivalGameState& State,const FPaxSurvivalNetPlayer& Primary,
        const FPaxSurvivalNetPlayer& Guest,UPaxGamepadSubsystem& Pad)
    {
        if(!bSyntheticEvents)
        {
            FirstInputTick=State.ServerTick;
            PrimaryFromX=Primary.Position.X;GuestFromX=Guest.Position.X;
        }
        if(bSyntheticEvents&&!bIndependentMovement)
        {
            PrimaryDeltaX=Primary.Position.X-PrimaryFromX;GuestDeltaX=Guest.Position.X-GuestFromX;
            PrimaryAck=Primary.InputSequence;GuestAck=Guest.InputSequence;
            bIndependentMovement=PrimaryAck>0&&GuestAck>0&&PrimaryDeltaX>35.&&GuestDeltaX< -35.;
            if(!bIndependentMovement&&State.ServerTick>FirstInputTick+15)
                return TEXT("Two routed controller devices did not move their owned ships in opposite directions");
        }
        const FVector2D PrimaryMove=bIndependentMovement?Steer(State,Primary):FVector2D(1,0);
        const FVector2D GuestMove=bIndependentMovement?Steer(State,Guest):FVector2D(-1,0);
        if(!RouteMove(Pad,PrimaryDevice,1,PrimaryMove)||!RouteMove(Pad,GuestDevice,2,GuestMove))
            return TEXT("Simulated Slate controller events did not resolve to two distinct local seats");
        bSyntheticEvents=true;
        Pad.PublishSurvivalInput();
        return nullptr;
    }

    void ObserveHud(APaxSectorSurvivalPlayerController& PC,const APaxSectorSurvivalPlayerController& GuestPC)
    {
        TArray<UUserWidget*> HudInstances;
        UWidgetBlueprintLibrary::GetAllWidgetsOfClass(&PC,HudInstances,UPaxSectorSurvivalWidget::StaticClass(),true);
        auto* Hud=FindLiveSurvivalWidget(PC);
        if(!Hud||HudInstances.ContainsByPredicate([&GuestPC](const UUserWidget* Widget)
            {return Widget&&Widget->IsInViewport()&&Widget->GetOwningPlayer()==&GuestPC;}))return;
        bool First=false,Second=false;
        Hud->WidgetTree->ForEachWidget([&](UWidget* Widget)
        {
            if(const auto* Text=Cast<UTextBlock>(Widget);Text&&IsLaidOutAndVisible(*Text))
            {
                const FString Label=Text->GetText().ToString();
                First|=Label.StartsWith(TEXT("P1 · Hülle"));
                Second|=Label.StartsWith(TEXT("P2 · Hülle"));
            }
        });
        bSharedHud=First&&Second;
    }

    const TCHAR* AdvanceShop(const APaxSectorSurvivalGameState& State,APaxSectorSurvivalPlayerController& PC,
        const APaxSectorSurvivalPlayerController& GuestPC,
        UPaxGamepadSubsystem& Pad,UPaxLocalCoopSubsystem& Session)
    {
        if(bShopOwnership)return nullptr;
        const auto* Primary=State.FindPlayer(PrimaryId);const auto* Guest=State.FindPlayer(GuestId);
        auto* Hud=FindLiveSurvivalWidget(PC);
        if(!Hud||!Primary||!Guest)return nullptr;
        if(Session.GetActiveMenuSeat()!=2)
        {
            const FKeyEvent Select(EKeys::Gamepad_DPad_Right,FModifierKeysState(),GuestDevice,false,0,0,TOptional<int32>(0));
            if(Pad.RouteButtonEvent(Select,true)!=2||Session.GetActiveMenuSeat()!=2)
                return TEXT("Guest controller did not select its own personal shop");
            Pad.RouteButtonEvent(Select,false);
            return nullptr;
        }
        if(!GuestOffer)
        {
            bool bGuestCaption=false;
            Hud->WidgetTree->ForEachWidget([&bGuestCaption](UWidget* Widget)
            {
                if(const auto* Text=Cast<UTextBlock>(Widget);Text&&IsLaidOutAndVisible(*Text))
                    bGuestCaption|=Text->GetText().ToString().StartsWith(TEXT("Werft P2 ·"));
            });
            if(!bGuestCaption)return nullptr;
            const auto* Offer=State.Shop.FindByPredicate([Guest](const auto& Candidate)
            {
                return Candidate.PlayerId==Guest->Id&&Candidate.Kind==uint8(EPaxSurvivalOfferKind::Item)
                    &&!Candidate.bSold&&Candidate.Price<=Guest->Currency;
            });
            if(!Offer)return TEXT("Guest did not receive an affordable individual shop item");
            UPaxShellActionButton* Purchase=nullptr;
            Hud->WidgetTree->ForEachWidget([&](UWidget* Widget)
            {
                if(auto* Button=Cast<UPaxShellActionButton>(Widget);Button&&Button->Action==TEXT("Buy")
                    &&Button->Id==Offer->Id&&Button->GetIsEnabled()&&IsLaidOutAndVisible(*Button))Purchase=Button;
            });
            if(!Purchase)return nullptr;
            GuestOffer=Offer->Id;GuestItem=Offer->DefinitionId;GuestPrice=Offer->Price;
            PrimaryCashBefore=Primary->Currency;GuestCashBefore=Guest->Currency;
            GuestItemsBefore=CountOwnedModule(*Guest,GuestItem);
            GuestRevisionBefore=Guest->ShopRevision;
            Purchase->OnClicked.Broadcast(); // normal shared HUD handler and guest-owned authority RPC
            return nullptr;
        }
        if(!GuestPC.GetLastSurvivalError().IsEmpty())return TEXT("Guest controller received a shop rejection");
        GuestRevisionAfter=Guest->ShopRevision;
        if(GuestRevisionAfter<=GuestRevisionBefore||!GuestPC.CanSubmitAction())return nullptr;
        bGuestPurchaseAck=true;
        const auto* Offer=State.Shop.FindByPredicate([this](const auto& Candidate){return Candidate.Id==GuestOffer;});
        PrimaryCashAfter=Primary->Currency;GuestCashAfter=Guest->Currency;
        GuestItemsAfter=CountOwnedModule(*Guest,GuestItem);
        if(!Offer||Offer->PlayerId!=GuestId||!Offer->bSold||PrimaryCashBefore!=PrimaryCashAfter
            ||GuestCashBefore-GuestCashAfter!=GuestPrice||GuestItemsAfter!=GuestItemsBefore+1)
            return TEXT("Guest shop purchase failed to affect only the owning second pilot");
        bShopOwnership=true;
        return nullptr;
    }

    FString Json() const
    {
        const auto Boolean=[](bool Value){return Value?TEXT("true"):TEXT("false");};
        return FString::Printf(TEXT("{\"requested\":%s,\"syntheticControllerEvents\":%s,\"localPlayers\":%d,"
            "\"uniquePlatformUsers\":%s,\"deviceIds\":[%d,%d],\"pilotIds\":[%d,%d],\"primaryAck\":%u,\"guestAck\":%u,"
            "\"primaryOpposedDeltaX\":%.1f,\"guestOpposedDeltaX\":%.1f,\"independentMovement\":%s,\"sharedHudVerified\":%s,"
            "\"shopOwnershipVerified\":%s,\"guestPurchaseAcknowledged\":%s,\"guestOfferId\":%d,\"guestItemId\":%d,\"guestPrice\":%d,"
            "\"primaryCashBefore\":%d,\"primaryCashAfter\":%d,\"guestCashBefore\":%d,\"guestCashAfter\":%d,"
            "\"guestItemsBefore\":%d,\"guestItemsAfter\":%d,\"guestShopRevisionBefore\":%d,\"guestShopRevisionAfter\":%d}"),
            Boolean(bRequested),Boolean(bSyntheticEvents),LocalPlayers,Boolean(bUniquePlatformUsers),
            PrimaryDevice.GetId(),GuestDevice.GetId(),PrimaryId,GuestId,PrimaryAck,GuestAck,PrimaryDeltaX,GuestDeltaX,
            Boolean(bIndependentMovement),Boolean(bSharedHud),Boolean(bShopOwnership),Boolean(bGuestPurchaseAck),GuestOffer,GuestItem,GuestPrice,
            PrimaryCashBefore,PrimaryCashAfter,GuestCashBefore,GuestCashAfter,GuestItemsBefore,GuestItemsAfter,GuestRevisionBefore,GuestRevisionAfter);
    }
};

struct FDriver
{
    TWeakObjectPtr<APaxSectorSurvivalPlayerController> Controller;
    FTSTicker::FDelegateHandle Handle;
    FString Prefix;
    FString SceneAtRequest=TEXT("{}");
    EMode Mode=EMode::Wave;
    int32 Archetype=1;
    double Started=0., ActiveSince=0., ShopSince=0., RequestedAt=0., NextActionAt=0., VictorySeenAt=0.;
    uint64 VictoryFrame=0;
    double LastFrameAt=0., MeasurementStarted=0., MeasurementEnded=0., NextEffectSample=0.;
    uint64 LastPilotTick=0, LastEvent=0, FirstSampleTick=0, LastSampleTick=0;
    uint64 CombatEventSequence=0, CombatEventTick=0, CaptureRequestTick=0;
    int32 CombatWeapon=0, CombatPathInstances=0;
    bool bProjectileOptional=false;
    int32 LastShop=0, ShopsSeen=0, Purchases=0, WeaponPeak=0, EnemyPeak=0, ProjectilePeak=0, LootPeak=0, EffectPeak=0;
    int32 ActiveEventsPeak=0, OnScreenEnemies=0, OnScreenProjectiles=0, PickupsObserved=0;
    int32 SpawnTelegraphPeak=0, SpawnTelegraphsAtRequest=0;
    bool bRerolled=false,bFinished=false;
    bool bBuildViewRequested=false,bBuildViewVerified=false,bBuildButtonClicked=false;
    int32 BuildOfferId=0,PurchasedItemId=0,ItemsBefore=0,ItemsAfter=0,OwnedBefore=0;
    uint64 BuildOpenedFrame=0;
    FIntPoint PngSize=FIntPoint::ZeroValue;
    FFrameTiming FrameTiming;
    FCouchProof Couch;

    bool Finish(bool bPass,const TCHAR* Detail,const APaxSectorSurvivalGameState* State)
    {
        if(bFinished)return false;
        bFinished=true;
        auto* PC=Controller.Get();
        if(PC)PC->SetMoveInput(FVector2D::ZeroVector);
        const auto* World=PC?PC->GetWorld():nullptr;
        const auto* Rules=World?World->GetAuthGameMode<APaxSectorSurvivalGameMode>():nullptr;
        const auto* Player=PC&&State?State->FindPlayer(PC->GetLocalSurvivalPlayerId()):nullptr;
        const unsigned long long Hash=Rules?Rules->GetSimulation().StateHash():0;
        const double MeasurementSeconds=MeasurementStarted>0.?LastFrameAt-MeasurementStarted:0.;
#if UE_BUILD_SHIPPING
        constexpr const TCHAR* Build=TEXT("Shipping");
#else
        constexpr const TCHAR* Build=TEXT("Development");
#endif
        FString Json=FString::Printf(TEXT(
            "{\"mode\":\"%s\",\"pass\":%s,\"detail\":\"%s\",\"configuration\":\"%s\",\"netMode\":%d,"
            "\"archetype\":%d,\"wave\":%d,\"phase\":%d,\"completedWaves\":%d,\"serverTick\":\"%llu\","
            "\"authorityHash\":\"%llu\",\"inputAck\":%u,\"kills\":%d,\"pickupsObserved\":%d,\"shops\":%d,"
            "\"purchases\":%d,\"peakWeapons\":%d,\"peakEnemies\":%d,\"peakProjectiles\":%d,\"peakLoot\":%d,"
            "\"simulationRulesVersion\":%d,\"peakSpawnTelegraphs\":%d,\"spawnTelegraphsAtRequest\":%d,"
            "\"peakVisualEffectsSampled\":%d,\"peakEvents\":%d,\"onScreenEnemiesAtRequest\":%d,\"onScreenProjectilesAtRequest\":%d,"
            "\"combatWeapon\":%d,\"projectileOptional\":%s,\"combatEventSequence\":\"%llu\",\"combatEventTick\":\"%llu\","
            "\"combatPathInstancesAtRequest\":%d,\"captureRequestTick\":\"%llu\","
            "\"buildViewRequested\":%s,\"buildViewVerified\":%s,\"purchasedItemId\":%d,\"itemsBefore\":%d,\"itemsAfter\":%d,"
            "\"pngWidth\":%d,\"pngHeight\":%d,\"elapsedSeconds\":%.3f,\"frameSamples\":%d,\"measurementSeconds\":%.3f,"
            "\"firstSampleTick\":\"%llu\",\"lastSampleTick\":\"%llu\",\"p50FrameMs\":%.3f,\"p95FrameMs\":%.3f,"
            "\"p99FrameMs\":%.3f,\"worstFrameMs\":%.3f,\"framePercentileResolutionMs\":%.1f,"
            "\"framePercentileCeilingMs\":%.1f,\"overflowFrameSamples\":%d}\n"),
            ModeName(Mode),bPass?TEXT("true"):TEXT("false"),Detail,Build,World?int32(World->GetNetMode()):-1,
            Player?Player->ArchetypeId:Archetype,State?State->Wave:0,State?int32(State->Phase):0,State?State->CompletedWaves:0,
            static_cast<unsigned long long>(State?State->ServerTick:0),Hash,Player?Player->InputSequence:0,Player?Player->Kills:0,
            PickupsObserved,ShopsSeen,Purchases,WeaponPeak,EnemyPeak,ProjectilePeak,LootPeak,
            State?State->SimulationRulesVersion:0,SpawnTelegraphPeak,SpawnTelegraphsAtRequest,EffectPeak,ActiveEventsPeak,
            OnScreenEnemies,OnScreenProjectiles,CombatWeapon,bProjectileOptional?TEXT("true"):TEXT("false"),
            static_cast<unsigned long long>(CombatEventSequence),static_cast<unsigned long long>(CombatEventTick),
            CombatPathInstances,static_cast<unsigned long long>(CaptureRequestTick),
            bBuildViewRequested?TEXT("true"):TEXT("false"),bBuildViewVerified?TEXT("true"):TEXT("false"),
            PurchasedItemId,ItemsBefore,ItemsAfter,PngSize.X,PngSize.Y,FPlatformTime::Seconds()-Started,FrameTiming.Samples,
            MeasurementSeconds,static_cast<unsigned long long>(FirstSampleTick),static_cast<unsigned long long>(LastSampleTick),
            FrameTiming.Percentile(.5),FrameTiming.Percentile(.95),FrameTiming.Percentile(.99),FrameTiming.WorstMs,
            FFrameTiming::BucketMs,FFrameTiming::MaxBucket*FFrameTiming::BucketMs,FrameTiming.OverflowSamples);
        Json=Json.TrimEnd().LeftChop(1)+TEXT(",\"sceneAtRequest\":")+SceneAtRequest;
        if(Couch.bRequested)Json+=TEXT(",\"couch\":")+Couch.Json();
        Json+=TEXT("}\n");
        const FString Receipt=Prefix+TEXT(".json"),Temp=Receipt+TEXT(".pending");
        IFileManager& Files=IFileManager::Get();
        const bool bWritten=!Files.FileExists(*Receipt)&&FFileHelper::SaveStringToFile(Json,*Temp,FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM)
            &&Files.Move(*Receipt,*Temp,false,false);
        UE_LOG(LogTemp,Display,TEXT("PaxSurvivalCapture %s"),*Json.TrimEnd());
        FPlatformMisc::RequestExitWithStatus(false,bPass&&bWritten?0:1);
        return false;
    }

    void Observe(const APaxSectorSurvivalGameState& State,const FPaxSurvivalNetPlayer& Player)
    {
        WeaponPeak=FMath::Max(WeaponPeak,Player.Weapons.Num());
        EnemyPeak=FMath::Max(EnemyPeak,State.Enemies.Num());
        ProjectilePeak=FMath::Max(ProjectilePeak,State.Projectiles.Num());
        LootPeak=FMath::Max(LootPeak,State.Loot.Num());
        SpawnTelegraphPeak=FMath::Max(SpawnTelegraphPeak,State.SpawnTelegraphs.Num());
        ActiveEventsPeak=FMath::Max(ActiveEventsPeak,State.Events.Num());
        for(const auto& Entry:State.Events)
        {
            if(Entry.Sequence<=LastEvent)continue;
            LastEvent=Entry.Sequence;
            if(Entry.PlayerId==Player.Id&&Entry.Kind==uint8(EPaxSurvivalEventKind::Pickup))++PickupsObserved;
        }
    }

    void RecordFrame(const APaxSectorSurvivalGameState& State,double Now)
    {
        if(MeasurementEnded>0.||Now-ActiveSince<10.)return;
        if(MeasurementStarted==0.)
        {
            MeasurementStarted=LastFrameAt=Now;
            FirstSampleTick=State.ServerTick;
        }
        else
        {
            FrameTiming.Add((Now-LastFrameAt)*1000.);
            LastFrameAt=Now;
        }
        LastSampleTick=State.ServerTick;
        SampleEffects(Now);
        if(Mode==EMode::Performance&&Now-MeasurementStarted>=30.)MeasurementEnded=Now;
    }

    void SampleEffects(double Now)
    {
        if(Now<NextEffectSample)return;
        const auto* PC=Controller.Get();
        if(!PC)return;
        int32 ActiveEffects=0;
        for(TObjectIterator<UFXSystemComponent> It;It;++It)
            if(It->IsRegistered()&&It->IsActive()&&It->GetWorld()==PC->GetWorld())++ActiveEffects;
        EffectPeak=FMath::Max(EffectPeak,ActiveEffects);
        NextEffectSample=Now+1.;
    }

    bool VisibleCombat(const APaxSectorSurvivalGameState& State,const FPaxSurvivalNetPlayer& Player,
        APaxSectorSurvivalPlayerController& PC,FIntPoint ViewportSize)
    {
        const auto InFrame=[&](const FVector& WorldPoint){
            FVector2D Screen;
            return PC.ProjectWorldLocationToScreen(WorldPoint,Screen)&&Screen.X>40.&&Screen.Y>100.
                &&Screen.X<ViewportSize.X-40.&&Screen.Y<ViewportSize.Y-95.;
        };
        const auto* Weapon=Player.Weapons.IsEmpty()?nullptr:FPaxSurvivalCatalog::Weapon(Player.Weapons[0].WeaponId);
        if(!Weapon)return false;
        CombatWeapon=Weapon->Id;
        bProjectileOptional=PermitsEventCombatProof(Weapon->Pattern);
        const bool bBeam=Weapon->Pattern==EPaxSurvivalWeaponPattern::Beam;
        const bool bArc=Weapon->Pattern==EPaxSurvivalWeaponPattern::Arc;
        const bool bRequiresLivePath=bBeam||bArc;
        CombatEventSequence=CombatEventTick=0;
        CombatPathInstances=0;
        OnScreenEnemies=OnScreenProjectiles=0;
        for(const auto& Enemy:State.Enemies)
            if(Enemy.Health>0&&InFrame(Enemy.Position))++OnScreenEnemies;
        for(const auto& Projectile:State.Projectiles)
            if(!Projectile.bHostile&&Projectile.OwnerPlayerId==Player.Id&&Projectile.DefinitionId==Weapon->Id
                &&InFrame(Projectile.Position))++OnScreenProjectiles;
        if(OnScreenEnemies==0)return false;
        if(OnScreenProjectiles>0&&!bRequiresLivePath)return true;
        if(!bProjectileOptional)return false;
        const uint64 MaxEventAge=bRequiresLivePath?2:18;
        for(int32 Index=State.Events.Num()-1;Index>=0;--Index)
        {
            const auto& Entry=State.Events[Index];
            if(Entry.ServerTick>State.ServerTick||State.ServerTick-Entry.ServerTick>MaxEventAge)continue;
            if(Entry.PlayerId!=Player.Id||Entry.DefinitionId!=Weapon->Id)continue;
            const auto Kind=static_cast<EPaxSurvivalEventKind>(Entry.Kind);
            if(bBeam&&Kind!=EPaxSurvivalEventKind::Shot)continue;
            if(bArc&&Kind!=EPaxSurvivalEventKind::Hit)continue;
            if(Kind!=EPaxSurvivalEventKind::Shot&&Kind!=EPaxSurvivalEventKind::Hit)continue;
            if(!InFrame(Entry.Position)&&!InFrame(Entry.OtherPosition))continue;
            if(bRequiresLivePath)
            {
                static const FName BeamName(TEXT("SurvivalBeamPaths")),ArcName(TEXT("SurvivalArcPaths"));
                CombatPathInstances=CountLiveWeaponPaths(PC.GetWorld(),bBeam?BeamName:ArcName);
                if(CombatPathInstances<=0)return false;
            }
            CombatEventSequence=Entry.Sequence;
            CombatEventTick=Entry.ServerTick;
            return true;
        }
        return false;
    }

    const TCHAR* AdvanceBuildProof(const APaxSectorSurvivalGameState& State,const FPaxSurvivalNetPlayer& Player,
        APaxSectorSurvivalPlayerController& PC)
    {
        if(bBuildViewVerified)return nullptr;
        if(BuildOfferId==0)
        {
            const auto* Offer=State.Shop.FindByPredicate([&](const auto& Row){
                return Row.PlayerId==Player.Id&&Row.Kind==uint8(EPaxSurvivalOfferKind::Item)
                    &&!Row.bSold&&Row.Price<=Player.Currency&&FPaxSurvivalCatalog::Item(Row.DefinitionId);
            });
            if(!Offer)return TEXT("First shop has no affordable owned module offer");
            BuildOfferId=Offer->Id;
            PurchasedItemId=Offer->DefinitionId;
            ItemsBefore=Player.Items.Num();
            OwnedBefore=CountOwnedModule(Player,PurchasedItemId);
            if(!PC.SubmitAction(EPaxSurvivalAction::Buy,BuildOfferId)||!PC.GetLastSurvivalError().IsEmpty())
                return TEXT("Authority rejected the selected module purchase");
            return nullptr;
        }

        const auto* PurchasedOffer=State.Shop.FindByPredicate([&](const auto& Row){
            return Row.Id==BuildOfferId&&Row.PlayerId==Player.Id&&Row.DefinitionId==PurchasedItemId;
        });
        if(!PurchasedOffer||!PurchasedOffer->bSold||Player.Items.Num()!=ItemsBefore+1
            ||CountOwnedModule(Player,PurchasedItemId)!=OwnedBefore+1)return nullptr;
        ItemsAfter=Player.Items.Num();
        if(bBuildButtonClicked&&GFrameCounter<=BuildOpenedFrame+1)return nullptr;

        UPaxSectorSurvivalWidget* HUD=FindLiveSurvivalWidget(PC);
        if(!HUD)return nullptr;
        TArray<UWidget*> Controls;
        HUD->WidgetTree->GetAllWidgets(Controls);
        if(!bBuildButtonClicked)
        {
            for(UWidget* Widget:Controls)
                if(auto* Button=Cast<UPaxShellActionButton>(Widget);Button&&Button->Action==TEXT("Build")
                    &&Button->GetIsEnabled()&&IsLaidOutAndVisible(*Button))
                {
                    Button->OnClicked.Broadcast();
                    BuildOpenedFrame=GFrameCounter;
                    bBuildButtonClicked=true;
                    break;
                }
            return nullptr;
        }

        const auto* Item=FPaxSurvivalCatalog::Item(PurchasedItemId);
        if(!Item)return TEXT("Purchased module definition disappeared");
        const FString Effect=FPaxSurvivalCatalogPresentation::ItemEffects(PurchasedItemId);
        bool bHasNumber=false;
        for(TCHAR Character:Effect)if(Character>=TEXT('0')&&Character<=TEXT('9'))bHasNumber=true;
        if(!bHasNumber)return TEXT("Purchased module has no numeric effect in the catalog presentation");
        const FString NameAndQuantity=FString::Printf(TEXT("%s ×%d"),UTF8_TO_TCHAR(Item->Name.c_str()),OwnedBefore+1);
        const FString ModuleCount=FString::Printf(TEXT("MODULE · %d"),ItemsAfter);
        for(UWidget* Widget:Controls)
            if(auto* Text=Cast<UTextBlock>(Widget);Text&&IsLaidOutAndVisible(*Text))
            {
                const FString Content=Text->GetText().ToString();
                if(Content.Contains(ModuleCount)&&Content.Contains(NameAndQuantity)&&Content.Contains(Effect))
                {
                    bBuildViewVerified=true;
                    break;
                }
            }
        return nullptr;
    }

    bool Tick(float)
    {
        auto* PC=Controller.Get();
        if(!PC)return false;
        const auto* State=PC->GetSurvivalState();
        const double Now=FPlatformTime::Seconds();
        if(Now-Started>(Mode==EMode::Run?2300.:100.))return Finish(false,TEXT("Real gameplay proof timed out"),State);
        if(RequestedAt>0.)
        {
            if(!FScreenshotRequest::IsScreenshotRequested()&&ReadPngDimensions(Prefix+TEXT(".png"),PngSize))
                return Finish(true,TEXT("Recorded authoritative gameplay and a rendered HUD PNG"),State);
            if(Now-RequestedAt>8.)return Finish(false,TEXT("Viewport did not produce a valid PNG"),State);
            return true;
        }

        if(!State||!PC->GetPawn())return true;
        auto* Instance=PC->GetGameInstance();
        UPaxLocalCoopSubsystem* LocalCoop=nullptr;
        UPaxGamepadSubsystem* Pad=nullptr;
        APaxSectorSurvivalPlayerController* GuestPC=nullptr;
        const FPaxSurvivalNetPlayer* Guest=nullptr;
        if(Couch.bRequested)
        {
            if(!State->bLocalCoop||!Instance)return Finish(false,TEXT("Couch probe did not travel to the local co-op arena"),State);
            LocalCoop=Instance->GetSubsystem<UPaxLocalCoopSubsystem>();
            Pad=Instance->GetSubsystem<UPaxGamepadSubsystem>();
            GuestPC=LocalCoop?LocalCoop->GetSeatController(2):nullptr;
            Couch.LocalPlayers=Instance->GetNumLocalPlayers();
            if(!Pad||!GuestPC||!PC->GetLocalPlayer()||!GuestPC->GetLocalPlayer()||!GuestPC->GetPawn())return true;
            Couch.bUniquePlatformUsers=PC->GetLocalPlayer()->GetPlatformUserId()!=GuestPC->GetLocalPlayer()->GetPlatformUserId();
            Couch.PrimaryId=PC->GetLocalSurvivalPlayerId();Couch.GuestId=GuestPC->GetLocalSurvivalPlayerId();
            if(Couch.LocalPlayers!=2||Couch.PrimaryId!=1||Couch.GuestId!=2||!Couch.bUniquePlatformUsers
                ||!Instance->GetGameViewportClient()||!Instance->GetGameViewportClient()->IsSplitscreenForceDisabled())
                return Finish(false,TEXT("Couch probe needs two separate local owners and exactly one shared viewport"),State);
            Guest=State->FindPlayer(Couch.GuestId);
            if(!Guest||!Guest->bConnected)return true;
            if(State->bLobby)
            {
                const auto* Host=State->FindPlayer(Couch.PrimaryId);
                if(!Couch.bStartRequested&&Host&&Host->bReady&&Guest->bReady)
                {
                    Couch.bStartRequested=true;
                    if(!PC->SubmitAction(EPaxSurvivalAction::StartMission)||!PC->GetLastSurvivalError().IsEmpty())
                        return Finish(false,TEXT("The real primary controller could not start the registered local pilots"),State);
                }
                return true;
            }
            if(Guest->ArchetypeId!=11)return Finish(false,TEXT("Unexpected selected guest pilot archetype"),State);
        }
        if(State->bLobby)return true;
        if(State->SimulationRulesVersion!=FPaxSectorSurvival::RulesVersion||State->SpawnTelegraphs.Num()>FPaxSectorSurvival::SpawnTelegraphCap)
            return Finish(false,TEXT("Unexpected arena simulation rules or spawn warning count"),State);
        const auto* Player=State->FindPlayer(PC->GetLocalSurvivalPlayerId());
        if(!Player||!Player->bConnected)return true;
        if(Player->ArchetypeId!=Archetype)return Finish(false,TEXT("Unexpected active pilot archetype"),State);
        const auto* ViewClient=PC->GetGameInstance()?PC->GetGameInstance()->GetGameViewportClient():nullptr;
        if(!ViewClient||!ViewClient->Viewport||ViewClient->Viewport->GetSizeXY().X<64)return true;
        const FIntPoint Size=ViewClient->Viewport->GetSizeXY();
        if(ActiveSince==0.)ActiveSince=Now;
        Observe(*State,*Player);
        if(Mode==EMode::Performance||Mode==EMode::Run)RecordFrame(*State,Now);
        if(Mode==EMode::Wave)SampleEffects(Now);
        if(State->Phase==EPaxSurvivalNetPhase::Defeat)return Finish(false,TEXT("Pilot defeated before proof finished"),State);

        bool bCapture=false;
        if(State->Phase==EPaxSurvivalNetPhase::Wave)
        {
            if(State->ServerTick!=LastPilotTick)
            {
                if(Couch.bRequested)
                {
                    if(const TCHAR* Failure=Couch.AdvanceWave(*State,*Player,*Guest,*Pad))return Finish(false,Failure,State);
                }
                else PC->SetMoveInput(Steer(*State,*Player));
                LastPilotTick=State->ServerTick;
            }
            if(Mode==EMode::Wave&&State->Wave==1&&State->ServerTick>=240&&Player->InputSequence>0)
            {
                bool bReady=true;
                if(Couch.bRequested)
                {
                    Couch.ObserveHud(*PC,*GuestPC);
                    const auto InFrame=[PC,Size](const AActor* Ship)
                    {
                        FVector2D Screen;
                        return Ship&&PC->ProjectWorldLocationToScreen(Ship->GetActorLocation(),Screen)
                            &&Screen.X>24.&&Screen.Y>88.&&Screen.X<Size.X-24.&&Screen.Y<Size.Y-64.;
                    };
                    bReady=Couch.bIndependentMovement&&Couch.bSharedHud&&!Player->bDowned&&!Guest->bDowned
                        &&InFrame(PC->GetPawn())&&InFrame(GuestPC->GetPawn());
                }
                bCapture=bReady&&VisibleCombat(*State,*Player,*PC,Size);
            }
        }
        if(State->Phase==EPaxSurvivalNetPhase::Shop)
        {
            if(Mode==EMode::Wave)return Finish(false,TEXT("Wave ended without the requested visible combat proof"),State);
            PC->SetMoveInput(FVector2D::ZeroVector);
            if(LastShop!=State->Wave)
            {LastShop=State->Wave;ShopSince=Now;bRerolled=false;++ShopsSeen;}
            if(Mode==EMode::Shop&&State->Wave==1&&State->ServerTick==600&&Now-ShopSince>.35)
            {
                if(Couch.bRequested)
                {
                    if(const TCHAR* Failure=Couch.AdvanceShop(*State,*PC,*GuestPC,*Pad,*LocalCoop))return Finish(false,Failure,State);
                    Couch.ObserveHud(*PC,*GuestPC);
                    if((!Couch.bSharedHud||!Couch.bShopOwnership)&&Now-ShopSince>8.)
                        return Finish(false,TEXT("Shared HUD or guest-owned shop purchase did not become visible"),State);
                    bCapture=Couch.bIndependentMovement&&Couch.bSharedHud&&Couch.bShopOwnership;
                    if(bCapture)Purchases=1;
                }
                else if(bBuildViewRequested)
                {
                    if(const TCHAR* Failure=AdvanceBuildProof(*State,*Player,*PC))return Finish(false,Failure,State);
                    if(!bBuildViewVerified&&Now-ShopSince>8.)return Finish(false,TEXT("Module or clicked Build view did not become visible"),State);
                    bCapture=bBuildViewVerified;
                }
                else bCapture=State->Shop.ContainsByPredicate([&](const auto& Offer){return Offer.PlayerId==Player->Id;});
            }
            if((Mode==EMode::Run||Mode==EMode::Performance)&&Now>=NextActionAt)
            {
                NextActionAt=Now+.055;
                EPaxSurvivalAction Action=EPaxSurvivalAction::Ready;
                int32 Value=1;
                if(const auto* Offer=ChoosePurchase(*State,*Player))
                {Action=EPaxSurvivalAction::Buy;Value=Offer->Id;}
                else if(!bRerolled&&Player->Currency>=25)
                {Action=EPaxSurvivalAction::Reroll;Value=0;bRerolled=true;}
                if(!PC->SubmitAction(Action,Value)||!PC->GetLastSurvivalError().IsEmpty())
                    return Finish(false,TEXT("Authority rejected a legal shop action"),State);
                if(Action==EPaxSurvivalAction::Buy)++Purchases;
                // The local RPC can publish into State->Players immediately.
                return true;
            }
        }

        if(Mode==EMode::Run&&State->Phase==EPaxSurvivalNetPhase::Victory)
        {
            if(VictorySeenAt==0.)
            {
                VictorySeenAt=Now;
                VictoryFrame=GFrameCounter;
                MeasurementEnded=Now;
            }
            if(State->CompletedWaves!=FPaxSectorSurvival::WaveCount||ShopsSeen!=FPaxSectorSurvival::WaveCount-1
                ||WeaponPeak!=FPaxSectorSurvival::MaxWeapons||Purchases==0||Player->InputSequence==0||PickupsObserved==0)
                return Finish(false,TEXT("Victory omitted an expected gameplay milestone"),State);
            const uint64 FirstWaveEnd=FPaxSectorSurvival::WaveDurationSeconds(1)*FPaxSectorSurvival::TicksPerSecond;
            if(FrameTiming.Samples<30||FirstSampleTick>=FirstWaveEnd||LastSampleTick!=State->ServerTick)
                return Finish(false,TEXT("Frame timing did not cover the run from the first wave through victory"),State);
            // Allow the result panel's 160 ms fade and actual widget frames;
            // a single stalled frame must not satisfy presentation readiness.
            bCapture=Now-VictorySeenAt>=.25&&GFrameCounter-VictoryFrame>=4;
        }
        if(Mode==EMode::Performance&&MeasurementEnded>0.)
        {
            if(LastSampleTick<=FirstSampleTick||FrameTiming.Samples<30||EnemyPeak==0||ProjectilePeak==0||Player->InputSequence==0)
                return Finish(false,TEXT("Performance samples did not cover active gameplay"),State);
            bCapture=true;
        }
        if(bCapture&&!FScreenshotRequest::IsScreenshotRequested())
        {
            if(SpawnTelegraphPeak==0)return Finish(false,TEXT("No authoritative enemy spawn warnings were observed"),State);
            CaptureRequestTick=State->ServerTick;
            SpawnTelegraphsAtRequest=State->SpawnTelegraphs.Num();
            SceneAtRequest=PaxSurvivalSceneDiagnostics(*PC,Size);
            FScreenshotRequest::RequestScreenshot(Prefix+TEXT(".png"),true,false);
            RequestedAt=Now;
        }
        return true;
    }
};

TUniquePtr<FDriver> Driver;
}

void StartPaxSectorSurvivalCapture(APaxSectorSurvivalPlayerController* Controller)
{
    using namespace PaxSurvivalCapture;
    FString RequestedMode,Prefix;
    if(Driver||!Controller||!FParse::Value(FCommandLine::Get(),TEXT("PaxSurvivalCapture="),RequestedMode))return;
    const auto Fail=[](const TCHAR* Reason){
        UE_LOG(LogTemp,Error,TEXT("PaxSurvivalCapture %s"),Reason);
        FPlatformMisc::RequestExitWithStatus(false,1);
    };
    if(Controller->GetNetMode()!=NM_Standalone||FParse::Param(FCommandLine::Get(),TEXT("nullrhi")))
    {Fail(TEXT("requires a Standalone game with a rendering viewport"));return;}
    EMode Mode;
    if(RequestedMode==TEXT("Wave"))Mode=EMode::Wave;
    else if(RequestedMode==TEXT("Shop"))Mode=EMode::Shop;
    else if(RequestedMode==TEXT("Run"))Mode=EMode::Run;
    else if(RequestedMode==TEXT("Performance"))Mode=EMode::Performance;
    else {Fail(TEXT("unknown capture mode"));return;}
    const bool bBuildViewRequested=FParse::Param(FCommandLine::Get(),TEXT("PaxSurvivalCaptureBuild"));
    const bool bCouchRequested=FParse::Param(FCommandLine::Get(),TEXT("PaxSurvivalCaptureCouch"));
    if(bBuildViewRequested&&Mode!=EMode::Shop)
    {Fail(TEXT("Build verification requires Shop capture mode"));return;}
    if(bCouchRequested&&(bBuildViewRequested||(Mode!=EMode::Wave&&Mode!=EMode::Shop)))
    {Fail(TEXT("Couch verification is available in Wave and Shop mode"));return;}
    if(!FParse::Value(FCommandLine::Get(),TEXT("PaxSurvivalCaptureOutput="),Prefix)
        ||FPaths::IsRelative(Prefix)||FPaths::GetCleanFilename(Prefix).IsEmpty()
        ||!IFileManager::Get().MakeDirectory(*FPaths::GetPath(Prefix),true))
    {Fail(TEXT("requires a fresh absolute capture prefix"));return;}
    FPaths::NormalizeFilename(Prefix);
    for(const TCHAR* Suffix:{TEXT(".png"),TEXT(".json"),TEXT(".json.pending"),TEXT(".profile.bin")})
        if(IFileManager::Get().FileExists(*(Prefix+Suffix)))
        {Fail(TEXT("refuses to replace existing capture or profile evidence"));return;}

    int32 Archetype=1;
    FParse::Value(FCommandLine::Get(),TEXT("PaxSurvivalCaptureCharacter="),Archetype);
    const auto* Definition=FPaxSurvivalCatalog::Archetype(Archetype);
    auto* Instance=Controller->GetGameInstance();
    auto* Profile=Instance?Instance->GetSubsystem<UPaxPlayerProfileSubsystem>():nullptr;
    if(!Profile||!Definition||!Definition->bStarter)
    {Fail(TEXT("requires a local profile and baseline capture archetype (1, 11, or 21)"));return;}
    auto* Blank=NewObject<UPaxPlayerProfileSubsystem>(Instance);
    Profile->SetProfilePathForTesting(Prefix+TEXT(".profile.bin"));
    if(!Profile->DecodeProfile(Blank->EncodeProfile())||!Profile->SetSelectedArchetype(Archetype)||!Profile->SaveProfile())
    {Fail(TEXT("isolated capture profile could not be prepared"));return;}

    Driver=MakeUnique<FDriver>();
    Driver->Controller=Controller;Driver->Prefix=MoveTemp(Prefix);
    Driver->Mode=Mode;Driver->Archetype=Archetype;Driver->Started=FPlatformTime::Seconds();
    Driver->bBuildViewRequested=bBuildViewRequested;
    Driver->Couch.bRequested=bCouchRequested;
    Driver->Handle=FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateRaw(Driver.Get(),&FDriver::Tick));
}

void StopPaxSectorSurvivalCapture(APaxSectorSurvivalPlayerController* Controller)
{
    using namespace PaxSurvivalCapture;
    if(Driver&&Driver->Controller.Get()==Controller)
    {
        if(Driver->Handle.IsValid())FTSTicker::GetCoreTicker().RemoveTicker(Driver->Handle);
        Driver.Reset();
    }
}

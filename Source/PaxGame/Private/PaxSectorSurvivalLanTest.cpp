#include "PaxSectorSurvivalLanTest.h"
#include "PaxSectorSurvivalPlayerController.h"
#include "PaxSectorSurvivalGameState.h"
#include "FPaxSectorSurvival.h"
#include "Containers/Ticker.h"
#include "Engine/World.h"
#include "Engine/NetDriver.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformTime.h"
#include "HAL/PlatformMisc.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "Misc/FileHelper.h"
#include "GeneralProjectSettings.h"
#include <limits>

namespace
{
struct FSurvivalLanDriver
{
    TWeakObjectPtr<APaxSectorSurvivalPlayerController> Controller;
    FTSTicker::FDelegateHandle TickHandle;
    FString Role,Output;
    int32 Stage=0,OfferId=0,BeforeCurrency=0,Price=0,OfferKind=0,OfferDefinition=0,BeforeQuantity=0,AfterQuantity=0;
    int32 SpawnTelegraphPeak=0;
    uint32 PeakInBytesPerSecond=0,PeakOutBytesPerSecond=0,FirstInTotal=0,FirstOutTotal=0;
    double NetworkStarted=0.;
    double Started=0.,ShopSeenAt=0.,FinishSeenAt=0.,LastReadySentAt=0.;
    bool bHost=false,bFinished=false,bSawEnemies=false,bSawProjectiles=false,bSawInputAck=false;
    bool bReadyWritten=false;
    uint64 WaveStartSequence=0,ShopSequence=0,NextWaveSequence=0;
    FString Path(const TCHAR* Phase) const {return Output/(Role+TEXT(".")+Phase+TEXT(".json"));}
    bool Write(const TCHAR* Phase,bool bPass,const TCHAR* Detail,const APaxSectorSurvivalGameState* State)
    {
        const auto* PC=Controller.Get();const auto* World=PC?PC->GetWorld():nullptr;
        const auto* Net=World?World->GetNetDriver():nullptr;
        const auto* Player=State&&PC?State->FindPlayer(PC->GetLocalSurvivalPlayerId()):nullptr;
        FString Json=FString::Printf(TEXT("{\"role\":\"%s\",\"pass\":%s,\"phase\":\"%s\",\"detail\":\"%s\",\"netMode\":%d,\"realNetDriver\":%s,\"serverConnection\":%s,\"clientConnections\":%d,\"playerId\":%d,\"wave\":%d,\"phaseKind\":%d,\"serverTick\":\"%llu\",\"phaseTicksRemaining\":%d,\"waveStartEvent\":\"%llu\",\"shopEvent\":\"%llu\",\"nextWaveEvent\":\"%llu\",\"enemiesObserved\":%s,\"projectilesObserved\":%s,\"ownInputAcknowledged\":%s,\"inputSequence\":%u,\"currency\":%d,\"weaponCount\":%d,\"itemCount\":%d,\"elapsedSeconds\":%.3f}"),
            *Role,bPass?TEXT("true"):TEXT("false"),Phase,Detail,World?int32(World->GetNetMode()):-1,
            Net?TEXT("true"):TEXT("false"),Net&&Net->ServerConnection?TEXT("true"):TEXT("false"),Net?Net->ClientConnections.Num():0,
            Player?Player->Id:0,State?State->Wave:0,State?int32(State->Phase):0,State?State->ServerTick:0,
            State?State->PhaseTicksRemaining:0,WaveStartSequence,ShopSequence,NextWaveSequence,
            bSawEnemies?TEXT("true"):TEXT("false"),bSawProjectiles?TEXT("true"):TEXT("false"),bSawInputAck?TEXT("true"):TEXT("false"),
            Player?Player->InputSequence:0,Player?Player->Currency:0,Player?Player->Weapons.Num():0,Player?Player->Items.Num():0,FPlatformTime::Seconds()-Started);
        const double NetworkSeconds=FMath::Max(.001,FPlatformTime::Seconds()-NetworkStarted);
        Json.LeftChopInline(1);
        Json+=FString::Printf(TEXT(",\"inBytes\":%u,\"outBytes\":%u,\"inTotalBytes\":%u,\"outTotalBytes\":%u,\"observedNetworkSeconds\":%.3f,\"averageInBytesPerSecond\":%.3f,\"averageOutBytesPerSecond\":%.3f,\"peakReportedInBytesPerSecond\":%u,\"peakReportedOutBytesPerSecond\":%u}\n"),
            Net?Net->InBytes:0,Net?Net->OutBytes:0,Net?Net->InTotalBytes:0,Net?Net->OutTotalBytes:0,NetworkSeconds,
            Net?uint32(Net->InTotalBytes-FirstInTotal)/NetworkSeconds:0.,Net?uint32(Net->OutTotalBytes-FirstOutTotal)/NetworkSeconds:0.,PeakInBytesPerSecond,PeakOutBytesPerSecond);
        Json=Json.TrimEnd().LeftChop(1)+FString::Printf(TEXT(",\"purchaseOfferId\":%d,\"purchaseKind\":%d,\"purchaseDefinitionId\":%d,\"purchasePrice\":%d,\"purchaseCurrencyBefore\":%d,\"purchaseQuantityBefore\":%d,\"purchaseQuantityAfter\":%d}\n"),
            OfferId,OfferKind,OfferDefinition,Price,BeforeCurrency,BeforeQuantity,AfterQuantity);
        Json=Json.TrimEnd().LeftChop(1)+FString::Printf(TEXT(",\"releaseVersion\":\"%s\",\"simulationRulesVersion\":%d,\"peakSpawnTelegraphs\":%d}\n"),
            *GetDefault<UGeneralProjectSettings>()->ProjectVersion,State?State->SimulationRulesVersion:0,SpawnTelegraphPeak);
        const FString Destination=Path(Phase),Temporary=Destination+TEXT(".tmp");
        if(IFileManager::Get().FileExists(*Destination)||!FFileHelper::SaveStringToFile(Json,*Temporary,FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM)
            ||!IFileManager::Get().Move(*Destination,*Temporary,false,false))return false;
        UE_LOG(LogTemp,Display,TEXT("PaxSurvivalLanTest %s"),*Json.TrimEnd());return true;
    }
    bool Finish(bool bPass,const TCHAR* Detail,const APaxSectorSurvivalGameState* State)
    {
        if(bFinished)return false;bFinished=true;
        const bool bWritten=Write(TEXT("final"),bPass,Detail,State);
        if(auto* PC=Controller.Get())PC->SetMoveInput(FVector2D::ZeroVector);
        FPlatformMisc::RequestExitWithStatus(false,bPass&&bWritten?0:1);return false;
    }
    void Pilot(const APaxSectorSurvivalGameState& State,const FPaxSurvivalNetPlayer& Player)
    {
        const FVector2D Position(Player.Position.X,Player.Position.Y);
        // Use the hazard/loot scoring already exercised by the portable 24-wave
        // TacticalPilot. The old 26-tick corner cycle kept circling near spawn;
        // sparse client frames plus the real 250 ms input expiry could kill both
        // pilots before the first shop. Only this opt-in QA controller changes.
        const FVector2D Directions[]={{1000,0},{924,383},{707,707},{383,924},{0,1000},{-383,924},
            {-707,707},{-924,383},{-1000,0},{-924,-383},{-707,-707},{-383,-924},
            {0,-1000},{383,-924},{707,-707},{924,-383},{0,0}};
        double Best=-std::numeric_limits<double>::max();
        FVector2D BestMove=FVector2D::ZeroVector;
        for(const FVector2D Aim:Directions)
        {
            const auto PositionAt=[&](double Milliseconds) {
                return FVector2D(FMath::Clamp(Position.X+Aim.X*Milliseconds/1000.,-8052.,8052.),
                    FMath::Clamp(Position.Y+Aim.Y*Milliseconds/1000.,-6004.,6004.));
            };
            const FVector2D Next=PositionAt(850.);
            double Score=Aim.SizeSquared()>0.?280.:0.;
            Score-=FVector2D::DistSquared(Next,FVector2D((Player.Id%2?-1.:1.)*1000.,0.))/100000.;
            for(const auto& Enemy:State.Enemies)
            {
                const double Distance=FVector2D::DistSquared(Next,FVector2D(Enemy.Position.X,Enemy.Position.Y));
                if(Distance>=3000.*3000.)continue;
                if(Distance<710.*710.)Score-=140000.;
                const bool bRanged=Enemy.DefinitionId==3||Enemy.DefinitionId==6||Enemy.DefinitionId==7;
                Score-=(bRanged?110000000.:420000000.)/FMath::Max(9000.,Distance);
            }
            for(const auto& Round:State.Projectiles)
            {
                if(!Round.bHostile||FVector2D::DistSquared(Position,FVector2D(Round.Position.X,Round.Position.Y))>4700.*4700.)continue;
                for(const int32 Ticks:{3,6,9,12})
                {
                    const double Distance=FVector2D::DistSquared(PositionAt(82.*Ticks),FVector2D(
                        Round.Position.X+Round.Velocity.X*Ticks,Round.Position.Y+Round.Velocity.Y*Ticks));
                    if(Distance<410.*410.)Score-=80000.;
                    else if(Distance<950.*950.)Score-=285000000./Distance;
                }
            }
            double RewardRange=3800.*3800.,InitialRewardRange=RewardRange;
            for(const auto& Drop:State.Loot)
            {
                const FVector2D LootPosition(Drop.Position.X,Drop.Position.Y);
                RewardRange=FMath::Min(RewardRange,FVector2D::DistSquared(Next,LootPosition));
                InitialRewardRange=FMath::Min(InitialRewardRange,FVector2D::DistSquared(Position,LootPosition));
            }
            Score+=(InitialRewardRange-RewardRange)/380.;
            if(Score>Best){Best=Score;BestMove=Aim*(1./1000.);}
        }
        if(auto* PC=Controller.Get())PC->SetMoveInput(BestMove);
    }
    bool Tick(float)
    {
        auto* PC=Controller.Get();if(!PC)return false;
        const auto* State=PC->GetSurvivalState();const auto* Player=State?State->FindPlayer(PC->GetLocalSurvivalPlayerId()):nullptr;
        const double Now=FPlatformTime::Seconds();
        if(const auto* Net=PC->GetWorld()?PC->GetWorld()->GetNetDriver():nullptr)
        {
            if(NetworkStarted==0.){NetworkStarted=Now;FirstInTotal=Net->InTotalBytes;FirstOutTotal=Net->OutTotalBytes;}
            PeakInBytesPerSecond=FMath::Max(PeakInBytesPerSecond,Net->InBytesPerSecond);PeakOutBytesPerSecond=FMath::Max(PeakOutBytesPerSecond,Net->OutBytesPerSecond);
        }
        if(Now-Started>120.)return Finish(false,TEXT("Timeout before wave shop next-wave proof"),State);
        if(!State||!Player)return true;
        if((bHost&&PC->GetNetMode()!=NM_ListenServer)||(!bHost&&PC->GetNetMode()!=NM_Client))
            return Finish(false,TEXT("Probe requires actual listen host or connected client"),State);
        if(State->SimulationRulesVersion==0)return true;
        if(State->SimulationRulesVersion!=FPaxSectorSurvival::RulesVersion)
            return Finish(false,TEXT("Replicated sector survival simulation rules differ from the local build"),State);
        if(State->SpawnTelegraphs.Num()>FPaxSectorSurvival::SpawnTelegraphCap)
            return Finish(false,TEXT("Authoritative spawn warning cap exceeded"),State);
        SpawnTelegraphPeak=FMath::Max(SpawnTelegraphPeak,State->SpawnTelegraphs.Num());
        if(!bReadyWritten&&PC->GetWorld()->GetNetDriver())
        {
            if(!Write(bHost?TEXT("ready"):TEXT("connected"),true,bHost?TEXT("Real listen NetDriver and local lobby slot are ready"):TEXT("Client owns a replicated slot through the real NetDriver"),State))
                return Finish(false,TEXT("Unique ready evidence write failed"),State);
            bReadyWritten=true;
        }
        if(State->Phase==EPaxSurvivalNetPhase::Defeat)return Finish(false,TEXT("Pilots were defeated before completing co-op loop"),State);
        for(const auto& Event:State->Events)
        {
            if(Event.Kind==uint8(EPaxSurvivalEventKind::WaveStarted)&&Event.DefinitionId==1)WaveStartSequence=Event.Sequence;
            if(Event.Kind==uint8(EPaxSurvivalEventKind::ShopOpened)&&Event.DefinitionId==1)ShopSequence=Event.Sequence;
            if(Event.Kind==uint8(EPaxSurvivalEventKind::WaveStarted)&&Event.DefinitionId==2)NextWaveSequence=Event.Sequence;
        }
        bSawEnemies|=!State->Enemies.IsEmpty();bSawProjectiles|=!State->Projectiles.IsEmpty();bSawInputAck|=Player->InputSequence>0;
        if(State->Phase==EPaxSurvivalNetPhase::Wave)Pilot(*State,*Player);
        else PC->SetMoveInput(FVector2D::ZeroVector);
        if(Stage==0)
        {
            int32 Connected=0,Registered=0;
            for(const auto& P:State->Players)if(P.bConnected){++Connected;if(P.bReady)++Registered;}
            if(State->bLobby)
            {if(bHost&&Connected>=2&&Registered==Connected&&Now-Started>1.)PC->SubmitAction(EPaxSurvivalAction::StartMission);return true;}
            if(!WaveStartSequence||Connected<2)return true;
            if(!Write(TEXT("wave"),true,TEXT("Real co-op wave started"),State))return Finish(false,TEXT("Unique evidence write failed"),State);
            Stage=1;
        }
        if(Stage==1&&State->Phase==EPaxSurvivalNetPhase::Shop&&ShopSequence)
        {
            if(SpawnTelegraphPeak==0)return Finish(false,TEXT("No authoritative enemy spawn warnings were observed before the shop"),State);
            if(!bSawEnemies||!bSawProjectiles||!bSawInputAck)return Finish(false,TEXT("Entity replication or owned input acknowledgement was never observed"),State);
            ShopSeenAt=Now;
            if(!Write(TEXT("shop"),true,TEXT("Completed wave and received synchronized shop event"),State))return Finish(false,TEXT("Unique evidence write failed"),State);
            Stage=2;
        }
        if(Stage==2&&Now-ShopSeenAt>.8)
        {
            for(const auto& Offer:State->Shop)if(Offer.PlayerId==Player->Id&&!Offer.bSold&&Offer.Kind!=2&&Offer.Price<=Player->Currency)
            {
                OfferId=Offer.Id;Price=Offer.Price;BeforeCurrency=Player->Currency;OfferKind=Offer.Kind;OfferDefinition=Offer.DefinitionId;BeforeQuantity=0;
                if(OfferKind==0){for(const auto& W:Player->Weapons)if(W.WeaponId==OfferDefinition)BeforeQuantity+=W.Tier;}
                else for(int32 Item:Player->Items)if(Item==OfferDefinition)++BeforeQuantity;
                break;
            }
            if(!OfferId)return Finish(false,TEXT("No affordable individual shop offer"),State);
            PC->SubmitAction(EPaxSurvivalAction::Buy,OfferId);Stage=3;
        }
        if(Stage==3)
        {
            const auto* Offer=State->Shop.FindByPredicate([this,Player](const auto& O){return O.Id==OfferId&&O.PlayerId==Player->Id;});
            if(!Offer||!Offer->bSold||Player->Currency!=BeforeCurrency-Price)return true;
            int32 Quantity=0;
            if(OfferKind==0){for(const auto& W:Player->Weapons)if(W.WeaponId==OfferDefinition)Quantity+=W.Tier;}
            else for(int32 Item:Player->Items)if(Item==OfferDefinition)++Quantity;
            if(Quantity<=BeforeQuantity)return true;
            AfterQuantity=Quantity;
            if(!Write(TEXT("purchase"),true,TEXT("Own reliable purchase changed only authority-confirmed loadout and currency"),State))return Finish(false,TEXT("Unique evidence write failed"),State);
            Stage=4;LastReadySentAt=Now;
        }
        if(Stage==4&&State->Phase==EPaxSurvivalNetPhase::Shop&&!Player->bReady&&Now-LastReadySentAt>.2)
        {PC->SubmitAction(EPaxSurvivalAction::Ready,1);LastReadySentAt=Now;}
        if(Stage==4&&State->Phase==EPaxSurvivalNetPhase::Wave&&State->Wave==2&&NextWaveSequence)
        {
            if(!Write(TEXT("next_wave"),true,TEXT("Both ready players received the next authoritative wave event"),State))return Finish(false,TEXT("Unique evidence write failed"),State);
            FinishSeenAt=Now;Stage=5;
        }
        // The listen host observes wave two before its replicated client. Keep
        // the connection alive until slower clients can write their final proof.
        const double FinishGraceSeconds=bHost?4.:.75;
        if(Stage==5&&Now-FinishSeenAt>FinishGraceSeconds)
            return Finish(true,TEXT("Real NetDriver two-player wave shop purchase ready next-wave completed"),State);
        return true;
    }
};
TUniquePtr<FSurvivalLanDriver> Driver;
}
void StartPaxSectorSurvivalLanTest(APaxSectorSurvivalPlayerController* PC)
{
    FString Role,Output;
    if(Driver||!PC||!FParse::Value(FCommandLine::Get(),TEXT("PaxSurvivalLanTest="),Role))return;
    if((Role!=TEXT("Host")&&Role!=TEXT("Client"))||!FParse::Value(FCommandLine::Get(),TEXT("PaxSurvivalLanTestOutput="),Output)
        ||FPaths::IsRelative(Output)||!IFileManager::Get().MakeDirectory(*Output,true))
    {UE_LOG(LogTemp,Error,TEXT("PaxSurvivalLanTest requires Host/Client and a NEW absolute output directory"));FPlatformMisc::RequestExitWithStatus(false,1);return;}
    Driver=MakeUnique<FSurvivalLanDriver>();Driver->Controller=PC;Driver->Role=Role;Driver->Output=Output;
    Driver->bHost=Role==TEXT("Host");Driver->Started=FPlatformTime::Seconds();
    if(IFileManager::Get().FileExists(*Driver->Path(TEXT("final")))||IFileManager::Get().FileExists(*Driver->Path(TEXT("wave"))))
    {UE_LOG(LogTemp,Error,TEXT("PaxSurvivalLanTest refuses stale evidence"));Driver.Reset();FPlatformMisc::RequestExitWithStatus(false,1);return;}
    Driver->TickHandle=FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateRaw(Driver.Get(),&FSurvivalLanDriver::Tick));
}
void StopPaxSectorSurvivalLanTest(APaxSectorSurvivalPlayerController* PC)
{
    if(Driver&&Driver->Controller.Get()==PC)
    {if(Driver->TickHandle.IsValid())FTSTicker::GetCoreTicker().RemoveTicker(Driver->TickHandle);Driver.Reset();}
}

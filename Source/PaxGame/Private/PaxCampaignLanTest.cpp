#include "PaxCampaignLanTest.h"

#include "Containers/Ticker.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformMisc.h"
#include "HAL/PlatformTime.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "PaxCampaignSubsystem.h"
#include "PaxGalaxyPlayerController.h"

namespace
{
// Handshakes are test evidence only. Campaign data and commands always cross the real NetDriver/RPC path.
// Give both processes the same NEW absolute -PaxLanTestOutput directory. Nothing is deleted or reused.
enum class ERole : uint8 { Host, Client };
struct FDriver
{
    ERole Role = ERole::Host;
    FString TerminalSave;
    FString Output, Address = TEXT("127.0.0.1:7777");
    FTSTicker::FDelegateHandle TickHandle;
    TWeakObjectPtr<UPaxCampaignSubsystem> BoundSession;
    FDelegateHandle ChangedHandle, ReplacedHandle;
    double Started = 0., PhaseStarted = 0., StableSince = 0., Timeout = 240.;
    int32 Stage = 0, ReplacedCount = 0, BeforeLoadReplaced = 0;
    uint64 BaselineHash = 0, BaselineTick = 0, FrozenHash = 0, FrozenTick = 0;
    uint64 TerminalHash = 0, TerminalTick = 0;
    bool bFinished = false, bExpectRejection = false, bSawRunning = false, bGroupSent = false;
    bool bExpanded = false;
    bool bPhysical = false;
    bool bCombatFeedback = false;
    bool bReleaseProfile = false;
    bool bSalvage = false;
    bool bFleetRoutes = false, bRouteProbeComplete = false;
    bool bFreeTravel = false, bFreeTravelLoadSeen = false;
    bool bRangeTactics = false, bKeepRangeProbeSent = false, bKeepRangeProbeComplete = false;
    FPaxCampaignCommand SalvageOrder;
    FPaxCampaignCommand RoutedVoyage;
    FPaxCampaignCommand DirectVoyage;
    FPaxCampaignCommand EscortOrder;
    bool bEscort = false;
    bool bCurrentCampaign = false;
    uint64 EscortGeneration = 0;
    static constexpr int32 EscortMoveX = 1750, EscortMoveY = -325;
    FPaxCampaignStock BeforeSalvage;
    uint64 SalvageHash = 0, SalvageTick = 0;
    uint64 RouteHash = 0, RouteGeneration = 0;
    uint64 FreeTravelGeneration = 0;
    int32 FeatureStage = 0;
    bool bAutoBuildFocusSent = false;
    FString Rejection;

    static constexpr int32 HostWaitTerminalRejection = 11;
    static constexpr int32 HostWaitRestoredCampaign = 12;
    static constexpr int32 ClientWaitTerminalRejection = 13;
    static constexpr int32 ClientWaitRestoredCampaign = 14;
    static constexpr int32 ClientWaitDisconnect = 15;
    static constexpr int32 SalvageTravel = 20;
    static constexpr int32 SalvageArrival = 21;
    static constexpr int32 SalvageClaim = 22;
    static constexpr int32 SalvageRetry = 23;
    static constexpr int32 SalvageRestore = 24;
    static constexpr int32 FreeTravelRestored = 25;
    static constexpr int32 RouteQueued = 30;
    static constexpr int32 RouteLoaded = 31;
    static constexpr int32 RouteStaleRejected = 32;
    static constexpr int32 RouteReturned = 33;
    static constexpr int32 RouteAcknowledged = 34;
    static constexpr int32 EscortReady = 40;
    static constexpr int32 EscortAssigned = 41;
    static constexpr int32 EscortRestored = 42;
    static constexpr int32 EscortOverridden = 43;
    static constexpr int32 EscortCeaseRejected = 44;

    const TCHAR* RoleName() const { return Role == ERole::Host ? TEXT("Host") : TEXT("Client"); }
    const TCHAR* PeerName() const { return Role == ERole::Host ? TEXT("Client") : TEXT("Host"); }
    static FString Escape(FString Value)
    {
        Value.ReplaceInline(TEXT("\\"), TEXT("\\\\")); Value.ReplaceInline(TEXT("\""), TEXT("\\\""));
        Value.ReplaceInline(TEXT("\r"), TEXT("\\r")); Value.ReplaceInline(TEXT("\n"), TEXT("\\n"));
        Value.ReplaceInline(TEXT("\t"), TEXT("\\t")); return Value;
    }
    FString Path(const TCHAR* Who, const FString& Phase) const { return Output / (FString(Who) + TEXT(".") + Phase + TEXT(".json")); }
    static bool QuotedUInt(const FString& Json, const TCHAR* Key, uint64& Value)
    {
        const FString Prefix = FString::Printf(TEXT("\"%s\":\""), Key);
        const int32 Begin = Json.Find(Prefix);
        if (Begin == INDEX_NONE) { return false; }
        const int32 First = Begin + Prefix.Len(), End = Json.Find(TEXT("\""), ESearchCase::CaseSensitive, ESearchDir::FromStart, First);
        if (End <= First || End - First > 20) { return false; }
        const FString Digits = Json.Mid(First, End - First);
        for (TCHAR C : Digits) { if (C < '0' || C > '9') { return false; } }
        Value = FCString::Strtoui64(*Digits, nullptr, 10); return true;
    }
    void ObserveChanged()
    {
        if (bExpectRejection && BoundSession.IsValid() && !BoundSession->GetLastError().IsEmpty())
        {
            Rejection = BoundSession->GetLastError();
        }
    }
    void ObserveReplaced() { ++ReplacedCount; }
    void Unbind()
    {
        if (BoundSession.IsValid())
        {
            BoundSession->OnCampaignChanged.Remove(ChangedHandle);
            BoundSession->OnCampaignReplaced.Remove(ReplacedHandle);
        }
        BoundSession.Reset(); ChangedHandle.Reset(); ReplacedHandle.Reset();
    }
    void Bind(UPaxCampaignSubsystem* Session)
    {
        if (BoundSession.Get() == Session) { return; }
        Unbind(); BoundSession = Session;
        ChangedHandle = Session->OnCampaignChanged.AddRaw(this, &FDriver::ObserveChanged);
        ReplacedHandle = Session->OnCampaignReplaced.AddRaw(this, &FDriver::ObserveReplaced);
    }
    FString Evidence(const FString& Phase, bool bPass, const FString& Detail, UPaxCampaignSubsystem* Session) const
    {
        const FPaxCampaign* Campaign = Session ? Session->GetCampaign() : nullptr;
        FString Json=FString::Printf(TEXT("{\"role\":\"%s\",\"phase\":\"%s\",\"pass\":%s,\"empire\":%d,\"tick\":\"%llu\",\"hash\":\"%llu\",\"replaced\":\"%d\",\"paused\":%s,\"elapsedSeconds\":%.3f,\"stage\":%d,\"detail\":\"%s\"}\n"),
            RoleName(), *Escape(Phase), bPass ? TEXT("true") : TEXT("false"), Session ? Session->GetPlayerEmpireId() : -1,
            Campaign ? uint64(Campaign->GetState().Tick) : 0, Campaign ? uint64(Campaign->StateHash()) : 0,
            ReplacedCount, Session && Session->IsPaused() ? TEXT("true") : TEXT("false"), FPlatformTime::Seconds() - Started, Stage, *Escape(Detail));
        if(bCombatFeedback&&Campaign)
        {
            const auto Bytes=Campaign->Serialize();
            const uint32 Format=Bytes.size()>=12?uint32(Bytes[8])|(uint32(Bytes[9])<<8)|(uint32(Bytes[10])<<16)|(uint32(Bytes[11])<<24):0;
            Json=Json.TrimEnd().LeftChop(1)+FString::Printf(TEXT(",\"combatFeedbackVersion\":%d,\"domainFormatVersion\":%u,\"domainRulesVersion\":%d}\n"),
                Campaign->GetState().Setup.CombatFeedbackVersion,Format,Campaign->GetState().SimulationRulesVersion);
            if (bReleaseProfile)
            {
                Json=Json.TrimEnd().LeftChop(1)+FString::Printf(TEXT(",\"researchPacingVersion\":%d}\n"),
                    Campaign->GetState().Setup.ResearchPacingVersion);
            }
            if (bCurrentCampaign)
            {
                const auto& Setup = Campaign->GetState().Setup;
                Json = Json.TrimEnd().LeftChop(1) + FString::Printf(
                    TEXT(",\"combatBalanceVersion\":%d,\"frontierSectorVersion\":%d,\"freePortVersion\":%d}\n"),
                    Setup.CombatBalanceVersion, Setup.FrontierSectorVersion, Setup.FreePortVersion);
            }
        }
        if (!TerminalSave.IsEmpty() && Session)
        {
            const TCHAR* Outcome = TEXT("Ongoing");
            switch (Session->GetOutcome())
            {
            case EPaxCampaignOutcome::Victory: Outcome = TEXT("Victory"); break;
            case EPaxCampaignOutcome::Defeat: Outcome = TEXT("Defeat"); break;
            case EPaxCampaignOutcome::Draw: Outcome = TEXT("Draw"); break;
            default: break;
            }
            Json = Json.TrimEnd().LeftChop(1) + FString::Printf(TEXT(",\"campaignOutcome\":\"%s\"}\n"), Outcome);
        }
        if (bSalvage && Campaign)
        {
            Json = Json.TrimEnd().LeftChop(1) + FString::Printf(TEXT(",\"salvageVersion\":%d}\n"), Campaign->GetState().Setup.SalvageVersion);
        }
        if ((bFleetRoutes || bFreeTravel) && Campaign)
        {
            Json = Json.TrimEnd().LeftChop(1) + FString::Printf(TEXT(",\"fleetRoutingVersion\":%d,\"campaignGeneration\":\"%llu\"}\n"),
                Campaign->GetState().Setup.FleetRoutingVersion, Session->GetPresentationGeneration());
        }
        if (bFreeTravel && Campaign)
        {
            Json = Json.TrimEnd().LeftChop(1) + FString::Printf(TEXT(",\"freeTravelVersion\":%d,\"rangeTacticsVersion\":%d}\n"),
                Campaign->GetState().Setup.FreeTravelVersion, Campaign->GetState().Setup.RangeTacticsVersion);
            if (Phase.StartsWith(TEXT("free_travel_")) && DirectVoyage.ShipIds.size() == 2)
            {
                const auto* First = Campaign->FindShip(DirectVoyage.ShipIds[0]);
                const auto* Second = Campaign->FindShip(DirectVoyage.ShipIds[1]);
                if (First && Second)
                {
                    Json = Json.TrimEnd().LeftChop(1) + FString::Printf(
                        TEXT(",\"freeTravelShipIds\":[%d,%d],\"freeTravelFuel\":[%d,%d],\"freeTravelTransitTicks\":[%d,%d],\"freeTravelDestinationSystemId\":%d}\n"),
                        First->Id, Second->Id, First->Fuel, Second->Fuel, First->TransitTicks, Second->TransitTicks,
                        DirectVoyage.DestinationSystemId);
                }
            }
        }
        if (bEscort && Campaign)
        {
            Json = Json.TrimEnd().LeftChop(1) + FString::Printf(TEXT(",\"escortVersion\":%d}\n"), Campaign->GetState().Setup.EscortVersion);
            if (Phase.StartsWith(TEXT("escort_")) && EscortOrder.ShipId)
            {
                const auto* Escort = Campaign->FindShip(EscortOrder.ShipId);
                const auto* Protected = Campaign->FindShip(EscortOrder.TargetShipId);
                if (Escort && Protected)
                {
                    Json = Json.TrimEnd().LeftChop(1) + FString::Printf(
                        TEXT(",\"escortShipId\":%d,\"escortProtectedShipId\":%d,\"escortBattleId\":%d,\"escortCurrentTarget\":%d,\"escortProtectionPercent\":%d,\"escortManualMove\":%s,\"escortMoveTarget\":[%d,%d],\"protectedMoveTarget\":[%d,%d]}\n"),
                        Escort->Id, Protected->Id, Escort->BattleId, Escort->EscortTargetShipId,
                        Campaign->GetEscortProtectionPercent(*Escort, *Protected), Escort->bManualBattleMove ? TEXT("true") : TEXT("false"),
                        Escort->MoveTargetX, Escort->MoveTargetY, Protected->MoveTargetX, Protected->MoveTargetY);
                }
            }
        }
        return Json;
    }
    bool Write(const FString& Phase, const FString& Detail, UPaxCampaignSubsystem* Session, bool bPass = true)
    {
        const FString Destination = Path(RoleName(), Phase), Temporary = Destination + TEXT(".tmp");
        const FString Json = Evidence(Phase, bPass, Detail, Session);
        if (IFileManager::Get().FileExists(*Destination)
            || !FFileHelper::SaveStringToFile(Json, *Temporary, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM)
            || !IFileManager::Get().Move(*Destination, *Temporary, false, false))
        {
            UE_LOG(LogTemp, Error, TEXT("PaxLanTest could not publish unique evidence %s"), *Destination);
            return false;
        }
        UE_LOG(LogTemp, Display, TEXT("PaxLanTest %s"), *Json.TrimEnd()); return true;
    }
    bool Finish(bool bPass, const FString& Detail, UPaxCampaignSubsystem* Session)
    {
        if (bFinished) { return false; }
        bFinished = true;
        const bool bWritten = Write(TEXT("final"), Detail, Session, bPass);
        UE_LOG(LogTemp, Display, TEXT("PaxLanTest %s %s: %s"), RoleName(), bPass && bWritten ? TEXT("PASS") : TEXT("FAIL"), *Detail);
        Unbind(); FPlatformMisc::RequestExitWithStatus(false, bPass && bWritten ? 0 : 1); return false;
    }
    bool Fail(const FString& Why, UPaxCampaignSubsystem* Session) { return Finish(false, Why, Session); }
    bool Mark(const TCHAR* Phase, const FString& Detail, UPaxCampaignSubsystem* Session)
    {
        return Write(Phase, Detail, Session) || Fail(TEXT("Evidence write failed: ") + FString(Phase), Session);
    }
    void Next(int32 NewStage)
    {
        Stage = NewStage; PhaseStarted = FPlatformTime::Seconds();
        UE_LOG(LogTemp, Display, TEXT("PaxLanTest %s entered stage%d"), RoleName(), Stage);
    }
    bool Peer(const TCHAR* Phase, FString& Json) const { return FFileHelper::LoadFileToString(Json, *Path(PeerName(), Phase)); }
    bool PeerAtHash(const TCHAR* Phase, uint64 Hash, FString* Out = nullptr) const
    {
        FString Json; uint64 PeerHash = 0;
        const bool bMatch = Peer(Phase, Json) && QuotedUInt(Json, TEXT("hash"), PeerHash) && PeerHash == Hash;
        if (Out) { *Out = Json; } return bMatch;
    }
    static int32 OwnedPlanet(const FPaxCampaign& Campaign, int32 Empire)
    {
        for (const auto& Planet : Campaign.GetState().Planets) { if (Planet.OwnerEmpireId == Empire) { return Planet.Id; } }
        return 0;
    }
    static bool NamedDesign(const FPaxCampaign& Campaign, const char* Name, int32 Owner)
    {
        int32 Found = 0;
        for (const auto& Design : Campaign.GetState().Designs)
        {
            if (Design.Name == Name) { if (Design.OwnerEmpireId != Owner) { return false; } ++Found; }
        }
        return Found == 1;
    }
    static bool BuildingJob(const FPaxCampaign& Campaign, int32 Owner, int32 Planet, int32 Building)
    {
        for (const auto& Job : Campaign.GetState().Jobs)
        {
            if (Job.Kind == EPaxCampaignJobKind::Building && Job.OwnerEmpireId == Owner && Job.PlanetId == Planet && Job.DefinitionId == Building) { return true; }
        }
        return false;
    }
    static bool RemotePlayer(UWorld* World)
    {
        for (FConstPlayerControllerIterator It = World->GetPlayerControllerIterator(); It; ++It)
        {
            const APaxGalaxyPlayerController* PC = Cast<APaxGalaxyPlayerController>(It->Get());
            if (PC && !PC->IsLocalController() && PC->GetCampaignEmpire() == 1) { return true; }
        }
        return false;
    }
    static std::vector<int32_t> OwnedShips(const FPaxCampaign& Campaign, int32 Owner)
    {
        std::vector<int32_t> Ids;
        for (const auto& Ship : Campaign.GetState().Ships)
        {
            if (Ship.OwnerEmpireId == Owner && Ship.Hull > 0) { Ids.push_back(Ship.Id); }
        }
        return Ids;
    }
    static bool NavigationGroup(const FPaxCampaign& Campaign)
    {
        const auto Ids = OwnedShips(Campaign, 1);
        if (Ids.size() < 2) { return false; }
        for (int32 Id : Ids)
        {
            const auto* Ship = Campaign.FindShip(Id);
            if (Ship->bAutoExplore) { continue; }
            if (Ship->OrderKind != EPaxCampaignOrderKind::Navigate || Ship->NavigationPlanetId != OwnedPlanet(Campaign, 1)) { return false; }
        }
        return true;
    }
    static bool AnyAutoExplore(const FPaxCampaign& Campaign, int32 Owner)
    {
        for (const auto& Ship : Campaign.GetState().Ships)
            if (Ship.OwnerEmpireId == Owner && Ship.Hull > 0 && Ship.bAutoExplore) { return true; }
        return false;
    }
    int32 TestBuilding() const
    {
        const auto* Building=FPaxResearchCatalog::BuildingByKey("pb_farm_1");
        return bExpanded && Building ? Building->Id:1;
    }
    void UseActualDesign(const FPaxCampaign& Campaign,int32 Empire,FPaxCampaignCommand& C) const
    {
        if(!bExpanded)return;
        for(const auto& Ship:Campaign.GetState().Ships)if(Ship.OwnerEmpireId==Empire && Ship.Hull>0)
        {
            const auto* Design=Campaign.FindDesign(Ship.DesignId,Ship.DesignRevision);
            if(Design && !Design->ModuleIds.empty()){C.HullId=Design->HullId;C.CoreId=Design->CoreId;C.ModuleIds=Design->ModuleIds;return;}
        }
    }
    bool ExpandedFeatures(UPaxCampaignSubsystem* Session)
    {
        const auto& Campaign=*Session->GetCampaign();
        const auto* Fleet=Campaign.GetFleet(1,3);
        FPaxCampaignCommand C;C.EmpireId=0;C.DefinitionId=3;C.ShipIds=OwnedShips(Campaign,1);
        if(FeatureStage==0){C.Kind=EPaxCampaignCommandKind::FleetAssign;if(!Session->SubmitCommand(C))return Fail(TEXT("FleetAssign RPC submission failed"),Session);++FeatureStage;return true;}
        if(FeatureStage==1)
        {
            if(!Fleet || Fleet->ShipIds!=C.ShipIds)return true;
            C.Kind=EPaxCampaignCommandKind::FleetTactic;C.Tactic=EPaxCampaignTactic::Shield;
            if(!Session->SubmitCommand(C))return Fail(TEXT("FleetTactic RPC submission failed"),Session);++FeatureStage;return true;
        }
        if(FeatureStage==2)
        {
            if(!Fleet || Fleet->Tactic!=EPaxCampaignTactic::Shield)return true;
            C.Kind=EPaxCampaignCommandKind::DefendOrbit;C.PlanetId=OwnedPlanet(Campaign,1);
            if(!Session->SubmitCommand(C))return Fail(TEXT("DefendOrbit RPC submission failed"),Session);++FeatureStage;return true;
        }
        if(FeatureStage==3)
        {
            if(!Fleet || Fleet->DefensePlanetId!=OwnedPlanet(Campaign,1))return true;
            if(!bExpanded){FeatureStage=10;return true;}
            const auto* Tech=FPaxResearchCatalog::TechByKey("ind_bergbau_1");
            if(!Tech)return Fail(TEXT("Expanded research fixture missing"),Session);
            C={};C.Kind=EPaxCampaignCommandKind::Research;C.DefinitionId=Tech->Id;
            if(!Session->SubmitCommand(C))return Fail(TEXT("Expanded Research RPC submission failed"),Session);++FeatureStage;return true;
        }
        C={};C.Kind=EPaxCampaignCommandKind::ResearchControl;
        if(FeatureStage==4)
        {
            if(!Campaign.FindEmpire(1)->ResearchTechId)return true;
            C.X=0;if(!Session->SubmitCommand(C))return Fail(TEXT("Research pause RPC submission failed"),Session);++FeatureStage;return true;
        }
        if(FeatureStage==5)
        {
            if(!Campaign.IsResearchPaused(1))return true;
            C.X=1;if(!Session->SubmitCommand(C))return Fail(TEXT("Research resume RPC submission failed"),Session);++FeatureStage;return true;
        }
        if(FeatureStage==6)
        {
            if(Campaign.IsResearchPaused(1))return true;
            C.X=2;if(!Session->SubmitCommand(C))return Fail(TEXT("Research cancel RPC submission failed"),Session);++FeatureStage;return true;
        }
        if(FeatureStage==7 && !Campaign.FindEmpire(1)->ResearchTechId)++FeatureStage;
        if(FeatureStage==8)
        {
            for(const int32 Id:OwnedShips(Campaign,1))
            {
                const auto* Ship=Campaign.FindShip(Id);
                if(!Ship||Ship->Hull<=0)continue;
                FPaxCampaignCommand Auto;Auto.Kind=EPaxCampaignCommandKind::AutoExplore;Auto.EmpireId=1;Auto.ShipId=Id;Auto.DefinitionId=1;
                if(!Campaign.CanCommand(Auto).Ok())continue;
                if(!Session->SubmitCommand(Auto))return Fail(TEXT("AutoExplore RPC submission failed"),Session);
                ++FeatureStage;return true;
            }
            return Fail(TEXT("No client ship can start persistent auto exploration"),Session);
        }
        if(FeatureStage==9)
        {
            if(!AnyAutoExplore(Campaign,1))return true;
            const int32 FocusPlanetId=OwnedPlanet(Campaign,1);
            if(!bAutoBuildFocusSent)
            {
                FPaxCampaignCommand Focus;Focus.Kind=EPaxCampaignCommandKind::ColonyAutoBuildFocus;Focus.EmpireId=0;Focus.PlanetId=FocusPlanetId;Focus.DefinitionId=2;
                if(!Session->SubmitCommand(Focus))return Fail(TEXT("ColonyAutoBuildFocus RPC submission failed"),Session);
                bAutoBuildFocusSent=true;return true;
            }
            const auto* FocusPlanet=Campaign.FindPlanet(FocusPlanetId);
            if(!FocusPlanet || FocusPlanet->AutoBuildFocus!=2)return true;
            ++FeatureStage;
        }
        return true;
    }
    FPaxCampaignCommand MakeTerminalChallenge(const FPaxCampaign& Campaign) const
    {
        FPaxCampaignCommand Late;
        Late.Kind = EPaxCampaignCommandKind::Design;
        Late.Name = "LAN.Terminal.Rejected";
        UseActualDesign(Campaign, 0, Late);
        return Late;
    }

    bool ResumeForDisconnect(UPaxCampaignSubsystem* Session)
    {
        Session->SetMenuPaused(false);
        Session->SetAuthorityPause(false);
        if (Session->IsPaused()) { return Fail(TEXT("Authority could not resume before disconnect probe"), Session); }
        if (!Mark(TEXT("disconnect_ready"), TEXT("Load generation acknowledged by client; authority deliberately running before disconnect"), Session)) { return false; }
        Next(9);
        return true;
    }

    bool PickSalvageRoute(const FPaxCampaign& Campaign, FPaxCampaignCommand& Move)
    {
        Move.Kind = EPaxCampaignCommandKind::Navigate;
        Move.EmpireId = 1;
        const auto ShipIds = OwnedShips(Campaign, 1);
        if (bFreeTravel)
        {
            if (ShipIds.size() != 2) { return false; }
            Move.ShipIds = ShipIds;
        }
        for (const auto& Site : Campaign.GetVisibleSalvageSites(1))
        {
            if (Site.ClaimedByEmpireId != -1) { continue; }
            if (bFreeTravel)
            {
                const auto* First = Campaign.FindShip(ShipIds[0]);
                const auto* Second = Campaign.FindShip(ShipIds[1]);
                if (First->SystemId == Site.SystemId || Second->SystemId == Site.SystemId || First->Fuel || Second->Fuel) { continue; }
            }
            for (const int32 ShipId : ShipIds)
            {
                Move.ShipId = ShipId;
                Move.DestinationSystemId = Site.SystemId;
                if (Campaign.FindShip(ShipId)->SystemId == Site.SystemId || !Campaign.CanCommand(Move)) { continue; }
                if (bFreeTravel) { DirectVoyage = Move; }
                SalvageOrder = Move;
                SalvageOrder.ShipIds.clear();
                SalvageOrder.Kind = EPaxCampaignCommandKind::Salvage;
                SalvageOrder.DefinitionId = static_cast<int32>(EPaxSalvageChoice::Materials);
                return true;
            }
        }
        return false;
    }

    bool BeginSalvageTravel(UPaxCampaignSubsystem* Session, const FPaxCampaign& Campaign)
    {
        FPaxCampaignCommand Move;
        if (!PickSalvageRoute(Campaign, Move)) { return Fail(TEXT("No reachable client salvage site"), Session); }
        if (!Mark(TEXT("salvage_ready"), TEXT("Both peers have the paused pre-claim campaign"), Session)) { return false; }
        Next(SalvageTravel);
        return true;
    }

    bool ProbeKeepRange(UPaxCampaignSubsystem* Session, const FPaxCampaign& Campaign, uint64 Hash)
    {
        // The authority is paused at salvage_ready while the client tries the real tactics RPC.
        if (!Session->IsPaused() || !PeerAtHash(TEXT("salvage_ready"), Hash))
        { return Fail(TEXT("KeepRange probe lost the pre-flight authority state"), Session); }
        constexpr const TCHAR* ExpectedRejection = TEXT("keinem laufenden Gefecht");
        if (!bKeepRangeProbeSent)
        {
            const auto Ships = OwnedShips(Campaign, Session->GetPlayerEmpireId());
            if (Ships.empty()) { return Fail(TEXT("KeepRange probe requires a client-owned ship"), Session); }
            FPaxCampaignCommand Tactic;
            Tactic.Kind = EPaxCampaignCommandKind::Tactic;
            Tactic.EmpireId = Session->GetPlayerEmpireId();
            Tactic.ShipId = Ships.front();
            Tactic.Tactic = EPaxCampaignTactic::KeepRange;
            const auto Gate = Campaign.CanCommand(Tactic);
            if (Gate.Error != EPaxCampaignError::InvalidTarget
                || !FString(UTF8_TO_TCHAR(Gate.Message.c_str())).Contains(ExpectedRejection))
            { return Fail(TEXT("KeepRange fixture must be outside battle"), Session); }
            Rejection.Empty();
            bExpectRejection = true;
            if (!Session->SubmitCommand(Tactic)) { return Fail(TEXT("KeepRange did not reach RPC submission"), Session); }
            bKeepRangeProbeSent = true;
            return true;
        }
        if (Rejection.IsEmpty()) { return true; }
        bExpectRejection = false;
        if (!Rejection.Contains(ExpectedRejection))
        { return Fail(TEXT("KeepRange RPC did not receive the authority's live-battle restriction: ") + Rejection, Session); }
        bKeepRangeProbeComplete = true;
        return Mark(TEXT("keep_range_rejected"), Rejection, Session);
    }

    bool PickFleetRoute(const FPaxCampaign& Campaign)
    {
        const auto* Fleet = Campaign.GetFleet(1, 3);
        if (!Fleet || Fleet->ShipIds.size() != 2) { return false; }
        const auto* Home = Campaign.FindPlanet(OwnedPlanet(Campaign, 1));
        const auto* Host = Campaign.FindPlanet(OwnedPlanet(Campaign, 0));
        if (!Home || !Host) { return false; }
        RoutedVoyage.Kind = EPaxCampaignCommandKind::FleetRouteSet;
        RoutedVoyage.EmpireId = 1;
        RoutedVoyage.DefinitionId = Fleet->Number;
        RoutedVoyage.ShipIds = Fleet->ShipIds;
        for (const int32 Destination : Campaign.GetReachableSystemIds(1, Home->SystemId))
        {
            if (Destination == Home->SystemId || Destination == Host->SystemId) { continue; }
            RoutedVoyage.WaypointSystemIds = {Destination, Home->SystemId};
            if (Campaign.CanCommand(RoutedVoyage)) { return true; }
        }
        return false;
    }

    bool FleetRouteMatches(const FPaxCampaignFleet& Fleet) const
    {
        return Fleet.ShipIds == RoutedVoyage.ShipIds && Fleet.Route.Waypoints.size() == 2
            && Fleet.Route.Waypoints[0].SystemId == RoutedVoyage.WaypointSystemIds[0]
            && Fleet.Route.Waypoints[1].SystemId == RoutedVoyage.WaypointSystemIds[1]
            && Fleet.Route.StopReason == EPaxFleetRouteStopReason::None;
    }

    bool FleetJumped(const FPaxCampaign& Campaign, int32 Target) const
    {
        for (const int32 Id : RoutedVoyage.ShipIds)
        {
            const auto* Ship = Campaign.FindShip(Id);
            if (!Ship || Ship->Hull <= 0 || Ship->TransitTicks <= 0 || Ship->DestinationSystemId != Target) { return false; }
        }
        return true;
    }

    bool FleetReturned(const FPaxCampaign& Campaign, const FPaxCampaignFleet& Fleet) const
    {
        if (!Fleet.Route.Waypoints.empty() || Fleet.ShipIds != RoutedVoyage.ShipIds) { return false; }
        for (const int32 Id : RoutedVoyage.ShipIds)
        {
            const auto* Ship = Campaign.FindShip(Id);
            if (!Ship || Ship->Hull <= 0 || Ship->TransitTicks || Ship->SystemId != RoutedVoyage.WaypointSystemIds.back()) { return false; }
        }
        return true;
    }

    bool HostRouteTick(UPaxCampaignSubsystem* Session, const FPaxCampaign& Campaign, uint64 Hash)
    {
        const auto* Fleet = Campaign.GetFleet(1, RoutedVoyage.DefinitionId);
        if (!Fleet) { return Fail(TEXT("Client fleet vanished during route probe"), Session); }
        switch (Stage)
        {
        case RouteQueued:
        {
            if (!PeerAtHash(TEXT("route_queued"), Hash)) { return true; }
            if (!FleetRouteMatches(*Fleet) || Fleet->Route.bLegInProgress || !Session->IsPaused())
            { return Fail(TEXT("Queued route does not match the exact expected fleet and waypoints"), Session); }
            if (!Mark(TEXT("route_queued"), TEXT("Client RPC queued two ordered legs for its whole fleet"), Session)) { return false; }
            Session->SetAutoPauseMaskForTesting(0);
            Session->SetAuthorityPause(false);
            Session->AdvanceForTesting(FPaxCampaign::TickSeconds);
            Session->SetAuthorityPause(true);
            Fleet = Campaign.GetFleet(1, RoutedVoyage.DefinitionId);
            if (!Fleet || !FleetRouteMatches(*Fleet) || !Fleet->Route.bLegInProgress
                || !FleetJumped(Campaign, RoutedVoyage.WaypointSystemIds.front()))
            { return Fail(TEXT("First route leg did not dispatch the whole fleet on authority"), Session); }
            RouteHash = Campaign.StateHash();
            RouteGeneration = Session->GetPresentationGeneration();
            if (!Mark(TEXT("route_in_flight"), TEXT("Both ships are in transit before save and reload"), Session)) { return false; }
            if (!Session->SaveSlot(3) || !Session->LoadSlot(3) || Campaign.StateHash() != RouteHash
                || Session->GetPresentationGeneration() <= RouteGeneration || !Session->IsPaused())
            { return Fail(TEXT("Mid-flight route did not restore with the original hash and a new generation"), Session); }
            if (!Mark(TEXT("route_loaded"), TEXT("Mid-flight route restored on authority"), Session)) { return false; }
            Next(RouteStaleRejected); return true;
        }
        case RouteStaleRejected:
            if (!Session->IsPaused() || Hash != RouteHash) { return Fail(TEXT("Authority route changed during stale command probe"), Session); }
            if (!PeerAtHash(TEXT("route_stale_rejected"), Hash)) { return true; }
            Session->SetAuthorityPause(false);
            Next(RouteReturned); return true;
        case RouteReturned:
            if (Fleet->Route.StopReason != EPaxFleetRouteStopReason::None) { return Fail(TEXT("The neutral round trip unexpectedly halted"), Session); }
            if (!FleetReturned(Campaign, *Fleet)) { return true; }
            Session->SetAuthorityPause(true);
            if (!Mark(TEXT("route_completed"), TEXT("Authority finished both legs and collected both ships at home"), Session)) { return false; }
            Next(RouteAcknowledged); return true;
        case RouteAcknowledged:
            if (!PeerAtHash(TEXT("route_completed"), Hash)) { return true; }
            return BeginSalvageTravel(Session, Campaign);
        }
        return Fail(TEXT("Invalid host route phase"), Session);
    }

    bool ClientRouteTick(UWorld* World, UPaxCampaignSubsystem* Session, const FPaxCampaign& Campaign, uint64 Hash)
    {
        const auto* Fleet = Campaign.GetFleet(1, RoutedVoyage.DefinitionId);
        if (!Fleet) { return Fail(TEXT("Client snapshot lost the probe fleet"), Session); }
        switch (Stage)
        {
        case RouteQueued:
            if (!Session->GetLastError().IsEmpty()) { return Fail(TEXT("Client route submission: ") + Session->GetLastError(), Session); }
            if (!FleetRouteMatches(*Fleet) || !Session->IsPaused()) { return true; }
            RouteGeneration = Session->GetPresentationGeneration();
            if (!Mark(TEXT("route_queued"), TEXT("Client received the same paused two-leg route"), Session)) { return false; }
            Next(RouteLoaded); return true;
        case RouteLoaded:
        {
            if (!PeerAtHash(TEXT("route_loaded"), Hash) || Session->GetPresentationGeneration() <= RouteGeneration || !Session->IsPaused()) { return true; }
            if (!FleetRouteMatches(*Fleet) || !Fleet->Route.bLegInProgress || !FleetJumped(Campaign, RoutedVoyage.WaypointSystemIds.front()))
            { return Fail(TEXT("Restored client route is missing its first in-flight leg"), Session); }
            RouteHash = Hash;
            if (!Mark(TEXT("route_loaded"), TEXT("Client received the exact restored in-flight route"), Session)) { return false; }
            FPaxCampaignCommand Cancel;
            Cancel.Kind = EPaxCampaignCommandKind::FleetRouteCancel;
            Cancel.EmpireId = 1;
            Cancel.DefinitionId = RoutedVoyage.DefinitionId;
            auto* PC = Cast<APaxGalaxyPlayerController>(World->GetFirstPlayerController());
            if (!PC || !Campaign.CanCommand(Cancel)) { return Fail(TEXT("Stale cancellation fixture is not otherwise eligible"), Session); }
            Rejection.Empty(); bExpectRejection = true;
            PC->ServerCampaignCommand(FPaxCampaignNetCommand::FromDomain(Cancel, RouteGeneration));
            Next(RouteStaleRejected); return true;
        }
        case RouteStaleRejected:
            if (Rejection.IsEmpty()) { return true; }
            bExpectRejection = false;
            if (Hash != RouteHash || !Rejection.Contains(TEXT("früheren Spielstand")))
            { return Fail(TEXT("Stale fleet route command did not reject at the generation boundary: ") + Rejection, Session); }
            if (!Mark(TEXT("route_stale_rejected"), Rejection, Session)) { return false; }
            Next(RouteReturned); return true;
        case RouteReturned:
            if (!PeerAtHash(TEXT("route_completed"), Hash) || !Session->IsPaused()) { return true; }
            if (!FleetReturned(Campaign, *Fleet)) { return Fail(TEXT("Client snapshot did not finish both legs together"), Session); }
            if (!Mark(TEXT("route_completed"), TEXT("Client confirms both ships completed both legs"), Session)) { return false; }
            bRouteProbeComplete = true;
            Next(11); return true;
        }
        return Fail(TEXT("Invalid client route phase"), Session);
    }

    bool SalvagePaidOnce(const FPaxCampaign& Campaign) const
    {
        const auto& Stock = Campaign.FindEmpire(1)->Stock;
        const auto Reward = FPaxCampaign::SalvageMaterialsReward;
        if (Stock.Energy != BeforeSalvage.Energy + Reward.Energy || Stock.Alloys != BeforeSalvage.Alloys + Reward.Alloys
            || Stock.Influence != BeforeSalvage.Influence + Reward.Influence) { return false; }
        for (const auto& Site : Campaign.GetVisibleSalvageSites(1))
        {
            if (Site.SystemId == SalvageOrder.DestinationSystemId && Site.ClaimedByEmpireId == 1
                && Site.Choice == EPaxSalvageChoice::Materials) { return true; }
        }
        return false;
    }

    bool FreeTravelMatches(const FPaxCampaign& Campaign, bool bInFlight) const
    {
        if (DirectVoyage.ShipIds.size() != 2) { return false; }
        for (const int32 Id : DirectVoyage.ShipIds)
        {
            const auto* Ship = Campaign.FindShip(Id);
            if (!Ship || Ship->OwnerEmpireId != 1 || Ship->Hull <= 0 || Ship->Fuel != 0) { return false; }
            if (bInFlight)
            {
                if (Ship->TransitTicks <= 0 || Ship->DestinationSystemId != DirectVoyage.DestinationSystemId) { return false; }
            }
            else if (Ship->TransitTicks > 0 || Ship->SystemId != DirectVoyage.DestinationSystemId) { return false; }
        }
        return true;
    }

    static bool GrantEscortFixtureTech(FPaxCampaign& Game, int32 Id)
    {
        constexpr int32 Owner = 1;
        if (Game.HasTech(Owner, Id)) { return true; }
        const auto* Technology = FPaxResearchCatalog::Tech(Id);
        if (!Technology) { return false; }
        for (int32 Required : Technology->Prerequisites)
        {
            if (!GrantEscortFixtureTech(Game, Required)) { return false; }
        }
        const_cast<FPaxCampaignEmpire*>(Game.FindEmpire(Owner))->CompletedTechIds.push_back(Id);
        return true;
    }

    bool ReadEscortOrder(const FPaxCampaign& Campaign)
    {
        const auto Ships = OwnedShips(Campaign, 1);
        if (Ships.size() != 2) { return false; }
        const auto* Source = Campaign.FindShip(Ships[0]);
        const auto* Protected = Campaign.FindShip(Ships[1]);
        if (!Source->BattleId || Source->BattleId != Protected->BattleId) { return false; }
        EscortOrder.Kind = EPaxCampaignCommandKind::EscortShip;
        EscortOrder.EmpireId = 1;
        EscortOrder.ShipId = Source->Id;
        EscortOrder.TargetShipId = Protected->Id;
        EscortOrder.DefinitionId = Source->BattleId;
        return Campaign.CanCommand(EscortOrder).Ok();
    }

    bool PrepareEscort(UPaxCampaignSubsystem* Session, const FPaxCampaign& Campaign)
    {
        const auto Clients = OwnedShips(Campaign, 1);
        const auto Hosts = OwnedShips(Campaign, 0);
        if (Clients.size() != 2 || Hosts.empty() || !Campaign.IsHostile(0, 1))
        { return Fail(TEXT("Escort fixture requires two client ships and an actual opponent"), Session); }
        auto& Fixture = const_cast<FPaxCampaign&>(Campaign);
        const auto* StartingShip = Campaign.FindShip(Clients[0]);
        const auto StartingDesign = *Campaign.FindDesign(StartingShip->DesignId, StartingShip->DesignRevision);
        const int32 SystemId = StartingShip->SystemId;
        constexpr int32 PointDefence = 1147;
        if (!GrantEscortFixtureTech(Fixture, PointDefence))
        { return Fail(TEXT("The escort fixture could not unlock installed point defense"), Session); }
        Fixture.InvalidateDerivedStats();
        const auto Fitted = Fixture.DoDesign(1, "LAN.Escort.PointDefence", StartingDesign.HullId, StartingDesign.CoreId, {20000+PointDefence});
        if (!Fitted) { return Fail(TEXT("The escort fixture could not equip point defense: ") + FString(UTF8_TO_TCHAR(Fitted.Message.c_str())), Session); }
        for (const int32 Id : {Clients[0], Clients[1], Hosts[0]})
        {
            auto* Ship = const_cast<FPaxCampaignShip*>(Campaign.FindShip(Id));
            if (!Ship || Ship->BattleId || Ship->TransitTicks) { return Fail(TEXT("Escort fixture ship is already busy"), Session); }
            // Tests arrange a small live encounter. No escort order is injected: the client sends it through RPC.
            Ship->SystemId = SystemId;
            Ship->DestinationSystemId = 0;
            Ship->OrderKind = EPaxCampaignOrderKind::None;
            Ship->NavigationPlanetId = Ship->AttackTargetShipId = 0;
            Ship->NavigationTargetX = Ship->NavigationTargetY = 0;
            Ship->bNavigationArrived = Ship->bSiegeOrder = false;
            Ship->DefensePlanetId = 0;
            if (Id != Hosts[0])
            {
                Ship->DesignId = Id == Clients[0] ? Fitted.EntityId : StartingDesign.Id;
                Ship->DesignRevision = Id == Clients[0] ? Fitted.Revision : StartingDesign.Revision;
                const auto& Design = *Campaign.FindDesign(Ship->DesignId, Ship->DesignRevision);
                Ship->Hull = Ship->MaxHull = Campaign.GetDesignHull(Design);
                Ship->Shield = Ship->MaxShield = Campaign.GetDesignShield(Design);
            }
        }
        Session->SetAutoPauseMaskForTesting(0);
        Session->SetAuthorityPause(false);
        Session->AdvanceForTesting(FPaxCampaign::TickSeconds / Session->GetSpeedFactor());
        Session->SetAuthorityPause(true);
        if (!ReadEscortOrder(Campaign))
        { return Fail(TEXT("The controlled encounter did not create a live assignable escort"), Session); }

        for (const int32 Id : {Clients[0], Clients[1]})
        {
            auto& Ship = *const_cast<FPaxCampaignShip*>(Campaign.FindShip(Id));
            Ship.BattleX = Ship.LocalX = Id == Clients[0] ? 800 : 0;
            Ship.BattleY = Ship.LocalY = 0;
            if (!Fixture.DoTactic(1, Id, EPaxCampaignTactic::Hold))
            { return Fail(TEXT("The escort fixture could not hold the initial positions"), Session); }
        }
        if (!Campaign.ValidateState() || !Session->IsPaused())
        { return Fail(TEXT("Escort fixture is not a valid paused battle"), Session); }
        Session->SetAuthorityPause(true);
        EscortGeneration = Session->GetPresentationGeneration();
        if (!Mark(TEXT("escort_ready"), TEXT("Live combat, client-owned point defence and a distinct own ship"), Session)) { return false; }
        Next(EscortReady); return true;
    }

    bool HostEscortTick(UPaxCampaignSubsystem* Session, const FPaxCampaign& Campaign, uint64 Hash)
    {
        const auto* Escort = Campaign.FindShip(EscortOrder.ShipId);
        const auto* Protected = Campaign.FindShip(EscortOrder.TargetShipId);
        if (!Session->IsPaused() || !Escort || !Protected || Escort->BattleId != EscortOrder.DefinitionId)
        { return Fail(TEXT("The escort encounter lost its paused command context"), Session); }
        switch (Stage)
        {
        case EscortReady:
            if (Escort->EscortTargetShipId != Protected->Id) { return true; }
            if (Campaign.GetEscortProtectionPercent(*Escort,*Protected) != 25)
            { return Fail(TEXT("The live escort RPC did not establish point-defense coverage"), Session); }
            if (!Mark(TEXT("escort_assigned"), TEXT("Authority received individual escort RPC"), Session)) { return false; }
            Next(EscortAssigned); return true;
        case EscortAssigned:
            if (!PeerAtHash(TEXT("escort_assigned"), Hash)) { return true; }
            if (!Session->SaveSlot(3) || !Session->LoadSlot(3) || Campaign.StateHash() != Hash
                || Session->GetPresentationGeneration() <= EscortGeneration || !Session->IsPaused())
            { return Fail(TEXT("The exact paused escort did not survive Save/Load"), Session); }
            if (!Mark(TEXT("escort_restored"), TEXT("Host restored the active escort in a newer generation"), Session)) { return false; }
            Next(EscortRestored); return true;
        case EscortRestored:
            if (Escort->EscortTargetShipId != 0) { return true; }
            if (!Escort->bManualBattleMove || Escort->MoveTargetX != EscortMoveX || Escort->MoveTargetY != EscortMoveY)
            { return Fail(TEXT("Replacing escort did not apply the new single-ship movement"), Session); }
            if (!Mark(TEXT("escort_overridden"), TEXT("Client movement replaced only the escort order"), Session)) { return false; }
            Next(EscortOverridden); return true;
        case EscortOverridden:
            if (!PeerAtHash(TEXT("escort_cease_rejected"), Hash)) { return true; }
            return ResumeForDisconnect(Session);
        }
        return Fail(TEXT("Invalid host escort stage"), Session);
    }

    bool ClientEscortTick(UPaxCampaignSubsystem* Session, const FPaxCampaign& Campaign, uint64 Hash)
    {
        // The host briefly resumes to create the encounter. That snapshot can
        // arrive before the paused fixture matching its ready receipt.
        if (Stage == EscortReady && (!PeerAtHash(TEXT("escort_ready"), Hash) || !Session->IsPaused())) { return true; }
        if (!Session->IsPaused()) { return Fail(TEXT("The client escort context is not paused"), Session); }
        switch (Stage)
        {
        case EscortReady:
            if (!ReadEscortOrder(Campaign)) { return Fail(TEXT("Client does not see the actual escort fixture"), Session); }
            EscortGeneration = Session->GetPresentationGeneration();
            if (!Mark(TEXT("escort_ready"), TEXT("Client sees the matching live escort fixture"), Session)
                || !Session->SubmitCommand(EscortOrder))
            { return Fail(TEXT("Client escort did not reach real RPC submission"), Session); }
            Next(EscortAssigned); return true;
        case EscortAssigned:
            if (!PeerAtHash(TEXT("escort_assigned"), Hash) || Session->IsCommandPending()) { return true; }
            if (!Mark(TEXT("escort_assigned"), TEXT("Client received active escort and matching hash from host"), Session)) { return false; }
            Next(EscortRestored); return true;
        case EscortRestored:
        {
            if (!PeerAtHash(TEXT("escort_restored"), Hash) || Session->GetPresentationGeneration() <= EscortGeneration) { return true; }
            if (!Mark(TEXT("escort_restored"), TEXT("Connected client holds the restored escort in a newer generation"), Session)) { return false; }
            FPaxCampaignCommand Move;
            Move.Kind = EPaxCampaignCommandKind::BattleMove;
            Move.EmpireId = 1;
            Move.ShipId = EscortOrder.ShipId;
            Move.X = EscortMoveX; Move.Y = EscortMoveY;
            if (!Campaign.CanCommand(Move) || !Session->SubmitCommand(Move))
            { return Fail(TEXT("Individual movement override did not reach real RPC submission"), Session); }
            Next(EscortOverridden); return true;
        }
        case EscortOverridden:
        {
            if (!PeerAtHash(TEXT("escort_overridden"), Hash) || Session->IsCommandPending()) { return true; }
            if (!Mark(TEXT("escort_overridden"), TEXT("The matching snapshot clears escort after the new single-ship order"), Session)) { return false; }
            FPaxCampaignCommand Cease;
            Cease.Kind = EPaxCampaignCommandKind::CeasePlanetAssault;
            Cease.EmpireId = 1; Cease.ShipId = EscortOrder.ShipId; Cease.PlanetId = OwnedPlanet(Campaign, 0);
            Rejection.Empty(); bExpectRejection = true;
            if (!Session->SubmitCommand(Cease)) { return Fail(TEXT("Cease did not reach real RPC submission"), Session); }
            Next(EscortCeaseRejected); return true;
        }
        case EscortCeaseRejected:
            if (Rejection.IsEmpty()) { return true; }
            bExpectRejection = false;
            if (!Rejection.Contains(TEXT("keinen Angriff aus")) || !PeerAtHash(TEXT("escort_overridden"), Hash))
            { return Fail(TEXT("Cease did not return the authority's unchanged no-assault state: ") + Rejection, Session); }
            if (!Mark(TEXT("escort_cease_rejected"), Rejection, Session)) { return false; }
            Next(ClientWaitDisconnect); return true;
        }
        return Fail(TEXT("Invalid client escort stage"), Session);
    }

    bool HostSalvageTick(UPaxCampaignSubsystem* Session, const FPaxCampaign& Campaign, uint64 Hash, uint64 Tick)
    {
        const auto* Ship = Campaign.FindShip(SalvageOrder.ShipId);
        if (!Ship || Ship->Hull <= 0) { return Fail(TEXT("Client salvage ship was lost"), Session); }
        switch (Stage)
        {
        case SalvageTravel:
            if (Ship->TransitTicks <= 0 || Ship->DestinationSystemId != SalvageOrder.DestinationSystemId) { return true; }
            Session->SetAutoPauseMaskForTesting(0);
            if (bFreeTravel)
            {
                if (!Session->IsPaused() || !FreeTravelMatches(Campaign, true))
                { return Fail(TEXT("The grouped RPC did not put both zero-fuel ships into transit"), Session); }
                const uint64 Generation = Session->GetPresentationGeneration();
                if (!Mark(TEXT("free_travel_departed"), TEXT("The client sent both ships on a direct voyage with zero fuel"), Session)) { return false; }
                // This is an exact roundtrip for the requested profile, not an interactive save migration.
                if (!Session->SaveSlot(4) || !Session->LoadSlot(4) || Campaign.StateHash() != Hash
                    || Session->GetPresentationGeneration() <= Generation || !Session->IsPaused() || !FreeTravelMatches(Campaign, true))
                { return Fail(TEXT("The identical paused zero-fuel voyage did not restore in a newer generation"), Session); }
                if (!Mark(TEXT("free_travel_loaded"), TEXT("Host reloaded both ships in flight"), Session)) { return false; }
                Next(FreeTravelRestored); return true;
            }
            Session->SetAuthorityPause(false);
            Next(SalvageArrival); return true;
        case FreeTravelRestored:
            if (!Session->IsPaused() || !FreeTravelMatches(Campaign, true))
            { return Fail(TEXT("The restored direct voyage moved before client acknowledgement"), Session); }
            if (!PeerAtHash(TEXT("free_travel_loaded"), Hash)) { return true; }
            Session->SetAuthorityPause(false);
            Next(SalvageArrival); return true;
        case SalvageArrival:
            if (Ship->TransitTicks > 0 || Ship->SystemId != SalvageOrder.DestinationSystemId) { return true; }
            if (bFreeTravel)
            {
                bool bWaiting = false;
                for (const int32 Id : DirectVoyage.ShipIds)
                {
                    const auto* Member = Campaign.FindShip(Id);
                    if (!Member || Member->Hull <= 0 || Member->Fuel != 0)
                    { return Fail(TEXT("A ship was lost or changed fuel on its direct voyage"), Session); }
                    bWaiting |= Member->TransitTicks > 0;
                }
                if (bWaiting) { return true; }
                if (!FreeTravelMatches(Campaign, false))
                { return Fail(TEXT("The direct group did not arrive together at the selected system"), Session); }
            }
            Session->SetAuthorityPause(true);
            if (bFreeTravel && !Mark(TEXT("free_travel_arrived"), TEXT("Both zero-fuel ships arrived"), Session)) { return false; }
            BeforeSalvage = Campaign.FindEmpire(1)->Stock;
            if (!Campaign.CanCommand(SalvageOrder)) { return Fail(TEXT("Arrived client ship cannot claim the salvage site"), Session); }
            if (!Mark(TEXT("salvage_arrived"), TEXT("Remote Navigate RPC delivered its ship to the salvage site"), Session)) { return false; }
            Next(SalvageClaim); return true;
        case SalvageClaim:
            if (!PeerAtHash(TEXT("salvage_claimed"), Hash)) { return true; }
            if (!SalvagePaidOnce(Campaign)) { return Fail(TEXT("Authority did not apply exactly one material reward"), Session); }
            SalvageHash = Hash; SalvageTick = Tick;
            if (!Mark(TEXT("salvage_claimed"), TEXT("Host confirms the client account received one material reward"), Session)) { return false; }
            Next(SalvageRetry); return true;
        case SalvageRetry:
            if (!Session->IsPaused() || Hash != SalvageHash || Tick != SalvageTick)
            { return Fail(TEXT("Duplicate salvage changed paused authority state"), Session); }
            if (!PeerAtHash(TEXT("salvage_rejected"), Hash)) { return true; }
            if (!Session->SaveSlot(2) || !Session->LoadSlot(2) || Campaign.StateHash() != Hash)
            { return Fail(TEXT("Save/Load failed to preserve the salvage reward and claim"), Session); }
            if (!Mark(TEXT("salvage_restored"), TEXT("The saved claim and reward restored to the exact authority hash"), Session)) { return false; }
            Next(SalvageRestore); return true;
        case SalvageRestore:
            if (!PeerAtHash(TEXT("salvage_restored"), Hash)) { return true; }
            return bEscort ? PrepareEscort(Session, Campaign) : ResumeForDisconnect(Session);
        }
        return Fail(TEXT("Invalid host salvage stage"), Session);
    }

    bool ClientSalvageTick(UPaxCampaignSubsystem* Session, const FPaxCampaign& Campaign, uint64 Hash, uint64 Tick)
    {
        switch (Stage)
        {
        case SalvageArrival:
        {
            if (!Session->GetLastError().IsEmpty()) { return Fail(TEXT("Salvage voyage RPC was refused: ") + Session->GetLastError(), Session); }
            if (bFreeTravel && !bFreeTravelLoadSeen)
            {
                if (!PeerAtHash(TEXT("free_travel_loaded"), Hash) || !Session->IsPaused()
                    || Session->GetPresentationGeneration() <= FreeTravelGeneration) { return true; }
                if (!FreeTravelMatches(Campaign, true))
                { return Fail(TEXT("Client did not receive the restored direct group in flight"), Session); }
                if (!Mark(TEXT("free_travel_loaded"), TEXT("Client holds the restored group in the new generation"), Session)) { return false; }
                bFreeTravelLoadSeen = true;
                return true;
            }
            if (!PeerAtHash(TEXT("salvage_arrived"), Hash) || !Session->IsPaused()) { return true; }
            if (bFreeTravel)
            {
                if (!PeerAtHash(TEXT("free_travel_arrived"), Hash) || !FreeTravelMatches(Campaign, false))
                { return Fail(TEXT("Client received no matching zero-fuel group arrival"), Session); }
                if (!Mark(TEXT("free_travel_arrived"), TEXT("Client matches both zero-fuel arrivals"), Session)) { return false; }
            }
            BeforeSalvage = Campaign.FindEmpire(1)->Stock;
            SalvageHash = Hash;
            if (!Campaign.CanCommand(SalvageOrder) || !Session->SubmitCommand(SalvageOrder))
            { return Fail(TEXT("An eligible client salvage order did not reach RPC submission"), Session); }
            Next(SalvageClaim); return true;
        }
        case SalvageClaim:
            if (Session->IsCommandPending()) { return true; }
            if (!Session->GetLastError().IsEmpty()) { return Fail(TEXT("Salvage RPC was refused: ") + Session->GetLastError(), Session); }
            if (Hash == SalvageHash) { return true; }
            if (!SalvagePaidOnce(Campaign)) { return Fail(TEXT("Client snapshot does not show the single material reward"), Session); }
            if (!Mark(TEXT("salvage_claimed"), TEXT("Client receives one reward and the claimed site"), Session)) { return false; }
            SalvageHash = Hash; SalvageTick = Tick;
            Next(SalvageTravel); return true;
        case SalvageTravel:
            if (!PeerAtHash(TEXT("salvage_claimed"), Hash)) { return true; }
            Rejection.Empty(); bExpectRejection = true;
            if (!Session->SubmitCommand(SalvageOrder)) { return Fail(TEXT("Duplicate did not reach real RPC submission"), Session); }
            Next(SalvageRetry); return true;
        case SalvageRetry:
            if (Rejection.IsEmpty()) { return true; }
            bExpectRejection = false;
            if (Hash != SalvageHash || Tick != SalvageTick || !Rejection.Contains(TEXT("bereits geborgen")))
            { return Fail(TEXT("Duplicate salvage did not return the expected authority rejection: ") + Rejection, Session); }
            BeforeLoadReplaced = ReplacedCount;
            if (!Mark(TEXT("salvage_rejected"), Rejection, Session)) { return false; }
            Next(SalvageRestore); return true;
        case SalvageRestore:
            if (!PeerAtHash(TEXT("salvage_restored"), Hash) || ReplacedCount <= BeforeLoadReplaced) { return true; }
            if (!SalvagePaidOnce(Campaign) || Hash != SalvageHash || Tick != SalvageTick || !Session->IsPaused())
            { return Fail(TEXT("Client did not restore the exact paused salvage claim and stock"), Session); }
            if (!Mark(TEXT("salvage_restored"), TEXT("Client receives the saved reward in a new generation and retains the exact authority hash"), Session)) { return false; }
            Next(bEscort ? EscortReady : ClientWaitDisconnect); return true;
        }
        return Fail(TEXT("Invalid client salvage stage"), Session);
    }

    bool HostLoadTerminal(UPaxCampaignSubsystem* Session)
    {
        const FString Destination = Output / TEXT("Saves/slot-2.paxsave");
        auto& Files = IFileManager::Get();
        if (Files.FileExists(*Destination) || Files.Copy(*Destination, *TerminalSave, false) != COPY_OK || !Session->LoadSlot(2))
        { return Fail(TEXT("Could not load the supplied terminal campaign in isolated Slot 2: ") + Session->GetLastError(), Session); }
        const auto& Campaign = *Session->GetCampaign();
        if (Session->GetOutcome() != EPaxCampaignOutcome::Victory || Campaign.GetOutcome(1) != EPaxCampaignOutcome::Defeat
            || !Session->IsPaused() || !Campaign.FindEmpire(1) || !Campaign.FindEmpire(1)->bAI)
        { return Fail(TEXT("Host did not load an immutable AI defeat/owner victory"), Session); }
        TerminalHash = Campaign.StateHash();
        TerminalTick = Campaign.GetState().Tick;
        Session->SetAuthorityPause(false);
        Session->AdvanceForTesting(1.);
        const auto Late = MakeTerminalChallenge(Campaign);
        if (!Campaign.CanCommand(Late) || Session->SubmitCommand(Late) || !Session->GetLastError().Contains(TEXT("Kampagne ist beendet"))
            || !Session->IsPaused() || Campaign.GetState().Tick != TerminalTick || Campaign.StateHash() != TerminalHash)
        { return Fail(TEXT("Terminal host accepted time or an otherwise valid command"), Session); }
        if (!Mark(TEXT("terminal_loaded"), TEXT("Host loaded Victory; explicit unpause, clock advance and a valid local order left the same tick and hash"), Session)) { return false; }
        Next(HostWaitTerminalRejection);
        return true;
    }

    bool HostVerifyTerminal(UPaxCampaignSubsystem* Session, uint64 Tick, uint64 Hash)
    {
        if (!Session->IsPaused() || Session->GetOutcome() != EPaxCampaignOutcome::Victory || Tick != TerminalTick || Hash != TerminalHash)
        { return Fail(TEXT("Terminal host state changed while the remote command was in flight"), Session); }
        FString Json;
        uint64 PeerTick = 0;
        if (!PeerAtHash(TEXT("terminal_rejected"), Hash, &Json)) { return true; }
        if (!QuotedUInt(Json, TEXT("tick"), PeerTick) || PeerTick != Tick
            || !Json.Contains(TEXT("\"campaignOutcome\":\"Defeat\"")))
        { return Fail(TEXT("Client did not share the terminal tick/outcome of the authoritative snapshot"), Session); }
        if (!Mark(TEXT("terminal_verified"), TEXT("Host and client had the same terminal hash after remote RPC rejection"), Session)) { return false; }
        if (!Session->LoadSlot(1) || !Session->IsPaused() || Session->HasEnded()
            || Session->GetCampaign()->StateHash() != FrozenHash || Session->GetCampaign()->GetState().Tick != FrozenTick)
        { return Fail(TEXT("Could not restore the ongoing paused campaign before the disconnect probe"), Session); }
        if (!Mark(TEXT("terminal_restored"), TEXT("Host restored the original ongoing campaign in a new network generation"), Session)) { return false; }
        Next(HostWaitRestoredCampaign);
        return true;
    }

    bool ClientProbeTerminal(UWorld* World, UPaxCampaignSubsystem* Session, uint64 Tick, uint64 Hash)
    {
        FString Json;
        uint64 PeerTick = 0;
        if (!PeerAtHash(TEXT("terminal_loaded"), Hash, &Json) || ReplacedCount <= BeforeLoadReplaced) { return true; }
        if (Session->GetOutcome() != EPaxCampaignOutcome::Defeat || !Session->IsPaused()
            || !QuotedUInt(Json, TEXT("tick"), PeerTick) || PeerTick != Tick || !Session->GetLastError().IsEmpty())
        { return Fail(TEXT("Client did not receive the paused Defeat snapshot at the exact host tick"), Session); }
        auto* PC = Cast<APaxGalaxyPlayerController>(World->GetFirstPlayerController());
        if (!PC || !PC->IsLocalController() || World->GetNetMode() != NM_Client)
        { return Fail(TEXT("Terminal rejection probe requires the real remote controller"), Session); }
        TerminalHash = Hash;
        TerminalTick = Tick;
        BeforeLoadReplaced = ReplacedCount;
        if (!Mark(TEXT("terminal_defeat"), TEXT("Client derives Defeat from the real terminal network snapshot"), Session)) { return false; }
        Rejection.Empty();
        bExpectRejection = true;
        PC->SendCampaignCommand(MakeTerminalChallenge(*Session->GetCampaign()));
        Next(ClientWaitTerminalRejection);
        return true;
    }

    bool HostTick(UWorld* World, UPaxCampaignSubsystem* Session)
    {
        const FPaxCampaign& Campaign = *Session->GetCampaign();
        const uint64 Hash = Campaign.StateHash(), Tick = Campaign.GetState().Tick;
        if (Stage >= EscortReady) { return HostEscortTick(Session, Campaign, Hash); }
        if (Stage >= RouteQueued) { return HostRouteTick(Session, Campaign, Hash); }
        if (Stage >= SalvageTravel) { return HostSalvageTick(Session, Campaign, Hash, Tick); }
        FString Json;
        switch (Stage)
        {
        case 0:
        {
            if (World->GetNetMode() != NM_Standalone) { return Fail(TEXT("Host must start in a standalone game world; driver opens listen travel itself"), Session); }
            FPaxCampaignSetup Setup; Setup.Seed = 711869; Setup.SystemCount = 8;Setup.bExpandedCatalog=bExpanded;
            Setup.ColonyManagementVersion=bExpanded?1:0;
            Setup.CombatFeedbackVersion=bCombatFeedback?1:0;
            Setup.ResearchPacingVersion=bReleaseProfile?1:0;
            Setup.SalvageVersion=bSalvage?1:0;
            Setup.FleetRoutingVersion = bFleetRoutes ? 1 : 0;
            Setup.FreeTravelVersion = bFreeTravel ? 1 : 0;
            Setup.RangeTacticsVersion = bRangeTactics ? 1 : 0;
            Setup.EscortVersion = bEscort ? 1 : 0;
            if (bCurrentCampaign)
            {
                Setup.CombatBalanceVersion = 1;
                Setup.FrontierSectorVersion = 1;
                Setup.FreePortVersion = 1;
            }
            if (bEscort) { Setup.AstronomicalDaysPerSimSecondMillionths = FPaxCampaignSetup::CurrentAstronomicalDaysPerSimSecondMillionths; }
            if (bPhysical) {Setup.PhysicalWorldVersion=1;Setup.PlayerRace=*FPaxCampaignCatalog::RacePreset(2);}
            Session->SetSaveDirectoryForTesting(Output / TEXT("Saves"));
            if (!Session->HostCampaign(Setup)) { return Fail(TEXT("HostCampaign failed: ") + Session->GetLastError(), Session); }
            Next(1); return true;
        }
        case 1:
        {
            if (World->GetNetMode() != NM_ListenServer) { return true; }
            if (Session->GetPlayerEmpireId() != 0) { return Fail(TEXT("Listen host was not assigned Empire0"), Session); }
            if (bFreeTravel)
            {
                // Before the first peer connects, deplete the dormant legacy fuel field in the test fixture.
                for (auto& Ship : const_cast<FPaxCampaignState&>(Campaign.GetState()).Ships)
                    if (Ship.OwnerEmpireId == 1) { Ship.Fuel = 0; }
            }
            Session->SetMenuPaused(false); Session->SetUserPaused(true);
            FPaxCampaignCommand Design; Design.Kind = EPaxCampaignCommandKind::Design; Design.EmpireId = 1;
            Design.Name = "LAN.Host.Design"; Design.HullId = 2; Design.CoreId = 6; Design.ModuleIds = {1, 5};
            UseActualDesign(Campaign,0,Design);
            if (!Session->SubmitCommand(Design) || !NamedDesign(Campaign, "LAN.Host.Design", 0)) { return Fail(TEXT("Host-owned design/assigned-empire boundary failed"), Session); }
            FPaxCampaignCommand Build; Build.Kind = EPaxCampaignCommandKind::Building; Build.EmpireId = 1;
            Build.PlanetId = OwnedPlanet(Campaign, 0); Build.DefinitionId = TestBuilding();
            if (!Session->SubmitCommand(Build) || !BuildingJob(Campaign, 0, Build.PlanetId, TestBuilding())) { return Fail(TEXT("Host-owned building command failed"), Session); }
            if (!Mark(TEXT("ready"), TEXT("Listen server ready; actual URL=") + World->URL.ToString(), Session)) { return false; }
            Next(2); return true;
        }
        case 2:
            if (!RemotePlayer(World)) { return true; }
            if (!Campaign.FindEmpire(1) || Campaign.FindEmpire(1)->bAI) { return Fail(TEXT("Connected Empire1 remained AI-controlled"), Session); }
            if (!Mark(TEXT("connected"), TEXT("Remote owned controller assigned Empire1; baseline snapshot offered"), Session)) { return false; }
            Next(3); return true;
        case 3:
            if (!PeerAtHash(TEXT("connected"), Hash)) { return true; }
            BaselineTick = Tick;
            if (!Mark(TEXT("commands_ready"), TEXT("Initial client state hash exactly matches paused authority"), Session)) { return false; }
            Next(4); return true;
        case 4:
            if (!PeerAtHash(TEXT("owner_accepted"), Hash)) { return true; }
            if (!NamedDesign(Campaign, "LAN.Client.Design", 1) || !NamedDesign(Campaign, "LAN.Host.Design", 0)
                || !BuildingJob(Campaign, 1, OwnedPlanet(Campaign, 1), TestBuilding())
                || !BuildingJob(Campaign, 0, OwnedPlanet(Campaign, 0), TestBuilding())
                || !NavigationGroup(Campaign) || (bExpanded && !AnyAutoExplore(Campaign,1))
                || (bExpanded && (!Campaign.FindPlanet(OwnedPlanet(Campaign,1)) || Campaign.FindPlanet(OwnedPlanet(Campaign,1))->AutoBuildFocus!=2))
                || !Campaign.GetFleet(1,3) || Campaign.GetFleet(1,3)->DefensePlanetId!=OwnedPlanet(Campaign,1)) { return Fail(TEXT("Real client commands changed the wrong owner or did not create the expected jobs/design/fleet/defence/auto-build focus order"), Session); }
            BaselineHash = Hash;
            if (!Mark(TEXT("owner_verified"), TEXT("Both players own their commands; atomic planet-navigation group and forged Domain.EmpireId passed real RPC ownership"), Session)) { return false; }
            Next(5); return true;
        case 5:
            if (Hash != BaselineHash || Tick != BaselineTick) { return Fail(TEXT("Paused state mutated during foreign-command rejection phase"), Session); }
            if (!PeerAtHash(TEXT("foreign_rejected"), Hash)) { return true; }
            if (BuildingJob(Campaign, 1, OwnedPlanet(Campaign, 0), 2)) { return Fail(TEXT("Foreign planet accepted a remote building job"), Session); }
            if (!Mark(TEXT("foreign_verified"), TEXT("Second remote Building command rejected as NotOwner; authoritative complete state hash unchanged"), Session)) { return false; }
            Next(6); return true;
        case 6:
            bSawRunning |= !Session->IsPaused();
            if (!bSawRunning || !Session->IsPaused() || Tick < BaselineTick + 4) { return true; }
            FrozenHash = Hash; FrozenTick = Tick; StableSince = FPlatformTime::Seconds();
            if (!Mark(TEXT("pause_verified"), TEXT("Client resumed real authority clock and then paused it via Server RPC after >=4 ticks"), Session)) { return false; }
            Next(7); return true;
        case 7:
            if (!Session->IsPaused() || Tick != FrozenTick || Hash != FrozenHash) { return Fail(TEXT("Client pause did not freeze the authority state"), Session); }
            if (!PeerAtHash(TEXT("pause_synced"), Hash) || FPlatformTime::Seconds() - StableSince < 1.0) { return true; }
            if (!Session->SaveSlot(1) || !Session->LoadSlot(1) || Campaign.StateHash() != FrozenHash)
            { return Fail(TEXT("Isolated host Save/Load failed to preserve paused complete state: ") + Session->GetLastError(), Session); }
            if (!Mark(TEXT("resume_loaded"), TEXT("Host saved and loaded same seed/tick/hash while connected; client must observe a new generation"), Session)) { return false; }
            Next(8); return true;
        case 8:
            if (!PeerAtHash(TEXT("resume_loaded"), Hash)) { return true; }
            if (bFleetRoutes)
            {
                if (!PickFleetRoute(Campaign)) { return Fail(TEXT("No eligible round trip for the client fleet"), Session); }
                if (!Mark(TEXT("route_ready"), TEXT("Both peers have the same pre-route state"), Session)) { return false; }
                Next(RouteQueued); return true;
            }
            if (bSalvage) { return BeginSalvageTravel(Session, Campaign); }
            return TerminalSave.IsEmpty() ? ResumeForDisconnect(Session) : HostLoadTerminal(Session);
        case HostWaitTerminalRejection:
            return HostVerifyTerminal(Session, Tick, Hash);
        case HostWaitRestoredCampaign:
            if (!PeerAtHash(TEXT("terminal_restored"), Hash)) { return true; }
            return ResumeForDisconnect(Session);
        case 9:
            if (!Peer(TEXT("final"), Json) || !Json.Contains(TEXT("\"pass\":true")) || RemotePlayer(World)) { return true; }
            if (!Session->IsPaused() || !Session->GetNetworkStatus().Contains(TEXT("getrennt"))
                || !Campaign.FindEmpire(1) || !Campaign.FindEmpire(1)->bAI) { return Fail(TEXT("Disconnect did not pause host and return Empire1 to AI"), Session); }
            FrozenTick = Tick; FrozenHash = Hash; StableSince = FPlatformTime::Seconds();
            if (!Mark(TEXT("disconnected"), TEXT("Remote controller removed; authority paused and disconnected empire is AI"), Session)) { return false; }
            Next(10); return true;
        case 10:
            if (!Session->IsPaused() || Tick != FrozenTick || Hash != FrozenHash) { return Fail(TEXT("Disconnected host state continued advancing"), Session); }
            if (FPlatformTime::Seconds() - StableSince < 1.0) { return true; }
            return Finish(true, TEXT("Real localhost listen-server/client: identity, two-owner commands, foreign rejection, synchronized hashes, realtime resume, client pause, same-state Load generation and disconnect freeze passed"), Session);
        }
        return Fail(TEXT("Invalid host test stage"), Session);
    }
    bool ClientTick(UWorld* World, UPaxCampaignSubsystem* Session)
    {
        const FPaxCampaign& Campaign = *Session->GetCampaign();
        const uint64 Hash = Campaign.StateHash(), Tick = Campaign.GetState().Tick;
        if (Stage >= EscortReady) { return ClientEscortTick(Session, Campaign, Hash); }
        if (Stage >= RouteQueued) { return ClientRouteTick(World, Session, Campaign, Hash); }
        if (Stage >= SalvageTravel) { return ClientSalvageTick(Session, Campaign, Hash, Tick); }
        FString Json;
        switch (Stage)
        {
        case 0:
            if (!Peer(TEXT("ready"), Json)) { return true; }
            if (World->GetNetMode() != NM_Standalone) { return Fail(TEXT("Client must start standalone; driver exercises public JoinCampaign"), Session); }
            if (!Session->JoinCampaign(Address)) { return Fail(TEXT("JoinCampaign failed: ") + Session->GetLastError(), Session); }
            Next(1); return true;
        case 1:
            if (World->GetNetMode() != NM_Client || !Session->IsNetworkSynchronized() || !Session->HasActiveGame()) { return true; }
            if (Session->GetPlayerEmpireId() != 1) { return Fail(TEXT("Remote client was not assigned Empire1"), Session); }
            if (!Session->IsPaused() || !PeerAtHash(TEXT("connected"), Hash)) { return true; }
            BaselineTick = Tick;
            if (!Mark(TEXT("connected"), TEXT("Real NM_Client, Empire1 and exact paused initial authority hash"), Session)) { return false; }
            Next(2); return true;
        case 2:
        {
            if (!PeerAtHash(TEXT("commands_ready"), Hash)) { return true; }
            FPaxCampaignCommand Design; Design.Kind = EPaxCampaignCommandKind::Design; Design.EmpireId = 0;
            Design.Name = "LAN.Client.Design"; Design.HullId = 2; Design.CoreId = 6; Design.ModuleIds = {1, 5};
            UseActualDesign(Campaign,1,Design);
            if (!Session->SubmitCommand(Design)) { return Fail(TEXT("Client design submission failed"), Session); }
            Next(3); return true;
        }
        case 3:
        {
            if (!NamedDesign(Campaign, "LAN.Client.Design", 1)) { return true; }
            FPaxCampaignCommand Build; Build.Kind = EPaxCampaignCommandKind::Building; Build.EmpireId = 0;
            Build.PlanetId = OwnedPlanet(Campaign, 1); Build.DefinitionId = TestBuilding();
            if (!Session->SubmitCommand(Build)) { return Fail(TEXT("Client own-building submission failed"), Session); }
            Next(4); return true;
        }
        case 4:
        {
            if (!BuildingJob(Campaign, 1, OwnedPlanet(Campaign, 1), TestBuilding())) { return true; }
            if (!bGroupSent)
            {
                FPaxCampaignCommand Group;
                Group.Kind = EPaxCampaignCommandKind::Navigate; Group.EmpireId = 0;
                Group.ShipIds = OwnedShips(Campaign, 1); Group.PlanetId = OwnedPlanet(Campaign, 1);
                if (Group.ShipIds.size() < 2 || !Session->SubmitCommand(Group)) { return Fail(TEXT("Client group navigation submission failed"), Session); }
                bGroupSent = true; return true;
            }
            if (!NavigationGroup(Campaign)) { return true; }
            if(FeatureStage<10){if(!ExpandedFeatures(Session))return false;return true;}
            if (!Mark(TEXT("owner_accepted"), TEXT("RPC-created design, Building and an atomic selected-ship planet order belong to Empire1 despite forged Empire0 input"), Session)) { return false; }
            Next(5); return true;
        }
        case 5:
        {
            if (!PeerAtHash(TEXT("owner_verified"), Hash)) { return true; }
            BaselineHash = Hash; bExpectRejection = true; Rejection.Empty();
            FPaxCampaignCommand Foreign; Foreign.Kind = EPaxCampaignCommandKind::Building; Foreign.EmpireId = 0;
            Foreign.PlanetId = OwnedPlanet(Campaign, 0); Foreign.DefinitionId = bExpanded ? TestBuilding():2;
            if (!Mark(TEXT("foreign_sent"), FString::Printf(TEXT("Second Building RPC targets host-owned planet %d, definition2"), Foreign.PlanetId), Session)) { return false; }
            if (!Session->SubmitCommand(Foreign)) { return Fail(TEXT("Well-formed negative command did not reach RPC submission"), Session); }
            Next(6); return true;
        }
        case 6:
            if (Rejection.IsEmpty()) { return true; }
            bExpectRejection = false;
            if (!Rejection.Contains(TEXT("anderen Reich")) || Hash != BaselineHash) { return Fail(TEXT("Foreign command did not return expected NotOwner with unchanged synchronized state: ") + Rejection, Session); }
            if (!Mark(TEXT("foreign_build_rejected"), Rejection, Session)) { return false; }
            {
                FPaxCampaignCommand Mixed;
                Mixed.Kind = EPaxCampaignCommandKind::Navigate; Mixed.EmpireId = 0;
                Mixed.ShipIds = OwnedShips(Campaign, 1); Mixed.PlanetId = OwnedPlanet(Campaign, 1);
                const auto ForeignShips = OwnedShips(Campaign, 0);
                if (ForeignShips.empty()) { return Fail(TEXT("No opposing ship for negative group fixture"), Session); }
                Mixed.ShipIds.push_back(ForeignShips[0]);
                FPaxCampaignCommand Expected = Mixed; Expected.EmpireId = 1;
                if (Campaign.CanCommand(Expected).Error != EPaxCampaignError::NotOwner) { return Fail(TEXT("Negative group is not specifically a NotOwner case"), Session); }
                bExpectRejection = true; Rejection.Empty();
                if (!Session->SubmitCommand(Mixed)) { return Fail(TEXT("Well-formed mixed-owner group did not reach RPC submission"), Session); }
            }
            Next(12); return true;
        case 12:
            if (Rejection.IsEmpty()) { return true; }
            bExpectRejection = false;
            if (Hash != BaselineHash || !NavigationGroup(Campaign)) { return Fail(TEXT("Rejected mixed-owner group partially changed authoritative orders"), Session); }
            if (!Mark(TEXT("foreign_rejected"), TEXT("Foreign Building and mixed-owner selected fleet both rejected through RPC; complete hash and earlier orders unchanged"), Session)) { return false; }
            Next(7); return true;
        case 7:
            if (!PeerAtHash(TEXT("foreign_verified"), Hash)) { return true; }
            Session->SetUserPaused(false); Next(8); return true;
        case 8:
            if (Session->IsPaused() || Tick < BaselineTick + 4) { return true; }
            Session->SetUserPaused(true); Next(9); return true;
        case 9:
            if (!Session->IsPaused() || !PeerAtHash(TEXT("pause_verified"), Hash)) { return true; }
            BeforeLoadReplaced = ReplacedCount;
            if (!Mark(TEXT("pause_synced"), TEXT("Client exact hash matches paused host after real-time advancement"), Session)) { return false; }
            Next(10); return true;
        case 10:
            if (!PeerAtHash(TEXT("resume_loaded"), Hash) || ReplacedCount <= BeforeLoadReplaced) { return true; }
            if (!Session->IsPaused()) { return Fail(TEXT("Host load lost paused state on client"), Session); }
            if (!Mark(TEXT("resume_loaded"), TEXT("Same seed/tick/hash host Load triggered client OnCampaignReplaced via transport generation"), Session)) { return false; }
            BeforeLoadReplaced = ReplacedCount;
            Next(11); return true;
        case 11:
            if (bFleetRoutes && !bRouteProbeComplete)
            {
                if (!PeerAtHash(TEXT("route_ready"), Hash)) { return true; }
                if (!PickFleetRoute(Campaign) || !Session->SubmitCommand(RoutedVoyage))
                { return Fail(TEXT("Client could not send the multi-leg route"), Session); }
                Next(RouteQueued); return true;
            }
            if (bSalvage)
            {
                if (!PeerAtHash(TEXT("salvage_ready"), Hash)) { return true; }
                if (bRangeTactics && !bKeepRangeProbeComplete) { return ProbeKeepRange(Session, Campaign, Hash); }
                FPaxCampaignCommand Move;
                if (!PickSalvageRoute(Campaign, Move) || !Session->SubmitCommand(Move))
                { return Fail(TEXT("A client salvage voyage could not be sent"), Session); }
                if (bFreeTravel) { FreeTravelGeneration = Session->GetPresentationGeneration(); }
                Next(SalvageArrival); return true;
            }
            if (!TerminalSave.IsEmpty()) { return ClientProbeTerminal(World, Session, Tick, Hash); }
            Next(ClientWaitDisconnect); return true;
        case ClientWaitTerminalRejection:
            if (Rejection.IsEmpty()) { return true; }
            bExpectRejection = false;
            if (!Rejection.Contains(TEXT("Kampagne ist beendet")) || Tick != TerminalTick || Hash != TerminalHash
                || Session->GetOutcome() != EPaxCampaignOutcome::Defeat || !Session->IsPaused())
            { return Fail(TEXT("Terminal remote RPC was not rejected cleanly: ") + Rejection, Session); }
            if (!Mark(TEXT("terminal_rejected"), Rejection, Session)) { return false; }
            Next(ClientWaitRestoredCampaign); return true;
        case ClientWaitRestoredCampaign:
            if (!PeerAtHash(TEXT("terminal_restored"), Hash) || ReplacedCount <= BeforeLoadReplaced) { return true; }
            if (Session->HasEnded() || !Session->IsPaused())
            { return Fail(TEXT("Client did not return to the ongoing paused campaign after terminal test"), Session); }
            if (!Mark(TEXT("terminal_restored"), TEXT("Client observes the original outcome and replaced campaign generation again"), Session)) { return false; }
            Next(ClientWaitDisconnect); return true;
        case ClientWaitDisconnect:
            if (!Peer(TEXT("disconnect_ready"), Json)) { return true; }
            return Finish(true, TEXT("Client verified owned RPC mutations, NotOwner RPC response, matching authoritative snapshots, client pause/resume, and Load-generation replacement; exiting to test host disconnect"), Session);
        }
        return Fail(TEXT("Invalid client test stage"), Session);
    }
    bool Tick(float)
    {
        if (bFinished) { return false; }
        UPaxCampaignSubsystem* Session = BoundSession.Get();
        if (FPlatformTime::Seconds() - Started > Timeout)
        { return Fail(FString::Printf(TEXT("Timeout %.0fs in stage%d (stage age %.1fs)"), Timeout, Stage, FPlatformTime::Seconds() - PhaseStarted), Session); }
        FString PeerFinal;
        if (Peer(TEXT("final"), PeerFinal) && PeerFinal.Contains(TEXT("\"pass\":false"))) { return Fail(TEXT("Peer reported failure: ") + PeerFinal, Session); }
        UWorld* World = nullptr;
        if (GEngine)
        {
            for (const FWorldContext& Context : GEngine->GetWorldContexts())
            {
                if (Context.WorldType == EWorldType::Game && Context.World() && Context.World()->HasBegunPlay()
                    && Context.World()->GetGameInstance() && Context.World()->GetFirstPlayerController()) { World = Context.World(); break; }
            }
        }
        if (!World) { return true; } // Travel temporarily removes the playable World.
        Session = World->GetGameInstance()->GetSubsystem<UPaxCampaignSubsystem>();
        if (!Session) { return Fail(TEXT("Playable game world has no campaign subsystem"), nullptr); }
        Bind(Session);
        const APaxGalaxyPlayerController* PC = Cast<APaxGalaxyPlayerController>(World->GetFirstPlayerController());
        if (!PC || !PC->IsLocalController() || !PC->IsCampaignMode()) { return Fail(TEXT("Requires a local campaign PlayerController in a real game world"), Session); }
        if (Stage > 1 && !Session->IsNetworkSynchronized()) { return Fail(TEXT("Synchronization/connection lost: ") + Session->GetNetworkStatus(), Session); }
        if (bReleaseProfile && Stage > 0 && Session->HasActiveGame() && Session->IsNetworkSynchronized())
        {
            const auto& Setup=Session->GetCampaign()->GetState().Setup;
            if (Setup.PhysicalWorldVersion!=1 || Setup.CombatFeedbackVersion!=1 || Setup.ResearchPacingVersion!=1
                || Setup.SalvageVersion!=(bSalvage?1:0) || Setup.FleetRoutingVersion!=(bFleetRoutes?1:0)
                || Setup.FreeTravelVersion!=(bFreeTravel?1:0) || Setup.RangeTacticsVersion!=(bRangeTactics?1:0)
                || Setup.EscortVersion!=(bEscort?1:0)
                || (bCurrentCampaign && (Setup.CombatBalanceVersion != 1 || Setup.FrontierSectorVersion != 1 || Setup.FreePortVersion != 1)))
            { return Fail(TEXT("The synchronized campaign does not use the requested release profile"), Session); }
        }
        return Role == ERole::Host ? HostTick(World, Session) : ClientTick(World, Session);
    }
};
TUniquePtr<FDriver> Driver;
}

void StartPaxCampaignLanTest()
{
    FString Role;
    if (!FParse::Value(FCommandLine::Get(), TEXT("PaxLanTest="), Role)) { return; }
    if (Driver) { return; }
    FString Output;
    if ((!Role.Equals(TEXT("Host"), ESearchCase::IgnoreCase) && !Role.Equals(TEXT("Client"), ESearchCase::IgnoreCase))
        || !FParse::Value(FCommandLine::Get(), TEXT("PaxLanTestOutput="), Output)
        || Output.IsEmpty() || FPaths::IsRelative(Output))
    {
        UE_LOG(LogTemp, Error, TEXT("PaxLanTest requires Host/Client and explicit absolute PaxLanTestOutput directory"));
        FPlatformMisc::RequestExitWithStatus(false, 1); return;
    }
    const bool bPhysical=FParse::Param(FCommandLine::Get(),TEXT("PaxLanTestPhysical"));
    const bool bCombatFeedback=FParse::Param(FCommandLine::Get(),TEXT("PaxLanTestCombatFeedback"));
    const bool bReleaseProfile=FParse::Param(FCommandLine::Get(),TEXT("PaxLanTestReleaseProfile"));
    const bool bSalvage=FParse::Param(FCommandLine::Get(),TEXT("PaxLanTestSalvage"));
    const bool bFleetRoutes=FParse::Param(FCommandLine::Get(),TEXT("PaxLanTestFleetRoutes"));
    const bool bFreeTravel=FParse::Param(FCommandLine::Get(),TEXT("PaxLanTestFreeTravel"));
    const bool bRangeTactics=FParse::Param(FCommandLine::Get(),TEXT("PaxLanTestRangeTactics"));
    const bool bEscort=FParse::Param(FCommandLine::Get(),TEXT("PaxLanTestEscort"));
    const bool bCurrentCampaign = FParse::Param(FCommandLine::Get(), TEXT("PaxLanTestCurrentCampaign"));
    if (bCurrentCampaign && !bEscort)
    {
        UE_LOG(LogTemp, Error, TEXT("PaxLanTestCurrentCampaign requires PaxLanTestEscort"));
        FPlatformMisc::RequestExitWithStatus(false, 1); return;
    }
    if (bEscort && !bRangeTactics)
    {
        UE_LOG(LogTemp, Error, TEXT("PaxLanTestEscort requires PaxLanTestRangeTactics"));
        FPlatformMisc::RequestExitWithStatus(false, 1); return;
    }
    if (bReleaseProfile && (!bPhysical || !bCombatFeedback))
    {
        UE_LOG(LogTemp, Error, TEXT("PaxLanTestReleaseProfile requires PaxLanTestPhysical and PaxLanTestCombatFeedback"));
        FPlatformMisc::RequestExitWithStatus(false, 1); return;
    }
    FString TerminalSave;
    if ((bSalvage && !bReleaseProfile) || ((bFleetRoutes || bFreeTravel) && !bSalvage) || (bFleetRoutes && bFreeTravel))
    {
        UE_LOG(LogTemp, Error, TEXT("PaxLanTestFleetRoutes and PaxLanTestFreeTravel are exclusive and require PaxLanTestSalvage and PaxLanTestReleaseProfile"));
        FPlatformMisc::RequestExitWithStatus(false, 1); return;
    }
    if (bRangeTactics && !bFreeTravel)
    {
        UE_LOG(LogTemp, Error, TEXT("PaxLanTestRangeTactics requires PaxLanTestFreeTravel and its salvage release profile"));
        FPlatformMisc::RequestExitWithStatus(false, 1); return;
    }
    if (FParse::Value(FCommandLine::Get(), TEXT("PaxLanTestTerminalSave="), TerminalSave))
    {
        FPaths::NormalizeFilename(TerminalSave);
        const int64 Size = IFileManager::Get().FileSize(*TerminalSave);
        if (UE_BUILD_SHIPPING || !bReleaseProfile || bSalvage || FPaths::IsRelative(TerminalSave)
            || FPaths::GetCleanFilename(TerminalSave) != TEXT("slot-1.paxsave") || Size < 41 || Size > 2 * 1024 * 1024 + 1024)
        {
            UE_LOG(LogTemp, Error, TEXT("PaxLanTest terminal replay requires a Development build, release profile and an existing absolute slot-1.paxsave"));
            FPlatformMisc::RequestExitWithStatus(false, 1); return;
        }
    }
    FPaths::NormalizeDirectoryName(Output);
    if (Output.Len() < 4 || !IFileManager::Get().MakeDirectory(*Output, true))
    {
        UE_LOG(LogTemp, Error, TEXT("PaxLanTest cannot create output directory")); FPlatformMisc::RequestExitWithStatus(false, 1); return;
    }
    Driver = MakeUnique<FDriver>(); Driver->Output = Output;
    Driver->TerminalSave = MoveTemp(TerminalSave);
    Driver->bPhysical=bPhysical;
    Driver->bCombatFeedback=bCombatFeedback;
    Driver->bReleaseProfile=bReleaseProfile;
    Driver->bSalvage=bSalvage;
    Driver->bFleetRoutes=bFleetRoutes;
    Driver->bFreeTravel=bFreeTravel;
    Driver->bRangeTactics=bRangeTactics;
    Driver->bEscort=bEscort;
    Driver->bCurrentCampaign = bCurrentCampaign;
    Driver->bExpanded=Driver->bPhysical||FParse::Param(FCommandLine::Get(),TEXT("PaxLanTestExpanded"));
    Driver->Role = Role.Equals(TEXT("Host"), ESearchCase::IgnoreCase) ? ERole::Host : ERole::Client;
    FParse::Value(FCommandLine::Get(), TEXT("PaxLanTestAddress="), Driver->Address);
    float Seconds = 240.f; FParse::Value(FCommandLine::Get(), TEXT("PaxLanTestTimeout="), Seconds);
    Driver->Timeout = FMath::IsFinite(Seconds) ? FMath::Clamp(double(Seconds), 30., 600.) : 240.;
    Driver->Started = Driver->PhaseStarted = FPlatformTime::Seconds();
    if (IFileManager::Get().FileExists(*Driver->Path(Driver->RoleName(), TEXT("final")))
        || IFileManager::Get().FileExists(*Driver->Path(Driver->RoleName(), Driver->Role == ERole::Host ? TEXT("ready") : TEXT("connected"))))
    {
        UE_LOG(LogTemp, Error, TEXT("PaxLanTest refuses stale evidence; use a NEW output directory per pair"));
        Driver.Reset(); FPlatformMisc::RequestExitWithStatus(false, 1); return;
    }
    UE_LOG(LogTemp, Display, TEXT("PaxLanTest opt-in role=%s timeout=%.0f output=%s address=%s"), Driver->RoleName(), Driver->Timeout, *Driver->Output, *Driver->Address);
    Driver->TickHandle = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateRaw(Driver.Get(), &FDriver::Tick));
}

void StopPaxCampaignLanTest()
{
    if (!Driver) { return; }
    if (Driver->TickHandle.IsValid()) { FTSTicker::GetCoreTicker().RemoveTicker(Driver->TickHandle); }
    Driver->Unbind(); Driver.Reset();
}

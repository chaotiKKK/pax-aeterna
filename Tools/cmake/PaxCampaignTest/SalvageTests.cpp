#include "FPaxCampaign.h"

#include <algorithm>
#include <iostream>
#include <stdexcept>

#define CHECK(Value) do { if (!(Value)) throw std::runtime_error(#Value); } while (false)

namespace
{
FPaxCampaign NewGame(int32_t Seed=42,int32_t SystemCount=8,int32_t Race=2)
{
    FPaxCampaignSetup Setup;
    Setup.Seed=Seed;
    Setup.SystemCount=SystemCount;
    Setup.PlayerRace=*FPaxCampaignCatalog::RacePreset(Race);
    Setup.bExpandedCatalog=true;
    Setup.PhysicalWorldVersion=1;
    Setup.CombatFeedbackVersion=1;
    Setup.ResearchPacingVersion=1;
    Setup.SalvageVersion=1;
    FPaxCampaign Game;
    const auto Created=Game.NewGame(Setup);
    if(!Created)throw std::runtime_error(std::to_string(Seed)+"/"+std::to_string(SystemCount)+"/"+std::to_string(Race)+": "+Created.Message);
    CHECK(Game.SetEmpireAI(1,false));
    return Game;
}

FPaxCampaignCommand Salvage(int32_t EmpireId,int32_t ShipId,int32_t SystemId,EPaxSalvageChoice Choice)
{
    FPaxCampaignCommand Command;
    Command.Kind=EPaxCampaignCommandKind::Salvage;
    Command.EmpireId=EmpireId;
    Command.ShipId=ShipId;
    Command.DestinationSystemId=SystemId;
    Command.DefinitionId=static_cast<int32_t>(Choice);
    return Command;
}

void CheckOpeningSites()
{
    for (int32_t Seed : {-73,0,42,127,2026})
    for (int32_t Count : {8,16,32})
    for (int32_t Race : {2,3,4})
    {
        auto Game=NewGame(Seed,Count,Race);
        for (int32_t Side : {0,1})
        {
            const auto Sites=Game.GetVisibleSalvageSites(Side);
            CHECK(Sites.size()==1 && Sites.front().ClaimedByEmpireId==-1);
            const int32_t Site=Sites.front().SystemId;
            const int32_t Home=Side==0?1:Count;
            const auto Neighbors=Game.GetNeighborSystemIds(Home);
            const bool HasNeutralNeighbor=std::any_of(Neighbors.begin(),Neighbors.end(),[Count](int32_t Id){return Id!=1 && Id!=Count;});
            if(HasNeutralNeighbor)
                CHECK(Site!=1 && Site!=Count && Game.IsNeighborSystem(Home,Site));
            else
                CHECK(Site==Home);
            const bool Reachable=std::any_of(Game.GetState().Ships.begin(),Game.GetState().Ships.end(),[&](const auto& Ship)
            {
                return Ship.OwnerEmpireId==Side && Game.CanMove(Side,Ship.Id,Site).Ok();
            });
            CHECK(Site==Home || Reachable);
        }
        CHECK(Game.GetVisibleSalvageSites(-1).empty());
        CHECK(Game.GetVisibleSalvageSites(2).empty());
    }
}

void CheckMaterialClaim()
{
    auto Game=NewGame();
    const auto Site=Game.GetVisibleSalvageSites(0).front().SystemId;
    const auto Command=Salvage(0,1,Site,EPaxSalvageChoice::Materials);
    const auto StartHash=Game.StateHash();
    CHECK(!Game.CanCommand(Command));
    CHECK(!Game.ApplyCommand(Command));
    CHECK(Game.StateHash()==StartHash);
    CHECK(Game.DoMove(0,1,Site));
    CHECK(!Game.ApplyCommand(Command));
    Game.AdvanceTicks(Game.FindShip(1)->TransitTicks);
    CHECK(Game.FindShip(1)->SystemId==Site);

    const auto Stock=Game.FindEmpire(0)->Stock;
    const auto Before=Game.StateHash();
    auto Invalid=Command;
    Invalid.DefinitionId=-1;
    CHECK(!Game.CanCommand(Invalid));
    CHECK(!Game.ApplyCommand(Invalid));
    Invalid=Command;
    Invalid.ShipIds={1,2};
    CHECK(!Game.CanCommand(Invalid));
    CHECK(!Game.ApplyCommand(Invalid));
    Invalid=Command;
    Invalid.ShipId=3;
    CHECK(!Game.CanCommand(Invalid));
    CHECK(!Game.ApplyCommand(Invalid));
    CHECK(Game.CanCommand(Command));
    CHECK(Game.StateHash()==Before);
    CHECK(Game.ApplyCommand(Command));
    const auto Reward=FPaxCampaign::SalvageMaterialsReward;
    const auto Claimed=Game.FindEmpire(0)->Stock;
    CHECK(Claimed.Energy==Stock.Energy+Reward.Energy);
    CHECK(Claimed.Alloys==Stock.Alloys+Reward.Alloys);
    CHECK(Claimed.Influence==Stock.Influence+Reward.Influence);
    CHECK(Claimed.Research==Stock.Research);
    CHECK(Game.GetSalvageResearchTicksRemaining(0)==0);
    CHECK(Game.GetVisibleSalvageSites(0).front().ClaimedByEmpireId==0);

    FPaxCampaign Restored;
    const auto Bytes=Game.Serialize();
    CHECK(Bytes.at(8)==FPaxCampaign::CombatTelemetryFormatVersion);
    CHECK(FPaxCampaign::Deserialize(Bytes,Restored));
    CHECK(Restored.Serialize()==Bytes);
    const auto ClaimedHash=Restored.StateHash();
    CHECK(!Restored.ApplyCommand(Command));
    CHECK(!Restored.ApplyCommand(Salvage(1,3,Site,EPaxSalvageChoice::Research)));
    CHECK(Restored.StateHash()==ClaimedHash);

    auto& InvalidSite=const_cast<FPaxCampaignState&>(Game.GetState()).SalvageSites.front();
    InvalidSite.ClaimedTick=Game.GetState().Tick+1;
    CHECK(FPaxCampaign::Deserialize(Game.Serialize(),Restored).Error==EPaxCampaignError::CorruptData);
    CHECK(Restored.StateHash()==ClaimedHash);
}

void CheckResearchClaim()
{
    auto Game=NewGame();
    const auto Site=Game.GetVisibleSalvageSites(0).front().SystemId;
    CHECK(Game.DoMove(0,1,Site));
    Game.AdvanceTicks(Game.FindShip(1)->TransitTicks);
    const auto Command=Salvage(0,1,Site,EPaxSalvageChoice::Research);
    const auto Rate=Game.GetResearchRateFPPerMinute(0);
    const auto RivalRate=Game.GetResearchRateFPPerMinute(1);
    const auto Stock=Game.FindEmpire(0)->Stock;
    CHECK(Game.ApplyCommand(Command));
    CHECK(Game.FindEmpire(0)->Stock.Research==Stock.Research);
    CHECK(Game.FindEmpire(0)->Stock.Alloys==Stock.Alloys);
    CHECK(Game.FindEmpire(0)->Stock.Energy==Stock.Energy);
    CHECK(Game.GetSalvageResearchTicksRemaining(0)==FPaxCampaign::SalvageResearchDurationTicks);
    CHECK(Game.GetResearchRateFPPerMinute(0)==Rate+FPaxCampaign::SalvageResearchRateBonus);
    CHECK(Game.GetResearchRateFPPerMinute(1)==RivalRate);

    const auto* Project=FPaxResearchCatalog::TechByKey("ind_bergbau_1");
    CHECK(Project && Game.DoResearch(0,Project->Id));
    Game.AdvanceTicks(5);
    CHECK(Game.GetResearchWork(0,Project->Id)==5*((Rate+FPaxCampaign::SalvageResearchRateBonus)*2/5));

    FPaxCampaign Restored;
    CHECK(FPaxCampaign::Deserialize(Game.Serialize(),Restored));
    const auto Ticks=Game.GetSalvageResearchTicksRemaining(0);
    CHECK(Ticks==FPaxCampaign::SalvageResearchDurationTicks-5);
    Game.AdvanceTicks(Ticks-1);
    Restored.AdvanceTicks(Ticks-1);
    CHECK(Game.GetSalvageResearchTicksRemaining(0)==1);
    CHECK(Game.StateHash()==Restored.StateHash());
    const auto* Followup=FPaxResearchCatalog::TechByKey("ind_fertigung_1");
    CHECK(Followup && Game.DoResearch(0,Followup->Id));
    const int64_t EnhancedMinute=Rate+FPaxCampaign::SalvageResearchRateBonus;
    const int64_t BaseTick=Rate*2/5;
    const int64_t BoostedTick=EnhancedMinute*2/5;
    const int64_t Cost=Game.GetResearchCostFP(0,Followup->Id)*24000LL;
    CHECK(Game.GetResearchEtaTicks(0)==1+(Cost-BoostedTick+BaseTick-1)/BaseTick);
    Game.AdvanceTicks(1);
    CHECK(Game.GetResearchWork(0,Followup->Id)==BoostedTick);
    CHECK(Game.GetSalvageResearchTicksRemaining(0)==0);
    CHECK(Game.GetResearchRateFPPerMinute(0)==Rate);
    Game.AdvanceTicks(1);
    CHECK(Game.GetResearchWork(0,Followup->Id)==BoostedTick+BaseTick);
    CHECK(!Game.ApplyCommand(Command));
}

void CheckRivalClaimAndDiscovery()
{
    bool Exercised=false;
    for(int32_t Seed=0;Seed<100&&!Exercised;++Seed)
    {
        auto Game=NewGame(Seed);
        const int32_t Site=Game.GetVisibleSalvageSites(0).front().SystemId;
        const int32_t RivalSite=Game.GetVisibleSalvageSites(1).front().SystemId;
        if(Site==RivalSite || !Game.CanMove(0,1,Site) || !Game.CanMove(1,3,RivalSite)
            || !Game.IsNeighborSystem(Site,RivalSite))
            continue;

        // A ceasefire isolates the claim race from the automatic combat rules.
        auto& State=const_cast<FPaxCampaignState&>(Game.GetState());
        State.Relations.front().Level=EPaxCampaignRelation::Contact;
        const auto RivalCommand=Salvage(1,3,Site,EPaxSalvageChoice::Research);
        CHECK(!Game.CanCommand(RivalCommand));
        CHECK(Game.DoMove(1,3,RivalSite));
        Game.AdvanceTicks(Game.FindShip(3)->TransitTicks);
        CHECK(Game.GetVisibleSalvageSites(1).size()==1);
        CHECK(Game.DoMove(1,3,Site));
        Game.AdvanceTicks(Game.FindShip(3)->TransitTicks);
        CHECK(Game.GetVisibleSalvageSites(1).size()==2);
        CHECK(Game.ApplyCommand(RivalCommand));
        CHECK(Game.GetSalvageResearchTicksRemaining(0)==0);
        CHECK(Game.GetSalvageResearchTicksRemaining(1)==FPaxCampaign::SalvageResearchDurationTicks);

        CHECK(Game.DoMove(0,1,Site));
        Game.AdvanceTicks(Game.FindShip(1)->TransitTicks);
        FPaxCampaign Restored;
        CHECK(FPaxCampaign::Deserialize(Game.Serialize(),Restored));
        const auto ClaimedHash=Restored.StateHash();
        CHECK(Restored.FindShip(1)->SystemId==Site && Restored.FindShip(3)->SystemId==Site);
        const auto LateCommand=Salvage(0,1,Site,EPaxSalvageChoice::Materials);
        CHECK(Restored.CanCommand(LateCommand).Error==EPaxCampaignError::Busy);
        CHECK(Restored.ApplyCommand(LateCommand).Error==EPaxCampaignError::Busy);
        CHECK(Restored.StateHash()==ClaimedHash);
        CHECK(Restored.GetVisibleSalvageSites(0).front().ClaimedByEmpireId==1);

        CHECK(Restored.DoMove(1,3,RivalSite));
        Restored.AdvanceTicks(Restored.FindShip(3)->TransitTicks);
        CHECK(Restored.GetVisibleSalvageSites(1).size()==2);
        const auto Before=Restored.GetSalvageResearchTicksRemaining(1);
        CHECK(Before>0 && Before<FPaxCampaign::SalvageResearchDurationTicks);
        CHECK(Restored.ApplyCommand(Salvage(1,3,RivalSite,EPaxSalvageChoice::Research)));
        CHECK(Restored.GetSalvageResearchTicksRemaining(1)==Before+FPaxCampaign::SalvageResearchDurationTicks);
        CHECK(FPaxCampaign::Deserialize(Restored.Serialize(),Game));
        CHECK(Game.StateHash()==Restored.StateHash());
        Exercised=true;
    }
    CHECK(Exercised);
}
}

int main()
{
    try
    {
        CheckOpeningSites();
        CheckMaterialClaim();
        CheckResearchClaim();
        CheckRivalClaimAndDiscovery();
        std::cout << "PASS local salvage availability, atomic claims, exact research and format 7\n";
        return 0;
    }
    catch(const std::exception& Error)
    {
        std::cerr << "FAIL local salvage: " << Error.what() << '\n';
        return 1;
    }
}

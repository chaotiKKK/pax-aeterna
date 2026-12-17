#include "FPaxCampaign.h"
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iostream>
#include <iterator>
#include <stdexcept>

#define CHECK(X) do { if(!(X))throw std::runtime_error(#X); } while(false)
namespace
{
const char* Keys[]={"terran","organisch","kristallin"};
std::string FixtureName(int Preset,int Style)
{return "preset"+std::to_string(Preset)+"-basis"+std::to_string(Style)+".paxcam";}
FPaxCampaignSetup LegacySetup(int Preset,int Style)
{
    FPaxCampaignSetup S;S.bExpandedCatalog=true;S.Seed=12345;S.SystemCount=8;S.VisualStyle=Style;S.GalaxyFogOfWarVersion=0;
    S.PlayerRace.PresetId=Preset;
    if(Preset==-1){S.PlayerRace.Name="Old custom";S.PlayerRace.TraitIds={7,2};}
    return S;
}
void LegacyFixtures()
{
    CHECK(FPaxCampaign::FormatVersion==3);
    for(int Preset:{0,1,-1})for(int Style=0;Style<3;++Style)
    {
        const auto Path=std::filesystem::path(PAX_RACE_FIXTURE_DIR)/FixtureName(Preset,Style);
        std::ifstream Stream(Path,std::ios::binary);CHECK(Stream.good());
        const std::vector<uint8_t> Bytes{std::istreambuf_iterator<char>(Stream),std::istreambuf_iterator<char>()};
        CHECK(Bytes.size()>28&&Bytes[8]==3);
        FPaxCampaign Loaded;const auto Result=FPaxCampaign::Deserialize(Bytes,Loaded);if(!Result)throw std::runtime_error("legacy fixture "+Path.string()+": "+Result.Message);CHECK(Result);CHECK(Loaded.ValidateState());
        CHECK(Loaded.Serialize()==Bytes); // Actual pre-fix format3 bytes, unchanged canonical encoding.
        CHECK(Loaded.GetState().Setup.PlayerRace.PresetId==Preset);
        CHECK(Loaded.FindEmpire(0)->Race.PresetId==Preset);
        CHECK(Loaded.GetEmpireRaceKey(0)==Keys[Style]);
        CHECK(Loaded.GetEmpireVisualStyle(0)==Style&&Loaded.GetEmpireVisualStyle(1)==(Style+1)%3);
        CHECK(Loaded.FindEmpire(0)->Race.Name==(Preset==0?"Concordia":Preset==1?"Korrath":"Old custom"));
        FPaxCampaign Other;CHECK(FPaxCampaign::Deserialize(Bytes,Other));
        Loaded.AdvanceTicks(31);for(int I=0;I<31;++I)Other.AdvanceTicks(1);CHECK(Loaded.StateHash()==Other.StateHash());
    }
}
void ThreeProfiles()
{
    CHECK(FPaxCampaignCatalog::Races().size()==2);
    const auto& Races=FPaxCampaignCatalog::ExpandedRaces();CHECK(Races.size()==3);
    for(int Style=0;Style<3;++Style)
    {
        const auto* Profile=FPaxCampaignCatalog::RacePreset(Style+2);CHECK(Profile);
        const auto* Source=FPaxResearchCatalog::RaceByKey(Keys[Style]);CHECK(Source);
        CHECK(Profile->Name==Source->Name&&Profile->TraitIds.empty());
        CHECK(Profile->PresetId==Races[Style].PresetId);
    }
    CHECK(FPaxCampaignCatalog::RacePreset(0)->Name=="Concordia");
    CHECK(FPaxCampaignCatalog::RacePreset(1)->Name=="Korrath");
    CHECK(!FPaxCampaignCatalog::RacePreset(-1)&&!FPaxCampaignCatalog::RacePreset(99));
}
void PresetsOwnRulesAndAppearance()
{
    for(int Style=0;Style<3;++Style)for(int ForgedStyle:{(Style+1)%3,99})
    {
        FPaxCampaignSetup S;S.bExpandedCatalog=true;S.VisualStyle=ForgedStyle;
        S.PlayerRace.PresetId=Style+2;S.PlayerRace.Name="forged name";S.PlayerRace.TraitIds={1,2};
        FPaxCampaign G;CHECK(G.NewGame(S));CHECK(G.ValidateState());
        CHECK(G.GetState().Setup.VisualStyle==Style&&G.GetEmpireVisualStyle(0)==Style);
        CHECK(G.GetEmpireRaceKey(0)==Keys[Style]);
        CHECK(G.FindEmpire(0)->Race.Name==FPaxResearchCatalog::RaceByKey(Keys[Style])->Name);
        CHECK(G.FindEmpire(0)->Race.TraitIds.empty());
        CHECK(G.FindEmpire(1)->Race.PresetId==2+(Style+1)%3);
        for(const auto& Empire:G.GetState().Empires)
        {
            const auto Key=G.GetEmpireRaceKey(Empire.Id);
            for(int TechId:Empire.CompletedTechIds)if(const auto* T=FPaxResearchCatalog::Tech(TechId))CHECK(T->RaceKey.empty()||T->RaceKey==Key);
            for(const auto& D:G.GetState().Designs)if(D.OwnerEmpireId==Empire.Id)
            {const auto* H=FPaxCampaignCatalog::Hull(D.HullId);CHECK(H&&H->RaceKey==Key);CHECK(G.CanDesign(Empire.Id,D.Name,D.HullId,D.CoreId,D.ModuleIds));}
        }
        FPaxCampaign Loaded;CHECK(FPaxCampaign::Deserialize(G.Serialize(),Loaded));CHECK(Loaded.StateHash()==G.StateHash());
    }
}
void CustomBasesAndInvalidActions()
{
    for(int Basis=0;Basis<3;++Basis)
    {
        auto S=LegacySetup(-1,Basis);S.PlayerRace.Name="My species";FPaxCampaign G;CHECK(G.NewGame(S));
        CHECK(G.GetEmpireRaceKey(0)==Keys[Basis]&&G.FindEmpire(0)->Race.Name=="My species");
        CHECK(G.FindEmpire(0)->Race.TraitIds==S.PlayerRace.TraitIds);CHECK(G.ValidateState());
        FPaxCampaign Loaded;CHECK(FPaxCampaign::Deserialize(G.Serialize(),Loaded));CHECK(Loaded.StateHash()==G.StateHash());
        const auto Before=G.StateHash();S.VisualStyle=9;CHECK(!G.NewGame(S));CHECK(G.StateHash()==Before);
        S.VisualStyle=Basis;S.PlayerRace.TraitIds={1,1};CHECK(!G.NewGame(S));CHECK(G.StateHash()==Before);
        S.PlayerRace.PresetId=99;CHECK(!G.NewGame(S));CHECK(G.StateHash()==Before);
    }
    FPaxCampaign Legacy;FPaxCampaignSetup S;S.PlayerRace.PresetId=2;CHECK(!Legacy.NewGame(S));
}
void NewPresetStateRejectsContradictoryBasis()
{
    FPaxCampaign G;FPaxCampaignSetup S;S.bExpandedCatalog=true;S.PlayerRace.PresetId=4;CHECK(G.NewGame(S));
    FPaxCampaign Victim=G;const auto Before=Victim.StateHash();
    auto& State=const_cast<FPaxCampaignState&>(G.GetState());State.Empires[0].VisualStyle=0;
    CHECK(!G.ValidateState());
    CHECK(!FPaxCampaign::Deserialize(G.Serialize(),Victim));CHECK(Victim.StateHash()==Before);
}
void SensorRadiusIsSharedAndContextual()
{
    FPaxCampaign G;auto S=LegacySetup(0,0);CHECK(G.NewGame(S));CHECK(G.SetEmpireAI(1,false));
    const int Base=G.GetShipSensorRange(1);CHECK(Base>=400&&Base<=24000);CHECK(G.GetShipSensorRange(99999)==0);
    auto& State=const_cast<FPaxCampaignState&>(G.GetState());
    State.Systems[0].NebulaDensity=100;G.InvalidateDerivedStats();CHECK(G.GetShipSensorRange(1)<Base);
    State.Systems[0].NebulaDensity=0;G.InvalidateDerivedStats();CHECK(G.GetShipSensorRange(1)==Base);
    State.Ships[0].Hull=0;CHECK(G.GetShipSensorRange(1)==0);
}
}
int main(int argc,char** argv)
{
    if(argc==2&&std::string(argv[1])=="--capture-legacy")
    {
        std::filesystem::create_directories(PAX_RACE_FIXTURE_DIR);
        for(int Preset:{0,1,-1})for(int Style=0;Style<3;++Style)
        {
            FPaxCampaign G;CHECK(G.NewGame(LegacySetup(Preset,Style)));CHECK(G.SetEmpireAI(1,false));G.AdvanceTicks(17);
            const auto Bytes=G.Serialize();const auto Path=std::filesystem::path(PAX_RACE_FIXTURE_DIR)/FixtureName(Preset,Style);
            if(std::filesystem::exists(Path))throw std::runtime_error("Refusing fixture overwrite");
            std::ofstream Out(Path,std::ios::binary);Out.write(reinterpret_cast<const char*>(Bytes.data()),Bytes.size());CHECK(Out.good());
            std::cout<<Path.filename()<<" "<<Bytes.size()<<" hash="<<G.StateHash()<<'\n';
        }
        return 0;
    }
    int Failures=0;
    for(const auto& Test:std::vector<std::pair<const char*,std::function<void()>>>{
        {"actual old format3 preset/custom fixtures",LegacyFixtures},{"three source racial profiles",ThreeProfiles},
        {"race owns style starter gates and AI",PresetsOwnRulesAndAppearance},{"all custom bases and atomic invalid setup",CustomBasesAndInvalidActions},
        {"contradictory new race state rejected",NewPresetStateRejectsContradictoryBasis},{"shared contextual sensor radius",SensorRadiusIsSharedAndContextual}})
        try{Test.second();std::cout<<"PASS "<<Test.first<<'\n';}catch(const std::exception& E){++Failures;std::cerr<<"FAIL "<<Test.first<<": "<<E.what()<<'\n';}
    return Failures?1:0;
}

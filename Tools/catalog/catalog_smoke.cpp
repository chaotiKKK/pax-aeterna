#include "FPaxResearchCatalog.h"
#include <iostream>
#include <map>
#include <string>

int main()
{
    std::string Error;
    if (!FPaxResearchCatalog::Validate(&Error)) { std::cerr << Error << '\n'; return 1; }
    if (FPaxResearchCatalog::Technologies().size()!=270 || FPaxResearchCatalog::Buildings().size()!=147 ||
        FPaxResearchCatalog::Hulls().size()!=57 || FPaxResearchCatalog::Stats().size()!=198 ||
        FPaxResearchCatalog::Categories().size()!=10 || FPaxResearchCatalog::Lines().size()!=43 ||
        FPaxResearchCatalog::WeaponFamilies().size()!=9 || FPaxResearchCatalog::Modules().size()!=16 ||
        FPaxResearchCatalog::Races().size()!=3) return 2;
    const auto* Reactor = FPaxResearchCatalog::TechByKey("energie_reaktor_1");
    const auto* Singularity = FPaxResearchCatalog::TechByKey("energie_reaktor_7");
    if (!Reactor || Reactor->CostFP!=35 || FPaxResearchCatalog::Tech(Reactor->Id)!=Reactor || !Singularity ||
        Singularity->Name!="Singularit\303\244tsreaktor" || FPaxResearchCatalog::Tech(1) ||
        FPaxResearchCatalog::Building(1) || FPaxResearchCatalog::Hull(1) || FPaxResearchCatalog::StatByKey("unknown")) return 3;
    int64_t TotalCost=0;
    size_t EdgeCount=0, RootCount=0;
    const auto Order = FPaxResearchCatalog::TopologicalTechIds();
    std::map<int32_t,size_t> OrderIndex;
    for (size_t Index=0;Index<Order.size();++Index) OrderIndex[Order[Index]]=Index;
    for (const auto& Tech : FPaxResearchCatalog::Technologies())
    {
        TotalCost+=Tech.CostFP; EdgeCount+=Tech.Prerequisites.size();
        if (Tech.Prerequisites.empty()) ++RootCount;
        for (const auto Parent : Tech.Prerequisites)
            if (OrderIndex.at(Parent)>=OrderIndex.at(Tech.Id)) return 4;
    }
    if (Order.size()!=270 || TotalCost!=478900 || EdgeCount!=284 || RootCount!=35) return 5;
    const auto* Organic=FPaxResearchCatalog::RaceByKey("organisch");
    const auto* Bomber=FPaxResearchCatalog::ModuleByKey("mod_bomber");
    const auto* Hit=FPaxResearchCatalog::StatByKey("trefferchance");
    const auto* Crystal=FPaxResearchCatalog::HullByKey("sh_kri_urkristall");
    if (!Organic || Organic->BalanceDeviationPermille!=-140 || !Bomber || Bomber->Slots!=2 || Bomber->Cost!=195 ||
        !Hit || !Hit->bHasClampMaximum || Hit->ClampMaximum!=100 || !Crystal || Crystal->ModuleSlots!=42 ||
        FPaxResearchCatalog::SourceIdOrder("research").front()!=Reactor->Id ||
        FPaxResearchCatalog::ModulePolicy().CostGrowthPermille!=1210) return 6;
    std::cout << "Catalog runtime PASS hash=" << FPaxResearchCatalog::CatalogHash()
              << " tech=270 buildings=147 hulls=57 stats=198 modules=16 races=3 edges=284 roots=35 totalFP=478900\n";
    return 0;
}

namespace
{
template<typename T> const T* FindId(const std::vector<T>& Values, int32_t Id)
{
    const auto Found = std::lower_bound(Values.begin(), Values.end(), Id,
        [](const T& Value, int32_t Other) { return Value.Id < Other; });
    return Found != Values.end() && Found->Id == Id ? &*Found : nullptr;
}
template<typename T> const T* FindKey(const std::vector<T>& Values, const std::string& Key)
{
    const auto Found = std::find_if(Values.begin(), Values.end(),
        [&Key](const T& Value) { return Value.Key == Key; });
    return Found != Values.end() ? &*Found : nullptr;
}
template<typename T> bool ValidRegistry(const std::vector<T>& Values, int32_t First, int32_t Last)
{
    std::set<std::string> Keys;
    int32_t Previous = First - 1;
    for (const auto& Value : Values)
    {
        if (Value.Id <= Previous || Value.Id < First || Value.Id > Last ||
            Value.Key.empty() || !Keys.insert(Value.Key).second) return false;
        Previous = Value.Id;
    }
    return true;
}
bool ValidStats(const std::vector<FPaxResearchStatValue>& Values)
{
    std::set<int32_t> Used;
    for (const auto& Value : Values)
    {
        const auto* Stat = FPaxResearchCatalog::Stat(Value.StatId);
        if (!Stat || !Used.insert(Value.StatId).second) return false;
        if (Stat->Kind == EPaxResearchStatKind::Flag && Value.Value != 0 && Value.Value != 1) return false;
    }
    return true;
}
}

const FPaxResearchTechDefinition* FPaxResearchCatalog::Tech(int32_t Id) { return FindId(Technologies(), Id); }
const FPaxResearchTechDefinition* FPaxResearchCatalog::TechByKey(const std::string& Key) { return FindKey(Technologies(), Key); }
const FPaxResearchBuildingDefinition* FPaxResearchCatalog::Building(int32_t Id) { return FindId(Buildings(), Id); }
const FPaxResearchBuildingDefinition* FPaxResearchCatalog::BuildingByKey(const std::string& Key) { return FindKey(Buildings(), Key); }
const FPaxResearchHullDefinition* FPaxResearchCatalog::Hull(int32_t Id) { return FindId(Hulls(), Id); }
const FPaxResearchHullDefinition* FPaxResearchCatalog::HullByKey(const std::string& Key) { return FindKey(Hulls(), Key); }
const FPaxResearchStatDefinition* FPaxResearchCatalog::Stat(int32_t Id) { return FindId(Stats(), Id); }
const FPaxResearchStatDefinition* FPaxResearchCatalog::StatByKey(const std::string& Key) { return FindKey(Stats(), Key); }
const FPaxResearchModuleDefinition* FPaxResearchCatalog::Module(int32_t Id) { return FindId(Modules(), Id); }
const FPaxResearchModuleDefinition* FPaxResearchCatalog::ModuleByKey(const std::string& Key) { return FindKey(Modules(), Key); }
const FPaxResearchRaceDefinition* FPaxResearchCatalog::Race(int32_t Id) { return FindId(Races(), Id); }
const FPaxResearchRaceDefinition* FPaxResearchCatalog::RaceByKey(const std::string& Key) { return FindKey(Races(), Key); }

std::vector<int32_t> FPaxResearchCatalog::TopologicalTechIds()
{
    std::map<int32_t, int32_t> Incoming;
    std::map<int32_t, std::vector<int32_t>> Children;
    for (const auto& Value : Technologies()) Incoming[Value.Id] = static_cast<int32_t>(Value.Prerequisites.size());
    for (const auto& Value : Technologies())
        for (const auto Parent : Value.Prerequisites) Children[Parent].push_back(Value.Id);
    std::set<int32_t> Ready;
    for (const auto& Pair : Incoming) if (Pair.second == 0) Ready.insert(Pair.first);
    std::vector<int32_t> Result;
    while (!Ready.empty())
    {
        const auto Id = *Ready.begin(); Ready.erase(Ready.begin()); Result.push_back(Id);
        for (const auto Child : Children[Id]) if (--Incoming[Child] == 0) Ready.insert(Child);
    }
    return Result;
}

bool FPaxResearchCatalog::Validate(std::string* Error)
{
    const auto Fail = [Error](const char* Message) { if (Error) *Error = Message; return false; };
    if (!ValidRegistry(Technologies(),1000,1999) || !ValidRegistry(Buildings(),2000,2999) ||
        !ValidRegistry(Hulls(),3000,3999) || !ValidRegistry(Stats(),4000,4999) ||
        !ValidRegistry(Categories(),5000,5999) || !ValidRegistry(Lines(),6000,6999) ||
        !ValidRegistry(WeaponFamilies(),7000,7999) || !ValidRegistry(Modules(),15000,15999) ||
        !ValidRegistry(Races(),16000,16099)) return Fail("Invalid or unsorted catalogue ID registry");
    if (Technologies().empty() || Buildings().empty() || Hulls().empty() || Stats().empty()) return Fail("Empty catalogue");
    for (const auto& Value : Stats())
    {
        if (Value.Name.empty() || (Value.Kind != EPaxResearchStatKind::Absolute &&
            Value.Kind != EPaxResearchStatKind::Percent && Value.Kind != EPaxResearchStatKind::Flag) ||
            (Value.AcrossLines != EPaxResearchAggregation::Maximum && Value.AcrossLines != EPaxResearchAggregation::Sum) ||
            (Value.Kind == EPaxResearchStatKind::Flag && Value.AcrossLines != EPaxResearchAggregation::Maximum) ||
            (Value.bHasClampMaximum && (Value.Kind != EPaxResearchStatKind::Percent || Value.ClampMaximum < 0)))
            return Fail("Invalid stat metadata");
    }
    for (const auto& Value : Lines())
        if (Value.Name.empty() || !FindId(Categories(),Value.CategoryId) ||
            (!Value.RaceKey.empty() && !RaceByKey(Value.RaceKey))) return Fail("Invalid line category/race");
    std::set<std::pair<int32_t,int32_t>> LineTiers;
    for (const auto& Value : Technologies())
    {
        const auto* Line = FindId(Lines(), Value.LineId);
        if (!Line || Line->CategoryId != Value.CategoryId || Line->RaceKey != Value.RaceKey || Value.Name.empty() || Value.Description.empty() ||
            Value.Tier < 1 || Value.Tier > 10 || Value.CostFP <= 0 || !ValidStats(Value.Stats) ||
            !LineTiers.insert({Value.LineId,Value.Tier}).second) return Fail("Invalid technology definition");
        std::set<int32_t> Parents;
        for (const auto Id : Value.Prerequisites)
        {
            const auto* Parent = Tech(Id);
            if (Id == Value.Id || !Parent || !Parents.insert(Id).second ||
                (!Parent->RaceKey.empty() && Parent->RaceKey != Value.RaceKey)) return Fail("Invalid or foreign-race technology dependency");
        }
        const FPaxResearchTechDefinition* Previous = nullptr;
        for (const auto& Candidate : Technologies())
            if (Candidate.LineId == Value.LineId && Candidate.Tier < Value.Tier &&
                (!Previous || Previous->Tier < Candidate.Tier)) Previous = &Candidate;
        if (Previous && Parents.count(Previous->Id) == 0) return Fail("Missing implicit line predecessor");
    }
    if (TopologicalTechIds().size() != Technologies().size()) return Fail("Technology dependency cycle");
    for (const auto& Value : Buildings())
        if (Value.Name.empty() || Value.Description.empty() || !Tech(Value.RequiredTechId) ||
            Value.Tier < 1 || Value.Tier > 7 || Value.Cost <= 0 || Value.Upkeep < 0 || !ValidStats(Value.Stats) ||
            (!Value.RaceKey.empty() && !RaceByKey(Value.RaceKey)) ||
            (Value.Scope != EPaxResearchBuildingScope::Planet && Value.Scope != EPaxResearchBuildingScope::Orbital &&
             Value.Scope != EPaxResearchBuildingScope::System)) return Fail("Invalid building definition");
    for (const auto& Value : Hulls())
        if (Value.Name.empty() || Value.Description.empty() || Value.Role.empty() || !Tech(Value.RequiredTechId) ||
            Value.Tier < 1 || Value.Tier > 10 || Value.ModuleSlots < 0 || Value.ModuleSlots > 64 ||
            Value.Cost < 0 || Value.Speed < 0 || Value.Mass < 0 || !RaceByKey(Value.RaceKey) ||
            std::find(Roles().begin(),Roles().end(),Value.Role)==Roles().end()) return Fail("Invalid hull definition");
    for (const auto& Value : WeaponFamilies())
        if (!Stat(Value.DamageStatId) || Value.Profile.empty() || Value.DamageFactorPermille <= 0 || Value.Range <= 0)
            return Fail("Invalid weapon family budget");
    if (Roles().empty()) return Fail("Missing original roles");
    for (const auto& Value : Modules())
        if (Value.Name.empty() || Value.Description.empty() || Value.Family.empty() ||
            (Value.Kind != "waffe" && Value.Kind != "schild" && Value.Kind != "modul") ||
            (Value.Kind == "waffe" && !FindKey(WeaponFamilies(),Value.Family)) ||
            Value.Slots < 1 || Value.Slots > 8 || Value.Cost < 1 || Value.Mass < 1 || Value.Mass > 8)
            return Fail("Invalid module definition");
    for (const auto& Value : Races())
    {
        const auto* Line = FindId(Lines(),Value.ResearchLineId);
        if (Value.Name.empty() || Value.ShortName.empty() || Value.Description.empty() || Value.Profile.empty() ||
            Value.BalanceReason.empty() || !Line || Line->RaceKey != Value.Key || !ValidStats(Value.Stats))
            return Fail("Invalid race definition");
    }
    const auto& Policy = ModulePolicy();
    if (Policy.CostGrowthPermille <= 0 || Policy.UpkeepPermille <= 0 || Policy.DamagePerCreditPermille <= 0 ||
        Policy.RangeWeightPermille <= 0 || Policy.MassWeightPermille <= 0) return Fail("Invalid module price policy");
    const auto& Racial = RacialBudget();
    if (Racial.ReferenceTier < 1 || Racial.ReferenceTier > 10 || Racial.ReferenceSlots < 1 || Racial.ReferenceSlots > 64 ||
        Racial.ReferenceWeaponSlotPermille < 1 || Racial.ReferenceWeaponSlotPermille > 1000 ||
        Racial.ReferenceHitPercent < 1 || Racial.ReferenceHitPercent > 100 || Racial.SlackPermille <= 0 ||
        Racial.PathWeightPermille <= 0 || Racial.TtkTolerancePermille <= 0 || Racial.Targets.size() != Races().size())
        return Fail("Invalid racial budget");
    std::set<std::string> TargetRaces;
    for (const auto& Value : Racial.Targets)
        if (!RaceByKey(Value.RaceKey) || Value.TargetRounds <= 0 || !TargetRaces.insert(Value.RaceKey).second)
            return Fail("Invalid racial TTK target");
    for (const std::string Kind : {"research","buildings","ships","modules"})
    {
        const auto& Order = SourceIdOrder(Kind);
        const size_t Expected = Kind=="research" ? Technologies().size() : Kind=="buildings" ? Buildings().size() : Kind=="ships" ? Hulls().size() : Modules().size();
        std::set<int32_t> Used;
        if (Order.size() != Expected) return Fail("Original ID order size mismatch");
        for (const auto Id : Order)
            if (!Used.insert(Id).second || (Kind=="research" && !Tech(Id)) || (Kind=="buildings" && !Building(Id)) ||
                (Kind=="ships" && !Hull(Id)) || (Kind=="modules" && !Module(Id))) return Fail("Invalid original ID order mapping");
    }
    const auto& Budget = CombatBudget();
    if (Budget.Version < 0 || Budget.TtkRounds <= 0 || Budget.WeaponSlotPermille <= 0 || Budget.WeaponSlotPermille > 1000 ||
        Budget.BaseHitPercent <= 0 || Budget.BaseHitPercent > 100 || Budget.ArmourConstant <= 0 || Budget.ShieldHullPermille <= 0 ||
        Budget.ShieldRegenerationPercent < 0 || Budget.DotRounds <= 0 || Budget.RangeBands <= 0 ||
        Budget.UnlimitedRange < Budget.RangeBands || Budget.DamageByTier.size() != 10) return Fail("Invalid combat budget");
    int32_t PreviousDamage = 0;
    for (const auto Damage : Budget.DamageByTier)
    {
        if (Damage <= PreviousDamage) return Fail("Invalid damage ladder");
        PreviousDamage = Damage;
    }
    const std::string Hash = CatalogHash();
    if (Hash.size() != 64 || Hash.find_first_not_of("0123456789abcdef") != std::string::npos) return Fail("Invalid catalogue hash");
    if (Error) Error->clear();
    return true;
}

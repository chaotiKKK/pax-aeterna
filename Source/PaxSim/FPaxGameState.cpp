#include "FPaxGameState.h"

const FSimBuildingType* FPaxGameState::FindBuildingType(int32_t TypeId)
{
    return GetBuildingType(TypeId);
}

const FSimBuildingType* FPaxGameState::GetBuildingType(int32_t TypeId)
{
    // Task 1 (M4): sechs Gebäude laut Design §2.2 (Id, Energie, Einfluss, Forschung).
    static const FSimBuildingType BuildingTypes[] =
    {
        { 1, 5, 1, 0 },   // Energieanlage
        { 2, 8, 2, 0 },   // Legierungswerk
        { 3, 3, 4, 0 },   // Handelsstation
        { 4, 4, 3, 2 },   // Forschungslabor
        { 5, 6, 2, 1 },   // Werft
        { 6, 10, 5, 0 },  // Habitat
    };
    const std::size_t BuildingTypeCount = sizeof(BuildingTypes) / sizeof(BuildingTypes[0]);
    for (std::size_t Index = 0; Index < BuildingTypeCount; ++Index)
    {
        if (BuildingTypes[Index].Id == TypeId)
        {
            return &BuildingTypes[Index];
        }
    }
    return nullptr;
}

namespace
{
    // Task 3: Modul-Registry (Design §2.3).
    const FSimModule* FindModuleById(int32_t ModuleId)
    {
        static const FSimModule ModuleTable[] =
        {
            { 0, 0, 0, 0.0f, 0.0f, false }, // 0 = unbekannt
            { 1, 2, 2, 2.0f, 1.0f, false }, // 1 = Kinetik-Batterie: Energie 2, Band mittel
            { 2, 3, 1, 2.0f, 1.0f, false }, // 2 = Ionenlanze: Energie 3, Band nah
            { 3, 2, 3, 2.0f, 1.0f, false }, // 3 = Raketenbucht: Energie 2, Band weit
            { 4, 2, 0, 2.0f, 1.0f, true  }, // 4 = Schildemitter: Energie 2, regeneriert
            { 5, 2, 0, 1.0f, 2.0f, false }, // 5 = Panzerung: Energie 2, gegen Ionen
            { 6, 4, 0, 1.0f, 1.0f, false }, // 6 = Reaktorkern: Energie +4, belegt einen Platz
        };
        const std::size_t ModuleCount = sizeof(ModuleTable) / sizeof(ModuleTable[0]);
        for (std::size_t Index = 0; Index < ModuleCount; ++Index)
        {
            if (ModuleTable[Index].Id == ModuleId)
            {
                return &ModuleTable[Index];
            }
        }
        return nullptr;
    }

    // Task 3: Rumpfklassen-Registry (Design §2.3).
    const FSimHullClass* FindHullClassById(int32_t HullClassId)
    {
        static const FSimHullClass HullClassTable[] =
        {
            { 1, 0, 0, 260, 2.0f }, // Arche „Genesis"
            { 2, 2, 4, 150, 2.5f }, // Korvette „Lance"
            { 3, 4, 9, 780, 1.8f }, // Kreuzer „Bastion"
            { 4, 6, 16, 1500, 1.4f }, // Linienschiff „Vigil"
        };
        const std::size_t HullClassCount = sizeof(HullClassTable) / sizeof(HullClassTable[0]);
        for (std::size_t Index = 0; Index < HullClassCount; ++Index)
        {
            if (HullClassTable[Index].Id == HullClassId)
            {
                return &HullClassTable[Index];
            }
        }
        return nullptr;
    }

    // Task 4: prueft, ob eine Flotte ein Modul aus dem Task-3-Registry montiert (Design §2.3).
    bool FleetHasModule(const FSimFleet& Fleet, int32_t ModuleId)
    {
        for (int32_t MountedModuleId : Fleet.Modules)
        {
            if (MountedModuleId == ModuleId)
            {
                return true;
            }
        }
        return false;
    }

    // Task 7: minimaler LCG fuer deterministische Self-Play-Starts (an FGalaxyGenerator angelehnt).
    uint32_t NextSelfPlayRandom(uint32_t& State)
    {
        State = State * 1664525u + 1013904223u;
        return State;
    }
} // namespace

int32_t FPaxGameState::ComputeBuildingUpkeep(int32_t TypeId, int32_t Level) const
{
    const FSimBuildingType* BuildingType = FindBuildingType(TypeId);
    if (BuildingType == nullptr)
    {
        // Unbekannte Gebäude erzeugen keinen Unterhalt.
        return 0;
    }
    return (BuildingType->EnergyCost + BuildingType->InfluenceCost) * Level;
}

int32_t FPaxGameState::ComputeMaintenanceCost() const
{
    // Task 2: Unterhalt = Bevölkerungsunterhalt (Bestand) + Gebäudeunterhalt.
    int32_t TotalUpkeep = Population.Assigned * BaseUpkeepPerAssigned;
    for (const FSimBuilding& Building : Buildings)
    {
        TotalUpkeep += ComputeBuildingUpkeep(Building.TypeId, Building.Level);
    }
    return TotalUpkeep;
}

bool FPaxGameState::CanAfford(const FSimResourceStock& Stock) const
{
    // Energie ist die knappe Unterhaltsressource ("Energie hat Zähne").
    // Der Energievorrat muss den Unterhalt abdecken (Task 2: Energie 0 bei null
    // Unterhalt nicht ausreichend, Energie 10 ausreichend - siehe PaxSimTest).
    return Stock.Energy > ComputeMaintenanceCost();
}

void FPaxGameState::ApplyEnergyTeeth(int32_t TreasuryAfterTurn)
{
    // Task 2: "Energie hat Zähne" - bei negativer Kasse (Flottenangriff -25%) bis Kasse wieder positiv.
    EnergyToothAttackPenalty = (TreasuryAfterTurn < 0) ? 0.25f : 0.0f;
}

void FPaxGameState::EndCycle(int32_t PlayerFactionId)
{
    // Task 1 (M4): Zyklus (Design §2.1) – Einkommen, Unterhalt, Zähne, Forschung, KI, Sieg.
    FSimCycleReport Report;
    Report.Cycle = Cycle;
    Report.EnergyIncome = 10;
    Report.AlloyIncome = 4;
    Report.InfluenceIncome = 2;
    Report.ResearchIncome = 0;

    for (const FSimBuilding& Building : Buildings)
    {
        const FSimBuildingType* Type = GetBuildingType(Building.TypeId);
        if (Type == nullptr)
        {
            continue;
        }
        Report.EnergyIncome += Type->EnergyCost * Building.Level;
        if (Type->Id == 2) { Report.AlloyIncome += 3 * Building.Level; }      // Legierungswerk
        if (Type->Id == 3) { Report.InfluenceIncome += 2 * Building.Level; }  // Handelsstation
        Report.ResearchIncome += Type->ResearchCost * Building.Level;
    }

    Resources.Energy += Report.EnergyIncome;
    Resources.Alloys += Report.AlloyIncome;
    Resources.Influence += Report.InfluenceIncome;

    Report.Upkeep = ComputeMaintenanceCost();
    const int32_t TreasuryAfterTurn = Resources.Energy - Report.Upkeep;
    Report.bEnergyShort = TreasuryAfterTurn <= 0;
    ApplyEnergyTeeth(TreasuryAfterTurn);
    Resources.Energy = (TreasuryAfterTurn > 0) ? TreasuryAfterTurn : 0;

    // Forschungspunkte fliessen in den gemeinsamen Topf (Design §2.6).
    Resources.ResearchPoints += Report.ResearchIncome;

    // Kriegsbereitschaft aller Fraktionen (Design §2.7).
    for (const FSimFaction& Faction : Factions)
    {
        UpdateWarReadiness(Faction.Id);
    }

    // KI-Zug fuer Nicht-Spieler (Design §2.10).
    for (const FSimFaction& Faction : Factions)
    {
        if (Faction.Id != PlayerFactionId)
        {
            AIUpdate(Faction.Id);
        }
    }

    // Siegpruefung (Design §2.9).
    CheckVictoryCondition(PlayerFactionId, 0);

    LastCycleReport = Report;
    Cycle += 1;
}

bool FSimFleet::CanMountModule(int32_t ModuleId) const
{
    const FSimModule* Module = FindModuleById(ModuleId);
    if (Module == nullptr)
    {
        // Unbekanntes Modul kann nicht montiert werden.
        return false;
    }
    const FSimHullClass* HullClass = FindHullClassById(HullClassId);
    if (HullClass == nullptr || HullClass->EnergyBudget <= 0)
    {
        // Unbekannter Rumpf oder kein Energiebudget -> kein Modul erlaubt.
        return false;
    }
    if (static_cast<std::size_t>(Modules.size()) >= static_cast<std::size_t>(HullClass->ModuleSlots))
    {
        // Alle Rumpfplätze sind belegt.
        return false;
    }
    // Energiebudget: Summe der Modulenergien inkl. neuem Modul darf das Budget nicht ueberschreiten.
    int32_t TotalEnergy = Module->EnergyCost;
    for (int32_t MountedModuleId : Modules)
    {
        const FSimModule* MountedModule = FindModuleById(MountedModuleId);
        if (MountedModule != nullptr)
        {
            TotalEnergy += MountedModule->EnergyCost;
        }
    }
    return TotalEnergy <= HullClass->EnergyBudget;
}

int32_t FSimFleet::ComputeDesignCost(int32_t InHullClassId) const
{
    const FSimHullClass* HullClass = FindHullClassById(InHullClassId);
    if (HullClass == nullptr)
    {
        // Unbekannte Rumpfklassen verursachen keinen Designpreis.
        return 0;
    }
    // Design-Kosten = Rumpfpreis (EnergieBudget als Stand-in) + Summe der Modulenergien.
    int32_t TotalCost = HullClass->EnergyBudget;
    for (int32_t ModuleId : Modules)
    {
        const FSimModule* Module = FindModuleById(ModuleId);
        if (Module != nullptr)
        {
            TotalCost += Module->EnergyCost;
        }
    }
    return TotalCost;
}

bool FPaxGameState::CanRefitFleet(int32_t DesignId) const
{
    // Task 3: Refit ist nur erlaubt, wenn das Design in der Registry existiert.
    // Refit kostet 30 % des Rumpfpreises + ein Zyklus in der Werft (Design §2.4).
    for (const FSimDesign& Design : Designs)
    {
        if (Design.Id == DesignId)
        {
            return true;
        }
    }
    return false;
}

int32_t FPaxGameState::ResolveCombatTactic(int32_t AttackerTactic, int32_t DefenderTactic, const FSimFleet& Attacker, const FSimFleet& Defender) const
{
    // Task 4: Taktikkarten und Gefecht (Design §2.5) – Schadensmultiplier (1 = normal).
    int32_t Multiplier = 1;

    // Halten (Fernband): Raketenbucht stark -> x2.
    // (Kinetik schwach / Ionen wirkungslos: kein Modul fuehrt nicht zu einem Bonus.)
    if (AttackerTactic == static_cast<int32_t>(ETacticCard::Hold))
    {
        if (FleetHasModule(Attacker, 3)) // Raketenbucht (Modul-Id 3, Band weit)
        {
            Multiplier = 2;
        }
    }

    // Durchbruch (Nahband): Ionenlanze stark -> x2, Raketenbucht schwach -> x1.
    if (AttackerTactic == static_cast<int32_t>(ETacticCard::Breakthrough))
    {
        if (FleetHasModule(Attacker, 2)) // Ionenlanze (Modul-Id 2, Band nah)
        {
            Multiplier = 2;
        }
        if (FleetHasModule(Attacker, 3)) // Raketenbucht (Modul-Id 3, Band weit)
        {
            Multiplier = 1; // Raketen sind im Nahband ungenau / schwach.
        }
    }

    // Schirm: Kapitalschiffe absorbieren Schaden, Geleitschiffe nehmen mehr.
    // Wichtig: Das ist ein *Verteidiger*-Effekt und darf den Angreifer-Multiplikator
    // nicht überschreiben – sonst würde "Schirm" den Angreifer selbst entwaffnen.
    if (DefenderTactic == static_cast<int32_t>(ETacticCard::Shield))
    {
        if (Defender.HullClassId == 4) // Linienschiff „Vigil" (Kapitalschiff)
        {
            return Multiplier; // Schirm absorbiert, Multiplikator bleibt unverändert.
        }
        if (Defender.HullClassId == 2) // Korvette „Lance" (Geleitschiff)
        {
            return Multiplier * 2; // Geleitschiffe nehmen mehr Schaden.
        }
    }

    return Multiplier;
}

void FPaxGameState::ApplyShieldRegeneration(FSimFleet& Fleet)
{
    // Task 4: Schilde regenerieren – deterministisch: auf volle Hülle (HullStrength).
    Fleet.ShieldStrength = Fleet.HullStrength;
}

void FPaxGameState::SpawnStartingFleets()
{
    // Task 1 (M5): Startflotten des Slice (Design §2.3/§2.5).
    // Jede Fraktion erhaelt einen Kreuzer (Rumpf 3) und eine Korvette (Rumpf 2);
    // Fraktionen mit bestehenden Flotten werden nicht veraendert (idempotent).
    for (std::size_t FactionIndex = 0; FactionIndex < Factions.size(); ++FactionIndex)
    {
        const int32_t FactionId = Factions[FactionIndex].Id;

        bool bHasFleet = false;
        for (const FSimFleet& Fleet : Fleets)
        {
            if (Fleet.FactionId == FactionId && Fleet.HullStrength > 0)
            {
                bHasFleet = true;
                break;
            }
        }
        if (bHasFleet)
        {
            continue;
        }

        FSimFleet Cruiser;
        Cruiser.Id = ComputeNextFleetId();
        Cruiser.FactionId = FactionId;
        Cruiser.HullClassId = 3; // Kreuzer „Vigil“ (Kapitalschiff)
        Cruiser.HullStrength = (FactionId == 0) ? 420 : 440;
        Cruiser.ShieldStrength = 0;
        Cruiser.Modules.push_back((FactionId == 0) ? 3 : 5); // Raketenbucht / Panzerung
        Fleets.push_back(Cruiser);

        FSimFleet Corvette;
        Corvette.Id = ComputeNextFleetId();
        Corvette.FactionId = FactionId;
        Corvette.HullClassId = 2; // Korvette „Lance“ (Geleitschiff)
        Corvette.HullStrength = (FactionId == 0) ? 180 : 190;
        Corvette.ShieldStrength = 0;
        Corvette.Modules.push_back((FactionId == 0) ? 2 : 1); // Ionenlanze / Kinetik
        Fleets.push_back(Corvette);
    }
}

uint32_t FPaxGameState::NextCombatRandom(uint32_t& State)
{
    // Task 1 (M5): deterministischer LCG (Design §2.5: Zufall aus Seed/Zyklus/System).
    State = State * 1664525u + 1013904223u;
    return State;
}

FSimFleet* FPaxGameState::FindStrongestFleetOfFaction(int32_t FactionId)
{
    FSimFleet* Best = nullptr;
    for (FSimFleet& Fleet : Fleets)
    {
        if (Fleet.FactionId != FactionId || Fleet.HullStrength <= 0)
        {
            continue;
        }
        if (Best == nullptr || Fleet.HullStrength > Best->HullStrength)
        {
            Best = &Fleet;
        }
    }
    return Best;
}

FSimCombatResult FPaxGameState::ResolveBattle(int32_t SystemId, int32_t AttackerFactionId, int32_t DefenderFactionId,
    int32_t AttackerTactic, int32_t DefenderTactic)
{
    FSimCombatResult Result;
    Result.SystemId = SystemId;
    Result.AttackerFactionId = AttackerFactionId;
    Result.DefenderFactionId = DefenderFactionId;
    Result.AttackerTactic = AttackerTactic;
    Result.DefenderTactic = DefenderTactic;
    Result.bValid = false;

    FSimFleet* AttackerFleet = FindStrongestFleetOfFaction(AttackerFactionId);
    FSimFleet* DefenderFleet = FindStrongestFleetOfFaction(DefenderFactionId);
    if (AttackerFleet == nullptr || DefenderFleet == nullptr)
    {
        // Kein Gefecht moeglich (Regelkern bleibt engine-frei: kein Logging).
        return Result;
    }

    // Arbeitskopien – der Zustand wird erst am Ende aktualisiert.
    FSimFleet Attacker = *AttackerFleet;
    FSimFleet Defender = *DefenderFleet;

    // Schilde zu Beginn voll (Design §2.5: Schilde regenerieren).
    ApplyShieldRegeneration(Attacker);
    ApplyShieldRegeneration(Defender);

    // Multicaster aus den Taktikkarten bestimmen (Design §2.5).
    // Wichtig: ResolveCombatTactic bewertet die Taktik des Angreifers; fuer den
    // Verteidiger wird die Verteidiger-Taktik gegen den Angreifer aufgeloest.
    const int32_t AttackerMultiplier = ResolveCombatTactic(AttackerTactic, DefenderTactic, Attacker, Defender);
    const int32_t DefenderMultiplier = ResolveCombatTactic(DefenderTactic, AttackerTactic, Defender, Attacker);

    // Zufall aus Seed/Zyklus/System (host- und gastenseitig identisch).
    uint32_t Rng = static_cast<uint32_t>(GalaxySeedForCombat) * 2654435761u
        ^ static_cast<uint32_t>(SystemId) * 40503u
        ^ static_cast<uint32_t>(Cycle) * 2246822519u
        ^ static_cast<uint32_t>(AttackerTactic + 1) * 7919u
        ^ static_cast<uint32_t>(DefenderTactic + 1) * 104729u;
    if (Rng == 0)
    {
        Rng = 1u; // LCG mit Zustand 0 degeneriert.
    }

    const int32_t MaxRounds = 20;
    const int32_t RetreatThreshold = (Attacker.HullStrength * 20) / 100; // 20 % Hülle
    int32_t TotalDealtToDefender = 0; // Summe Schaden des Angreifers (fuer Tests/Log)

    for (int32_t Round = 1; Round <= MaxRounds; ++Round)
    {
        FSimCombatRound RoundData;
        RoundData.Round = Round;

        // Angreifer feuert (25 % der Hülle pro Runde als Basis, ±10 % Streuung).
        const float AttackerVariance = 0.9f + 0.2f * (static_cast<float>(NextCombatRandom(Rng) % 1000u) / 1000.0f);
        int32_t AttackerDamage = static_cast<int32_t>(static_cast<float>(Attacker.HullStrength) * 0.25f * static_cast<float>(AttackerMultiplier) * AttackerVariance);
        // Schild fängt ab, Rest geht auf die Hülle.
        const int32_t ToShieldA = (AttackerDamage < Defender.ShieldStrength) ? AttackerDamage : Defender.ShieldStrength;
        Defender.ShieldStrength -= ToShieldA;
        AttackerDamage -= ToShieldA;
        if (AttackerDamage < 0) { AttackerDamage = 0; }
        Defender.HullStrength -= AttackerDamage;
        if (Defender.HullStrength < 0) { Defender.HullStrength = 0; }
        RoundData.AttackerDamageToShield = ToShieldA;
        RoundData.AttackerDamageToHull = AttackerDamage;
        TotalDealtToDefender += ToShieldA + AttackerDamage;

        // Verteidiger feuert zurück (nur wenn er noch steht).
        if (Defender.HullStrength > 0)
        {
            const float DefenderVariance = 0.9f + 0.2f * (static_cast<float>(NextCombatRandom(Rng) % 1000u) / 1000.0f);
            int32_t DefenderDamage = static_cast<int32_t>(static_cast<float>(Defender.HullStrength) * 0.25f * static_cast<float>(DefenderMultiplier) * DefenderVariance);
            const int32_t ToShieldD = (DefenderDamage < Attacker.ShieldStrength) ? DefenderDamage : Attacker.ShieldStrength;
            Attacker.ShieldStrength -= ToShieldD;
            DefenderDamage -= ToShieldD;
            if (DefenderDamage < 0) { DefenderDamage = 0; }
            Attacker.HullStrength -= DefenderDamage;
            if (Attacker.HullStrength < 0) { Attacker.HullStrength = 0; }
            RoundData.DefenderDamageToShield = ToShieldD;
            RoundData.DefenderDamageToHull = DefenderDamage;
        }

        RoundData.AttackerHullAfter = Attacker.HullStrength;
        RoundData.DefenderHullAfter = Defender.HullStrength;
        RoundData.AttackerShieldAfter = Attacker.ShieldStrength;
        RoundData.DefenderShieldAfter = Defender.ShieldStrength;

        // Rückzug unter 20 % Hülle (Design §2.5).
        if (Attacker.HullStrength > 0 && Attacker.HullStrength <= RetreatThreshold)
        {
            RoundData.bAttackerRetreated = true;
        }
        if (Defender.HullStrength > 0 && Defender.HullStrength <= RetreatThreshold)
        {
            RoundData.bDefenderRetreated = true;
        }

        Result.Rounds.push_back(RoundData);

        if (Attacker.HullStrength <= 0 || Defender.HullStrength <= 0
            || RoundData.bAttackerRetreated || RoundData.bDefenderRetreated)
        {
            break;
        }
        // Schilde regenerieren zwischen den Runden (10 % der Maximalhülle).
        Attacker.ShieldStrength = (Attacker.ShieldStrength + Attacker.HullStrength / 10 < Attacker.HullStrength)
            ? Attacker.ShieldStrength + Attacker.HullStrength / 10 : Attacker.HullStrength;
        Defender.ShieldStrength = (Defender.ShieldStrength + Defender.HullStrength / 10 < Defender.HullStrength)
            ? Defender.ShieldStrength + Defender.HullStrength / 10 : Defender.HullStrength;
    }

    Result.AttackerHullRemaining = Attacker.HullStrength;
    Result.DefenderHullRemaining = Defender.HullStrength;
    Result.TotalDamageDealt = TotalDealtToDefender;
    // Sieger: wer noch steht; bei beidseitigem Rückzug hält der Verteidiger.
    const bool bAttackerRetreatedLast = (Result.Rounds.size() > 0) ? Result.Rounds[Result.Rounds.size() - 1].bAttackerRetreated : false;
    Result.bAttackerWon = (Defender.HullStrength <= 0 || (Attacker.HullStrength > 0 && Attacker.HullStrength > Defender.HullStrength && !bAttackerRetreatedLast));
    if (Result.Rounds.size() == 0)
    {
        Result.bAttackerWon = false;
    }
    Result.bValid = true;

    // Verluste in den Zustand zurückschreiben bzw. besiegte Flotte entfernen.
    auto ApplyBack = [this](FSimFleet& Source, const FSimFleet& Copy, int32_t FactionId)
    {
        for (std::size_t Index = 0; Index < Fleets.size(); ++Index)
        {
            FSimFleet& Fleet = Fleets[Index];
            if (Fleet.Id != Copy.Id || Fleet.FactionId != FactionId)
            {
                continue;
            }
            if (Copy.HullStrength <= 0)
            {
                Fleets.erase(Fleets.begin() + static_cast<std::ptrdiff_t>(Index));
                return;
            }
            Fleet.HullStrength = Copy.HullStrength;
            Fleet.ShieldStrength = Copy.ShieldStrength;
            return;
        }
    };
    ApplyBack(*AttackerFleet, Attacker, AttackerFactionId);
    ApplyBack(*DefenderFleet, Defender, DefenderFactionId);

    return Result;
}

bool FPaxGameState::CanResearchPath(int32_t PathId) const
{
    // Task 5: Forschung (Design §2.6) – zwei Pfade, drei Stufen, exklusive Entscheidung.
    // PathId 0 = Flux (Waffen, Research.PathA*), PathId 1 = Aegis (Verteidigung, Research.PathB*).
    const int32_t Stage = (PathId == 0) ? Research.PathAStage : Research.PathBStage;
    const int32_t Decision = (PathId == 0) ? Research.PathADecision : Research.PathBDecision;

    if (Stage >= 3)
    {
        // Forschung auf Stufe 3 abgeschlossen / Pfad erreichbar.
        return true;
    }
    if (Stage <= 1)
    {
        // Stufe 0/1: Pfad erreichbar, Entscheidung noetig (Stufe 2) spaeter.
        return true;
    }
    // Stufe 2: exklusive Schul-Entscheidung (Design §2.6) erforderlich.
    return Decision > 0;
}

void FPaxGameState::ChooseResearchDecision(int32_t PathId, int32_t DecisionId)
{
    // Task 5: exklusive Schul-Entscheidung (Design §2.6) – Entscheidung fuer die Schule
    // (Flux: Kinetik=0 / Energie=1; Aegis: Schild=0 / Panzerung=1) auf dem entsprechenden Pfad.
    if (PathId == 0)
    {
        Research.PathADecision = DecisionId;
    }
    else
    {
        Research.PathBDecision = DecisionId;
    }
}

int32_t FPaxGameState::ComputeResearchProgress(int32_t FactionId) const
{
    // Task 5: Punkteverteilung beider Forschungspfade (Design §2.6) – Punkte werden
    // gemeinsam vergeben; fuer den Sim wird der Gesamt-Forschungsposten zurueckgegeben.
    return Resources.ResearchPoints;
}

void FPaxGameState::ApplyEdict(int32_t FactionId, int32_t EdictId)
{
    // Task 6: Concordia-Edikt (Design §2.7) – Forschungs-, Handels- oder Werftdekret.
    // Ein Edikt kostet 2 Einfluss pro Zyklus; der Wechsel (ab 10 Einfluss) ist Teil des Zyklus-Regimes.
    for (FSimFaction& Faction : Factions)
    {
        if (Faction.Id == FactionId)
        {
            Faction.Edict = EdictId;
            if (Resources.Influence >= 2)
            {
                Resources.Influence -= 2;
            }
            break;
        }
    }
}

void FPaxGameState::UpdateWarReadiness(int32_t FactionId)
{
    // Task 6: Kriegsbereitschaft (Design §2.7) – steigt im Krieg (+25), faellt im Frieden (-10, Min 0).
    for (FSimFaction& Faction : Factions)
    {
        if (Faction.Id != FactionId)
        {
            continue;
        }
        if (Faction.War == 1)
        {
            Faction.WarReadiness += 25;
        }
        else
        {
            Faction.WarReadiness = (Faction.WarReadiness > 10) ? (Faction.WarReadiness - 10) : 0;
        }
        // Angriffsbonus aus der Kriegsbereitschaft ableiten (Design §2.7):
        // ab 50: +15 % Angriff, ab 100: +30 % Angriff (und -20 % Bauzeit).
        if (Faction.WarReadiness >= 100)
        {
            Faction.AttackBonus = 1.30f;
        }
        else if (Faction.WarReadiness >= 50)
        {
            Faction.AttackBonus = 1.15f;
        }
        else
        {
            Faction.AttackBonus = 1.0f;
        }
        break;
    }
}

bool FPaxGameState::CanDeclareWar(int32_t FactionIdA, int32_t FactionIdB) const
{
    // Task 6: Kriegserklaerung (Design §2.8) – ausreichend feindselige Beziehung (Relation <= -50).
    int32_t Relation = Diplomacy.Relation;
    const bool bPairKnown = (Diplomacy.FactionIdA == FactionIdA && Diplomacy.FactionIdB == FactionIdB) ||
                             (Diplomacy.FactionIdA == FactionIdB && Diplomacy.FactionIdB == FactionIdA);
    if (bPairKnown)
    {
        // Bekannte Beziehung zwischen den Fraktionen.
        Relation = Diplomacy.Relation;
    }
    return Relation <= -50;
}

void FPaxGameState::ApplyEspionageOutcome(int32_t AttackerFactionId, int32_t VictimFactionId)
{
    // Task 6: Spionage (Design §2.8) – Technologiediebstahl kostet 30 Einfluss pro Zyklus.
    const int32_t EspionageCost = 30;
    if (Resources.Influence >= EspionageCost)
    {
        Resources.Influence -= EspionageCost;
    }
    // Abklingzeit nach einem Angriff: 5 Zyklen.
    EspionageCooldownCycles = 5;
    // Misserfolg (LastEspionageSucceeded == false): Beziehungsverlust + Kriegsrisiko (Design §2.8).
    if (!LastEspionageSucceeded)
    {
        if (Diplomacy.Relation > -100)
        {
            Diplomacy.Relation -= 15;
        }
        else
        {
            Diplomacy.Relation = -100;
        }
    }
    // Task 6 Slice: Erfolgschance 60 % -> deterministischer Erfolg.
    LastEspionageSucceeded = true;
}

void FPaxGameState::ApplyDiplomaticAction(int32_t Action, int32_t FactionA, int32_t FactionB, int32_t Value)
{
    // Task 6: Diplomatie (Design §2.8) – Aktionen: 0 = Geschenk, 1 = Nichtangriffspakt, 2 = Krieg, 3 = Frieden.
    // Relation = clamp(Relation + Value, -100, 100).
    int32_t NewRelation = Diplomacy.Relation + Value;
    if (NewRelation > 100)
    {
        NewRelation = 100;
    }
    if (NewRelation < -100)
    {
        NewRelation = -100;
    }
    Diplomacy.Relation = NewRelation;

    if (Action == 2)
    {
        // Krieg (Action 2): beide Fraktionen in den Krieg setzen (best effort).
        for (FSimFaction& Faction : Factions)
        {
            if (Faction.Id == FactionA || Faction.Id == FactionB)
            {
                Faction.War = 1;
            }
        }
    }
}

bool FPaxGameState::CheckVictoryCondition(int32_t WinnerFactionId, int32_t LoserFactionId) const
{
    // Task 7: Forschungssieg (Design §2.9) – beide Forschungspfade abgeschlossen.
    if (Research.PathAStage >= 3 && Research.PathBStage >= 3)
    {
        return true;
    }

    // Task 7: Sieg (Design §2.9) – feindliche Hauptstadt erobert / Rivale ausgeschaltet:
    // der Sieger hat mindestens eine Flotte, der Besiegte keine Flotten mehr.
    bool WinnerHasFleet = false;
    bool LoserHasFleet = false;
    for (const FSimFleet& Fleet : Fleets)
    {
        if (Fleet.FactionId == WinnerFactionId)
        {
            WinnerHasFleet = true;
        }
        if (Fleet.FactionId == LoserFactionId)
        {
            LoserHasFleet = true;
        }
    }
    return WinnerHasFleet && !LoserHasFleet;
}

void FPaxGameState::AIUpdate(int32_t FactionId)
{
    // Task 7: vereinfachte, deterministische KI (Design §2.10) für eine Fraktion.
    for (FSimFaction& Faction : Factions)
    {
        if (Faction.Id != FactionId)
        {
            continue;
        }

        // Task 7: Forschung (Design §2.10: KI forscht entlang ihrer Schule) –
        // aber nur im Frieden: Krieg bindet die Wirtschaft. Das Einkommen (1/Zyklus)
        // liefert der Zyklus-Tick (SimulateGame); 3 Punkte advancing eine Stufe.
        const int32_t PathId = Faction.School;
        const int32_t ResearchCostPerStage = 3;
        if (Faction.War == 0 && Resources.ResearchPoints >= ResearchCostPerStage)
        {
            if (PathId == 0)
            {
                if (Research.PathAStage == 2 && Research.PathADecision == 0)
                {
                    // Exklusive Entscheidung (Design §2.6) – KI waehlt deterministisch die zweite Schule.
                    ChooseResearchDecision(0, 1);
                }
                if (Research.PathAStage < 3)
                {
                    Resources.ResearchPoints -= ResearchCostPerStage;
                    Research.PathAStage += 1;
                }
            }
            else
            {
                if (Research.PathBStage == 2 && Research.PathBDecision == 0)
                {
                    ChooseResearchDecision(1, 1);
                }
                if (Research.PathBStage < 3)
                {
                    Resources.ResearchPoints -= ResearchCostPerStage;
                    Research.PathBStage += 1;
                }
            }
        }

        // Werft: neue Flotte der Korvetten-Klasse bauen (HullClassId 2 = „Lance").
        FSimFleet NewFleet;
        NewFleet.Id = ComputeNextFleetId();
        NewFleet.FactionId = FactionId;
        NewFleet.HullClassId = 2;
        NewFleet.DesignId = 0;
        NewFleet.HullStrength = 150;
        NewFleet.ShieldStrength = 50;
        Fleets.push_back(NewFleet);

        if (Faction.War == 1)
        {
            const int32_t OwnStrength = SumFleetHullStrength(FactionId);
            const int32_t EnemyStrength = SumEnemyFleetHullStrength(FactionId);

            // Task 7: Gefechte nur zwischen Parteien im Krieg (Design §2.8) –
            // hat der Gegner Frieden geschlossen, enden die Angriffe beidseitig.
            bool bEnemyAtWar = false;
            for (const FSimFaction& OtherFaction : Factions)
            {
                if (OtherFaction.Id != FactionId && OtherFaction.War == 1)
                {
                    bEnemyAtWar = true;
                    break;
                }
            }
            if (!bEnemyAtWar)
            {
                Faction.War = 0; // Frieden gilt beidseitig.
            }
            // Angriff erst bei 1,2-facher Überlegenheit (eigene Stärke > 1,2 × Feind).
            else if (OwnStrength * 5 > EnemyStrength * 6)
            {
                FSimFleet* AttackerFleet = FindStrongestFleet(FactionId);
                FSimFleet* DefenderFleet = FindStrongestEnemyFleet(FactionId);
                if (AttackerFleet != nullptr && DefenderFleet != nullptr)
                {
                    // Taktikkarte nach eigener Flottenzusammensetzung (Design §2.5/§2.10):
                    // Ionenlanze -> Durchbruch (Nahband), sonst Halten (Fernband).
                    int32_t AttackerTactic = static_cast<int32_t>(ETacticCard::Hold);
                    if (FleetHasModule(*AttackerFleet, 2))
                    {
                        AttackerTactic = static_cast<int32_t>(ETacticCard::Breakthrough);
                    }
                    const int32_t DefenderTactic = static_cast<int32_t>(ETacticCard::Hold);
                    const int32_t Multiplier = ResolveCombatTactic(AttackerTactic, DefenderTactic, *AttackerFleet, *DefenderFleet);
                    const int32_t Damage = AttackerFleet->HullStrength * Multiplier;
                    DefenderFleet->HullStrength = (DefenderFleet->HullStrength > Damage) ? (DefenderFleet->HullStrength - Damage) : 0;
                    if (DefenderFleet->HullStrength <= 0)
                    {
                        // Besiegte Flotte entfernt -> aus der Flottenliste.
                        for (std::size_t Index = 0; Index < Fleets.size(); ++Index)
                        {
                            if (&Fleets[static_cast<std::size_t>(Index)] == DefenderFleet)
                            {
                                Fleets.erase(Fleets.begin() + static_cast<std::ptrdiff_t>(Index));
                                break;
                            }
                        }
                    }
                }
            }
            else if (OwnStrength * 5 < EnemyStrength * 4)
            {
                // Schwäche (eigene Stärke < 80 % der Feindstärke) -> Frieden anbieten.
                Faction.War = 0;
            }
        }
    }
}

int32_t FPaxGameState::SimulateGame(int32_t Seed, int32_t MaxCycles, const std::vector<int32_t>& FactionIds)
{
    // Task 7: Self-Play – der Seed bestimmt den Startzustand deterministisch (Design §2.10):
    // jede Fraktion erhaelt 1-2 Startflotten mit variabler Hüllstaerke; der Krieg ist erklaert.
    uint32_t Rng = static_cast<uint32_t>(Seed) * 747796405u + 2891336453u;
    for (int32_t FactionId : FactionIds)
    {
        const uint32_t FleetDraw = NextSelfPlayRandom(Rng);
        const int32_t StartFleetCount = 1 + static_cast<int32_t>(FleetDraw % 2u);
        for (int32_t FleetIndex = 0; FleetIndex < StartFleetCount; ++FleetIndex)
        {
            const uint32_t StrengthDraw = NextSelfPlayRandom(Rng);
            FSimFleet StartFleet;
            StartFleet.Id = ComputeNextFleetId();
            StartFleet.FactionId = FactionId;
            StartFleet.HullClassId = 2; // Korvette „Lance"
            StartFleet.HullStrength = 100 + static_cast<int32_t>(StrengthDraw % 100u);
            StartFleet.ShieldStrength = 50;
            Fleets.push_back(StartFleet);
        }
        for (FSimFaction& Faction : Factions)
        {
            if (Faction.Id == FactionId)
            {
                Faction.War = 1; // Slice: Krieg zwischen den Mächten -> Gefechte im Self-Play.
            }
        }
    }

    int32_t CyclesExecuted = 0;
    for (int32_t CycleIndex = 0; CycleIndex < MaxCycles; ++CycleIndex)
    {
        // Task 7: Zyklus-Tick – globales Forschungseinkommen (Design §2.6: Punkte werden geteilt).
        Resources.ResearchPoints += 1;
        for (int32_t FactionId : FactionIds)
        {
            AIUpdate(FactionId);
        }
        ++CyclesExecuted;

        // Frueher Abbruch bei Sieg (Design §2.9) – der Rueckgabewert sind die
        // Zyklen bis zum Spielende (<= MaxCycles = Punktwertung/Zeitablauf).
        bool VictoryReached = false;
        for (std::size_t FirstIndex = 0; FirstIndex < FactionIds.size() && !VictoryReached; ++FirstIndex)
        {
            for (std::size_t SecondIndex = 0; SecondIndex < FactionIds.size(); ++SecondIndex)
            {
                if (FirstIndex == SecondIndex)
                {
                    continue;
                }
                if (CheckVictoryCondition(FactionIds[FirstIndex], FactionIds[SecondIndex]))
                {
                    VictoryReached = true;
                    break;
                }
            }
        }
        if (VictoryReached)
        {
            break;
        }
    }
    return CyclesExecuted;
}

int32_t FPaxGameState::ComputeNextFleetId()
{
    // Task 7: nächste freie Flotten-Id (max Id + 1).
    int32_t NextId = 1;
    for (const FSimFleet& Fleet : Fleets)
    {
        if (Fleet.Id >= NextId)
        {
            NextId = Fleet.Id + 1;
        }
    }
    return NextId;
}

int32_t FPaxGameState::SumFleetHullStrength(int32_t FactionId) const
{
    // Task 7: Summe der Hüllstärken aller Flotten einer Fraktion.
    int32_t Total = 0;
    for (const FSimFleet& Fleet : Fleets)
    {
        if (Fleet.FactionId == FactionId)
        {
            Total += Fleet.HullStrength;
        }
    }
    return Total;
}

int32_t FPaxGameState::SumEnemyFleetHullStrength(int32_t FactionId) const
{
    // Task 7: Summe der Hüllstärken aller Flotten der Gegner (anderer Fraktionen).
    int32_t Total = 0;
    for (const FSimFleet& Fleet : Fleets)
    {
        if (Fleet.FactionId != FactionId)
        {
            Total += Fleet.HullStrength;
        }
    }
    return Total;
}

FSimFleet* FPaxGameState::FindStrongestFleet(int32_t FactionId)
{
    // Task 7: starke Flotte der Fraktion (deterministisch: erste mit maximaler Stärke).
    FSimFleet* Best = nullptr;
    for (FSimFleet& Fleet : Fleets)
    {
        if (Fleet.FactionId != FactionId)
        {
            continue;
        }
        if (Best == nullptr || Fleet.HullStrength > Best->HullStrength)
        {
            Best = &Fleet;
        }
    }
    return Best;
}

FSimFleet* FPaxGameState::FindStrongestEnemyFleet(int32_t FactionId)
{
    // Task 7: starke gegnerische Flotte (best effort: andere Fraktionen).
    FSimFleet* Best = nullptr;
    for (FSimFleet& Fleet : Fleets)
    {
        if (Fleet.FactionId == FactionId)
        {
            continue;
        }
        if (Best == nullptr || Fleet.HullStrength > Best->HullStrength)
        {
            Best = &Fleet;
        }
    }
    return Best;
}

FPaxGameState::FPaxGameState()
    : Id(0)
    , Name("")
{
}

FPaxGameState::FPaxGameState(int32_t InId, const std::string& InName)
    : Id(InId)
    , Name(InName)
{
}

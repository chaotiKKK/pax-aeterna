#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

#include "FPaxGameState.h"
#include "FGalaxyGenerator.h"
#include "FPaxSimTypes.h"

int main()
{
    const int32_t Seed = 42;
    const int32_t SystemCount = 2;

    std::vector<FSimSystem> Systems = FGalaxyGenerator::Generate(Seed, SystemCount);

    if (Systems.size() != static_cast<std::size_t>(SystemCount))
    {
        std::printf("FAIL: expected %d systems, got %zu\n", SystemCount, Systems.size());
        return 1;
    }

    if (Systems.size() != 2u)
    {
        std::printf("FAIL: expected 2 systems, got %zu\n", Systems.size());
        return 1;
    }

    if (Systems[0].Id == Systems[1].Id)
    {
        std::printf("FAIL: duplicate system IDs\n");
        return 1;
    }

    if (Systems[0].Name == Systems[1].Name)
    {
        std::printf("FAIL: duplicate system names\n");
        return 1;
    }

    // Sanity-Check fuer den reinen Game-State (keine Engine-Typen).
    FPaxGameState State;
    State.Id = 7;
    State.Name = "PaxSim";

    if (State.Id != 7 || State.Name != "PaxSim")
    {
        std::printf("FAIL: FPaxGameState assignment broken\n");
        return 1;
    }

    // Task 1: PaxSim-Datenmodell erweitern (Ressourcen, Bevölkerung, Gebäude, Module, Flotten, Factions, Diplomatie, Forschung).

    // FSimResourceStock: Defaults muessen 0 sein.
    FSimResourceStock ResourceStock;
    if (ResourceStock.Energy != 0 || ResourceStock.Alloys != 0 || ResourceStock.Influence != 0 || ResourceStock.ResearchPoints != 0)
    {
        std::printf("FAIL: FSimResourceStock defaults must be 0\n");
        return 1;
    }

    // FSimPopulation: Defaults muessen 0 sein.
    FSimPopulation Population;
    if (Population.Habitats != 0 || Population.Capacity != 0 || Population.Assigned != 0)
    {
        std::printf("FAIL: FSimPopulation defaults must be 0\n");
        return 1;
    }

    // FSimBuilding / FSimBuildingType: Defaults muessen 0 sein.
    FSimBuilding Building;
    if (Building.TypeId != 0 || Building.Level != 0)
    {
        std::printf("FAIL: FSimBuilding defaults must be 0\n");
        return 1;
    }

    FSimBuildingType BuildingType;
    if (BuildingType.Id != 0 || BuildingType.EnergyCost != 0 || BuildingType.InfluenceCost != 0 || BuildingType.ResearchCost != 0)
    {
        std::printf("FAIL: FSimBuildingType defaults must be 0\n");
        return 1;
    }

    // FSimModule: Defaults muessen 0 / false sein.
    FSimModule Module;
    if (Module.Id != 0 || Module.EnergyCost != 0 || Module.Band != 0 || Module.Strength != 0.0f || Module.Weakness != 0.0f || Module.bRegeneratesShield)
    {
        std::printf("FAIL: FSimModule defaults must be 0 / false\n");
        return 1;
    }

    // FSimFleet: Defaults muessen 0 sein, Modules leer.
    FSimFleet Fleet;
    if (Fleet.Id != 0 || Fleet.FactionId != 0 || Fleet.HullClassId != 0 || Fleet.DesignId != 0 || Fleet.HullStrength != 0 || Fleet.ShieldStrength != 0 || !Fleet.Modules.empty())
    {
        std::printf("FAIL: FSimFleet defaults must be 0 with empty Modules\n");
        return 1;
    }

    // FSimFaction: Defaults muessen 0 sein (School/Edict/War/WarGoalSectorId).
    FSimFaction Faction;
    if (Faction.Id != 0 || Faction.School != 0 || Faction.Edict != 0 || Faction.War != 0 || Faction.WarGoalSectorId != 0)
    {
        std::printf("FAIL: FSimFaction defaults must be 0\n");
        return 1;
    }

    // FSimDiplomacy: Defaults muessen 0 sein.
    FSimDiplomacy Diplomacy;
    if (Diplomacy.FactionIdA != 0 || Diplomacy.FactionIdB != 0 || Diplomacy.Relation != 0)
    {
        std::printf("FAIL: FSimDiplomacy defaults must be 0\n");
        return 1;
    }

    // FSimResearchState: Defaults muessen 0 sein.
    FSimResearchState Research;
    if (Research.PathAStage != 0 || Research.PathBStage != 0 || Research.PathADecision != 0 || Research.PathBDecision != 0)
    {
        std::printf("FAIL: FSimResearchState defaults must be 0\n");
        return 1;
    }

    // FPaxGameState: Task-1-Zustand (Ressourcen, Bevölkerung, Gebäude, Flotten, Factions, Diplomatie, Forschung) muss Defaults haben.
    if (State.Resources.Energy != 0 || State.Resources.Alloys != 0 || State.Resources.Influence != 0 || State.Resources.ResearchPoints != 0)
    {
        std::printf("FAIL: FPaxGameState Resources defaults must be 0\n");
        return 1;
    }

    if (State.Population.Habitats != 0 || State.Population.Capacity != 0 || State.Population.Assigned != 0)
    {
        std::printf("FAIL: FPaxGameState Population defaults must be 0\n");
        return 1;
    }

    if (!State.Buildings.empty() || !State.Fleets.empty() || !State.Factions.empty())
    {
        std::printf("FAIL: FPaxGameState Buildings/Fleets/Factions must start empty\n");
        return 1;
    }

    if (State.Diplomacy.Relation != 0)
    {
        std::printf("FAIL: FPaxGameState Diplomacy defaults must be 0\n");
        return 1;
    }

    if (State.Research.PathAStage != 0 || State.Research.PathBStage != 0 || State.Research.PathADecision != 0 || State.Research.PathBDecision != 0)
    {
        std::printf("FAIL: FPaxGameState Research defaults must be 0\n");
        return 1;
    }

    // Task 3: Rümpfe, Module und Schiffsdesigner (Design §2.3/§2.4).

    // FPaxGameState: Designs-Registry muss fuer neue Designs anfangs leer sein.
    if (!State.Designs.empty())
    {
        std::printf("FAIL: FPaxGameState Designs must start empty\n");
        return 1;
    }

    // FSimFleet: Modules (Design-Module des Designs) muessen beim Default leer sein.
    if (!Fleet.Modules.empty())
    {
        std::printf("FAIL: FSimFleet Modules defaults must be empty\n");
        return 1;
    }

    // CanMountModule: unbekanntes Modul -> false.
    Fleet.HullClassId = 2; // Korvette „Lance"
    if (Fleet.CanMountModule(999))
    {
        std::printf("FAIL: CanMountModule with unknown module must be false\n");
        return 1;
    }

    // CanMountModule: volle Modulplaetze (Korvette „Lance": 2 Plätze) -> false.
    FSimFleet FullFleet;
    FullFleet.HullClassId = 2;
    FullFleet.Modules.push_back(1); // Kinetik-Batterie
    FullFleet.Modules.push_back(4); // Schildemitter
    if (FullFleet.CanMountModule(1))
    {
        std::printf("FAIL: CanMountModule must be false when module slots are full\n");
        return 1;
    }

    // CanMountModule: Energiebudget erlaubt Modul (Korvette „Lance": EnergieBudget 4, Platz frei) -> true.
    FSimFleet EnergyFleet;
    EnergyFleet.HullClassId = 2;
    if (!EnergyFleet.CanMountModule(2)) // Ionenlanze (Energie 3)
    {
        std::printf("FAIL: CanMountModule must be true within the energy budget\n");
        return 1;
    }

    // CanMountModule: Energiebudget verweigert Modul (Ionenlanze 3 + Kinetik 2 > EnergieBudget 4) -> false.
    EnergyFleet.Modules.push_back(2); // Ionenlanze
    if (EnergyFleet.CanMountModule(1)) // Kinetik-Batterie (Energie 2)
    {
        std::printf("FAIL: CanMountModule must be false when design energy budget would be exceeded\n");
        return 1;
    }

    // ComputeDesignCost: Rumpf (EnergieBudget 4) + ein Modul (Kinetik-Batterie Energie 2) = 6.
    FPaxGameState StateWithDesign;
    FSimDesign Design;
    Design.Id = 1;
    Design.HullClassId = 2;
    Design.ModuleIds.push_back(1); // Kinetik-Batterie
    StateWithDesign.Designs.push_back(Design);
    FSimFleet DesignedFleet;
    DesignedFleet.HullClassId = 2;
    DesignedFleet.DesignId = 1;
    DesignedFleet.Modules.push_back(1);
    if (DesignedFleet.ComputeDesignCost(2) != 6)
    {
        std::printf("FAIL: ComputeDesignCost must be 6 (hull 4 + module 2)\n");
        return 1;
    }

    // CanRefitFleet: unbekannte DesignId -> false.
    if (StateWithDesign.CanRefitFleet(999))
    {
        std::printf("FAIL: CanRefitFleet with unknown DesignId must be false\n");
        return 1;
    }

    // CanRefitFleet: bekannter DesignId -> true.
    if (!StateWithDesign.CanRefitFleet(1))
    {
        std::printf("FAIL: CanRefitFleet with known DesignId must be true\n");
        return 1;
    }

    // Task 2: Wirtschaftsregeln (Energie hat Zaehne, Bauunterhalt, Bevölkerung).

    // ComputeMaintenanceCost: leerer Default-State -> 0.
    FPaxGameState EmptyState;
    if (EmptyState.ComputeMaintenanceCost() != 0)
    {
        std::printf("FAIL: ComputeMaintenanceCost of empty state must be 0\n");
        return 1;
    }

    // CanAfford: mit null Unterhalt reicht Energie 0 nicht, Energie 10 reicht.
    FSimResourceStock NoCostStock;
    NoCostStock.Energy = 0;
    if (EmptyState.CanAfford(NoCostStock))
    {
        std::printf("FAIL: CanAfford must be false with Energy 0 and zero maintenance cost\n");
        return 1;
    }

    NoCostStock.Energy = 10;
    if (!EmptyState.CanAfford(NoCostStock))
    {
        std::printf("FAIL: CanAfford must be true with Energy 10 and zero maintenance cost\n");
        return 1;
    }

    // ApplyEnergyTeeth: bei negativer Kasse (TreasuryAfterTurn < 0) Angriffsabzug -25 %.
    EmptyState.ApplyEnergyTeeth(-1);
    if (EmptyState.EnergyToothAttackPenalty != 0.25f)
    {
        std::printf("FAIL: EnergyToothAttackPenalty must be 0.25 after ApplyEnergyTeeth(-1)\n");
        return 1;
    }

    // ApplyEnergyTeeth: bei nicht-negativer Kasse (TreasuryAfterTurn >= 0) kein Abzug.
    EmptyState.ApplyEnergyTeeth(0);
    if (EmptyState.EnergyToothAttackPenalty != 0.0f)
    {
        std::printf("FAIL: EnergyToothAttackPenalty must be 0.0 after ApplyEnergyTeeth(0)\n");
        return 1;
    }

    // ComputeMaintenanceCost: ein Beispielgebaeude (TypeId=1, Level=1, Energie 5, Einfluss 1) -> (5+1)*1 = 6.
    FPaxGameState StateWithBuilding;
    FSimBuilding ExampleBuilding;
    ExampleBuilding.TypeId = 1;
    ExampleBuilding.Level = 1;
    StateWithBuilding.Buildings.push_back(ExampleBuilding);
    if (StateWithBuilding.ComputeMaintenanceCost() != 6)
    {
        std::printf("FAIL: ComputeMaintenanceCost with one example building must be 6\n");
        return 1;
    }

    // Task 4: Taktikkarten und Gefecht (Design §2.5).

    FSimFleet HoldAttacker;
    HoldAttacker.HullClassId = 2; // Korvette „Lance"
    HoldAttacker.Modules.push_back(3); // Raketenbucht (Modul-Id 3)

    // ResolveCombatTactic: Halten (Fernband) + Raketenbucht (Band weit) -> Angriff x2.
    {
        FPaxGameState CombatState;
        const int32_t HoldResult = CombatState.ResolveCombatTactic(
            static_cast<int32_t>(ETacticCard::Hold), static_cast<int32_t>(ETacticCard::Hold), HoldAttacker, HoldAttacker);
        if (HoldResult != 2)
        {
            std::printf("FAIL: ResolveCombatTactic Hold with Raketenbucht must be 2\n");
            return 1;
        }
    }

    // ResolveCombatTactic: Durchbruch (Nahband) + Ionenlanze (Modul-Id 2) -> Angriff x2.
    {
        FPaxGameState CombatState;
        FSimFleet BreakthroughAttacker;
        BreakthroughAttacker.HullClassId = 2; // Korvette „Lance"
        BreakthroughAttacker.Modules.push_back(2); // Ionenlanze (Modul-Id 2)
        const int32_t BreakthroughResult = CombatState.ResolveCombatTactic(
            static_cast<int32_t>(ETacticCard::Breakthrough), static_cast<int32_t>(ETacticCard::Breakthrough), BreakthroughAttacker, BreakthroughAttacker);
        if (BreakthroughResult != 2)
        {
            std::printf("FAIL: ResolveCombatTactic Breakthrough with Ionenlanze must be 2\n");
            return 1;
        }
    }

    // ResolveCombatTactic: Durchbruch (Nahband) + Raketenbucht (Modul-Id 3) -> Raketen schwach -> Angriff x1.
    {
        FPaxGameState CombatState;
        FSimFleet BreakthroughAttacker;
        BreakthroughAttacker.HullClassId = 2; // Korvette „Lance"
        BreakthroughAttacker.Modules.push_back(3); // Raketenbucht (Modul-Id 3)
        const int32_t BreakthroughResult = CombatState.ResolveCombatTactic(
            static_cast<int32_t>(ETacticCard::Breakthrough), static_cast<int32_t>(ETacticCard::Breakthrough), BreakthroughAttacker, BreakthroughAttacker);
        if (BreakthroughResult != 1)
        {
            std::printf("FAIL: ResolveCombatTactic Breakthrough with Raketenbucht must be 1 (Raketen schwach)\n");
            return 1;
        }
    }

    // Schirm gegen Kapitalrumpf 4 erhaelt den Waffenbonus; Schilde werden im Gefecht separat verrechnet.
    {
        FPaxGameState CombatState;
        FSimFleet CapitalDefender;
        CapitalDefender.Id = 2;
        CapitalDefender.HullClassId = 4; // Linienschiff „Vigil"
        const int32_t ShieldResult = CombatState.ResolveCombatTactic(
            static_cast<int32_t>(ETacticCard::Hold), static_cast<int32_t>(ETacticCard::Shield), HoldAttacker, CapitalDefender);
        if (ShieldResult != 2)
        {
            std::printf("FAIL: Shield vs capital must preserve the Hold/missile multiplier of 2\n");
            return 1;
        }
    }

    // Geleitschiff-Rumpf 2: Halten/Raketen x2 und Schirm-Verwundbarkeit x2 ergeben x4.
    {
        FPaxGameState CombatState;
        FSimFleet EscortDefender;
        EscortDefender.Id = 2;
        EscortDefender.HullClassId = 2; // Korvette „Lance"
        const int32_t ShieldResult = CombatState.ResolveCombatTactic(
            static_cast<int32_t>(ETacticCard::Hold), static_cast<int32_t>(ETacticCard::Shield), HoldAttacker, EscortDefender);
        if (ShieldResult != 4)
        {
            std::printf("FAIL: Shield vs escort must combine Hold/missile 2 with vulnerability 2 = 4\n");
            return 1;
        }
    }

    // ApplyShieldRegeneration: Schilde regenerieren auf volle Hülle (HullStrength).
    {
        FPaxGameState CombatState;
        FSimFleet RegeneratingFleet;
        RegeneratingFleet.Id = 1;
        RegeneratingFleet.HullClassId = 2;
        RegeneratingFleet.HullStrength = 5;
        RegeneratingFleet.ShieldStrength = 0;
        CombatState.ApplyShieldRegeneration(RegeneratingFleet);
        if (RegeneratingFleet.ShieldStrength != 5)
        {
            std::printf("FAIL: ApplyShieldRegeneration must set ShieldStrength to HullStrength (5)\n");
            return 1;
        }
    }

    // Full battle: shields take real damage before hulls; they do not suppress weapon multipliers.
    {
        FPaxGameState CombatState;
        FSimFleet Attacker;
        Attacker.Id = 1;
        Attacker.FactionId = 0;
        Attacker.HullClassId = 3;
        Attacker.HullStrength = 100;
        FSimFleet Defender;
        Defender.Id = 2;
        Defender.FactionId = 1;
        Defender.HullClassId = 4;
        Defender.HullStrength = 100;
        CombatState.Fleets = {Attacker, Defender};
        const FSimCombatResult Battle = CombatState.ResolveBattle(0, 0, 1,
            static_cast<int32_t>(ETacticCard::Hold), static_cast<int32_t>(ETacticCard::Shield));
        if (!Battle.bValid || Battle.Rounds.empty())
        {
            std::printf("FAIL: capital shield battle must produce a valid combat log\n");
            return 1;
        }
        const FSimCombatRound& First = Battle.Rounds.front();
        if (First.AttackerDamageToShield <= 0 || First.AttackerDamageToHull != 0 || First.DefenderHullAfter != 100)
        {
            std::printf("FAIL: the first strike must damage the capital shield while preserving its hull\n");
            return 1;
        }
        bool HullEventuallyDamaged = false;
        for (const FSimCombatRound& Round : Battle.Rounds)
        {
            HullEventuallyDamaged = HullEventuallyDamaged || Round.AttackerDamageToHull > 0;
        }
        if (!HullEventuallyDamaged)
        {
            std::printf("FAIL: sustained fire must eventually penetrate depleted capital shields\n");
            return 1;
        }
    }

    // Task 5: Forschung (zwei Pfade, drei Stufen, exklusive Entscheidungen) (Design §2.6).

    // CanResearchPath: frischer Zustand (Stufe 0) -> Flux und Aegis sind erlaubt.
    {
        FPaxGameState ResearchState;
        if (!ResearchState.CanResearchPath(0))
        {
            std::printf("FAIL: CanResearchPath with stage 0 must be true (Flux)\n");
            return 1;
        }
        if (!ResearchState.CanResearchPath(1))
        {
            std::printf("FAIL: CanResearchPath with stage 0 must be true (Aegis)\n");
            return 1;
        }
    }

    // CanResearchPath: Stufe 2 ohne exklusive Entscheidung -> nicht erlaubt.
    {
        FPaxGameState ResearchState;
        ResearchState.Research.PathAStage = 2;
        if (ResearchState.CanResearchPath(0))
        {
            std::printf("FAIL: CanResearchPath must be false at stage 2 without decision (Flux)\n");
            return 1;
        }
        ResearchState.Research.PathBStage = 2;
        if (ResearchState.CanResearchPath(1))
        {
            std::printf("FAIL: CanResearchPath must be false at stage 2 without decision (Aegis)\n");
            return 1;
        }
    }

    // CanResearchPath: Stufe 2 mit Entscheidung -> erlaubt; Stufe 3 -> erlaubt.
    {
        FPaxGameState ResearchState;
        ResearchState.Research.PathAStage = 2;
        ResearchState.Research.PathADecision = 1;
        if (!ResearchState.CanResearchPath(0))
        {
            std::printf("FAIL: CanResearchPath must be true at stage 2 with decision (Flux)\n");
            return 1;
        }
        ResearchState.Research.PathBStage = 2;
        ResearchState.Research.PathBDecision = 1;
        if (!ResearchState.CanResearchPath(1))
        {
            std::printf("FAIL: CanResearchPath must be true at stage 2 with decision (Aegis)\n");
            return 1;
        }
        ResearchState.Research.PathAStage = 3;
        if (!ResearchState.CanResearchPath(0))
        {
            std::printf("FAIL: CanResearchPath must be true at stage 3 (Flux)\n");
            return 1;
        }
    }

    // ChooseResearchDecision: (PathId 0, DecisionId 1) -> PathADecision == 1; bei Stufe 2 -> erlaubt.
    {
        FPaxGameState ResearchState;
        ResearchState.Research.PathAStage = 2;
        ResearchState.ChooseResearchDecision(0, 1);
        if (ResearchState.Research.PathADecision != 1)
        {
            std::printf("FAIL: ChooseResearchDecision must store DecisionId 1 on PathA\n");
            return 1;
        }
        if (!ResearchState.CanResearchPath(0))
        {
            std::printf("FAIL: CanResearchPath must be true after choosing at stage 2 (Flux)\n");
            return 1;
        }
    }

    // ComputeResearchProgress: Gesamt-Forschungspunkte der Ressourcen werden zurueckgegeben.
    {
        FPaxGameState ResearchState;
        ResearchState.Resources.ResearchPoints = 10;
        if (ResearchState.ComputeResearchProgress(0) != 10)
        {
            std::printf("FAIL: ComputeResearchProgress must return the faction's research points (10)\n");
            return 1;
        }
    }

    // Task 6: Maerkte, Diplomatie und Spionage (Design §2.7-2.8).

    // ApplyEdict: Concordia-Edikt (Design §2.7) – kostet 2 Einfluss pro Zyklus.
    {
        FPaxGameState EdictState;
        EdictState.Resources.Influence = 5;
        FSimFaction EdictFaction;
        EdictFaction.Id = 1;
        EdictState.Factions.push_back(EdictFaction);
        EdictState.ApplyEdict(1, 0);
        if (EdictState.Factions[0].Edict != 0)
        {
            std::printf("FAIL: ApplyEdict must set the faction Edict\n");
            return 1;
        }
        if (EdictState.Resources.Influence != 3)
        {
            std::printf("FAIL: ApplyEdict must deduct 2 Influence (5 -> 3)\n");
            return 1;
        }
    }

    // ApplyEdict: unbekannte Fraktion -> no-op.
    {
        FPaxGameState UnknownEdictState;
        UnknownEdictState.Resources.Influence = 5;
        UnknownEdictState.ApplyEdict(999, 0);
        if (UnknownEdictState.Resources.Influence != 5)
        {
            std::printf("FAIL: ApplyEdict with unknown faction must be a no-op\n");
            return 1;
        }
    }

    // UpdateWarReadiness: Kriegsbereitschaft steigt im Krieg, faellt im Frieden (Design §2.7).
    {
        FPaxGameState WarState;
        FSimFaction WarFaction;
        WarFaction.Id = 1;
        WarFaction.War = 1;
        WarFaction.WarReadiness = 25;
        WarState.Factions.push_back(WarFaction);
        WarState.UpdateWarReadiness(1);
        // Krieg: +25 Bereitschaft -> 50 -> Angriff +15 % (AttackBonus 1.15).
        if (WarState.Factions[0].WarReadiness != 50)
        {
            std::printf("FAIL: UpdateWarReadiness must raise war readiness in war (50)\n");
            return 1;
        }
        if (!(WarState.Factions[0].AttackBonus > 1.0f))
        {
            std::printf("FAIL: UpdateWarReadiness must raise AttackBonus above 1.0 in war\n");
            return 1;
        }

        // Frieden: Bereitschaft faellt (-10), Angriff sinkt zurueck (AttackBonus 1.0).
        FSimFaction PeaceFaction;
        PeaceFaction.Id = 2;
        PeaceFaction.War = 0;
        PeaceFaction.WarReadiness = 25;
        WarState.Factions.push_back(PeaceFaction);
        WarState.UpdateWarReadiness(2);
        if (WarState.Factions[1].WarReadiness != 15)
        {
            std::printf("FAIL: UpdateWarReadiness must decay war readiness in peace (15)\n");
            return 1;
        }
        if (WarState.Factions[1].AttackBonus != 1.0f)
        {
            std::printf("FAIL: UpdateWarReadiness must lower AttackBonus to 1.0 in peace\n");
            return 1;
        }
    }

    // CanDeclareWar: Diplomatie relation -60 -> true (Krieg erlaubt), -10 -> false.
    {
        FPaxGameState DipState;
        DipState.Diplomacy.FactionIdA = 0;
        DipState.Diplomacy.FactionIdB = 1;
        DipState.Diplomacy.Relation = -60;
        if (!DipState.CanDeclareWar(0, 1))
        {
            std::printf("FAIL: CanDeclareWar must be true on relation -60\n");
            return 1;
        }
        DipState.Diplomacy.Relation = -10;
        if (DipState.CanDeclareWar(0, 1))
        {
            std::printf("FAIL: CanDeclareWar must be false on relation -10\n");
            return 1;
        }
    }

    // ApplyEspionageOutcome: Technologiediebstahl – Kosten 30 Einfluss, Cooldown 5, Erfolg (deterministisch).
    {
        FPaxGameState EspiState;
        EspiState.Resources.Influence = 30;
        EspiState.ApplyEspionageOutcome(1, 2);
        if (EspiState.EspionageCooldownCycles != 5)
        {
            std::printf("FAIL: ApplyEspionageOutcome must set EspionageCooldownCycles to 5\n");
            return 1;
        }
        if (EspiState.Resources.Influence != 0)
        {
            std::printf("FAIL: ApplyEspionageOutcome must reduce attacker Influence by 30\n");
            return 1;
        }
        if (!EspiState.LastEspionageSucceeded)
        {
            std::printf("FAIL: ApplyEspionageOutcome must set LastEspionageSucceeded (deterministic success)\n");
            return 1;
        }
    }

    // ApplyEspionageOutcome: Misserfolg (LastEspionageSucceeded == false) -> Beziehungsverlust.
    {
        FPaxGameState EspiFailState;
        EspiFailState.Resources.Influence = 30;
        EspiFailState.Diplomacy.Relation = 50;
        EspiFailState.LastEspionageSucceeded = false;
        EspiFailState.ApplyEspionageOutcome(1, 2);
        if (EspiFailState.Diplomacy.Relation != 35)
        {
            std::printf("FAIL: ApplyEspionageOutcome failure must reduce relation by 15 (50 -> 35)\n");
            return 1;
        }
    }

    // ApplyDiplomaticAction: Frieden (Action 3) mit Value -10 -> Relation sinkt, innerhalb [-100, 100].
    {
        FPaxGameState DipActionState;
        DipActionState.Diplomacy.Relation = 0;
        DipActionState.ApplyDiplomaticAction(3, 0, 1, -10);
        if (DipActionState.Diplomacy.Relation != -10)
        {
            std::printf("FAIL: ApplyDiplomaticAction must decrease relation by Value (0 -> -10)\n");
            return 1;
        }

        // Begrenzung der Beziehung an [-100, 100].
        DipActionState.Diplomacy.Relation = 100;
        DipActionState.ApplyDiplomaticAction(0, 0, 1, 15); // Geschenk
        if (DipActionState.Diplomacy.Relation != 100)
        {
            std::printf("FAIL: ApplyDiplomaticAction must clamp relation to 100\n");
            return 1;
        }
        DipActionState.Diplomacy.Relation = -100;
        DipActionState.ApplyDiplomaticAction(0, 0, 1, -15);
        if (DipActionState.Diplomacy.Relation != -100)
        {
            std::printf("FAIL: ApplyDiplomaticAction must clamp relation to -100\n");
            return 1;
        }
    }

    // Task 7: Sieg (Design §2.9) – feindliche Hauptstadt erobern / Rivalen ausschalten.

    // Task 7: CheckVictoryCondition – Sieger hat eine Flotte, Besiegter keine -> Sieg.
    {
        FPaxGameState VictoryState;
        FSimFleet WinnerFleet;
        WinnerFleet.FactionId = 1;
        WinnerFleet.HullStrength = 150;
        VictoryState.Fleets.push_back(WinnerFleet);
        if (!VictoryState.CheckVictoryCondition(1, 2))
        {
            std::printf("FAIL: CheckVictoryCondition must be true when the winner has a fleet and the loser has none\n");
            return 1;
        }
    }

    // Task 7: CheckVictoryCondition – Besiegter hat noch eine Flotte -> kein Sieg.
    {
        FPaxGameState VictoryState;
        FSimFleet WinnerFleet;
        WinnerFleet.FactionId = 1;
        WinnerFleet.HullStrength = 150;
        FSimFleet LoserFleet;
        LoserFleet.FactionId = 2;
        LoserFleet.HullStrength = 150;
        VictoryState.Fleets.push_back(WinnerFleet);
        VictoryState.Fleets.push_back(LoserFleet);
        if (VictoryState.CheckVictoryCondition(1, 2))
        {
            std::printf("FAIL: CheckVictoryCondition must be false while the loser still has a fleet\n");
            return 1;
        }
    }

    // Task 7: CheckVictoryCondition – Sieger hat keine Flotte -> kein Sieg.
    {
        FPaxGameState VictoryState;
        FSimFleet LoserFleet;
        LoserFleet.FactionId = 2;
        LoserFleet.HullStrength = 150;
        VictoryState.Fleets.push_back(LoserFleet);
        if (VictoryState.CheckVictoryCondition(1, 2))
        {
            std::printf("FAIL: CheckVictoryCondition must be false when the winner has no fleet\n");
            return 1;
        }
    }

    // Task 7: KI (Design §2.10) – Angreifer mit 1,2-facher Überlegenheit greift an und besiegt.
    {
        FPaxGameState AIState;
        FSimFaction Attacker;
        Attacker.Id = 1;
        Attacker.School = 0;
        Attacker.War = 1;
        FSimFaction Defender;
        Defender.Id = 2;
        Defender.School = 1;
        Defender.War = 1;
        AIState.Factions.push_back(Attacker);
        AIState.Factions.push_back(Defender);

        FSimFleet AttackerFleet;
        AttackerFleet.Id = 1;
        AttackerFleet.FactionId = 1;
        AttackerFleet.HullClassId = 2; // Korvette „Lance"
        AttackerFleet.HullStrength = 200;
        AttackerFleet.ShieldStrength = 50;
        AttackerFleet.Modules.push_back(3); // Raketenbucht -> Taktik Halten -> x2
        FSimFleet DefenderFleet;
        DefenderFleet.Id = 2;
        DefenderFleet.FactionId = 2;
        DefenderFleet.HullClassId = 2;
        DefenderFleet.HullStrength = 100;
        DefenderFleet.ShieldStrength = 50;
        AIState.Fleets.push_back(AttackerFleet);
        AIState.Fleets.push_back(DefenderFleet);

        AIState.AIUpdate(1);

        // Nach dem Angriff ist der Verteidiger (Flotte von FactionId 2) eliminiert.
        bool DefenderAlive = false;
        for (const FSimFleet& Fleet : AIState.Fleets)
        {
            if (Fleet.FactionId == 2)
            {
                DefenderAlive = true;
            }
        }
        if (DefenderAlive)
        {
            std::printf("FAIL: AIUpdate with 1.2x advantage must defeat the defender fleet\n");
            return 1;
        }
    }

    // Task 7: KI (Design §2.10) – schwächerer Angreifer nimmt Frieden an.
    {
        FPaxGameState PeaceState;
        FSimFaction Attacker;
        Attacker.Id = 1;
        Attacker.School = 0;
        Attacker.War = 1;
        FSimFaction Defender;
        Defender.Id = 2;
        Defender.School = 1;
        Defender.War = 1;
        PeaceState.Factions.push_back(Attacker);
        PeaceState.Factions.push_back(Defender);

        FSimFleet AttackerFleet;
        AttackerFleet.Id = 1;
        AttackerFleet.FactionId = 1;
        AttackerFleet.HullClassId = 2;
        AttackerFleet.HullStrength = 50;
        AttackerFleet.ShieldStrength = 50;
        FSimFleet DefenderFleet;
        DefenderFleet.Id = 2;
        DefenderFleet.FactionId = 2;
        DefenderFleet.HullClassId = 2;
        DefenderFleet.HullStrength = 300;
        DefenderFleet.ShieldStrength = 50;
        PeaceState.Fleets.push_back(AttackerFleet);
        PeaceState.Fleets.push_back(DefenderFleet);

        PeaceState.AIUpdate(1);

        // Schwächung: 50 + neu gebaute Flotte (150) = 200 < 300 * 0.8 = 240 -> Frieden.
        if (PeaceState.Factions[0].War != 0)
        {
            std::printf("FAIL: AIUpdate must accept peace when outmatched (own strength below 80%% of enemy)\n");
            return 1;
        }
    }

    // Task 7: Self-Play (Design §2.10) – Simulator führt die geforderten Zyklen aus.
    {
        FPaxGameState SimState;
        const std::vector<int32_t> NoFactions;
        const int32_t Cycles = SimState.SimulateGame(42, 3, NoFactions);
        if (Cycles != 3)
        {
            std::printf("FAIL: SimulateGame must execute the requested number of cycles (3), got %d\n", Cycles);
            return 1;
        }
        // Zyklus-Tick: globales Forschungseinkommen 1/Zyklus (Design §2.6 – Punkte werden geteilt).
        if (SimState.Resources.ResearchPoints != 3)
        {
            std::printf("FAIL: SimulateGame must grant 1 research point per cycle (3), got %d\n", SimState.Resources.ResearchPoints);
            return 1;
        }
    }

    // Task 7: KI forscht nur im Frieden (Design §2.10) – im Krieg wird nicht geforscht.
    {
        FPaxGameState WarResearchState;
        FSimFaction WarringFaction;
        WarringFaction.Id = 1;
        WarringFaction.School = 0;
        WarringFaction.War = 1;
        WarResearchState.Factions.push_back(WarringFaction);
        WarResearchState.Resources.ResearchPoints = 10;
        WarResearchState.AIUpdate(1);
        if (WarResearchState.Research.PathAStage != 0)
        {
            std::printf("FAIL: AIUpdate must not advance research while at war\n");
            return 1;
        }
        // Im Frieden wird geforscht: 3 Punkte advancing eine Stufe des Schul-Pfads.
        WarResearchState.Factions[0].War = 0;
        WarResearchState.Resources.ResearchPoints = 10;
        WarResearchState.AIUpdate(1);
        if (WarResearchState.Research.PathAStage != 1)
        {
            std::printf("FAIL: AIUpdate must advance the school path while at peace\n");
            return 1;
        }
    }

    // Task 7: Forschungssieg (Design §2.9) – beide Forschungspfade abgeschlossen -> Sieg.
    {
        FPaxGameState ResearchVictoryState;
        FSimFleet LoserFleet;
        LoserFleet.FactionId = 2;
        LoserFleet.HullStrength = 150;
        ResearchVictoryState.Fleets.push_back(LoserFleet);
        ResearchVictoryState.Research.PathAStage = 3;
        ResearchVictoryState.Research.PathBStage = 3;
        if (!ResearchVictoryState.CheckVictoryCondition(1, 2))
        {
            std::printf("FAIL: CheckVictoryCondition must be true when both research paths are complete\n");
            return 1;
        }
    }

    // Task 7: Self-Play-Determinismus – gleicher Seed liefert denselben Endzustand.
    {
        const std::vector<int32_t> Sides = { 1, 2 };

        FPaxGameState RunA;
        FSimFaction FactionA;
        FactionA.Id = 1;
        FactionA.School = 0;
        FactionA.War = 1;
        FSimFaction FactionB;
        FactionB.Id = 2;
        FactionB.School = 1;
        FactionB.War = 1;
        RunA.Factions.push_back(FactionA);
        RunA.Factions.push_back(FactionB);
        RunA.SimulateGame(7, 40, Sides);
        const int32_t FleetsRunA = static_cast<int32_t>(RunA.Fleets.size());

        FPaxGameState RunB;
        RunB.Factions.push_back(FactionA);
        RunB.Factions.push_back(FactionB);
        RunB.SimulateGame(7, 40, Sides);
        const int32_t FleetsRunB = static_cast<int32_t>(RunB.Fleets.size());

        if (FleetsRunA != FleetsRunB || RunA.Research.PathAStage != RunB.Research.PathAStage)
        {
            std::printf("FAIL: SimulateGame with the same seed must produce identical outcomes\n");
            return 1;
        }
    }

    // Task 7: Self-Play-Balancebericht – 50 Seeds × 40 Zyklen (Plan Task 7, Step 3).
    {
        int32_t WinsFactionA = 0;
        int32_t WinsFactionB = 0;
        int32_t ResearchVictories = 0;
        int32_t UndecidedGames = 0;
        int32_t TotalCycles = 0;
        int32_t TotalFleetsA = 0;
        int32_t TotalFleetsB = 0;
        int32_t GameCount = 0;

        const std::vector<int32_t> Sides = { 1, 2 };
        for (int32_t ReportSeed = 1; ReportSeed <= 50; ++ReportSeed)
        {
            FPaxGameState PlayState;
            PlayState.Name = "SelfPlay";
            FSimFaction ConcordiaFaction;
            ConcordiaFaction.Id = 1;
            ConcordiaFaction.School = 0;
            FSimFaction KorrathFaction;
            KorrathFaction.Id = 2;
            KorrathFaction.School = 1;
            PlayState.Factions.push_back(ConcordiaFaction);
            PlayState.Factions.push_back(KorrathFaction);

            const int32_t CyclesRun = PlayState.SimulateGame(ReportSeed, 40, Sides);
            if (CyclesRun < 1 || CyclesRun > 40)
            {
                std::printf("FAIL: Self-Play seed %d returned invalid cycle count %d\n", ReportSeed, CyclesRun);
                return 1;
            }
            for (const FSimFleet& Fleet : PlayState.Fleets)
            {
                if (Fleet.HullStrength < 0)
                {
                    std::printf("FAIL: Self-Play seed %d produced a negative hull strength\n", ReportSeed);
                    return 1;
                }
            }

            int32_t FleetsA = 0;
            int32_t FleetsB = 0;
            for (const FSimFleet& Fleet : PlayState.Fleets)
            {
                if (Fleet.FactionId == 1)
                {
                    ++FleetsA;
                }
                else if (Fleet.FactionId == 2)
                {
                    ++FleetsB;
                }
            }
            const bool ResearchDone = (PlayState.Research.PathAStage >= 3 && PlayState.Research.PathBStage >= 3);
            const char* Outcome = "Unentschieden";
            if (ResearchDone)
            {
                Outcome = "Forschungssieg";
                ++ResearchVictories;
            }
            else if (FleetsB == 0 && FleetsA > 0)
            {
                Outcome = "Sieg A";
                ++WinsFactionA;
            }
            else if (FleetsA == 0 && FleetsB > 0)
            {
                Outcome = "Sieg B";
                ++WinsFactionB;
            }
            else
            {
                ++UndecidedGames;
            }

            std::printf("SelfPlay Seed %2d: Zyklen %2d | Flotten A=%2d B=%2d | Forschung %d/%d | RP %2d | %s\n",
                ReportSeed, CyclesRun, FleetsA, FleetsB, PlayState.Research.PathAStage, PlayState.Research.PathBStage, PlayState.Resources.ResearchPoints, Outcome);

            TotalCycles += CyclesRun;
            TotalFleetsA += FleetsA;
            TotalFleetsB += FleetsB;
            ++GameCount;
        }

        std::printf("Self-Play-Balancebericht: %d Spiele (50 Seeds × 40 Zyklen)\n", GameCount);
        std::printf("  Forschungssiege: %d | Siege A: %d | Siege B: %d | Unentschieden: %d\n",
            ResearchVictories, WinsFactionA, WinsFactionB, UndecidedGames);
        std::printf("  Durchschnittliche Zyklen bis Spielende: %.1f\n", static_cast<double>(TotalCycles) / GameCount);
        std::printf("  Durchschnittliche Flotten: A=%.1f B=%.1f\n",
            static_cast<double>(TotalFleetsA) / GameCount, static_cast<double>(TotalFleetsB) / GameCount);
    }

    // Task 1 (M3): Galaxie-Geometrie – Positionen deterministisch in [-1,1], Mindestabstand.
    {
        std::vector<FSimSystem> GeoA = FGalaxyGenerator::Generate(42, 8);
        std::vector<FSimSystem> GeoB = FGalaxyGenerator::Generate(42, 8);
        if (GeoA.size() != 8u)
        {
            std::printf("FAIL: Generate(42, 8) must return 8 systems\n");
            return 1;
        }
        for (std::size_t Index = 0; Index < 8u; ++Index)
        {
            if (GeoA[Index].PositionX != GeoB[Index].PositionX || GeoA[Index].PositionY != GeoB[Index].PositionY)
            {
                std::printf("FAIL: Generate must be deterministic for the same seed\n");
                return 1;
            }
            if (GeoA[Index].PositionX < -1.0f || GeoA[Index].PositionX > 1.0f ||
                GeoA[Index].PositionY < -1.0f || GeoA[Index].PositionY > 1.0f)
            {
                std::printf("FAIL: positions must be normalized to [-1, 1]\n");
                return 1;
            }
        }
        for (std::size_t I = 0; I < 8u; ++I)
        {
            for (std::size_t J = I + 1; J < 8u; ++J)
            {
                const float Dx = GeoA[I].PositionX - GeoA[J].PositionX;
                const float Dy = GeoA[I].PositionY - GeoA[J].PositionY;
                if (Dx * Dx + Dy * Dy < 0.09f) // Mindestabstand 0.3 normalisiert
                {
                    std::printf("FAIL: systems must keep a minimum normalized distance of 0.3\n");
                    return 1;
                }
            }
        }
    }

    // Task 1 (M3): Sprungrouten – zusammenhängend, keine Selbstkanten/Duplikate, deterministisch.
    {
        std::vector<FSimSystem> Systems = FGalaxyGenerator::Generate(42, 8);
        const std::vector<FSimRoute> RoutesA = FGalaxyGenerator::GenerateRoutes(Systems);
        const std::vector<FSimRoute> RoutesB = FGalaxyGenerator::GenerateRoutes(Systems);
        if (RoutesA != RoutesB || RoutesA.size() < Systems.size() - 1)
        {
            std::printf("FAIL: GenerateRoutes must be deterministic and produce at least N-1 edges\n");
            return 1;
        }
        // Id -> Index Abbildung (Ids sind fortlaufend, aber nicht garantiert 0-basiert).
        std::vector<std::vector<std::size_t>> Adjacency(Systems.size());
        std::vector<int> IdToIndex;
        for (std::size_t Index = 0; Index < Systems.size(); ++Index)
        {
            IdToIndex.resize(static_cast<std::size_t>(Systems[Index].Id) + 1, -1);
            IdToIndex[static_cast<std::size_t>(Systems[Index].Id)] = static_cast<int>(Index);
        }
        for (const FSimRoute& Route : RoutesA)
        {
            if (Route.FromSystemId == Route.ToSystemId || Route.FromSystemId > Route.ToSystemId)
            {
                std::printf("FAIL: routes must be normalized (From < To, no self loops)\n");
                return 1;
            }
            const int FromIndex = IdToIndex[static_cast<std::size_t>(Route.FromSystemId)];
            const int ToIndex = IdToIndex[static_cast<std::size_t>(Route.ToSystemId)];
            if (FromIndex < 0 || ToIndex < 0)
            {
                std::printf("FAIL: route endpoints must reference existing systems\n");
                return 1;
            }
            Adjacency[static_cast<std::size_t>(FromIndex)].push_back(ToIndex);
            Adjacency[static_cast<std::size_t>(ToIndex)].push_back(FromIndex);
        }
        // BFS-Erreichbarkeit von System 0 aus.
        std::vector<bool> Visited(Systems.size(), false);
        std::vector<std::size_t> Queue;
        Queue.push_back(0);
        Visited[0] = true;
        while (!Queue.empty())
        {
            const std::size_t Current = Queue.back();
            Queue.pop_back();
            for (std::size_t Neighbor : Adjacency[Current])
            {
                if (!Visited[Neighbor])
                {
                    Visited[Neighbor] = true;
                    Queue.push_back(Neighbor);
                }
            }
        }
        for (bool VisitedFlag : Visited)
        {
            if (!VisitedFlag)
            {
                std::printf("FAIL: route graph must be connected\n");
                return 1;
            }
        }
    }

    // Task 1 (M4): Sechs Gebäude laut Design §2.2 (Id, Energie, Einfluss, Forschung).
    {
        const int Expected[6][4] = {
            {1, 5, 1, 0},   // Energieanlage
            {2, 8, 2, 0},   // Legierungswerk
            {3, 3, 4, 0},   // Handelsstation
            {4, 4, 3, 2},   // Forschungslabor
            {5, 6, 2, 1},   // Werft
            {6, 10, 5, 0},  // Habitat
        };
        for (const auto& Row : Expected)
        {
            const FSimBuildingType* Type = FPaxGameState::GetBuildingType(Row[0]);
            if (Type == nullptr)
            {
                std::printf("FAIL: building type %d missing\n", Row[0]);
                return 1;
            }
            if (Type->EnergyCost != Row[1] || Type->InfluenceCost != Row[2] || Type->ResearchCost != Row[3])
            {
                std::printf("FAIL: building type %d wrong costs\n", Row[0]);
                return 1;
            }
        }
    }

    // Task 1 (M4): EndCycle rechnet Einkommen, Unterhalt, Energie-Zähne und Forschung.
    {
        FPaxGameState State(1, "Test");
        State.Resources.Energy = 100;
        State.Resources.Alloys = 10;
        State.Resources.Influence = 10;
        State.Resources.ResearchPoints = 0;
        State.Population.Assigned = 4;
        State.Cycle = 1;

        // Forschungslabor (Typ 4) spendet 2 Forschungspunkte pro Zyklus.
        FSimBuilding Lab;
        Lab.TypeId = 4;
        Lab.Level = 1;
        State.Buildings.push_back(Lab);

        State.EndCycle(0);

        if (State.Cycle != 2) { std::printf("FAIL: cycle must advance to 2\n"); return 1; }
        if (State.LastCycleReport.Cycle != 1) { std::printf("FAIL: report cycle must be 1\n"); return 1; }
        if (State.Resources.ResearchPoints <= 0) { std::printf("FAIL: research income must be positive\n"); return 1; }
        if (State.Resources.Energy <= 0) { std::printf("FAIL: energy stock must survive the cycle\n"); return 1; }
    }

    // Task 1 (M4): Energie hat Zähne - Defizit senkt die Flottenattacke.
    {
        FPaxGameState State(2, "Broke");
        State.Resources.Energy = 0;   // Einkommen 10, Unterhalt 20*2 = 40 -> Defizit
        State.Population.Assigned = 20;
        State.EndCycle(0);
        if (!State.LastCycleReport.bEnergyShort) { std::printf("FAIL: energy shortage must be reported\n"); return 1; }
        if (State.EnergyToothAttackPenalty <= 0.0f) { std::printf("FAIL: energy teeth must apply a penalty\n"); return 1; }
    }

    std::printf("PaxSimTest: ALL CHECKS PASSED\n");
    return 0;
}

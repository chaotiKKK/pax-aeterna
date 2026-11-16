#include "PaxSession.h"

#include "PaxNetLibrary.h"
#include "FPaxNetTypes.h"

#include "Logging/LogMacros.h"

void UPaxSessionSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	EnsureFactions();
}

void UPaxSessionSubsystem::EnsureFactions()
{
	if (State.Factions.size() >= 2u)
	{
		return;
	}

	State.Factions.clear();

	// Design §2.7: Concordia (Republik) und Korrath (Militärblock).
	FSimFaction FactionConcordia;
	FactionConcordia.Id = 0;
	FactionConcordia.School = 0; // Flux
	FactionConcordia.Edict = 0;
	State.Factions.push_back(FactionConcordia);

	FSimFaction FactionKorrath;
	FactionKorrath.Id = 1;
	FactionKorrath.School = 1; // Aegis
	FactionKorrath.Edict = 0;
	State.Factions.push_back(FactionKorrath);

	State.Diplomacy.FactionIdA = 0;
	State.Diplomacy.FactionIdB = 1;
	State.Diplomacy.Relation = 0;

	// Task 1 (M5): Startflotten – auch ohne StartNewGame (Session-Initialize) verfuegbar.
	State.SpawnStartingFleets();
}

void UPaxSessionSubsystem::StartNewGame(int32 Seed, int32 InPlayerFactionId)
{
	State = FPaxGameState(1, "Pax");
	State.Cycle = 1;
	PlayerFactionId = InPlayerFactionId;
	NextDesignId = 1;
	EnsureFactions();

	// Task 1 (M5): Startflotten, damit das Gefecht sofort gespielt werden kann.
	State.SpawnStartingFleets();

	UE_LOG(LogTemp, Log, TEXT("PaxSession: neues Spiel (Seed %d, Spieler-Fraktion %d, Flotten %d)"),
		Seed, PlayerFactionId, State.Fleets.size());
}

void UPaxSessionSubsystem::EndCycle()
{
	State.EndCycle(PlayerFactionId);
	UE_LOG(LogTemp, Log, TEXT("PaxSession: Zyklus %d abgeschlossen (E %d, L %d, I %d, F %d)"),
		State.LastCycleReport.Cycle,
		State.Resources.Energy,
		State.Resources.Alloys,
		State.Resources.Influence,
		State.Resources.ResearchPoints);
}

bool UPaxSessionSubsystem::Build(int32 SystemId, int32 BuildingTypeId)
{
	const FSimBuildingType* Type = FPaxGameState::GetBuildingType(BuildingTypeId);
	if (Type == nullptr)
	{
		UE_LOG(LogTemp, Warning, TEXT("PaxSession: unbekannter Gebaeudetyp %d"), BuildingTypeId);
		return false;
	}

	FSimBuilding Building;
	Building.TypeId = BuildingTypeId;
	Building.Level = 1;
	State.Buildings.push_back(Building);

	UE_LOG(LogTemp, Log, TEXT("PaxSession: Gebaeude %d in System %d gebaut"), BuildingTypeId, SystemId);
	return true;
}

bool UPaxSessionSubsystem::ChooseResearch(int32 PathId, int32 DecisionId)
{
	if (PathId < 0 || PathId > 1)
	{
		return false;
	}

	State.ChooseResearchDecision(PathId, DecisionId);
	UE_LOG(LogTemp, Log, TEXT("PaxSession: Forschungsentscheidung Pfad %d -> %d"), PathId, DecisionId);
	return true;
}

bool UPaxSessionSubsystem::SetDesign(int32 HullClassId, const TArray<int32>& ModuleIds)
{
	FSimDesign Design;
	Design.Id = NextDesignId++;
	Design.HullClassId = HullClassId;
	for (const int32 ModuleId : ModuleIds)
	{
		Design.ModuleIds.push_back(ModuleId);
	}
	State.Designs.push_back(Design);

	UE_LOG(LogTemp, Log, TEXT("PaxSession: Design %d (Rumpf %d, %d Module) gespeichert"),
		Design.Id, HullClassId, ModuleIds.Num());
	return true;
}

bool UPaxSessionSubsystem::DiplomacyAction(int32 Action, int32 FactionB, int32 Value)
{
	State.ApplyDiplomaticAction(Action, PlayerFactionId, FactionB, Value);
	UE_LOG(LogTemp, Log, TEXT("PaxSession: Diplomatie %d gegen Fraktion %d (Wert %d)"),
		Action, FactionB, Value);
	return true;
}

FString UPaxSessionSubsystem::GetResourceLine() const
{
	return FString::Printf(TEXT("E %d  L %d  I %d  F %d"),
		State.Resources.Energy,
		State.Resources.Alloys,
		State.Resources.Influence,
		State.Resources.ResearchPoints);
}

bool UPaxSessionSubsystem::ApplySnapshot(const FPaxNetSnapshot& Snapshot)
{
	if (Snapshot.ProtocolVersion != UPaxNetLibrary::ProtocolVersion)
	{
		UE_LOG(LogTemp, Warning, TEXT("PaxNet: unbekannte Protokollversion %d (erwartet %d)"),
			Snapshot.ProtocolVersion, UPaxNetLibrary::ProtocolVersion);
		return false;
	}

	State.Cycle = Snapshot.Cycle;
	State.Resources.Energy = Snapshot.Energy;
	State.Resources.Alloys = Snapshot.Alloys;
	State.Resources.Influence = Snapshot.Influence;
	State.Resources.ResearchPoints = Snapshot.ResearchPoints;
	State.Population.Assigned = Snapshot.PopulationAssigned;
	State.Population.Capacity = Snapshot.PopulationCapacity;

	State.Buildings = Snapshot.Buildings;
	State.Fleets = Snapshot.Fleets;
	State.Factions = Snapshot.Factions;
	State.Diplomacy = Snapshot.Diplomacy;
	State.Research = Snapshot.Research;
	State.Designs = Snapshot.Designs;

	State.EnergyToothAttackPenalty = Snapshot.EnergyToothAttackPenalty;

	UE_LOG(LogTemp, Log, TEXT("PaxNet: Snapshot angewandt (Zyklus %d, %d Flotten, %d Gebaeude)"),
		Snapshot.Cycle, Snapshot.Fleets.size(), Snapshot.Buildings.size());
	return true;
}

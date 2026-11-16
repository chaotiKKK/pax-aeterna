#include "PaxNetLibrary.h"

#include "FPaxGameState.h"

FPaxNetSnapshot UPaxNetLibrary::ToSnapshot(const FPaxGameState& State)
{
	FPaxNetSnapshot Snapshot;
	Snapshot.ProtocolVersion = ProtocolVersion;
	Snapshot.HostPlayerIndex = 0;
	Snapshot.Cycle = State.Cycle;
	Snapshot.ActiveFactionId = 0;

	Snapshot.Energy = State.Resources.Energy;
	Snapshot.Alloys = State.Resources.Alloys;
	Snapshot.Influence = State.Resources.Influence;
	Snapshot.ResearchPoints = State.Resources.ResearchPoints;

	Snapshot.PopulationAssigned = State.Population.Assigned;
	Snapshot.PopulationCapacity = State.Population.Capacity;

	Snapshot.Buildings = State.Buildings;
	Snapshot.Fleets = State.Fleets;
	Snapshot.Factions = State.Factions;
	Snapshot.Diplomacy = State.Diplomacy;
	Snapshot.Research = State.Research;
	Snapshot.Designs = State.Designs;

	Snapshot.EnergyToothAttackPenalty = State.EnergyToothAttackPenalty;

	return Snapshot;
}

bool UPaxNetLibrary::ValidateCommand(const FPaxNetSnapshot& Snapshot, int32 Command, int32 FactionId, int32 FactionB)
{
	if (Snapshot.ProtocolVersion != ProtocolVersion)
	{
		return false;
	}
	if (FactionId < 0)
	{
		return false;
	}

	// Fraktion muss im Snapshot existieren (Host-Autoritaet).
	bool bFactionKnown = false;
	for (const FSimFaction& Faction : Snapshot.Factions)
	{
		if (Faction.Id == FactionId)
		{
			bFactionKnown = true;
			break;
		}
	}
	if (!bFactionKnown)
	{
		return false;
	}

	switch (Command)
	{
	case FPaxNetSnapshot::Cmd_None:
		return false;
	case FPaxNetSnapshot::Cmd_Build:
	case FPaxNetSnapshot::Cmd_ChooseResearch:
	case FPaxNetSnapshot::Cmd_SetDesign:
	case FPaxNetSnapshot::Cmd_EndCycle:
		// Nur die aktive Fraktion darf bauen/forschen/entwerfen/enden.
		return FactionId == Snapshot.ActiveFactionId;
	case FPaxNetSnapshot::Cmd_Battle:
	case FPaxNetSnapshot::Cmd_Diplomacy:
		// Gegner (FactionB) muss existieren und darf nicht man selbst sein.
		if (FactionB < 0 || FactionB == FactionId)
		{
			return false;
		}
		for (const FSimFaction& Faction : Snapshot.Factions)
		{
			if (Faction.Id == FactionB)
			{
				return true;
			}
		}
		return false;
	case FPaxNetSnapshot::Cmd_SetPlayerFaction:
		return FactionId == Snapshot.HostPlayerIndex;
	default:
		return false;
	}
}
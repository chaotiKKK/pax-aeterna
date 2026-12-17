#pragma once

#include "CoreMinimal.h"
#include "FPaxCampaign.h"
#include "PaxCampaignNetCommand.generated.h"

/** Only command arguments cross the wire; the server supplies the sender's empire. */
USTRUCT()
struct PAXGAME_API FPaxCampaignNetCommand
{
	GENERATED_BODY()
	UPROPERTY() int32 Kind = 0;
	UPROPERTY() int32 PlanetId = 0;
	UPROPERTY() int32 DefinitionId = 0;
	UPROPERTY() int32 DesignId = 0;
	UPROPERTY() int32 Revision = 0;
	UPROPERTY() int32 ShipId = 0;
	UPROPERTY() TArray<int32> ShipIds;
	UPROPERTY() TArray<int32> WaypointSystemIds;
	UPROPERTY() uint64 CampaignGeneration = 0;
	UPROPERTY() int32 DestinationSystemId = 0;
	UPROPERTY() int32 TargetShipId = 0;
	UPROPERTY() int32 X = 0;
	UPROPERTY() int32 Y = 0;
	UPROPERTY() FString Name;
	UPROPERTY() int32 HullId = 2;
	UPROPERTY() int32 CoreId = 6;
	UPROPERTY() TArray<int32> ModuleIds;
	UPROPERTY() int32 Tactic = 0;
	UPROPERTY() int32 BattleId = 0;

	static FPaxCampaignNetCommand FromDomain(const FPaxCampaignCommand& Command, uint64 Generation = 0);
	FPaxCampaignCommand ToDomain(int32 AssignedEmpireId) const;
	bool IsWellFormed() const;
	bool IsForCampaignGeneration(uint64 AuthorityGeneration) const;

private:
	bool IsFleetRoute() const;
};

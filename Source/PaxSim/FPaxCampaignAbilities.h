#pragma once
#include <cstdint>
#include <string>
#include <vector>
#ifndef PAXSIM_API
#define PAXSIM_API
#endif

enum class EPaxAbilityTarget : int32_t { AnyPlanet, OwnPlanet, EnemyPlanet, OwnShip, EnemyShip, Empire };
enum class EPaxCampaignAbility : int32_t
{
    AnalyzePlanet=8000, Terraform, ConstructPlanet, Sabotage, StealTechnology,
    FleetSabotage, MindControl, BombardPlanet, DestroyPlanet, OfferContact,
    OfferTrade, OfferAlliance, OfferFederation, AcceptDiplomacy, DeclareWar,
    ShareTechnology, ResourceTrade, FieldRepair, Resupply, InvadePlanet, IntegratePlanet,
    SendGift
};
struct FPaxCampaignAbilityDefinition
{
    int32_t Id=0;
    std::string Key,Name,Description,RequiredStatKey;
    int64_t RequiredValue=1;
    EPaxAbilityTarget Target=EPaxAbilityTarget::AnyPlanet;
    int32_t EnergyCost=0,AlloyCost=0,InfluenceCost=0,CooldownTicks=0;
    bool RequiresSourceShip=false;
};
/** Ability command: DefinitionId=ability, PlanetId/TargetShipId=target,
 * ShipId=source, X=target empire, Y=technology ID or trade amount. */
class PAXSIM_API FPaxCampaignAbilityCatalog
{
public:
    static const std::vector<FPaxCampaignAbilityDefinition>& Definitions();
    static const FPaxCampaignAbilityDefinition* Find(int32_t Id);
};

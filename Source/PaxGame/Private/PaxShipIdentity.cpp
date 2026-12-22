#include "PaxShipIdentity.h"

#include "FPaxCampaign.h"

namespace
{
const TCHAR* Callsigns[] = {
    TEXT("Vigil"), TEXT("Aurora"), TEXT("Komet"), TEXT("Bastion"), TEXT("Nova"), TEXT("Greif"),
    TEXT("Klinge"), TEXT("Horizont"), TEXT("Zenit"), TEXT("Falke"), TEXT("Anker"), TEXT("Pulsar"),
    TEXT("Wache"), TEXT("Sturm"), TEXT("Merkur"), TEXT("Aegis"), TEXT("Lanze"), TEXT("Kaskade"),
    TEXT("Orkan"), TEXT("Leitstern"), TEXT("Funke"), TEXT("Schild"), TEXT("Pfad"), TEXT("Gipfel")
};
}

FString FPaxShipIdentity::Callsign(int32 ShipId, int32 OwnerEmpireId, int32 HullId)
{
    const uint32 Mixed = static_cast<uint32>(ShipId) * 2654435761u
        ^ static_cast<uint32>(OwnerEmpireId + 3) * 40503u
        ^ static_cast<uint32>(HullId + 11) * 2654435761u;
    return Callsigns[(Mixed >> 8) % UE_ARRAY_COUNT(Callsigns)];
}

FString FPaxShipIdentity::CallsignFor(const FPaxCampaign& Domain, int32 ShipId)
{
    const auto* Ship = Domain.FindShip(ShipId);
    if (!Ship) { return Callsign(ShipId, 0, 0); }
    const auto* Design = Domain.FindDesign(Ship->DesignId, Ship->DesignRevision);
    return Callsign(ShipId, Ship->OwnerEmpireId, Design ? Design->HullId : Ship->DesignId);
}

EPaxShipVeterancy FPaxShipIdentity::VeterancyRank(int32 Battles, int32 Wins, int32 Survived, int32 Kills)
{
    if (Battles <= 0) { return EPaxShipVeterancy::Recruit; }
    if (Battles >= 6 && Wins >= 4 && Kills >= 5 && Survived >= 3) { return EPaxShipVeterancy::Ace; }
    if (Battles >= 3 && Wins >= 2 && (Kills >= 2 || Survived >= 2)) { return EPaxShipVeterancy::Veteran; }
    return EPaxShipVeterancy::Seasoned;
}

FPaxShipVeteranRecord FPaxShipIdentity::VeteranRecord(const FPaxCampaign& Domain, int32 ShipId)
{
    FPaxShipVeteranRecord Record;
    for (const auto& Report : Domain.GetBattleReports())
    {
        for (const auto& Participant : Report.Participants)
        {
            if (Participant.ShipId != ShipId) { continue; }
            ++Record.Battles;
            Record.Wins += Report.WinnerEmpireId == Participant.OwnerEmpireId ? 1 : 0;
            Record.Survived += !Participant.bDestroyed && !Participant.bCaptured ? 1 : 0;
            Record.Kills += Participant.Kills;
            Record.DamageDealt += Participant.ShieldDamageDealt + Participant.HullDamageDealt;
            Record.DamageTaken += Participant.DamageTaken;
            break;
        }
    }
    Record.Rank = VeterancyRank(Record.Battles, Record.Wins, Record.Survived, Record.Kills);
    return Record;
}

FString FPaxShipIdentity::RankLabel(EPaxShipVeterancy Rank)
{
    switch (Rank)
    {
    case EPaxShipVeterancy::Seasoned: return FPaxLocalization::Translate(TEXT("Erprobt"));
    case EPaxShipVeterancy::Veteran: return FPaxLocalization::Translate(TEXT("Veteran"));
    case EPaxShipVeterancy::Ace: return FPaxLocalization::Translate(TEXT("As"));
    default: return FPaxLocalization::Translate(TEXT("Rekrut"));
    }
}

FString FPaxShipIdentity::Label(const FPaxCampaign& Domain, int32 ShipId, const FString& ShipClass)
{
    const FString Call = CallsignFor(Domain, ShipId);
    const EPaxShipVeterancy Rank = VeteranRecord(Domain, ShipId).Rank;
    const FString Base = FString::Printf(TEXT("%s „%s“"), *ShipClass, *Call);
    return Rank == EPaxShipVeterancy::Recruit ? Base : FString::Printf(TEXT("%s · %s"), *Base, *RankLabel(Rank));
}

FString FPaxShipIdentity::IdentityLine(const FPaxCampaign& Domain, int32 ShipId)
{
    const FString Call = CallsignFor(Domain, ShipId);
    const FPaxShipVeteranRecord Record = VeteranRecord(Domain, ShipId);
    if (Record.Battles == 0)
    {
        return FString::Printf(TEXT("„%s“ · %s · %s"), *Call, *RankLabel(Record.Rank),
            *FPaxLocalization::Translate(TEXT("noch kein Gefecht")));
    }
    const FString Stats = FPaxLocalization::Format(
        TEXT("%d Einsätze · %d Siege · %d Abschüsse · %llu Schaden"),
        Record.Battles, Record.Wins, Record.Kills, static_cast<unsigned long long>(Record.DamageDealt));
    return FString::Printf(TEXT("„%s“ · %s · %s"), *Call, *RankLabel(Record.Rank), *Stats);
}

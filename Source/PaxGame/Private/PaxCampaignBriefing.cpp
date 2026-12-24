#include "PaxCampaignBriefing.h"
#include "PaxCampaignDiplomacy.h"
#include "PaxCampaignGoal.h"
#include "PaxUiTheme.h"
#include "FPaxCampaignAbilities.h"

#include <cmath>

namespace
{
    FString SystemName(const FPaxCampaign& Domain, int32 SystemId)
    {
        if (const auto* System = Domain.FindSystem(SystemId))
        {
            return UTF8_TO_TCHAR(System->Name.c_str());
        }
        return SystemId > 0 ? FString::Printf(TEXT("System #%d"), SystemId) : FString();
    }

    FString PlanetName(const FPaxCampaign& Domain, int32 PlanetId, int32 FallbackSystemId = 0)
    {
        if (const auto* Planet = Domain.FindPlanet(PlanetId))
        {
            return FString::Printf(TEXT("%s %d"), *SystemName(Domain, Planet->SystemId), Planet->OrbitIndex + 1);
        }
        const FString System = SystemName(Domain, FallbackSystemId);
        return !System.IsEmpty() ? System : FString::Printf(TEXT("Planet #%d"), PlanetId);
    }

    FString TechName(const FPaxCampaign&, int32 TechId)
    {
        if (const auto* Tech = FPaxCampaignCatalog::Tech(TechId))
        {
            return UTF8_TO_TCHAR(Tech->Name.c_str());
        }
        return FString::Printf(TEXT("Projekt #%d"), TechId);
    }

    FString BuildingName(const FPaxCampaign&, int32 BuildingId)
    {
        if (const auto* Building = FPaxCampaignCatalog::Building(BuildingId))
        {
            return UTF8_TO_TCHAR(Building->Name.c_str());
        }
        return FString::Printf(TEXT("Gebäude #%d"), BuildingId);
    }

    FString ShipName(const FPaxCampaign& Domain, int32 ShipId)
    {
        if (const auto* Ship = Domain.FindShip(ShipId))
        {
            if (const auto* Design = Domain.FindDesign(Ship->DesignId, Ship->DesignRevision))
            {
                return UTF8_TO_TCHAR(Design->Name.c_str());
            }
        }
        return FString::Printf(TEXT("Schiff #%d"), ShipId);
    }

    bool IsInActiveBattle(const FPaxCampaignState& State, const FPaxCampaignShip& Ship)
    {
        if (Ship.BattleId <= 0)
        {
            return false;
        }
        for (const auto& Battle : State.Battles)
        {
            if (Battle.Id == Ship.BattleId && Battle.bActive)
            {
                return true;
            }
        }
        return false;
    }

    bool IsColonyShip(const FPaxCampaign& Domain, const FPaxCampaignShip& Ship)
    {
        const auto* Design = Domain.FindDesign(Ship.DesignId, Ship.DesignRevision);
        if (!Design)
        {
            return false;
        }
        if (Design->HullId == 1)
        {
            return true;
        }
        const auto* Hull = Domain.GetHullDefinition(Design->HullId);
        return Hull && (Hull->Key == "sh_kolonie" || Hull->Key == "sh_org_samenkapsel" || Hull->Key == "sh_kri_garten");
    }

    double SystemDistanceSquared(const FPaxCampaign& Domain, int32 SystemA, int32 SystemB)
    {
        const auto* A = Domain.FindSystem(SystemA);
        const auto* B = Domain.FindSystem(SystemB);
        if (!A || !B)
        {
            return TNumericLimits<double>::Max();
        }
        const double DX = static_cast<double>(A->X) - static_cast<double>(B->X);
        const double DY = static_cast<double>(A->Y) - static_cast<double>(B->Y);
        return DX * DX + DY * DY;
    }

    bool IsMilitaryEvent(EPaxCampaignEventKind Kind)
    {
        switch (Kind)
        {
        case EPaxCampaignEventKind::BattleStarted:
        case EPaxCampaignEventKind::BattleEnded:
        case EPaxCampaignEventKind::ShipDestroyed:
        case EPaxCampaignEventKind::FlagshipLost:
        case EPaxCampaignEventKind::JumpDetected:
        case EPaxCampaignEventKind::AbilityExecuted:
        case EPaxCampaignEventKind::AbilityFailed:
            return true;
        default:
            return false;
        }
    }

    PaxChronicle::EPaxChronicleFilter CategoryFor(EPaxCampaignEventKind Kind)
    {
        if (Kind == EPaxCampaignEventKind::ResearchCompleted)
        {
            return PaxChronicle::EPaxChronicleFilter::Research;
        }
        if (IsMilitaryEvent(Kind))
        {
            return PaxChronicle::EPaxChronicleFilter::Military;
        }
        return PaxChronicle::EPaxChronicleFilter::Empire;
    }

    FString EventTitle(EPaxCampaignEventKind Kind)
    {
        switch (Kind)
        {
        case EPaxCampaignEventKind::ResearchCompleted: return TEXT("Forschung abgeschlossen");
        case EPaxCampaignEventKind::BuildingCompleted: return TEXT("Gebäude fertig");
        case EPaxCampaignEventKind::ShipCompleted: return TEXT("Schiff fertig");
        case EPaxCampaignEventKind::RefitCompleted: return TEXT("Umrüstung fertig");
        case EPaxCampaignEventKind::Colonized: return TEXT("Kolonie gegründet");
        case EPaxCampaignEventKind::Arrived: return TEXT("Flotte angekommen");
        case EPaxCampaignEventKind::BattleStarted: return TEXT("Gefecht begonnen");
        case EPaxCampaignEventKind::BattleEnded: return TEXT("Gefecht beendet");
        case EPaxCampaignEventKind::ShipDestroyed: return TEXT("Schiff verloren");
        case EPaxCampaignEventKind::FlagshipLost: return TEXT("Kommandoschiff verloren");
        case EPaxCampaignEventKind::AbilityExecuted: return TEXT("Strategischer Befehl ausgeführt");
        case EPaxCampaignEventKind::AbilityFailed: return TEXT("Strategischer Befehl gescheitert");
        case EPaxCampaignEventKind::DiplomacyChanged: return TEXT("Diplomatischer Status geändert");
        case EPaxCampaignEventKind::JumpDetected: return TEXT("Fremder Sprung erkannt");
        case EPaxCampaignEventKind::FrontierCrisis: return TEXT("Frontier-Krise");
        case EPaxCampaignEventKind::FrontierResolved: return TEXT("Frontier entschieden");
        case EPaxCampaignEventKind::FreePortDelivery: return TEXT("Freihafen-Lieferung");
        case EPaxCampaignEventKind::FreePortRaid: return TEXT("Freihafen-Raid");
        case EPaxCampaignEventKind::CampaignGoalWarning: return TEXT("Partieziel in Reichweite");
        case EPaxCampaignEventKind::DecisionEventOpened: return TEXT("Ereignis: Entscheidung nötig");
        case EPaxCampaignEventKind::DecisionEventResolved: return TEXT("Ereignis entschieden");
        case EPaxCampaignEventKind::DiscoverySiteFound: return TEXT("Entdeckungsziel entdeckt");
        case EPaxCampaignEventKind::DiscoveryResolved: return TEXT("Entdeckungsziel entschieden");
        default: return TEXT("Ereignis");
        }
    }

    bool EventHasPlayerBattle(const FPaxCampaign& Domain, const FPaxCampaignEvent& Event, int32 PlayerEmpireId)
    {
        if (const auto* Report = Domain.GetBattleReport(Event.EntityId))
        {
            for (const auto& Participant : Report->Participants)
            {
                if (Participant.OwnerEmpireId == PlayerEmpireId)
                {
                    return true;
                }
            }
        }
        if (const auto* Battle = Domain.FindBattle(Event.EntityId))
        {
            for (int32 ShipId : Battle->ShipIds)
            {
                if (const auto* Ship = Domain.FindShip(ShipId))
                {
                    if (Ship->OwnerEmpireId == PlayerEmpireId)
                    {
                        return true;
                    }
                }
            }
        }
        return false;
    }

    bool IsPlayerRelevantEvent(const FPaxCampaign& Domain, const FPaxCampaignEvent& Event, int32 PlayerEmpireId)
    {
        if (Event.EmpireId == PlayerEmpireId || Event.EmpireId < 0)
        {
            return true;
        }
        // BattleEnded carries the winner empire. An enemy victory over the player is
        // still part of the player's chronicle, so check the actual participants.
        return Event.Kind == EPaxCampaignEventKind::BattleEnded && EventHasPlayerBattle(Domain, Event, PlayerEmpireId);
    }

    int32 FindPlayerBattleId(const FPaxCampaign& Domain, const FPaxCampaignEvent& Event)
    {
        if (Event.Kind != EPaxCampaignEventKind::BattleStarted && Event.Kind != EPaxCampaignEventKind::BattleEnded)
        {
            return 0;
        }
        return Event.EntityId;
    }

    FString ChronicleDetail(const FPaxCampaign& Domain, const FPaxCampaignEvent& Event, int32 PlayerEmpireId)
    {
        const FString Where = Event.SystemId > 0 ? SystemName(Domain, Event.SystemId) : FString();
        switch (Event.Kind)
        {
        case EPaxCampaignEventKind::ResearchCompleted:
            return FString::Printf(TEXT("Forschung: %s"), *TechName(Domain, Event.EntityId));
        case EPaxCampaignEventKind::BuildingCompleted:
        {
            const FString Building = BuildingName(Domain, Event.EntityId);
            return Where.IsEmpty() ? Building : FString::Printf(TEXT("%s in %s"), *Building, *Where);
        }
        case EPaxCampaignEventKind::ShipCompleted:
        {
            const FString Ship = ShipName(Domain, Event.EntityId);
            return Where.IsEmpty() ? Ship : FString::Printf(TEXT("%s in %s"), *Ship, *Where);
        }
        case EPaxCampaignEventKind::RefitCompleted:
        {
            const FString Ship = ShipName(Domain, Event.EntityId);
            return Where.IsEmpty() ? FString::Printf(TEXT("%s umgerüstet"), *Ship)
                : FString::Printf(TEXT("%s in %s umgerüstet"), *Ship, *Where);
        }
        case EPaxCampaignEventKind::Colonized:
        {
            const FString Planet = PlanetName(Domain, Event.EntityId, Event.SystemId);
            return FString::Printf(TEXT("Kolonie auf %s gegründet"), *Planet);
        }
        case EPaxCampaignEventKind::Arrived:
        {
            const FString Ship = ShipName(Domain, Event.EntityId);
            return Where.IsEmpty() ? Ship : FString::Printf(TEXT("%s in %s angekommen"), *Ship, *Where);
        }
        case EPaxCampaignEventKind::BattleStarted:
            return Where.IsEmpty() ? FString::Printf(TEXT("Gefecht #%d"), Event.EntityId)
                : FString::Printf(TEXT("Gefecht #%d in %s"), Event.EntityId, *Where);
        case EPaxCampaignEventKind::BattleEnded:
        {
            const auto* Report = Domain.GetBattleReport(Event.EntityId);
            const auto* Battle = Domain.FindBattle(Event.EntityId);
            int32 Winner = -2;
            int32 BattleSystem = Event.SystemId;
            if (Report)
            {
                Winner = Report->WinnerEmpireId;
                if (BattleSystem <= 0) { BattleSystem = Report->SystemId; }
            }
            else if (Battle)
            {
                Winner = Battle->WinnerEmpireId;
                if (BattleSystem <= 0) { BattleSystem = Battle->SystemId; }
            }
            const TCHAR* Result = Winner == PlayerEmpireId ? TEXT("Sieg")
                : Winner < 0 ? (Winner == -1 ? TEXT("Unentschieden") : TEXT("Beendet"))
                : TEXT("Niederlage");
            const FString Place = BattleSystem > 0 ? SystemName(Domain, BattleSystem) : Where;
            return Place.IsEmpty() ? FString::Printf(TEXT("Gefecht #%d: %s"), Event.EntityId, Result)
                : FString::Printf(TEXT("Gefecht #%d in %s: %s"), Event.EntityId, *Place, Result);
        }
        case EPaxCampaignEventKind::ShipDestroyed:
        {
            const FString Ship = ShipName(Domain, Event.EntityId);
            return Where.IsEmpty() ? FString::Printf(TEXT("%s verloren"), *Ship)
                : FString::Printf(TEXT("%s in %s verloren"), *Ship, *Where);
        }
        case EPaxCampaignEventKind::FlagshipLost:
            return Where.IsEmpty() ? FString::Printf(TEXT("Kommandoschiff #%d verloren"), Event.EntityId)
                : FString::Printf(TEXT("Kommandoschiff #%d in %s verloren"), Event.EntityId, *Where);
        case EPaxCampaignEventKind::JumpDetected:
            return Where.IsEmpty() ? TEXT("Fremder Sprung erkannt")
                : FString::Printf(TEXT("Fremder Sprung nach %s erkannt"), *Where);
        case EPaxCampaignEventKind::AbilityExecuted:
        case EPaxCampaignEventKind::AbilityFailed:
        {
            const auto* Ability = FPaxCampaignAbilityCatalog::Find(Event.EntityId);
            const FString Name = Ability ? UTF8_TO_TCHAR(Ability->Name.c_str())
                : FString::Printf(TEXT("Befehl #%d"), Event.EntityId);
            const TCHAR* Result = Event.Kind == EPaxCampaignEventKind::AbilityExecuted ? TEXT("ausgeführt") : TEXT("gescheitert");
            return Where.IsEmpty() ? FString::Printf(TEXT("%s: %s"), *Name, Result)
                : FString::Printf(TEXT("%s in %s: %s"), *Name, *Where, Result);
        }
        case EPaxCampaignEventKind::DiplomacyChanged:
        {
            if (!Where.IsEmpty()) { return FString::Printf(TEXT("Diplomatischer Status in %s geändert"), *Where); }
            const int32 OtherId = Event.EntityId - 1;
            const auto* Other = Domain.FindEmpire(OtherId);
            const auto* Relation = Domain.FindRelation(Event.EmpireId, OtherId);
            if (OtherId >= 0 && OtherId != Event.EmpireId && Other && Relation)
            {
                return FPaxLocalization::Format(TEXT("Beziehung zu %s: %d / 100 · %s · %s"),
                    UTF8_TO_TCHAR(Other->Race.Name.c_str()), Relation->Value,
                    *PaxDiplomacy::LevelName(Relation->Level), *PaxDiplomacy::ResultSummary(*Relation));
            }
            return TEXT("Diplomatischer Status geändert");
        }
        case EPaxCampaignEventKind::FrontierCrisis:
            return Where.IsEmpty() ? TEXT("Die Frontier-Kolonie braucht eine Entscheidung.")
                : FString::Printf(TEXT("Entscheidung für die Frontier-Kolonie in %s nötig."), *Where);
        case EPaxCampaignEventKind::FrontierResolved:
            return Where.IsEmpty() ? TEXT("Die Frontier-Krise wurde entschieden.")
                : FString::Printf(TEXT("Die Frontier-Krise in %s wurde entschieden."), *Where);
        case EPaxCampaignEventKind::FreePortDelivery:
            return Where.IsEmpty() ? TEXT("Lieferung aus dem Freihafen eingetroffen.")
                : FString::Printf(TEXT("Lieferung aus dem Freihafen in %s eingetroffen."), *Where);
        case EPaxCampaignEventKind::FreePortRaid:
            return Where.IsEmpty() ? TEXT("Raid auf den Freihafen-Korridor.")
                : FString::Printf(TEXT("Raid auf den Freihafen-Korridor in %s."), *Where);
        case EPaxCampaignEventKind::CampaignGoalWarning:
            return Event.EntityId >= 2 ? TEXT("Partieziel: Kurz vor dem Ziel (90 %).")
                : TEXT("Partieziel: Fast erreicht (75 %).");
        case EPaxCampaignEventKind::DecisionEventOpened:
        case EPaxCampaignEventKind::DecisionEventResolved:
        {
            const auto* Definition = Domain.GetDecisionEventDefinition(Event.EntityId);
            const FString Title = Definition ? UTF8_TO_TCHAR(Definition->Title.c_str())
                : FString::Printf(TEXT("Ereignis #%d"), Event.EntityId);
            if (Event.Kind == EPaxCampaignEventKind::DecisionEventOpened)
            {
                return FString::Printf(TEXT("Entscheidung nötig: %s."), *Title);
            }
            if (const auto* Entry = Domain.FindDecisionEvent(Event.EntityId))
            {
                if (Definition)
                {
                    for (const auto& Option : Definition->Options)
                    {
                        if (Option.Id == Entry->ChosenOption)
                        {
                            return FString::Printf(TEXT("Entschieden: %s · %s."), *Title,
                                UTF8_TO_TCHAR(Option.Label.c_str()));
                        }
                    }
                }
            }
            return FString::Printf(TEXT("Entschieden: %s."), *Title);
        }
        case EPaxCampaignEventKind::DiscoverySiteFound:
            return Where.IsEmpty() ? TEXT("Ein Schiff hat ein Entdeckungsziel in Sensorreichweite aufgedeckt.")
                : FString::Printf(TEXT("Ein Schiff hat in %s ein Entdeckungsziel aufgedeckt."), *Where);
        case EPaxCampaignEventKind::DiscoveryResolved:
            return Where.IsEmpty() ? TEXT("Entdeckungsziel entschieden.")
                : FString::Printf(TEXT("Entdeckungsziel in %s entschieden."), *Where);
        default:
            return FString::Printf(TEXT("Ereignis #%d"), Event.EntityId);
        }
    }
}

namespace PaxBriefing
{
    TArray<FPaxBriefingItem> BuildBriefing(const FPaxCampaign& Domain, int32 PlayerEmpireId, int32 MaxItems)
    {
        struct FScoredItem
        {
            FPaxBriefingItem Item;
            int32 Rank = 0;
            int32 SubKey = 0;
        };

        TArray<FPaxBriefingItem> Result;
        if (MaxItems <= 0)
        {
            return Result;
        }
        const FPaxCampaignState& State = Domain.GetState();
        const FPaxCampaignEmpire* Empire = Domain.FindEmpire(PlayerEmpireId);
        if (!State.bActive || !Empire)
        {
            return Result;
        }

        TArray<FScoredItem> Scored;
        const auto Add = [&Scored](FPaxBriefingItem Item, int32 Rank, int32 SubKey)
        {
            FScoredItem Entry;
            Entry.Item = MoveTemp(Item);
            Entry.Rank = Rank;
            Entry.SubKey = SubKey;
            Scored.Add(MoveTemp(Entry));
        };

        // 0. An open decision event waits for an answer and pauses the campaign.
        if (PlayerEmpireId == State.PlayerEmpireId)
        {
            if (const auto* Open = Domain.FindOpenDecisionEvent())
            {
                const auto* Definition = Domain.GetDecisionEventDefinition(Open->EventId);
                FPaxBriefingItem Item;
                Item.Kind = EPaxBriefingKind::DecisionEvent;
                Item.Severity = EPaxBriefingSeverity::Critical;
                Item.Target = EPaxBriefingTarget::Empire;
                Item.EntityId = Open->EventId;
                Item.Title = Definition ? FString::Printf(TEXT("Ereignis: %s"), UTF8_TO_TCHAR(Definition->Title.c_str()))
                    : FString::Printf(TEXT("Ereignis #%d"), Open->EventId);
                Item.Detail = TEXT("Antwort nötig. Die Ereigniskarte zeigt alle Optionen mit ihrer Wirkung.");
                Item.ActionLabel = TEXT("Reich öffnen");
                Add(MoveTemp(Item), -1, 0);
            }
        }

        // 1. Active battles with a living player ship.
        {
            TSet<int32> SeenBattles;
            for (const auto& Battle : State.Battles)
            {
                if (!Battle.bActive || Battle.Id <= 0 || SeenBattles.Contains(Battle.Id))
                {
                    continue;
                }
                SeenBattles.Add(Battle.Id);
                int32 OwnShips = 0;
                int64 HullSum = 0;
                int64 MaxHullSum = 0;
                bool bLowHull = false;
                TSet<int32> Counted;
                const auto CountShip = [&](const FPaxCampaignShip& Ship)
                {
                    if (Ship.OwnerEmpireId != PlayerEmpireId || Ship.Hull <= 0 || Counted.Contains(Ship.Id))
                    {
                        return;
                    }
                    Counted.Add(Ship.Id);
                    ++OwnShips;
                    HullSum += Ship.Hull;
                    MaxHullSum += Ship.MaxHull;
                    if (Ship.MaxHull > 0 && Ship.Hull * 2 < Ship.MaxHull)
                    {
                        bLowHull = true;
                    }
                };
                for (int32 ShipId : Battle.ShipIds)
                {
                    if (const auto* Ship = Domain.FindShip(ShipId))
                    {
                        CountShip(*Ship);
                    }
                }
                if (OwnShips == 0)
                {
                    for (const auto& Ship : State.Ships)
                    {
                        if (Ship.BattleId == Battle.Id)
                        {
                            CountShip(Ship);
                        }
                    }
                }
                if (OwnShips == 0)
                {
                    continue;
                }
                bool bOwnColonyInSystem = false;
                for (const auto& Planet : State.Planets)
                {
                    if (Planet.OwnerEmpireId == PlayerEmpireId && !Planet.bDestroyed && Planet.SystemId == Battle.SystemId)
                    {
                        bOwnColonyInSystem = true;
                        break;
                    }
                }
                FPaxBriefingItem Item;
                Item.Kind = EPaxBriefingKind::IncomingBattle;
                Item.Severity = (bLowHull || bOwnColonyInSystem) ? EPaxBriefingSeverity::Critical : EPaxBriefingSeverity::Warning;
                Item.Target = EPaxBriefingTarget::Battle;
                Item.EntityId = Battle.Id;
                Item.SecondaryId = Battle.SystemId;
                Item.Title = Domain.FindSystem(Battle.SystemId)
                    ? FString::Printf(TEXT("Gefecht in %s"), *SystemName(Domain, Battle.SystemId))
                    : FString::Printf(TEXT("Gefecht #%d"), Battle.Id);
                Item.Detail = FString::Printf(TEXT("%d eigene Schiffe · Hülle %lld/%lld"),
                    OwnShips, static_cast<long long>(HullSum), static_cast<long long>(MaxHullSum));
                Item.ActionLabel = TEXT("Gefecht öffnen");
                Add(MoveTemp(Item), 0, 0);
            }
        }

        // 1b. The rival is closing in on the shared goal: warn at 75 % and 90 %.
        if (State.Setup.bExpandedCatalog && State.Setup.CampaignGoal != 0
            && Domain.GetOutcome(PlayerEmpireId) == EPaxCampaignOutcome::Ongoing)
        {
            for (const auto& RivalEmpire : State.Empires)
            {
                if (RivalEmpire.Id == PlayerEmpireId) { continue; }
                const FPaxCampaignGoalProgress RivalProgress = Domain.GetGoalProgress(RivalEmpire.Id);
                const int32 RivalWarning = FPaxCampaignGoalTracker::WarningLevel(RivalProgress);
                if (RivalWarning >= 1 && !RivalProgress.bReached)
                {
                    FPaxBriefingItem Item;
                    Item.Kind = EPaxBriefingKind::CampaignGoalRivalWarning;
                    Item.Severity = RivalWarning >= 2 ? EPaxBriefingSeverity::Critical : EPaxBriefingSeverity::Warning;
                    Item.Target = EPaxBriefingTarget::Empire;
                    Item.EntityId = RivalEmpire.Id;
                    Item.Title = FPaxCampaignGoalTracker::RivalWarningTitle(RivalWarning);
                    Item.Detail = FPaxCampaignGoalTracker::RivalWarningDetail(RivalProgress,
                        UTF8_TO_TCHAR(RivalEmpire.Race.Name.c_str()));
                    Item.ActionLabel = TEXT("Reich öffnen");
                    Add(MoveTemp(Item), RivalWarning >= 2 ? 2 : 4, 0);
                }
                break;
            }
        }

        // 2. Time-critical frontier and free-port deadlines.
        {
            const FPaxFrontierSector Frontier = Domain.GetFrontierSector();
            if ((Frontier.State == EPaxFrontierSectorState::Open || Frontier.State == EPaxFrontierSectorState::Active)
                && Frontier.DeadlineTick > State.Tick)
            {
                const uint64 RemainingTicks = Frontier.DeadlineTick - State.Tick;
                if (RemainingTicks <= 900)
                {
                    const int32 Seconds = FMath::RoundToInt(static_cast<double>(RemainingTicks) * FPaxCampaign::TickSeconds);
                    FPaxBriefingItem Item;
                    Item.Kind = EPaxBriefingKind::FrontierCrisis;
                    Item.Severity = RemainingTicks <= 300 ? EPaxBriefingSeverity::Critical : EPaxBriefingSeverity::Warning;
                    Item.Target = EPaxBriefingTarget::Empire;
                    Item.EntityId = Frontier.SystemId;
                    Item.SecondaryId = Frontier.ColonyPlanetId;
                    Item.Title = TEXT("Frontier-Krise");
                    Item.Detail = FString::Printf(TEXT("Noch %d s bis zur Entscheidung in %s."),
                        Seconds, *SystemName(Domain, Frontier.SystemId));
                    Item.ActionLabel = TEXT("Reich öffnen");
                    Add(MoveTemp(Item), 6, static_cast<int32>(FMath::Min<uint64>(RemainingTicks, static_cast<uint64>(0x7fffffff))));
                }
            }
            const FPaxCampaignFreePort Port = Domain.GetFreePort();
            if (Port.State == EPaxFreePortState::Contested && Port.RaidDeadlineTick > State.Tick)
            {
                const uint64 RemainingTicks = Port.RaidDeadlineTick - State.Tick;
                if (RemainingTicks <= 450)
                {
                    const int32 Seconds = FMath::RoundToInt(static_cast<double>(RemainingTicks) * FPaxCampaign::TickSeconds);
                    FPaxBriefingItem Item;
                    Item.Kind = EPaxBriefingKind::FreePortRaid;
                    Item.Severity = RemainingTicks <= 150 ? EPaxBriefingSeverity::Critical : EPaxBriefingSeverity::Warning;
                    Item.Target = EPaxBriefingTarget::Empire;
                    Item.EntityId = Port.SystemId;
                    Item.SecondaryId = Port.PortPlanetId;
                    Item.Title = TEXT("Hafen-Raid");
                    Item.Detail = FString::Printf(TEXT("Noch %d s, um den Raid im Hafen von %s abzuwehren."),
                        Seconds, *SystemName(Domain, Port.SystemId));
                    Item.ActionLabel = TEXT("Reich öffnen");
                    Add(MoveTemp(Item), 5, static_cast<int32>(FMath::Min<uint64>(RemainingTicks, static_cast<uint64>(0x7fffffff))));
                }
            }
        }

        // 3. Damaged ships outside an active battle (battle entries cover those).
        for (const auto& Ship : State.Ships)
        {
            if (Ship.OwnerEmpireId != PlayerEmpireId || Ship.Hull <= 0 || Ship.MaxHull <= 0
                || IsInActiveBattle(State, Ship))
            {
                continue;
            }
            if (Ship.Hull * 100 > Ship.MaxHull * 40)
            {
                continue;
            }
            const FString Name = ShipName(Domain, Ship.Id);
            FPaxBriefingItem Item;
            Item.Kind = EPaxBriefingKind::LowHull;
            Item.Severity = Ship.Hull * 100 <= Ship.MaxHull * 20 ? EPaxBriefingSeverity::Critical : EPaxBriefingSeverity::Warning;
            Item.Target = EPaxBriefingTarget::Ship;
            Item.EntityId = Ship.Id;
            Item.Title = FString::Printf(TEXT("%s #%d beschädigt"), *Name, Ship.Id);
            Item.Detail = FString::Printf(TEXT("Hülle %d/%d"), Ship.Hull, Ship.MaxHull);
            Item.ActionLabel = TEXT("Schiff öffnen");
            const int32 Fraction = static_cast<int32>((static_cast<int64>(Ship.Hull) * 10000) / FMath::Max(1, Ship.MaxHull));
            Add(MoveTemp(Item), 10, Fraction);
        }

        // 4. Low ammunition or fuel on ships that are not fighting right now.
        for (const auto& Ship : State.Ships)
        {
            if (Ship.OwnerEmpireId != PlayerEmpireId || Ship.Hull <= 0 || IsInActiveBattle(State, Ship))
            {
                continue;
            }
            if (Ship.Ammo > 25 && Ship.Fuel >= 25)
            {
                continue;
            }
            const FString Name = ShipName(Domain, Ship.Id);
            FPaxBriefingItem Item;
            Item.Kind = EPaxBriefingKind::LowSupply;
            Item.Severity = EPaxBriefingSeverity::Warning;
            Item.Target = EPaxBriefingTarget::Ship;
            Item.EntityId = Ship.Id;
            Item.Title = FString::Printf(TEXT("%s #%d: Versorgung niedrig"), *Name, Ship.Id);
            Item.Detail = FString::Printf(TEXT("Munition %d/100 · Treibstoff %d/%d"), Ship.Ammo, Ship.Fuel, Ship.MaxFuel);
            Item.ActionLabel = TEXT("Schiff öffnen");
            Add(MoveTemp(Item), 20, FMath::Min(Ship.Ammo, Ship.Fuel));
        }

        // 5. Only offer a colony when an owned ship can colonize it immediately.
        {
            bool bHasColonyShip = false;
            for (const auto& Ship : State.Ships)
            {
                if (Ship.OwnerEmpireId == PlayerEmpireId && Ship.Hull > 0 && IsColonyShip(Domain, Ship))
                {
                    bHasColonyShip = true;
                    break;
                }
            }
            if (bHasColonyShip)
            {
                double BestDistance = TNumericLimits<double>::Max();
                int32 BestPlanetId = 0;
                int32 BestSystemId = 0;
                for (const auto& Planet : State.Planets)
                {
                    if (Planet.OwnerEmpireId != -1 || Planet.bDestroyed || !Domain.IsSystemDiscovered(PlayerEmpireId, Planet.SystemId))
                    {
                        continue;
                    }
                    bool bCanColonizeNow = false;
                    for (const auto& Ship : State.Ships)
                    {
                        if (Ship.OwnerEmpireId == PlayerEmpireId && Ship.Hull > 0
                            && IsColonyShip(Domain, Ship) && Domain.CanColonize(PlayerEmpireId, Planet.Id, Ship.Id).Ok())
                        {
                            bCanColonizeNow = true;
                            break;
                        }
                    }
                    if (!bCanColonizeNow) { continue; }
                    double Distance = TNumericLimits<double>::Max();
                    for (const auto& Owned : State.Planets)
                    {
                        if (Owned.OwnerEmpireId == PlayerEmpireId && !Owned.bDestroyed)
                        {
                            Distance = FMath::Min(Distance, SystemDistanceSquared(Domain, Owned.SystemId, Planet.SystemId));
                        }
                    }
                    for (const auto& OwnedShip : State.Ships)
                    {
                        if (OwnedShip.OwnerEmpireId == PlayerEmpireId && OwnedShip.Hull > 0)
                        {
                            Distance = FMath::Min(Distance, SystemDistanceSquared(Domain, OwnedShip.SystemId, Planet.SystemId));
                        }
                    }
                    if (Distance < BestDistance - 1.e-9
                        || (FMath::Abs(Distance - BestDistance) <= 1.e-9 && (BestPlanetId == 0 || Planet.Id < BestPlanetId)))
                    {
                        BestDistance = Distance;
                        BestPlanetId = Planet.Id;
                        BestSystemId = Planet.SystemId;
                    }
                }
                if (BestPlanetId != 0)
                {
                    const FString System = SystemName(Domain, BestSystemId);
                    FPaxBriefingItem Item;
                    Item.Kind = EPaxBriefingKind::ColonyOpportunity;
                    Item.Severity = EPaxBriefingSeverity::Opportunity;
                    Item.Target = EPaxBriefingTarget::Planet;
                    Item.EntityId = BestPlanetId;
                    Item.SecondaryId = BestSystemId;
                    Item.Title = FString::Printf(TEXT("Koloniechance: %s"), *System);
                    Item.Detail = FString::Printf(TEXT("Unbesiedelte Welt %s · Kolonisationsschiff bereit."),
                        *PlanetName(Domain, BestPlanetId, BestSystemId));
                    Item.ActionLabel = TEXT("Planet öffnen");
                    const int32 SubKey = static_cast<int32>(FMath::Clamp(BestDistance, 0.0, 2000000000.0));
                    Add(MoveTemp(Item), 25, SubKey);
                }
            }
        }

        // 6. Own shipyards without an active ship or refit job.
        for (const auto& Planet : State.Planets)
        {
            if (Planet.OwnerEmpireId != PlayerEmpireId || Planet.bDestroyed || !Domain.HasShipyard(PlayerEmpireId, Planet.Id))
            {
                continue;
            }
            bool bBusy = false;
            for (const auto& Job : State.Jobs)
            {
                if (Job.OwnerEmpireId == PlayerEmpireId && Job.PlanetId == Planet.Id
                    && (Job.Kind == EPaxCampaignJobKind::Ship || Job.Kind == EPaxCampaignJobKind::Refit))
                {
                    bBusy = true;
                    break;
                }
            }
            if (bBusy)
            {
                continue;
            }
            const FString System = SystemName(Domain, Planet.SystemId);
            FPaxBriefingItem Item;
            Item.Kind = EPaxBriefingKind::IdleShipyard;
            Item.Severity = EPaxBriefingSeverity::Opportunity;
            Item.Target = EPaxBriefingTarget::Planet;
            Item.EntityId = Planet.Id;
            Item.SecondaryId = Planet.SystemId;
            Item.Title = FString::Printf(TEXT("Werft in %s frei"), *System);
            Item.Detail = FString::Printf(TEXT("%s · Kein Schiffs- oder Umbauauftrag."),
                *PlanetName(Domain, Planet.Id, Planet.SystemId));
            Item.ActionLabel = TEXT("Planet öffnen");
            Add(MoveTemp(Item), 30, Planet.Id);
        }

        // 7. Current research or a paused research queue.
        if (Empire->bResearchPaused || Empire->ResearchTechId != 0)
        {
            const int32 QueueCount = static_cast<int32>(Empire->ResearchGoalQueue.size());
            const FString Tech = Empire->ResearchTechId != 0 ? TechName(Domain, Empire->ResearchTechId) : FString();
            FPaxBriefingItem Item;
            Item.Kind = EPaxBriefingKind::Research;
            Item.Target = EPaxBriefingTarget::Research;
            Item.EntityId = Empire->ResearchTechId;
            Item.ActionLabel = TEXT("Forschung öffnen");
            if (Empire->bResearchPaused)
            {
                Item.Severity = EPaxBriefingSeverity::Warning;
                Item.Title = TEXT("Forschung pausiert");
                Item.Detail = Tech.IsEmpty() ? FString(TEXT("Die Forschung ist angehalten."))
                    : FString::Printf(TEXT("%s · Forschung angehalten."), *Tech);
                if (QueueCount > 0)
                {
                    Item.Detail += FString::Printf(TEXT(" %d Ziele in der Warteschlange."), QueueCount);
                }
                Add(MoveTemp(Item), 8, 0);
            }
            else
            {
                const int64 EtaTicks = Domain.GetResearchEtaTicks(PlayerEmpireId);
                const int32 EtaSeconds = EtaTicks >= 0 ? FMath::RoundToInt(static_cast<double>(EtaTicks) * FPaxCampaign::TickSeconds) : 0;
                Item.Severity = EPaxBriefingSeverity::Info;
                Item.Title = TEXT("Forschung läuft");
                Item.Detail = FString::Printf(TEXT("%s · ETA %d s"), *Tech, EtaSeconds);
                if (QueueCount > 0)
                {
                    Item.Detail += FString::Printf(TEXT(" · %d Ziele in der Warteschlange"), QueueCount);
                }
                Add(MoveTemp(Item), 40, 0);
            }
        }

        Scored.Sort([](const FScoredItem& A, const FScoredItem& B)
        {
            if (A.Rank != B.Rank) { return A.Rank < B.Rank; }
            if (A.SubKey != B.SubKey) { return A.SubKey < B.SubKey; }
            if (A.Item.EntityId != B.Item.EntityId) { return A.Item.EntityId < B.Item.EntityId; }
            if (A.Item.SecondaryId != B.Item.SecondaryId) { return A.Item.SecondaryId < B.Item.SecondaryId; }
            return static_cast<int32>(A.Item.Kind) < static_cast<int32>(B.Item.Kind);
        });

        const int32 Limit = FMath::Min(Scored.Num(), FMath::Max(0, MaxItems));
        Result.Reserve(Limit);
        for (int32 Index = 0; Index < Limit; ++Index)
        {
            Result.Add(MoveTemp(Scored[Index].Item));
        }
        return Result;
    }
}

namespace PaxChronicle
{
    TArray<FPaxChronicleEntry> Build(const FPaxCampaign& Domain, int32 PlayerEmpireId, EPaxChronicleFilter Filter, int32 MaxEntries)
    {
        TArray<FPaxChronicleEntry> Result;
        if (MaxEntries <= 0)
        {
            return Result;
        }
        const FPaxCampaignState& State = Domain.GetState();
        if (!State.bActive || PlayerEmpireId < 0 || !Domain.FindEmpire(PlayerEmpireId))
        {
            return Result;
        }
        const int32 Limit = FMath::Clamp(MaxEntries, 0, 64);
        TArray<FPaxChronicleEntry> Entries;
        Entries.Reserve(State.Events.size());
        for (const auto& Event : State.Events)
        {
            if (!IsPlayerRelevantEvent(Domain, Event, PlayerEmpireId))
            {
                continue;
            }
            const EPaxChronicleFilter Category = CategoryFor(Event.Kind);
            if (Filter != EPaxChronicleFilter::All && Filter != Category)
            {
                continue;
            }
            FPaxChronicleEntry Entry;
            Entry.Sequence = Event.Sequence;
            Entry.Tick = Event.Tick;
            Entry.Kind = Event.Kind;
            Entry.Category = Category;
            const uint64 Seconds = Event.Tick / 10;
            Entry.TimeText = FString::Printf(TEXT("T+%02llu:%02llu"),
                static_cast<unsigned long long>(Seconds / 60), static_cast<unsigned long long>(Seconds % 60));
            Entry.Title = EventTitle(Event.Kind);
            Entry.Detail = ChronicleDetail(Domain, Event, PlayerEmpireId);
            Entry.BattleId = FindPlayerBattleId(Domain, Event);
            Entry.EntityId = Event.EntityId;
            Entries.Add(MoveTemp(Entry));
        }
        Entries.Sort([](const FPaxChronicleEntry& A, const FPaxChronicleEntry& B)
        {
            if (A.Sequence != B.Sequence) { return A.Sequence > B.Sequence; }
            return A.Tick > B.Tick;
        });
        const int32 Count = FMath::Min(Entries.Num(), Limit);
        Result.Reserve(Count);
        for (int32 Index = 0; Index < Count; ++Index)
        {
            Result.Add(MoveTemp(Entries[Index]));
        }
        return Result;
    }
}

#include "PaxQuickJump.h"
#include "FPaxResearchCatalog.h"
#include "PaxAppShellWidget.h"
#include "PaxUiTheme.h"

#include <string>

namespace
{
    FString SystemName(const FPaxCampaign& Domain, int32 SystemId)
    {
        if (const auto* System = Domain.FindSystem(SystemId)) { return UTF8_TO_TCHAR(System->Name.c_str()); }
        return SystemId > 0 ? FString::Printf(TEXT("System #%d"), SystemId) : FString();
    }

    FString TechName(const FPaxResearchTechDefinition& Tech)
    {
        return UTF8_TO_TCHAR(Tech.Name.c_str());
    }

    FString LineName(int32 LineId)
    {
        for (const auto& Line : FPaxResearchCatalog::Lines())
        {
            if (Line.Id == LineId) { return UTF8_TO_TCHAR(Line.Name.c_str()); }
        }
        return FString();
    }

    FString CategoryName(int32 CategoryId)
    {
        for (const auto& Category : FPaxResearchCatalog::Categories())
        {
            if (Category.Id == CategoryId) { return UTF8_TO_TCHAR(Category.Name.c_str()); }
        }
        return FString();
    }

    FString ShipName(const FPaxCampaign& Domain, const FPaxCampaignShip& Ship)
    {
        if (const auto* Design = Domain.FindDesign(Ship.DesignId, Ship.DesignRevision))
        {
            return UTF8_TO_TCHAR(Design->Name.c_str());
        }
        return FString::Printf(TEXT("Schiff #%d"), Ship.Id);
    }

    FString ShipState(const FPaxCampaign& Domain, const FPaxCampaignShip& Ship)
    {
        if (Ship.BattleId > 0) { return FPaxLocalization::Translate(TEXT("im Gefecht")); }
        if (Ship.TransitTicks > 0 || Ship.DestinationSystemId > 0)
        {
            return Ship.DestinationSystemId > 0
                ? FPaxLocalization::Format(TEXT("Kurs auf %s"), *SystemName(Domain, Ship.DestinationSystemId))
                : FString(FPaxLocalization::Translate(TEXT("unterwegs")));
        }
        return FPaxLocalization::Translate(TEXT("im Orbit"));
    }

    FString ResearchStatus(const FPaxCampaign& Domain, int32 EmpireId, int32 TechId)
    {
        const auto* Empire = Domain.FindEmpire(EmpireId);
        if (Domain.HasTech(EmpireId, TechId)) { return FPaxLocalization::Translate(TEXT("erforscht")); }
        if (Empire && Empire->ResearchTechId == TechId)
        {
            return FPaxLocalization::Translate(Domain.IsResearchPaused(EmpireId) ? TEXT("Pausiert") : TEXT("läuft"));
        }
        if (Domain.GetResearchWork(EmpireId, TechId) > 0) { return FPaxLocalization::Translate(TEXT("Pausiert")); }
        const auto Result = Domain.CanResearch(EmpireId, TechId);
        if (Result.Ok() || Result.Error == EPaxCampaignError::Busy) { return FPaxLocalization::Translate(TEXT("verfügbar")); }
        return FPaxLocalization::Translate(TEXT("gesperrt"));
    }

    int32 PlanetCount(const FPaxCampaign& Domain, int32 SystemId)
    {
        int32 Count = 0;
        for (const auto& Planet : Domain.GetState().Planets)
        {
            if (Planet.SystemId == SystemId && !Planet.bDestroyed) { ++Count; }
        }
        return Count;
    }

    struct FScoredEntry
    {
        PaxQuickJump::FPaxQuickJumpEntry Entry;
        int32 Score = 0;
        int32 Order = 0;
    };
}

FString PaxQuickJump::Normalize(const FString& Text)
{
    FString Folded;
    Folded.Reserve(Text.Len() * 2);
    for (const TCHAR Character : Text)
    {
        switch (Character)
        {
        case TEXT('Ä'): case TEXT('ä'): Folded.AppendChar(TEXT('a')); break;
        case TEXT('Ö'): case TEXT('ö'): Folded.AppendChar(TEXT('o')); break;
        case TEXT('Ü'): case TEXT('ü'): Folded.AppendChar(TEXT('u')); break;
        case TEXT('ß'): Folded += TEXT("ss"); break;
        case TEXT('É'): case TEXT('é'): case TEXT('È'): case TEXT('è'): Folded.AppendChar(TEXT('e')); break;
        case TEXT('Ç'): case TEXT('ç'): Folded.AppendChar(TEXT('c')); break;
        default: Folded.AppendChar(FChar::ToLower(Character)); break;
        }
    }
    FString Clean;
    Clean.Reserve(Folded.Len());
    bool bPendingSpace = false;
    for (const TCHAR Character : Folded)
    {
        if (FChar::IsWhitespace(Character))
        {
            bPendingSpace = Clean.Len() > 0;
            continue;
        }
        if (bPendingSpace) { Clean.AppendChar(TEXT(' ')); bPendingSpace = false; }
        Clean.AppendChar(Character);
    }
    return Clean;
}

TArray<PaxQuickJump::FPaxQuickJumpEntry> PaxQuickJump::Build(const FPaxCampaign& Domain, int32 PlayerEmpireId,
    const FString& Query, int32 MaxResults)
{
    TArray<FPaxQuickJumpEntry> Result;
    const int32 Limit = FMath::Clamp(MaxResults, 0, 16);
    if (Limit == 0 || !Domain.GetState().bActive || !Domain.FindEmpire(PlayerEmpireId)) { return Result; }

    const FString NormalizedQuery = Normalize(Query);
    TArray<FString> Tokens;
    NormalizedQuery.ParseIntoArray(Tokens, TEXT(" "), true);
    const bool bHasQuery = Tokens.Num() > 0;

    TArray<FScoredEntry> Entries;
    int32 NextOrder = 0;
    auto Consider = [&](EPaxQuickJumpKind Kind, int32 EntityId, const FString& Title, const FString& Detail,
        const FString& Keywords, int32 EmptyScore, int32 KindBias)
    {
        if (bHasQuery)
        {
            const FString NormalizedTitle = Normalize(Title);
            const FString NormalizedDetail = Normalize(Detail);
            const FString Haystack = Normalize(Title + TEXT(" ") + Detail + TEXT(" ") + Keywords);
            for (const FString& Token : Tokens)
            {
                if (!Haystack.Contains(Token)) { return; }
            }
            int32 Score = 200 + KindBias;
            if (NormalizedTitle == NormalizedQuery) { Score += 1000; }
            else if (NormalizedTitle.StartsWith(NormalizedQuery)) { Score += 650; }
            else
            {
                const int32 Position = NormalizedTitle.Find(NormalizedQuery);
                if (Position >= 0) { Score += 480 - FMath::Min(Position * 8, 160); }
            }
            int32 TitleHits = 0;
            for (const FString& Token : Tokens)
            {
                if (NormalizedTitle.Contains(Token)) { Score += 70; ++TitleHits; }
                else if (NormalizedDetail.Contains(Token)) { Score += 30; }
            }
            if (TitleHits == Tokens.Num()) { Score += 120; }
            Score -= FMath::Min(NormalizedTitle.Len(), 40);
            FScoredEntry Scored;
            Scored.Entry = {Kind, EntityId, Title, Detail};
            Scored.Score = Score;
            Scored.Order = NextOrder++;
            Entries.Add(MoveTemp(Scored));
        }
        else if (EmptyScore > 0)
        {
            FScoredEntry Scored;
            Scored.Entry = {Kind, EntityId, Title, Detail};
            Scored.Score = EmptyScore;
            Scored.Order = NextOrder++;
            Entries.Add(MoveTemp(Scored));
        }
    };

    // Workspaces first, so Enter on an empty query opens the galaxy map.
    struct FScreenDef { EPaxAppScreen Screen; const TCHAR* Title; const TCHAR* Keywords; };
    const FScreenDef PrimaryScreens[] = {
        {EPaxAppScreen::Galaxy, TEXT("Galaxiekarte"), TEXT("galaxie galaxy karte sternenkarte map")},
        {EPaxAppScreen::Research, TEXT("Forschung"), TEXT("forschung research technik baum technologie")},
        {EPaxAppScreen::Shipyard, TEXT("Schiffswerft"), TEXT("schiffswerft werft shipyard bauen bau")},
        {EPaxAppScreen::Fleet, TEXT("Flotten"), TEXT("flotte flotten fleet schiffe")},
        {EPaxAppScreen::Empire, TEXT("Reich"), TEXT("reich empire lagebericht chronik")},
    };
    for (int32 Index = 0; Index < UE_ARRAY_COUNT(PrimaryScreens); ++Index)
    {
        const auto& Screen = PrimaryScreens[Index];
        Consider(EPaxQuickJumpKind::Screen, static_cast<int32>(Screen.Screen), Screen.Title, TEXT("Bereich"),
            Screen.Keywords, 1000 - Index, 40);
    }
    const FScreenDef SecondaryScreens[] = {
        {EPaxAppScreen::Save, TEXT("Speichern"), TEXT("speichern save spielstand")},
        {EPaxAppScreen::Load, TEXT("Laden"), TEXT("laden load spielstand")},
        {EPaxAppScreen::Options, TEXT("Optionen"), TEXT("optionen options einstellungen settings")},
        {EPaxAppScreen::Title, TEXT("Hauptmenü"), TEXT("hauptmenue hauptmenue menue menu titel title")},
    };
    int32 ScreenIndex = 0;
    for (const auto& Screen : SecondaryScreens)
    {
        Consider(EPaxQuickJumpKind::Screen, static_cast<int32>(Screen.Screen), Screen.Title, TEXT("Bereich"),
            Screen.Keywords, 700 - ScreenIndex, 40);
        ++ScreenIndex;
    }

    // Own colonies, own ships and known systems.
    int32 ColonyIndex = 0;
    for (const auto& Planet : Domain.GetState().Planets)
    {
        if (Planet.OwnerEmpireId != PlayerEmpireId || Planet.bDestroyed) { continue; }
        const FString System = SystemName(Domain, Planet.SystemId);
        const FString Title = FString::Printf(TEXT("%s %d"), *System, Planet.OrbitIndex + 1);
        const FString Detail = FPaxLocalization::Format(TEXT("%d Einwohner"), Planet.Population);
        Consider(EPaxQuickJumpKind::Planet, Planet.Id, Title, Detail,
            FString::Printf(TEXT("kolonie planet colony %s"), *System), 900 - FMath::Min(ColonyIndex, 200), 30);
        ++ColonyIndex;
    }
    int32 ShipIndex = 0;
    for (const auto& Ship : Domain.GetState().Ships)
    {
        if (Ship.OwnerEmpireId != PlayerEmpireId || Ship.Hull <= 0) { continue; }
        const FString Design = ShipName(Domain, Ship);
        const FString System = SystemName(Domain, Ship.SystemId);
        const FString Title = FString::Printf(TEXT("%s #%d"), *Design, Ship.Id);
        const FString Detail = FString::Printf(TEXT("%s · %s"), *System, *ShipState(Domain, Ship));
        Consider(EPaxQuickJumpKind::Ship, Ship.Id, Title, Detail,
            FString::Printf(TEXT("schiff schiffe ship flotte fleet %s %s #%d"), *Design, *System, Ship.Id),
            800 - FMath::Min(ShipIndex, 200), 25);
        ++ShipIndex;
    }
    for (const auto& System : Domain.GetState().Systems)
    {
        if (!Domain.IsSystemDiscovered(PlayerEmpireId, System.Id)) { continue; }
        const FString Name = SystemName(Domain, System.Id);
        Consider(EPaxQuickJumpKind::System, System.Id, Name,
            FPaxLocalization::Format(TEXT("%d Planeten"), PlanetCount(Domain, System.Id)),
            FString::Printf(TEXT("system stern sonnensystem %s"), *Name), 0, 15);
    }

    // Research projects of the catalog that governs this campaign.
    if (Domain.GetState().Setup.bExpandedCatalog)
    {
        const std::string Race = Domain.GetEmpireRaceKey(PlayerEmpireId);
        for (const auto& Tech : FPaxResearchCatalog::Technologies())
        {
            if (!Tech.RaceKey.empty() && Tech.RaceKey != Race) { continue; }
            const FString Status = ResearchStatus(Domain, PlayerEmpireId, Tech.Id);
            const FString Line = LineName(Tech.LineId);
            const FString Category = CategoryName(Tech.CategoryId);
            const FString Detail = Line.IsEmpty()
                ? Status
                : FString::Printf(TEXT("%s · %s"), *Line, *Status);
            Consider(EPaxQuickJumpKind::Research, Tech.Id, TechName(Tech), Detail,
                FString::Printf(TEXT("forschung research projekt technik technologie %s %s %s"),
                    UTF8_TO_TCHAR(Tech.Key.c_str()), *Line, *Category), 0, 20);
        }
    }
    else
    {
        for (const auto& Tech : FPaxCampaignCatalog::Technologies())
        {
            if (Tech.Id >= 1000) { continue; }
            const FString Name = UTF8_TO_TCHAR(Tech.Name.c_str());
            const FString Status = ResearchStatus(Domain, PlayerEmpireId, Tech.Id);
            const FString Cost = FPaxLocalization::Format(TEXT("%d FP"), Tech.ResearchCost);
            Consider(EPaxQuickJumpKind::Research, Tech.Id, Name, FString::Printf(TEXT("%s · %s"), *Status, *Cost),
                FString::Printf(TEXT("forschung research projekt technik technologie %s"), *Name), 0, 20);
        }
    }

    Entries.Sort([](const FScoredEntry& A, const FScoredEntry& B)
    {
        if (A.Score != B.Score) { return A.Score > B.Score; }
        const int32 KindA = static_cast<int32>(A.Entry.Kind);
        const int32 KindB = static_cast<int32>(B.Entry.Kind);
        if (KindA != KindB) { return KindA < KindB; }
        if (A.Entry.Title != B.Entry.Title) { return A.Entry.Title < B.Entry.Title; }
        if (A.Entry.EntityId != B.Entry.EntityId) { return A.Entry.EntityId < B.Entry.EntityId; }
        return A.Order < B.Order;
    });
    const int32 Count = FMath::Min(Limit, Entries.Num());
    Result.Reserve(Count);
    for (int32 Index = 0; Index < Count; ++Index) { Result.Add(MoveTemp(Entries[Index].Entry)); }
    return Result;
}

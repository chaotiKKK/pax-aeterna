#include "FGalaxyGenerator.h"
#include "FPaxSimTypes.h"

#include <cmath>
#include <set>

namespace
{
    // Deterministischer LCG (Knuth) – Muster aus M1/M2.
    uint32_t NextRandom(uint32_t& State)
    {
        State = State * 1664525u + 1013904223u;
        return State;
    }

    // Position in [-1, 1] aus 2001 Stufen (deterministisch, handverifizierbar).
    float RandomPosition(uint32_t& State)
    {
        const int32_t Raw = static_cast<int32_t>(NextRandom(State) % 2001u) - 1000;
        return static_cast<float>(Raw) * 0.001f;
    }

    // Mindestabstand zwischen Systemen: 0.3 normalisiert (Quadrate: >= 0.09).
    constexpr float MinDistanceSq = 0.09f;

    // Rejection-Sampling: max. 1000 Versuche pro System, dann Spiralen-Fallback.
    constexpr int32_t MaxPlacementAttempts = 1000;

    // Distanzquadrat zwischen zwei Systemen (2D, normalisierte Positionen).
    float DistanceSq(const FSimSystem& A, const FSimSystem& B)
    {
        const float Dx = A.PositionX - B.PositionX;
        const float Dy = A.PositionY - B.PositionY;
        return Dx * Dx + Dy * Dy;
    }
}

std::vector<FSimSystem> FGalaxyGenerator::Generate(int32_t Seed, int32_t SystemCount)
{
    std::vector<FSimSystem> Generated;
    Generated.reserve(static_cast<std::size_t>(SystemCount > 0 ? SystemCount : 0));

    // Determinischer Linear Congruential Generator als Zufallsource.
    uint32_t State = static_cast<uint32_t>(Seed);
    for (int32_t Index = 0; Index < SystemCount; ++Index)
    {
        State = State * 1664525u + 1013904223u; // LCG (Knuth)
        FSimSystem System;
        System.Id = Index + 1; // eindeutige System-IDs
        System.Name = "System_" + std::to_string(System.Id) + "_" + std::to_string(static_cast<int32_t>(State));
        Generated.push_back(System);
    }

    // Task 1 (M3): Positionen vergeben (nach Id/Name-Zuweisung).
    // Rejection-Sampling mit Mindestabstand 0.3 (Quadrate: >= 0.09f), max. 1000 Versuche
    // pro System; Fallback (falls nicht platzierbar): Goldener-Winkel-Spirale
    // (deterministisch, keine RNG-Abhaengigkeit jenseits des LCG).
    const float SystemCountFloat = static_cast<float>(SystemCount);
    for (std::size_t Index = 0; Index < Generated.size(); ++Index)
    {
        bool Placed = false;
        for (int32_t Attempt = 0; Attempt < MaxPlacementAttempts && !Placed; ++Attempt)
        {
            const float CandidateX = RandomPosition(State);
            const float CandidateY = RandomPosition(State);
            bool TooClose = false;
            for (std::size_t Other = 0; Other < Index; ++Other)
            {
                const float Dx = CandidateX - Generated[Other].PositionX;
                const float Dy = CandidateY - Generated[Other].PositionY;
                if (Dx * Dx + Dy * Dy < MinDistanceSq)
                {
                    TooClose = true;
                    break;
                }
            }
            if (!TooClose)
            {
                Generated[Index].PositionX = CandidateX;
                Generated[Index].PositionY = CandidateY;
                Placed = true;
            }
        }
        if (!Placed)
        {
            // Goldener-Winkel-Spirale als deterministischer Fallback.
            const float Angle = static_cast<float>(Index) * 2.39996f;
            const float Radius = 0.85f * std::sqrt((static_cast<float>(Index) + 1.0f) / SystemCountFloat);
            Generated[Index].PositionX = Radius * std::cos(Angle);
            Generated[Index].PositionY = Radius * std::sin(Angle);
        }
    }
    return Generated;
}

std::vector<FSimRoute> FGalaxyGenerator::GenerateRoutes(const std::vector<FSimSystem>& Systems)
{
    std::vector<FSimRoute> Routes;
    const std::size_t Count = Systems.size();
    if (Count < 2)
    {
        return Routes; // keine Kanten moeglich
    }

    // (min,max)-Id-Paare gegen Duplikate; Kanten sind ungerichtet.
    std::set<std::pair<int32_t, int32_t>> UniqueEdges;
    std::vector<int32_t> Degree(Count, 0);

    // Kante normalisiert anlegen (FromSystemId < ToSystemId), Duplikate ignorieren.
    const auto AddEdge = [&Systems, &UniqueEdges, &Degree, &Routes](std::size_t IndexA, std::size_t IndexB)
    {
        const int32_t IdA = Systems[IndexA].Id;
        const int32_t IdB = Systems[IndexB].Id;
        const std::pair<int32_t, int32_t> Key = (IdA < IdB)
            ? std::make_pair(IdA, IdB)
            : std::make_pair(IdB, IdA);
        if (UniqueEdges.insert(Key).second)
        {
            FSimRoute Route;
            Route.FromSystemId = Key.first;
            Route.ToSystemId = Key.second;
            Routes.push_back(Route);
            ++Degree[IndexA];
            ++Degree[IndexB];
        }
    };

    // 1) Spannbaum: jedes System i > 0 haengt am naechstgelegenen j < i
    //    (Distanzquadrate) -> Graph ist zusammenhaengend.
    for (std::size_t Index = 1; Index < Count; ++Index)
    {
        std::size_t Nearest = Index;
        float NearestDistSq = 0.0f;
        for (std::size_t Other = 0; Other < Index; ++Other)
        {
            const float DistSq = DistanceSq(Systems[Index], Systems[Other]);
            if (Nearest == Index || DistSq < NearestDistSq)
            {
                NearestDistSq = DistSq;
                Nearest = Other;
            }
        }
        AddEdge(Index, Nearest);
    }

    // 2) Fuer jedes System mit Grad < 2: Kante zum zweitnaechsten Nachbarn,
    //    falls neu (std::set aus (min,max)-Paaren gegen Duplikate).
    for (std::size_t Index = 0; Index < Count; ++Index)
    {
        if (Degree[Index] >= 2)
        {
            continue;
        }
        std::size_t Nearest = Index;
        std::size_t SecondNearest = Index;
        float NearestDistSq = 0.0f;
        float SecondNearestDistSq = 0.0f;
        for (std::size_t Other = 0; Other < Count; ++Other)
        {
            if (Other == Index)
            {
                continue;
            }
            const float DistSq = DistanceSq(Systems[Index], Systems[Other]);
            if (Nearest == Index || DistSq < NearestDistSq)
            {
                SecondNearest = Nearest;
                SecondNearestDistSq = NearestDistSq;
                NearestDistSq = DistSq;
                Nearest = Other;
            }
            else if (SecondNearest == Index || DistSq < SecondNearestDistSq)
            {
                SecondNearestDistSq = DistSq;
                SecondNearest = Other;
            }
        }
        if (SecondNearest != Index)
        {
            AddEdge(Index, SecondNearest);
        }
    }

    return Routes;
}

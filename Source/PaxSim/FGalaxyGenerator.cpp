#include "FGalaxyGenerator.h"
#include "FPaxSimTypes.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <numeric>
#include <utility>
#include <vector>

namespace
{
    constexpr double TwoPi = 6.283185307179586476925286766559;

    // Deterministic LCG from the original generator (Knuth). Every layout stream
    // has its own seed so changing one decoration cannot shift the star layout.
    uint32_t NextRandom(uint32_t& State)
    {
        State = State * 1664525u + 1013904223u;
        return State;
    }

    struct FLayoutRandom
    {
        explicit FLayoutRandom(uint32_t InSeed) : State(InSeed) {}
        double Unit()
        {
            return static_cast<double>(NextRandom(State) >> 8) * (1.0 / 16777216.0);
        }
        double Symmetric() { return Unit() * 2.0 - 1.0; }
        uint32_t State;
    };

    struct FRing
    {
        int32_t Count;
        double Radius;
    };

    struct FTrafficCandidate
    {
        double DistanceSq;
        int32_t A;
        int32_t B;
    };

    double Orientation(double Ax, double Ay, double Bx, double By, double Cx, double Cy)
    {
        return (Bx - Ax) * (Cy - Ay) - (By - Ay) * (Cx - Ax);
    }

    bool ProperCrossing(double Ax, double Ay, double Bx, double By,
        double Cx, double Cy, double Dx, double Dy)
    {
        constexpr double Epsilon = 1e-12;
        const double O1 = Orientation(Ax, Ay, Bx, By, Cx, Cy);
        const double O2 = Orientation(Ax, Ay, Bx, By, Dx, Dy);
        const double O3 = Orientation(Cx, Cy, Dx, Dy, Ax, Ay);
        const double O4 = Orientation(Cx, Cy, Dx, Dy, Bx, By);
        const bool bStraddlesFirst = (O1 > Epsilon && O2 < -Epsilon) || (O1 < -Epsilon && O2 > Epsilon);
        const bool bStraddlesSecond = (O3 > Epsilon && O4 < -Epsilon) || (O3 < -Epsilon && O4 > Epsilon);
        return bStraddlesFirst && bStraddlesSecond;
    }

    struct FGalaxyPoint
    {
        double X;
        double Y;
    };

    // Rotated, optionally mirrored position of one ring slot (before rotation).
    FGalaxyPoint TransformSlot(double X, double Y, double Mirror, double Rotation)
    {
        X *= Mirror;
        const double Cos = std::cos(Rotation);
        const double Sin = std::sin(Rotation);
        return {X * Cos - Y * Sin, X * Sin + Y * Cos};
    }
}

std::vector<FSimSystem> FGalaxyGenerator::Generate(int32_t Seed, int32_t SystemCount)
{
    std::vector<FSimSystem> Generated;
    if (SystemCount <= 0)
    {
        return Generated;
    }
    Generated.reserve(static_cast<std::size_t>(SystemCount));

    // Keep the established deterministic name sequence and identifiers.
    uint32_t NameState = static_cast<uint32_t>(Seed);
    for (int32_t Index = 0; Index < SystemCount; ++Index)
    {
        NameState = NameState * 1664525u + 1013904223u; // LCG (Knuth)
        FSimSystem System;
        System.Id = Index + 1;
        System.Name = "System_" + std::to_string(System.Id) + "_" + std::to_string(static_cast<int32_t>(NameState));
        Generated.push_back(System);
    }

    const uint32_t SeedBits = static_cast<uint32_t>(Seed);
    FLayoutRandom RotationRandom(SeedBits * 2654435761u + 7919u);
    const double Rotation = RotationRandom.Unit() * TwoPi;
    const double Mirror = (SeedBits & 1u) ? -1.0 : 1.0;

    if (SystemCount == 1)
    {
        Generated[0].PositionX = 0.0f;
        Generated[0].PositionY = 0.0f;
        return Generated;
    }
    if (SystemCount == 2)
    {
        // Two home systems on opposite sides; enough room for a readable map.
        const FGalaxyPoint HomeA = TransformSlot(-0.4, 0.0, Mirror, Rotation);
        const FGalaxyPoint HomeB = TransformSlot(0.4, 0.0, Mirror, Rotation);
        Generated[0].PositionX = static_cast<float>(HomeA.X);
        Generated[0].PositionY = static_cast<float>(HomeA.Y);
        Generated[1].PositionX = static_cast<float>(HomeB.X);
        Generated[1].PositionY = static_cast<float>(HomeB.Y);
        return Generated;
    }

    // Concentric rings with a slight two-arm phase offset and bounded jitter.
    // The chord spacing of these rings keeps neighbouring stars visibly apart
    // at every supported map size (8, 16 and 32 systems).
    std::vector<FRing> Rings;
    if (SystemCount == 8)
    {
        Rings = {{2, 0.32}, {6, 0.78}};
    }
    else if (SystemCount == 16)
    {
        Rings = {{5, 0.38}, {11, 0.82}};
    }
    else if (SystemCount == 32)
    {
        Rings = {{5, 0.28}, {11, 0.58}, {16, 0.86}};
    }
    else
    {
        const int32_t Inner = std::max(1, SystemCount / 3);
        Rings = {{Inner, 0.40}, {SystemCount - Inner, 0.85}};
    }

    constexpr double Squash = 0.84;
    constexpr double RadialJitter = 0.012;
    constexpr double AngleJitterFraction = 0.03;
    FLayoutRandom JitterRandom(SeedBits * 747796405u + 12345u);
    std::vector<FGalaxyPoint> Slots;
    Slots.reserve(static_cast<std::size_t>(SystemCount));
    for (std::size_t RingIndex = 0; RingIndex < Rings.size(); ++RingIndex)
    {
        const FRing& Ring = Rings[RingIndex];
        const double Phase = static_cast<double>(RingIndex) * 1.15;
        const double Gap = TwoPi / static_cast<double>(Ring.Count);
        for (int32_t Slot = 0; Slot < Ring.Count; ++Slot)
        {
            const double Angle = Phase + Gap * static_cast<double>(Slot)
                + JitterRandom.Symmetric() * AngleJitterFraction * Gap;
            const double Radius = Ring.Radius + JitterRandom.Symmetric() * RadialJitter;
            Slots.push_back({Radius * std::cos(Angle), Radius * std::sin(Angle) * Squash});
        }
    }

    const std::size_t OuterRingIndex = Rings.size() - 1;
    const int32_t OuterCount = Rings[OuterRingIndex].Count;
    std::size_t OuterStart = 0;
    for (std::size_t RingIndex = 0; RingIndex < OuterRingIndex; ++RingIndex)
    {
        OuterStart += static_cast<std::size_t>(Rings[RingIndex].Count);
    }
    // Outer ring slots opposite each other hold the two home systems (IDs 1 and N).
    const int32_t OppositeSlot = OuterCount / 2;
    std::vector<FGalaxyPoint> Ordered;
    Ordered.reserve(Slots.size());
    Ordered.push_back(Slots[OuterStart]);
    Ordered.push_back(Slots[OuterStart + static_cast<std::size_t>(OppositeSlot)]);
    for (std::size_t RingIndex = 0; RingIndex < Rings.size(); ++RingIndex)
    {
        const int32_t Count = Rings[RingIndex].Count;
        std::size_t RingStart = 0;
        for (std::size_t Previous = 0; Previous < RingIndex; ++Previous)
        {
            RingStart += static_cast<std::size_t>(Rings[Previous].Count);
        }
        for (int32_t Slot = 0; Slot < Count; ++Slot)
        {
            if (RingIndex == OuterRingIndex && (Slot == 0 || Slot == OppositeSlot))
            {
                continue;
            }
            Ordered.push_back(Slots[RingStart + static_cast<std::size_t>(Slot)]);
        }
    }

    auto Assign = [&](int32_t SystemIndex, const FGalaxyPoint& Slot)
    {
        const FGalaxyPoint Rotated = TransformSlot(Slot.X, Slot.Y, Mirror, Rotation);
        Generated[static_cast<std::size_t>(SystemIndex)].PositionX =
            static_cast<float>(std::max(-1.0, std::min(1.0, Rotated.X)));
        Generated[static_cast<std::size_t>(SystemIndex)].PositionY =
            static_cast<float>(std::max(-1.0, std::min(1.0, Rotated.Y)));
    };
    // ID 1 and ID N are the home systems; the remaining stars fill IDs 2..N-1.
    Assign(0, Ordered[0]);
    Assign(SystemCount - 1, Ordered[1]);
    for (int32_t Index = 2; Index < SystemCount; ++Index)
    {
        Assign(Index - 1, Ordered[static_cast<std::size_t>(Index)]);
    }
    return Generated;
}

std::vector<FSimRoute> FGalaxyGenerator::GenerateRoutes(const std::vector<FSimSystem>& Systems)
{
    std::vector<FSimRoute> Routes;
    const std::size_t Count = Systems.size();
    if (Count < 2)
    {
        return Routes;
    }

    std::vector<FGalaxyPoint> Points(Count);
    for (std::size_t Index = 0; Index < Count; ++Index)
    {
        Points[Index] = {Systems[Index].PositionX, Systems[Index].PositionY};
    }

    std::vector<FTrafficCandidate> Candidates;
    Candidates.reserve(Count * (Count - 1) / 2);
    for (std::size_t A = 0; A < Count; ++A)
    {
        for (std::size_t B = A + 1; B < Count; ++B)
        {
            const double Dx = Points[A].X - Points[B].X;
            const double Dy = Points[A].Y - Points[B].Y;
            Candidates.push_back({Dx * Dx + Dy * Dy, static_cast<int32_t>(A), static_cast<int32_t>(B)});
        }
    }
    std::sort(Candidates.begin(), Candidates.end(), [](const FTrafficCandidate& Left, const FTrafficCandidate& Right)
    {
        if (Left.DistanceSq != Right.DistanceSq) { return Left.DistanceSq < Right.DistanceSq; }
        if (Left.A != Right.A) { return Left.A < Right.A; }
        return Left.B < Right.B;
    });

    // Planar, degree-bounded graph:
    // 1. minimum spanning tree over the shortest candidate edges,
    // 2. a few extra short non-crossing edges for alternate routes,
    // 3. minimum degree 2 without creating crossings.
    const int32_t MaxDegree = Count <= 8 ? 3 : 4;
    const std::size_t TargetEdges = static_cast<std::size_t>(std::ceil(static_cast<double>(Count) * 1.375));
    std::vector<int32_t> Parent(Count);
    std::vector<int32_t> Degree(Count, 0);
    std::vector<std::pair<int32_t, int32_t>> Edges;

    auto ResetGraph = [&]()
    {
        std::iota(Parent.begin(), Parent.end(), 0);
        std::fill(Degree.begin(), Degree.end(), 0);
        Edges.clear();
    };
    auto FindRoot = [&](int32_t Node)
    {
        while (Parent[static_cast<std::size_t>(Node)] != Node)
        {
            Parent[static_cast<std::size_t>(Node)] = Parent[static_cast<std::size_t>(Parent[static_cast<std::size_t>(Node)])];
            Node = Parent[static_cast<std::size_t>(Node)];
        }
        return Node;
    };
    auto HasEdge = [&](int32_t A, int32_t B)
    {
        const auto Key = A < B ? std::make_pair(A, B) : std::make_pair(B, A);
        return std::find(Edges.begin(), Edges.end(), Key) != Edges.end();
    };
    auto CrossesExisting = [&](int32_t A, int32_t B)
    {
        for (const auto& Edge : Edges)
        {
            if (Edge.first == A || Edge.first == B || Edge.second == A || Edge.second == B)
            {
                continue;
            }
            if (ProperCrossing(Points[A].X, Points[A].Y, Points[B].X, Points[B].Y,
                Points[Edge.first].X, Points[Edge.first].Y, Points[Edge.second].X, Points[Edge.second].Y))
            {
                return true;
            }
        }
        return false;
    };
    auto AddEdge = [&](int32_t A, int32_t B)
    {
        const auto Key = A < B ? std::make_pair(A, B) : std::make_pair(B, A);
        Edges.push_back(Key);
        ++Degree[static_cast<std::size_t>(A)];
        ++Degree[static_cast<std::size_t>(B)];
    };
    auto AddSpanningTree = [&](bool bCapped)
    {
        for (const FTrafficCandidate& Candidate : Candidates)
        {
            if (bCapped && (Degree[static_cast<std::size_t>(Candidate.A)] >= MaxDegree
                || Degree[static_cast<std::size_t>(Candidate.B)] >= MaxDegree))
            {
                continue;
            }
            const int32_t RootA = FindRoot(Candidate.A);
            const int32_t RootB = FindRoot(Candidate.B);
            if (RootA == RootB)
            {
                continue;
            }
            Parent[static_cast<std::size_t>(RootA)] = RootB;
            AddEdge(Candidate.A, Candidate.B);
            if (Edges.size() == Count - 1)
            {
                return true;
            }
        }
        return false;
    };

    ResetGraph();
    if (!AddSpanningTree(true))
    {
        // Rare fallback: keep the map connected even if the degree cap cannot hold.
        ResetGraph();
        AddSpanningTree(false);
    }

    for (const FTrafficCandidate& Candidate : Candidates)
    {
        if (Edges.size() >= TargetEdges)
        {
            break;
        }
        if (Degree[static_cast<std::size_t>(Candidate.A)] >= MaxDegree
            || Degree[static_cast<std::size_t>(Candidate.B)] >= MaxDegree)
        {
            continue;
        }
        if (HasEdge(Candidate.A, Candidate.B) || CrossesExisting(Candidate.A, Candidate.B))
        {
            continue;
        }
        AddEdge(Candidate.A, Candidate.B);
    }

    for (std::size_t Index = 0; Index < Count; ++Index)
    {
        if (Degree[Index] >= 2)
        {
            continue;
        }
        const int32_t Node = static_cast<int32_t>(Index);
        for (int32_t Pass = 0; Pass < 2 && Degree[Index] < 2; ++Pass)
        {
            for (const FTrafficCandidate& Candidate : Candidates)
            {
                if (Candidate.A != Node && Candidate.B != Node)
                {
                    continue;
                }
                const int32_t Other = Candidate.A == Node ? Candidate.B : Candidate.A;
                if (Pass == 0 && Degree[static_cast<std::size_t>(Other)] >= MaxDegree)
                {
                    continue;
                }
                if (HasEdge(Candidate.A, Candidate.B) || CrossesExisting(Candidate.A, Candidate.B))
                {
                    continue;
                }
                AddEdge(Candidate.A, Candidate.B);
                break;
            }
        }
    }

    Routes.reserve(Edges.size());
    for (const auto& Edge : Edges)
    {
        const int32_t IdA = Systems[static_cast<std::size_t>(Edge.first)].Id;
        const int32_t IdB = Systems[static_cast<std::size_t>(Edge.second)].Id;
        if (IdA == IdB)
        {
            continue;
        }
        FSimRoute Route;
        Route.FromSystemId = std::min(IdA, IdB);
        Route.ToSystemId = std::max(IdA, IdB);
        Routes.push_back(Route);
    }
    std::sort(Routes.begin(), Routes.end(), [](const FSimRoute& Left, const FSimRoute& Right)
    {
        return Left.FromSystemId != Right.FromSystemId
            ? Left.FromSystemId < Right.FromSystemId
            : Left.ToSystemId < Right.ToSystemId;
    });
    return Routes;
}

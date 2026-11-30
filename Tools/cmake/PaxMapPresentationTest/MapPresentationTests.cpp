#include "PaxMapPresentation.h"
#include <iostream>
#include <stdexcept>

namespace
{
void Check(bool Value, const char* Message)
{
    if (!Value) throw std::runtime_error(Message);
}
}

int main()
{
    using namespace PaxMapPresentation;
    try
    {
        Check(Relation(-1, 0, true) == ERelation::Unclaimed, "an unowned body is never hostile");
        Check(Relation(0, 0, false) == Relation(1, 1, false), "own markers use the same palette in both LAN seats");
        Check(Relation(1, 0, true) == Relation(0, 1, true), "hostile markers use the same palette in both LAN seats");
        Check(Relation(1, 0, false) == ERelation::Contact, "peaceful foreign control has a separate color");
        Check(ColorFor(ERelation::Own).Blue > ColorFor(ERelation::Own).Red, "own control remains cyan");
        Check(ColorFor(ERelation::Hostile).Red > ColorFor(ERelation::Hostile).Blue, "hostile control is warm");

        Check(ElevationTip(-100., 20., 5.) == 15., "a guide stops at the underside of a planet");
        Check(ElevationTip(-100., -115., 5.) == -110., "a body below the floor is pinned to its upper surface");
        Check(ElevationTip(-100., -98., 5.) == -100., "no line crosses a guide plane intersecting a body");
        Check(ElevationTip(-100., 20., 0.) == 20., "a ship guide still ends at its display position");

        const auto AtDeparture = TransitWake(0., 10., 200.);
        const auto NearDeparture = TransitWake(160., 10., 200.);
        const auto Cruising = TransitWake(10000., 10., 200.);
        const auto ZoomedOut = TransitWake(20000., 20., 400.);
        Check(!AtDeparture.Visible() && !NearDeparture.Visible(), "there is no wake behind the departure star");
        Check(Cruising.Visible() && Cruising.Near < Cruising.Seam && Cruising.Seam < Cruising.Far,
              "the lead stroke ends outside the marker and tapers at the tail");
        Check(Cruising.Far - Cruising.Near <= 320., "the wake uses a bounded screen-space length");
        Check(ZoomedOut.Far == 2. * Cruising.Far && ZoomedOut.Seam == 2. * Cruising.Seam,
              "zooming changes world length without changing pixel length");
        std::cout << "PASS map relations, body elevation and transit wake layout\n";
        return 0;
    }
    catch (const std::exception& Failure)
    {
        std::cerr << Failure.what() << '\n';
        return 1;
    }
}

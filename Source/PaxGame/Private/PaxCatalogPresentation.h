#pragma once

#include "CoreMinimal.h"

// The simulation catalog retains stable names and metadata for historical saves.
// These labels describe the current campaign in the player interface.
template <typename Definition>
FString CatalogDisplayName(const Definition& Entry)
{
    switch (Entry.Id)
    {
    case 2028: return TEXT("Versorgungsdepot");
    case 3020: return TEXT("Flottenlogistiker");
    case 8018: return TEXT("Munition nachfüllen");
    default: return UTF8_TO_TCHAR(Entry.Name.c_str());
    }
}

template <typename Definition>
FString CatalogDisplayDescription(const Definition& Entry)
{
    switch (Entry.Id)
    {
    case 1003: case 21003: return TEXT("Eine stabile Spule für interstellare Triebwerke.");
    case 1007: case 21007: return TEXT("Orbitale Infrastruktur für den Verkehr zwischen Sternsystemen.");
    case 1010: case 21010: return TEXT("Grundlegende Triebwerkstechnik für den lokalen Raumflug.");
    case 2011: return TEXT("Beschleunigt Fracht auf dem Weg in den Orbit.");
    case 2028: return TEXT("Versorgungsknoten für Schiffe im Einsatz.");
    case 2114: return TEXT("Schöpft Material aus den oberen Schichten eines Gasriesen ab.");
    case 3020: return TEXT("Unterstützt Flotten im Einsatz.");
    case 8018: return TEXT("Füllt die Munition eines eigenen Schiffs auf.");
    default: return UTF8_TO_TCHAR(Entry.Description.c_str());
    }
}

inline bool ShowCatalogStat(int32 StatId)
{
    switch (StatId)
    {
    case 4023: // Former exemption from propellant consumption.
    case 4150: // The map communicates reach to the current selection.
    case 4170: // Former propellant stock.
    case 4171: // Former propellant consumption modifier.
        return false;
    default:
        return true;
    }
}

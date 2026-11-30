#include "PaxSurvivalCatalogPresentation.h"

FString FPaxSurvivalCatalogPresentation::Modifier(EPaxSurvivalStat Stat,int32 Value)
{
    if(Stat==EPaxSurvivalStat::Count||Value==0)return FString();
    using S=EPaxSurvivalStat;
    const TCHAR* Name=TEXT("");
    const TCHAR* Unit=TEXT(" %");
    switch(Stat)
    {
    case S::Hull:Name=TEXT("Hülle");Unit=TEXT("");break;
    case S::Shield:Name=TEXT("Schild");Unit=TEXT("");break;
    case S::Speed:Name=TEXT("Tempo");break;
    case S::Damage:Name=TEXT("Waffenschaden");break;
    case S::Cadence:Name=TEXT("Feuertempo");break;
    case S::Range:return FString::Printf(TEXT("Waffenreichweite %+d %% · automatische Erfassung max. %g m"),
        Value,FPaxSectorSurvival::AutoAcquireRange/100.);
    case S::ProjectileSpeed:Name=TEXT("Geschossgeschwindigkeit");break;
    case S::Armour:Name=TEXT("Schadensreduktion / Treffer");Unit=TEXT("");break;
    case S::Evasion:Name=TEXT("Ausweichchance");break;
    case S::Pickup:return FString::Printf(TEXT("Bergungsradius %+0.2f m"),Value/100.);
    case S::Salvage:Name=TEXT("Schrottertrag");break;
    case S::Regeneration:Name=TEXT("Regeneration nach Trefferpause");Unit=TEXT(" Hülle/s");break;
    case S::Critical:Name=TEXT("Kritische Trefferchance");break;
    case S::Area:Name=TEXT("Wirkungsradius");break;
    case S::Chains:Name=TEXT("Lichtbogen-Kontakte");Unit=TEXT("");break;
    case S::Pierce:Name=TEXT("Durchdringung");Unit=TEXT("");break;
    case S::Slow:Name=TEXT("Verlangsamungsdauer");break;
    case S::Drones:Name=TEXT("Drohnen");Unit=TEXT("");break;
    case S::Revive:Name=TEXT("Wiederbelebungstempo");break;
    case S::BossDamage:Name=TEXT("Schaden gegen schwere Gegner");break;
    case S::ShieldOnKill:Name=TEXT("Schild / Abschuss");Unit=TEXT("");break;
    case S::HullOnKill:Name=TEXT("Hülle / Abschuss");Unit=TEXT("");break;
    case S::MovingDamage:Name=TEXT("Schaden in Bewegung");break;
    case S::LowHullDamage:Name=TEXT("Schaden unter 50 % Hülle");break;
    case S::Bounty:Name=TEXT("Schrott / Abschuss");Unit=TEXT("");break;
    case S::ShopDiscount:Name=TEXT("Shop-Preisnachlass");break;
    case S::RerollDiscount:Name=TEXT("Nachlass auf neue Angebote");break;
    case S::CounterPulse:Name=TEXT("Gegenschlag");Unit=TEXT(" Schaden");break;
    case S::Homing:Name=TEXT("Lenkwirkung");Unit=TEXT("");break;
    case S::Experience:Name=TEXT("Erfahrungsgewinn");break;
    default:return FString();
    }
    return FString::Printf(TEXT("%s %+d%s"),Name,Value,Unit);
}
FString FPaxSurvivalCatalogPresentation::ItemEffects(int32 Id)
{
    const auto* Item=FPaxSurvivalCatalog::Item(Id);if(!Item)return FString();
    FString Result=Modifier(Item->Stat,Item->Value);
    const FString Tradeoff=Modifier(Item->Tradeoff,Item->TradeoffValue);
    if(!Tradeoff.IsEmpty())Result+=TEXT(" · ")+Tradeoff;
    return Result;
}
FString FPaxSurvivalCatalogPresentation::WeaponBasics(int32 Id)
{
    const auto* Weapon=FPaxSurvivalCatalog::Weapon(Id);if(!Weapon)return FString();
    const FString Basis=FString::Printf(TEXT("Basis %d Schaden · %.1f Auslösungen/s"),
        Weapon->Damage,double(FPaxSectorSurvival::TicksPerSecond)/FMath::Max(1,Weapon->CooldownTicks));
    const int32 AutoRange=FPaxSectorSurvival::GetAutoAcquireRange(Weapon->Pattern,Weapon->Range,Weapon->Radius);
    FString Reach;
    using Pattern=EPaxSurvivalWeaponPattern;
    switch(Weapon->Pattern)
    {
    case Pattern::Mine: Reach=FString::Printf(TEXT("Mine am eigenen Ort · %.1f m Wirkungsradius"),Weapon->Radius/100.);break;
    case Pattern::Orbit: Reach=FString::Printf(TEXT("Drohnenbahn 8,3 m · %.1f m Trefferbereich"),Weapon->Radius/100.);break;
    case Pattern::Cryo:
    case Pattern::Nova: Reach=FString::Printf(TEXT("%.1f m Wirkungsradius"),Weapon->Radius/100.);break;
    default: Reach=FString::Printf(TEXT("%.1f m manuelle Reichweite"),Weapon->Range/100.);break;
    }
    return Basis+TEXT(" · ")+Reach+FString::Printf(TEXT(" · automatische Erfassung bis %g m"),AutoRange/100.);
}

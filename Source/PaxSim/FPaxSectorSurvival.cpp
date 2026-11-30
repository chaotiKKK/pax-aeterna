#include "FPaxSectorSurvival.h"

#include <algorithm>
#include <array>
#include <cstdlib>
#include <limits>

namespace
{
using Stat=EPaxSurvivalStat;
using Race=EPaxSurvivalRace;
using Pattern=EPaxSurvivalWeaponPattern;
using Phase=EPaxSurvivalPhase;
using Event=EPaxSurvivalEventKind;
using SurvivalError=EPaxSurvivalError;
using OfferKind=EPaxSurvivalOfferKind;

constexpr int32_t MaxWeaponTier=5;
constexpr int32_t PlayerRadius=140;
constexpr int32_t ReviveDistance=670;
constexpr int32_t MinSpawnDistance=2200;
constexpr int32_t MaxSpawnDistance=3100;
constexpr int32_t SpawnDistanceFromCrew=1750;
constexpr FPaxSurvivalPoint RingDirections[]={
    {1000,0},{924,383},{707,707},{383,924},{0,1000},{-383,924},{-707,707},{-924,383},
    {-1000,0},{-924,-383},{-707,-707},{-383,-924},{0,-1000},{383,-924},{707,-707},{924,-383}
};

FPaxSurvivalResult Fail(SurvivalError Reason,const char* Message) { return {Reason,Message}; }
FPaxSurvivalPoint operator+(FPaxSurvivalPoint A,FPaxSurvivalPoint B) { return {A.X+B.X,A.Y+B.Y}; }
FPaxSurvivalPoint operator-(FPaxSurvivalPoint A,FPaxSurvivalPoint B) { return {A.X-B.X,A.Y-B.Y}; }
int64_t LengthSq(FPaxSurvivalPoint P) { return int64_t{P.X}*P.X+int64_t{P.Y}*P.Y; }
bool Within(FPaxSurvivalPoint A,FPaxSurvivalPoint B,int32_t Radius) { return LengthSq(A-B)<=int64_t{Radius}*Radius; }
int32_t IntegerLength(FPaxSurvivalPoint P)
{
    uint64_t Square=LengthSq(P),Result=0;
    for(uint64_t Bit=1ull<<30;Bit;Bit>>=2)
    {
        if(Square>=Result+Bit) { Square-=Result+Bit; Result=(Result>>1)+Bit; }
        else { Result>>=1; }
    }
    return static_cast<int32_t>(Result);
}
FPaxSurvivalPoint Unit(FPaxSurvivalPoint P,int32_t Magnitude,int32_t Deadzone=0)
{
    const int32_t Length=std::max(Deadzone,IntegerLength(P));
    return Length ? FPaxSurvivalPoint{static_cast<int32_t>(int64_t{P.X}*Magnitude/Length),
        static_cast<int32_t>(int64_t{P.Y}*Magnitude/Length)} : FPaxSurvivalPoint{};
}
FPaxSurvivalPoint Confine(FPaxSurvivalPoint P,int32_t Radius)
{
    constexpr auto Width=FPaxSectorSurvival::ArenaHalfWidth,Height=FPaxSectorSurvival::ArenaHalfHeight;
    return {std::clamp(P.X,-Width+Radius,Width-Radius),std::clamp(P.Y,-Height+Radius,Height-Radius)};
}
bool SweepHits(FPaxSurvivalPoint From,FPaxSurvivalPoint To,FPaxSurvivalPoint Center,int32_t Radius)
{
    if(Center.X<std::min(From.X,To.X)-Radius || Center.X>std::max(From.X,To.X)+Radius
        || Center.Y<std::min(From.Y,To.Y)-Radius || Center.Y>std::max(From.Y,To.Y)+Radius) return false;
    const auto Delta=To-From, Relative=Center-From;
    const int64_t Side=int64_t{Relative.X}*Delta.X+int64_t{Relative.Y}*Delta.Y;
    const int64_t Line=LengthSq(Delta);
    if(Side<=0) return Within(From,Center,Radius);
    if(Side>=Line) return Within(To,Center,Radius);
    const int64_t Cross=int64_t{Relative.X}*Delta.Y-int64_t{Relative.Y}*Delta.X;
    return Cross*Cross<=int64_t{Radius}*Radius*Line;
}
int32_t Scale(int32_t Value,int32_t Delta)
{ return static_cast<int32_t>(int64_t{Value}*std::clamp<int32_t>(100+Delta,15,500)/100); }
bool Living(const FPaxSurvivalPlayer& Unit) { return Unit.bConnected && !Unit.bDowned && Unit.Health>0; }
bool Unlocked(const FPaxSurvivalArchetypeDefinition& Definition,const std::vector<int32_t>& Unlocks)
{ return Definition.bStarter || std::find(Unlocks.begin(),Unlocks.end(),Definition.Id)!=Unlocks.end(); }
template<class Type> const Type* FromId(const std::vector<Type>& Rows,int32_t Id)
{ return Id>0 && static_cast<size_t>(Id)<=Rows.size() ? &Rows[static_cast<size_t>(Id-1)] : nullptr; }
}

const std::vector<FPaxSurvivalWeaponDefinition>& FPaxSurvivalCatalog::Weapons()
{
    static const std::vector<FPaxSurvivalWeaponDefinition> Rows{
        {1,"coil_lance","Spulenlanze","Präziser kinetischer Schuss auf große Entfernung.",Pattern::Bolt,27,16,3550,275,78,12},
        {2,"fusillade","Kaskadenkanone","Feuert eine Dreierserie mit leicht versetztem Fächer.",Pattern::Burst,12,24,3050,245,76,14},
        {3,"ion_fan","Ionenfächer","Drei Ionenblitze verlangsamen verfolgte Ziele.",Pattern::Fan,13,28,2900,195,83,15},
        {4,"prism_beam","Prismenstrahl","Sofortiger Strahl durch mehrere Ziele auf einer Linie.",Pattern::Beam,28,25,4220,0,155,17},
        {5,"arc_relay","Lichtbogen-Relais","Springt von einem Ziel auf nahe Verfolger.",Pattern::Arc,25,24,3040,0,1040,16},
        {6,"grav_torpedo","Gravtorpedo","Schweres Projektil mit großem Explosionsradius.",Pattern::Torpedo,41,43,3720,160,670,24},
        {7,"proxy_mine","Orbitmine","Lässt eine Mine zurück, die Verfolger beim Näherkommen sprengt.",Pattern::Mine,38,34,2370,0,620,19},
        {8,"drone_ring","Wachdrohnen","Umlaufende Drohnen schlagen nahe Gegner zurück.",Pattern::Orbit,17,22,1920,0,310,18},
        {9,"plasma_bloom","Plasmablüte","Hinterlässt beim Aufprall ein kurzlebiges Plasmafeld.",Pattern::Plasma,29,36,3000,165,520,22},
        {10,"cryo_pulse","Kryopuls","Schockwelle um das eigene Schiff verlangsamt jede erfasste Drohne.",Pattern::Cryo,21,25,1320,0,1320,17},
        {11,"shard_accelerator","Splitterbeschleuniger","Geschoss prallt nach Treffern auf weitere Ziele ab.",Pattern::Ricochet,22,23,3340,255,92,20},
        {12,"gravity_well","Gravitationssenke","Zieht Gegner zusammen und verstärkt folgende Flächentreffer.",Pattern::Well,15,44,3140,0,1200,25},
        {13,"sunburst","Sonnenschwarm","Drei Raketen justieren ihren Flug nach dem Abschuss.",Pattern::Homing,13,31,3350,190,86,23},
        {14,"disruptor_needle","Störnadeln","Markierte Ziele erleiden mehr Schaden durch alle Mitspieler.",Pattern::Disruptor,18,17,3450,295,67,19},
        {15,"aegis_nova","Ägisnova","Nahbereichsstoß regeneriert bei Treffern den eigenen Schild.",Pattern::Nova,23,31,1520,0,1520,23}
    };
    return Rows;
}

const std::vector<FPaxSurvivalEnemyDefinition>& FPaxSurvivalCatalog::Enemies()
{
    static const std::vector<FPaxSurvivalEnemyDefinition> Rows{
        {1,"scrapper","Schrottdrohne",18,24,138,8,1,3},
        {2,"rift_runner","Spaltenjäger",22,37,115,7,2,3},
        {3,"corsair","Korsaren-Drohne",42,24,155,9,3,5},
        {4,"spore_bastion","Sporenbastion",80,18,224,13,5,7},
        {5,"siege_brute","Belagerungskoloss",145,20,270,21,8,10},
        {6,"prism_sentinel","Prismenwächter",650,18,390,24,6,45},
        {7,"relay_warden","Relais-Hüter",68,24,175,12,10,8}
    };
    return Rows;
}

const std::vector<FPaxSurvivalAbilityDefinition>& FPaxSurvivalCatalog::Abilities()
{
    static const std::vector<FPaxSurvivalAbilityDefinition> Rows{
        {1,"aegis_impulse","Ägisimpuls","Lädt den Schild voll, schützt kurz vor Treffern und stößt Gegner im Nahbereich zurück.",360,1800,560,24},
        {2,"mycelial_surge","Myzelwoge","Heilt die Hülle und verlangsamt Gegner in einer weiten Sporenwelle.",420,2300,105,0},
        {3,"prism_lance","Prismenlanze","Durchschlägt Gegner auf einer langen Linie in Blickrichtung.",330,5200,125,180}
    };
    return Rows;
}

const std::vector<FPaxSurvivalArchetypeDefinition>& FPaxSurvivalCatalog::Archetypes()
{
    static const std::vector<FPaxSurvivalArchetypeDefinition> Rows{
        {1,Race::Terran,"Sektorwache","Vorhut","Terranische Korvette mit zuverlässiger Spulenlanze.",112,24,86,1,Stat::Armour,Stat::Count,2,0,true},
        {2,Race::Terran,"Brechlanze","Brecher","Schwerer Rumpf und Torpedos bieten Flächenfeuer.",139,16,76,6,Stat::Area,Stat::Cadence,22,-10,false},
        {3,Race::Terran,"Fernwacht","Präzision","Lange Feuerlinien und leichter Rumpf.",94,20,88,4,Stat::Range,Stat::Armour,24,-2,false},
        {4,Race::Terran,"Schwarmhafen","Träger","Trägt schon beim Start eine zusätzliche Wachdrohne.",103,16,82,8,Stat::Drones,Stat::Damage,1,-9,false},
        {5,Race::Terran,"Rettungskorvette","Rettung","Übernimmt riskante Teamrettungen und kontert im Nahbereich.",111,22,90,15,Stat::Revive,Stat::Range,50,-12,false},
        {6,Race::Terran,"Konzessionspilot","Handel","Rüstet günstig nach. Leichte Abschirmung spart Masse.",98,12,86,2,Stat::ShopDiscount,Stat::Shield,16,-6,false},
        {7,Race::Terran,"Sturmtalon","Risiko","Mehr Feuerkraft bei beschädigter Hülle.",112,13,94,3,Stat::LowHullDamage,Stat::Armour,36,-3,false},
        {8,Race::Terran,"Greiftraktor","Bergung","Zieht Wrackteile aus großer Entfernung an.",104,18,87,11,Stat::Pickup,Stat::Damage,460,-7,false},
        {9,Race::Terran,"Kurvenjäger","Flanke","Profitiert von dauerhaftem Manövrieren.",91,20,102,13,Stat::MovingDamage,Stat::Hull,20,-4,false},
        {10,Race::Terran,"Kolossjäger","Belagerung","Spezialistin gegen territoriale Wächter.",107,18,84,14,Stat::BossDamage,Stat::Cadence,32,-7,false},
        {11,Race::Organic,"Myzel-Wächter","Vorhut","Selbstheilender Organikrumpf und springendes Relais.",110,13,88,5,Stat::Regeneration,Stat::Count,3,0,true},
        {12,Race::Organic,"Sporenkanzler","Brecher","Hält mit abkühlenden Sporen Trefferräume offen.",139,8,76,10,Stat::Slow,Stat::Range,16,-5,false},
        {13,Race::Organic,"Nervenleiter","Präzision","Sensorfäden finden Zusatzsprünge für Lichtbögen.",97,10,93,5,Stat::Chains,Stat::Shield,1,-4,false},
        {14,Race::Organic,"Brutmond","Träger","Nährt einen erweiterten Drohnenreigen.",126,12,78,8,Stat::Drones,Stat::Speed,1,-8,false},
        {15,Race::Organic,"Wurzelhüter","Rettung","Aufgefangene Impulse geben in Notlagen Schutz.",115,15,85,15,Stat::CounterPulse,Stat::Cadence,7,-8,false},
        {16,Race::Organic,"Fadenmakler","Handel","Findet mit geringerem Ausschuss neue Angebote.",106,17,87,9,Stat::RerollDiscount,Stat::Damage,24,-5,false},
        {17,Race::Organic,"Jagdspore","Risiko","Repariert sich durch überwältigte Gegner.",92,10,97,3,Stat::HullOnKill,Stat::Shield,2,-5,false},
        {18,Race::Organic,"Zersetzer","Bergung","Isoliert zusätzliche Legierungen aus Resten.",104,12,87,7,Stat::Salvage,Stat::Range,22,-7,false},
        {19,Race::Organic,"Flinkgewebe","Flanke","Schneller Seitenschub und leichte Ausweichmembran.",82,9,110,13,Stat::Evasion,Stat::Hull,9,-3,false},
        {20,Race::Organic,"Singularmyzel","Belagerung","Bündelt Feinde in einer frühen Gravitationssenke.",122,8,80,12,Stat::Area,Stat::Cadence,24,-10,false},
        {21,Race::Crystalline,"Prisma-Läufer","Vorhut","Kristalliner Schildträger mit geradem Prismenstrahl.",91,37,89,4,Stat::Range,Stat::Count,8,0,true},
        {22,Race::Crystalline,"Panzerfacette","Brecher","Bricht durch Druckwellen und lädt Schild bei Abschüssen.",120,29,77,6,Stat::ShieldOnKill,Stat::Speed,3,-5,false},
        {23,Race::Crystalline,"Spektralauge","Präzision","Gebündelte Strahlen durchschneiden dichte Fronten.",80,34,91,4,Stat::Pierce,Stat::Hull,2,-4,false},
        {24,Race::Crystalline,"Resonanznest","Träger","Kristallischer Träger mit weitem Drohnenring.",87,39,82,8,Stat::Drones,Stat::Damage,1,-7,false},
        {25,Race::Crystalline,"Schildweber","Rettung","Sichert beschädigte Flügel mit Ägisimpulsen.",90,46,81,15,Stat::Revive,Stat::Cadence,55,-10,false},
        {26,Race::Crystalline,"Quarzkurator","Handel","Nutzen aus Erfahrung statt Zusatzpanzerung.",85,30,89,11,Stat::Experience,Stat::Armour,26,-2,false},
        {27,Race::Crystalline,"Rissspektrum","Risiko","Weniger Puffer für deutlich häufigere kritische Treffer.",82,27,95,14,Stat::Critical,Stat::Shield,14,-5,false},
        {28,Race::Crystalline,"Splitterreeder","Bergung","Herkunft von gegnerischer Technik ist bares Kopfgeld.",93,31,87,7,Stat::Bounty,Stat::Speed,1,-5,false},
        {29,Race::Crystalline,"Gezeitenprisma","Flanke","Verbessert die Kurskorrekturen geführter Waffen.",79,28,105,13,Stat::Homing,Stat::Armour,38,-2,false},
        {30,Race::Crystalline,"Kernbrecher","Belagerung","Führt schweren Beschuss gegen Wächter und Kolosse.",98,31,79,9,Stat::BossDamage,Stat::Speed,38,-5,false}
    };
    return Rows;
}

const std::vector<FPaxSurvivalItemDefinition>& FPaxSurvivalCatalog::Items()
{
    struct ItemFamily
    {
        const char* Name;
        const char* Description;
        Stat Attribute, Tradeoff;
        int32_t BaseValue, BasePrice, Cost;
    };
    static const ItemFamily Families[]={
        {"Verbundhaut","Hüllenplatten erhöhen die maximalen Strukturpunkte.",Stat::Hull,Stat::Count,6,6,0},
        {"Phasenschild","Vergrößert die wiederaufladbare Schildreserve.",Stat::Shield,Stat::Count,5,6,0},
        {"Vektordüse","Schnellere Kurven auf Kosten der Panzerung.",Stat::Speed,Stat::Armour,5,8,-1},
        {"Leistungsbrücke","Mehr Waffenschaden, schwächerer Schildpuffer.",Stat::Damage,Stat::Shield,7,8,-2},
        {"Kühlschleife","Feuert schneller, reduziert jedoch Projektilreichweite.",Stat::Cadence,Stat::Range,7,9,-2},
        {"Fokusspiegel","Verbessert Zielerfassung und Feuerdistanz.",Stat::Range,Stat::Count,10,8,0},
        {"Massentreiber","Beschleunigt sichtbare Flugkörper.",Stat::ProjectileSpeed,Stat::Count,13,8,0},
        {"Ablativlamellen","Verringert Schaden pro Treffer, macht den Rumpf träger.",Stat::Armour,Stat::Speed,2,8,-2},
        {"Gestörte Signatur","Feindliche Treffer können am Hologramm vorbeigehen.",Stat::Evasion,Stat::Count,3,9,0},
        {"Traktoranker","Vergrößert die Reichweite für geborgene Teile.",Stat::Pickup,Stat::Count,125,6,0},
        {"Veredler","Erhöht den Legierungsertrag beim Einsammeln.",Stat::Salvage,Stat::Count,10,8,0},
        {"Wundmyzel","Regeneriert nach kurzer Pause ohne erlittene Treffer Struktur.",Stat::Regeneration,Stat::Count,2,9,0},
        {"Rissoptik","Präzision erhöht die Chance für kritische Treffer.",Stat::Critical,Stat::Count,4,10,0},
        {"Stoßwellenlinse","Vergrößert Explosions- und Pulsradien.",Stat::Area,Stat::Count,9,9,0},
        {"Relaisdoppelknoten","Lichtbögen erreichen weitere Ziele pro Auslösung.",Stat::Chains,Stat::Count,1,12,0},
        {"Schichtteiler","Steigert die Durchdringung von Strahlen und Bolzen.",Stat::Pierce,Stat::Count,1,12,0},
        {"Kaltplasmazelle","Verlängert aktive Ionen- und Kryoverlangsamung.",Stat::Slow,Stat::Count,9,8,0},
        {"Schwarm-Bucht","Erweitert die Anzahl der Wachdrohnen.",Stat::Drones,Stat::Cadence,1,13,-2},
        {"Rettungstether","Richtet Verbündete schneller wieder auf.",Stat::Revive,Stat::Count,12,7,0},
        {"Kernortsensor","Verstärkt Treffer auf Bosse und schwere Kolosse.",Stat::BossDamage,Stat::Count,13,9,0},
        {"Ägisrücklauf","Füllt nach Abschüssen eigene Schildenergie.",Stat::ShieldOnKill,Stat::Count,2,11,0},
        {"Recyclingranke","Verwandelt eigene Abschüsse in Strukturreparatur.",Stat::HullOnKill,Stat::Count,1,11,0},
        {"Manöverregler","Belohnt aktiven Schub mit höherem Waffenschaden.",Stat::MovingDamage,Stat::Count,8,8,0},
        {"Bruchschalter","Lädt bei niedriger Hülle die Waffen stärker.",Stat::LowHullDamage,Stat::Count,13,8,0},
        {"Kopfgeldsender","Zahlt beim Abschuss zusätzliche Legierung aus.",Stat::Bounty,Stat::Count,1,11,0},
        {"Werftvertrag","Reduziert die Preise neuer Shop-Angebote.",Stat::ShopDiscount,Stat::Count,4,8,0},
        {"Umleitungs-Chip","Senkt die Kosten für erneuertes Inventar.",Stat::RerollDiscount,Stat::Count,7,7,0},
        {"Abwehrspeicher","Antwortet auf einen eingesteckten Treffer mit einem Puls.",Stat::CounterPulse,Stat::Count,5,10,0},
        {"Zielsymbiont","Verbessert automatische Kurskorrekturen geführter Raketen.",Stat::Homing,Stat::Count,16,8,0},
        {"Gefechtsarchiv","Erhöht Erfahrung aus geborgenen Navigationsdaten.",Stat::Experience,Stat::Count,12,7,0}
    };
    static const std::vector<FPaxSurvivalItemDefinition> Rows=[] {
        std::vector<FPaxSurvivalItemDefinition> Result;
        Result.reserve(210);
        const char* Grades[]={"I","II","III","IV","V","VI","VII"};
        for (int32_t Family=1;Family<=30;++Family)
        {
            const auto& Definition=Families[Family-1];
            for (int32_t Tier=1;Tier<=7;++Tier)
            {
                const bool Discrete=Definition.Attribute==Stat::Chains || Definition.Attribute==Stat::Pierce
                    || Definition.Attribute==Stat::Drones || Definition.Attribute==Stat::Bounty;
                const int32_t Bonus=Definition.BaseValue*(Discrete ? (Tier+1)/2 : Tier);
                Result.push_back({Family*10+Tier,Family,Tier,1+(Tier-1)*3+Family%3,
                    Definition.BasePrice + Tier*3 + Tier*Tier,
                    std::string(Definition.Name)+" "+Grades[Tier-1],Definition.Description,
                    Definition.Attribute,Definition.Tradeoff,Bonus,Definition.Cost*Tier});
            }
        }
        return Result;
    }();
    return Rows;
}

const FPaxSurvivalArchetypeDefinition* FPaxSurvivalCatalog::Archetype(int32_t Id) { return FromId(Archetypes(),Id); }
const FPaxSurvivalWeaponDefinition* FPaxSurvivalCatalog::Weapon(int32_t Id) { return FromId(Weapons(),Id); }
const FPaxSurvivalEnemyDefinition* FPaxSurvivalCatalog::Enemy(int32_t Id) { return FromId(Enemies(),Id); }
const FPaxSurvivalAbilityDefinition* FPaxSurvivalCatalog::Ability(int32_t Id) { return FromId(Abilities(),Id); }
int32_t FPaxSurvivalCatalog::AbilityIdForArchetype(int32_t ArchetypeId)
{
    const auto* Definition=Archetype(ArchetypeId);
    return Definition ? static_cast<int32_t>(Definition->Race)+1 : 0;
}
const FPaxSurvivalItemDefinition* FPaxSurvivalCatalog::Item(int32_t Id)
{
    const int32_t Family=Id/10,Tier=Id%10;
    return Family>=1 && Family<=30 && Tier>=1 && Tier<=7 ? &Items()[(Family-1)*7+Tier-1] : nullptr;
}

int32_t FPaxSectorSurvival::ExperienceThreshold(int32_t Level)
{
    return Level*14+Level*Level*5;
}

int32_t FPaxSectorSurvival::WaveDurationSeconds(int32_t Wave)
{
    return 20+(std::clamp(Wave,1,WaveCount)-1)*70/(WaveCount-1);
}

FPaxSurvivalResult FPaxSectorSurvival::Start(const FPaxSurvivalSetup& Setup)
{
    if(Setup.PlayerCount<1 || Setup.PlayerCount>MaxPlayers)
        return Fail(SurvivalError::InvalidSetup,"Eine Mission unterstützt ein bis vier Personen.");
    for(int32_t Slot=0;Slot<Setup.PlayerCount;++Slot)
    {
        const auto* Definition=FPaxSurvivalCatalog::Archetype(Setup.ArchetypeIds[Slot]);
        if(!Definition || !Unlocked(*Definition,Setup.UnlockedIds[Slot]))
            return Fail(SurvivalError::InvalidSetup,"Dieses Startschiff ist noch nicht freigeschaltet.");
    }
    *this=FPaxSectorSurvival{};
    Seed=RandomState=Setup.Seed;
    State.Players.reserve(Setup.PlayerCount);
    State.Enemies.reserve(EnemyCap);
    State.SpawnTelegraphs.reserve(SpawnTelegraphCap);
    State.Projectiles.reserve(ProjectileCap);
    State.Pickups.reserve(PickupCap);
    Events.reserve(EventCap);
    for(int32_t Slot=0;Slot<Setup.PlayerCount;++Slot)
    {
        FPaxSurvivalPlayer Unit;
        Unit.Id=Slot+1;
        Unit.ArchetypeId=Setup.ArchetypeIds[Slot];
        const auto& Design=*FPaxSurvivalCatalog::Archetype(Unit.ArchetypeId);
        Unit.Weapons.push_back({Design.WeaponId,1,0});
        Unit.Currency=12;
        Recalculate(Unit);
        Unit.Health=Unit.MaxHealth;Unit.Shield=Unit.MaxShield;
        State.Players.push_back(std::move(Unit));
    }
    StartWave();
    return {};
}

FPaxSurvivalPlayer* FPaxSectorSurvival::Player(int32_t Id)
{ return Id>0 && static_cast<size_t>(Id)<=State.Players.size() ? &State.Players[Id-1] : nullptr; }
const FPaxSurvivalPlayer* FPaxSectorSurvival::Player(int32_t Id) const
{ return Id>0 && static_cast<size_t>(Id)<=State.Players.size() ? &State.Players[Id-1] : nullptr; }

FPaxSurvivalResult FPaxSectorSurvival::SetInput(int32_t PlayerId,const FPaxSurvivalInput& Input)
{
    const auto* Unit=Player(PlayerId);
    if(!Unit || !Unit->bConnected) return Fail(SurvivalError::InvalidPlayer,"Das Schiff ist nicht verbunden.");
    for(const int32_t Axis:{Input.MoveX,Input.MoveY,Input.AimX,Input.AimY})
        if(Axis<-1000 || Axis>1000) return Fail(SurvivalError::InvalidInput,"Die Steuerachse liegt außerhalb des zulässigen Bereichs.");
    Inputs[PlayerId-1]=Input;
    return {};
}

FPaxSurvivalResult FPaxSectorSurvival::ActivateAbility(int32_t PlayerId)
{
    auto* Unit=Player(PlayerId);
    if(!Unit||!Unit->bConnected) return Fail(SurvivalError::InvalidPlayer,"Dieses Schiff ist nicht verbunden.");
    if(State.Phase!=Phase::Wave) return Fail(SurvivalError::WrongPhase,"Fraktionsfähigkeiten sind während einer Welle verfügbar.");
    if(!Living(*Unit)) return Fail(SurvivalError::Unavailable,"Ein ausgefallenes Schiff kann keine Fähigkeit einsetzen.");
    const int32_t AbilityId=FPaxSurvivalCatalog::AbilityIdForArchetype(Unit->ArchetypeId);
    const auto* Ability=FPaxSurvivalCatalog::Ability(AbilityId);
    if(!Ability) return Fail(SurvivalError::Unavailable,"Für dieses Schiff ist keine Fähigkeit verfügbar.");
    if(Unit->AbilityCooldownTicks>0) return Fail(SurvivalError::Cooldown,"Die Fraktionsfähigkeit lädt noch auf.");

    Unit->AbilityCooldownTicks=Ability->CooldownTicks;
    const auto& Input=Inputs[PlayerId-1];
    if(AbilityId==1)
    {
        const int32_t Restored=Unit->MaxShield-Unit->Shield;
        Unit->Shield=Unit->MaxShield;
        Unit->InvulnerableTicks=std::max(Unit->InvulnerableTicks,Ability->DurationTicks);
        for(auto& Enemy:State.Enemies)
        {
            if(Enemy.Health<=0||!Within(Unit->Position,Enemy.Position,Ability->Radius)) continue;
            FPaxSurvivalPoint Away=Enemy.Position-Unit->Position;
            if(LengthSq(Away)==0) Away={Enemy.Id%2?1000:-1000,0};
            Enemy.Position=Confine(Enemy.Position+::Unit(Away,Ability->Power),FPaxSurvivalCatalog::Enemy(Enemy.DefinitionId)->Radius);
        }
        Emit({0,0,Event::AbilityActivated,Unit->Id,0,AbilityId,Unit->Position,
            {Unit->Position.X+Ability->Radius,Unit->Position.Y},Restored,true});
    }
    else if(AbilityId==2)
    {
        const int32_t Heal=std::max(18,Unit->MaxHealth/3);
        const int32_t Restored=std::min(Heal,Unit->MaxHealth-Unit->Health);
        Unit->Health+=Restored;
        for(auto& Enemy:State.Enemies)
            if(Enemy.Health>0&&Within(Unit->Position,Enemy.Position,Ability->Radius))
                Enemy.SlowTicks=std::max(Enemy.SlowTicks,Ability->Power);
        Emit({0,0,Event::AbilityActivated,Unit->Id,0,AbilityId,Unit->Position,
            {Unit->Position.X+Ability->Radius,Unit->Position.Y},Restored,true});
    }
    else
    {
        FPaxSurvivalPoint Direction{Input.AimX,Input.AimY};
        if(LengthSq(Direction)==0)
        {
            const FPaxSurvivalEnemy* Nearest=nullptr;
            int64_t NearestDistance=int64_t{Ability->Radius}*Ability->Radius;
            for(const auto& Enemy:State.Enemies)
            {
                if(Enemy.Health<=0) continue;
                const int64_t Distance=LengthSq(Enemy.Position-Unit->Position);
                if(Distance<=NearestDistance){Nearest=&Enemy;NearestDistance=Distance;}
            }
            if(Nearest) Direction=Nearest->Position-Unit->Position;
        }
        if(LengthSq(Direction)==0) Direction={1000,0};
        const FPaxSurvivalPoint End=Unit->Position+::Unit(Direction,Ability->Radius);
        Emit({0,0,Event::AbilityActivated,Unit->Id,0,AbilityId,Unit->Position,End,Ability->Power,true});
        const int32_t Damage=Scale(Ability->Power,Unit->GetModifier(Stat::Damage));
        for(auto& Enemy:State.Enemies)
            if(Enemy.Health>0&&SweepHits(Unit->Position,End,Enemy.Position,Ability->DurationTicks+FPaxSurvivalCatalog::Enemy(Enemy.DefinitionId)->Radius))
                Impact(*Unit,Enemy,Damage,4,true);
    }
    return {};
}

FPaxSurvivalResult FPaxSectorSurvival::SetJoiningArchetype(int32_t PlayerId,int32_t ArchetypeId,const std::vector<int32_t>& Unlocks)
{
    auto* Unit=Player(PlayerId);
    if(!Unit || Unit->bConnected) return Fail(SurvivalError::InvalidPlayer,"Die Startwahl erfordert einen freien, nicht verbundenen Spielerplatz.");
    if((State.Phase!=Phase::Shop && (State.Phase!=Phase::Wave || State.Wave!=1)) || Unit->bParticipationStarted)
        return Fail(SurvivalError::WrongPhase,"Der vorhandene Einsatz bleibt bei einer Neuverbindung erhalten.");
    const auto* Design=FPaxSurvivalCatalog::Archetype(ArchetypeId);
    if(!Design || !Unlocked(*Design,Unlocks)) return Fail(SurvivalError::Unavailable,"Dieses Startschiff ist noch nicht freigeschaltet.");
    Unit->ArchetypeId=ArchetypeId;
    Unit->Weapons={{Design->WeaponId,1,0}};
    Unit->Position={0,((PlayerId-1)*2-static_cast<int32_t>(State.Players.size())+1)*290};
    Unit->Currency=State.Wave==1 ? 12 : std::min(32,12+State.CompletedWaves*2);
    Recalculate(*Unit);
    Unit->Health=Unit->MaxHealth;Unit->Shield=Unit->MaxShield;
    Unit->bDowned=false;Unit->ReviveTicks=0;
    return {};
}

FPaxSurvivalResult FPaxSectorSurvival::SetConnected(int32_t PlayerId,bool bConnected)
{
    auto* Unit=Player(PlayerId);
    if(!Unit) return Fail(SurvivalError::InvalidPlayer,"Spielerplatz unbekannt.");
    if(Unit->bConnected==bConnected) return {};
    Unit->bConnected=bConnected;
    Unit->bReady=false;
    Unit->ReviveTicks=0;
    Inputs[PlayerId-1]={};
    if(bConnected)
    {
        Unit->bParticipationStarted=true;
        if(State.Phase==Phase::Shop && Unit->Offers.empty())
        {
            Unit->Shield=Unit->MaxShield;
            if(Unit->bDowned) {Unit->bDowned=false;Unit->Health=Unit->MaxHealth/2;}
            MakeOffers(*Unit);
        }
    }
    if(!bConnected && State.Phase==Phase::Shop) TryAdvanceShop();
    return {};
}

int32_t FPaxSectorSurvival::GetMoveSpeed(int32_t PlayerId) const
{
    const auto* Unit=Player(PlayerId);
    const auto* Design=Unit ? FPaxSurvivalCatalog::Archetype(Unit->ArchetypeId) : nullptr;
    return Design ? std::clamp(Scale(Design->Speed,Unit->GetModifier(Stat::Speed)),35,220) : 0;
}

int32_t FPaxSectorSurvival::ConnectedCount() const
{
    return static_cast<int32_t>(std::count_if(State.Players.begin(),State.Players.end(),
        [](const auto& Unit){return Unit.bConnected;}));
}

uint32_t FPaxSectorSurvival::Roll(uint32_t Bound)
{
    uint64_t Word=(RandomState+=0x9E3779B97F4A7C15ull);
    Word=(Word^(Word>>30))*0xBF58476D1CE4E5B9ull;
    Word=(Word^(Word>>27))*0x94D049BB133111EBull;
    return static_cast<uint32_t>((Word^(Word>>31))%std::max(1u,Bound));
}

void FPaxSectorSurvival::Emit(FPaxSurvivalEvent Entry)
{
    Entry.Sequence=NextEventSequence++;
    Entry.ServerTick=State.ElapsedTicks;
    if(Events.size()>=EventCap)
        Events.erase(Events.begin(),Events.begin()+EventCap/4);
    Events.push_back(Entry);
}

void FPaxSectorSurvival::Recalculate(FPaxSurvivalPlayer& Unit)
{
    const auto& Design=*FPaxSurvivalCatalog::Archetype(Unit.ArchetypeId);
    Unit.Modifiers.fill(0);
    const auto Add=[&](Stat Key,int32_t Value) {
        if(Key!=Stat::Count) Unit.Modifiers[static_cast<int32_t>(Key)]+=Value;
    };
    Add(Design.Trait,Design.TraitValue);Add(Design.Tradeoff,Design.TradeoffValue);
    for(int32_t Id:Unit.Items)
    {
        const auto& Definition=*FPaxSurvivalCatalog::Item(Id);
        Add(Definition.Stat,Definition.Value);Add(Definition.Tradeoff,Definition.TradeoffValue);
    }
    const int32_t OldHealth=Unit.MaxHealth,OldShield=Unit.MaxShield;
    Unit.MaxHealth=std::clamp(Design.Health+Unit.GetModifier(Stat::Hull),40,450);
    Unit.MaxShield=std::clamp(Design.Shield+Unit.GetModifier(Stat::Shield),0,250);
    if(!Unit.bDowned) Unit.Health=std::clamp(Unit.Health+std::max(0,Unit.MaxHealth-OldHealth),1,Unit.MaxHealth);
    Unit.Shield=std::clamp(Unit.Shield+std::max(0,Unit.MaxShield-OldShield),0,Unit.MaxShield);
}

void FPaxSectorSurvival::StartWave()
{
    State.Phase=Phase::Wave;
    ++State.Wave;
    State.PhaseTicksRemaining=WaveDurationSeconds(State.Wave)*TicksPerSecond;
    State.Enemies.clear();State.SpawnTelegraphs.clear();State.Projectiles.clear();State.Pickups.clear();
    SpawnTicks=0;SpawnedThisWave=0;
    for(auto& Unit:State.Players)
    {
        Unit.Position={0,((Unit.Id-1)*2-static_cast<int32_t>(State.Players.size())+1)*290};
        Unit.bReady=false;
        Unit.ReviveTicks=Unit.Rerolls=0;
        Unit.Offers.clear();
        Inputs[Unit.Id-1]={};
        for(auto& Slot:Unit.Weapons) Slot.CooldownTicks=0;
    }
    Emit({0,0,Event::WaveStarted,0,0,State.Wave,{},{},State.PhaseTicksRemaining});
}

void FPaxSectorSurvival::FinishWave()
{
    State.CompletedWaves=State.Wave;
    State.Enemies.clear();State.SpawnTelegraphs.clear();State.Projectiles.clear();State.Pickups.clear();
    if(State.Wave==WaveCount)
    {
        State.Phase=Phase::Victory;
        Emit({0,0,Event::Victory,0,0,State.Wave});
        return;
    }
    State.Phase=Phase::Shop;
    for(auto& Unit:State.Players)
    {
        if(!Unit.bConnected) continue;
        Unit.Currency+=15+State.CompletedWaves/2;
        Unit.Shield=Unit.MaxShield;
        Unit.Health=Unit.bDowned ? Unit.MaxHealth/2 : std::min(Unit.MaxHealth,Unit.Health+Unit.MaxHealth/4);
        Unit.bReady=Unit.bDowned=false;Unit.ReviveTicks=0;
        MakeOffers(Unit);
    }
    Emit({0,0,Event::ShopOpened,0,0,State.Wave});
}

void FPaxSectorSurvival::TryAdvanceShop()
{
    if(ConnectedCount()>0 && std::all_of(State.Players.begin(),State.Players.end(),
        [](const FPaxSurvivalPlayer& Unit){return !Unit.bConnected || Unit.bReady;}))
        StartWave();
}

void FPaxSectorSurvival::MakeOffers(FPaxSurvivalPlayer& Unit)
{
    Unit.Offers.clear();
    const auto Price=[&](int Cost){ return std::max(1,Scale(Cost,-std::clamp(Unit.GetModifier(Stat::ShopDiscount),0,45))); };
    Unit.Offers.reserve(6);
    const int32_t Rarity=std::min(7,1+(State.Wave+1)/3);
    const auto& Weapons=FPaxSurvivalCatalog::Weapons();
    const auto& Items=FPaxSurvivalCatalog::Items();
    const auto& Current=*FPaxSurvivalCatalog::Weapon(Unit.Weapons.front().WeaponId);
    const int32_t MergeRank=std::min(Unit.Weapons.front().Tier,MaxWeaponTier-1);
    Unit.Offers.push_back({NextOfferId++,Current.Id,MergeRank,Price(Current.Price+(MergeRank-1)*7),OfferKind::Weapon,false});
    const auto& NewWeapon=Weapons[Roll(static_cast<uint32_t>(Weapons.size()))];
    const int32_t NewTier=1+static_cast<int32_t>(Roll(static_cast<uint32_t>(std::min(3,Rarity))));
    Unit.Offers.push_back({NextOfferId++,NewWeapon.Id,NewTier,Price(NewWeapon.Price+(NewTier-1)*7),OfferKind::Weapon,false});
    for(int32_t Slot=0;Slot<3;++Slot)
    {
        const FPaxSurvivalItemDefinition* Choice=nullptr;
        for(int32_t Attempt=0;Attempt<16;++Attempt)
        {
            const auto& Item=Items[Roll(static_cast<uint32_t>(Items.size()))];
            if(Item.FirstWave>State.Wave+1 || Item.Tier>Rarity || std::any_of(Unit.Offers.begin(),Unit.Offers.end(),
                [&](const auto& Offer){return Offer.Kind==OfferKind::Item && Offer.DefinitionId==Item.Id;}))
                continue;
            Choice=&Item;
            break;
        }
        if(!Choice)
        {
            const int32_t Begin=static_cast<int32_t>(Roll(30));
            for(int32_t Offset=0;Offset<30;++Offset)
            {
                const auto& Item=Items[((Begin+Offset)%30)*7];
                if(Item.FirstWave<=State.Wave+1 && std::none_of(Unit.Offers.begin(),Unit.Offers.end(),
                    [&](const auto& Offer){return Offer.Kind==OfferKind::Item && Offer.DefinitionId==Item.Id;}))
                { Choice=&Item;break; }
            }
        }
        if(Choice) Unit.Offers.push_back({NextOfferId++,Choice->Id,Choice->Tier,Price(Choice->Price),OfferKind::Item,false});
    }
    Unit.Offers.push_back({NextOfferId++,0,1,Price(6+State.Wave/4),OfferKind::Repair,false});
}

FPaxSurvivalResult FPaxSectorSurvival::CheckShop(int32_t Id) const
{
    const auto* Unit=Player(Id);
    if(!Unit || !Unit->bConnected) return Fail(SurvivalError::InvalidPlayer,"Nur verbundene Spieler können ausrüsten.");
    if(State.Phase!=Phase::Shop) return Fail(SurvivalError::WrongPhase,"Ausrüstung ist zwischen den Wellen verfügbar.");
    if(Unit->bReady) return Fail(SurvivalError::AlreadyReady,"Hebe deinen Bereitschaftsstatus vor dem Umbau auf.");
    return {};
}

FPaxSurvivalResult FPaxSectorSurvival::Buy(int32_t PlayerId,int32_t OfferId)
{
    if(auto Gate=CheckShop(PlayerId);!Gate) return Gate;
    auto& Unit=*Player(PlayerId);
    const auto Offer=std::find_if(Unit.Offers.begin(),Unit.Offers.end(),[&](const auto& Entry){return Entry.Id==OfferId;});
    if(Offer==Unit.Offers.end() || Offer->bSold) return Fail(SurvivalError::Unavailable,"Dieses Angebot ist nicht verfügbar.");
    if(Unit.Currency<Offer->Price) return Fail(SurvivalError::Funds,"Für den Einkauf fehlen Legierungen.");
    if(Offer->Kind==OfferKind::Weapon)
    {
        auto Matching=std::find_if(Unit.Weapons.begin(),Unit.Weapons.end(),[&](const auto& Slot){
            return Slot.WeaponId==Offer->DefinitionId && Slot.Tier==Offer->Tier && Slot.Tier<MaxWeaponTier;
        });
        if(Matching!=Unit.Weapons.end()) ++Matching->Tier;
        else
        {
            if(Unit.Weapons.size()>=MaxWeapons) return Fail(SurvivalError::Slots,"Alle sechs Waffenplätze sind belegt.");
            Unit.Weapons.push_back({Offer->DefinitionId,Offer->Tier,0});
        }
    }
    else if(Offer->Kind==OfferKind::Item)
    {
        if(Unit.Items.size()>=96) return Fail(SurvivalError::Slots,"Die maximale Anzahl eingebauter Module ist erreicht.");
        Unit.Items.push_back(Offer->DefinitionId);
        Recalculate(Unit);
    }
    else
    {
        if(Unit.Health>=Unit.MaxHealth) return Fail(SurvivalError::Unavailable,"Die Hülle ist bereits intakt.");
        Unit.Health=std::min(Unit.MaxHealth,Unit.Health+std::max(28,Unit.MaxHealth/3));
    }
    Unit.Currency-=Offer->Price;Offer->bSold=true;
    Emit({0,0,Event::Purchase,Unit.Id,Offer->Id,Offer->DefinitionId,Unit.Position,{},Offer->Price});
    return {};
}

int32_t FPaxSectorSurvival::GetRerollPrice(int32_t PlayerId) const
{
    const auto* Unit=Player(PlayerId);
    if(!Unit || !Unit->bConnected || State.Phase!=Phase::Shop || Unit->Rerolls>=16) return -1;
    return std::max(1,Scale(4+Unit->Rerolls*2,-std::clamp(Unit->GetModifier(Stat::RerollDiscount),0,65)));
}

int32_t FPaxSectorSurvival::GetWeaponSellPrice(int32_t PlayerId,int32_t Slot) const
{
    const auto* Unit=Player(PlayerId);
    if(!Unit || !Unit->bConnected || State.Phase!=Phase::Shop || Unit->Weapons.size()<=1
        || Slot<0 || static_cast<size_t>(Slot)>=Unit->Weapons.size()) return -1;
    const auto& Current=Unit->Weapons[Slot];
    return (FPaxSurvivalCatalog::Weapon(Current.WeaponId)->Price+(Current.Tier-1)*7)/2;
}

FPaxSurvivalResult FPaxSectorSurvival::Reroll(int32_t PlayerId)
{
    if(auto Gate=CheckShop(PlayerId);!Gate) return Gate;
    auto& Unit=*Player(PlayerId);
    const int32_t Price=GetRerollPrice(PlayerId);
    if(Price<0) return Fail(SurvivalError::Unavailable,"Die Werft bietet in dieser Pause keine weiteren Lieferungen an.");
    if(Unit.Currency<Price) return Fail(SurvivalError::Funds,"Für neue Angebote fehlen Legierungen.");
    Unit.Currency-=Price;
    ++Unit.Rerolls;
    MakeOffers(Unit);
    return {};
}

FPaxSurvivalResult FPaxSectorSurvival::SellWeapon(int32_t PlayerId,int32_t Slot)
{
    if(auto Gate=CheckShop(PlayerId);!Gate) return Gate;
    auto& Unit=*Player(PlayerId);
    if(Slot<0 || static_cast<size_t>(Slot)>=Unit.Weapons.size()) return Fail(SurvivalError::Unavailable,"Waffenplatz unbekannt.");
    const int32_t Price=GetWeaponSellPrice(PlayerId,Slot);
    if(Price<0) return Fail(SurvivalError::Slots,"Mindestens eine Waffe muss ausgerüstet bleiben.");
    Unit.Currency+=Price;
    Unit.Weapons.erase(Unit.Weapons.begin()+Slot);
    return {};
}

FPaxSurvivalResult FPaxSectorSurvival::SetReady(int32_t PlayerId,bool bReady)
{
    auto* Unit=Player(PlayerId);
    if(!Unit || !Unit->bConnected) return Fail(SurvivalError::InvalidPlayer,"Bereitschaft erfordert einen verbundenen Spieler.");
    if(State.Phase!=Phase::Shop) return Fail(SurvivalError::WrongPhase,"Bereitschaft ist im Shop verfügbar.");
    Unit->bReady=bReady;
    TryAdvanceShop();
    return {};
}

std::vector<int32_t> FPaxSectorSurvival::GetEarnedUnlockIds(int32_t PlayerId) const
{
    const auto* Unit=Player(PlayerId);
    if(!Unit) return {};
    const int32_t RaceBase=((Unit->ArchetypeId-1)/10)*10;
    std::vector<int32_t> Rewards;
    for(int32_t Role=2;Role<=10;++Role)
        if(State.CompletedWaves>=2+(Role-2)*2 && Unit->Level>=1+(Role-2)/2)
            Rewards.push_back(RaceBase+Role);
    return Rewards;
}

void FPaxSectorSurvival::AdvanceTicks(uint32_t Count)
{
    if(ConnectedCount()==0) return;
    for(uint32_t Index=0;Index<Count && State.Phase==Phase::Wave;++Index) Step();
}

void FPaxSectorSurvival::Step()
{
    ++State.ElapsedTicks;
    for(auto& Unit:State.Players) if(Unit.bConnected) Unit.bParticipationStarted=true;
    AdvancePlayers();
    ActivateSpawnTelegraphs();
    if(--SpawnTicks<=0) SpawnEnemies();
    AdvanceEnemies();
    AdvanceProjectiles();
    AdvancePickups();
    State.Enemies.erase(std::remove_if(State.Enemies.begin(),State.Enemies.end(),[](const auto& Unit){return Unit.Health<=0;}),State.Enemies.end());
    if(std::none_of(State.Players.begin(),State.Players.end(),Living))
    {
        State.Phase=Phase::Defeat;State.PhaseTicksRemaining=0;
        State.SpawnTelegraphs.clear();
        Emit({0,0,Event::Defeat,0,0,State.Wave});
        return;
    }
    if(--State.PhaseTicksRemaining==0) FinishWave();
}

void FPaxSectorSurvival::ActivateSpawnTelegraphs()
{
    // Threat IDs and their positions survive the handoff from warning to enemy.
    State.SpawnTelegraphs.erase(std::remove_if(State.SpawnTelegraphs.begin(),State.SpawnTelegraphs.end(),[this](const auto& Spawn) {
        if(Spawn.ArrivalTick>State.ElapsedTicks) return false;
        State.Enemies.push_back({Spawn.Id,Spawn.DefinitionId,Spawn.Position,Spawn.Health,Spawn.Health,25+int32_t(Roll(24)),
            0,0,SpawnArrivalGraceTicks});
        return true;
    }),State.SpawnTelegraphs.end());
}

void FPaxSectorSurvival::SpawnEnemies()
{
    const int32_t Wave=State.Wave;
    SpawnTicks=std::max(18,22-(Wave-1)/5);
    if(State.PhaseTicksRemaining<=SpawnTelegraphTicks) return;

    std::array<const FPaxSurvivalPlayer*,MaxPlayers> Pilots{};
    int32_t PilotCount=0;
    for(const auto& Pilot:State.Players) if(Living(Pilot)) Pilots[PilotCount++]=&Pilot;
    if(PilotCount==0) return;

    constexpr int32_t GroupOffsets[]={0,-1,1,-2,2};
    const int32_t GroupSize=Wave<7?3:Wave<16?4:5;
    const int32_t Crew=ConnectedCount();
    const int32_t LeadPilot=static_cast<int32_t>(Roll(PilotCount));
    for(int32_t Group=0;Group<PilotCount;++Group)
    {
        const auto& Anchor=*Pilots[(Group+LeadPilot)%PilotCount];
        const int32_t Bearing=static_cast<int32_t>(Roll(16));
        for(int32_t Member=0;Member<GroupSize;++Member)
        {
            if(State.SpawnTelegraphs.size()>=SpawnTelegraphCap
                || State.Enemies.size()+State.SpawnTelegraphs.size()>=EnemyCap) return;
            int32_t Id=1;
            if(Wave%6==0 && SpawnedThisWave==0) Id=6;
            else
            {
                const uint32_t Ticket=Roll(100);
                if(Wave>=10 && Ticket>=91) Id=7;
                else if(Wave>=8 && Ticket>=81) Id=5;
                else if(Wave>=5 && Ticket>=68) Id=4;
                else if(Wave>=3 && Ticket>=53) Id=3;
                else if(Wave>=2 && Ticket>=29) Id=2;
            }
            const auto& Definition=*FPaxSurvivalCatalog::Enemy(Id);
            for(int32_t Attempt=0;Attempt<24;++Attempt)
            {
                const int32_t Angle=Attempt<4?(Bearing+16+GroupOffsets[Member])%16:static_cast<int32_t>(Roll(16));
                const int32_t Distance=MinSpawnDistance+static_cast<int32_t>(Roll(MaxSpawnDistance-MinSpawnDistance+1));
                const auto Position=Confine(Anchor.Position+Unit(RingDirections[Angle],Distance),Definition.Radius+120);
                const int64_t DistanceSquared=LengthSq(Position-Anchor.Position);
                if(DistanceSquared<int64_t{MinSpawnDistance}*MinSpawnDistance
                    ||DistanceSquared>int64_t{MaxSpawnDistance}*MaxSpawnDistance) continue;
                if(std::any_of(Pilots.begin(),Pilots.begin()+PilotCount,[&](const auto* Pilot) {
                    return Within(Pilot->Position,Position,SpawnDistanceFromCrew);
                })) continue;
                if(std::any_of(State.SpawnTelegraphs.begin(),State.SpawnTelegraphs.end(),[&](const auto& Other) {
                    return Within(Other.Position,Position,std::max(360,Definition.Radius*2));
                })) continue;

                const int32_t Health=Scale(Definition.Health,(Wave-1)*9+(Crew-1)*23);
                State.SpawnTelegraphs.push_back({NextEntityId++,Id,Position,State.ElapsedTicks+SpawnTelegraphTicks,Health});
                ++SpawnedThisWave;
                break;
            }
        }
    }
}

void FPaxSectorSurvival::AdvancePlayers()
{
    for(auto& Unit:State.Players)
    {
        if(!Unit.bConnected) continue;
        if(Unit.AbilityCooldownTicks>0) --Unit.AbilityCooldownTicks;
        if(!Living(Unit)) continue;
        const auto& Input=Inputs[Unit.Id-1];
        Unit.Position=Confine(Unit.Position+::Unit({Input.MoveX,Input.MoveY},GetMoveSpeed(Unit.Id),1000),PlayerRadius);
        if(Unit.InvulnerableTicks>0) --Unit.InvulnerableTicks;
        if(State.ElapsedTicks%TicksPerSecond==0 && State.ElapsedTicks>static_cast<uint64_t>(Unit.LastDamageTick)+42)
        {
            Unit.Health=std::min(Unit.MaxHealth,Unit.Health+std::clamp(Unit.GetModifier(Stat::Regeneration),0,15));
            Unit.Shield=std::min(Unit.MaxShield,Unit.Shield+std::max(1,Unit.MaxShield/10));
        }
        for(auto& Slot:Unit.Weapons)
        {
            if(Slot.CooldownTicks>0) --Slot.CooldownTicks;
            if(Slot.CooldownTicks==0) Shoot(Unit,Slot);
        }
    }
    for(auto& Patient:State.Players)
    {
        if(!Patient.bConnected || !Patient.bDowned) continue;
        int32_t Aid=0;
        for(const auto& Helper:State.Players)
            if(Living(Helper) && Within(Helper.Position,Patient.Position,ReviveDistance))
                Aid=std::max(Aid,Scale(100,Helper.GetModifier(Stat::Revive)));
        if(Aid==0) { Patient.ReviveTicks=0;continue; }
        Patient.ReviveTicks+=Aid;
        if(Patient.ReviveTicks<7400) continue;
        Patient.bDowned=false;
        Patient.ReviveTicks=0;
        Patient.Health=std::max(1,Patient.MaxHealth/3);
        Patient.Shield=Patient.MaxShield/4;Patient.InvulnerableTicks=48;
        Emit({0,0,Event::Revived,Patient.Id,0,0,Patient.Position,{},Patient.Health,true});
    }
}

void FPaxSectorSurvival::AdvanceEnemies()
{
    for(auto& Enemy:State.Enemies)
    {
        if(Enemy.Health<=0) continue;
        if(Enemy.SpawnGraceTicks>0) {--Enemy.SpawnGraceTicks;continue;}
        const auto& Definition=*FPaxSurvivalCatalog::Enemy(Enemy.DefinitionId);
        const FPaxSurvivalPlayer* Nearest=nullptr;
        int64_t Best=std::numeric_limits<int64_t>::max();
        for(const auto& Unit:State.Players)
        {
            const auto Distance=LengthSq(Unit.Position-Enemy.Position);
            if(Living(Unit) && Distance<Best) { Best=Distance;Nearest=&Unit; }
        }
        if(!Nearest) continue;
        if(Enemy.AttackTicks>0) --Enemy.AttackTicks;
        if(Enemy.MarkTicks>0) --Enemy.MarkTicks;
        if(Enemy.SlowTicks>0) --Enemy.SlowTicks;
        const auto Delta=Nearest->Position-Enemy.Position;
        const int32_t Speed=Scale(Definition.Speed+(State.Wave-1)/3,Enemy.SlowTicks>0?-42:0);
        const bool Ranged=Enemy.DefinitionId==3 || Enemy.DefinitionId==6 || Enemy.DefinitionId==7;
        const bool bPrismCharging=Enemy.DefinitionId==6 && Enemy.AttackWindupTicks>0;
        if(!bPrismCharging)
        {
            if(!Ranged || Best>2600LL*2600)
                Enemy.Position=Confine(Enemy.Position+Unit(Delta,Speed),Definition.Radius);
            else if(Best<1450LL*1450)
                Enemy.Position=Confine(Enemy.Position+Unit({-Delta.X,-Delta.Y},Speed/2),Definition.Radius);
        }
        const int32_t Damage=Definition.Damage+(State.Wave-1)/3;
        if(Enemy.DefinitionId==6)
        {
            if(Enemy.AttackWindupTicks>0)
            {
                --Enemy.AttackWindupTicks;
                if(Enemy.AttackWindupTicks==0)
                {
                    for(int32_t Index=0;Index<3;++Index)
                    {
                        const int32_t Spread=(Index-1)*26;
                        const FPaxSurvivalPoint Velocity{Enemy.AttackDirection.X-Enemy.AttackDirection.Y*Spread/100,
                            Enemy.AttackDirection.Y+Enemy.AttackDirection.X*Spread/100};
                        if(AddProjectile({0,0,Enemy.DefinitionId,Enemy.Position,Velocity,103,true,42,Damage}))
                            Emit({0,0,Event::Shot,0,Enemy.Id,0,Enemy.Position,
                                {Enemy.Position.X+Velocity.X*20,Enemy.Position.Y+Velocity.Y*20},Damage,true});
                    }
                    Enemy.AttackTicks=52;
                }
            }
            else if(Enemy.AttackTicks==0 && Best<=3450LL*3450)
            {
                Enemy.AttackDirection=Unit(Delta,175);
                Enemy.AttackWindupTicks=36;
            }
        }
        else if(Ranged && Enemy.AttackTicks==0 && Best<=3450LL*3450)
        {
            const auto Direction=Unit(Delta,145);
            if(AddProjectile({0,0,Enemy.DefinitionId,Enemy.Position,Direction,84,true,42,Damage}))
                Emit({0,0,Event::Shot,0,Enemy.Id,0,Enemy.Position,Nearest->Position,Damage,false});
            Enemy.AttackTicks=72;
            if(Enemy.DefinitionId==7)
                for(auto& Friend:State.Enemies)
                    if(Friend.Id!=Enemy.Id && Friend.Health>0 && Within(Enemy.Position,Friend.Position,1150))
                        Friend.Health=std::min(Friend.MaxHealth,Friend.Health+10+State.Wave/4);
        }
        for(auto& Unit:State.Players)
            if(Enemy.Health>0 && Living(Unit) && Within(Enemy.Position,Unit.Position,Definition.Radius+PlayerRadius))
                HurtPlayer(Unit,Damage,Enemy.Position);
    }
}

FPaxSurvivalEnemy* FPaxSectorSurvival::SelectEnemy(FPaxSurvivalPoint Position,int32_t Range,int32_t ExcludeId)
{
    FPaxSurvivalEnemy* Target=nullptr;
    int64_t Best=int64_t{Range}*Range+1;
    for(auto& Enemy:State.Enemies)
    {
        const int64_t Square=LengthSq(Enemy.Position-Position);
        if(Enemy.Health<=0 || Enemy.Id==ExcludeId || Square>=Best) continue;
        Target=&Enemy;Best=Square;
    }
    return Target;
}

bool FPaxSectorSurvival::AddProjectile(FPaxSurvivalProjectile Projectile)
{
    if(State.Projectiles.size()>=ProjectileCap) return false;
    Projectile.Id=NextEntityId++;
    State.Projectiles.push_back(Projectile);
    return true;
}

int32_t FPaxSectorSurvival::GetAutoAcquireRange(EPaxSurvivalWeaponPattern WeaponPattern,int32_t Range,int32_t Radius)
{
    const bool AreaPulse=WeaponPattern==Pattern::Cryo || WeaponPattern==Pattern::Nova;
    return std::min(AutoAcquireRange,AreaPulse?std::min(Range,Radius):Range);
}

void FPaxSectorSurvival::Shoot(FPaxSurvivalPlayer& Pilot,FPaxSurvivalWeaponSlot& Slot)
{
    const auto& Weapon=*FPaxSurvivalCatalog::Weapon(Slot.WeaponId);
    const auto& Input=Inputs[Pilot.Id-1];
    const bool Manual=Input.bManualAim && (Input.AimX!=0 || Input.AimY!=0);
    const int32_t Range=Scale(Weapon.Range,Pilot.GetModifier(Stat::Range));
    const int32_t Radius=Scale(Weapon.Radius,Pilot.GetModifier(Stat::Area));
    const int32_t AutoRange=GetAutoAcquireRange(Weapon.Pattern,Range,Radius);
    auto* Target=SelectEnemy(Pilot.Position,Manual?Range:AutoRange);
    if(!Target && !Manual) return;
    const auto Axis=Manual?FPaxSurvivalPoint{Input.AimX,Input.AimY}:Target->Position-Pilot.Position;
    const auto Aim=Unit(Axis,Range);
    const auto Endpoint=Confine(Pilot.Position+Aim,0);
    int32_t AttackBonus=Pilot.GetModifier(Stat::Damage)+(Slot.Tier-1)*32;
    if(Input.MoveX || Input.MoveY) AttackBonus+=Pilot.GetModifier(Stat::MovingDamage);
    if(Pilot.Health*2<Pilot.MaxHealth) AttackBonus+=Pilot.GetModifier(Stat::LowHullDamage);
    const int32_t Damage=std::max(1,Scale(Weapon.Damage,AttackBonus));
    const int32_t ExtraPierce=std::clamp(Pilot.GetModifier(Stat::Pierce),0,6);
    const bool Heavy=Weapon.Pattern==Pattern::Torpedo || Weapon.Pattern==Pattern::Well || Weapon.Pattern==Pattern::Nova;
    FPaxSurvivalPoint EventEnd=Endpoint;
    if(Manual && (Weapon.Pattern==Pattern::Arc || Weapon.Pattern==Pattern::Well))
    {
        Target=nullptr;
        int64_t Best=std::numeric_limits<int64_t>::max();
        for(auto& Enemy:State.Enemies)
        {
            const auto Distance=LengthSq(Enemy.Position-Pilot.Position);
            if(Enemy.Health>0 && Distance<Best && SweepHits(Pilot.Position,Endpoint,Enemy.Position,320))
            { Target=&Enemy;Best=Distance; }
        }
    }
    switch(Weapon.Pattern)
    {
    case Pattern::Beam:
    {
        std::array<FPaxSurvivalEnemy*,8> Contacts{};
        int32_t Count=0;
        for(auto& Enemy:State.Enemies)
        {
            if(Enemy.Health<=0 || !SweepHits(Pilot.Position,Endpoint,Enemy.Position,Radius+FPaxSurvivalCatalog::Enemy(Enemy.DefinitionId)->Radius)) continue;
            const int64_t Distance=LengthSq(Enemy.Position-Pilot.Position);
            int32_t At=Count;
            while(At>0 && LengthSq(Contacts[At-1]->Position-Pilot.Position)>Distance) --At;
            if(At>=static_cast<int32_t>(Contacts.size())) continue;
            for(int32_t Offset=std::min(Count,static_cast<int32_t>(Contacts.size())-1);Offset>At;--Offset)
                Contacts[Offset]=Contacts[Offset-1];
            Contacts[At]=&Enemy;Count=std::min(Count+1,static_cast<int32_t>(Contacts.size()));
        }
        for(int32_t Index=0;Index<std::min(Count,2+ExtraPierce);++Index) Impact(Pilot,*Contacts[Index],Damage,Weapon.Id,false);
        break;
    }
    case Pattern::Arc:
    {
        if(!Target) break;
        std::array<int32_t,9> Visited{};
        for(int32_t Index=0;Index<std::min(9,3+Pilot.GetModifier(Stat::Chains)) && Target;++Index)
        {
            Visited[Index]=Target->Id;
            Impact(Pilot,*Target,std::max(2,Damage-Index*4),Weapon.Id,false);
            EventEnd=Target->Position;
            Target=nullptr;
            int64_t Best=int64_t{Radius}*Radius+1;
            for(auto& Enemy:State.Enemies)
            {
                const auto Distance=LengthSq(EventEnd-Enemy.Position);
                if(Enemy.Health<=0 || Distance>=Best || std::find(Visited.begin(),Visited.end(),Enemy.Id)!=Visited.end()) continue;
                Target=&Enemy;Best=Distance;
            }
        }
        break;
    }
    case Pattern::Cryo:
    case Pattern::Nova:
    {
        for(auto& Enemy:State.Enemies)
            if(Enemy.Health>0 && Within(Pilot.Position,Enemy.Position,Radius))
            {
                Impact(Pilot,Enemy,Damage,Weapon.Id,Heavy);
                if(Weapon.Pattern==Pattern::Nova) Pilot.Shield=std::min(Pilot.MaxShield,Pilot.Shield+3+Slot.Tier);
            }
        break;
    }
    case Pattern::Mine:
        AddProjectile({0,Pilot.Id,Weapon.Id,Pilot.Position,{},Radius,false,115,Damage});
        EventEnd=Pilot.Position;
        break;
    case Pattern::Well:
    {
        EventEnd=Target?Target->Position:Confine(Pilot.Position+Unit(Axis,Range/2),0);
        AddProjectile({0,Pilot.Id,Weapon.Id,EventEnd,{},Radius,false,58,Damage});
        break;
    }
    case Pattern::Orbit:
        for(int32_t Drone=0;Drone<std::clamp(2+Pilot.GetModifier(Stat::Drones),2,6);++Drone)
            AddProjectile({0,Pilot.Id,Weapon.Id,Pilot.Position,{},Radius,false,27,Damage,1+Drone});
        break;
    default:
    {
        const int32_t Speed=std::max(30,Scale(Weapon.ProjectileSpeed,Pilot.GetModifier(Stat::ProjectileSpeed)));
        const auto Velocity=Unit(Axis,Speed);
        const int32_t Count=Weapon.Pattern==Pattern::Fan || Weapon.Pattern==Pattern::Burst || Weapon.Pattern==Pattern::Homing ? 3 : 1;
        const int32_t Spread=Weapon.Pattern==Pattern::Fan?31:Weapon.Pattern==Pattern::Homing?20:12;
        for(int32_t Index=0;Index<Count;++Index)
        {
            const int32_t Turn=(Index-Count/2)*Spread;
            const FPaxSurvivalPoint Vector{Velocity.X-Velocity.Y*Turn/100,Velocity.Y+Velocity.X*Turn/100};
            const int32_t Hits=Weapon.Pattern==Pattern::Ricochet?3+ExtraPierce:1+ExtraPierce;
            const int32_t CollisionRadius=Heavy || Weapon.Pattern==Pattern::Plasma ? 120 : Radius;
            AddProjectile({0,Pilot.Id,Weapon.Id,Pilot.Position,Vector,CollisionRadius,false,
                std::clamp(Range/Speed+3,5,95),Damage,Hits,0,Weapon.Pattern==Pattern::Burst?-Index*2:0});
        }
        break;
    }
    }
    Slot.CooldownTicks=std::clamp(Weapon.CooldownTicks*100/std::clamp(100+Pilot.GetModifier(Stat::Cadence),50,300),4,150);
    Emit({0,0,Event::Shot,Pilot.Id,0,Weapon.Id,Pilot.Position,EventEnd,Damage,Heavy});
}

void FPaxSectorSurvival::Impact(FPaxSurvivalPlayer& Pilot,FPaxSurvivalEnemy& Enemy,int32_t Damage,int32_t WeaponId,bool bHeavy)
{
    if(Enemy.Health<=0) return;
    const auto& Definition=*FPaxSurvivalCatalog::Enemy(Enemy.DefinitionId);
    if(Enemy.DefinitionId==5 || Enemy.DefinitionId==6) Damage=Scale(Damage,Pilot.GetModifier(Stat::BossDamage));
    if(Enemy.MarkTicks>0) Damage=Scale(Damage,28);
    if(int32_t(Roll(100))<std::clamp(Pilot.GetModifier(Stat::Critical),0,65)) {Damage=Scale(Damage,60);bHeavy=true;}
    if(WeaponId==3 || WeaponId==10)
        Enemy.SlowTicks=std::max(Enemy.SlowTicks,Scale(33,Pilot.GetModifier(Stat::Slow)));
    if(WeaponId==14) Enemy.MarkTicks=std::max(Enemy.MarkTicks,74);
    const int32_t Applied=std::min(Enemy.Health,std::max(1,Damage));
    Enemy.Health-=Applied;
    Emit({0,0,Event::Hit,Pilot.Id,Enemy.Id,WeaponId,Enemy.Position,Pilot.Position,Applied,bHeavy});
    if(Enemy.Health>0) return;
    ++Pilot.Kills;
    Pilot.Currency+=std::clamp(Pilot.GetModifier(Stat::Bounty),0,12);
    if(!Pilot.bDowned)
    {
        Pilot.Health=std::min(Pilot.MaxHealth,Pilot.Health+std::clamp(Pilot.GetModifier(Stat::HullOnKill),0,10));
        Pilot.Shield=std::min(Pilot.MaxShield,Pilot.Shield+std::clamp(Pilot.GetModifier(Stat::ShieldOnKill),0,18));
    }
    if(State.Pickups.size()>=PickupCap)
        State.Pickups.erase(State.Pickups.begin());
    State.Pickups.push_back({NextEntityId++,Enemy.Position,Definition.Currency+State.Wave/6,4+Definition.Health/9,1000});
    Emit({0,0,Event::Kill,Pilot.Id,Enemy.Id,WeaponId,Enemy.Position,{},Definition.Currency,Enemy.DefinitionId==6});
}

void FPaxSectorSurvival::Splash(FPaxSurvivalPlayer& Pilot,FPaxSurvivalPoint Position,int32_t Radius,int32_t Damage,int32_t WeaponId,bool bHeavy)
{
    for(auto& Enemy:State.Enemies)
        if(Enemy.Health>0 && Within(Position,Enemy.Position,Radius)) Impact(Pilot,Enemy,Damage,WeaponId,bHeavy);
}

void FPaxSectorSurvival::HurtPlayer(FPaxSurvivalPlayer& Pilot,int32_t Damage,FPaxSurvivalPoint From)
{
    if(!Living(Pilot) || Pilot.InvulnerableTicks>0) return;
    if(int32_t(Roll(100))<std::clamp(Pilot.GetModifier(Stat::Evasion),0,45)) return;
    Damage=std::max(1,Damage-Pilot.GetModifier(Stat::Armour));
    const int32_t Absorbed=std::min(Pilot.Shield,Damage);
    Pilot.Shield-=Absorbed;
    const int32_t HullDamage=std::min(Pilot.Health,Damage-Absorbed);
    Pilot.Health-=HullDamage;
    Pilot.LastDamageTick=static_cast<int32_t>(State.ElapsedTicks);
    Pilot.InvulnerableTicks=14;
    Emit({0,0,Event::Hit,Pilot.Id,0,0,Pilot.Position,From,HullDamage+Absorbed,Damage>=17});
    if(Pilot.Health<=0)
    {
        Pilot.bDowned=true;Pilot.ReviveTicks=0;
        Emit({0,0,Event::Downed,Pilot.Id,0,0,Pilot.Position,From,0,true});
    }
    const int32_t Counter=Pilot.GetModifier(Stat::CounterPulse);
    if(Counter>0) Splash(Pilot,Pilot.Position,660,std::clamp(Counter,0,80),0,true);
}

void FPaxSectorSurvival::AdvanceProjectiles()
{
    for(auto& Round:State.Projectiles)
    {
        ++Round.Age;
        if(Round.Age<0) continue;
        if(--Round.LifeTicks<0) continue;
        const auto Start=Round.Position;
        if(Round.bHostile)
        {
            Round.Position=Start+Round.Velocity;
            for(auto& Pilot:State.Players)
                if(Living(Pilot) && SweepHits(Start,Round.Position,Pilot.Position,Round.Radius+PlayerRadius))
                {
                    HurtPlayer(Pilot,Round.Damage,Start);
                    Round.LifeTicks=-1;
                    break;
                }
            continue;
        }
        auto* Pilot=Player(Round.OwnerPlayerId);
        if(!Pilot || !Pilot->bConnected) {Round.LifeTicks=-1;continue;}
        const auto& Weapon=*FPaxSurvivalCatalog::Weapon(Round.DefinitionId);
        const int32_t Area=Scale(Weapon.Radius,Pilot->GetModifier(Stat::Area));
        if(Weapon.Pattern==Pattern::Mine)
        {
            if(Round.Age>=6 && SelectEnemy(Round.Position,Round.Radius/2))
            {
                Splash(*Pilot,Round.Position,Area,Round.Damage,Round.DefinitionId,true);
                Round.LifeTicks=-1;
            }
            continue;
        }
        if(Weapon.Pattern==Pattern::Well)
        {
            for(auto& Enemy:State.Enemies)
                if(Enemy.Health>0 && Within(Enemy.Position,Round.Position,Round.Radius))
                {
                    Enemy.Position=Confine(Enemy.Position+Unit(Round.Position-Enemy.Position,27),FPaxSurvivalCatalog::Enemy(Enemy.DefinitionId)->Radius);
                    Enemy.SlowTicks=std::max(Enemy.SlowTicks,3);
                    if(Round.Age%12==0) Impact(*Pilot,Enemy,Round.Damage,Round.DefinitionId,true);
                }
            continue;
        }
        if(Weapon.Pattern==Pattern::Orbit)
        {
            const auto Direction=RingDirections[(Round.Age/2 + (Round.RemainingHits-1)*5)%16];
            Round.Position=Pilot->Position+Unit(Direction,830+std::max(0,Area-Weapon.Radius)/2);
            if(auto* Enemy=SelectEnemy(Round.Position,Round.Radius,Round.LastEnemyId))
            {
                Impact(*Pilot,*Enemy,Round.Damage,Round.DefinitionId,false);
                Round.LastEnemyId=Enemy->Id;
            }
            continue;
        }
        if(Weapon.Pattern==Pattern::Plasma && Round.Velocity.X==0 && Round.Velocity.Y==0)
        {
            if(Round.Age%8==0) Splash(*Pilot,Round.Position,Area,std::max(1,Round.Damage/3),Round.DefinitionId,false);
            continue;
        }
        if(Weapon.Pattern==Pattern::Homing)
        {
            if(const auto* Target=SelectEnemy(Start,2100))
            {
                const int32_t Speed=IntegerLength(Round.Velocity);
                const int32_t Pull=std::clamp(7+Pilot->GetModifier(Stat::Homing)/4,3,38);
                Round.Velocity=Unit(Round.Velocity+Unit(Target->Position-Start,Pull),Speed);
            }
        }
        Round.Position=Start+Round.Velocity;
        for(auto& Enemy:State.Enemies)
        {
            if(Enemy.Health<=0 || Enemy.Id==Round.LastEnemyId
                || !SweepHits(Start,Round.Position,Enemy.Position,Round.Radius+FPaxSurvivalCatalog::Enemy(Enemy.DefinitionId)->Radius))
                continue;
            Round.LastEnemyId=Enemy.Id;
            const bool Torpedo=Weapon.Pattern==Pattern::Torpedo;
            Impact(*Pilot,Enemy,Round.Damage,Round.DefinitionId,Torpedo);
            if(Torpedo)
            {
                for(auto& Other:State.Enemies)
                    if(Other.Id!=Enemy.Id && Other.Health>0 && Within(Enemy.Position,Other.Position,Area))
                        Impact(*Pilot,Other,std::max(1,Round.Damage*3/4),Round.DefinitionId,true);
                Round.LifeTicks=-1;
                break;
            }
            if(Weapon.Pattern==Pattern::Plasma)
            {
                Round.Position=Enemy.Position;Round.Velocity={};Round.Age=0;Round.LifeTicks=34;
                break;
            }
            if(--Round.RemainingHits<=0) {Round.LifeTicks=-1;break;}
            if(Weapon.Pattern==Pattern::Ricochet)
            {
                if(const auto* Target=SelectEnemy(Enemy.Position,1950,Enemy.Id))
                    Round.Velocity=Unit(Target->Position-Enemy.Position,IntegerLength(Round.Velocity));
                else Round.Velocity={-Round.Velocity.X,-Round.Velocity.Y};
                break;
            }
        }
    }
    State.Projectiles.erase(std::remove_if(State.Projectiles.begin(),State.Projectiles.end(),
        [](const auto& Round) {
            return Round.LifeTicks<0 || std::abs(Round.Position.X)>ArenaHalfWidth+550 || std::abs(Round.Position.Y)>ArenaHalfHeight+550;
        }),State.Projectiles.end());
}

void FPaxSectorSurvival::AdvancePickups()
{
    for(auto& Drop:State.Pickups)
    {
        if(--Drop.LifeTicks<=0) continue;
        FPaxSurvivalPlayer* Pilot=nullptr;
        int64_t Nearest=std::numeric_limits<int64_t>::max();
        for(auto& Unit:State.Players)
        {
            const int32_t Radius=std::clamp(570+Unit.GetModifier(Stat::Pickup),240,3600);
            const int64_t Distance=LengthSq(Drop.Position-Unit.Position);
            if(Living(Unit) && Distance<=int64_t{Radius}*Radius && Distance<Nearest) {Pilot=&Unit;Nearest=Distance;}
        }
        if(!Pilot) continue;
        const auto Shift=Pilot->Position-Drop.Position;
        Drop.Position=Drop.Position+Unit(Shift,std::min(148,IntegerLength(Shift)));
        if(!Within(Pilot->Position,Drop.Position,PlayerRadius+60)) continue;
        const int32_t Credits=std::max(1,Scale(Drop.Currency,Pilot->GetModifier(Stat::Salvage)));
        Pilot->Currency+=Credits;
        Pilot->XP+=std::max(1,Scale(Drop.XP,Pilot->GetModifier(Stat::Experience)));
        Drop.LifeTicks=0;
        Emit({0,0,Event::Pickup,Pilot->Id,Drop.Id,0,Drop.Position,{},Credits});
        while(Pilot->Level<MaxLevel&&Pilot->XP>=ExperienceThreshold(Pilot->Level))
        {
            ++Pilot->Level;Pilot->Currency+=4;
            Emit({0,0,Event::LevelUp,Pilot->Id,0,0,Pilot->Position,{},Pilot->Level,true});
        }
    }
    State.Pickups.erase(std::remove_if(State.Pickups.begin(),State.Pickups.end(),
        [](const auto& Drop){return Drop.LifeTicks<=0;}),State.Pickups.end());
}

uint64_t FPaxSectorSurvival::StateHash() const
{
    uint64_t Hash=1469598103934665603ull;
    const auto Add=[&](auto Value){
        Hash^=static_cast<uint64_t>(Value);
        Hash*=1099511628211ull;
    };
    const auto Point=[&](FPaxSurvivalPoint Position){Add(Position.X);Add(Position.Y);};
    Add(RulesVersion);Add(Seed);Add(RandomState);Add(NextEventSequence);Add(NextEntityId);Add(NextOfferId);Add(SpawnTicks);Add(SpawnedThisWave);
    Add(State.Phase);Add(State.Wave);Add(State.PhaseTicksRemaining);Add(State.ElapsedTicks);Add(State.CompletedWaves);
    Add(State.Players.size());
    for(const auto& Unit:State.Players)
    {
        Add(Unit.Id);Add(Unit.ArchetypeId);Point(Unit.Position);Add(Unit.Health);Add(Unit.MaxHealth);Add(Unit.Shield);Add(Unit.MaxShield);
        Add(Unit.Currency);Add(Unit.XP);Add(Unit.Level);Add(Unit.Kills);Add(Unit.ReviveTicks);Add(Unit.bConnected);Add(Unit.bReady);Add(Unit.bDowned);
        Add(Unit.InvulnerableTicks);Add(Unit.AbilityCooldownTicks);Add(Unit.Rerolls);Add(Unit.LastDamageTick);Add(Unit.bParticipationStarted);
        const auto& Input=Inputs[Unit.Id-1];
        Add(Input.MoveX);Add(Input.MoveY);Add(Input.AimX);Add(Input.AimY);Add(Input.bManualAim);
        Add(Unit.Weapons.size());for(const auto& Slot:Unit.Weapons){Add(Slot.WeaponId);Add(Slot.Tier);Add(Slot.CooldownTicks);}
        Add(Unit.Items.size());for(const auto Id:Unit.Items)Add(Id);
        Add(Unit.Offers.size());for(const auto& Offer:Unit.Offers){Add(Offer.Id);Add(Offer.DefinitionId);Add(Offer.Kind);Add(Offer.Tier);Add(Offer.Price);Add(Offer.bSold);}
    }
    Add(State.Enemies.size());for(const auto& Unit:State.Enemies)
    {Add(Unit.Id);Add(Unit.DefinitionId);Point(Unit.Position);Add(Unit.Health);Add(Unit.MaxHealth);Add(Unit.AttackTicks);Add(Unit.SlowTicks);Add(Unit.MarkTicks);Add(Unit.SpawnGraceTicks);Add(Unit.AttackWindupTicks);Point(Unit.AttackDirection);}
    Add(State.SpawnTelegraphs.size());for(const auto& Spawn:State.SpawnTelegraphs)
    {Add(Spawn.Id);Add(Spawn.DefinitionId);Point(Spawn.Position);Add(Spawn.ArrivalTick);Add(Spawn.Health);}
    Add(State.Projectiles.size());for(const auto& Round:State.Projectiles)
    {Add(Round.Id);Add(Round.OwnerPlayerId);Add(Round.DefinitionId);Point(Round.Position);Point(Round.Velocity);Add(Round.Radius);Add(Round.bHostile);Add(Round.LifeTicks);Add(Round.Damage);Add(Round.RemainingHits);Add(Round.LastEnemyId);Add(Round.Age);}
    Add(State.Pickups.size());for(const auto& Drop:State.Pickups)
    {Add(Drop.Id);Point(Drop.Position);Add(Drop.Currency);Add(Drop.XP);Add(Drop.LifeTicks);}
    Add(Events.size());for(const auto& Entry:Events)
    {Add(Entry.Sequence);Add(Entry.ServerTick);Add(Entry.Kind);Add(Entry.PlayerId);Add(Entry.EntityId);Add(Entry.DefinitionId);Point(Entry.Position);Point(Entry.OtherPosition);Add(Entry.Amount);Add(Entry.bHeavy);}
    return Hash;
}

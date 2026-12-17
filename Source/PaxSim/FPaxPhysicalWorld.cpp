#include "FPaxPhysicalWorld.h"
#include "FPaxCampaignInternal.h"
#include <cmath>
#include <limits>

using namespace PaxCampaignInternal;
namespace
{
constexpr double Pi=3.1415926535897932384626433832795;
constexpr double Tau=2.0*Pi;
double Fraction(double F) {return std::isfinite(F)?std::clamp(F,0.0,1.0):0.0;}
double Wrap(double A) {A=std::fmod(A,Tau);return A<0?A+Tau:A;}
double FromFixed(int64_t V) {return static_cast<double>(V)/1000000.0;}
int64_t Fixed(double V) {return static_cast<int64_t>(std::llround(V*1000000.0));}
uint32_t Next(uint32_t& Rng) {Rng=Rng*1664525u+1013904223u;return Rng;}
double Luminosity(const FPaxPhysicalStar& S)
{const double R=FromFixed(S.RadiusSolarMillionths),T=static_cast<double>(S.TemperatureKelvin)/5772.0,T2=T*T;return R*R*T2*T2;}
bool Angle(int32_t Value) {return Value>=0&&Value<6283186;}
int64_t MassFromRadius(int32_t Density,int64_t RadiusKm)
{
    const double R=static_cast<double>(RadiusKm)*1000.0;
    return Fixed((4.0*Pi/3.0)*R*R*R*static_cast<double>(Density)/PaxPhysicalWorld::EarthMassKg);
}
}

namespace PaxPhysicalWorld
{
double SolveEccentricAnomaly(double MeanAnomaly,double Eccentricity)
{
    if(!std::isfinite(MeanAnomaly)||!std::isfinite(Eccentricity)||Eccentricity<0.0||Eccentricity>=.95)
        return std::numeric_limits<double>::quiet_NaN();
    const double M=std::remainder(MeanAnomaly,Tau),Offset=MeanAnomaly-M;
    double Low=M-Eccentricity,High=M+Eccentricity,E=M;
    // Monotone elliptic Kepler equation; Newton stays inside a proven bracket.
    for(int I=0;I<64;++I)
    {
        const double Residual=E-Eccentricity*std::sin(E)-M;
        if(std::abs(Residual)<1.e-14)break;
        if(Residual>0.0)High=E;else Low=E;
        const double Candidate=E-Residual/(1.0-Eccentricity*std::cos(E));
        E=(Candidate>Low&&Candidate<High)?Candidate:(Low+High)*.5;
    }
    return E+Offset;
}
int64_t KeplerPeriodMilliDays(int64_t SemiMajorAxisAuMillionths,int64_t MassSolarMillionths)
{
    if(SemiMajorAxisAuMillionths<=0||MassSolarMillionths<=0)return 0;
    const double A=FromFixed(SemiMajorAxisAuMillionths),Mass=FromFixed(MassSolarMillionths);
    const double Period=ReferenceYearDays*std::sqrt(A*A*A/Mass)*1000.0;
    if(!std::isfinite(Period)||Period<1.0||Period>static_cast<double>(std::numeric_limits<int64_t>::max())/2.0)return 0;
    return static_cast<int64_t>(std::llround(Period));
}
FPaxPhysicalVector PositionAu(const FPaxPhysicalOrbit& O,double AstronomicalDays)
{
    if(O.SemiMajorAxisAuMillionths<=0||O.PeriodMilliDays<=0||O.EccentricityMillionths<0||O.EccentricityMillionths>=950000||!std::isfinite(AstronomicalDays))return {};
    const double A=FromFixed(O.SemiMajorAxisAuMillionths),Ecc=FromFixed(O.EccentricityMillionths),Period=static_cast<double>(O.PeriodMilliDays)/1000.0;
    const double Mean=FromFixed(O.MeanAnomalyMicroRadians)+Tau*std::fmod(AstronomicalDays,Period)/Period;
    const double E=SolveEccentricAnomaly(Mean,Ecc),X=A*(std::cos(E)-Ecc),Y=A*std::sqrt(1.0-Ecc*Ecc)*std::sin(E);
    const double W=FromFixed(O.ArgumentPeriapsisMicroRadians),N=FromFixed(O.AscendingNodeMicroRadians),I=O.InclinationMilliDegrees*(Pi/180000.0);
    const double U=X*std::cos(W)-Y*std::sin(W),V=X*std::sin(W)+Y*std::cos(W);
    return {U*std::cos(N)-V*std::cos(I)*std::sin(N),U*std::sin(N)+V*std::cos(I)*std::cos(N),V*std::sin(I)};
}
const char* ModelHash() {return "c32999e4d802f2608effe4fca267df5234638e1fdf718c998ef29ac87e90127c";}
}

const FPaxCampaignSystem* FPaxCampaign::FindSystem(int32_t Id) const {return Find(State.Systems,Id);}
bool FPaxCampaign::HasPhysicalSystem(int32_t Id) const
{const auto* S=FindSystem(Id);return State.Setup.PhysicalWorldVersion==1&&State.SimulationRulesVersion==2&&S&&S->Physical.NavigationUnitsPerAuMillionths>0;}
double FPaxCampaign::GetAstronomicalDays(double TickFraction) const
{
    const auto& Setup=State.Setup;
    if(Setup.PhysicalWorldVersion!=1) return 0.0;
    if(!Setup.AstronomicalEpochOffsetMillionths)
        return (static_cast<double>(State.Tick)+Fraction(TickFraction))*TickSeconds*FromFixed(Setup.AstronomicalDaysPerSimSecondMillionths);
    // Sum the large integral components first so late-game epochs retain sub-tick precision.
    constexpr uint64_t TicksPerSecond=static_cast<uint64_t>(TickRateHz);
    const int64_t WholeDaysMillionths=static_cast<int64_t>(State.Tick/TicksPerSecond)*Setup.AstronomicalDaysPerSimSecondMillionths
        +Setup.AstronomicalEpochOffsetMillionths;
    return FromFixed(WholeDaysMillionths)
        +(static_cast<double>(State.Tick%TicksPerSecond)+Fraction(TickFraction))*TickSeconds*FromFixed(Setup.AstronomicalDaysPerSimSecondMillionths);
}
void FPaxCampaign::SetPresentationOrbitScale(double Scale)
{
    PresentationOrbitScale=std::isfinite(Scale)?std::clamp(Scale,1.0,120.0):1.0;
}
FPaxPhysicalVector FPaxCampaign::GetPlanetPhysicalPositionAU(int32_t Id,double TickFraction) const
{const auto* P=FindPlanet(Id);return P&&HasPhysicalSystem(P->SystemId)?PaxPhysicalWorld::PositionAu(P->Physical.Orbit,GetAstronomicalDays(TickFraction)):FPaxPhysicalVector{};}
double FPaxCampaign::GetPresentationOrbitDaysPerSecond() const
{
    const auto& Setup=State.Setup;
    if(Setup.PhysicalWorldVersion!=1||Setup.AstronomicalDaysPerSimSecondMillionths<=0)return 0.0;
    const double Scale=std::isfinite(PresentationOrbitScale)?std::clamp(PresentationOrbitScale,1.0,120.0):1.0;
    return FromFixed(Setup.AstronomicalDaysPerSimSecondMillionths)*Scale;
}
double FPaxCampaign::PresentationOrbitPeriodDays(double PhysicalPeriodDays,double DaysPerSecond)
{
    if(!(PhysicalPeriodDays>0.0)||!std::isfinite(PhysicalPeriodDays)||!(DaysPerSecond>0.0)||!std::isfinite(DaysPerSecond))return PhysicalPeriodDays;
    const double Cap=PresentationMaxOrbitSeconds*DaysPerSecond;
    if(PhysicalPeriodDays<=Cap)return PhysicalPeriodDays;
    // Logarithmic compression keeps the bodies' own periods ordered, but no
    // visible revolution may exceed the readable window at the chosen time-lapse.
    return Cap*(1.0+0.5*std::log(PhysicalPeriodDays/Cap));
}
FPaxPhysicalVector FPaxCampaign::GetPlanetPresentationPositionAU(int32_t Id,double TickFraction) const
{
    const auto* P=FindPlanet(Id);
    if(!P||!HasPhysicalSystem(P->SystemId))return {};
    FPaxPhysicalOrbit Orbit=P->Physical.Orbit;
    const double PeriodDays=PresentationOrbitPeriodDays(static_cast<double>(Orbit.PeriodMilliDays)/1000.0,GetPresentationOrbitDaysPerSecond());
    if(PeriodDays>0.0&&std::isfinite(PeriodDays))
        Orbit.PeriodMilliDays=static_cast<int64_t>(std::llround(std::clamp(PeriodDays,1.0e-3,9.0e12)*1000.0));
    return PaxPhysicalWorld::PositionAu(Orbit,GetAstronomicalDays(TickFraction)*PresentationOrbitScale);
}
FPaxPhysicalVector FPaxCampaign::NavigationToPhysicalAU(int32_t Id,const FPaxPhysicalVector& P) const
{const auto* S=FindSystem(Id);if(!S||!HasPhysicalSystem(Id))return {};const double Scale=FromFixed(S->Physical.NavigationUnitsPerAuMillionths);return {P.X/Scale,P.Y/Scale,P.Z/Scale};}
FPaxPhysicalVector FPaxCampaign::PhysicalAUToNavigation(int32_t Id,const FPaxPhysicalVector& P) const
{const auto* S=FindSystem(Id);if(!S||!HasPhysicalSystem(Id))return {};const double Scale=FromFixed(S->Physical.NavigationUnitsPerAuMillionths);return {P.X*Scale,P.Y*Scale,P.Z*Scale};}
double FPaxCampaign::GetPlanetRadiusNavigation(int32_t Id) const
{const auto* P=FindPlanet(Id);const auto* S=P?FindSystem(P->SystemId):nullptr;return P&&S&&HasPhysicalSystem(S->Id)?static_cast<double>(P->Physical.RadiusKm)/PaxPhysicalWorld::AuKm*FromFixed(S->Physical.NavigationUnitsPerAuMillionths):0.0;}
double FPaxCampaign::GetStarRadiusNavigation(int32_t Id) const
{const auto* S=FindSystem(Id);return S&&HasPhysicalSystem(Id)?FromFixed(S->Physical.RadiusSolarMillionths)*PaxPhysicalWorld::SolarRadiusKm/PaxPhysicalWorld::AuKm*FromFixed(S->Physical.NavigationUnitsPerAuMillionths):0.0;}
double FPaxCampaign::GetPlanetSpinRadians(int32_t Id,double TickFraction) const
{const auto* P=FindPlanet(Id);return P&&HasPhysicalSystem(P->SystemId)&&P->Physical.SpinPeriodSeconds>0?Wrap(FromFixed(P->Physical.SpinPhaseMicroRadians)+Tau*std::fmod(GetAstronomicalDays(TickFraction)*86400.0,static_cast<double>(P->Physical.SpinPeriodSeconds))/static_cast<double>(P->Physical.SpinPeriodSeconds)):0.0;}
FPaxCampaignPoint FPaxCampaign::GetHabitableZoneAU(int32_t Id) const
{const auto* S=FindSystem(Id);return S&&HasPhysicalSystem(Id)?FPaxCampaignPoint{FromFixed(S->Physical.HzInnerAuMillionths),FromFixed(S->Physical.HzOuterAuMillionths)}:FPaxCampaignPoint{};}
FPaxCampaignPoint FPaxCampaign::GetHabitableZoneNavigation(int32_t Id) const
{const auto H=GetHabitableZoneAU(Id);const auto P=PhysicalAUToNavigation(Id,{H.X,H.Y,0});return {P.X,P.Y};}
double FPaxCampaign::GetSystemNavigationBound(int32_t Id) const {return FindSystem(Id)?12000.0:0.0;}
double FPaxCampaign::GetPlanetApproachRadiusNavigation(int32_t Id) const
{
    const auto* P=FindPlanet(Id);const auto* S=P?FindSystem(P->SystemId):nullptr;
    if(!P||!S||!HasPhysicalSystem(S->Id))return 900.0;
    // One NAV is the persisted integer-position resolution, not an arbitrary AU-scale orbit.
    return std::max(1.0,static_cast<double>(P->Physical.DefenseOrbitKm)/PaxPhysicalWorld::AuKm*FromFixed(S->Physical.NavigationUnitsPerAuMillionths));
}

void FPaxCampaign::InitializePhysicalWorld()
{
    State.SimulationRulesVersion=PhysicalRulesVersion;State.PhysicalWorldHash=PaxPhysicalWorld::ModelHash();State.Planets.clear();
    for(auto& S:State.Systems)
    {
        // Synthetic procedural main-sequence templates, not a catalogue of the named real stars.
        const bool Home=S.Id==1||S.Id==State.Setup.SystemCount;
        uint32_t Rng=static_cast<uint32_t>(State.Setup.Seed)^(static_cast<uint32_t>(Home?1:S.Id)*747796405u);
        const int Template=Home?1:static_cast<int>(Next(Rng)%3);
        const int64_t Mass[]={850000,1000000,1200000},Radius[]={850000,1000000,1150000};
        const int32_t Temperature[]={5200,5772,6200};
        auto& Star=S.Physical;Star.MassSolarMillionths=Mass[Template];Star.RadiusSolarMillionths=Radius[Template];Star.TemperatureKelvin=Temperature[Template];
        Star.LuminositySolarMillionths=Fixed(Luminosity(Star));const double RootLum=std::sqrt(FromFixed(Star.LuminositySolarMillionths));
        Star.HzInnerAuMillionths=Fixed(.75*RootLum);Star.HzOuterAuMillionths=Fixed(1.77*RootLum);
        const int Count=Home?6:4+static_cast<int>(Next(Rng)%5);
        const double Distances[]={.35,1.05,1.45,2.2,3.5,5.5,8.0,12.0};
        double MaximumApo=0.0;
        for(int Orbit=0;Orbit<Count;++Orbit)
        {
            FPaxCampaignPlanet P;P.Id=S.Id*10+Orbit+1;P.SystemId=S.Id;P.OrbitIndex=Orbit;
            auto& Body=P.Physical;auto& O=Body.Orbit;
            O.SemiMajorAxisAuMillionths=Fixed(Distances[Orbit]*RootLum);O.EccentricityMillionths=10000+static_cast<int32_t>(Next(Rng)%20001);
            O.PeriodMilliDays=PaxPhysicalWorld::KeplerPeriodMilliDays(O.SemiMajorAxisAuMillionths,Star.MassSolarMillionths);
            O.MeanAnomalyMicroRadians=static_cast<int32_t>(Next(Rng)%6283185u);O.ArgumentPeriapsisMicroRadians=static_cast<int32_t>(Next(Rng)%6283185u);
            // Model1 uses a common orbital plane; fields retain an explicit future orientation contract.
            O.InclinationMilliDegrees=0;O.AscendingNodeMicroRadians=0;
            const double A=FromFixed(O.SemiMajorAxisAuMillionths),E=FromFixed(O.EccentricityMillionths);
            const bool InZone=A*(1.0-E)>=FromFixed(Star.HzInnerAuMillionths)&&A*(1.0+E)<=FromFixed(Star.HzOuterAuMillionths);
            P.TypeId=InZone?1:(Orbit>=4?2:0); // Procedural water-bearing composition choice, not a claim that HZ guarantees life.
            Body.RadiusKm=P.TypeId==2?40000+Next(Rng)%25001:5500+Next(Rng)%1501;
            Body.BulkDensityKgPerCubicMeter=P.TypeId==2?1330:(P.TypeId==1?4500:5500);
            Body.MassEarthMillionths=MassFromRadius(Body.BulkDensityKgPerCubicMeter,Body.RadiusKm);
            Body.DefenseOrbitKm=std::max<int64_t>(Body.RadiusKm*3,50000);
            Body.SpinPeriodSeconds=86400+static_cast<int64_t>(Next(Rng)%4)*21600;
            Body.SpinPhaseMicroRadians=static_cast<int32_t>(Next(Rng)%6283185u);Body.AxialTiltMilliDegrees=static_cast<int32_t>(Next(Rng)%35001u);
            if(Home&&Orbit==1) {P.OwnerEmpireId=S.Id==1?0:1;P.Population=5;P.Buildings={{1,1},{4,1}};}
            MaximumApo=std::max(MaximumApo,A*(1.0+E));State.Planets.push_back(std::move(P));
        }
        Star.NavigationUnitsPerAuMillionths=Fixed(PaxPhysicalWorld::MaxPlanetNavigationRadius/MaximumApo);
    }
}

FPaxCampaignResult FPaxCampaign::ValidatePhysicalWorld() const
{
    const auto& Setup=State.Setup;
    if(Setup.AstronomicalEpochOffsetMillionths!=0)
    {
        constexpr int64_t TickDifference=(FPaxCampaignSetup::CurrentAstronomicalDaysPerSimSecondMillionths
            -FPaxCampaignSetup::LegacyAstronomicalDaysPerSimSecondMillionths)/4;
        const int64_t MaximumOffset=(static_cast<int64_t>(std::min<uint64_t>(State.Tick,1000000000000ull))+1)*TickDifference;
        if(Setup.PhysicalWorldVersion!=1 || Setup.EscortVersion!=1
            || Setup.AstronomicalDaysPerSimSecondMillionths!=FPaxCampaignSetup::CurrentAstronomicalDaysPerSimSecondMillionths
            || Setup.AstronomicalEpochOffsetMillionths>0 || Setup.AstronomicalEpochOffsetMillionths < -MaximumOffset)
            return Fail(EPaxCampaignError::CorruptData,"Ungueltiger astronomischer Zeitnullpunkt.");
    }
    if(State.Setup.PhysicalWorldVersion==0)
    {
        if(State.SimulationRulesVersion!=RulesVersion||!State.PhysicalWorldHash.empty())return Fail(EPaxCampaignError::CorruptData,"Legacy-Welt mit unpassender Regelversion.");
        for(const auto& S:State.Systems)if(S.Physical.MassSolarMillionths||S.Physical.RadiusSolarMillionths||S.Physical.LuminositySolarMillionths||S.Physical.TemperatureKelvin||S.Physical.HzInnerAuMillionths||S.Physical.HzOuterAuMillionths||S.Physical.NavigationUnitsPerAuMillionths)return Fail(EPaxCampaignError::CorruptData,"Physische Sterndaten im alten Weltprofil.");
        for(const auto& P:State.Planets)if(P.Physical.RadiusKm||P.Physical.MassEarthMillionths||P.Physical.DefenseOrbitKm||P.Physical.BulkDensityKgPerCubicMeter||P.Physical.SpinPeriodSeconds||P.Physical.SpinPhaseMicroRadians||P.Physical.AxialTiltMilliDegrees||P.Physical.Orbit.SemiMajorAxisAuMillionths||P.Physical.Orbit.PeriodMilliDays||P.Physical.Orbit.EccentricityMillionths||P.Physical.Orbit.MeanAnomalyMicroRadians||P.Physical.Orbit.ArgumentPeriapsisMicroRadians||P.Physical.Orbit.InclinationMilliDegrees||P.Physical.Orbit.AscendingNodeMicroRadians)return Fail(EPaxCampaignError::CorruptData,"Physische Planetendaten im alten Weltprofil.");
        return {};
    }
    if(State.Setup.PhysicalWorldVersion!=1||State.SimulationRulesVersion!=PhysicalRulesVersion||!State.Setup.bExpandedCatalog||State.PhysicalWorldHash!=PaxPhysicalWorld::ModelHash())return Fail(EPaxCampaignError::UnsupportedVersion,"Unbekannte physische Weltregeln.");
    if(State.Setup.AstronomicalDaysPerSimSecondMillionths<1||State.Setup.AstronomicalDaysPerSimSecondMillionths>1000000)return Fail(EPaxCampaignError::CorruptData,"Ungueltiger astronomischer Zeitfaktor.");
    for(const auto& S:State.Systems)
    {
        const auto& Star=S.Physical;
        if(Star.MassSolarMillionths<500000||Star.MassSolarMillionths>2000000||Star.RadiusSolarMillionths<300000||Star.RadiusSolarMillionths>2000000||Star.TemperatureKelvin<3000||Star.TemperatureKelvin>9000||Star.LuminositySolarMillionths<=0||Star.LuminositySolarMillionths>100000000||Star.HzInnerAuMillionths<=0||Star.HzOuterAuMillionths<=Star.HzInnerAuMillionths||Star.HzOuterAuMillionths>100000000||Star.NavigationUnitsPerAuMillionths<=0||Star.NavigationUnitsPerAuMillionths>100000000000ll)return Fail(EPaxCampaignError::CorruptData,"Ungueltige physische Sternparameter.");
        const double L=FromFixed(Star.LuminositySolarMillionths),Root=std::sqrt(L);
        if(std::abs(Star.LuminositySolarMillionths-Fixed(Luminosity(Star)))>1||std::abs(Star.HzInnerAuMillionths-Fixed(.75*Root))>1||std::abs(Star.HzOuterAuMillionths-Fixed(1.77*Root))>1)return Fail(EPaxCampaignError::CorruptData,"Sternleuchtkraft oder Modell1-Zone widerspricht den Parametern.");
        int Count=0;double LastApo=0.0,MaxApo=0.0;
        for(const auto& P:State.Planets)if(P.SystemId==S.Id)
        {
            ++Count;const auto& Body=P.Physical;const auto& O=Body.Orbit;
            if(P.OrbitIndex!=Count-1||Body.RadiusKm<100||Body.RadiusKm>150000||Body.SpinPeriodSeconds<3600||Body.SpinPeriodSeconds>10000000||!Angle(Body.SpinPhaseMicroRadians)||Body.AxialTiltMilliDegrees<0||Body.AxialTiltMilliDegrees>90000||O.SemiMajorAxisAuMillionths<10000||O.SemiMajorAxisAuMillionths>100000000||O.EccentricityMillionths<0||O.EccentricityMillionths>200000||O.PeriodMilliDays<=0||!Angle(O.MeanAnomalyMicroRadians)||!Angle(O.ArgumentPeriapsisMicroRadians)||!Angle(O.AscendingNodeMicroRadians)||O.InclinationMilliDegrees<0||O.InclinationMilliDegrees>15000)return Fail(EPaxCampaignError::CorruptData,"Ungueltige physische Planetenparameter.");
            if((Body.BulkDensityKgPerCubicMeter!=1330&&Body.BulkDensityKgPerCubicMeter!=4500&&Body.BulkDensityKgPerCubicMeter!=5500)||Body.MassEarthMillionths<1||Body.MassEarthMillionths>1000000000000ll||std::abs(Body.MassEarthMillionths-MassFromRadius(Body.BulkDensityKgPerCubicMeter,Body.RadiusKm))>1||Body.DefenseOrbitKm!=std::max<int64_t>(Body.RadiusKm*3,50000))return Fail(EPaxCampaignError::CorruptData,"Planetenmasse oder Verteidigungsorbit widerspricht dem Dichtemodell.");
            const int64_t Period=PaxPhysicalWorld::KeplerPeriodMilliDays(O.SemiMajorAxisAuMillionths,Star.MassSolarMillionths);
            if(Period<=0||std::abs(O.PeriodMilliDays-Period)>1)return Fail(EPaxCampaignError::CorruptData,"Umlaufperiode widerspricht dem Keplermodell.");
            const double A=FromFixed(O.SemiMajorAxisAuMillionths),E=FromFixed(O.EccentricityMillionths),Peri=A*(1-E),Apo=A*(1+E);
            if(Peri<=LastApo||Peri<=FromFixed(Star.RadiusSolarMillionths)*PaxPhysicalWorld::SolarRadiusKm/PaxPhysicalWorld::AuKm+static_cast<double>(Body.RadiusKm)/PaxPhysicalWorld::AuKm)return Fail(EPaxCampaignError::CorruptData,"Ueberlappende physische Umlaufbereiche.");
            if(Apo*FromFixed(Star.NavigationUnitsPerAuMillionths)+GetPlanetRadiusNavigation(P.Id)+GetPlanetApproachRadiusNavigation(P.Id)+std::sqrt(63.0)>=12000.)return Fail(EPaxCampaignError::CorruptData,"Physische Welt ueberschreitet den Navigationsraum.");
            LastApo=Apo;MaxApo=std::max(MaxApo,Apo);
        }
        if(Count<4||Count>8||std::abs(Star.NavigationUnitsPerAuMillionths-Fixed(PaxPhysicalWorld::MaxPlanetNavigationRadius/MaxApo))>1)return Fail(EPaxCampaignError::CorruptData,"Ungueltige Planetenzahl oder Navigationsskalierung.");
    }
    return {};
}

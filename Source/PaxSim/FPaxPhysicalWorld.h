#pragma once

#include <cstdint>
#include <vector>

#ifndef PAXSIM_API
#define PAXSIM_API
#endif

/** PhysicalWorld1: fixed-point persisted parameters; floating point only for queries. */
struct FPaxPhysicalVector { double X=0.0,Y=0.0,Z=0.0; };
struct FPaxPhysicalStar
{
    int64_t MassSolarMillionths=0,RadiusSolarMillionths=0,LuminositySolarMillionths=0;
    int32_t TemperatureKelvin=0;
    int64_t HzInnerAuMillionths=0,HzOuterAuMillionths=0;
    int64_t NavigationUnitsPerAuMillionths=0;
};
struct FPaxPhysicalOrbit
{
    int64_t SemiMajorAxisAuMillionths=0,PeriodMilliDays=0;
    int32_t EccentricityMillionths=0;
    int32_t MeanAnomalyMicroRadians=0,ArgumentPeriapsisMicroRadians=0;
    int32_t InclinationMilliDegrees=0,AscendingNodeMicroRadians=0;
};
struct FPaxPhysicalPlanet
{
    int64_t RadiusKm=0,MassEarthMillionths=0,DefenseOrbitKm=0,SpinPeriodSeconds=0;
    int32_t BulkDensityKgPerCubicMeter=0;
    int32_t SpinPhaseMicroRadians=0,AxialTiltMilliDegrees=0;
    FPaxPhysicalOrbit Orbit;
};
namespace PaxPhysicalWorld
{
    constexpr int64_t Million=1000000;
    constexpr double AuKm=149597870.7;
    constexpr double SolarRadiusKm=695700.0;
    constexpr double EarthMassKg=5.9722e24;
    constexpr double ReferenceYearDays=365.2568983;
    constexpr double MaxPlanetNavigationRadius=9000.0;
    PAXSIM_API double SolveEccentricAnomaly(double MeanAnomaly,double Eccentricity);
    PAXSIM_API FPaxPhysicalVector PositionAu(const FPaxPhysicalOrbit& Orbit,double AstronomicalDays);
    PAXSIM_API int64_t KeplerPeriodMilliDays(int64_t SemiMajorAxisAuMillionths,int64_t MassSolarMillionths);
    PAXSIM_API const char* ModelHash();
}

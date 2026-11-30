#include "FPaxResearchCombatModel.h"
#include <cstdlib>
#include <iostream>
#include <limits>
using namespace PaxResearchCombat;
namespace { int Failures=0,Assertions=0; void Check(bool Value,const char* Label) { ++Assertions;if(!Value) {std::cerr<<"FAIL: "<<Label<<'\n';++Failures;} } }
int main()
{
    Attack A; A.Damage=100; Defence D; D.Hull=1000;
    auto R=ResolveHit(A,D,0,99,99);
    Check(R.Hit && R.HullDamage==100 && !R.Destroyed,"unprotected hit preserves the absolute module damage");
    Check(!ResolveHit(A,D,75,99,99).Hit,"base75 misses at roll75");
    Check(ResolveHit(A,D,74,99,99).Hit,"base75 hits at roll74");
    D.EvasionPercent=50;
    Check(!ResolveHit(A,D,50,99,99).Hit,"evasion lowers actual chance");
    A.IgnoreEvasionPercent=100;
    Check(ResolveHit(A,D,74,99,99).Hit,"ignore-evasion restores base chance");
    A.IgnoreEvasionPercent=0; A.HitBonusPercent=100;
    Check(ResolveHit(A,D,99,99,99).Hit,"accuracy cap cannot exceed100 but reaches guaranteed hit");
    A={}; A.Damage=100; D={}; D.Hull=1000; D.Shield=60;
    R=ResolveHit(A,D,0,99,99);
    Check(R.ShieldDamage==60 && R.HullDamage==40,"shields absorb before hull spillover");
    A.ShieldPenetrationPercent=50; D.Shield=1000;
    R=ResolveHit(A,D,0,99,99);
    Check(R.ShieldDamage==50 && R.HullDamage==50,"shield penetration splits the same hit");
    D.Shield=0; D.Armour=1000; A.ShieldPenetrationPercent=0;
    Check(ResolveHit(A,D,0,99,99).HullDamage==50,"budget armour1000 reduces hull damage byhalf");
    A.ArmourPenetrationPercent=100;
    Check(ResolveHit(A,D,0,99,99).HullDamage==100,"full armour penetration bypasses reduction");
    A.ArmourPenetrationPercent=0; A.WeaponFamily=Family::Graviton;
    Check(ResolveHit(A,D,0,99,99).HullDamage==100,"graviton bypasses armour inherently");
    D.Armour=0; D.PointDefencePercent=75; A.WeaponFamily=Family::Torpedo; A.Damage=25;
    int32_t VolleyDamage=0;
    for(int32_t Roll:{10,30,60,90}) VolleyDamage+=ResolveHit(A,D,0,99,Roll).HullDamage;
    Check(VolleyDamage==25,"point defence intercepts three whole hits of a four-salvo volley");
    Check(ResolveHit(A,D,0,99,10).Intercepted,"point-defence interception is observable");
    A.WeaponFamily=Family::Laser; A.Damage=100;
    Check(ResolveHit(A,D,0,99,99).HullDamage==100,"point defence does not erase direct lasers");
    D.LaserResistancePercent=50;
    Check(ResolveHit(A,D,0,99,99).HullDamage==50,"frequency resistance counters laser damage");
    A.WeaponFamily=Family::Kinetic;
    Check(ResolveHit(A,D,0,99,99).HullDamage==100,"laser resistance does not absorb kinetic fire");
    A.CriticalPercent=20;
    Check(ResolveHit(A,D,0,19,99).HullDamage==150,"critical hit adds half base damage");
    Check(ResolveHit(A,D,0,20,99).HullDamage==100,"critical threshold is exclusive");
    A.CriticalPercent=0; A.WeaponFamily=Family::Plasma; A.PlasmaDot=20; D.Ablative=true;
    Check(ResolveHit(A,D,0,99,99).DotPerRound==5,"ablative armour counters persistent plasma");
    A.WeaponFamily=Family::Ion; A.SystemFailurePercent=50; A.ShieldOfflineRounds=2;
    R=ResolveHit(A,D,0,99,49);
    Check(R.DisableRounds==1 && R.ShieldOfflineRounds==2,"ion applies deterministic disable and shield outage");
    Check(ResolveHit(A,D,0,99,50).DisableRounds==0,"system-failure roll is bounded");
    A.InstantKillPercent=10;
    R=ResolveHit(A,D,0,99,9);
    Check(R.Destroyed && R.HullDamage==1000,"instant-destruction ability uses its bounded roll");
    D.ShieldImmune=true;
    Check(ResolveHit(A,D,0,0,0).HullDamage==0,"active shield immunity consumes a hit before damage");
    D.ShieldImmune=false; D.Hull=0;
    Check(!ResolveHit(A,D,0,0,0).Hit,"destroyed target cannot be damaged again");
    Check(Regenerate(70,100,10,5)==85,"regeneration combines absolute and percentage recovery");
    Check(Regenerate(95,100,10,5)==100,"regeneration cannot overfill");
    Check(Regenerate(0,100,100)==0,"regeneration does not resurrect destroyed hull");
    Check(Regenerate(1,std::numeric_limits<int32_t>::max(),100)==std::numeric_limits<int32_t>::max(),"regeneration avoids overflow at maximum bounds");
    A={}; A.Damage=std::numeric_limits<int32_t>::max(); A.DamageBonusPercent=10000;
    D={}; D.Hull=std::numeric_limits<int32_t>::max(); D.Armour=std::numeric_limits<int32_t>::max(); D.ArmourConstant=std::numeric_limits<int32_t>::max();
    Check(ResolveHit(A,D,0,99,99).HullDamage==D.Hull,"extreme bounded profiles do not overflow damage arithmetic");
    Check(!ResolveHit(A,D,-1,0,0).Hit,"invalid rolls fail without a hit");
    std::cout << (Failures ? "FAILED":"PASSED") << ": research combat reference arithmetic ("<<Assertions<<" assertions)\n";
    return Failures ? EXIT_FAILURE:EXIT_SUCCESS;
}

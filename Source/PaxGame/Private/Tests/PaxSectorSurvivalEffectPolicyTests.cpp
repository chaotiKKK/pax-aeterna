#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "PaxSectorSurvivalAssets.h"
#include "NiagaraSystem.h"
#include "NiagaraEffectType.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxSurvivalEffectScalability,"Pax.Survival.Assets.EffectScalability",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FPaxSurvivalEffectScalability::RunTest(const FString&)
{
    TSet<UNiagaraSystem*> Systems;
    for(int32 Id=1;Id<=15;++Id)
        for(const auto& Path:{PaxSectorSurvivalAssets::FireEffect(Id),PaxSectorSurvivalAssets::HitEffect(Id)})
            if(auto* System=Cast<UNiagaraSystem>(Path.TryLoad()))Systems.Add(System);
    for(const auto& Path:{PaxSectorSurvivalAssets::ShieldEffect(),PaxSectorSurvivalAssets::TracerEffect()})
        if(auto* System=Cast<UNiagaraSystem>(Path.TryLoad()))Systems.Add(System);
    TestEqual(TEXT("Every family policy is checked"),Systems.Num(),10);
    for(const auto* System:Systems)
    {
        const auto& Policy=System->GetScalabilitySettings();
        TestTrue(TEXT("Real resolved policy culls distant effects"),Policy.bCullByDistance!=0);
        TestEqual(TEXT("The camera can see nearby combat before effects are distance-culled"),Policy.MaxDistance,9500.f);
    }
    return true;
}
#endif

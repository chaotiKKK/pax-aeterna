#include "Misc/AutomationTest.h"
#include "PaxSectorSurvivalAssets.h"
#include "Engine/StaticMesh.h"
#include "Engine/SkeletalMesh.h"
#include "Animation/AnimSequence.h"
#include "Animation/AnimTypes.h"
#include "Sound/SoundWave.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxSurvivalImportedAssets,"Pax.Survival.Assets.OriginalRosterAndAnimations",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FPaxSurvivalImportedAssets::RunTest(const FString&)
{
    for(int32 Id:{1,11,21})
    {
        auto* Mesh=Cast<USkeletalMesh>(PaxSectorSurvivalAssets::PlayerMesh(Id).TryLoad());
        if(TestNotNull(TEXT("Own race rig loads"),Mesh))
        {
            TestNotNull(TEXT("Own skeleton"),Mesh->GetSkeleton());
            for(const auto& Path:{PaxSectorSurvivalAssets::PlayerIdle(Id),PaxSectorSurvivalAssets::PlayerMove(Id)})
            {
                auto* Clip=Cast<UAnimSequence>(Path.TryLoad());
                if(TestNotNull(TEXT("Race-specific animation loads"),Clip))
                {
                    TestTrue(TEXT("Animation has duration"),Clip->GetPlayLength()>.5f);
                    TestEqual(TEXT("Animation belongs to character skeleton"),Clip->GetSkeleton(),Mesh->GetSkeleton());
                    const FVector ReferenceScale=Mesh->GetRefSkeleton().GetRefBonePose()[0].GetScale3D();
                    for(double At:{0.,.4,.8})
                    {
                        FTransform Root;
                        Clip->GetBoneTransform(Root,FSkeletonPoseBoneIndex(0),FAnimExtractContext(At,false),true);
                        TestTrue(TEXT("Animation root preserves the imported character scale"),Root.GetScale3D().Equals(ReferenceScale,.01));
                    }
                }
            }
        }
        TestNotNull(TEXT("Static fallback"),Cast<UStaticMesh>(PaxSectorSurvivalAssets::PlayerStaticFallback(Id).TryLoad()));
    }
    TSet<UObject*> Sounds,Effects;
    for(int32 Id=1;Id<=15;++Id)
    {
        TestNotNull(TEXT("Own weapon mesh"),Cast<UStaticMesh>(PaxSectorSurvivalAssets::WeaponMesh(Id).TryLoad()));
        for(const auto& Path:{PaxSectorSurvivalAssets::FireSound(Id),PaxSectorSurvivalAssets::HitSound(Id)})
        {
            auto* Sound=Cast<USoundWave>(Path.TryLoad());
            if(TestNotNull(TEXT("Original weapon cue"),Sound))Sounds.Add(Sound);
        }
        for(const auto& Path:{PaxSectorSurvivalAssets::FireEffect(Id),PaxSectorSurvivalAssets::HitEffect(Id)})
        {
            auto* Effect=Path.TryLoad();
            if(TestNotNull(TEXT("Native effect loads"),Effect))
            {TestEqual(TEXT("Real Niagara system"),Effect->GetClass()->GetName(),FString(TEXT("NiagaraSystem")));Effects.Add(Effect);}
        }
    }
    TestEqual(TEXT("Distinct fire and impact cues for all weapons"),Sounds.Num(),30);
    for(const auto& Path:{PaxSectorSurvivalAssets::ShieldEffect(),PaxSectorSurvivalAssets::TracerEffect()})
    {auto* Effect=Path.TryLoad();if(TestNotNull(TEXT("Dedicated shield and tracer"),Effect))Effects.Add(Effect);}
    TestEqual(TEXT("Complete bounded effect family"),Effects.Num(),10);
    for(int32 Id=1;Id<=7;++Id)TestNotNull(TEXT("Own enemy model"),Cast<UStaticMesh>(PaxSectorSurvivalAssets::EnemyMesh(Id).TryLoad()));
    for(int32 Id=1;Id<=6;++Id)TestNotNull(TEXT("Own arena prop"),Cast<UStaticMesh>(PaxSectorSurvivalAssets::PropMesh(Id).TryLoad()));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxSurvivalDetailEffects,"Pax.Survival.Assets.AdditiveParticleLibrary",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FPaxSurvivalDetailEffects::RunTest(const FString&)
{
    TSet<UObject*> Weapons;
    for(int32 Id=1;Id<=15;++Id)
        for(const auto& Path:{PaxSectorSurvivalAssets::MuzzleDetailEffect(Id),
                              PaxSectorSurvivalAssets::ImpactDetailEffect(Id),
                              PaxSectorSurvivalAssets::DeathEffect(Id)})
            if(auto* System=Path.TryLoad();System&&System->GetClass()->GetName()==TEXT("NiagaraSystem"))Weapons.Add(System);
    TestEqual(TEXT("Every weapon family resolves an additive muzzle, impact and death burst"),Weapons.Num(),12);
    auto Loads=[](const FSoftObjectPath& Path,const TCHAR* Class){auto* Asset=Path.TryLoad();return Asset&&Asset->GetClass()->GetName()==Class;};
    TestTrue(TEXT("The arena ambient dust system loads"),Loads(PaxSectorSurvivalAssets::AmbientDustEffect(),TEXT("NiagaraSystem")));
    TestTrue(TEXT("The projectile trail variant loads"),Loads(PaxSectorSurvivalAssets::TrailEffect(1),TEXT("NiagaraSystem")));
    TSet<UObject*> Trails;
    for(int32 Id=1;Id<=15;++Id)
    {
        auto* Trail=PaxSectorSurvivalAssets::TrailEffect(Id).TryLoad();
        if(TestTrue(TEXT("Every weapon resolves a native trail system"),Trail&&Trail->GetClass()->GetName()==TEXT("NiagaraSystem")))
            Trails.Add(Trail);
    }
    TestEqual(TEXT("All four authored trail families load"),Trails.Num(),4);
    // signal_wraith is intentionally reserved without a simulation ID; the
    // public stock still owns its complete rig and five authored motion clips.
    for(const TCHAR* Key:{TEXT("scrapper"),TEXT("rift_runner"),TEXT("corsair"),TEXT("spore_bastion"),
                         TEXT("siege_brute"),TEXT("prism_sentinel"),TEXT("relay_warden"),TEXT("signal_wraith")})
    {
        const FString RigName=FString::Printf(TEXT("SK_Survival_Enemy_%s"),Key);
        const FString Folder=TEXT("/Game/Pax/Survival/Models/Enemies/");
        auto* Mesh=Cast<USkeletalMesh>(FSoftObjectPath(Folder+RigName+TEXT(".")+RigName).TryLoad());
        if(!TestNotNull(FString::Printf(TEXT("Enemy %s has its authored skeletal rig"),Key),Mesh))continue;
        TestNotNull(TEXT("Enemy rig owns a skeleton"),Mesh->GetSkeleton());
        TestEqual(TEXT("Enemy rig retains three imported LODs"),Mesh->GetLODNum(),3);
        if(!TestTrue(TEXT("Enemy rig retains its reference root"),Mesh->GetRefSkeleton().GetRefBonePose().Num()>0))continue;
        const FVector ReferenceScale=Mesh->GetRefSkeleton().GetRefBonePose()[0].GetScale3D();
        for(const TCHAR* Motion:{TEXT("Idle"),TEXT("Move"),TEXT("Attack"),TEXT("Hit"),TEXT("Death")})
        {
            const FString ClipName=FString::Printf(TEXT("AN_Survival_Enemy_%s_%s"),Key,Motion);
            auto* Clip=Cast<UAnimSequence>(FSoftObjectPath(Folder+ClipName+TEXT(".")+ClipName).TryLoad());
            if(!TestNotNull(FString::Printf(TEXT("Enemy %s plays its authored %s clip"),Key,Motion),Clip))continue;
            TestEqual(TEXT("Enemy animation uses the corresponding rig skeleton"),Clip->GetSkeleton(),Mesh->GetSkeleton());
            if(!TestTrue(TEXT("Enemy animation retains a finite positive duration"),FMath::IsFinite(Clip->GetPlayLength())&&Clip->GetPlayLength()>0.f))continue;
            for(double Fraction:{0.,.5,.99})
            {
                FTransform Root;
                Clip->GetBoneTransform(Root,FSkeletonPoseBoneIndex(0),FAnimExtractContext(Fraction*Clip->GetPlayLength(),false),true);
                TestTrue(TEXT("Enemy animation root preserves the imported rig scale"),Root.GetScale3D().Equals(ReferenceScale,.01));
            }
        }
    }
    return true;
}

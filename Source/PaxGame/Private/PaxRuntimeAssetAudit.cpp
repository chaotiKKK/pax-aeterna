#include "PaxRuntimeAssetAudit.h"

#include "Containers/Ticker.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshSocket.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "FPaxCampaign.h"
#include "GameFramework/Actor.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformProcess.h"
#include "HAL/PlatformProperties.h"
#include "HAL/PlatformTime.h"
#include "Materials/Material.h"
#include "Materials/MaterialInterface.h"
#include "MaterialShared.h"
#include "RHI.h"
#include "Misc/CommandLine.h"
#include "Misc/EngineVersion.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "Misc/ScopeExit.h"
#include "PaxShipVisualCatalog.h"
#include "PaxShipVisualComponent.h"
#include "PaxTitleSceneActor.h"
#include "PhysicsEngine/BodySetup.h"
#include "StaticMeshResources.h"
#include "Sound/SoundWave.h"
#include "UObject/Package.h"
#include "UObject/StrongObjectPtr.h"
#include "UObject/UObjectGlobals.h"
#include <algorithm>
#if WITH_EDITOR
#include "AssetCompilingManager.h"
#include "TextureCompiler.h"
#endif

namespace
{
enum class EAuditKind { Mesh, Texture, Material, SoundWave };
struct FExpectedAsset
{
    const TCHAR* Path;
    EAuditKind Kind;
    int32 Lods;
    int32 Width;
    int32 Height;
};
#include "PaxRuntimeAssetAudit.generated.inl"
constexpr int32 ExpectedCount=static_cast<int32>(UE_ARRAY_COUNT(ExpectedAssets));
constexpr double StartupTimeoutSeconds=240.;
constexpr double InspectionTimeoutSeconds=90.;

struct FAudit
{
    FString Output;
    double Started=0.;
    double InspectionStarted=0.;
    uint64 WorldReadyFrame=0;
    int32 Index=0,Failed=0,Meshes=0,Textures=0,Materials=0,Sounds=0;
    bool bNoExit=false,bFinished=false;
    TArray<FString> Rows;
    TArray<FString> FailedPaths;
    TArray<TStrongObjectPtr<UObject>> Loaded;
#if defined(PAX_PUBLIC_AUDIT_CRUISERS_AND_RAID)
    uint32 BatchMeshMask=0,BatchMaterialMask=0,BatchTextureMask=0;
#endif
};
TUniquePtr<FAudit> Audit;
FTSTicker::FDelegateHandle Handle;

FString Escape(FString Value)
{
    Value.ReplaceInline(TEXT("\\"),TEXT("\\\\"));Value.ReplaceInline(TEXT("\""),TEXT("\\\""));
    Value.ReplaceInline(TEXT("\r"),TEXT("\\r"));Value.ReplaceInline(TEXT("\n"),TEXT("\\n"));Value.ReplaceInline(TEXT("\t"),TEXT("\\t"));
    return Value;
}
const TCHAR* KindName(EAuditKind Kind)
{return Kind==EAuditKind::Mesh?TEXT("mesh"):Kind==EAuditKind::Texture?TEXT("texture"):Kind==EAuditKind::SoundWave?TEXT("soundWave"):TEXT("material");}
FString Number(double Value){return FMath::IsFinite(Value)?FString::Printf(TEXT("%.9f"),Value):TEXT("null");}
bool Finish(const FString& GlobalFailure=FString())
{
    auto& State=*Audit;State.bFinished=true;
    FString Failure=GlobalFailure;
#if defined(PAX_PUBLIC_AUDIT_CRUISERS_AND_RAID)
#if defined(PAX_PUBLIC_AUDIT_CRUISERS_AND_RAID_NO_FACTORY)
    // Omit only factory role 4. Cutlass remains role 5; do not compact the masks.
    constexpr uint32 RequiredRoleMask=0x3fu&~(1u<<4);
    constexpr uint32 RequiredTextureMask=0x3ffffu&~(7u<<(4*3));
    constexpr const TCHAR* IncompleteBatch=TEXT("Cruisers-and-raid no-factory profile must inspect all five exact meshes/materials and fifteen PBR textures");
#else
    constexpr uint32 RequiredRoleMask=0x3fu;
    constexpr uint32 RequiredTextureMask=0x3ffffu;
    constexpr const TCHAR* IncompleteBatch=TEXT("Cruisers-and-raid profile must inspect all six exact meshes/materials and eighteen PBR textures");
#endif
    if(Failure.IsEmpty()&&State.Index==ExpectedCount
        &&(State.BatchMeshMask!=RequiredRoleMask||State.BatchMaterialMask!=RequiredRoleMask||State.BatchTextureMask!=RequiredTextureMask))
        Failure=IncompleteBatch;
#endif
    const bool Valid=State.Index==ExpectedCount&&State.Failed==0&&Failure.IsEmpty();
#if UE_BUILD_SHIPPING
    constexpr bool Shipping=true;
#else
    constexpr bool Shipping=false;
#endif
#if PLATFORM_ANDROID
    constexpr const TCHAR* IdentityField=TEXT("androidPackage");
    const FString Identity=FPlatformProcess::GetGameBundleId();
#else
    constexpr const TCHAR* IdentityField=TEXT("executable");
    const FString Identity=FPlatformProcess::ExecutablePath();
#endif
    const FString Json=FString::Printf(TEXT("{\n\"schema\":1,\n\"valid\":%s,\n\"shipping\":%s,\n\"requiresCookedData\":%s,\n\"%s\":\"%s\",\n\"engine\":\"%s\",\n\"manifestSHA256\":\"%s\",\n\"expected\":%d,\n\"processed\":%d,\n\"failed\":%d,\n\"meshCount\":%d,\n\"textureCount\":%d,\n\"materialCount\":%d,\n\"soundCount\":%d,\n\"elapsedSeconds\":%.6f,\n\"startupSeconds\":%.6f,\n\"inspectionSeconds\":%.6f,\n\"startupBudgetSeconds\":240,\n\"inspectionBudgetSeconds\":90,\n\"failure\":\"%s\",\n\"failedPaths\":[%s],\n\"assets\":[\n%s\n]\n}\n"),
        Valid?TEXT("true"):TEXT("false"),Shipping?TEXT("true"):TEXT("false"),FPlatformProperties::RequiresCookedData()?TEXT("true"):TEXT("false"),
        IdentityField,*Escape(Identity),*Escape(FEngineVersion::Current().ToString()),ManifestSHA256,ExpectedCount,State.Index,State.Failed,
        State.Meshes,State.Textures,State.Materials,State.Sounds,FPlatformTime::Seconds()-State.Started,(State.InspectionStarted>0.?State.InspectionStarted:FPlatformTime::Seconds())-State.Started,State.InspectionStarted>0.?FPlatformTime::Seconds()-State.InspectionStarted:0.,*Escape(Failure),*FString::Join(State.FailedPaths,TEXT(",")),*FString::Join(State.Rows,TEXT(",\n")));
    const FString Temporary=State.Output+TEXT(".tmp");
    const bool Saved=IFileManager::Get().MakeDirectory(*FPaths::GetPath(State.Output),true)
        &&!IFileManager::Get().FileExists(*State.Output)
        &&FFileHelper::SaveStringToFile(Json,*Temporary,FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM)
        &&IFileManager::Get().Move(*State.Output,*Temporary,false,false);
    UE_LOG(LogTemp,Display,TEXT("PaxRuntimeAssetAudit %s %d/%d assets failed=%d output=%s"),Valid&&Saved?TEXT("PASS"):TEXT("FAIL"),State.Index,ExpectedCount,State.Failed,*State.Output);
    State.Loaded.Reset();
    if(!State.bNoExit)FPlatformMisc::RequestExitWithStatus(false,Valid&&Saved?0:2);
    return false;
}
void InspectColonyHull(UWorld& World, UStaticMesh& Expected, FString& Error, FString& Details)
{
    if (!Expected.GetPathName().StartsWith(TEXT("/Game/Pax/Meshy/TrafficAndArks/SM_MeshyArk_"))) { return; }
    const int32 ColonyHulls[] = {3007, 3050, 3030};
    int32 HullId = 0;
    for (const int32 Id : ColonyHulls)
    {
        if (FPaxShipVisualCatalog::OptionalHullAssetPath(Id) == Expected.GetPathName())
        {
            HullId = Id;
            break;
        }
    }
    if (HullId == 0)
    {
        Error = TEXT("Cooked colony model has no gameplay hull entry");
        return;
    }
    const auto& Cores = FPaxCampaignCatalog::Cores();
    const auto Core = std::find_if(Cores.begin(), Cores.end(), [](const auto& Value) { return Value.Id >= 10000; });
    const auto& Modules = FPaxCampaignCatalog::Modules();
    const auto Weapon = std::find_if(Modules.begin(), Modules.end(), [](const auto& Value)
    {
        return Value.Id >= 20000 && Value.Kind == EPaxCampaignModuleKind::Weapon;
    });
    if (Core == Cores.end() || Weapon == Modules.end())
    {
        Error = TEXT("Cooked colony audit cannot find a core and weapon from the expanded catalog");
        return;
    }
    AActor* Owner = World.SpawnActor<AActor>();
    if (!Owner)
    {
        Error = TEXT("Could not spawn the cooked colony test actor");
        return;
    }
    ON_SCOPE_EXIT { Owner->Destroy(); };
    Owner->SetActorHiddenInGame(true);
    auto* Visual = NewObject<UPaxShipVisualComponent>(Owner);
    Owner->AddInstanceComponent(Visual);
    Owner->SetRootComponent(Visual);
    Visual->RegisterComponent();
    const bool Assembled = Visual->SetDesign(HullId, Core->Id, {Weapon->Id}, FLinearColor::Blue);
    const auto* Hull = Assembled && !Visual->GetMeshes().IsEmpty() ? Visual->GetMeshes()[0].Get() : nullptr;
    const UStaticMesh* Selected = Hull ? Hull->GetStaticMesh().Get() : nullptr;
    FTransform Muzzle;
    const bool Equipped = Visual->GetPartCount() >= 3 && Visual->GetMuzzleTransform(0, Muzzle);
    Details += FString::Printf(TEXT(",\"colonyHullId\":%d,\"selectedHullPath\":\"%s\",\"colonyVisualParts\":%d"),
        HullId, Selected ? *Escape(Selected->GetPathName()) : TEXT(""), Visual->GetPartCount());
    if (!Hull || Selected != &Expected || Hull->GetMaterial(0) != Expected.GetMaterial(0) || !Equipped)
    {
        Error = TEXT("Cooked colony design did not assemble with the actual Meshy hull, native material and weapon");
    }
}

#if defined(PAX_PUBLIC_AUDIT_CRUISERS_AND_RAID)
// The generated profile marker enables only this additional batch contract.
// Previous manifests keep their original class/size/shader/colony checks.
struct FBatchMeshContract
{
    const TCHAR* Stem;
    int32 HullId;
    int32 Limits[3];
};
constexpr FBatchMeshContract BatchMeshes[]={
    {TEXT("MeshyCruiser_Terran"),3010,{30000,9000,2200}},
    {TEXT("MeshyCruiser_Organic"),3053,{30000,9000,1200}},
    {TEXT("MeshyCruiser_Crystalline"),3028,{30000,9000,1200}},
    {TEXT("MeshyTurret_Kinetic"),0,{3000,1200,320}},
    {TEXT("MeshyFacility_FactoryHall"),0,{8000,1200,400}},
    {TEXT("MeshyRaidCutlass"),0,{30000,9000,1600}},
};
constexpr const TCHAR* BatchRoot=TEXT("/Game/Pax/Meshy/CruisersAndRaid/");
constexpr const TCHAR* TextureSuffixes[]={TEXT("BaseColor"),TEXT("Normal"),TEXT("ORM")};
#if PLATFORM_ANDROID
static_assert(CruiserTextureSide==2048,"Android must inspect the actual 2K Project01 cook");
#else
static_assert(CruiserTextureSide==4096,"Desktop must inspect the actual 4K Project01 data");
#endif

FString BatchPath(int32 Role,EAuditKind Kind,int32 Channel=0)
{
    const FString Stem=BatchMeshes[Role].Stem;
    const FString Leaf=Kind==EAuditKind::Mesh?TEXT("SM_")+Stem:
        Kind==EAuditKind::Material?TEXT("M_")+Stem:TEXT("T_")+Stem+TEXT("_")+TextureSuffixes[Channel];
    const TCHAR* Folder=Kind==EAuditKind::Material?TEXT("Materials/"):Kind==EAuditKind::Texture?TEXT("Textures/"):TEXT("");
    return FString(BatchRoot)+Folder+Leaf+TEXT(".")+Leaf;
}

int32 FindBatchRole(const FExpectedAsset& Expected,int32& Channel)
{
    Channel=0;
    if(Expected.Kind==EAuditKind::SoundWave)return INDEX_NONE;
    for(int32 Role=0;Role<static_cast<int32>(UE_ARRAY_COUNT(BatchMeshes));++Role)
        for(int32 Index=0;Index<(Expected.Kind==EAuditKind::Texture?3:1);++Index)
            if(BatchPath(Role,Expected.Kind,Index)==Expected.Path){Channel=Index;return Role;}
    return INDEX_NONE;
}

void InspectBatchAssembly(UWorld& World,int32 HullId,UStaticMesh* RequiredHull,UStaticMesh* RequiredTurret,
                          FString& Error,FString& Details)
{
    const auto& Cores=FPaxCampaignCatalog::Cores();
    const auto Core=std::find_if(Cores.begin(),Cores.end(),[](const auto& Value){return Value.Id>=10000;});
    const auto& Modules=FPaxCampaignCatalog::Modules();
    const auto Weapon=std::find_if(Modules.begin(),Modules.end(),[](const auto& Value)
        {return Value.Id>=20000&&Value.Kind==EPaxCampaignModuleKind::Weapon&&Value.Family=="kinetik"&&Value.Key=="waf_kinetik_3";});
    if(Core==Cores.end()||Weapon==Modules.end()){Error=TEXT("Expanded core/Tier-3 kinetic catalog entry is missing");return;}
    FPaxResolvedShipVisual Recipe;FString ResolveError;
    if(!FPaxShipVisualCatalog::Resolve(HullId,Core->Id,{Weapon->Id},Recipe,ResolveError))
        {Error=TEXT("Expanded cruiser recipe failed: ")+ResolveError;return;}
    AActor* Owner=World.SpawnActor<AActor>();
    if(!Owner){Error=TEXT("Could not create the isolated cruiser assembly actor");return;}
    ON_SCOPE_EXIT {Owner->Destroy();};
    Owner->SetFlags(RF_Transient);Owner->SetActorHiddenInGame(true);
    auto* Visual=NewObject<UPaxShipVisualComponent>(Owner);
    Owner->AddInstanceComponent(Visual);Owner->SetRootComponent(Visual);Visual->RegisterComponent();
    Owner->SetActorTransform(FTransform(FRotator(7.,23.,-4.),FVector(7000.,-9000.,1200.),FVector(1.25)));
    if(!Visual->SetDesign(HullId,Core->Id,{Weapon->Id},FLinearColor::Blue)
        ||Visual->GetMeshes().Num()!=Recipe.Parts.Num()+1)
        {Error=TEXT("The actual expanded cruiser design did not assemble");return;}
    const auto* Hull=Visual->GetMeshes()[0].Get();
    const auto* SelectedHull=Hull?Hull->GetStaticMesh().Get():nullptr;
    const FString HullPath=FPaxShipVisualCatalog::OptionalHullAssetPath(HullId);
    if(!SelectedHull||SelectedHull->GetPathName()!=HullPath||(RequiredHull&&SelectedHull!=RequiredHull)
        ||Hull->GetMaterial(0)!=SelectedHull->GetMaterial(0)||Visual->GetHullId()!=HullId||Visual->GetCoreId()!=Core->Id)
        {Error=TEXT("The real cruiser assembly selected a fallback hull/material or changed design IDs");return;}
    bool Equipped=false;
    FString SelectedWeapon;
    for(int32 PartIndex=0;PartIndex<Recipe.Parts.Num();++PartIndex)
    {
        const auto& Part=Recipe.Parts[PartIndex];const auto* Component=Visual->GetMeshes()[PartIndex+1].Get();
        const auto* Mesh=Component?Component->GetStaticMesh().Get():nullptr;
        const FString Optional=Part.bWeapon?FPaxShipVisualCatalog::OptionalModuleAssetPath(Part.ModuleId,Recipe.Style):FString();
        const FString ExpectedPath=Optional.IsEmpty()?Part.AssetPath:Optional;
        if(!Mesh||Mesh->GetPathName()!=ExpectedPath||!Component->GetRelativeTransform().Equals(Part.RelativeTransformCm,.001))
            {Error=TEXT("An assembled cruiser part uses a fallback mesh or changed mount transform");return;}
        if(!Optional.IsEmpty()&&Component->GetMaterial(0)!=Mesh->GetMaterial(0))
            {Error=TEXT("The installed kinetic turret lost its native PBR material");return;}
        if(Part.bWeapon)
        {
            FTransform Actual;
            const FTransform ExpectedMuzzle=(FTransform(FRotator::ZeroRotator,Part.MuzzleOffsetCm)*Part.RelativeTransformCm)*Visual->GetComponentTransform();
            if(!Visual->GetMuzzleTransform(Part.DesignSlotIndex,Actual)||Actual.ContainsNaN()||!Actual.Equals(ExpectedMuzzle,.001))
                {Error=TEXT("The installed weapon changed the canonical world muzzle");return;}
            if(RequiredTurret&&Mesh!=RequiredTurret){Error=TEXT("Terran kinetic assembly did not select the exact installed turret");return;}
            Equipped=true;SelectedWeapon=Mesh->GetPathName();
        }
    }
    if(!Equipped){Error=TEXT("The cruiser assembly has no actual weapon/muzzle");return;}
    Details+=FString::Printf(TEXT(",\"assembledHullId\":%d,\"assembledCoreId\":%d,\"assembledWeaponId\":%d,\"assembledWeaponKey\":\"%s\",\"selectedHullPath\":\"%s\",\"selectedWeaponPath\":\"%s\",\"assembledParts\":%d,\"canonicalMuzzlePreserved\":true"),
        HullId,Core->Id,Weapon->Id,*Escape(UTF8_TO_TCHAR(Weapon->Key.c_str())),*Escape(SelectedHull->GetPathName()),*Escape(SelectedWeapon),Visual->GetPartCount());
}

void InspectBatchMesh(UWorld& World,UStaticMesh& Mesh,int32 Role,FString& Error,FString& Details)
{
    const auto& Contract=BatchMeshes[Role];const auto* Data=Mesh.GetRenderData();
    if(!Data||Mesh.GetNumLODs()!=3||Data->LODResources.Num()!=3||Mesh.GetStaticMaterials().Num()!=1)
        {Error=TEXT("New batch mesh must own exactly three LODs and one material slot");return;}
    TArray<FString> Counts;
    for(int32 LodIndex=0;LodIndex<3;++LodIndex)
    {
        const auto& Lod=Data->LODResources[LodIndex];const int32 Triangles=Lod.GetNumTriangles();
        Counts.Add(FString::FromInt(Triangles));
        if(Triangles<=0||Triangles>Contract.Limits[LodIndex]||Lod.GetNumTexCoords()<1||Lod.Sections.Num()!=1
            ||Lod.Sections[0].MaterialIndex!=0)
            {Error=TEXT("New batch mesh violates its own role LOD/UV/section/material budget");return;}
    }
    if(!(Data->LODResources[0].GetNumTriangles()>Data->LODResources[1].GetNumTriangles()
        &&Data->LODResources[1].GetNumTriangles()>Data->LODResources[2].GetNumTriangles()))
        {Error=TEXT("New batch LOD triangle counts must strictly decrease");return;}
    auto* Material=Mesh.GetMaterial(0);
    if(!Material||Material->GetPathName()!=BatchPath(Role,EAuditKind::Material))
        {Error=TEXT("New batch mesh is not bound to its exact authored material");return;}
#if WITH_EDITOR
    Material->EnsureIsComplete();
#endif
    TArray<UTexture*> UsedTextures;
    // The deprecated five-argument UE5.8 overload is a no-op. Use its supported replacement.
    Material->GetUsedTextures(UsedTextures);
    TSet<FString> ActualTextures;
    for(const auto* Texture:UsedTextures)if(Texture)ActualTextures.Add(Texture->GetPathName());
    if(ActualTextures.Num()!=3){Error=TEXT("New batch material must use exactly its three authored PBR maps");return;}
    for(int32 Channel=0;Channel<3;++Channel)
        if(!ActualTextures.Contains(BatchPath(Role,EAuditKind::Texture,Channel)))
            {Error=TEXT("New batch material references another role's PBR texture");return;}
    Details+=FString::Printf(TEXT(",\"triangles\":[%s],\"materialPath\":\"%s\",\"authoredPBRTexturesVerified\":true"),
        *FString::Join(Counts,TEXT(",")),*Escape(Material->GetPathName()));
    if(Contract.HullId)
    {
        if(!Mesh.GetBodySetup()||Mesh.GetBodySetup()->AggGeom.GetElementCount()==0)
            {Error=TEXT("New cruiser has no actual simple selection collision");return;}
        InspectBatchAssembly(World,Contract.HullId,&Mesh,nullptr,Error,Details);
    }
    else if(Role==3)
    {
        const auto* Socket=Mesh.FindSocket(TEXT("Muzzle"));const FBox Bounds=Mesh.GetBoundingBox().ExpandBy(.5);
        if(!Socket||Socket->RelativeLocation.ContainsNaN()||Socket->RelativeRotation.ContainsNaN()
            ||!Bounds.IsInsideOrOn(Socket->RelativeLocation)||!Socket->RelativeRotation.Equals(FRotator::ZeroRotator,.001)
            ||!Socket->RelativeScale.Equals(FVector::OneVector,.001))
            {Error=TEXT("The actual kinetic turret has a missing or invalid authored Muzzle socket");return;}
        Details+=FString::Printf(TEXT(",\"authoredMuzzleSocket\":true,\"muzzleSocketCm\":[%s,%s,%s]"),
            *Number(Socket->RelativeLocation.X),*Number(Socket->RelativeLocation.Y),*Number(Socket->RelativeLocation.Z));
        InspectBatchAssembly(World,3010,nullptr,&Mesh,Error,Details);
    }
    else if(Role==5)
    {
        APaxTitleSceneActor* Title=nullptr;
        for(TActorIterator<APaxTitleSceneActor> It(&World);It;++It)if(IsValid(*It)){Title=*It;break;}
        const bool Spawned=Title==nullptr;
        if(Spawned)Title=World.SpawnActor<APaxTitleSceneActor>();
        if(!Title){Error=TEXT("Could not inspect the authored title actor");return;}
        ON_SCOPE_EXIT {if(Spawned)Title->Destroy();};
        if(Spawned){Title->SetFlags(RF_Transient);Title->SetActorHiddenInGame(true);Title->SetActorTickEnabled(false);}
        const auto* Raider=Title->GetRaider();
        if(!Raider||Raider->GetStaticMesh().Get()!=&Mesh||Raider->GetMaterial(0)!=Material)
            {Error=TEXT("The actual authored title selected a fallback lead raider/material");return;}
        Details+=FString::Printf(TEXT(",\"titleSelectionVerified\":true,\"selectedTitleRaiderPath\":\"%s\",\"titleActorSource\":\"%s\",\"titleRaiderVisible\":%s,\"titlePresentationSeconds\":%s"),
            *Escape(Raider->GetStaticMesh()->GetPathName()),Spawned?TEXT("isolated-authored-actor"):TEXT("existing-world-actor"),
            Raider->IsVisible()?TEXT("true"):TEXT("false"),*Number(Title->GetPresentationSeconds()));
    }
    else if(Role==4)Details+=TEXT(",\"campaignCompletionVerified\":false,\"facilityUsageProof\":\"separate-native-completion-and-preview-probe-required\"");
}
#endif

void Inspect(const FExpectedAsset& Expected, UWorld& World)
{
    auto& State=*Audit;
    UClass* Required=Expected.Kind==EAuditKind::Mesh?UStaticMesh::StaticClass():Expected.Kind==EAuditKind::Texture?UTexture2D::StaticClass():Expected.Kind==EAuditKind::SoundWave?USoundWave::StaticClass():UMaterial::StaticClass();
    UObject* Asset=StaticLoadObject(Required,nullptr,Expected.Path);
    FString Error,Details;
#if defined(PAX_PUBLIC_AUDIT_CRUISERS_AND_RAID)
    const bool NewBatch=FString(Expected.Path).StartsWith(BatchRoot);
    int32 BatchChannel=0;
    const int32 BatchRole=NewBatch?FindBatchRole(Expected,BatchChannel):INDEX_NONE;
#endif
    if(!Asset||!Asset->IsA(Required))Error=TEXT("LoadObject failed or wrong cooked class");
    else
    {
        State.Loaded.Emplace(Asset);
        if(auto* Mesh=Cast<UStaticMesh>(Asset))
        {
#if defined(PAX_PUBLIC_AUDIT_CRUISERS_AND_RAID) && WITH_EDITOR
            if(NewBatch)FAssetCompilingManager::Get().FinishAllCompilation();
#endif
            ++State.Meshes;const FStaticMeshRenderData* Data=Mesh->GetRenderData();
            const int32 Lods=Mesh->GetNumLODs(),Slots=Mesh->GetStaticMaterials().Num();
            Details=FString::Printf(TEXT(",\"lods\":%d,\"materialSlots\":%d"),Lods,Slots);
            if(!Data||Lods<1||(Expected.Lods>0&&Lods!=Expected.Lods)||Data->LODResources.Num()!=Lods)Error=TEXT("Missing/incomplete cooked mesh LOD data");
            else for(const FStaticMeshLODResources& Lod:Data->LODResources)if(Lod.GetNumVertices()==0||Lod.GetNumTriangles()==0)Error=TEXT("Empty cooked mesh LOD");
            if(Slots<1)Error=TEXT("Cooked mesh has no material slots");
            for(int32 Slot=0;Slot<Slots;++Slot)
            {
                const auto* Material=Mesh->GetMaterial(Slot);
                if(!Material)Error=TEXT("Cooked mesh has a missing slot material");
                else if(Material->GetPathName().StartsWith(TEXT("/Game/PaxImport"))||Material->GetPathName().StartsWith(TEXT("/Game/PaxSolarStaging")))Error=TEXT("Cooked mesh still references an excluded staging material");
            }
            if (Error.IsEmpty()) { InspectColonyHull(World, *Mesh, Error, Details); }
#if defined(PAX_PUBLIC_AUDIT_CRUISERS_AND_RAID)
            if(NewBatch&&BatchRole!=INDEX_NONE)
            {
                State.BatchMeshMask|=1u<<BatchRole;
                if(Error.IsEmpty())InspectBatchMesh(World,*Mesh,BatchRole,Error,Details);
            }
#endif
        }
        else if(auto* Texture=Cast<UTexture2D>(Asset))
        {
#if WITH_EDITOR
            // Editor loads can expose the 32px async placeholder. Wait only for
            // this asset before enforcing the sealed full-size contract.
            UTexture* PendingTextures[]={Texture};
            FTextureCompilingManager::Get().FinishCompilation(PendingTextures);
#endif
            ++State.Textures;Details=FString::Printf(TEXT(",\"width\":%d,\"height\":%d"),Texture->GetSizeX(),Texture->GetSizeY());
            if(Texture->GetSizeX()!=Expected.Width||Texture->GetSizeY()!=Expected.Height)Error=TEXT("Cooked UI texture dimensions differ from source seal");
#if defined(PAX_PUBLIC_AUDIT_CRUISERS_AND_RAID)
            if(NewBatch&&BatchRole!=INDEX_NONE)
            {
                State.BatchTextureMask|=1u<<(BatchRole*3+BatchChannel);
                const TextureCompressionSettings Compression=BatchChannel==0?TC_Default:BatchChannel==1?TC_Normalmap:TC_Masks;
                const int32 Group=Texture->GetLODGroupForStreaming();
                Details+=FString::Printf(TEXT(",\"textureGroup\":%d,\"expectedTextureGroup\":\"Project01\",\"expectedPlatformSide\":%d,\"srgb\":%s,\"compression\":%d"),
                    Group,CruiserTextureSide,Texture->SRGB?TEXT("true"):TEXT("false"),int32(Texture->CompressionSettings));
                if(Group!=int32(TEXTUREGROUP_Project01)||Texture->SRGB!=(BatchChannel==0)||Texture->CompressionSettings!=Compression)
                    Error=TEXT("New batch PBR texture lost Project01, its color space or its compression contract");
                if(Expected.Width!=CruiserTextureSide||Expected.Height!=CruiserTextureSide)
                    Error=TEXT("Generated profile does not require the exact platform Project01 dimensions");
            }
#endif
        }
        else if(auto* Wave=Cast<USoundWave>(Asset))
        {
            ++State.Sounds;const double Duration=Wave->GetDuration(),Rate=Wave->GetSampleRateForCurrentPlatform();
            Details=FString::Printf(TEXT(",\"durationSeconds\":%s,\"channels\":%d,\"sampleRateHz\":%s,\"loadedPackage\":\"%s\",\"packageCookedFlag\":%s"),
                *Number(Duration),Wave->NumChannels,*Number(Rate),*Escape(Wave->GetOutermost()->GetName()),Wave->GetOutermost()->HasAnyPackageFlags(PKG_Cooked)?TEXT("true"):TEXT("false"));
            if(!FMath::IsFinite(Duration)||Duration<=0.||Duration>30.)Error=TEXT("SoundWave duration must be finite, positive and at most thirty seconds");
            else if(Wave->NumChannels!=1&&Wave->NumChannels!=2)Error=TEXT("SoundWave must be mono or stereo");
            else if(!FMath::IsFinite(Rate)||!FMath::IsNearlyEqual(Rate,48000.,.01))Error=TEXT("Actual platform SoundWave sample rate must be 48000Hz");
            else if(Wave->GetPathName()!=Expected.Path)Error=TEXT("Loaded SoundWave identity differs from sealed asset path");
        }
        else if(auto* Material=Cast<UMaterial>(Asset))
        {
            ++State.Materials;
#if WITH_EDITOR
            Material->EnsureIsComplete();
#endif
            const auto ShadingModels=Material->GetShadingModels();
            if(!ShadingModels.IsValid())Error=TEXT("Cooked material has no valid shading model");
            const FMaterialResource* Resource=Material->GetMaterialResource(GMaxRHIShaderPlatform);
            const FMaterialShaderMap* ShaderMap=Resource?Resource->GetGameThreadShaderMap():nullptr;
            // UE5.8's IsValidForRendering checks frozen content size only;
            // successful compilation must be a separate positive condition.
            const bool ShaderValid=ShaderMap&&ShaderMap->CompiledSuccessfully()&&ShaderMap->IsValidForRendering();
            if(!ShaderValid)Error=TEXT("Material has no valid own shader map; accepting a default-material fallback would hide a shader failure");
#if WITH_EDITOR
            if(Resource&&(!Resource->IsCompilationFinished()||!Resource->GetCompileErrors().IsEmpty()))
                Error=TEXT("Editor material compilation is incomplete or has actual compile errors");
#endif
            Details=FString::Printf(TEXT(",\"blendMode\":%d,\"shadingModel\":%d,\"ownShaderMapPresent\":%s,\"ownShaderMapValidForRendering\":%s,\"shaderCompilationSucceeded\":%s"),
                int32(Material->GetBlendMode()),ShadingModels.IsValid()?int32(ShadingModels.GetFirstShadingModel()):-1,
                ShaderMap?TEXT("true"):TEXT("false"),ShaderValid?TEXT("true"):TEXT("false"),
                ShaderMap&&ShaderMap->CompiledSuccessfully()?TEXT("true"):TEXT("false"));
#if defined(PAX_PUBLIC_AUDIT_CRUISERS_AND_RAID)
            if(NewBatch&&BatchRole!=INDEX_NONE)State.BatchMaterialMask|=1u<<BatchRole;
#endif
        }
    }
#if defined(PAX_PUBLIC_AUDIT_CRUISERS_AND_RAID)
    if(NewBatch)
    {
        if(BatchRole==INDEX_NONE)Error=TEXT("New batch profile contains an unknown role/path/type");
        else Details+=FString::Printf(TEXT(",\"batchRole\":\"%s\""),BatchMeshes[BatchRole].Stem);
        if(Asset&&(Asset->GetPathName()!=Expected.Path||Asset->GetClass()!=Required))
            Error=TEXT("New batch asset resolved to another identity or class");
        if(Asset&&FPlatformProperties::RequiresCookedData()&&!Asset->GetOutermost()->HasAnyPackageFlags(PKG_Cooked))
            Error=TEXT("New batch package is not marked cooked on a cooked-data platform");
    }
#endif
    if(!Error.IsEmpty()){++State.Failed;State.FailedPaths.Add(TEXT("\"")+Escape(Expected.Path)+TEXT("\""));}
    State.Rows.Add(FString::Printf(TEXT("{\"path\":\"%s\",\"kind\":\"%s\",\"loadedPath\":\"%s\",\"class\":\"%s\",\"valid\":%s,\"failure\":\"%s\"%s}"),
        Expected.Path,KindName(Expected.Kind),Asset?*Escape(Asset->GetPathName()):TEXT(""),Asset?*Escape(Asset->GetClass()->GetName()):TEXT(""),Error.IsEmpty()?TEXT("true"):TEXT("false"),*Escape(Error),*Details));
}
bool Tick(float)
{
    if(!Audit||Audit->bFinished)return false;
    auto& State=*Audit;
    const double Now=FPlatformTime::Seconds();
    // The editor's cold registry scan can finish before the first ticker call.
    // Startup and actual inspection therefore have independent bounded budgets.
    if(State.InspectionStarted==0.&&Now-State.Started>StartupTimeoutSeconds)
        return Finish(TEXT("World readiness exceeded the 240-second startup budget"));
    if(State.InspectionStarted>0.&&Now-State.InspectionStarted>InspectionTimeoutSeconds)
        return Finish(TEXT("Asset inspection exceeded its separate ninety-second budget"));
    UWorld* World=nullptr;
    if(GEngine)for(const FWorldContext& Context:GEngine->GetWorldContexts())
        if(Context.WorldType==EWorldType::Game&&Context.World()&&Context.World()->HasBegunPlay()){World=Context.World();break;}
    if(!World)return true;
    if(State.WorldReadyFrame==0){State.WorldReadyFrame=GFrameCounter;State.InspectionStarted=Now;return true;}
    if(GFrameCounter-State.WorldReadyFrame<2)return true;
    // Synchronous cooked loads, bounded batches. No simulation or presentation commands.
    for(int32 Batch=0;Batch<8&&State.Index<ExpectedCount;++Batch,++State.Index)Inspect(ExpectedAssets[State.Index], *World);
    return State.Index<ExpectedCount?true:Finish();
}
}
void StartPaxRuntimeAssetAudit()
{
    FString Output;
    if(!FParse::Value(FCommandLine::Get(),TEXT("PaxRuntimeAssetAudit="),Output)||Handle.IsValid())return;
    // The opt-in gate is above allocation, ticker registration and file access.
    if(Output.IsEmpty()||FPaths::IsRelative(Output)||FPaths::GetExtension(Output).ToLower()!=TEXT("json")||IFileManager::Get().FileExists(*Output))
    {UE_LOG(LogTemp,Error,TEXT("PaxRuntimeAssetAudit needs a new absolute JSON output path"));FPlatformMisc::RequestExitWithStatus(false,2);return;}
    Audit=MakeUnique<FAudit>();Audit->Output=Output;Audit->Started=FPlatformTime::Seconds();
    Audit->bNoExit=FParse::Param(FCommandLine::Get(),TEXT("PaxRuntimeAssetAuditNoExit"));
    if(FParse::Param(FCommandLine::Get(),TEXT("PaxBenchmark"))||FParse::Param(FCommandLine::Get(),TEXT("PaxCampaignBenchmark"))||FParse::Param(FCommandLine::Get(),TEXT("PaxCampaignResearchHome"))||FParse::Value(FCommandLine::Get(),TEXT("PaxLanTest="),Output))
    {Finish(TEXT("Asset audit must run separately from benchmark/LAN probes"));return;}
    Handle=FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateStatic(&Tick));
}
void StopPaxRuntimeAssetAudit()
{
    if(Handle.IsValid()){FTSTicker::GetCoreTicker().RemoveTicker(Handle);Handle.Reset();}
    Audit.Reset();
}

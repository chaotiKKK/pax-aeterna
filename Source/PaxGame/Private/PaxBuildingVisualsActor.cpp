#include "PaxBuildingVisualsActor.h"
#include "Components/SceneComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/PackageName.h"
#include "PaxCampaignSubsystem.h"
#include "PaxSystemDetail.h"
#include "PaxGalaxyMapActor.h"

namespace
{
    constexpr int32 PlanetaryFactoryHallId=2039;
    uint64 BatchId(int32 DefinitionId,int32 EmpireId) {return (uint64(uint32(DefinitionId))<<32)|uint32(EmpireId);}
    struct FSource {int32 PlanetId=0,DefinitionId=0,Level=0,EmpireId=0;EPaxResearchBuildingScope Scope=EPaxResearchBuildingScope::Planet;};

    UStaticMesh* LoadBuildingMesh(const FString& Path)
    {
        return !Path.IsEmpty()&&FPackageName::DoesPackageExist(FPackageName::ObjectPathToPackageName(Path))
            ? LoadObject<UStaticMesh>(nullptr,*Path) : nullptr;
    }

    bool IsUsableFacilityMesh(const UStaticMesh* Mesh,int32 DefinitionId)
    {
        if (!Mesh||Mesh->GetNumLODs()!=3||Mesh->GetStaticMaterials().Num()!=1||!Mesh->GetMaterial(0)) {return false;}
        const auto Bounds=Mesh->GetBounds();
        if (Bounds.Origin.ContainsNaN()||Bounds.BoxExtent.ContainsNaN()||Bounds.BoxExtent.GetMin()<=KINDA_SMALL_NUMBER) {return false;}
        const int32 TriangleLimits[]={DefinitionId==PlanetaryFactoryHallId?8000:3500,1200,400};
        for (int32 Lod=0;Lod<3;++Lod)
        {
            const int32 Triangles=Mesh->GetNumTriangles(Lod);
            if (Triangles<=0||Triangles>TriangleLimits[Lod]||Mesh->GetNumSections(Lod)!=1||Mesh->GetNumTexCoords(Lod)<1)
            {return false;}
        }
        return true;
    }

    FVector SurfaceNormal(int32 DefinitionId,int32 Ordinal)
    {
        const int32 Site=(((DefinitionId-2000)*5+Ordinal)*193)%1031;
        const double Z=1.-2.*(Site+.5)/1031.,Angle=Site*2.399963229728653;
        const double R=FMath::Sqrt(FMath::Max(0.,1.-Z*Z));
        return FVector(R*FMath::Cos(Angle),R*FMath::Sin(Angle),Z);
    }
    bool IsGasHarvester(int32 DefinitionId)
    {
        const auto* Definition=FPaxResearchCatalog::Building(DefinitionId);
        return Definition&&Definition->Key=="sb_bergbau_2";
    }
    int32 VisualAnchorPlanet(const UPaxCampaignSubsystem* Session,int32 SystemId,int32 DefinitionId,int32 LogicalPlanetId)
    {
        if (!IsGasHarvester(DefinitionId)) {return LogicalPlanetId;}
        int32 GasId=0;
        if (Session&&Session->HasActiveGame()) for (const auto& Planet:Session->GetCampaign()->GetState().Planets)
        {
            if (Planet.SystemId==SystemId&&Planet.TypeId==2&&!Planet.bDestroyed&&(GasId==0||Planet.Id<GasId)) {GasId=Planet.Id;}
        }
        // No substitute platform on the stellar orbit when its gas world is gone.
        return GasId;
    }
}
APaxBuildingVisualsActor::APaxBuildingVisualsActor()
{
    BuildingRoot=CreateDefaultSubobject<USceneComponent>(TEXT("Buildings"));
    BuildingRoot->SetMobility(EComponentMobility::Movable);SetRootComponent(BuildingRoot);
    PrimaryActorTick.bCanEverTick=true;PrimaryActorTick.bTickEvenWhenPaused=true;
}
void APaxBuildingVisualsActor::BindCampaign(UPaxCampaignSubsystem* InCampaign,APaxSystemDetailActor* InDetail,int32 InSystemId)
{
    if (Campaign==InCampaign&&Detail==InDetail&&SystemId==InSystemId) {return;}
    if (Campaign) {Campaign->OnCampaignChanged.RemoveAll(this);Campaign->OnCampaignReplaced.RemoveAll(this);}
    Campaign=InCampaign;Detail=InDetail;SystemId=InSystemId;LastSignature=0;LastSeconds=-1.;
    if (IsValid(Detail)) {SetActorTransform(Detail->GetActorTransform());}
    if (Campaign)
    {
        Campaign->OnCampaignChanged.AddUObject(this,&APaxBuildingVisualsActor::RefreshState);
        Campaign->OnCampaignReplaced.AddUObject(this,&APaxBuildingVisualsActor::HandleCampaignReplaced);
    }
    RefreshState();
}
void APaxBuildingVisualsActor::HandleCampaignReplaced() {LastSignature=0;LastSeconds=-1.;RefreshState();}
void APaxBuildingVisualsActor::ClearInstances()
{
    Records.Reset();Transforms.Reset();for (int32& Count:PlannedCounts) {Count=0;}
    for (const auto& Pair:Batches)
    {
        if (Pair.Value->GetInstanceCount()) {Pair.Value->ClearInstances();}
        if (Pair.Value->IsVisible()) {Pair.Value->SetVisibility(false);}
    }
    LastSeconds=-1.;
}
FString APaxBuildingVisualsActor::BuildingMeshPath(int32 DefinitionId)
{
    const auto* Definition=FPaxResearchCatalog::Building(DefinitionId);if (!Definition) {return {};}
    const TCHAR* Scope=Definition->Scope==EPaxResearchBuildingScope::Planet?TEXT("Planet"):Definition->Scope==EPaxResearchBuildingScope::Orbital?TEXT("Orbital"):TEXT("System");
    const FString Name=TEXT("SM_")+FString(UTF8_TO_TCHAR(Definition->Key.c_str()));
    return FString::Printf(TEXT("/Game/Pax/Buildings/%s/%s.%s"),Scope,*Name,*Name);
}
FString APaxBuildingVisualsActor::OptionalBuildingMeshPath(int32 DefinitionId)
{
    if (DefinitionId==PlanetaryFactoryHallId)
    {
        return TEXT("/Game/Pax/Meshy/CruisersAndRaid/SM_MeshyFacility_FactoryHall.SM_MeshyFacility_FactoryHall");
    }
    const TCHAR* Name=nullptr;
    switch (DefinitionId)
    {
    case 2106: Name=TEXT("SM_MeshyFacility_PlanetYard"); break;
    case 2030: Name=TEXT("SM_MeshyFacility_OrbitalYard"); break;
    case 2114: Name=TEXT("SM_MeshyFacility_GasSkimmer"); break;
    default: return {};
    }
    return FString::Printf(TEXT("/Game/Pax/Meshy/Facilities/%s.%s"),Name,Name);
}
UStaticMesh* APaxBuildingVisualsActor::ResolveMesh(int32 DefinitionId)
{
    if (const auto* Cached=MeshCache.Find(DefinitionId)) {return Cached->Get();}
    const FString Path=BuildingMeshPath(DefinitionId);
    UStaticMesh* Mesh=nullptr;
#if WITH_DEV_AUTOMATION_TESTS
    if (!bUseStockMeshesForTesting)
#endif
    {
        if (auto* Optional=LoadBuildingMesh(OptionalBuildingMeshPath(DefinitionId)); IsUsableFacilityMesh(Optional,DefinitionId))
        {
            Mesh=Optional;
        }
    }
    if (!Mesh) {Mesh=LoadBuildingMesh(Path);}
    if (!Mesh||Mesh->GetBounds().BoxExtent.GetMax()<=KINDA_SMALL_NUMBER)
    {
        if (!MissingAssets.Contains(DefinitionId)) {UE_LOG(LogTemp,Warning,TEXT("Pax buildings: completed definition %d has no admitted mesh %s; no replacement is rendered."),DefinitionId,*Path);}
        MissingAssets.Add(DefinitionId);return nullptr;
    }
    MissingAssets.Remove(DefinitionId);MeshCache.Add(DefinitionId,Mesh);return Mesh;
}
UInstancedStaticMeshComponent* APaxBuildingVisualsActor::FindOrCreateBatch(int32 DefinitionId,int32 EmpireId)
{
    const uint64 Key=BatchId(DefinitionId,EmpireId);if (const auto* Found=Batches.Find(Key)) {return Found->Get();}
    UStaticMesh* Mesh=ResolveMesh(DefinitionId);if (!Mesh) {return nullptr;}
    auto* Batch=NewObject<UInstancedStaticMeshComponent>(this);
    Batch->SetupAttachment(BuildingRoot);Batch->SetMobility(EComponentMobility::Movable);Batch->SetStaticMesh(Mesh);
    Batch->SetCollisionEnabled(ECollisionEnabled::NoCollision);Batch->SetGenerateOverlapEvents(false);Batch->SetCanEverAffectNavigation(false);Batch->SetCastShadow(false);
    const auto* Map=IsValid(Detail)?Cast<APaxGalaxyMapActor>(Detail->GetAttachParentActor()):nullptr;
    const bool LocalStar=Map&&Map->IsPhysicalSystemModel();Batch->SetLightingChannels(!LocalStar,false,LocalStar);
    // Preserve each recipe's real parent material, including Organic/Crystalline.
    for (int32 Index=0;Index<Mesh->GetStaticMaterials().Num();++Index)
    {
        UMaterialInterface* Parent=Mesh->GetMaterial(Index);if (!Parent) {continue;}
        auto* MID=UMaterialInstanceDynamic::Create(Parent,this);
        MID->SetVectorParameterValue(TEXT("AccentColor"),EmpireId==0?FLinearColor(.21f,.78f,1.f):FLinearColor(1.f,.42f,.16f));Batch->SetMaterial(Index,MID);
    }
    Batch->ComponentTags.Add(TEXT("Pax.CompletedBuilding"));Batch->RegisterComponent();Batches.Add(Key,Batch);return Batch;
}
void APaxBuildingVisualsActor::RefreshState()
{
    if (!Campaign||!Campaign->HasActiveGame()||!Campaign->IsNetworkSynchronized()||!Campaign->GetCampaign()->GetState().Setup.bExpandedCatalog)
    {if (!Records.IsEmpty()||PlannedCounts[0]+PlannedCounts[1]+PlannedCounts[2]) {ClearInstances();++StructureRevision;}LastSignature=0;return;}
    const auto& State=Campaign->GetCampaign()->GetState();uint64 Signature=1469598103934665603ull;
    auto Hash=[&Signature](uint64 Value){Signature^=Value;Signature*=1099511628211ull;};Hash(SystemId);
    TArray<FSource> Sources;TMap<uint64,FSource> SystemSources;
    for (const auto& Planet:State.Planets)
    {
        if (Planet.SystemId!=SystemId) {continue;}
        Hash(Planet.Id);Hash(Planet.OwnerEmpireId+1);Hash(Planet.bDestroyed);Hash(Planet.TypeId);
        if (Planet.bDestroyed||Planet.OwnerEmpireId<0) {continue;}
        for (const auto& Building:Planet.Buildings)
        {
            const auto* Definition=FPaxResearchCatalog::Building(Building.TypeId);if (!Definition||Building.Level<=0) {continue;}
            Hash(Building.TypeId);Hash(Building.Level);
            FSource Source{Planet.Id,Building.TypeId,FMath::Clamp(Building.Level,0,16),Planet.OwnerEmpireId,Definition->Scope};
            if (Source.Scope==EPaxResearchBuildingScope::System)
            {
                const uint64 Key=BatchId(Source.DefinitionId,Source.EmpireId);
                if (FSource* Existing=SystemSources.Find(Key)) {Existing->Level=FMath::Max(Existing->Level,Source.Level);}else {SystemSources.Add(Key,Source);}
            }
            else {Sources.Add(Source);}
        }
    }
    if (Signature==LastSignature)
    {
        bool Admitted=false;for (int32 Id:MissingAssets) {if (FPackageName::DoesPackageExist(FPackageName::ObjectPathToPackageName(BuildingMeshPath(Id)))) {Admitted=true;break;}}
        if (!Admitted) {return;}
    }
    for (const auto& Pair:SystemSources) {Sources.Add(Pair.Value);}
    TSet<int32> ActiveDefinitions;for (const auto& Source:Sources) {ActiveDefinitions.Add(Source.DefinitionId);}
    for (auto It=MissingAssets.CreateIterator();It;++It) {if (!ActiveDefinitions.Contains(*It)) {It.RemoveCurrent();}}
    Sources.Sort([](const FSource& A,const FSource& B){return A.DefinitionId!=B.DefinitionId?A.DefinitionId<B.DefinitionId:A.EmpireId!=B.EmpireId?A.EmpireId<B.EmpireId:A.PlanetId<B.PlanetId;});
    Records.Reset();for (int32& Count:PlannedCounts) {Count=0;}for (auto& Pair:Transforms) {Pair.Value.Reset();}
    for (const FSource& Source:Sources)
    {
        PlannedCounts[static_cast<int32>(Source.Scope)]+=Source.Level;
        FTransform SurfaceFrame;double SurfaceRadius=0.;
        const int32 AnchorPlanet=VisualAnchorPlanet(Campaign,SystemId,Source.DefinitionId,Source.PlanetId);
        if (!IsValid(Detail)||AnchorPlanet<=0||!Detail->GetPlanetSurfaceFrame(AnchorPlanet,SurfaceFrame,SurfaceRadius)) {continue;}
        auto* Batch=FindOrCreateBatch(Source.DefinitionId,Source.EmpireId);if (!Batch) {continue;}
        const auto* Definition=FPaxResearchCatalog::Building(Source.DefinitionId);
        double Diameter=Source.Scope==EPaxResearchBuildingScope::Planet?28.+Definition->Tier*3.:Source.Scope==EPaxResearchBuildingScope::Orbital?70.+Definition->Tier*8.:130.+Definition->Tier*12.;
        if (const auto* Map=Cast<APaxGalaxyMapActor>(Detail->GetAttachParentActor()); Map&&Map->IsPhysicalSystemModel())
        {
            if (Map->GetSystemViewMode()==EPaxSystemViewMode::PhysicalScale)
                Diameter=Diameter*.001/PaxPhysicalWorld::AuKm*Map->GetWorldUnitsPerAU();
            else
                Diameter*=Source.Scope==EPaxResearchBuildingScope::Planet?3.4:2.65;
        }
        const float Scale=static_cast<float>(Diameter/FMath::Max(1.,double(Batch->GetStaticMesh()->GetBounds().BoxExtent.GetMax()*2.)));
        const uint64 Key=BatchId(Source.DefinitionId,Source.EmpireId);auto& Poses=Transforms.FindOrAdd(Key);
        for (int32 Ordinal=0;Ordinal<Source.Level;++Ordinal)
        {Records.Add({Source.PlanetId,Source.DefinitionId,Ordinal,Source.EmpireId,Poses.Num(),Source.Scope,Key,Scale});Poses.Add(FTransform::Identity);}
    }
    for (const auto& Pair:Batches)
    {
        const auto* Poses=Transforms.Find(Pair.Key);const int32 Desired=Poses?Poses->Num():0,Existing=Pair.Value->GetInstanceCount();
        if (Desired>Existing) {TArray<FTransform> Extra;Extra.Init(FTransform::Identity,Desired-Existing);Pair.Value->AddInstances(Extra,false,false,false);}
        else if (Desired<Existing) {TArray<int32> Removed;for (int32 Index=Existing-1;Index>=Desired;--Index) {Removed.Add(Index);}Pair.Value->RemoveInstances(Removed,true);}
        if (Pair.Value->IsVisible()!=(Desired>0)) {Pair.Value->SetVisibility(Desired>0);}
    }
    LastSignature=Signature;++StructureRevision;LastSeconds=-1.;RefreshAnimation();
}
void APaxBuildingVisualsActor::RefreshAnimation()
{
    if (!IsValid(Detail)||!Campaign||!Campaign->HasActiveGame()||IsHidden()) {return;}
    Detail->RefreshAnimation();const double Seconds=Detail->GetAnimationSeconds();const FTransform DetailTransform=Detail->GetActorTransform();
    if (FMath::IsNearlyEqual(Seconds,LastSeconds,1.e-10)&&DetailTransform.Equals(LastDetailTransform,.0001)) {return;}
    LastSeconds=Seconds;LastDetailTransform=DetailTransform;const double MapScale=DetailTransform.GetScale3D().GetMax();
    const auto* Map=Cast<APaxGalaxyMapActor>(Detail->GetAttachParentActor());
    const bool Physical=Map&&Map->IsPhysicalSystemModel();
    const bool Strict=Physical&&Map->GetSystemViewMode()==EPaxSystemViewMode::PhysicalScale;
    const double KmToWorld=Strict?Map->GetWorldUnitsPerAU()/PaxPhysicalWorld::AuKm*MapScale:1.;
    for (const auto& Record:Records)
    {
        FTransform Surface;double PlanetRadius=0.;
        const int32 AnchorPlanet=VisualAnchorPlanet(Campaign,SystemId,Record.DefinitionId,Record.PlanetId);
        if (AnchorPlanet<=0||!Detail->GetPlanetSurfaceFrame(AnchorPlanet,Surface,PlanetRadius)) {continue;}
        FVector Position;FQuat Rotation;const double Seed=(Record.DefinitionId-2000)*2.399963229728653+Record.Ordinal*.91+Record.OwnerEmpireId*1.31;
        const auto* Planet=Campaign->GetCampaign()->FindPlanet(AnchorPlanet);
        const bool GasHabitat=Physical&&Planet&&Planet->TypeId==2&&Record.Scope==EPaxResearchBuildingScope::Planet;
        if (Record.Scope==EPaxResearchBuildingScope::Planet&&!GasHabitat)
        {
            const FVector Normal=SurfaceNormal(Record.DefinitionId,Record.Ordinal);
            Position=Surface.GetLocation()+Surface.GetRotation().RotateVector(Normal)*(PlanetRadius+(Strict?.001*KmToWorld:.6*MapScale));
            Rotation=Surface.GetRotation()*FQuat::FindBetweenNormals(FVector::UpVector,Normal)*FQuat(FVector::UpVector,Seed);
        }
        else if (Record.Scope==EPaxResearchBuildingScope::Orbital||GasHabitat)
        {
            const double StarGap=FVector::Dist(Surface.GetLocation(),DetailTransform.GetLocation())-(Physical?Map->GetSystemStarRadius():990.*MapScale);
            const double Altitude=Strict?(GasHabitat?3000.:1000.)*KmToWorld:(90.+Record.DefinitionId%4*18.)*MapScale;
            const double Radius=FMath::Max(PlanetRadius+(Strict?100.*KmToWorld:40.*MapScale),FMath::Min(PlanetRadius+Altitude,StarGap));
            const double Angle=Seed+Seconds*(.018+(Record.DefinitionId%5)*.002);
            Position=Surface.GetLocation()+DetailTransform.GetRotation().RotateVector(FVector(FMath::Cos(Angle)*Radius,FMath::Sin(Angle)*Radius,FMath::Sin(Angle*2.+Seed)*(Strict?100.*KmToWorld:45.*MapScale)));
            Rotation=DetailTransform.GetRotation()*FRotator(8.,FMath::RadiansToDegrees(Angle)+Seconds*1.2,0.).Quaternion();
        }
        else if (IsGasHarvester(Record.DefinitionId))
        {
            // A real completed system skimmer floats above the actual gas world.
            // Its logical source, scope, ownership, costs and economy stay intact.
            const double Angle=Seed+Seconds*.018;
            const double Latitude=.58+.035*FMath::Sin(Angle*.7);
            const double Radius=PlanetRadius+(95.+Record.Ordinal%3*12.)*(Strict?KmToWorld:MapScale);
            const double Equator=FMath::Sqrt(1.-Latitude*Latitude);
            Position=Surface.GetLocation()+DetailTransform.GetRotation().RotateVector(
                FVector(FMath::Cos(Angle)*Equator,FMath::Sin(Angle)*Equator,Latitude)*Radius);
            Rotation=DetailTransform.GetRotation()*FRotator(8.,FMath::RadiansToDegrees(Angle)+90.,0.).Quaternion();
        }
        else
        {
            const double Radius=Physical?Map->GetSystemViewRadius()/MapScale*.92:6200.+Record.DefinitionId%7*65.+Record.Ordinal*45.,Angle=Seed+Seconds*.0025;
            Position=DetailTransform.TransformPosition(FVector(FMath::Cos(Angle)*Radius,FMath::Sin(Angle)*Radius,Physical?Radius*.015:320.+Record.DefinitionId%3*100.));
            Rotation=DetailTransform.GetRotation()*FRotator(7.,Seed*30.+Seconds*1.6,0.).Quaternion();
        }
        auto* Poses=Transforms.Find(Record.BatchKey);if (Poses&&Poses->IsValidIndex(Record.InstanceIndex)) {(*Poses)[Record.InstanceIndex]=FTransform(Rotation,Position,FVector(Record.MeshScale*MapScale));}
    }
    for (const auto& Pair:Transforms)
    {const auto* Batch=Batches.Find(Pair.Key);if (Batch&&!Pair.Value.IsEmpty()) {Batch->Get()->BatchUpdateInstancesTransforms(0,Pair.Value,true,true,true);}}
}
int32 APaxBuildingVisualsActor::GetPlannedCount(EPaxResearchBuildingScope Scope) const
{const int32 Index=static_cast<int32>(Scope);return Index>=0&&Index<3?PlannedCounts[Index]:0;}
int32 APaxBuildingVisualsActor::GetRenderedCount(EPaxResearchBuildingScope Scope) const
{
    if (IsHidden()||!IsValid(Detail)||Detail->IsHidden()) {return 0;}
    int32 Count=0;for (const auto& Record:Records)
    {const auto* Batch=Batches.Find(Record.BatchKey);if (Record.Scope==Scope&&Batch&&Batch->Get()->IsVisible()&&Record.InstanceIndex<Batch->Get()->GetInstanceCount()) {++Count;}}return Count;
}
bool APaxBuildingVisualsActor::GetBuildingWorldTransform(int32 PlanetId,int32 DefinitionId,int32 Ordinal,FTransform& Out) const
{
    for (const auto& Record:Records)
    {if (Record.PlanetId!=PlanetId||Record.DefinitionId!=DefinitionId||Record.Ordinal!=Ordinal) {continue;}const auto* Batch=Batches.Find(Record.BatchKey);return Batch&&Batch->Get()->GetInstanceTransform(Record.InstanceIndex,Out,true);}return false;
}
void APaxBuildingVisualsActor::Tick(float DeltaSeconds) {Super::Tick(DeltaSeconds);if (!IsHidden()) {RefreshAnimation();}}
void APaxBuildingVisualsActor::EndPlay(const EEndPlayReason::Type Reason)
{if (Campaign) {Campaign->OnCampaignChanged.RemoveAll(this);Campaign->OnCampaignReplaced.RemoveAll(this);}ClearInstances();Super::EndPlay(Reason);}

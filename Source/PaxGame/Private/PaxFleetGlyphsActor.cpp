#include "PaxFleetGlyphsActor.h"
#include "PaxCampaignSubsystem.h"
#include "PaxCampaignFlightHeight.h"
#include "PaxGalaxyMapActor.h"
#include "PaxMapPresentation.h"
#include "PaxMaterialLibrary.h"
#include "Camera/CameraComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/TextRenderComponent.h"
#include "Engine/GameViewportClient.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "UnrealClient.h"
#include "UObject/ConstructorHelpers.h"
#include <algorithm>

namespace
{
FColor FleetColor(const UPaxCampaignSubsystem& Campaign, int32 Owner)
{
    const int32 Viewer = Campaign.GetPlayerEmpireId();
    const auto Tint = PaxMapPresentation::ColorFor(PaxMapPresentation::Relation(Owner, Viewer,
        Campaign.GetCampaign()->IsHostile(Viewer, Owner)));
    return FColor(Tint.Red, Tint.Green, Tint.Blue);
}
}

APaxFleetGlyphsActor::APaxFleetGlyphsActor()
{
    GlyphRoot=CreateDefaultSubobject<USceneComponent>(TEXT("FleetGlyphs"));
    GlyphRoot->SetMobility(EComponentMobility::Movable);SetRootComponent(GlyphRoot);
    PrimaryActorTick.bCanEverTick=true;PrimaryActorTick.bTickEvenWhenPaused=true;
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Cube(TEXT("/Engine/BasicShapes/Cube.Cube"));
    if (Cube.Succeeded()) {BadgeMesh=Cube.Object;}
    Tags.Add(TEXT("Pax.FleetGlyphs"));
}
void APaxFleetGlyphsActor::BindCampaign(UPaxCampaignSubsystem* InCampaign,APaxGalaxyMapActor* InMap)
{
    if (Campaign) {Campaign->OnCampaignChanged.RemoveAll(this);Campaign->OnCampaignReplaced.RemoveAll(this);}
    Campaign=InCampaign;Map=InMap;LastSignature=0;LastSeconds=-1.;bPresentationDirty=true;SelectedShips.Reset();
    if (Campaign)
    {
        Campaign->OnCampaignChanged.AddUObject(this,&APaxFleetGlyphsActor::RefreshState);
        Campaign->OnCampaignReplaced.AddUObject(this,&APaxFleetGlyphsActor::HandleCampaignReplaced);
    }
    RefreshState();
}
void APaxFleetGlyphsActor::HandleCampaignReplaced() {LastSignature=0;bPresentationDirty=true;SelectedShips.Reset();RefreshState();}
void APaxFleetGlyphsActor::SetOverviewVisible(bool bVisible)
{
    if (bOverviewRequested!=bVisible) {bOverviewRequested=bVisible;bPresentationDirty=true;}
    UpdatePresentation();
}
void APaxFleetGlyphsActor::SetSystemVisible(bool bVisible)
{
    if (bSystemRequested!=bVisible) {bSystemRequested=bVisible;bPresentationDirty=true;}
    UpdatePresentation();
}
void APaxFleetGlyphsActor::SetSelectedShips(const TArray<int32>& ShipIds)
{
    SelectedShips.Reset();
    for (int32 Id:ShipIds) {SelectedShips.Add(Id);}
    bPresentationDirty=true;
    UpdatePresentation();
}
bool APaxFleetGlyphsActor::CanShowOverview() const
{
    return bOverviewRequested&&!IsHidden()&&Campaign&&Campaign->HasActiveGame()&&Campaign->IsNetworkSynchronized()
        &&IsValid(Map)&&!Map->IsHidden()&&Map->GetFocusedSystemId()<=0;
}
bool APaxFleetGlyphsActor::CanShowSystem() const
{
    return bSystemRequested&&!IsHidden()&&Campaign&&Campaign->HasActiveGame()&&Campaign->IsNetworkSynchronized()
        &&Campaign->GetCampaign()->GetState().Setup.bExpandedCatalog
        &&IsValid(Map)&&!Map->IsHidden()&&Map->GetFocusedSystemId()>0;
}
bool APaxFleetGlyphsActor::CanShowAny() const {return CanShowOverview()||CanShowSystem();}
void APaxFleetGlyphsActor::EnsurePool(int32 Count)
{
    if (!BadgeMesh) {return;}
    if (Count>0 && !BadgeFill)
    {
        BadgeFill=UPaxMaterialLibrary::CreateStarInstance(this,FLinearColor(.004f,.012f,.022f),1.f);
        SelectedFill=UPaxMaterialLibrary::CreateStarInstance(this,FLinearColor(.10f,.48f,.74f),1.5f);
    }
    while (Markers.Num()<Count)
    {
        auto* Marker=NewObject<UStaticMeshComponent>(this);
        Marker->SetupAttachment(GlyphRoot);Marker->SetMobility(EComponentMobility::Movable);Marker->SetStaticMesh(BadgeMesh);
        Marker->SetMaterial(0,BadgeFill);
        Marker->SetCollisionEnabled(ECollisionEnabled::NoCollision);Marker->SetCollisionResponseToAllChannels(ECR_Ignore);
        Marker->SetCollisionResponseToChannel(ECC_Visibility,ECR_Block);Marker->SetGenerateOverlapEvents(false);
        Marker->SetCanEverAffectNavigation(false);Marker->SetCastShadow(false);Marker->SetVisibility(false);
        Marker->ComponentTags.Add(TEXT("Pax.FleetGlyph"));Marker->RegisterComponent();Markers.Add(Marker);
        auto* Label=NewObject<UTextRenderComponent>(this);
        Label->SetupAttachment(GlyphRoot);Label->SetMobility(EComponentMobility::Movable);
        Label->SetCollisionEnabled(ECollisionEnabled::NoCollision);Label->SetCastShadow(false);
        Label->SetHorizontalAlignment(EHTA_Left);Label->SetTextRenderColor(FColor(233,226,207));
        Label->SetVisibility(false);Label->RegisterComponent();Labels.Add(Label);
    }
    // New owner batches are structural pool growth, never per-frame recreation.
    for (const auto& Record:Records)
    {
        if (Edges.Contains(Record.EmpireId)) {continue;}
        auto* Batch=NewObject<UInstancedStaticMeshComponent>(this);Batch->SetupAttachment(GlyphRoot);Batch->SetMobility(EComponentMobility::Movable);
        Batch->SetStaticMesh(BadgeMesh);Batch->SetCollisionEnabled(ECollisionEnabled::NoCollision);Batch->SetGenerateOverlapEvents(false);
        Batch->SetCastShadow(false);Batch->SetCanEverAffectNavigation(false);
        Batch->SetMaterial(0,UPaxMaterialLibrary::CreateStarInstance(this,FLinearColor::FromSRGBColor(FleetColor(*Campaign,Record.EmpireId)),bLastSystemPresentation?5.5f:1.7f));
        Batch->RegisterComponent();Edges.Add(Record.EmpireId,Batch);EdgePoses.FindOrAdd(Record.EmpireId).Reserve(64);
    }
}
void APaxFleetGlyphsActor::RefreshState()
{
    ShipIndices.Reset();
    if (!Campaign||!Campaign->HasActiveGame()||!IsValid(Map))
    {Records.Reset();HitLookup.Reset();bPresentationDirty=true;UpdatePresentation();return;}
    const auto* Domain=Campaign->GetCampaign();const auto& State=Domain->GetState();
    for (int32 Index=0;Index<static_cast<int32>(State.Ships.size());++Index) {ShipIndices.Add(State.Ships[Index].Id,Index);}
    TArray<FPaxFleetGlyphRecord> Desired;TMap<FString,int32> Cohorts;
    TSet<int32> GroupedShips;
    for (const auto& Fleet:State.Fleets)
    {
        if (Fleet.Number<1||Fleet.Number>9) {continue;}
        int32 Total=0;TArray<int32> CohortIndices;
        for (int32 ShipId:Fleet.ShipIds)
        {
            const int32* Index=ShipIndices.Find(ShipId);if (!Index) {continue;}
            const auto& Ship=State.Ships[*Index];
            if (Ship.Hull<=0||Ship.OwnerEmpireId!=Fleet.OwnerEmpireId||!Map->GetStarSystemIds().Contains(Ship.SystemId)) {continue;}
            ++Total;const int32 Destination=Ship.TransitTicks>0?Ship.DestinationSystemId:0;
            const FString Key=FString::Printf(TEXT("%d:%d:%d:%d"),Fleet.OwnerEmpireId,Fleet.Number,Ship.SystemId,Destination);
            int32 RecordIndex=INDEX_NONE;
            if (const int32* Found=Cohorts.Find(Key)) {RecordIndex=*Found;}
            else
            {
                RecordIndex=Desired.Num();FPaxFleetGlyphRecord Record;
                Record.EmpireId=Fleet.OwnerEmpireId;Record.Number=Fleet.Number;Record.SystemId=Ship.SystemId;Record.DestinationSystemId=Destination;
                Desired.Add(MoveTemp(Record));Cohorts.Add(Key,RecordIndex);CohortIndices.Add(RecordIndex);
            }
            Desired[RecordIndex].ShipIds.AddUnique(ShipId);
            GroupedShips.Add(ShipId);
        }
        for (int32 Index:CohortIndices) {Desired[Index].TotalAlive=Total;}
    }
    // Individual contacts represent ships before the player creates groups.
    // Only expose the local empire's loose ships through the overview layer.
    for (const auto& Ship : State.Ships)
    {
        if (State.Setup.ResearchPacingVersion!=1 || Ship.Hull<=0 || Ship.OwnerEmpireId!=Campaign->GetPlayerEmpireId()
            || GroupedShips.Contains(Ship.Id) || !Map->GetStarSystemIds().Contains(Ship.SystemId)) {continue;}
        FPaxFleetGlyphRecord Record;
        Record.EmpireId=Ship.OwnerEmpireId;
        Record.SystemId=Ship.SystemId;
        Record.DestinationSystemId=Ship.TransitTicks ? Ship.DestinationSystemId : 0;
        Record.TotalAlive=1;
        Record.ShipIds.Add(Ship.Id);
        Desired.Add(MoveTemp(Record));
    }
    Desired.Sort([](const FPaxFleetGlyphRecord& A,const FPaxFleetGlyphRecord& B)
    {
        if (A.EmpireId!=B.EmpireId) {return A.EmpireId<B.EmpireId;}
        if (A.Number!=B.Number) {return A.Number<B.Number;}
        if (A.SystemId!=B.SystemId) {return A.SystemId<B.SystemId;}
        if (A.DestinationSystemId!=B.DestinationSystemId) {return A.DestinationSystemId<B.DestinationSystemId;}
        return A.ShipIds[0]<B.ShipIds[0];
    });
    uint64 Signature=1469598103934665603ull;
    auto Add=[&Signature](uint64 Value){Signature^=Value;Signature*=1099511628211ull;};Add(Campaign->GetPlayerEmpireId());
    for (auto& Record:Desired)
    {
        Record.ShipIds.Sort();Add(Record.EmpireId);Add(Record.Number);Add(Record.SystemId);Add(Record.DestinationSystemId);Add(Record.TotalAlive);
        Add(Domain->IsHostile(Campaign->GetPlayerEmpireId(),Record.EmpireId));
        for (int32 Id:Record.ShipIds)
        {
            Add(Id);
            const auto* Ship=Domain->FindShip(Id);Add(Ship?Ship->BattleId:0);
        }
    }
    if (Signature!=LastSignature)
    {
        Records=MoveTemp(Desired);LastSignature=Signature;EnsurePool(Records.Num());HitLookup.Reset();
        for (const auto& Pair : Edges)
            if (auto* Material = Cast<UMaterialInstanceDynamic>(Pair.Value->GetMaterial(0)))
                Material->SetVectorParameterValue(TEXT("Color"), FLinearColor::FromSRGBColor(FleetColor(*Campaign, Pair.Key)));
        for (int32 Index=0;Index<Records.Num()&&Markers.IsValidIndex(Index);++Index)
        {
            HitLookup.Add(TWeakObjectPtr<UPrimitiveComponent>(Markers[Index].Get()),Index);
            const auto& Record=Records[Index];
            const FString Count=Record.ShipIds.Num()==Record.TotalAlive?FString::FromInt(Record.TotalAlive):FString::Printf(TEXT("%d/%d"),Record.ShipIds.Num(),Record.TotalAlive);
            Labels[Index]->SetText(FText::FromString(FString::Printf(TEXT("%d · %s"),Record.Number,*Count)));
        }
        bPresentationDirty=true;
    }
    UpdatePresentation();
}
bool APaxFleetGlyphsActor::CohortContainsLiveShip(const FPaxFleetGlyphRecord& Record,int32 ShipId) const
{
    if (!Campaign||!Record.ShipIds.Contains(ShipId)) {return false;}
    if (Record.Number>0)
    {
        const auto* Fleet=Campaign->GetCampaign()->GetFleet(Record.EmpireId,Record.Number);
        if (!Fleet||std::find(Fleet->ShipIds.begin(),Fleet->ShipIds.end(),ShipId)==Fleet->ShipIds.end()) {return false;}
    }
    else if (CanShowSystem()) {return false;}
    const auto* Ship=Campaign->GetCampaign()->FindShip(ShipId);
    return Ship&&Ship->Hull>0&&Ship->OwnerEmpireId==Record.EmpireId&&Ship->SystemId==Record.SystemId
        &&(Ship->TransitTicks>0?Ship->DestinationSystemId:0)==Record.DestinationSystemId
        &&(!CanShowSystem()||(Ship->SystemId==Map->GetFocusedSystemId()&&Ship->TransitTicks==0&&Ship->BattleId==0));
}
void APaxFleetGlyphsActor::UpdatePresentation()
{
    const bool SystemMode=CanShowSystem();
    const bool Show=CanShowOverview()||SystemMode;
    if (!Show)
    {
        for (int32 Index=0;Index<Markers.Num();++Index)
        {
            if (Markers[Index]->IsVisible()) {Markers[Index]->SetVisibility(false);}
            if (Markers[Index]->GetCollisionEnabled()!=ECollisionEnabled::NoCollision) {Markers[Index]->SetCollisionEnabled(ECollisionEnabled::NoCollision);}
            if (Labels[Index]->IsVisible()) {Labels[Index]->SetVisibility(false);}
        }
        for (const auto& Pair:Edges) {if (Pair.Value->IsVisible()) {Pair.Value->SetVisibility(false);}}
        bLastVisible=false;return;
    }
    const auto* Domain=Campaign->GetCampaign();const auto& State=Domain->GetState();
    const double Fraction=FMath::Clamp(Campaign->GetClockRemainder()/FPaxCampaign::TickSeconds,0.,.999999);
    const double Seconds=State.Tick*FPaxCampaign::TickSeconds+Campaign->GetClockRemainder();
    const APlayerController* PC=GetWorld()?GetWorld()->GetFirstPlayerController():nullptr;
    const AActor* View=PC?PC->GetViewTarget():nullptr;
    const UCameraComponent* Camera=View?View->FindComponentByClass<UCameraComponent>():nullptr;
    int32 ViewWidth=1920;
    if (GetWorld()&&GetWorld()->GetGameViewport()&&GetWorld()->GetGameViewport()->Viewport)
    {ViewWidth=FMath::Max(1,GetWorld()->GetGameViewport()->Viewport->GetSizeXY().X);}
    const FTransform CameraTransform=Camera?Camera->GetComponentTransform():FTransform::Identity;
    const float Fov=Camera?Camera->FieldOfView:90.f;
    const FTransform MapTransform=Map->GetActorTransform();
    const int32 FocusedSystem=Map->GetFocusedSystemId();
    if (!bPresentationDirty&&bLastVisible&&FMath::IsNearlyEqual(Seconds,LastSeconds,1.e-10)
        &&CameraTransform.Equals(LastCameraTransform,.0001)&&MapTransform.Equals(LastMapTransform,.0001)&&Fov==LastFov&&ViewWidth==LastViewWidth
        &&SystemMode==bLastSystemPresentation&&FocusedSystem==LastFocusedSystemId&&LastProjectionRevision==Map->GetProjectionRevision()) {return;}
    if (bLastSystemPresentation!=SystemMode)
    {
        for (const auto& Pair:Edges)
            if (auto* Material=Cast<UMaterialInstanceDynamic>(Pair.Value->GetMaterial(0)))
                Material->SetScalarParameterValue(TEXT("Intensity"),SystemMode?5.5f:1.7f);
    }
    bPresentationDirty=false;bLastVisible=true;LastSeconds=Seconds;LastCameraTransform=CameraTransform;
    LastMapTransform=MapTransform;LastFov=Fov;LastViewWidth=ViewWidth;LastFocusedSystemId=FocusedSystem;bLastSystemPresentation=SystemMode;
    LastProjectionRevision=Map->GetProjectionRevision();
    const FQuat Facing=Camera?FRotationMatrix::MakeFromXZ(-Camera->GetForwardVector(),Camera->GetUpVector()).ToQuat()
        :FRotationMatrix::MakeFromXZ(FVector::UpVector,FVector::ForwardVector).ToQuat();
    const FVector Right=Facing.RotateVector(FVector(0,-1,0)),Up=Facing.RotateVector(FVector::UpVector);
    for (auto& Pair:EdgePoses) {Pair.Value.Reset();}
    int32 PreviousSystem=0, PreviousDestination=0, ContactIndex=0;
    for (int32 Index=0;Index<Markers.Num();++Index)
    {
        bool Visible=Records.IsValidIndex(Index);FVector Center=FVector::ZeroVector;int32 Living=0;
        double TransitProgress=0.;
        if (Visible)
        {
            const auto& Record=Records[Index];
            if (SystemMode&&(Record.Number==0||Record.SystemId!=FocusedSystem||Record.DestinationSystemId!=0)) {Visible=false;}
            if (Visible)
            {
            for (int32 ShipId:Record.ShipIds)
            {
                const int32* CachedIndex=ShipIndices.Find(ShipId);if (!CachedIndex||*CachedIndex>=static_cast<int32>(State.Ships.size())) {continue;}
                const auto& Ship=State.Ships[*CachedIndex];if (Ship.Id!=ShipId||Ship.Hull<=0||Ship.OwnerEmpireId!=Record.EmpireId) {continue;}
                if (Ship.SystemId!=Record.SystemId||(Ship.TransitTicks>0?Ship.DestinationSystemId:0)!=Record.DestinationSystemId
                    ||(SystemMode&&(Ship.TransitTicks>0||Ship.BattleId>0))) {continue;}
                const auto Local=Domain->GetShipLocalPosition(Ship.Id,Fraction);
                FVector Position=Map->FindStarPositionById(Ship.SystemId);
                if (Ship.TransitTicks>0&&Ship.TransitTotalTicks>0&&Map->GetStarSystemIds().Contains(Ship.DestinationSystemId))
                {
                    const double Progress=FMath::Clamp((Ship.TransitTotalTicks-Ship.TransitTicks+Fraction)/Ship.TransitTotalTicks,0.,1.);
                    Position=FMath::Lerp(Position,Map->FindStarPositionById(Ship.DestinationSystemId),Progress);
                    TransitProgress+=Progress;
                }
                if(SystemMode&&Map->IsPhysicalSystemModel())Center+=Map->GetShipDisplayPosition(Ship.Id,Fraction);
                else
                {
                    const double Height=SystemMode?PaxCampaignFlightHeight::ForExpanded(Local.X,Local.Y):1600.;
                    Center+=Position+MapTransform.TransformVector(Record.Number==0?FVector(0.,0.,Height):FVector(Local.X,Local.Y,Height));
                }
                ++Living;
            }
            }
            Visible=Living>0;
            if (Visible)
            {
                Center/=Living;
                if(SystemMode&&Map->IsPhysicalSystemModel()&&Map->GetSystemViewMode()==EPaxSystemViewMode::TacticalOverview)
                {
                    int32 OrbitPlanet=0;bool SameOrbit=true;
                    for(int32 ShipId:Record.ShipIds)
                    {
                        const auto* Ship=Domain->FindShip(ShipId);
                        if(!Ship||!Ship->bNavigationArrived||Ship->NavigationPlanetId<=0){SameOrbit=false;break;}
                        if(!OrbitPlanet)OrbitPlanet=Ship->NavigationPlanetId;else if(OrbitPlanet!=Ship->NavigationPlanetId){SameOrbit=false;break;}
                    }
                    FVector PlanetCenter;
                    if(SameOrbit&&OrbitPlanet>0&&Map->GetPlanetPosition(OrbitPlanet,PlanetCenter))
                    {
                        const FVector Direction=MapTransform.InverseTransformVector(Center-PlanetCenter);
                        const FVector Outside=Map->GetSchematicPlanetOrbitPosition(OrbitPlanet,Direction);
                        if(FVector::DistSquared(Center,PlanetCenter)<FVector::DistSquared(Outside,PlanetCenter))Center=Outside;
                    }
                }
                if (SystemMode&&!Map->IsPhysicalSystemModel())
                {
                    const FVector Star=Map->FindStarPositionById(FocusedSystem);
                    FVector LocalMean=MapTransform.InverseTransformVector(Center-Star);
                    LocalMean.Z=FMath::Max(LocalMean.Z,PaxCampaignFlightHeight::ForExpanded(LocalMean.X,LocalMean.Y));
                    Center=Star+MapTransform.TransformVector(LocalMean);
                }
            }
        }
        double UnitsPerPixel=32.;
        if (Visible&&Camera)
        {
            const double Depth=FVector::DotProduct(Center-Camera->GetComponentLocation(),Camera->GetForwardVector());Visible=Depth>0.;
            UnitsPerPixel=2.*FMath::Max(1.,Depth)*FMath::Tan(FMath::DegreesToRadians(Fov*.5))/ViewWidth;
        }
        if (Markers[Index]->IsVisible()!=Visible) {Markers[Index]->SetVisibility(Visible);Labels[Index]->SetVisibility(Visible);}
        const bool Pickable=Visible&&(Records[Index].EmpireId==Campaign->GetPlayerEmpireId()||Domain->IsHostile(Campaign->GetPlayerEmpireId(),Records[Index].EmpireId));
        const auto Collision=Pickable?ECollisionEnabled::QueryOnly:ECollisionEnabled::NoCollision;
        if (Markers[Index]->GetCollisionEnabled()!=Collision) {Markers[Index]->SetCollisionEnabled(Collision);}
        if (!Visible) {continue;}
        // Overview keeps its historical 24px square-side/clamp convention.
        // System targets use a true 24px tip-to-tip diamond, including close inspection.
        const auto& Record=Records[Index];
        const bool IsContact=Record.Number==0;
        const bool IsSelected=Record.EmpireId==Campaign->GetPlayerEmpireId()
            &&Record.ShipIds.ContainsByPredicate([this](int32 Id){return SelectedShips.Contains(Id);});
        auto* Fill=IsSelected?SelectedFill.Get():BadgeFill.Get();
        if (Markers[Index]->GetMaterial(0)!=Fill) {Markers[Index]->SetMaterial(0,Fill);}
        const bool RenderFill=!IsContact;
        if (Markers[Index]->bRenderInMainPass!=RenderFill) {Markers[Index]->SetRenderInMainPass(RenderFill);}
        const FColor LabelColor=IsSelected?FColor(226,249,255):FleetColor(*Campaign,Record.EmpireId);
        if (Labels[Index]->TextRenderColor!=LabelColor) {Labels[Index]->SetTextRenderColor(LabelColor);}
        if (IsContact)
        {
            if (Record.SystemId!=PreviousSystem || Record.DestinationSystemId!=PreviousDestination) {ContactIndex=0;}
            PreviousSystem=Record.SystemId;
            PreviousDestination=Record.DestinationSystemId;
            // Keep stars, ships and other contacts separately targetable at overview scale.
            Center+=Right*UnitsPerPixel*(26.+ (ContactIndex%4)*44.)
                -Up*UnitsPerPixel*(33.+ (ContactIndex/4)*27.);
            ++ContactIndex;
        }
        const double Size=SystemMode?FMath::Max(1.,UnitsPerPixel*24./FMath::Sqrt(2.)):FMath::Clamp(UnitsPerPixel*(IsContact?18.:24.),180.,6400.);
        const double Stroke=FMath::Max(1.,UnitsPerPixel*(IsSelected?2.:1.35));
        const FQuat Diamond=Facing*FQuat(FVector::XAxisVector,UE_PI*.25);
        const FQuat MarkerFacing=IsContact?Facing:Diamond;
        Markers[Index]->SetWorldTransform(FTransform(MarkerFacing,Center,FVector(.035,Size/100.,Size/100.)));
        Labels[Index]->SetWorldLocation(Center+Right*Size*.72+Up*Size*.12);Labels[Index]->SetWorldRotation(Facing);
        const float FontSize=static_cast<float>(SystemMode?(Map->IsPhysicalSystemModel()?FMath::Clamp(UnitsPerPixel*14.,.005,1.e9):FMath::Clamp(UnitsPerPixel*14.,12.,800.)):FMath::Clamp(UnitsPerPixel*16.,180.,3600.));
        if (FMath::Abs(Labels[Index]->WorldSize-FontSize)>.5f) {Labels[Index]->SetWorldSize(FontSize);}
        const int32 CountShown=SystemMode?Living:Record.ShipIds.Num();
        const FString Count=CountShown==Record.TotalAlive?FString::FromInt(Record.TotalAlive):FString::Printf(TEXT("%d/%d"),CountShown,Record.TotalAlive);
        const FString LabelText=IsContact?FString::Printf(TEXT("#%d"),Record.ShipIds[0]):FString::Printf(TEXT("Flotte %d · %s"),Record.Number,*Count);
        if (Labels[Index]->Text.ToString()!=LabelText) {Labels[Index]->SetText(FText::FromString(LabelText));}
        auto& Lines=EdgePoses.FindOrAdd(Record.EmpireId);
        const FVector Corners[]={FVector(3,-Size*.5,-Size*.5),FVector(3,Size*.5,-Size*.5),FVector(3,Size*.5,Size*.5),FVector(3,-Size*.5,Size*.5)};
        const FVector Triangle[]={FVector(3,0.,Size*.55),FVector(3,-Size*.51,-Size*.42),FVector(3,Size*.51,-Size*.42)};
        const FVector* Outline=IsContact?Triangle:Corners;
        const int32 SideCount=IsContact?UE_ARRAY_COUNT(Triangle):UE_ARRAY_COUNT(Corners);
        for (int32 Edge=0;Edge<SideCount;++Edge)
        {
            const FVector A=Center+MarkerFacing.RotateVector(Outline[Edge]),B=Center+MarkerFacing.RotateVector(Outline[(Edge+1)%SideCount]);
            Lines.Add(FTransform((B-A).Rotation(),(A+B)*.5,FVector((B-A).Size()/100.,Stroke/100.,Stroke/100.)));
        }
        if (!SystemMode && Record.DestinationSystemId > 0 && TransitProgress > 0.)
        {
            const FVector Course = Map->FindStarPositionById(Record.DestinationSystemId) - Map->FindStarPositionById(Record.SystemId);
            const FVector Projected = Right * FVector::DotProduct(Course, Right) + Up * FVector::DotProduct(Course, Up);
            const double ProjectedLength = Projected.Size();
            const auto Wake = PaxMapPresentation::TransitWake(ProjectedLength * TransitProgress / Living, UnitsPerPixel, Size);
            if (Wake.Visible())
            {
                const FVector Behind = -Projected / ProjectedLength;
                const auto AddWakeStroke = [&](double From, double To, double PixelWidth)
                {
                    const double Width = UnitsPerPixel * PixelWidth;
                    Lines.Emplace(Behind.Rotation(), Center + Behind * ((From + To) * .5),
                        FVector((To - From) / 100., Width / 100., Width / 100.));
                };
                AddWakeStroke(Wake.Near, Wake.Seam, 1.15);
                AddWakeStroke(Wake.Seam, Wake.Far, .62);
            }
        }
    }
    for (const auto& Pair:Edges)
    {
        const auto* Poses=EdgePoses.Find(Pair.Key);const int32 Desired=Poses?Poses->Num():0,Existing=Pair.Value->GetInstanceCount();
        if (Desired>Existing) {TArray<FTransform> Added;Added.Init(FTransform::Identity,Desired-Existing);Pair.Value->AddInstances(Added,false,false,false);}
        else if (Desired<Existing) {TArray<int32> Removed;for (int32 Index=Existing-1;Index>=Desired;--Index) {Removed.Add(Index);}Pair.Value->RemoveInstances(Removed,true);}
        if (Pair.Value->IsVisible()!=(Desired>0)) {Pair.Value->SetVisibility(Desired>0);}
        if (Desired>0) {Pair.Value->BatchUpdateInstancesTransforms(0,*Poses,true,true,true);}
    }
}
bool APaxFleetGlyphsActor::ResolveFleetHit(const UPrimitiveComponent* Component,int32& OutFleetNumber,TArray<int32>& OutOwnShipIds) const
{
    OutFleetNumber=0;OutOwnShipIds.Reset();if (!CanShowAny()||!Component||!Component->IsVisible()||Component->GetCollisionEnabled()!=ECollisionEnabled::QueryOnly) {return false;}
    const int32* Index=HitLookup.Find(TWeakObjectPtr<UPrimitiveComponent>(const_cast<UPrimitiveComponent*>(Component)));
    if (!Index||!Records.IsValidIndex(*Index)||Records[*Index].EmpireId!=Campaign->GetPlayerEmpireId()) {return false;}
    const auto& Record=Records[*Index];for (int32 Id:Record.ShipIds) {if (CohortContainsLiveShip(Record,Id)) {OutOwnShipIds.Add(Id);}}
    if (OutOwnShipIds.IsEmpty()) {return false;}OutFleetNumber=Record.Number;return true;
}
bool APaxFleetGlyphsActor::ResolveFleetTarget(const UPrimitiveComponent* Component,int32& OutRepresentativeShipId) const
{
    OutRepresentativeShipId=0;if (!CanShowAny()||!Component||!Component->IsVisible()||Component->GetCollisionEnabled()!=ECollisionEnabled::QueryOnly) {return false;}
    const int32* Index=HitLookup.Find(TWeakObjectPtr<UPrimitiveComponent>(const_cast<UPrimitiveComponent*>(Component)));
    if (!Index||!Records.IsValidIndex(*Index)||!Campaign->GetCampaign()->IsHostile(Campaign->GetPlayerEmpireId(),Records[*Index].EmpireId)) {return false;}
    for (int32 Id:Records[*Index].ShipIds) {if (CohortContainsLiveShip(Records[*Index],Id)) {OutRepresentativeShipId=Id;return true;}}return false;
}
bool APaxFleetGlyphsActor::GetGlyphWorldLocation(int32 EmpireId,int32 Number,int32 SystemId,FVector& OutWorld) const
{
    OutWorld=FVector::ZeroVector;if (!CanShowAny()) {return false;}
    for (int32 Index=0;Index<Records.Num()&&Markers.IsValidIndex(Index);++Index)
    {const auto& Record=Records[Index];if (Record.EmpireId==EmpireId&&Record.Number==Number&&Record.SystemId==SystemId&&Markers[Index]->IsVisible()) {OutWorld=Markers[Index]->GetComponentLocation();return true;}}return false;
}
bool APaxFleetGlyphsActor::GetGlyphWorldLocationForShip(int32 ShipId,FVector& OutWorld) const
{
    OutWorld=FVector::ZeroVector;if (!CanShowAny()) {return false;}
    for (int32 Index=0;Index<Records.Num()&&Markers.IsValidIndex(Index);++Index)
    {if (Markers[Index]->IsVisible()&&CohortContainsLiveShip(Records[Index],ShipId)) {OutWorld=Markers[Index]->GetComponentLocation();return true;}}return false;
}
int32 APaxFleetGlyphsActor::GetGlyphCount() const
{if (!CanShowAny()) {return 0;}int32 Count=0;for (int32 Index=0;Index<Records.Num()&&Markers.IsValidIndex(Index);++Index) {if (Markers[Index]->IsVisible()) {++Count;}}return Count;}
void APaxFleetGlyphsActor::Tick(float DeltaSeconds) {Super::Tick(DeltaSeconds);UpdatePresentation();}
void APaxFleetGlyphsActor::EndPlay(const EEndPlayReason::Type Reason)
{if (Campaign) {Campaign->OnCampaignChanged.RemoveAll(this);Campaign->OnCampaignReplaced.RemoveAll(this);}bOverviewRequested=bSystemRequested=false;UpdatePresentation();Super::EndPlay(Reason);}

#include "PaxCampaignVisualsActor.h"

#include "Camera/PlayerCameraManager.h"
#include "Camera/CameraComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "PaxCampaignSubsystem.h"
#include "PaxCampaignFlightHeight.h"
#include "PaxGalaxyMapActor.h"
#include "PaxMaterialLibrary.h"
#include "PaxShipVisualComponent.h"

bool APaxCampaignVisualsActor::GetShipWorldPosition(int32 ShipId,FVector& OutWorld) const
{
    OutWorld=FVector::ZeroVector;
    const TObjectPtr<UPaxShipVisualComponent>* Entry=ShipVisuals.Find(ShipId);
    if (IsHidden() || !Entry || !IsValid(Entry->Get()) || !Entry->Get()->IsVisible() || Entry->Get()->GetPartCount()==0) { return false; }
    OutWorld=Entry->Get()->GetComponentLocation(); return true;
}
bool APaxCampaignVisualsActor::GetShipWorldBounds(int32 ShipId,FBox& OutWorld) const
{
    OutWorld=FBox(ForceInit); FVector Position;
    if (!GetShipWorldPosition(ShipId,Position)) { return false; }
    UPaxShipVisualComponent* Visual=ShipVisuals.FindChecked(ShipId);
    OutWorld=Visual->GetLocalVisualBounds().TransformBy(Visual->GetComponentTransform()); return OutWorld.IsValid!=0;
}

bool APaxCampaignVisualsActor::GetShipDestinationWorldPosition(int32 ShipId,FVector& OutWorld) const
{
    OutWorld=FVector::ZeroVector;
    if (!Campaign || !Campaign->HasActiveGame()) { return false; }
    const FPaxCampaign& Domain=*Campaign->GetCampaign();
    const FPaxCampaignShip* Ship=Domain.FindShip(ShipId);
    if (!Ship || Ship->Hull<=0) { return false; }
    const double Fraction=FMath::Clamp(Campaign->GetClockRemainder()/FPaxCampaign::TickSeconds,0.,.999999);
    const bool Expanded=Domain.GetState().Setup.bExpandedCatalog;
    const bool Physical=SelectedBattleId==0&&Map&&Map->IsPhysicalSystemModel()&&Map->GetFocusedSystemId()>0;
    auto Height=[Expanded,Physical](double X,double Y,double Legacy=1400.)
    {return Physical?0.:Expanded ? PaxCampaignFlightHeight::ForExpanded(X,Y) : Legacy;};
    auto ToWorld=[this](int32 SystemId,const FVector& Local)
    { return Map&&SelectedBattleId==0?Map->NavigationToWorld(SystemId,Local):SystemPosition(SystemId)+(Map?Map->GetActorTransform().TransformVector(Local):Local); };
    if (Ship->BattleId>0 && Ship->bManualBattleMove)
    {
        const FPaxCampaignBattle* Battle=Domain.FindBattle(Ship->BattleId);
        if (!Battle) { return false; }
        OutWorld=SelectedBattleId>0 ? ShotWorldPosition(Battle->Id,Ship->MoveTargetX,Ship->MoveTargetY)
            : ToWorld(Battle->SystemId,FVector(Ship->MoveTargetX,Ship->MoveTargetY,2000.));
        return true;
    }
    if (Ship->OrderKind==EPaxCampaignOrderKind::Attack)
    {
        const FPaxCampaignShip* Target=Domain.FindShip(Ship->AttackTargetShipId);
        if (!Target || Target->Hull<=0) { return false; }
        if (SelectedBattleId>0) { return Target->BattleId==SelectedBattleId && GetShipWorldPosition(Target->Id,OutWorld); }
        if(Physical)return GetShipWorldPosition(Target->Id,OutWorld);
        const FPaxCampaignPoint Point=Domain.GetShipLocalPosition(Target->Id,Fraction);
        OutWorld=ToWorld(Target->SystemId,FVector(Point.X,Point.Y,Height(Point.X,Point.Y))); return true;
    }
    if (Ship->OrderKind==EPaxCampaignOrderKind::Navigate)
    {
        if (Ship->NavigationPlanetId>0)
        {
            const FPaxCampaignPlanet* Planet=Domain.FindPlanet(Ship->NavigationPlanetId);
            if (!Planet) { return false; }
            const FPaxCampaignPoint Point=Domain.GetPlanetLocalPosition(Planet->Id,Fraction);
            if(Map&&Map->IsPhysicalSystemModel()&&Map->GetFocusedSystemId()==Planet->SystemId)
                return Map->GetPlanetPosition(Planet->Id,OutWorld);
            OutWorld=ToWorld(Planet->SystemId,FVector(Point.X,Point.Y,Height(Point.X,Point.Y,120.))); return true;
        }
        const int32 SystemId=Ship->TransitTicks>0 ? Ship->DestinationSystemId:Ship->SystemId;
        OutWorld=ToWorld(SystemId,FVector(Ship->NavigationTargetX,Ship->NavigationTargetY,Height(Ship->NavigationTargetX,Ship->NavigationTargetY))); return true;
    }
    if (Ship->TransitTicks>0 && Ship->DestinationSystemId>0)
    { OutWorld=ToWorld(Ship->DestinationSystemId,FVector(0,0,Height(0,0))); return true; }
    return false;
}

void APaxCampaignVisualsActor::SetMovementVectorsVisible(bool bVisible)
{
    if (DestinationMarkers && DestinationMarkers->IsVisible()!=bVisible) { DestinationMarkers->SetVisibility(bVisible); }
}

void APaxCampaignVisualsActor::SetSelectedShips(const TArray<int32>& ShipIds)
{
    TArray<int32> Clean;
    if (Campaign && Campaign->HasActiveGame())
    {
        for (int32 Id:ShipIds)
        {
            const FPaxCampaignShip* Ship=Campaign->GetCampaign()->FindShip(Id);
            if (Ship && Ship->Hull>0 && Ship->OwnerEmpireId==Campaign->GetPlayerEmpireId() && Clean.Num()<64) { Clean.AddUnique(Id); }
        }
    }
    Clean.Sort();
    if (Clean==SelectedShipIds) { return; }
    SelectedShipIds=MoveTemp(Clean); UpdateSelectionMarkers();
}

void APaxCampaignVisualsActor::UpdateSelectionMarkers()
{
    VisibleSelectedShips=VisibleDestinations=0;
    if (SelectedShipIds.IsEmpty() && SelectionMarkers->GetInstanceCount()==0
        && DestinationMarkers->GetInstanceCount()==0 && BattleFocusMarkers->GetInstanceCount()==0
        && BattleEscortLinks->GetInstanceCount()==0 && BattleEscortWarnings->GetInstanceCount()==0) { return; }
    if (!bMarkerMaterialsReady && !SelectedShipIds.IsEmpty())
    {
        SelectionMarkers->SetMaterial(0,UPaxMaterialLibrary::CreateStarInstance(this,FLinearColor(.12f,.65f,.85f),2.5f));
        DestinationMarkers->SetMaterial(0,UPaxMaterialLibrary::CreateStarInstance(this,FLinearColor(1.f,.55f,.12f),2.f));
        BattleFocusMarkers->SetMaterial(0,UPaxMaterialLibrary::CreateStarInstance(this,FLinearColor(1.f,.24f,.13f),3.25f));
        BattleEscortLinks->SetMaterial(0,UPaxMaterialLibrary::CreateStarInstance(this,FLinearColor(.12f,.82f,1.f),2.5f));
        BattleEscortWarnings->SetMaterial(0,UPaxMaterialLibrary::CreateStarInstance(this,FLinearColor(1.f,.56f,.12f),2.5f));
        bMarkerMaterialsReady=true;
    }
    TArray<FTransform> Rings,Goals; Rings.Reserve(SelectedShipIds.Num()*24); Goals.Reserve(SelectedShipIds.Num()*22);
    TArray<FTransform> FocusBrackets;
    TArray<FTransform> EscortPaths,EscortWarnings;
    struct FEscortTargetDisplay
    {
        FVector Position;
        FBox Bounds;
        bool bCovered=false;
    };
    TMap<int32,FEscortTargetDisplay> EscortTargets;
    TSet<int32> FocusedEnemies;
    const auto* Domain=Campaign && Campaign->HasActiveGame() && Campaign->IsNetworkSynchronized() ? Campaign->GetCampaign() : nullptr;
    const auto* ActiveBattle=Domain ? Domain->FindBattle(SelectedBattleId) : nullptr;
    const bool bActiveBattle=ActiveBattle && ActiveBattle->bActive;
    const bool bEscortBattle=bActiveBattle && Domain->GetState().Setup.EscortVersion==1;
    if (bActiveBattle) { FocusBrackets.Reserve(SelectedShipIds.Num()*8); }
    if (bEscortBattle) { EscortPaths.Reserve(SelectedShipIds.Num()*8); EscortWarnings.Reserve(SelectedShipIds.Num()*10); }
    const FTransform Space=SelectionMarkers->GetComponentTransform();
    const FTransform EscortSpace=BattleEscortLinks->GetComponentTransform();
    const auto EscortSegment=[&EscortSpace](TArray<FTransform>& Into,const FVector& From,const FVector& To,double Width)
    {
        const FVector A=EscortSpace.InverseTransformPosition(From),B=EscortSpace.InverseTransformPosition(To);
        if (!(B-A).IsNearlyZero()) { Into.Add(FTransform((B-A).Rotation(),(A+B)*.5,FVector((B-A).Size()/100.,Width/100.,Width/100.))); }
    };
    const auto BattlePixelUnit=[this](const FVector& Position)
    {
        return 2.*FVector::Distance(BattleCamera->GetComponentLocation(),Position)
            *FMath::Tan(FMath::DegreesToRadians(BattleCamera->FieldOfView*.5))/1280.;
    };
    const bool Expanded=Campaign && Campaign->HasActiveGame() && Campaign->GetCampaign()->GetState().Setup.bExpandedCatalog;
    const bool Physical=SelectedBattleId==0&&Map&&Map->IsPhysicalSystemModel()&&Map->GetFocusedSystemId()>0;
    const auto* Controller=Physical && GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr;
    const auto* Camera=Controller ? Controller->PlayerCameraManager.Get() : nullptr;
    double MarkerUnit=1.;
    auto Line=[&Space,&MarkerUnit](TArray<FTransform>& Into,const FVector& From,const FVector& To,float Width)
    {
        const FVector A=Space.InverseTransformPosition(From),B=Space.InverseTransformPosition(To);
        if (!(B-A).IsNearlyZero()) { Into.Add(FTransform((B-A).Rotation(),(A+B)*.5,FVector((B-A).Size()/100.,Width*MarkerUnit/100.,.06*MarkerUnit))); }
    };
    auto Ring=[&Line,Expanded](TArray<FTransform>& Into,const FVector& Center,double Radius,int32 Segments,
        const FVector& AxisX=FVector::XAxisVector,const FVector& AxisY=FVector::YAxisVector)
    {
        for (int32 Index=0;Index<Segments;++Index)
        {
            const double A=Index*2.*UE_PI/Segments,B=(Index+1)*2.*UE_PI/Segments;
            Line(Into,Center+(AxisX*FMath::Cos(A)+AxisY*FMath::Sin(A))*Radius,
                Center+(AxisX*FMath::Cos(B)+AxisY*FMath::Sin(B))*Radius,Expanded ? 3.f:22.f);
        }
    };
    TArray<int32> StillAlive;
    for (int32 ShipId:SelectedShipIds)
    {
        const FPaxCampaignShip* Ship=Campaign && Campaign->HasActiveGame() ? Campaign->GetCampaign()->FindShip(ShipId):nullptr;
        if (!Ship || Ship->Hull<=0 || Ship->OwnerEmpireId!=Campaign->GetPlayerEmpireId()) { continue; }
        StillAlive.Add(ShipId);
        FVector Position; FBox Bounds;
        if (!GetShipWorldPosition(ShipId,Position) || !GetShipWorldBounds(ShipId,Bounds)) { continue; }
        ++VisibleSelectedShips;
        MarkerUnit=Camera ? FMath::Max(.002,FVector::Dist(Camera->GetCameraLocation(),Position)/12000.) : 1.;
        const FVector Center(Position.X,Position.Y,Bounds.Min.Z-(Expanded ? 8.:60.)*MarkerUnit);
        Ring(Rings,Center,FMath::Max((Expanded ? 40.:500.)*MarkerUnit,Bounds.GetExtent().GetMax()*1.16),24);
        if (SelectedBattleId>0 && Ship->EscortTargetShipId>0)
        {
            const auto* Target=Domain ? Domain->FindShip(Ship->EscortTargetShipId) : nullptr;
            FVector TargetPosition; FBox TargetBounds;
            if (bEscortBattle && Target && Ship->BattleId==SelectedBattleId && Target->BattleId==SelectedBattleId
                && SelectedParticipants.Contains(Ship->Id) && SelectedParticipants.Contains(Target->Id)
                && Domain->IsEscortAssignmentValid(*Ship,*Target)
                && GetShipWorldPosition(Target->Id,TargetPosition) && GetShipWorldBounds(Target->Id,TargetBounds))
            {
                // Read the same transient readiness and range decision as combat.
                // A selected escort's stale assignment never reveals a hidden or
                // departed hull, and never becomes a gold movement destination.
                const bool bCovered=Domain->GetEscortProtectionPercent(*Ship,*Target)>0;
                TArray<FTransform>& Paths=bCovered ? EscortPaths : EscortWarnings;
                const FVector From(Position.X,Position.Y,Bounds.Min.Z-16.);
                const FVector To(TargetPosition.X,TargetPosition.Y,TargetBounds.Min.Z-16.);
                const double Width=FMath::Clamp(BattlePixelUnit((From+To)*.5)*1.35,6.,42.);
                if (bCovered) { EscortSegment(Paths,From,To,Width); }
                else
                {
                    for (int32 Part=0;Part<4;++Part)
                    {
                        const double End=Part==3 ? 1. : (Part+.60)/4.;
                        EscortSegment(Paths,FMath::Lerp(From,To,Part/4.),FMath::Lerp(From,To,End),Width);
                    }
                }
                if (auto* Existing=EscortTargets.Find(Target->Id)) { Existing->bCovered|=bCovered; }
                else { EscortTargets.Add(Target->Id,{TargetPosition,TargetBounds,bCovered}); }
            }
            continue;
        }
        if (SelectedBattleId>0 && Ship->OrderKind==EPaxCampaignOrderKind::Attack)
        {
            // An attack is a focus on an acquired enemy, never a gold movement
            // destination. Suppress the old path even while sensors have lost
            // the explicit target and fire control is tracking another contact.
            const auto* Target=Domain ? Domain->FindShip(Ship->AttackTargetShipId) : nullptr;
            FVector TargetPosition; FBox TargetBounds;
            if (bActiveBattle && Ship->BattleId==SelectedBattleId && !Ship->TransitTicks && !Ship->bRetreating
                && SelectedParticipants.Contains(Ship->Id) && Target && Target->Hull>0 && !Target->TransitTicks
                && Target->BattleId==SelectedBattleId && SelectedParticipants.Contains(Target->Id)
                && Ship->TargetShipId==Target->Id && Domain->IsHostile(Ship->OwnerEmpireId,Target->OwnerEmpireId)
                && Domain->CanDetectBattleShip(*Ship,*Target) && !FocusedEnemies.Contains(Target->Id)
                && GetShipWorldPosition(Target->Id,TargetPosition) && GetShipWorldBounds(Target->Id,TargetBounds))
            {
                FocusedEnemies.Add(Target->Id);
                // Use actual hull bounds, with a small display allowance at the
                // minimum supported 1280-wide viewport. Geometry stays in the
                // battle plane; it never changes positions or physical sizes.
                const double Distance=FVector::Distance(BattleCamera->GetComponentLocation(),TargetPosition);
                const double PixelUnit=2.*Distance*FMath::Tan(FMath::DegreesToRadians(BattleCamera->FieldOfView*.5))/1280.;
                const double Width=FMath::Clamp(PixelUnit*2.2,8.,64.);
                const double Padding=FMath::Clamp(PixelUnit*6.,40.,220.);
                const double HalfX=FMath::Max(FMath::Abs(TargetBounds.Min.X-TargetPosition.X),FMath::Abs(TargetBounds.Max.X-TargetPosition.X))+Padding;
                const double HalfY=FMath::Max(FMath::Abs(TargetBounds.Min.Y-TargetPosition.Y),FMath::Abs(TargetBounds.Max.Y-TargetPosition.Y))+Padding;
                const FVector FocusCenter(TargetPosition.X,TargetPosition.Y,TargetBounds.Min.Z-12.);
                const FTransform FocusSpace=BattleFocusMarkers->GetComponentTransform();
                const auto Segment=[&FocusBrackets,&FocusSpace,Width](const FVector& From,const FVector& To)
                {
                    const FVector A=FocusSpace.InverseTransformPosition(From),B=FocusSpace.InverseTransformPosition(To);
                    FocusBrackets.Add(FTransform((B-A).Rotation(),(A+B)*.5,FVector((B-A).Size()/100.,Width/100.,Width/100.)));
                };
                for (const double SignX : {-1.,1.}) for (const double SignY : {-1.,1.})
                {
                    const FVector Corner=FocusCenter+FVector(SignX*HalfX,SignY*HalfY,0.);
                    Segment(Corner,Corner-FVector(SignX*HalfX*.44,0.,0.));
                    Segment(Corner,Corner-FVector(0.,SignY*HalfY*.44,0.));
                }
            }
            continue;
        }
        const bool bLanding=Ship->PlanetLandingCompleteTick>0;
        const bool bPlanetAssault=SelectedBattleId==0 && Map && Map->GetFocusedSystemId()==Ship->SystemId
            && !Ship->TransitTicks && !Ship->BattleId && (Ship->bSiegeOrder || bLanding);
        FPlanetAssaultSurface Surface;
        if(bPlanetAssault && GetPlanetAssaultSurface(Ship->NavigationPlanetId,Position,Surface))
        {
            FVector Goal=Surface.Point;
            if(!Ship->bNavigationArrived && Physical)
            {
                if(Map->GetSystemViewMode()==EPaxSystemViewMode::TacticalOverview)
                {
                    Goal=Map->GetSchematicPlanetOrbitPosition(Ship->NavigationPlanetId,
                        Map->GetActorTransform().InverseTransformVectorNoScale(Surface.Outward));
                }
                else
                {
                    const FPaxSystemProjection Projection=Map->GetSystemProjection(Ship->SystemId);
                    const double OrbitRadius=Campaign->GetCampaign()->GetPlanetApproachRadiusNavigation(Ship->NavigationPlanetId)
                        / FMath::Max(1.e-9,Projection.NavigationUnitsPerAU)*Projection.WorldUnitsPerAU*Map->GetActorScale3D().GetAbsMax();
                    Goal=Surface.Center+Surface.Outward*FMath::Max(Surface.Radius*1.015,OrbitRadius);
                }
            }
            const FVector From=Surface.Center+Surface.Outward*FMath::Max(FVector::Dist(Position,Surface.Center),Surface.Radius*1.015);
            FVector Wing=FVector::CrossProduct(FVector::UpVector,Surface.Outward).GetSafeNormal();
            if(Wing.IsNearlyZero()) {Wing=FVector::RightVector;}
            const FVector Up=FVector::CrossProduct(Surface.Outward,Wing);
            const double RingRadius=FMath::Clamp(65.*MarkerUnit,Surface.Radius*.045,Surface.Radius*.12);
            Ring(Goals,Goal,RingRadius,bLanding ? 4 : 10,Wing,Up);
            ++VisibleDestinations;
            const FVector Direction=(Goal-From).GetSafeNormal();
            if(!Direction.IsNearlyZero())
            {
                for(int32 Segment=0;Segment<8;++Segment)
                {
                    Line(Goals,FMath::Lerp(From,Goal,Segment/8.),
                        FMath::Lerp(From,Goal,(Segment+(bLanding ? .76 : .53))/8.),10.f);
                }
                const double ArrowSize=FMath::Min(FVector::Dist(From,Goal)*.24,RingRadius*1.4);
                Line(Goals,Goal-Direction*ArrowSize+Wing*ArrowSize*.55,Goal,13.f);
                Line(Goals,Goal-Direction*ArrowSize-Wing*ArrowSize*.55,Goal,13.f);
            }
            continue;
        }
        const bool bLocalNavigation = SelectedBattleId == 0 && Map && Map->GetFocusedSystemId() == Ship->SystemId
            && Ship->OrderKind == EPaxCampaignOrderKind::Navigate && !Ship->TransitTicks && !Ship->BattleId;
        if (SelectedBattleId == 0 && Ship->OrderKind == EPaxCampaignOrderKind::Navigate && Ship->bNavigationArrived
            && (Ship->NavigationPlanetId > 0 || bLocalNavigation)) { continue; }
        FVector Goal;
        if (GetShipDestinationWorldPosition(ShipId,Goal))
        {
            // A bounded dashed path conveys the actual saved order; it never invents movement.
            const FVector From=Position+FVector(0,0,60.);
            if (SelectedBattleId>0 && FVector::DistSquared2D(From,Goal)<FMath::Square(100.0)) { continue; }
            ++VisibleDestinations;
            Ring(Goals,Goal,(SelectedBattleId>0 ? 210. : Expanded ? 80. : 290.)*MarkerUnit,12);
            for (int32 Segment=0;Segment<8;++Segment)
            { Line(Goals,FMath::Lerp(From,Goal,Segment/8.),FMath::Lerp(From,Goal,(Segment+.55)/8.),13.f); }
            if (SelectedBattleId>0)
            {
                const FVector Arrow=(Goal-From).GetSafeNormal2D()*240.;
                const FVector Wing(-Arrow.Y*.55, Arrow.X*.55, 0.);
                Line(Goals,Goal-Arrow+Wing,Goal,14.f);
                Line(Goals,Goal-Arrow-Wing,Goal,14.f);
            }
            else if (bLocalNavigation)
            {
                const FVector Direction = (Goal - From).GetSafeNormal();
                if (!Direction.IsNearlyZero())
                {
                    const FVector Axis = FMath::Abs(Direction.Z) < .99 ? FVector::UpVector : FVector::RightVector;
                    const FVector Side = FVector::CrossProduct(Axis, Direction).GetSafeNormal();
                    const double Length = FMath::Min(FVector::Dist(From, Goal) * .18, 230. * MarkerUnit);
                    // Set back from the target so a planet does not occlude the arrowhead.
                    const FVector Tip = FMath::Lerp(From, Goal, .72);
                    const FVector Tail = Tip - Direction * Length;
                    const FVector Wing = Side * Length * .55;
                    Line(Goals, Tail + Wing, Tip, 22.f);
                    Line(Goals, Tail - Wing, Tip, 22.f);
                }
            }
        }
    }
    SelectedShipIds=MoveTemp(StillAlive);
    // Multiple selected escorts retain their own links but share one shield at
    // the protected hull. Any ready selected escort supplies the closed shield;
    // a remote/unready source still retains its separate broken warning path.
    for (const auto& Entry:EscortTargets)
    {
        const FEscortTargetDisplay& Target=Entry.Value;
        const double PixelUnit=BattlePixelUnit(Target.Position);
        const double Padding=FMath::Clamp(PixelUnit*5.,32.,200.);
        const double RadiusX=FMath::Max(FMath::Abs(Target.Bounds.Min.X-Target.Position.X),FMath::Abs(Target.Bounds.Max.X-Target.Position.X))+Padding;
        const double RadiusY=FMath::Max(FMath::Abs(Target.Bounds.Min.Y-Target.Position.Y),FMath::Abs(Target.Bounds.Max.Y-Target.Position.Y))+Padding;
        const FVector Center(Target.Position.X,Target.Position.Y,Target.Bounds.Min.Z-16.);
        const FVector Corners[]={FVector(-RadiusX,RadiusY*.75,0.),FVector(RadiusX,RadiusY*.75,0.),
            FVector(RadiusX,0.,0.),FVector(RadiusX*.55,-RadiusY*.65,0.),FVector(0.,-RadiusY,0.),
            FVector(-RadiusX*.55,-RadiusY*.65,0.),FVector(-RadiusX,0.,0.)};
        TArray<FTransform>& Into=Target.bCovered ? EscortPaths : EscortWarnings;
        const double Width=FMath::Clamp(PixelUnit*1.6,8.,48.);
        const int32 FirstEdge=Target.bCovered ? 0 : 1;
        for (int32 Edge=FirstEdge;Edge<UE_ARRAY_COUNT(Corners);++Edge)
        { EscortSegment(Into,Center+Corners[Edge],Center+Corners[(Edge+1)%UE_ARRAY_COUNT(Corners)],Width); }
    }
    auto Publish=[](UInstancedStaticMeshComponent* Component,const TArray<FTransform>& Transforms)
    {
        if (Component->GetInstanceCount()!=Transforms.Num())
        {
            Component->ClearInstances(); for (const FTransform& Transform:Transforms) { Component->AddInstance(Transform); }
        }
        else
        {
            for (int32 Index=0;Index<Transforms.Num();++Index) { Component->UpdateInstanceTransform(Index,Transforms[Index],false,false,true); }
            if (!Transforms.IsEmpty()) { Component->MarkRenderStateDirty(); }
        }
    };
    Publish(SelectionMarkers,Rings); Publish(DestinationMarkers,Goals); Publish(BattleFocusMarkers,FocusBrackets);
    Publish(BattleEscortLinks,EscortPaths); Publish(BattleEscortWarnings,EscortWarnings);
}

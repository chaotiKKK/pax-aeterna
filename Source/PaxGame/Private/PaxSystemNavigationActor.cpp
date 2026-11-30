#include "PaxSystemNavigationActor.h"

#include "Camera/CameraComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/TextRenderComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "PaxCampaignSubsystem.h"
#include "PaxGalaxyMapActor.h"
#include "PaxMaterialLibrary.h"

APaxSystemNavigationActor::APaxSystemNavigationActor()
{
    bReplicates = false;
    Tags.Add(TEXT("Pax.SystemNavigation"));
    PrimaryActorTick.bCanEverTick = true;
    PrimaryActorTick.bTickEvenWhenPaused = true;
    NavigationRoot = CreateDefaultSubobject<USceneComponent>(TEXT("NavigationRoot"));
    NavigationRoot->SetMobility(EComponentMobility::Movable); SetRootComponent(NavigationRoot);
    Guides = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("TransitionGuides"));
    Guides->SetupAttachment(NavigationRoot); Guides->SetMobility(EComponentMobility::Movable);
    Guides->SetCollisionEnabled(ECollisionEnabled::NoCollision); Guides->SetCastShadow(false);
    Guides->SetGenerateOverlapEvents(false); Guides->SetCanEverAffectNavigation(false);
}

void APaxSystemNavigationActor::BuildFor(APaxGalaxyMapActor* Map, UPaxCampaignSubsystem* Campaign, int32 SystemId)
{
    for (UStaticMeshComponent* Node : Nodes) { if (Node) { Node->DestroyComponent(); } }
    for (UTextRenderComponent* Label : Labels) { if (Label) { Label->DestroyComponent(); } }
    Nodes.Reset(); Labels.Reset(); LinkedSystemIds.Reset(); Guides->ClearInstances();
    if (!Map || !Campaign || !Campaign->HasActiveGame()) { return; }
    const FPaxCampaign& Domain = *Campaign->GetCampaign();
    bPhysicalPresentation=Map->IsPhysicalSystemModel();
    const FVector Center = Map->FindStarPositionById(SystemId);
    SetActorTransform(Map->GetActorTransform());SetActorLocation(Center);
    UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
    Guides->SetStaticMesh(Cube);
    UMaterialInstanceDynamic* Material = UPaxMaterialLibrary::CreateStarInstance(this, FLinearColor(.11f, .76f, .98f), 3.3f);
    Guides->SetMaterial(0, Material);
    auto AddLine = [this](const FVector& From, const FVector& To, float Width)
    {
        Guides->AddInstance(FTransform((To-From).Rotation(), (From+To)*.5, FVector((To-From).Size()/100., Width/100., .08)));
    };
    const auto Reachable=Domain.GetState().Setup.bExpandedCatalog?Domain.GetReachableSystemIds(Campaign->GetPlayerEmpireId(),SystemId):Domain.GetNeighborSystemIds(SystemId);
    for (int32 Destination : Reachable)
    {
        const FPaxCampaignSystem* Target = nullptr;
        for (const auto& System : Domain.GetState().Systems) { if (System.Id == Destination) { Target = &System; break; } }
        if (!Target || LinkedSystemIds.Num() >= 32) { continue; }
        const FVector Direction = Map->GetActorTransform().InverseTransformVector(Map->FindStarPositionById(Destination)-Center).GetSafeNormal2D();
        if (Direction.IsNearlyZero()) { continue; }
        const bool Physical=Map->IsPhysicalSystemModel();
        const double Radius=Physical?Map->GetSystemViewRadius()/FMath::Max(.0001,Map->GetActorScale3D().GetAbsMax())*1.04:NodeRadius;
        const double Scale=Physical?Radius/NodeRadius:1.;
        const FVector Local = Direction * Radius + FVector(0, 0, 140*Scale);
        UStaticMeshComponent* Node = NewObject<UStaticMeshComponent>(this, *FString::Printf(TEXT("TransitionTo_%d"), Destination));
        Node->SetupAttachment(NavigationRoot); Node->SetMobility(EComponentMobility::Movable);
        Node->SetStaticMesh(Cube); Node->SetMaterial(0, Material); Node->SetCastShadow(false);
        Node->ComponentTags.Add(TEXT("Pax.TransitionNode"));
        Node->SetGenerateOverlapEvents(false); Node->SetCanEverAffectNavigation(false);
        Node->SetCollisionResponseToAllChannels(ECR_Ignore); Node->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
        Node->SetCollisionEnabled(ECollisionEnabled::QueryOnly); Node->RegisterComponent();
        Node->SetRelativeLocation(Local); Node->SetRelativeRotation(FRotator(0, Direction.Rotation().Yaw+45.f, 0));
        Node->SetRelativeScale3D(FVector(3.2f, 3.2f, .6f)*Scale);
        Nodes.Add(Node); LinkedSystemIds.Add(Destination);
        const FVector Side(-Direction.Y, Direction.X, 0);
        if (Physical)
        {
            const FVector LaneStart=Local-Direction*(2070.*Scale);
            for (int32 Segment=0;Segment<4;++Segment)
            {
                const FVector From=LaneStart+Direction*(Segment*390.*Scale);
                AddLine(From,From+Direction*(225.*Scale),float(24.*Scale));
            }
        }
        // A hexagonal rim and outward chevron use one shared, shadowless ISM draw.
        for (int32 Segment = 0; Segment < 6; ++Segment)
        {
            const double A = Segment*2.*UE_PI/6., B = (Segment+1)*2.*UE_PI/6.;
            AddLine(Local+FVector(FMath::Cos(A),FMath::Sin(A),0)*360.*Scale, Local+FVector(FMath::Cos(B),FMath::Sin(B),0)*360.*Scale, float(24.*Scale));
        }
        const FVector Tip = Local + Direction*(650.*Scale);
        AddLine(Tip, Tip-Direction*(260.*Scale)+Side*(190.*Scale), float(38.*Scale)); AddLine(Tip, Tip-Direction*(260.*Scale)-Side*(190.*Scale), float(38.*Scale));
        const TCHAR* NS = Direction.Y > .25 ? TEXT("N") : Direction.Y < -.25 ? TEXT("S") : TEXT("");
        const TCHAR* EW = Direction.X > .25 ? TEXT("O") : Direction.X < -.25 ? TEXT("W") : TEXT("");
        UTextRenderComponent* Label = NewObject<UTextRenderComponent>(this);
        Label->SetupAttachment(NavigationRoot); Label->SetMobility(EComponentMobility::Movable);
        Label->SetCollisionEnabled(ECollisionEnabled::NoCollision); Label->SetCastShadow(false);
        Label->SetText(FText::FromString(FString::Printf(TEXT("%s  /  %s%s"), UTF8_TO_TCHAR(Target->Name.c_str()), NS, EW)));
        Label->SetTextRenderColor(FColor(176, 233, 248)); Label->SetWorldSize(160.f);
        Label->SetHorizontalAlignment(EHTA_Center); Label->RegisterComponent();
        Label->SetRelativeLocation(Local+FVector(0,0,430*Scale)); Labels.Add(Label);
    }
}

int32 APaxSystemNavigationActor::GetLinkedSystemForComponent(const UPrimitiveComponent* Component) const
{
    if (!Component || IsHidden()||!Component->IsVisible()||Component->GetCollisionEnabled()!=ECollisionEnabled::QueryOnly) { return 0; }
    for (int32 Index = 0; Index < Nodes.Num(); ++Index)
    { if (Nodes[Index] == Component && LinkedSystemIds.IsValidIndex(Index)) { return LinkedSystemIds[Index]; } }
    return 0;
}

bool APaxSystemNavigationActor::GetNodeWorldPosition(int32 TargetSystemId, FVector& OutWorld) const
{
    const int32 Index = LinkedSystemIds.IndexOfByKey(TargetSystemId);
    if (IsHidden() || !Nodes.IsValidIndex(Index) || !IsValid(Nodes[Index])||!Nodes[Index]->IsVisible()) { OutWorld = FVector::ZeroVector; return false; }
    OutWorld = Nodes[Index]->GetComponentLocation(); return true;
}

void APaxSystemNavigationActor::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    if (IsHidden() || !GetWorld()) { return; }
    const auto* Map=Cast<APaxGalaxyMapActor>(GetAttachParentActor());
    const bool Show=!bPhysicalPresentation||!Map||Map->ShouldShowSystemGuides();
    for(UStaticMeshComponent* Node:Nodes)
    {
        if(Node->IsVisible()!=Show)Node->SetVisibility(Show);
        const auto Collision=Show?ECollisionEnabled::QueryOnly:ECollisionEnabled::NoCollision;
        if(Node->GetCollisionEnabled()!=Collision)Node->SetCollisionEnabled(Collision);
    }
    if(Guides->IsVisible()!=Show)Guides->SetVisibility(Show);
    if(!Show){for(UTextRenderComponent* Label:Labels)if(Label->IsVisible())Label->SetVisibility(false);return;}
    const APlayerController* PC = GetWorld()->GetFirstPlayerController();
    const AActor* View = PC ? PC->GetViewTarget() : nullptr;
    const UCameraComponent* Camera = View ? View->FindComponentByClass<UCameraComponent>() : nullptr;
    if (!Camera) { return; }
    const FQuat Facing = FRotationMatrix::MakeFromXZ(-Camera->GetForwardVector(), Camera->GetUpVector()).ToQuat();
    TArray<FBox2D,TInlineAllocator<32>> OccupiedLabels;
    for (int32 Index=0;Index<Labels.Num();++Index)
    {
        UTextRenderComponent* Label=Labels[Index];if(!Label||!Nodes.IsValidIndex(Index)||!IsValid(Nodes[Index]))continue;
        // Derive the immutable anchor from the real node every frame. Text
        // offsets must never accumulate or move an actual navigation target.
        const double Scale=Nodes[Index]->GetRelativeScale3D().X/3.2;
        const FVector Anchor=Nodes[Index]->GetComponentLocation()+GetActorTransform().TransformVector(FVector(0,0,430.*Scale));
        Label->SetWorldLocation(Anchor);
        Label->SetWorldRotation(Facing);
        const double Depth = FVector::DotProduct(Anchor-Camera->GetComponentLocation(), Camera->GetForwardVector());
        Label->SetWorldSize(bPhysicalPresentation?float(FMath::Clamp(Depth*2.*FMath::Tan(FMath::DegreesToRadians(Camera->FieldOfView*.5))*14./1920.,.005,1.e9)):FMath::Clamp(float(Depth*.013), 95.f, 250.f));
        if(!bPhysicalPresentation)continue;
        Label->SetVisibility(Depth>0.);if(Depth<=0.)continue;
        const double Unit=Depth*2.*FMath::Tan(FMath::DegreesToRadians(Camera->FieldOfView*.5))/1920.;
        // Use the actual font bounds and vertical alignment, not an assumed
        // character width. Projection of its box is deliberately conservative.
        const FBox Bounds=Label->CalcBounds(FTransform(Label->GetRenderMatrix())).GetBox();
        FBox2D Projected(ForceInit);
        for(int32 Corner=0;Corner<8;++Corner)
        {
            const FVector Position((Corner&1)?Bounds.Max.X:Bounds.Min.X,(Corner&2)?Bounds.Max.Y:Bounds.Min.Y,(Corner&4)?Bounds.Max.Z:Bounds.Min.Z);
            FVector2D Pixel;if(PC->ProjectWorldLocationToScreen(Position,Pixel,true))Projected+=Pixel;
        }
        if(!Projected.bIsValid)continue;
        const FBox2D Base=Projected.ExpandBy(3.);
        double Offset=0.;FBox2D Placement=Base;
        const double Step=Base.GetSize().Y+2.;
        for(int32 Attempt=0;Attempt<=Labels.Num()*2;++Attempt)
        {
            Offset=Attempt==0?0.:((Attempt+1)/2)*Step*(Attempt%2?1.:-1.);
            const FVector2D Shift(0,Offset);Placement=FBox2D(Base.Min+Shift,Base.Max+Shift);
            bool Overlaps=false;for(const FBox2D& Existing:OccupiedLabels)if(Placement.Intersect(Existing)){Overlaps=true;break;}
            if(!Overlaps)break;
        }
        OccupiedLabels.Add(Placement);
        Label->SetWorldLocation(Anchor-Camera->GetUpVector()*(Offset*Unit));
    }
}

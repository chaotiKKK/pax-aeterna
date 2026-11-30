#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "PaxSystemNavigationActor.generated.h"

class APaxGalaxyMapActor;
class UPaxCampaignSubsystem;
class UPrimitiveComponent;
class UStaticMeshComponent;
class UInstancedStaticMeshComponent;
class UTextRenderComponent;

/** Local, selectable representations of the focused system's actual graph edges. */
UCLASS()
class PAXGAME_API APaxSystemNavigationActor : public AActor
{
    GENERATED_BODY()
public:
    APaxSystemNavigationActor();
    void BuildFor(APaxGalaxyMapActor* Map, UPaxCampaignSubsystem* Campaign, int32 SystemId);
    int32 GetLinkedSystemForComponent(const UPrimitiveComponent* Component) const;
    bool GetNodeWorldPosition(int32 TargetSystemId, FVector& OutWorld) const;
    const TArray<int32>& GetLinkedSystemIds() const { return LinkedSystemIds; }
    static constexpr float NodeRadius = 5700.f;
protected:
    virtual void Tick(float DeltaSeconds) override;
private:
    UPROPERTY(VisibleAnywhere) TObjectPtr<USceneComponent> NavigationRoot;
    UPROPERTY(VisibleAnywhere) TObjectPtr<UInstancedStaticMeshComponent> Guides;
    UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> Nodes;
    UPROPERTY() TArray<TObjectPtr<UTextRenderComponent>> Labels;
    TArray<int32> LinkedSystemIds;
    bool bPhysicalPresentation=false;
};

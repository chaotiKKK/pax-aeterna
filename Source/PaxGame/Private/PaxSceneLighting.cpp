#include "PaxSceneLighting.h"

#include "Components/DirectionalLightComponent.h"
#include "Components/SkyLightComponent.h"
#include "Engine/DirectionalLight.h"
#include "Engine/SkyLight.h"
#include "Engine/World.h"
#include "EngineUtils.h"

namespace
{
	const FName RigTag(TEXT("PaxLighting.Rig"));
	const FName FillTag(TEXT("PaxLighting.Fill"));
	const FName RimTag(TEXT("PaxLighting.Rim"));

	UDirectionalLightComponent* EnsureFill(ADirectionalLight* Owner, const FName Role, const FName ObjectName)
	{
		TArray<UDirectionalLightComponent*> Lights;
		Owner->GetComponents(Lights);
		for (UDirectionalLightComponent* Light : Lights)
		{
			if (IsValid(Light) && Light->ComponentTags.Contains(Role)) { return Light; }
		}
		UDirectionalLightComponent* Light = NewObject<UDirectionalLightComponent>(Owner, ObjectName);
		if (Light)
		{
			Owner->AddInstanceComponent(Light);
			Light->ComponentTags.Add(Role);
			Light->SetupAttachment(Owner->GetRootComponent());
		}
		return Light;
	}

	void Configure(UDirectionalLightComponent* Light, float Intensity, const FLinearColor& Color,
		const FRotator& Rotation, bool bKey)
	{
		if (!Light) { return; }
		Light->SetMobility(EComponentMobility::Movable);
		Light->SetIntensity(Intensity);
		Light->SetLightColor(Color);
		Light->SetCastShadows(bKey);
		Light->SetAtmosphereSunLight(bKey);
		Light->SetForwardShadingPriority(bKey ? 10 : 0);
		Light->SetWorldRotation(Rotation);
		if (!Light->IsRegistered()) { Light->RegisterComponent(); }
	}
}

FPaxSceneLights PaxSceneLighting::EnsureForWorld(UWorld* World)
{
	FPaxSceneLights Lights;
	if (!World) { return Lights; }
	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;

	ADirectionalLight* Owner = nullptr;
	for (TActorIterator<ADirectionalLight> It(World); It; ++It)
	{
		if (!Owner) { Owner = *It; }
		if (It->Tags.Contains(RigTag)) { Owner = *It; break; }
	}
	if (!Owner)
	{
		Owner = World->SpawnActor<ADirectionalLight>(ADirectionalLight::StaticClass(),
			FVector(0.0f, 0.0f, 20000.0f), FRotator::ZeroRotator, Params);
	}
	if (Owner)
	{
		Owner->Tags.AddUnique(RigTag);
		Lights.Key = Cast<UDirectionalLightComponent>(Owner->GetLightComponent());
		Lights.Fill = EnsureFill(Owner, FillTag, TEXT("PaxFillLight"));
		Lights.Rim = EnsureFill(Owner, RimTag, TEXT("PaxRimLight"));
		// Direct fill remains reliable even when the captured sky is mostly black space.
		// A stronger cool fill and rim outline the silhouette of hulls against black
		// space and keep dark plating readable during close combat.
		Configure(Lights.Key, 23.0f, FLinearColor(1.0f, 0.94f, 0.86f), FRotator(-35.0f, 200.0f, 0.0f), true);
		Configure(Lights.Fill, 13.0f, FLinearColor(0.55f, 0.72f, 1.0f), FRotator(-25.0f, 215.0f, 0.0f), false);
		Configure(Lights.Rim, 22.0f, FLinearColor(0.78f, 0.88f, 1.0f), FRotator(-20.0f, 150.0f, 0.0f), false);
	}

	ASkyLight* Sky = nullptr;
	if (TActorIterator<ASkyLight> It(World); It) { Sky = *It; }
	const bool bNewSky = Sky == nullptr;
	if (bNewSky)
	{
		Sky = World->SpawnActor<ASkyLight>(ASkyLight::StaticClass(), FVector::ZeroVector, FRotator::ZeroRotator, Params);
	}
	if (Sky)
	{
		Lights.Sky = Sky->GetLightComponent();
		if (Lights.Sky)
		{
			const bool bCaptureSettingsChanged = Lights.Sky->SourceType != ESkyLightSourceType::SLS_CapturedScene
				|| Lights.Sky->bLowerHemisphereIsBlack;
			Lights.Sky->SetMobility(EComponentMobility::Movable);
			Lights.Sky->SourceType = ESkyLightSourceType::SLS_CapturedScene;
			Lights.Sky->bLowerHemisphereIsBlack = false;
			Lights.Sky->SetIntensity(2.1f);
			Lights.Sky->SetLightColor(FLinearColor(0.45f, 0.58f, 0.82f));
			if (bNewSky || bCaptureSettingsChanged) { Lights.Sky->RecaptureSky(); }
		}
	}
	return Lights;
}

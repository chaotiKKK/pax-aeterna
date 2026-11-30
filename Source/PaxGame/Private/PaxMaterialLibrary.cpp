#include "PaxMaterialLibrary.h"

#include "Engine/Engine.h"
#include "Logging/LogMacros.h"
#include "MaterialDomain.h"
#include "MaterialExpressionIO.h"
#include "Materials/Material.h"
#include "Materials/MaterialExpressionVectorParameter.h"
#include "Materials/MaterialInstanceConstant.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "SceneTypes.h"
#include "UObject/UObjectGlobals.h"

namespace
{
	// Engine-Ressource: unlit, in jedem Build (auch ohne Editor) vorhanden.
	const TCHAR* EngineEmissiveMaterialPath = TEXT("/Engine/EngineMaterials/EmissiveMeshMaterial.EmissiveMeshMaterial");
}

UMaterialInterface* UPaxMaterialLibrary::CreateEmissiveMaterial(UObject* Outer, FName ColorParamName)
{
	// 1. Bevorzugt: Engine-Emissive-Material als Elternmaterial. Es ist unlit und
	//    enthaelt den Vektor-Parameter "Color"; funktioniert in Development/Shipping.
	if (UMaterialInterface* EngineParent = LoadObject<UMaterialInterface>(nullptr, EngineEmissiveMaterialPath))
	{
		return EngineParent;
	}

	// 2. Fallback: eigenes UMaterial (nur WITH_EDITOR vollstaendig angebunden).
	UMaterial* Material = NewObject<UMaterial>(Outer);
	if (Material == nullptr)
	{
		UE_LOG(LogTemp, Error, TEXT("PaxMaterialLibrary: Fallback-Material konnte nicht erstellt werden"));
		return nullptr;
	}
	Material->MaterialDomain = MD_Surface;
	Material->SetShadingModel(MSM_Unlit);

	UMaterialExpressionVectorParameter* ColorParam = NewObject<UMaterialExpressionVectorParameter>(Material);
	ColorParam->ParameterName = ColorParamName;
	ColorParam->DefaultValue = FLinearColor::White;
#if WITH_EDITOR
	Material->GetExpressionCollection().AddExpression(ColorParam);
	// UE 5.8 (MIR): Emissive-Eingang ueber GetExpressionInputForProperty holen.
	FExpressionInput* EmissiveInput = Material->GetExpressionInputForProperty(MP_EmissiveColor);
	if (EmissiveInput != nullptr)
	{
		EmissiveInput->Connect(0, ColorParam);
	}
	else
	{
		UE_LOG(LogTemp, Warning, TEXT("PaxMaterialLibrary: EmissiveColor-Eingang nicht gefunden (Farbe bleibt weiss)"));
	}
	Material->PostEditChange();
#endif

	UE_LOG(LogTemp, Warning, TEXT("PaxMaterialLibrary: Engine-Emissive-Material nicht verfuegbar - Fallback aktiv"));
	return Material;
}

UMaterialInstanceDynamic* UPaxMaterialLibrary::CreateEmissiveInstance(UObject* Outer, UMaterialInterface* Parent, const FLinearColor& Color, FName ColorParamName)
{
	if (Parent == nullptr)
	{
		return nullptr;
	}

	// Parent muss ein echtes UMaterial oder eine UMaterialInstanceConstant sein;
	// eine MID als Parent ist ungueltig (LogMaterial-Warnung, kein Material).
	UMaterialInterface* ValidParent = Cast<UMaterial>(Parent);
	if (ValidParent == nullptr)
	{
		ValidParent = Cast<UMaterialInstanceConstant>(Parent);
	}
	if (ValidParent == nullptr)
	{
		UE_LOG(LogTemp, Warning, TEXT("PaxMaterialLibrary: Parent ist kein gueltiges Elternmaterial (MID?)"));
		return nullptr;
	}

	UMaterialInstanceDynamic* Instance = UMaterialInstanceDynamic::Create(ValidParent, Outer);
	if (Instance != nullptr)
	{
		// Das Engine-Emissive-Material nutzt den Parameter "Color"; der eigene
		// Fallback nutzt den uebergebenen Namen. Beide setzen, damit die Farbe
		// unabhaengig vom Elternmaterial greift.
		Instance->SetVectorParameterValue(ColorParamName, Color);
		Instance->SetVectorParameterValue(TEXT("Color"), Color);
	}
	return Instance;
}

UMaterialInstanceDynamic* UPaxMaterialLibrary::CreateEmissiveMID(UObject* Outer, const FLinearColor& Color, FName ColorParamName)
{
	UMaterialInterface* Parent = CreateEmissiveMaterial(Outer, ColorParamName);
	return CreateEmissiveInstance(Outer, Parent, Color, ColorParamName);
}

UMaterialInterface* UPaxMaterialLibrary::LoadMaster(const TCHAR* Name)
{
	const FString Path = FString::Printf(TEXT("/Game/Pax/Materials/%s.%s"), Name, Name);
	return LoadObject<UMaterialInterface>(nullptr, *Path);
}

UMaterialInstanceDynamic* UPaxMaterialLibrary::CreateHullInstance(UObject* Outer, const FLinearColor& Base, const FLinearColor& Accent, int32 Style)
{
	const TCHAR* MaterialName = Style == 1 ? TEXT("M_PaxOrganic") : Style == 2 ? TEXT("M_PaxCrystal") : TEXT("M_PaxHull");
	if (UMaterialInterface* Master = LoadMaster(MaterialName))
	{
		if (UMaterialInstanceDynamic* MID = UMaterialInstanceDynamic::Create(Master, Outer))
		{
			MID->SetVectorParameterValue(TEXT("BaseColor"), Base);
			MID->SetVectorParameterValue(TEXT("AccentColor"), Accent);
			MID->SetVectorParameterValue(TEXT("Color"), Base);
			MID->SetVectorParameterValue(TEXT("Accent"), Accent);
			return MID;
		}
	}
	return CreateEmissiveMID(Outer, Accent, TEXT("Color"));
}

UMaterialInstanceDynamic* UPaxMaterialLibrary::CreatePlanetInstance(UObject* Outer, int32 WorldType)
{
	// Fels / Ozean / Gas: je zwei Farben + Glow (Spec §3.1 Nebel-/Weltpalette).
	const FLinearColor Colors[3][2] = {
		{ FLinearColor(0.16f, 0.11f, 0.08f), FLinearColor(0.62f, 0.45f, 0.30f) },
		{ FLinearColor(0.01f, 0.06f, 0.14f), FLinearColor(0.12f, 0.42f, 0.82f) },
		{ FLinearColor(0.35f, 0.20f, 0.10f), FLinearColor(0.90f, 0.72f, 0.42f) }
	};
	const int32 Index = FMath::Clamp(WorldType, 0, 2);

	if (UMaterialInterface* Master = LoadMaster(TEXT("M_PaxPlanet")))
	{
		if (UMaterialInstanceDynamic* MID = UMaterialInstanceDynamic::Create(Master, Outer))
		{
			MID->SetVectorParameterValue(TEXT("ColorA"), Colors[Index][0]);
			MID->SetVectorParameterValue(TEXT("ColorB"), Colors[Index][1]);
			MID->SetScalarParameterValue(TEXT("Glow"), 0.0f);
			MID->SetScalarParameterValue(TEXT("PlanetType"), static_cast<float>(Index));
			return MID;
		}
	}
	return CreateEmissiveMID(Outer, Colors[Index][1], TEXT("Color"));
}

UMaterialInstanceDynamic* UPaxMaterialLibrary::CreateStarInstance(UObject* Outer, const FLinearColor& Color, float Intensity)
{
	if (UMaterialInterface* Master = LoadMaster(TEXT("M_PaxStar")))
	{
		if (UMaterialInstanceDynamic* MID = UMaterialInstanceDynamic::Create(Master, Outer))
		{
			MID->SetVectorParameterValue(TEXT("Color"), Color);
			MID->SetScalarParameterValue(TEXT("Intensity"), Intensity);
			return MID;
		}
	}
	return CreateEmissiveMID(Outer, Color, TEXT("Color"));
}

UMaterialInstanceDynamic* UPaxMaterialLibrary::CreateNebulaInstance(UObject* Outer, const FLinearColor& Color, float Density)
{
	if (UMaterialInterface* Master = LoadMaster(TEXT("M_PaxNebula")))
	{
		if (UMaterialInstanceDynamic* MID = UMaterialInstanceDynamic::Create(Master, Outer))
		{
			MID->SetVectorParameterValue(TEXT("Color"), Color);
			MID->SetScalarParameterValue(TEXT("Density"), Density);
			return MID;
		}
	}
	return CreateEmissiveMID(Outer, Color, TEXT("Color"));
}

UMaterialInstanceDynamic* UPaxMaterialLibrary::CreateRouteInstance(UObject* Outer, const FLinearColor& Color, float Speed)
{
	if (UMaterialInterface* Master = LoadMaster(TEXT("M_PaxRoute")))
	{
		if (UMaterialInstanceDynamic* MID = UMaterialInstanceDynamic::Create(Master, Outer))
		{
			MID->SetVectorParameterValue(TEXT("Color"), Color);
			MID->SetScalarParameterValue(TEXT("Speed"), Speed);
			return MID;
		}
	}
	return CreateEmissiveMID(Outer, Color, TEXT("Color"));
}

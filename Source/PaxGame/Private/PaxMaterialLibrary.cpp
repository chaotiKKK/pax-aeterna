#include "PaxMaterialLibrary.h"

#include "Engine/Engine.h"
#include "Logging/LogMacros.h"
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
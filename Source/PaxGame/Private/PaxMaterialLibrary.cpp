#include "PaxMaterialLibrary.h"

#include "Engine/Engine.h"
#include "Logging/LogMacros.h"
#include "MaterialExpressionIO.h"
#include "Materials/Material.h"
#include "Materials/MaterialExpressionVectorParameter.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "SceneTypes.h"
#include "UObject/UObjectGlobals.h"

namespace
{
	// Engine-Ressource: unlit, unfaechernd, in jedem Build (auch ohne Editor) da.
	const TCHAR* EngineEmissiveMaterialPath = TEXT("/Engine/EngineMaterials/EmissiveMeshMaterial.EmissiveMeshMaterial");
}

UMaterialInterface* UPaxMaterialLibrary::CreateEmissiveMaterial(UObject* Outer, FName ColorParamName)
{
	// 1. Bevorzugt: MID des Engine-Emissive-Materials. Das Material ist unlit und
	//    funktioniert in Development/Shipping (kein WITH_EDITOR noetig).
	if (UMaterialInterface* EngineParent = LoadObject<UMaterialInterface>(nullptr, EngineEmissiveMaterialPath))
	{
		if (UMaterialInstanceDynamic* EngineMID = UMaterialInstanceDynamic::Create(EngineParent, Outer))
		{
			EngineMID->SetVectorParameterValue(ColorParamName, FLinearColor::White);
			return EngineMID;
		}
	}

	// 2. Fallback: eigenes Material (nur im Editor vollstaendig angebunden).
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

	UMaterialInstanceDynamic* Instance = UMaterialInstanceDynamic::Create(Parent, Outer);
	if (Instance != nullptr)
	{
		Instance->SetVectorParameterValue(ColorParamName, Color);
	}
	return Instance;
}

UMaterialInstanceDynamic* UPaxMaterialLibrary::CreateEmissiveMID(UObject* Outer, const FLinearColor& Color, FName ColorParamName)
{
	UMaterialInterface* Parent = CreateEmissiveMaterial(Outer, ColorParamName);
	return CreateEmissiveInstance(Outer, Parent, Color, ColorParamName);
}
#include "PaxMaterialLibrary.h"

#include "Logging/LogMacros.h"
#include "MaterialExpressionIO.h"
#include "Materials/Material.h"
#include "Materials/MaterialExpressionVectorParameter.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "SceneTypes.h"

UMaterialInterface* UPaxMaterialLibrary::CreateEmissiveMaterial(UObject* Outer, FName ColorParamName)
{
	UMaterial* Material = NewObject<UMaterial>(Outer);
	Material->MaterialDomain = MD_Surface;
	// UE 5.8: UMaterial::ShadingModel ist privat, der Zugriff laeuft ueber den Setter.
	Material->SetShadingModel(MSM_Unlit);

	UMaterialExpressionVectorParameter* ColorParam = NewObject<UMaterialExpressionVectorParameter>(Material);
	ColorParam->ParameterName = ColorParamName;
	ColorParam->DefaultValue = FLinearColor::White;
#if WITH_EDITOR
	// GetExpressionCollection ist Editor-only (UE 5.8): ohne WITH_EDITOR bleibt der Parameter ungenutzt.
	Material->GetExpressionCollection().AddExpression(ColorParam);
#endif

#if WITH_EDITOR
	// UE 5.8 (MIR): Die Root-Eingaenge haengen nicht mehr an
	// GetExpressionCollection().RootCollection.Entries (dieses Member existiert nicht mehr).
	// Der Emissive-Eingang kommt ueber GetExpressionInputForProperty (MaterialExpressionIO.h);
	// verbindet wird wie in UMaterialEditingLibrary::ConnectMaterialProperty ueber Input->Connect.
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
#else
	// Ohne WITH_EDITOR ist keine Emissive-Anbindung moeglich: Material bleibt weiss
	// (Fallback laut Plan – rein visuell, Tests haengen nicht an der Farbe).
	UE_LOG(LogTemp, Warning, TEXT("PaxMaterialLibrary: ohne WITH_EDITOR keine Emissive-Anbindung (Farbe bleibt weiss)"));
#endif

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

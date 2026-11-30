#include "PaxShipVisualCatalog.h"
#include "FPaxCampaign.h"
#include "PaxCampaignStyleRecipes.generated.inl"

namespace
{
	FString ObjectPath(const FString& Package)
	{
		int32 Slash = INDEX_NONE;
		Package.FindLastChar(TEXT('/'), Slash);
		return Package + TEXT(".") + Package.Mid(Slash + 1);
	}

	FTransform At(double X, double Y, double Z)
	{
		return FTransform(FRotator::ZeroRotator, FVector(X, Y, Z), FVector::OneVector);
	}
}

FString FPaxShipVisualCatalog::OptionalHullAssetPath(int32 HullId)
{
	const TCHAR* Suffix=nullptr;
	switch(HullId)
	{
	case 3010: return ObjectPath(TEXT("/Game/Pax/Meshy/CruisersAndRaid/SM_MeshyCruiser_Terran"));
	case 3053: return ObjectPath(TEXT("/Game/Pax/Meshy/CruisersAndRaid/SM_MeshyCruiser_Organic"));
	case 3028: return ObjectPath(TEXT("/Game/Pax/Meshy/CruisersAndRaid/SM_MeshyCruiser_Crystalline"));
	case 3007: return ObjectPath(TEXT("/Game/Pax/Meshy/TrafficAndArks/SM_MeshyArk_Terran"));
	case 3050: return ObjectPath(TEXT("/Game/Pax/Meshy/TrafficAndArks/SM_MeshyArk_Organic"));
	case 3030: return ObjectPath(TEXT("/Game/Pax/Meshy/TrafficAndArks/SM_MeshyArk_Crystalline"));
	case 3008: return ObjectPath(TEXT("/Game/Pax/Meshy/CommandShips/SM_MeshyCommand_Terran"));
	case 3043: return ObjectPath(TEXT("/Game/Pax/Meshy/CommandShips/SM_MeshyCommand_Organic"));
	case 3035: return ObjectPath(TEXT("/Game/Pax/Meshy/CommandShips/SM_MeshyCommand_Crystalline"));
	case 3009: Suffix=TEXT("Terran"); break;
	case 3051: Suffix=TEXT("Organic"); break;
	case 3034: Suffix=TEXT("Crystalline"); break;
	default: return {};
	}
	return ObjectPath(FString(TEXT("/Game/Pax/Generated/Meshy/VisualOverhaul_20261127/Meshes/SM_MeshyCorvette_"))+Suffix);
}

FString FPaxShipVisualCatalog::OptionalModuleAssetPath(int32 ModuleId, int32 Style)
{
	if (Style != 0 || ModuleId < 20000) { return {}; }
	const auto* Definition = FPaxCampaignCatalog::Module(ModuleId);
	if (!Definition || Definition->Kind != EPaxCampaignModuleKind::Weapon || Definition->Family != "kinetik") { return {}; }
	return ObjectPath(TEXT("/Game/Pax/Meshy/CruisersAndRaid/SM_MeshyTurret_Kinetic"));
}

bool FPaxShipVisualCatalog::GetHull(int32 HullId, FPaxHullVisualRecipe& OutRecipe)
{
	OutRecipe = FPaxHullVisualRecipe();
	OutRecipe.HullId = HullId;
	if (HullId >= 3000)
	{
		const auto* Definition = FPaxCampaignCatalog::Hull(HullId);
		if (!Definition) { return false; }
		const int32 Style = Definition->RaceKey == "organisch" ? 1 : Definition->RaceKey == "kristallin" ? 2 : 0;
		return PaxCampaignStyleRecipes::GetHull(UTF8_TO_TCHAR(Definition->Key.c_str()), Style, OutRecipe);
	}
	FString Name;
	switch (HullId)
	{
	case 1:
		OutRecipe.AssetPath = TEXT("/Game/Pax/Ships/ARK_01.ARK_01");
		OutRecipe.CoreTransformCm = At(200, 0, -82);
		return true;
	case 2:
		Name = TEXT("CRV_Lance_Hull_01");
		OutRecipe.HardpointsCm = { At(180, 0, 106), At(-540, 0, 100) };
		OutRecipe.CoreTransformCm = At(0, 0, -140);
		break;
	case 3:
		Name = TEXT("CRL_Vigil_Hull_01");
		OutRecipe.HardpointsCm = { At(340, 0, 173), At(-810, 0, 188), At(-40, 260, 107), At(-40, -260, 107) };
		OutRecipe.CoreTransformCm = At(0, 0, -190);
		break;
	case 4:
		Name = TEXT("LNS_Vigil_Hull_01");
		OutRecipe.HardpointsCm = { At(-600, 265, 168), At(-600, -265, 168), At(0, 265, 168),
			At(0, -265, 168), At(600, 265, 168), At(600, -265, 168) };
		OutRecipe.CoreTransformCm = At(0, 0, -210);
		break;
	case 5:
		Name = TEXT("FLG_Aegis_01");
		OutRecipe.HardpointsCm = { At(-800, 340, 150), At(-800, -340, 150), At(-200, 340, 150),
			At(-200, -340, 150), At(400, 340, 150), At(400, -340, 150), At(900, 340, 150), At(900, -340, 150) };
		OutRecipe.CoreTransformCm = At(0, 0, -225);
		break;
	default:
		return false;
	}
	OutRecipe.AssetPath = ObjectPath(TEXT("/Game/Pax/Ships/Hulls/") + Name);
	return true;
}

bool FPaxShipVisualCatalog::GetModule(int32 ModuleId, FPaxModuleVisualRecipe& OutRecipe, int32 Style)
{
	OutRecipe = FPaxModuleVisualRecipe();
	OutRecipe.Id = ModuleId;
	if (ModuleId >= 20000)
	{
		const auto* Definition = FPaxCampaignCatalog::Module(ModuleId);
		if (!Definition) { return false; }
		FString Family = UTF8_TO_TCHAR(Definition->Family.c_str());
		if (Family == TEXT("bombardement")) { Family = TEXT("bomber"); }
		if (Definition->Kind == EPaxCampaignModuleKind::Shield) { Family = TEXT("deflektor"); }
		else if (Definition->Kind == EPaxCampaignModuleKind::Armour) { Family = TEXT("panzerung"); }
		else if (Definition->Kind == EPaxCampaignModuleKind::Engine) { Family = TEXT("antrieb"); }
		else if (Definition->Kind == EPaxCampaignModuleKind::Command) { Family = TEXT("spezial"); }
		else if (Definition->Kind == EPaxCampaignModuleKind::Sensor) { Family = TEXT("sensoren"); }
		OutRecipe.AssetPath = PaxCampaignStyleRecipes::GetModulePath(Family, Style);
		OutRecipe.bWeapon = Definition->Kind == EPaxCampaignModuleKind::Weapon;
		OutRecipe.bFlagshipOnly = Definition->Kind == EPaxCampaignModuleKind::Command;
		if (OutRecipe.bWeapon) { OutRecipe.MuzzleOffsetCm = FVector(100, 0, 35); }
		return !OutRecipe.AssetPath.IsEmpty();
	}
	FString Name;
	switch (ModuleId)
	{
	case 1: Name = TEXT("MOD_Kinetic_01"); OutRecipe.bWeapon = true; OutRecipe.MuzzleOffsetCm = FVector(145, 0, 36); break;
	case 2: Name = TEXT("MOD_Ion_01"); OutRecipe.bWeapon = true; OutRecipe.MuzzleOffsetCm = FVector(200, 0, 42); break;
	case 3: Name = TEXT("MOD_Missile_01"); OutRecipe.bWeapon = true; OutRecipe.MuzzleOffsetCm = FVector(70, 0, 48); break;
	case 4: Name = TEXT("MOD_Shield_01"); break;
	case 5: Name = TEXT("MOD_Armour_01"); break;
	case 7: Name = TEXT("MOD_CommandArray_01"); OutRecipe.bFlagshipOnly = true; break;
	case 8: Name = TEXT("MOD_Sensor_01"); break;
	case 9: Name = TEXT("MOD_Engine_01"); break;
	default: return false;
	}
	OutRecipe.AssetPath = ObjectPath(TEXT("/Game/Pax/Ships/Modules/") + Name);
	return true;
}

bool FPaxShipVisualCatalog::GetCore(int32 CoreId, FPaxModuleVisualRecipe& OutRecipe, int32 Style)
{
	OutRecipe = FPaxModuleVisualRecipe();
	OutRecipe.Id = CoreId;
	if (CoreId >= 10000)
	{
		if (!FPaxCampaignCatalog::Core(CoreId)) { return false; }
		OutRecipe.AssetPath = PaxCampaignStyleRecipes::GetModulePath(TEXT("reaktor"), Style);
		return !OutRecipe.AssetPath.IsEmpty();
	}
	FString Name;
	switch (CoreId)
	{
	case 6: Name = TEXT("MOD_Core_Fusion_01"); break;
	case 10: Name = TEXT("MOD_Core_Advanced_01"); break;
	case 11: Name = TEXT("MOD_Core_Command_01"); break;
	default: return false;
	}
	OutRecipe.AssetPath = ObjectPath(TEXT("/Game/Pax/Ships/Modules/") + Name);
	return true;
}

bool FPaxShipVisualCatalog::Resolve(int32 HullId, int32 CoreId, const TArray<int32>& ModuleIds,
	FPaxResolvedShipVisual& OutRecipe, FString& OutError)
{
	OutError.Reset();
	FPaxHullVisualRecipe Hull;
	FPaxModuleVisualRecipe Core;
	if (!GetHull(HullId, Hull)) { OutError = TEXT("Unbekannter Schiffsrumpf."); return false; }
	const auto* Definition = FPaxCampaignCatalog::Hull(HullId);
	const int32 Style = Definition && Definition->RaceKey == "organisch" ? 1 : Definition && Definition->RaceKey == "kristallin" ? 2 : 0;
	if (!GetCore(CoreId, Core, Style)) { OutError = TEXT("Ein bekannter Reaktorkern muss separat gewaehlt sein."); return false; }
	if (ModuleIds.Num() > Hull.HardpointsCm.Num()) { OutError = TEXT("Der Entwurf hat mehr Module als Rumpfplaetze."); return false; }
	FPaxResolvedShipVisual Candidate;
	Candidate.HullId = HullId;
	Candidate.CoreId = CoreId;
	Candidate.Style = Style;
	Candidate.HullAssetPath = Hull.AssetPath;
	FPaxResolvedShipPart CorePart;
	CorePart.AssetPath = Core.AssetPath;
	CorePart.RelativeTransformCm = Hull.CoreTransformCm;
	CorePart.HardpointName = TEXT("Core");
	CorePart.ModuleId = CoreId;
	Candidate.Parts.Add(CorePart);
	for (int32 Index = 0; Index < ModuleIds.Num(); ++Index)
	{
		FPaxModuleVisualRecipe Module;
		if (!GetModule(ModuleIds[Index], Module, Style))
		{
			OutError = FString::Printf(TEXT("Modul %d besitzt keine gueltige Darstellung."), ModuleIds[Index]);
			return false;
		}
		if (Module.bFlagshipOnly && HullId != 5 && !(Definition && (Definition->Role == "Kapital" || Definition->Key == "sh_kommandoschiff"))) { OutError = TEXT("Das Kommandomodul gehoert auf ein Flaggschiff."); return false; }
		FPaxResolvedShipPart Part;
		Part.AssetPath = Module.AssetPath;
		Part.RelativeTransformCm = Hull.HardpointsCm[Index];
		Part.MuzzleOffsetCm = Module.MuzzleOffsetCm;
		Part.HardpointName = FName(*FString::Printf(TEXT("Slot%02d"), Index));
		Part.DesignSlotIndex = Index;
		Part.ModuleId = Module.Id;
		Part.bWeapon = Module.bWeapon;
		Candidate.Parts.Add(Part);
	}
	OutRecipe = MoveTemp(Candidate);
	return true;
}

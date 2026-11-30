#include "PaxAssetLibrary.h"

#include "Engine/AssetManager.h"
#include "Engine/StaticMesh.h"
#include "Engine/StreamableManager.h"
#include "FPaxCampaign.h"
#include "Materials/MaterialInterface.h"
#include "Misc/PackageName.h"
#include "UObject/SoftObjectPath.h"
#include "UObject/UObjectGlobals.h"

namespace
{
	TMap<int32,TWeakObjectPtr<UStaticMesh>> ShipCache,PlanetCache,AsteroidCache;
	TWeakObjectPtr<UStaticMesh> StationCache;
	TMap<FString,TWeakObjectPtr<UStaticMesh>> PhysicalMeshCache;
	TMap<FName,TWeakObjectPtr<UMaterialInterface>> OceanSurfaceCache;
	constexpr const TCHAR* MeshyGasGiantPath = TEXT("/Game/Pax/Generated/Meshy/SystemAssets_20261127/Meshes/SM_System_GasGiant_Meshy01.SM_System_GasGiant_Meshy01");
	constexpr const TCHAR* PlanetMeshNames[] = { TEXT("PLN_Rock_01"), TEXT("PLN_Ocean_01"), TEXT("PLN_Gas_01") };
#if WITH_DEV_AUTOMATION_TESTS
	TFunction<UStaticMesh*(const FString&)> PhysicalMeshTestLoader;
	TFunction<UMaterialInterface*(const FString&)> PhysicalMaterialTestLoader;
#endif

	UStaticMesh* LoadOptionalPhysicalMesh(const FString& Path)
	{
#if WITH_DEV_AUTOMATION_TESTS
		if(PhysicalMeshTestLoader)return PhysicalMeshTestLoader(Path);
#endif
		if(const auto* Cached=PhysicalMeshCache.Find(Path);Cached&&Cached->IsValid())return Cached->Get();
		UStaticMesh* Mesh=FindObject<UStaticMesh>(nullptr,*Path);
		// Optional imports are absent in old packages. Do not emit a missing-
		// object warning for every world; only load packages which really exist.
		if(!Mesh&&FPackageName::DoesPackageExist(FSoftObjectPath(Path).GetLongPackageName()))
			Mesh=LoadObject<UStaticMesh>(nullptr,*Path);
		if(Mesh)PhysicalMeshCache.Add(Path,Mesh);
		return Mesh;
	}
	FString UserAstralMeshPath(const FString& Name)
	{
		return FString::Printf(TEXT("/Game/Pax/UserAssets/20261117/Meshes/SM_User_%s.SM_User_%s"), *Name, *Name);
	}
	FString OceanSurfacePath(FName Variant)
	{
		const FString Name = TEXT("MI_Pax") + Variant.ToString();
		return TEXT("/Game/Pax/Materials/OceanWorlds/") + Name + TEXT(".") + Name;
	}
	FString UserPlanetCoreName(int32 WorldType, FName Variant)
	{
		if (WorldType == 1) return TEXT("Earth");
		if (Variant == TEXT("Saturn")) return TEXT("Saturn_Core");
		return Variant.ToString();
	}
	UMaterialInterface* LoadOceanSurface(FName Variant)
	{
		const FString Path=OceanSurfacePath(Variant);
#if WITH_DEV_AUTOMATION_TESTS
		if(PhysicalMaterialTestLoader)return PhysicalMaterialTestLoader(Path);
#endif
		if(const auto* Cached=OceanSurfaceCache.Find(Variant);Cached&&Cached->IsValid())return Cached->Get();
		UMaterialInterface* Material=FindObject<UMaterialInterface>(nullptr,*Path);
		if(!Material&&FPackageName::DoesPackageExist(FSoftObjectPath(Path).GetLongPackageName()))Material=LoadObject<UMaterialInterface>(nullptr,*Path);
		if(Material)
		{
#if WITH_EDITOR
			Material->EnsureIsComplete();
#endif
			OceanSurfaceCache.Add(Variant,Material);
		}
		return Material;
	}

	/** Kandidaten: erst der reine Name, dann die LOD0-Variante (je nach Import). */
	TArray<FString> Candidates(const FString& Folder, const FString& Name)
	{
		return {
			FString::Printf(TEXT("/Game/Pax/%s/%s.%s"), *Folder, *Name, *Name),
			FString::Printf(TEXT("/Game/Pax/%s/%s_LOD0.%s_LOD0"), *Folder, *Name, *Name)
		};
	}

	UStaticMesh* LoadFirst(const TArray<FString>& Paths)
	{
		for (const FString& Path : Paths)
		{
			if (UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr, *Path))
			{
				return Mesh;
			}
		}
		return nullptr;
	}
}

FString UPaxAssetLibrary::ShipMeshPath(int32 ShipClass)
{
	static const TCHAR* Names[] = { TEXT("CRV_Lance_01"), TEXT("CRL_Vigil_01"), TEXT("ARK_01") };
	if (ShipClass < 0 || ShipClass >= UE_ARRAY_COUNT(Names))
	{
		return FString();
	}
	return FString::Printf(TEXT("/Game/Pax/Ships/%s"), Names[ShipClass]);
}

UStaticMesh* UPaxAssetLibrary::LoadShipMesh(int32 ShipClass)
{
	static const TCHAR* Names[] = { TEXT("CRV_Lance_01"), TEXT("CRL_Vigil_01"), TEXT("ARK_01") };
	if (ShipClass < 0 || ShipClass >= UE_ARRAY_COUNT(Names))
	{
		return nullptr;
	}

	if (const TWeakObjectPtr<UStaticMesh>* Found = ShipCache.Find(ShipClass);Found&&Found->IsValid())
	{
		return Found->Get();
	}

	UStaticMesh* Mesh = LoadFirst(Candidates(TEXT("Ships"), Names[ShipClass]));
	ShipCache.Add(ShipClass, Mesh);
	return Mesh;
}

UStaticMesh* UPaxAssetLibrary::LoadPlanetMesh(int32 WorldType)
{
	if (WorldType < 0 || WorldType >= UE_ARRAY_COUNT(PlanetMeshNames))
	{
		return nullptr;
	}

	if (const TWeakObjectPtr<UStaticMesh>* Found = PlanetCache.Find(WorldType);Found&&Found->IsValid())
	{
		return Found->Get();
	}

	UStaticMesh* Mesh = LoadFirst(Candidates(TEXT("Planets"), PlanetMeshNames[WorldType]));
	PlanetCache.Add(WorldType, Mesh);
	return Mesh;
}

FName UPaxAssetLibrary::PlanetAppearanceVariant(int32 WorldType,int32 Seed,int32 SystemId,int32 PlanetId,double SolarNormalizedOrbit)
{
	// Unsigned parity is stable across platforms and never consumes a gameplay
	// RNG stream. Consecutive home gas identities 15/16 get both appearances.
	const bool Alternate=((uint32(Seed)^uint32(SystemId)^uint32(PlanetId))&1u)!=0;
	if(WorldType==1)
	{
		static const TCHAR* const OceanVariants[]={TEXT("OceanWorld_00"),TEXT("OceanWorld_01"),TEXT("OceanWorld_02"),TEXT("OceanWorld_03")};
		constexpr uint32 VariantCount=UE_ARRAY_COUNT(OceanVariants);
		// Each system has a seeded phase. Successive orbit identities advance through
		// the authored palette without assigning the same map to adjacent planets.
		uint32 Phase=uint32(Seed)^(uint32(SystemId)*0x9e3779b9u);
		Phase^=Phase>>16;
		Phase*=0x7feb352du;
		Phase^=Phase>>15;
		return OceanVariants[(Phase+uint32(PlanetId))%VariantCount];
	}
	if(WorldType==0)
	{
		// Authored appearance only: this threshold does not simulate geology,
		// alter planet class, or grant a new colonization/research capability.
		if(FMath::IsFinite(SolarNormalizedOrbit)&&SolarNormalizedOrbit>0.&&SolarNormalizedOrbit<.75)return TEXT("Lava");
		return Alternate?TEXT("Moon"):TEXT("Mars");
	}
	if(WorldType==2)return Alternate?TEXT("Saturn"):TEXT("Jupiter");
	return NAME_None;
}

FPaxPlanetAppearance UPaxAssetLibrary::LoadPhysicalPlanetAppearance(int32 WorldType,int32 Seed,int32 SystemId,int32 PlanetId,double SolarNormalizedOrbit)
{
	FPaxPlanetAppearance Result;Result.Variant=PlanetAppearanceVariant(WorldType,Seed,SystemId,PlanetId,SolarNormalizedOrbit);
	if(WorldType==1)
	{
		if(auto* Surface=LoadOceanSurface(Result.Variant))
		{
			if(auto* OceanSphere=LoadPlanetMesh(WorldType))
			{
				Result.CoreMesh=OceanSphere;
				Result.SurfaceMaterial=Surface;
				return Result;
			}
		}
	}
	if(WorldType==2&&Result.Variant==TEXT("Jupiter"))
	{
		// Optional presentation upgrade only. Keep the deterministic identity,
		// imported material slots and the legacy Jupiter/Saturn fallback chain.
		UStaticMesh* Mesh=LoadOptionalPhysicalMesh(MeshyGasGiantPath);
		if(Mesh&&FMath::IsFinite(Mesh->GetBounds().BoxExtent.GetMax())&&Mesh->GetBounds().BoxExtent.GetMax()>1.e-6)
		{
			Result.CoreMesh=Mesh;Result.bImportedCore=true;
			return Result;
		}
	}
	if(!Result.Variant.IsNone())
	{
		Result.CoreMesh=LoadOptionalPhysicalMesh(UserAstralMeshPath(UserPlanetCoreName(WorldType, Result.Variant)));
		Result.bImportedCore=Result.CoreMesh&&FMath::IsFinite(Result.CoreMesh->GetBounds().BoxExtent.GetMax())&&Result.CoreMesh->GetBounds().BoxExtent.GetMax()>1.e-6;
		if(Result.bImportedCore&&Result.Variant==TEXT("Saturn"))Result.RingsMesh=LoadOptionalPhysicalMesh(UserAstralMeshPath(TEXT("Saturn_Rings")));
	}
	if(!Result.bImportedCore){Result.CoreMesh=LoadPlanetMesh(WorldType);Result.RingsMesh=nullptr;}
	return Result;
}

UStaticMesh* UPaxAssetLibrary::LoadPhysicalStarMesh()
{
	UStaticMesh* Mesh=LoadOptionalPhysicalMesh(UserAstralMeshPath(TEXT("Sun")));
	return Mesh&&FMath::IsFinite(Mesh->GetBounds().BoxExtent.GetMax())&&Mesh->GetBounds().BoxExtent.GetMax()>1.e-6?Mesh:nullptr;
}

TSharedPtr<FStreamableHandle> UPaxAssetLibrary::RequestPhysicalSystemAssets(const FPaxCampaign& Campaign, int32 SystemId)
{
	const auto& State = Campaign.GetState();
	const auto* System = Campaign.FindSystem(SystemId);
	if (!System || State.Setup.PhysicalWorldVersion != 1) return nullptr;

	TArray<FSoftObjectPath> Paths;
	const auto QueueIfPresent = [&Paths](const FString& Path)
	{
		const FSoftObjectPath Asset(Path);
		if (Paths.Contains(Asset)) return true;
		if (!FPackageName::DoesPackageExist(Asset.GetLongPackageName())) return false;
		Paths.Add(Asset);
		return true;
	};
	QueueIfPresent(UserAstralMeshPath(TEXT("Sun")));
	const double LuminosityScale = FMath::Sqrt(FMath::Max(1.e-12, double(System->Physical.LuminositySolarMillionths) / PaxPhysicalWorld::Million));
	for (const auto& Planet : State.Planets)
	{
		const int32 Type = Planet.TypeId;
		if (Planet.SystemId != SystemId || Planet.bDestroyed || Type < 0 || Type >= UE_ARRAY_COUNT(PlanetMeshNames)) continue;
		const double AxisAU = double(Planet.Physical.Orbit.SemiMajorAxisAuMillionths) / PaxPhysicalWorld::Million;
		const FName Variant = PlanetAppearanceVariant(Type, State.Setup.Seed, SystemId, Planet.Id, AxisAU / LuminosityScale);
		const auto QueueStockPlanet = [&]()
		{
			for (const FString& Candidate : Candidates(TEXT("Planets"), PlanetMeshNames[Type]))
				if (QueueIfPresent(Candidate)) return true;
			return false;
		};
		if (Type == 1 && QueueIfPresent(OceanSurfacePath(Variant)) && QueueStockPlanet()) continue;
		if (Variant == TEXT("Jupiter") && QueueIfPresent(MeshyGasGiantPath)) continue;
		if (QueueIfPresent(UserAstralMeshPath(UserPlanetCoreName(Type, Variant))))
		{
			if (Variant == TEXT("Saturn")) QueueIfPresent(UserAstralMeshPath(TEXT("Saturn_Rings")));
			continue;
		}
		QueueStockPlanet();
	}
	return Paths.IsEmpty() ? nullptr : UAssetManager::GetStreamableManager().RequestAsyncLoad(
		MoveTemp(Paths), FStreamableDelegate(), FStreamableManager::DefaultAsyncLoadPriority, false, false, TEXT("Pax selected system"));
}

#if WITH_DEV_AUTOMATION_TESTS
void UPaxAssetLibrary::SetPhysicalPlanetMeshLoaderForTesting(TFunction<UStaticMesh*(const FString&)> Loader)
{
	PhysicalMeshTestLoader=MoveTemp(Loader);PhysicalMeshCache.Reset();
}
void UPaxAssetLibrary::SetPhysicalPlanetMaterialLoaderForTesting(TFunction<UMaterialInterface*(const FString&)> Loader)
{
	PhysicalMaterialTestLoader=MoveTemp(Loader);OceanSurfaceCache.Reset();
}
#endif

UStaticMesh* UPaxAssetLibrary::LoadStationMesh()
{
	if (StationCache.IsValid())
	{
		return StationCache.Get();
	}
	StationCache = LoadFirst(Candidates(TEXT("Station"), TEXT("STN_Ring_01")));
	return StationCache.Get();
}

UStaticMesh* UPaxAssetLibrary::LoadAsteroidMesh(int32 Index)
{
	if (const TWeakObjectPtr<UStaticMesh>* Found = AsteroidCache.Find(Index);Found&&Found->IsValid())
	{
		return Found->Get();
	}

	UStaticMesh* Mesh = nullptr;
	if (Index >= 0 && Index < 3)
	{
		const FString Name = FString::Printf(TEXT("AST_0%d"), Index + 1);
		Mesh = LoadFirst(Candidates(TEXT("Asteroids"), Name));
	}
	AsteroidCache.Add(Index, Mesh);
	return Mesh;
}

void UPaxAssetLibrary::ClearCache()
{
	ShipCache.Reset();PlanetCache.Reset();AsteroidCache.Reset();StationCache.Reset();PhysicalMeshCache.Reset();OceanSurfaceCache.Reset();
}

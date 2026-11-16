#include "PaxAssetLibrary.h"

#include "Engine/StaticMesh.h"
#include "UObject/UObjectGlobals.h"

namespace
{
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

	static TMap<int32, TWeakObjectPtr<UStaticMesh>> Cache;
	if (const TWeakObjectPtr<UStaticMesh>* Found = Cache.Find(ShipClass))
	{
		return Found->Get();
	}

	UStaticMesh* Mesh = LoadFirst(Candidates(TEXT("Ships"), Names[ShipClass]));
	Cache.Add(ShipClass, Mesh);
	return Mesh;
}

UStaticMesh* UPaxAssetLibrary::LoadPlanetMesh(int32 WorldType)
{
	static const TCHAR* Names[] = { TEXT("PLN_Rock_01"), TEXT("PLN_Ocean_01"), TEXT("PLN_Gas_01") };
	if (WorldType < 0 || WorldType >= UE_ARRAY_COUNT(Names))
	{
		return nullptr;
	}

	static TMap<int32, TWeakObjectPtr<UStaticMesh>> Cache;
	if (const TWeakObjectPtr<UStaticMesh>* Found = Cache.Find(WorldType))
	{
		return Found->Get();
	}

	UStaticMesh* Mesh = LoadFirst(Candidates(TEXT("Planets"), Names[WorldType]));
	Cache.Add(WorldType, Mesh);
	return Mesh;
}

UStaticMesh* UPaxAssetLibrary::LoadStationMesh()
{
	static TWeakObjectPtr<UStaticMesh> Cache;
	static bool bLoaded = false;
	if (bLoaded)
	{
		return Cache.Get();
	}
	Cache = LoadFirst(Candidates(TEXT("Station"), TEXT("STN_Ring_01")));
	bLoaded = true;
	return Cache.Get();
}

UStaticMesh* UPaxAssetLibrary::LoadAsteroidMesh(int32 Index)
{
	static TMap<int32, TWeakObjectPtr<UStaticMesh>> Cache;
	if (const TWeakObjectPtr<UStaticMesh>* Found = Cache.Find(Index))
	{
		return Found->Get();
	}

	UStaticMesh* Mesh = nullptr;
	if (Index >= 0 && Index < 3)
	{
		const FString Name = FString::Printf(TEXT("AST_0%d"), Index + 1);
		Mesh = LoadFirst(Candidates(TEXT("Asteroids"), Name));
	}
	Cache.Add(Index, Mesh);
	return Mesh;
}

void UPaxAssetLibrary::ClearCache()
{
	// Die Caches sind funktionslokal; ein Reload im laufenden Prozess ist nicht
	// noetig. Diese Funktion bleibt als expliziter Haken fuer Tests/Tools.
}

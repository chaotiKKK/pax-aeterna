#include "PaxEditorCommand.h"

#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "Logging/LogMacros.h"
#include "Misc/Paths.h"

#include "PaxScreenshotLibrary.h"

namespace
{
	// Anzahl der Stern-Platzhalter in der Graubild-Szene (Bootstrap).
	const int32 DefaultStarCount = 12;
	// Abstand des Sternenfelds zum Zentrum der Graubild-Szene.
	const float StarFieldRadius = 5000.0f;
}

TArray<AActor*> FPaxEditorCommand::SpawnedStars;

void FPaxEditorCommand::Bootstrap()
{
	UE_LOG(LogTemp, Log, TEXT("PaxEditor Bootstrap: Graubild-Szene wird initialisiert"));

	// Idempotenz: Stern-Platzhalter des vorherigen Bootstrap-Laufs entfernen.
	for (AActor* Star : SpawnedStars)
	{
		if (Star != nullptr)
		{
			Star->Destroy();
		}
	}
	SpawnedStars.Empty();

	UWorld* World = GWorld;
	if (World == nullptr)
	{
		UE_LOG(LogTemp, Error, TEXT("PaxEditor Bootstrap: keine World verfuegbar - Bootstrap abgebrochen"));
		return;
	}

	UE_LOG(LogTemp, Log, TEXT("PaxEditor Bootstrap: World '%s' fuer Graubild-Szene bereitgestellt"), *World->GetName());

	const float TwoPi = 6.283185307179586f;
	int32 SpawnedCount = 0;
	for (int32 Index = 0; Index < DefaultStarCount; ++Index)
	{
		const float Angle = TwoPi * static_cast<float>(Index) / static_cast<float>(DefaultStarCount);
		const float X = StarFieldRadius * static_cast<float>(FMath::Cos(Angle));
		const float Y = StarFieldRadius * static_cast<float>(FMath::Sin(Angle));
		const FVector Location(X, Y, 0.0f);

		AActor* Star = World->SpawnActor<AActor>(AActor::StaticClass(), Location, FRotator(0.0f, 0.0f, Angle), FActorSpawnParameters());
		if (Star != nullptr)
		{
			SpawnedStars.Add(Star);
			++SpawnedCount;
		}
	}

	UE_LOG(LogTemp, Log, TEXT("PaxEditor Bootstrap: %d Stern-Platzhalter angelegt"), SpawnedCount);
}

void FPaxEditorCommand::ScreenshotMap(const TArray<FString>& Args, UWorld* World)
{
	if (World == nullptr)
	{
		UE_LOG(LogTemp, Error, TEXT("PaxEditor MapScreenshot: keine World verfuegbar"));
		return;
	}

	FString Filename = FPaths::ProjectSavedDir();
	Filename += TEXT("Screenshots/Map.png");
	if (Args.Num() > 0 && Args[0].Len() > 0)
	{
		Filename = Args[0];
	}

	const bool bSaved = UPaxScreenshotLibrary::CaptureViewToPng(World, FVector(0.0f, 0.0f, 5000.0f), FRotator(90.0f, 0.0f, 0.0f), Filename);
	if (bSaved)
	{
		UE_LOG(LogTemp, Log, TEXT("PaxEditor MapScreenshot: Screenshot gespeichert: %s"), *Filename);
	}
	else
	{
		UE_LOG(LogTemp, Error, TEXT("PaxEditor MapScreenshot: Screenshot fehlgeschlagen"));
	}
}

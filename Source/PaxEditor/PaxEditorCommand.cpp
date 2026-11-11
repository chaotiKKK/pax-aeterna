#include "PaxEditorCommand.h"

#include "Engine/Actor.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "GameFramework/GameplayStatics.h"
#include "Logging/LogTemp.h"

DECLARE_LOG_CATEGORY_EXTERN(LogPaxEditor, Log, All);

namespace
{
	// Anzahl der Stern-Platzhalter in der Graubild-Szene (Bootstrap).
	const int32 DefaultStarCount = 12;
	// Abstand des Sternenfelds zum Zentrum der Graubild-Szene.
	const float StarFieldRadius = 5000.0f;
}

bool FPaxEditorCommand::Bootstrap()
{
	UE_LOG(LogPaxEditor, Log, TEXT("PaxEditor Bootstrap: Graubild-Szene wird initialisiert"));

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
		UE_LOG(LogPaxEditor, Error, TEXT("PaxEditor Bootstrap: keine World verfuegbar - Bootstrap abgebrochen"));
		return false;
	}

	UE_LOG(LogPaxEditor, Log, TEXT("PaxEditor Bootstrap: World '%s' fuer Graubild-Szene bereitgestellt"), *World->GetName());

	const float TwoPi = 6.283185307179586f;
	int32 SpawnedCount = 0;
	for (int32 Index = 0; Index < DefaultStarCount; ++Index)
	{
		const float Angle = TwoPi * static_cast<float>(Index) / static_cast<float>(DefaultStarCount);
		const float X = StarFieldRadius * static_cast<float>(FMath::Cos(Angle));
		const float Y = StarFieldRadius * static_cast<float>(FMath::Sin(Angle));
		const FVector Location(X, Y, 0.0f);

		AActor* Star = UGameplayStatics::SpawnActor<AActor>(World, AActor::StaticClass(), Location, FRotator(0.0f, 0.0f, Angle), FActorSpawnParameters());
		if (Star != nullptr)
		{
			SpawnedStars.Add(Star);
			++SpawnedCount;
		}
	}

	UE_LOG(LogPaxEditor, Log, TEXT("PaxEditor Bootstrap: %d Stern-Platzhalter angelegt"), SpawnedCount);

	return SpawnedCount > 0;
}

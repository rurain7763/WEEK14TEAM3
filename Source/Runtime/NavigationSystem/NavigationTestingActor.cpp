#include "EnginePCH.h"
#include "NavigationTestingActor.h"
#include "NavigationSystem.h"
#include "NavMesh/NavMeshPath.h"
#include "Components/SceneComponent.h"
#include "Core/EngineLog.h"
#include "Engine/World.h"
#include "Render/LineBatcher.h"
#include "UObject/Casts.h"
#include "UObject/UObjectIterator.h"

namespace
{
	const char* ToString(const ENavigationQueryResult::Type Result)
	{
		switch (Result)
		{
		case ENavigationQueryResult::Success: return "Success";
		case ENavigationQueryResult::Fail:    return "Fail";
		case ENavigationQueryResult::Error:   return "Error";
		default:                              return "Invalid";
		}
	}
}

ANavigationTestingActor::ANavigationTestingActor()
{
	// 기즈모로 옮기려면 루트가 있어야 한다
	SetRootComponent(CreateDefaultSubobject<USceneComponent>("RootComponent"));
}

void ANavigationTestingActor::UpdatePathfinding()
{
	UWorld* World = GetWorld();
	UNavigationSystemV1* NavSys = World ? Cast<UNavigationSystemV1>(World->GetNavigationSystem()) : nullptr;
	if (NavSys == nullptr)
	{
		LastPath.reset();
		LastResult = ENavigationQueryResult::Error;
		return;
	}

	FPathFindingQuery Query;
	Query.StartLocation = GetActorLocation();
	Query.EndLocation = GoalLocation;
	Query.PathInstanceToFill = LastPath; // 같은 경로 객체를 다시 채운다

	const FPathFindingResult Result = NavSys->FindPathSync(Query);
	LastPath = Result.Path;
	LastResult = Result.Result;

	const FNavMeshPath* NavMeshPath = static_cast<const FNavMeshPath*>(LastPath.get());
	if (Result.IsSuccessful() && NavMeshPath)
	{
		KRS_LOG(Info, "NavigationTestingActor {}: {}{} - points {}, corridor polys {}, length {:.1f}",
		        GetName(), ToString(Result.Result), Result.IsPartial() ? " (partial)" : "",
		        NavMeshPath->PathPoints.Num(), NavMeshPath->PathCorridor.Num(), NavMeshPath->GetTotalPathLength());
		for (int32 i = 0; i < NavMeshPath->PathPoints.Num(); ++i)
		{
			const FVector& P = NavMeshPath->PathPoints[i].Location;
			KRS_LOG(Info, "  [{}] ({:.1f}, {:.1f}, {:.1f})", i, P.X, P.Y, P.Z);
		}
	}
	else
	{
		KRS_LOG(Info, "NavigationTestingActor {}: {}", GetName(), ToString(Result.Result));
	}
}

void ANavigationTestingActor::PostRegisterAllComponents()
{
	Super::PostRegisterAllComponents();
	UpdatePathfinding();
}

void ANavigationTestingActor::PostEditMove(const bool bFinished)
{
	Super::PostEditMove(bFinished);
	if (bFinished)
	{
		UpdatePathfinding();
	}
}

void ANavigationTestingActor::PostEditChangeProperty(const FProperty& Property)
{
	Super::PostEditChangeProperty(Property);
	if (Property.Name == "GoalLocation")
	{
		UpdatePathfinding();
	}
}

void ANavigationTestingActor::OnNavigationGenerationFinished(ANavigationData& NavData)
{
	(void)NavData;
	UpdatePathfinding();
}

void DrawNavigationTestingActors(UWorld* World, FLineBatcher* LineBatcher)
{
	if (!World || !LineBatcher)
	{
		return;
	}

	const FVector4 SuccessColor(1.f, 0.9f, 0.1f, 1.f);
	const FVector4 PartialColor(1.f, 0.5f, 0.05f, 1.f);
	const FVector4 FailColor(0.95f, 0.15f, 0.1f, 1.f);
	// NavMesh 면(DrawOffset 10cm)보다 조금 더 띄워 경로가 면에 묻히지 않게 한다
	const FVector Lift(0.f, 0.f, 20.f);

	for (TObjectIterator<ANavigationTestingActor> It; It; ++It)
	{
		ANavigationTestingActor* Actor = *It;
		if (!Actor || Actor->GetWorld() != World || !Actor->GetRootComponent())
		{
			continue;
		}

		// NavMesh가 바뀌어 낡은 경로는 그리기 전에 다시 찾는다
		if (Actor->GetLastPath() && !Actor->GetLastPath()->bUpToDate)
		{
			Actor->UpdatePathfinding();
		}

		const FNavPathSharedPtr& Path = Actor->GetLastPath();
		const bool bFound = Actor->GetLastResult() == ENavigationQueryResult::Success && Path && Path->IsValid();
		const FVector4 Color = !bFound ? FailColor : (Path->bIsPartial ? PartialColor : SuccessColor);

		LineBatcher->AddSphere(Actor->GetActorLocation(), 25.f, Color);
		LineBatcher->AddSphere(Actor->GoalLocation, 25.f, Color);

		if (!bFound)
		{
			LineBatcher->AddLine(Actor->GetActorLocation(), Actor->GoalLocation, FailColor);
			continue;
		}

		TArray<FVector> Points;
		Points.Reserve(Path->PathPoints.Num());
		for (const FNavPathPoint& Point : Path->PathPoints)
		{
			Points.Add(Point.Location + Lift);
			LineBatcher->AddSphere(Point.Location + Lift, 8.f, Color, 8);
		}
		LineBatcher->AddPath(Points, Color);
	}
}

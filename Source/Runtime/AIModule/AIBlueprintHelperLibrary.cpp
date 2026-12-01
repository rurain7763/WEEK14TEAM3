#include "EnginePCH.h"
#include "AIModule/AIBlueprintHelperLibrary.h"
#include "AIModule/PathFollowingComponent.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/Pawn.h"
#include "NavigationSystem/NavigationSystem.h"
#include "Engine/World.h"
#include "UObject/Casts.h"

UPathFollowingComponent* UAIBlueprintHelperLibrary::InitNavigationControl(APlayerController& Controller)
{
	for (UActorComponent* Component : Controller.GetComponents())
	{
		if (UPathFollowingComponent* PathFollowing = Cast<UPathFollowingComponent>(Component))
			return PathFollowing;
	}
	// 플레이 중에 붙이므로 AddComponent가 등록 · BeginPlay · Tick 등록까지 한다
	return Cast<UPathFollowingComponent>(Controller.AddComponent(UPathFollowingComponent::StaticClass(), FName("PathFollowingComponent")));
}

void UAIBlueprintHelperLibrary::SimpleMoveToLocation(APlayerController* Controller, const FVector& Goal)
{
	UWorld* World = Controller ? Controller->GetWorld() : nullptr;
	UNavigationSystemV1* NavSys = World ? Cast<UNavigationSystemV1>(World->GetNavigationSystem()) : nullptr;
	APawn* Pawn = Controller ? Controller->GetPawn() : nullptr;
	if (NavSys == nullptr || Pawn == nullptr)
		return;

	UPathFollowingComponent* PathFollowing = InitNavigationControl(*Controller);
	if (PathFollowing == nullptr)
		return;

	// UE와 같이 이동 요청은 한 번에 하나다. 새 클릭은 진행 중인 이동을 취소한다.
	PathFollowing->AbortMove();

	FPathFindingQuery Query;
	Query.StartLocation = Pawn->GetActorLocation();
	Query.EndLocation = Goal;
	const FPathFindingResult Result = NavSys->FindPathSync(Query);
	if (Result.IsSuccessful())
	{
		// 부분 경로(목표에 못 닿음)도 받는다. 갈 수 있는 가장 가까운 곳까지 간다.
		PathFollowing->RequestMove(Result.Path);
	}
}

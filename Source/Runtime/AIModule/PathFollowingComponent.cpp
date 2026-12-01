#include "EnginePCH.h"
#include "AIModule/PathFollowingComponent.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Components/SceneComponent.h"
#include "NavigationSystem/NavigationSystem.h"
#include "Engine/World.h"
#include "UObject/Casts.h"
#include "UObject/UObjectIterator.h"
#include <algorithm>

namespace
{
	// 경로 점은 NavMesh 바닥에 있고 Pawn 위치는 캡슐 중심이라 높이가 다르다. 도착 판정은 수평 거리로 한다.
	float Dist2D(const FVector& A, const FVector& B)
	{
		const float DX = A.X - B.X;
		const float DY = A.Y - B.Y;
		return std::sqrt(DX * DX + DY * DY);
	}
}

UPathFollowingComponent::UPathFollowingComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
}

bool UPathFollowingComponent::RequestMove(FNavPathSharedPtr InPath, float InAcceptanceRadius)
{
	if (Status != EPathFollowingStatus::Idle)
	{
		OnPathFinished(EPathFollowingResult::Aborted);
	}
	if (!InPath || !InPath->IsValid())
	{
		OnPathFinished(EPathFollowingResult::Invalid);
		return false;
	}

	Path = InPath;
	AcceptanceRadius = InAcceptanceRadius >= 0.0f ? InAcceptanceRadius : DefaultAcceptanceRadius;
	Status = EPathFollowingStatus::Moving;
	BlockSampleTime = 0.0f;
	if (const APawn* Pawn = GetControlledPawn())
		LastBlockSampleLocation = Pawn->GetActorLocation();
	// 0번 점은 질의 시작 위치(= 지금 Pawn 위치)라 0 → 1 구간부터 따라간다
	SetMoveSegment(0);
	return true;
}

void UPathFollowingComponent::AbortMove()
{
	if (Status != EPathFollowingStatus::Idle)
	{
		OnPathFinished(EPathFollowingResult::Aborted);
	}
}

void UPathFollowingComponent::TickComponent(float DeltaTime)
{
	Super::TickComponent(DeltaTime);
	if (Status != EPathFollowingStatus::Moving)
		return;

	APawn* Pawn = GetControlledPawn();
	if (Pawn == nullptr)
	{
		OnPathFinished(EPathFollowingResult::Aborted);
		return;
	}
	if (!RepathIfNeeded(*Pawn))
		return;

	if (UpdateBlockDetection(*Pawn, DeltaTime))
	{
		OnPathFinished(EPathFollowingResult::Blocked);
		return;
	}

	UpdatePathSegment(*Pawn, DeltaTime);
	if (Status == EPathFollowingStatus::Moving)
	{
		FollowPathSegment(*Pawn);
	}
}

APawn* UPathFollowingComponent::GetControlledPawn() const
{
	if (const APlayerController* PC = Cast<APlayerController>(GetOwner()))
		return PC->GetPawn();
	return Cast<APawn>(GetOwner());
}

void UPathFollowingComponent::SetMoveSegment(int32 SegmentStartIndex)
{
	MoveSegmentStartIndex = SegmentStartIndex;
	MoveSegmentEndIndex = SegmentStartIndex + 1;
}

void UPathFollowingComponent::UpdatePathSegment(const APawn& Pawn, float DeltaTime)
{
	const TArray<FNavPathPoint>& Points = Path->PathPoints;
	const FVector PawnLocation = Pawn.GetActorLocation();
	const bool bLastSegment = MoveSegmentEndIndex == Points.Num() - 1;

	// 중간 꺾임점은 몸 반경 안에 들어오거나 한 프레임 이동 거리보다 가까우면 지난 것으로 본다.
	// 그보다 작으면 벽 모서리의 점에 몸이 닿지 못해 그 자리에서 맴돈다.
	const USceneComponent* Root = Pawn.GetRootComponent();
	const float AgentRadius = Root ? Root->GetCollisionRadius() : 0.0f;
	const float StepDistance = Pawn.GetVelocity().Size() * DeltaTime;
	const float ReachRadius = bLastSegment ? AcceptanceRadius
	                                       : std::max({AcceptanceRadius, StepDistance, AgentRadius * MinAgentRadiusPct});
	if (Dist2D(PawnLocation, Points[MoveSegmentEndIndex].Location) > ReachRadius)
		return;

	if (bLastSegment)
	{
		OnPathFinished(EPathFollowingResult::Success);
	}
	else
	{
		SetMoveSegment(MoveSegmentEndIndex);
	}
}

void UPathFollowingComponent::FollowPathSegment(APawn& Pawn)
{
	// UE: bUseAccelerationForPaths면 MovementComp->RequestPathMove(방향)로 가속 입력을 넣는다.
	// Kurisu MovementComponent에는 그 진입점이 없어 같은 일을 하는 AddMovementInput을 쓴다.
	// 그래서 WASD와 똑같이 가속 · 마찰 · bOrientRotationToMovement가 그대로 적용된다.
	FVector Direction = Path->PathPoints[MoveSegmentEndIndex].Location - Pawn.GetActorLocation();
	Direction.Z = 0.0f;
	Direction = Direction.GetSafeNormal();
	if (Direction.Size() > 0.0f)
	{
		Pawn.AddMovementInput(Direction, 1.0f);
	}
}

void UPathFollowingComponent::OnPathFinished(EPathFollowingResult::Type Result)
{
	LastResult = Result;
	Status = EPathFollowingStatus::Idle;
	Path.reset();
	MoveSegmentStartIndex = 0;
	MoveSegmentEndIndex = 0;
}

bool UPathFollowingComponent::RepathIfNeeded(const APawn& Pawn)
{
	if (Path->bUpToDate)
		return true;

	UWorld* World = GetWorld();
	UNavigationSystemV1* NavSys = World ? Cast<UNavigationSystemV1>(World->GetNavigationSystem()) : nullptr;
	if (NavSys == nullptr)
	{
		OnPathFinished(EPathFollowingResult::Invalid);
		return false;
	}

	// 목표는 낡은 경로의 마지막 점이다. 시작은 지금 위치라 다시 0번 구간부터 따라간다.
	FPathFindingQuery Query;
	Query.NavData = Path->NavigationDataUsed;
	Query.StartLocation = Pawn.GetActorLocation();
	Query.EndLocation = Path->PathPoints[Path->PathPoints.Num() - 1].Location;
	Query.PathInstanceToFill = Path;
	const FPathFindingResult Result = NavSys->FindPathSync(Query);
	if (!Result.IsSuccessful() || !Result.Path->IsValid())
	{
		OnPathFinished(EPathFollowingResult::Invalid);
		return false;
	}
	Path = Result.Path;
	SetMoveSegment(0);
	return true;
}

bool UPathFollowingComponent::UpdateBlockDetection(const APawn& Pawn, float DeltaTime)
{
	if (!bUseBlockDetection)
		return false;

	BlockSampleTime += DeltaTime;
	if (BlockSampleTime < BlockDetectionInterval)
		return false;

	// 구간 하나의 시간 동안 수평으로 거의 못 움직였으면 막힌 것이다
	const FVector Location = Pawn.GetActorLocation();
	const bool bBlocked = Dist2D(Location, LastBlockSampleLocation) < BlockDetectionDistance;
	LastBlockSampleLocation = Location;
	BlockSampleTime = 0.0f;
	return bBlocked;
}

void DrawPathFollowingDebug(UWorld* World, FLineBatcher* LineBatcher)
{
	if (!World || !LineBatcher)
		return;

	for (TObjectIterator<UPathFollowingComponent> It; It; ++It)
	{
		const UPathFollowingComponent* PathFollowing = *It;
		if (!PathFollowing || PathFollowing->GetWorld() != World || PathFollowing->GetStatus() != EPathFollowingStatus::Moving)
			continue;
		if (const FNavPathSharedPtr& Path = PathFollowing->GetPath())
		{
			Path->DebugDraw(*LineBatcher, PathFollowing->GetCurrentPathIndex());
		}
	}
}

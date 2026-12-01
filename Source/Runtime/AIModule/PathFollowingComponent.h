#pragma once

#include "Components/ActorComponent.h"
#include "NavigationSystem/NavigationData.h"
#include "PathFollowingComponent.generated.h"

class APawn;
class UWorld;
class FLineBatcher;

// 월드에서 경로를 따라가는 중인 UPathFollowingComponent의 경로를 모두 그린다 (Show → Navigation)
void DrawPathFollowingDebug(UWorld* World, FLineBatcher* LineBatcher);

// UE: AIModule/Classes/Navigation/PathFollowingComponent.h
namespace EPathFollowingStatus
{
	enum Type : uint8
	{
		Idle,   // 따라갈 경로가 없다
		Moving, // 경로를 따라 움직이는 중
	};
}

namespace EPathFollowingResult
{
	enum Type : uint8
	{
		Success, // 마지막 점에 닿았다
		Blocked, // 한동안 거의 움직이지 못했다 (막힘 감지)
		Aborted, // 새 요청이나 직접 입력으로 취소됐다
		Invalid, // 경로가 없거나 다시 찾지 못했다
	};
}

// 받은 경로의 꺾임점을 하나씩 목표로 삼아 Pawn에 이동 입력을 넣는다.
// 길을 찾는 일은 하지 않는다. 경로는 밖(SimpleMoveToLocation)에서 FindPathSync로 구해 넘겨준다.
// 주인은 Controller다 (Pawn이 바뀌어도 이동 상태가 Controller에 남는다). Pawn에 직접 붙여도 동작한다.
UCLASS()
class UPathFollowingComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UPathFollowingComponent();

	// UE: RequestMove(const FAIMoveRequest&, FNavPathSharedPtr). 요청 구조체 대신 도착 반경만 받는다.
	// 진행 중인 이동은 Aborted로 끝내고 새 경로를 0번 구간부터 따라간다.
	bool RequestMove(FNavPathSharedPtr InPath, float InAcceptanceRadius = -1.0f);
	// 진행 중인 이동을 멈춘다. 경로는 버린다.
	void AbortMove();

	EPathFollowingStatus::Type GetStatus() const { return Status; }
	const FNavPathSharedPtr& GetPath() const { return Path; }
	// 지금 향하는 꺾임점 번호 (PathPoints 인덱스)
	int32 GetCurrentPathIndex() const { return MoveSegmentEndIndex; }
	EPathFollowingResult::Type GetLastResult() const { return LastResult; }

	virtual void TickComponent(float DeltaTime) override;

	// 마지막 점에 이만큼(수평 거리) 들어오면 도착이다. RequestMove에 음수를 넘기면 이 값을 쓴다
	UPROPERTY(EditAnywhere)
	float DefaultAcceptanceRadius = 10.0f;

	// UE: MinAgentRadiusPct. 중간 꺾임점은 Pawn 반경 × 이 값 안에 들어오면 지난 것으로 본다.
	// 꺾임점은 NavMesh 에이전트 반경만큼만 벽에서 떨어져 있어, 그보다 굵은 몸은 그 점에 정확히 닿지 못한다.
	UPROPERTY(EditAnywhere)
	float MinAgentRadiusPct = 1.1f;

	// UE: 막힘 감지. BlockDetectionInterval마다 위치를 재서 BlockDetectionDistance보다 덜 움직였으면 Blocked로 끝낸다.
	// 몸이 꺾임점에 닿지 못하는 자리(벽에 붙은 목표 등)에서 끝없이 제자리 달리기를 하지 않게 한다.
	UPROPERTY(EditAnywhere)
	bool bUseBlockDetection = true;
	UPROPERTY(EditAnywhere)
	float BlockDetectionDistance = 10.0f;
	UPROPERTY(EditAnywhere)
	float BlockDetectionInterval = 0.5f;

protected:
	// UE: 이동 입력을 받을 Pawn. 주인이 Controller면 그 Pawn, Pawn이면 자기 자신
	APawn* GetControlledPawn() const;
	// UE: SetMoveSegment. Start → Start+1 구간을 따라가기 시작한다
	void SetMoveSegment(int32 SegmentStartIndex);
	// UE: UpdatePathSegment. 구간 끝에 닿았으면 다음 구간으로 넘기거나 끝낸다
	void UpdatePathSegment(const APawn& Pawn, float DeltaTime);
	// UE: FollowPathSegment. 구간 끝 쪽으로 이동 입력을 넣는다
	void FollowPathSegment(APawn& Pawn);
	// UE: OnPathFinished. 상태를 Idle로 되돌리고 결과를 남긴다
	void OnPathFinished(EPathFollowingResult::Type Result);
	// NavMesh가 다시 만들어져 경로가 낡았으면(bUpToDate == false) 지금 위치에서 같은 목표로 다시 찾는다.
	// UE는 AAIController가 OnPathEvent(InvalidatedData)를 받아 repath하지만 Kurisu는 Controller 없이 여기서 한다.
	bool RepathIfNeeded(const APawn& Pawn);
	// UE: UpdateBlockDetection + IsBlocked. 막혔으면 true
	bool UpdateBlockDetection(const APawn& Pawn, float DeltaTime);

	FNavPathSharedPtr Path;
	int32 MoveSegmentStartIndex = 0;
	int32 MoveSegmentEndIndex = 0;
	float AcceptanceRadius = 10.0f;
	EPathFollowingStatus::Type Status = EPathFollowingStatus::Idle;
	EPathFollowingResult::Type LastResult = EPathFollowingResult::Success;
	FVector LastBlockSampleLocation = FVector::ZeroVector;
	float BlockSampleTime = 0.0f;
};

#pragma once

#include "GameFramework/PlayerController.h"
#include "TopDownPlayerController.generated.h"

// UE: TopDown 템플릿의 ATopDownPlayerController.
// 커서를 보이게 두고, 바닥을 클릭하면 그 자리까지 NavMesh 경로를 따라 걷는다 (AIController 없이 SimpleMoveToLocation).
UCLASS()
class ATopDownPlayerController : public APlayerController
{
	GENERATED_BODY()

public:
	ATopDownPlayerController();

	virtual void Tick(float DeltaTime) override;
	virtual void InputKey(int32 Key, bool bDown) override;

protected:
	// UE 템플릿: OnSetDestinationReleased → SimpleMoveToLocation. 커서 아래 바닥으로 이동을 요청한다
	void OnSetDestinationPressed();
	// 진행 중인 경로 이동을 멈춘다 (WASD로 직접 움직이기 시작할 때)
	void StopMovement();

	// 마지막으로 클릭한 바닥 위치
	FVector CachedDestination = FVector::ZeroVector;
};

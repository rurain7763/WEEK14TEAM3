#pragma once

#include "GameFramework/Character.h"
#include "TopDownCharacter.generated.h"

class USpringArmComponent;
class UCameraComponent;

// UE: TopDown 템플릿의 ATopDownCharacter.
// 카메라는 캐릭터 위에서 고정된 각도로 내려다보고, 몸은 움직이는 방향을 향해 돈다.
UCLASS()
class ATopDownCharacter : public ACharacter
{
	GENERATED_BODY()

public:
	ATopDownCharacter();

	// WASD 기준 방향. 몸이 이동 방향으로 돌기 때문에 몸 회전을 쓰면 앞이 계속 바뀐다. 고정된 카메라 Yaw를 쓴다.
	virtual FRotator GetMovementInputRotation() const override;

	USpringArmComponent* SpringArmComponent = nullptr;
	UCameraComponent* CameraComponent = nullptr;
};

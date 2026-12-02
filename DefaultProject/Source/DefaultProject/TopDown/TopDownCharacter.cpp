#include "EnginePCH.h"
#include "TopDown/TopDownCharacter.h"
#include "GameFramework/SpringArmComponent.h"
#include "Camera/CameraComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/CharacterMovementComponent.h"

ATopDownCharacter::ATopDownCharacter()
{
	SpringArmComponent = CreateDefaultSubobject<USpringArmComponent>("SpringArmComponent");
	SpringArmComponent->SetupAttachment(CapsuleComponent);
	// UE 템플릿: 팔은 캐릭터가 돌아도 따라 돌지 않는다 (SetUsingAbsoluteRotation). Kurisu는 Inherit 플래그로 같은 효과를 낸다.
	// Kurisu 피치는 아래가 +다 (FRotator::LookDirection). UE 템플릿의 -60과 같은 각도다.
	SpringArmComponent->SetRelativeRotation(FRotator(60.0f, 0.0f, 0.0f));
	// UE 템플릿은 800이다. 클릭할 수 있는 바닥이 넓게 보이도록 두 배로 띄운다.
	SpringArmComponent->TargetArmLength = 1600.0f;
	SpringArmComponent->bUsePawnControlRotation = false;
	SpringArmComponent->bInheritPitch = false;
	SpringArmComponent->bInheritYaw = false;
	SpringArmComponent->bInheritRoll = false;
	// 벽 뒤로 들어가도 카메라를 당기지 않는다. 위에서 내려다보는 시점이 흔들리지 않게 한다.
	SpringArmComponent->bDoCollisionTest = false;

	CameraComponent = CreateDefaultSubobject<UCameraComponent>("CameraComponent");
	CameraComponent->SetupAttachment(SpringArmComponent);
	CameraComponent->SetExternalInputManaged(true);
	CameraComponent->bUsePawnControlRotation = false;

	// UE 템플릿 값: 몸은 이동(가속) 방향으로 초당 640도까지 돈다
	CharacterMovementComponent->bOrientRotationToMovement = true;
	CharacterMovementComponent->RotationRate = FRotator(0.0f, 640.0f, 0.0f);
}

FRotator ATopDownCharacter::GetMovementInputRotation() const
{
	return FRotator(0.0f, SpringArmComponent->GetRelativeRotation().Yaw, 0.0f);
}

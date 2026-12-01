#include "EnginePCH.h"
#include "Engine/Level.h"
#include "Engine/LocalPlayer.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/Pawn.h"
#include "Camera/PlayerCameraManager.h"
#include "Engine/World.h"
#include "Camera/CameraShakeBase.h"
#include <cstring>
#include "GameFramework/DefaultPawn.h"

APlayerController::APlayerController()
    : ControlRotation(FRotator::Identitiy)
{
	PrimaryActorTick.bCanEverTick = true;
}

void APlayerController::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	ProcessPlayerInput(DeltaTime);
}

void APlayerController::ProcessPlayerInput(float DeltaTime)
{
	if (!Pawn)
		return;
	const float Forward = static_cast<float>(bKeyDown[static_cast<int32>(EKeyCode::W)]) -
	                      static_cast<float>(bKeyDown[static_cast<int32>(EKeyCode::S)]);
	const float Right = static_cast<float>(bKeyDown[static_cast<int32>(EKeyCode::D)]) -
	                    static_cast<float>(bKeyDown[static_cast<int32>(EKeyCode::A)]);

	Pawn->AddControllerYawInput(MouseAxisX * LookSensitivity);
	Pawn->AddControllerPitchInput(MouseAxisY * LookSensitivity);

	// ControlRotation 업데이트
	FRotator NewRotation = GetControlRotation();
	NewRotation.Yaw += MouseAxisX * LookSensitivity;
	NewRotation.Pitch = FMath::Clamp(NewRotation.Pitch + MouseAxisY * LookSensitivity, -89.9f, 89.9f);
	SetControlRotation(NewRotation);

	MouseAxisX = MouseAxisY = 0.0f;
	if (IsMoveInputIgnored())
		return;
	const FQuat Rotation = Pawn->GetMovementInputRotation().Quaternion();
	// UE와 같이 축 값(-1~1)만 넘긴다. DeltaTime은 입력을 소비해 실제로 움직이는 쪽(MovementComponent / Pawn Tick)이 곱한다.
	if (Forward != 0.0f)
		Pawn->AddMovementInput(Rotation.GetForwardVector(), Forward);
	if (Right != 0.0f)
		Pawn->AddMovementInput(Rotation.GetRightVector(), Right);
	if (Cast<ADefaultPawn>(Pawn))
	{
		const float Up = static_cast<float>(bKeyDown[static_cast<int32>(EKeyCode::E)]) -
		                 static_cast<float>(bKeyDown[static_cast<int32>(EKeyCode::Q)]);
		if (Up != 0.0f)
			Pawn->AddMovementInput(FVector(0, 0, 1), Up);
	}
}

void APlayerController::SetIgnoreMoveInput(bool bNewMoveInput)
{
	IgnoreMoveInput = bNewMoveInput ? IgnoreMoveInput + 1 : (std::max)(IgnoreMoveInput - 1, 0);
}

void APlayerController::PostInitializeComponents()
{
	Super::PostInitializeComponents();
	SpawnPlayerCameraManager();
}

void APlayerController::SetPlayer(ULocalPlayer* InPlayer)
{
	if (Player == InPlayer)
		return;
	if (Player)
		Player->SetPlayerController(nullptr);
	Player = InPlayer;
	if (Player)
	{
		Player->SetPlayerController(this);
		GetWorld()->GetPersistentLevel()->PushPendingAutoReceiveInput(this);
	}
}

void APlayerController::OnActorDestroyed(const AActor* Actor)
{
	if (StartSpot == Actor)
		StartSpot = nullptr;
	if (Pawn == Actor)
		UnPossess();
	if (PlayerCameraManager == Actor)
		PlayerCameraManager = nullptr;
}

void APlayerController::Destroyed()
{
	ClearInputState();
	UnPossess();
	SetPlayer(nullptr);

	APlayerCameraManager* CameraManager = PlayerCameraManager;
	PlayerCameraManager = nullptr;
	if (CameraManager)
		GetWorld()->DestroyActor(CameraManager);
	Super::Destroyed();
}

void APlayerController::Possess(APawn* InPawn)
{
	if (Pawn == InPawn)
		return;
	UnPossess();
	if (InPawn && InPawn->GetController())
		InPawn->GetController()->UnPossess();
	Pawn = InPawn;
	if (Pawn)
	{
		Pawn->PossessedBy(this);
		SetControlRotation(Pawn->GetActorRotation());
	}
	if (PlayerCameraManager)
		PlayerCameraManager->SetViewTarget(Pawn);
}

void APlayerController::UnPossess()
{
	if (Pawn)
		Pawn->UnPossessed();
	Pawn = nullptr;
	if (PlayerCameraManager)
		PlayerCameraManager->SetViewTarget(nullptr);
}

void APlayerController::InputKey(int32 Key, bool bDown)
{
	if (Key < 0 || Key >= 256)
		return;
	const bool bJustPressed = bDown && !bKeyDown[Key];
	bKeyDown[Key] = bDown;
	if (!bJustPressed || !PlayerCameraManager)
		return;

	if (Key == static_cast<int32>(EKeyCode::F6))
	{
		UClass* ShakeClass = UCameraShakeBase::StaticClass();
		auto* Settings = static_cast<UCameraShakeBase*>(
		    ShakeClass->GetDefaultObject());

		if (!Settings)
			return;

		// 새 Shake를 생성할 때 복사할 테스트용 기본 설정.
		Settings->Duration = 1.0f;
		Settings->BlendInTime = 0.05f;
		Settings->BlendOutTime = 0.3f;

		Settings->RotationPitch.Amplitude = 2.0f;
		Settings->RotationPitch.Frequency = 10.0f;

		Settings->RotationYaw.Amplitude = 1.0f;
		Settings->RotationYaw.Frequency = 13.0f;

		// 이전 테스트를 끊고 새로 실행한다.
		PlayerCameraManager->StopAllCameraShakes(true);
		PlayerCameraManager->StartCameraShake(ShakeClass, 1.0f);
	}
	else if (Key == static_cast<int32>(EKeyCode::F7))
	{
		PlayerCameraManager->StopAllCameraShakes(true);
	}
}

void APlayerController::InputAxis(EGameInputAxis Axis, float Delta)
{
	if (Axis == EGameInputAxis::MouseX)
		MouseAxisX += Delta;
	else if (Axis == EGameInputAxis::MouseY)
		MouseAxisY += Delta;
}

void APlayerController::ClearInputState()
{
	std::memset(bKeyDown, 0, sizeof(bKeyDown));
	MouseAxisX = MouseAxisY = 0.0f;
}
void APlayerController::SpawnPlayerCameraManager()
{
	// 중복생성방지
	if (PlayerCameraManager || !GetWorld())
		return;

	PlayerCameraManager = Cast<APlayerCameraManager>(GetWorld()->SpawnActor(
	    APlayerCameraManager::StaticClass(), NAME_None, nullptr, EObjectFlags::RF_Transient));
	if (PlayerCameraManager)
		PlayerCameraManager->InitializeFor(this);
}
void APlayerController::UpdateCameraManager(float DeltaTime)
{
	if (PlayerCameraManager)
	{
		PlayerCameraManager->UpdateCamera(DeltaTime);
	}
}

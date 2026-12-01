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
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Collision/HitResult.h"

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

	// 커서 모드에서는 마우스가 바닥을 가리키는 데 쓰이므로 시점을 돌리지 않는다.
	if (!bShowMouseCursor)
	{
		Pawn->AddControllerYawInput(MouseAxisX * LookSensitivity);
		Pawn->AddControllerPitchInput(MouseAxisY * LookSensitivity);

		FRotator NewRotation = GetControlRotation();
		NewRotation.Yaw += MouseAxisX * LookSensitivity;
		NewRotation.Pitch = FMath::Clamp(NewRotation.Pitch + MouseAxisY * LookSensitivity, -89.9f, 89.9f);
		SetControlRotation(NewRotation);
	}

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
	bMousePositionValid = false;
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

void APlayerController::SetMousePosition(float X, float Y, bool bValid)
{
	MousePositionX = X;
	MousePositionY = Y;
	bMousePositionValid = bValid;
}

bool APlayerController::GetMousePosition(float& OutX, float& OutY) const
{
	OutX = MousePositionX;
	OutY = MousePositionY;
	return bMousePositionValid;
}

bool APlayerController::DeprojectScreenPositionToWorld(float ScreenX, float ScreenY, FVector& OutWorldLocation, FVector& OutWorldDirection) const
{
	// 화면에 실제로 그려지는 시점은 PlayerCameraManager 캐시다 (FGameViewportClient::CalcSceneView와 같은 값)
	if (!PlayerCameraManager || !PlayerCameraManager->HasCameraCache() || !GEngine || !GetWorld())
		return false;
	const FWorldContext* Context = GEngine->GetWorldContextFromWorld(GetWorld());
	const FGameViewportClient* Viewport = Context ? Context->GameViewport.get() : nullptr;
	if (!Viewport || Viewport->GetWidth() == 0 || Viewport->GetHeight() == 0)
		return false;

	const float Width = static_cast<float>(Viewport->GetWidth());
	const float Height = static_cast<float>(Viewport->GetHeight());
	FMinimalViewInfo POV = PlayerCameraManager->GetCameraCachePOV();
	POV.AspectRatio = Width / Height;

	// 픽셀 → NDC(-1~1, y는 위가 +) → 가까운 면(z=0)과 먼 면(z=1)의 두 점을 월드로 되돌린다
	const float NDCX = 2.0f * ScreenX / Width - 1.0f;
	const float NDCY = 1.0f - 2.0f * ScreenY / Height;
	const FMatrix InvViewProjection = (POV.CalculateViewMatrix() * POV.CalculateProjectionMatrix()).Inverse();
	FVector4 Near = FVector4(NDCX, NDCY, 0.0f, 1.0f) * InvViewProjection;
	FVector4 Far = FVector4(NDCX, NDCY, 1.0f, 1.0f) * InvViewProjection;
	Near /= Near.W;
	Far /= Far.W;

	OutWorldLocation = FVector(Near.X, Near.Y, Near.Z);
	OutWorldDirection = (FVector(Far.X, Far.Y, Far.Z) - OutWorldLocation).GetSafeNormal();
	return true;
}

bool APlayerController::GetHitResultUnderCursor(ECollisionChannel TraceChannel, FHitResult& OutHit) const
{
	float MouseX = 0.0f, MouseY = 0.0f;
	FVector Origin, Direction;
	if (!GetMousePosition(MouseX, MouseY) || !DeprojectScreenPositionToWorld(MouseX, MouseY, Origin, Direction))
		return false;
	// UE HitResultTraceDistance 기본값
	constexpr float TraceDistance = 100000.0f;
	return GetWorld()->LineTraceSingleByChannel(OutHit, Origin, Origin + Direction * TraceDistance, TraceChannel);
}

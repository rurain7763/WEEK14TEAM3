#pragma once

#include "GameFramework/Actor.h"
#include "Input/InputSystem.h"
#include "PlayerController.generated.h"

class APawn;
class ULocalPlayer;
class APlayerCameraManager;
class UCurveFloat;
struct FHitResult;
enum class ECollisionChannel : uint8;

UCLASS()
class APlayerController : public AActor
{
	GENERATED_BODY()
public:
	APlayerController();
	void Tick(float DeltaTime) override;
	void Destroyed() override;
	void PostInitializeComponents() override;
	void SetPlayer(ULocalPlayer* InPlayer);
	void OnActorDestroyed(const AActor* Actor);
	void ProcessPlayerInput(float DeltaTime);
	void Possess(APawn* InPawn);
	void UnPossess();
	APawn* GetPawn() const { return Pawn; }
	virtual void InputKey(int32 Key, bool bDown);
	bool IsKeyDown(int32 Key) const { return Key >= 0 && Key < 256 && bKeyDown[Key]; }
	void InputAxis(EGameInputAxis Axis, float Delta);
	void ClearInputState();

	// UE APlayerController와 같다: true를 넘길 때마다 쌓이고 false로 하나씩 푼다. 쌓여 있으면 WASD 이동 입력을 Pawn에 넘기지 않는다.
	// (카운트다운처럼 게임 규칙이 잠시 조작을 막을 때 쓴다. 키 상태 자체는 계속 갱신된다.)
	void SetIgnoreMoveInput(bool bNewMoveInput);
	void ResetIgnoreMoveInput() { IgnoreMoveInput = 0; }
	bool IsMoveInputIgnored() const { return IgnoreMoveInput > 0; }

	AActor* StartSpot = nullptr;
	virtual FRotator GetControlRotation() const { return ControlRotation; }
	virtual void SetControlRotation(const FRotator& NewRotation) { ControlRotation = NewRotation; }

	// UE APlayerController::bShowMouseCursor. true면 PIE가 커서를 숨기거나 중앙에 고정하지 않고,
	// 마우스 이동을 시점 회전에 쓰지 않는다. 탑다운처럼 커서로 바닥을 찍는 게임이 켠다.
	bool bShowMouseCursor = false;

	// 게임 뷰포트 렌더 타깃 기준 커서 위치(픽셀). 뷰포트 밖이거나 입력을 못 받으면 false
	bool GetMousePosition(float& OutX, float& OutY) const;
	// 화면 좌표 → 지금 그리는 카메라(PlayerCameraManager 캐시) 기준 월드 광선
	bool DeprojectScreenPositionToWorld(float ScreenX, float ScreenY, FVector& OutWorldLocation, FVector& OutWorldDirection) const;
	// 커서 아래로 광선을 쏴 TraceChannel에 Block인 가장 가까운 물체를 찾는다
	bool GetHitResultUnderCursor(ECollisionChannel TraceChannel, FHitResult& OutHit) const;
	// 뷰포트가 매 프레임 넘겨 준다 (UE는 ViewportClient에서 직접 읽는다)
	void SetMousePosition(float X, float Y, bool bValid);
	// PCM을 만들고 주인을 알려준다.
	void UpdateCameraManager(float DeltaTime);
	APlayerCameraManager* GetCameraManager() const { return PlayerCameraManager; }

private:
	void SpawnPlayerCameraManager();
	FRotator ControlRotation;
	ULocalPlayer* Player = nullptr;
	APlayerCameraManager* PlayerCameraManager = nullptr;
	APawn* Pawn = nullptr;
	bool bKeyDown[256]{};
	float MouseAxisX = 0.0f;
	float MouseAxisY = 0.0f;
	float LookSensitivity = 0.1f;
	float MousePositionX = 0.0f;
	float MousePositionY = 0.0f;
	bool bMousePositionValid = false;
	uint8 IgnoreMoveInput = 0;
};

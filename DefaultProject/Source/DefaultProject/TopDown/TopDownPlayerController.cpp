#include "EnginePCH.h"
#include "TopDown/TopDownPlayerController.h"
#include "AIModule/AIBlueprintHelperLibrary.h"
#include "AIModule/PathFollowingComponent.h"
#include "Collision/HitResult.h"
#include "Collision/CollisionTypes.h"
#include "Input/KeyCode.h"
#include "UObject/Casts.h"

ATopDownPlayerController::ATopDownPlayerController()
{
	// 마우스는 바닥을 가리키는 데 쓴다. PIE가 커서를 숨기지 않고, 마우스 이동으로 시점을 돌리지 않는다.
	bShowMouseCursor = true;
}

void ATopDownPlayerController::Tick(float DeltaTime)
{
	// WASD를 누르면 경로 이동을 멈추고 직접 조작으로 넘어간다. 둘이 같이 입력을 넣으면 방향이 섞인다.
	const bool bDirectMove = IsKeyDown(static_cast<int32>(EKeyCode::W)) || IsKeyDown(static_cast<int32>(EKeyCode::A)) ||
	                         IsKeyDown(static_cast<int32>(EKeyCode::S)) || IsKeyDown(static_cast<int32>(EKeyCode::D));
	if (bDirectMove)
	{
		StopMovement();
	}
	Super::Tick(DeltaTime);
}

void ATopDownPlayerController::InputKey(int32 Key, bool bDown)
{
	// Super가 키 상태를 갱신하므로 눌린 순간은 호출 전에 판정한다
	const bool bJustPressed = bDown && !IsKeyDown(Key);
	Super::InputKey(Key, bDown);

	if (bJustPressed && Key == static_cast<int32>(EKeyCode::LButton))
	{
		OnSetDestinationPressed();
	}
}

void ATopDownPlayerController::OnSetDestinationPressed()
{
	// Visibility 채널: 바닥 · 벽은 Block, 캐릭터 캡슐(Pawn 프로필)은 무시하므로 자기 몸을 찍지 않는다
	FHitResult Hit;
	if (!GetHitResultUnderCursor(ECC_Visibility, Hit))
		return;

	CachedDestination = Hit.ImpactPoint;
	UAIBlueprintHelperLibrary::SimpleMoveToLocation(this, CachedDestination);
}

void ATopDownPlayerController::StopMovement()
{
	for (UActorComponent* Component : GetComponents())
	{
		if (UPathFollowingComponent* PathFollowing = Cast<UPathFollowingComponent>(Component))
			PathFollowing->AbortMove();
	}
}

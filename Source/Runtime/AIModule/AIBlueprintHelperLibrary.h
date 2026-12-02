#pragma once

#include "Math/Vector.h"

class APlayerController;
class UPathFollowingComponent;

// UE: AIModule/Classes/Blueprint/AIBlueprintHelperLibrary.h
// UE는 블루프린트 함수 라이브러리(UCLASS)지만 Kurisu에는 블루프린트가 없어 static 함수만 둔다.
class UAIBlueprintHelperLibrary
{
public:
	// AIController 없이 PlayerController가 Pawn을 목표까지 걷게 한다 (UE 탑다운 템플릿의 클릭 이동).
	// Controller에 UPathFollowingComponent가 없으면 붙이고, FindPathSync로 길을 찾아 RequestMove로 넘긴다.
	static void SimpleMoveToLocation(APlayerController* Controller, const FVector& Goal);

	// UE: InitNavigationControl. Controller에 붙은 UPathFollowingComponent를 찾고 없으면 새로 붙인다.
	static UPathFollowingComponent* InitNavigationControl(APlayerController& Controller);
};

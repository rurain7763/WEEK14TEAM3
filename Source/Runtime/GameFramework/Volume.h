#pragma once

#include "GameFramework/Actor.h"
#include "Volume.generated.h"

class UBrushComponent;

// UE: Engine/Classes/GameFramework/Volume.h
// 월드의 한 영역을 나타내는 액터. UE는 AVolume : ABrush : AActor이고 모양을 BSP 브러시로 정한다.
// Kurisu는 ABrush 없이 상자 모양 UBrushComponent 하나를 루트로 둔다.
UCLASS()
class AVolume : public AActor
{
	GENERATED_BODY()

public:
	AVolume();

	UBrushComponent* GetBrushComponent() const { return BrushComponent; }

	// 월드 공간 AABB
	FBox GetBounds() const;

	// 에디터 와이어프레임 색
	virtual FVector4 GetBrushColor() const { return FVector4(0.6f, 0.6f, 1.f, 1.f); }

protected:
	UBrushComponent* BrushComponent = nullptr;
};

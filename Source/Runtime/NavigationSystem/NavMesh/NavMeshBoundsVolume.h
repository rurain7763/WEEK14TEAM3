#pragma once

#include "GameFramework/Volume.h"
#include "NavMeshBoundsVolume.generated.h"

// UE: NavigationSystem/Public/NavMesh/NavMeshBoundsVolume.h
// NavMesh를 만들 영역. 이 볼륨들의 합 안에서만 타일을 만들고, 볼륨 밖으로 나간 다각형은 잘라 낸다.
// 월드에 들어오고 · 나가고 · 움직일 때 내비 시스템에 알린다.
UCLASS()
class ANavMeshBoundsVolume : public AVolume
{
	GENERATED_BODY()

public:
	virtual FVector4 GetBrushColor() const override { return FVector4(1.f, 0.75f, 0.2f, 1.f); }

	virtual void PostRegisterAllComponents() override;
	virtual void PostUnregisterAllComponents() override;
	// UE: 드래그가 끝났을 때(bFinished)만 영역 변경을 알린다. 끄는 도중에는 매 프레임 다시 빌드하지 않는다.
	virtual void PostEditMove(bool bFinished) override;
};

#pragma once

#include "PrimitiveComponent.h"
#include "BrushComponent.generated.h"

class FLineBatcher;
class UWorld;

// World의 모든 볼륨 브러시를 와이어 상자로 그린다 (에디터 뷰포트)
void DrawBrushComponents(UWorld* World, FLineBatcher* LineBatcher);

// UE: Engine/Classes/Components/BrushComponent.h
// 볼륨(AVolume)의 모양. UE는 BSP 브러시(UModel)를 들고 있지만, Kurisu는 상자 하나만 쓴다.
// 크기는 기본 상자(한 변 200, UE 기본 브러시와 같다)에 액터 스케일을 곱해 정한다.
UCLASS()
class UBrushComponent : public UPrimitiveComponent
{
	GENERATED_BODY()

public:
	UBrushComponent();

	// 로컬 공간 반 크기
	static constexpr float BrushHalfSize = 100.f;

	virtual FBox CalcLocalBounds() const override;

	// 월드 공간 와이어프레임
	void DrawDebug(FLineBatcher& LineBatcher) const;

protected:
	// 렌더링할 메시가 없다. 선만 뷰포트에서 그린다.
	virtual bool ShouldCreateRenderState() const override { return false; }
};

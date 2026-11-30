#pragma once

#include "UObject/Object.h"
#include "NavigationSystemBase.generated.h"

class UActorComponent;
class UWorld;

// UE: Engine/Classes/AI/NavigationSystemBase.h
// UWorld가 들고 있는 내비 시스템의 공통 부모. 월드는 구현(UNavigationSystemV1)을 모르고 이 인터페이스만 부른다.
UCLASS()
class UNavigationSystemBase : public UObject
{
	GENERATED_BODY()

public:
	virtual ~UNavigationSystemBase() override = default;

	// UWorld::Tick이 매 프레임 액터 Tick보다 먼저 부른다
	virtual void Tick(float DeltaSeconds) {}

	// 월드가 준비된 뒤 한 번 불린다. 옥트리 같은 월드 의존 자료를 만든다.
	virtual void InitializeForWorld(UWorld& World) {}

	// 월드가 사라지기 전에 불린다. 옥트리와 대기 중인 요청을 버린다.
	virtual void CleanUp() {}
};

// UE: 엔진 쪽(월드 · 컴포넌트)이 내비 시스템 구현을 모른 채 부르는 창구.
namespace FNavigationSystem
{
	// 월드에 내비 시스템을 만들어 붙이고 초기화한다 (UWorld::Init이 부른다)
	// UE는 월드 설정의 NavigationSystemConfig가 정한 클래스를 만든다. Kurisu는 UNavigationSystemV1 고정이다.
	void AddNavigationSystemToWorld(UWorld& World);

	// UPrimitiveComponent::OnRegister가 부른다 → 컴포넌트가 속한 World의 UNavigationSystemV1::OnComponentRegistered
	void OnComponentRegistered(UActorComponent& Comp);

	// UPrimitiveComponent::OnUnregister가 부른다 → 컴포넌트가 속한 World의 UNavigationSystemV1::OnComponentUnregistered
	void OnComponentUnregistered(UActorComponent& Comp);

	// 트랜스폼 · 충돌 설정 · 메시가 바뀐 컴포넌트를 알린다 → UNavigationSystemV1::UpdateComponentInNavOctree
	void UpdateComponentData(UActorComponent& Comp);
}

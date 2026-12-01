#pragma once

#include "UObject/Object.h"
#include "NavigationSystemBase.generated.h"

class UActorComponent;
class UWorld;

// UE: Engine/Classes/AI/NavigationSystemBase.h. 내비 갱신을 잠시 막는 이유 (비트 플래그)
namespace ENavigationLockReason
{
	enum Type : uint8
	{
		Unknown = 1 << 0,
		AllowUnregister = 1 << 1,
		MaterialUpdate = 1 << 2,
		LightingUpdate = 1 << 3,
		ContinuousEditorMove = 1 << 4, // 에디터에서 기즈모로 끄는 동안. 매 프레임 다시 빌드하지 않는다
		SpawnOnDragEnter = 1 << 5,
	};
}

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

	// 잠금이 하나라도 걸려 있는 동안은 옥트리 갱신과 NavMesh 재빌드를 미룬다. 풀리면 쌓인 것을 한 번에 처리한다.
	virtual void AddNavigationUpdateLock(uint8 Flags) {}
	virtual void RemoveNavigationUpdateLock(uint8 Flags) {}
};

// UE: FNavigationLockContext. 만들 때 잠그고 사라질 때 푼다.
// 에디터는 기즈모 드래그가 시작될 때 ContinuousEditorMove로 만들고, 마우스를 떼면 지운다.
struct FNavigationLockContext
{
	FNavigationLockContext(UWorld* InWorld, uint8 InFlags);
	~FNavigationLockContext();

	FNavigationLockContext(const FNavigationLockContext&) = delete;
	FNavigationLockContext& operator=(const FNavigationLockContext&) = delete;

private:
	UWorld* MyWorld = nullptr;
	uint8 LockReason = 0;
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

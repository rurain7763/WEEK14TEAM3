#pragma once

#include "NavigationSystemBase.h"
#include "NavigationOctreeController.h"
#include "NavigationSystem.generated.h"

class UActorComponent;

// UE: NavigationSystem/Public/NavigationSystem.h
UCLASS()
class UNavigationSystemV1 : public UNavigationSystemBase
{
	GENERATED_BODY()

public:
	virtual ~UNavigationSystemV1() override = default;

	// 등록 대기열에 쌓인 요청을 옥트리에 넣는다
	virtual void Tick(float DeltaSeconds) override;

	// UE: InitializeForWorld → OnWorldInitDone → DoInitialSetup → ConditionalPopulateNavOctree
	virtual void InitializeForWorld(UWorld& World) override;

	// UE: CleanUp(ECleanupMode::CleanupWithWorld). 옥트리와 대기 중인 요청을 버린다.
	virtual void CleanUp() override;

	// 옥트리를 만들고 지오메트리 export 함수를 연결한 뒤, 대기 중인 요청을 바로 처리한다
	// TODO(등록 알림): 이미 월드에 있는 레벨 컴포넌트들을 순회해 등록한다
	void ConditionalPopulateNavOctree();

	// 옥트리와 대기 중인 요청을 모두 버린다 (월드 정리)
	void DestroyNavOctree();

	void OnComponentRegistered(UActorComponent* Comp);
	void OnComponentUnregistered(UActorComponent* Comp);

	// 트랜스폼 · 충돌 · 메시가 바뀐 컴포넌트: 여전히 관련 있으면 갱신, 아니면 해제
	void UpdateComponentInNavOctree(UActorComponent& Comp);

	// 컴포넌트 변경을 옥트리에 반영할지. 정적 내비게이션의 게임 월드에서는 하지 않는다.
	bool ShouldUpdateNavOctreeOnComponentChange() const;

	// UE: 설정값. 컴포넌트가 바뀔 때 옥트리를 고칠지 / 게임 중 NavMesh가 고정인지
	static bool bUpdateNavOctreeOnComponentChange;
	static bool bStaticRuntimeNavigation;

	// 대기열을 지금 바로 비운다 (빌드 직전처럼 옥트리가 최신이어야 할 때)
	void ProcessPendingOctreeUpdates();

	const FNavigationOctree* GetNavOctree() const { return DefaultOctreeController.NavOctree.get(); }

	// 상자와 겹치는 옥트리 원소를 모은다 (UE: FindElementsInNavOctree)
	void FindElementsInNavOctree(const FBox& QueryBox, TArray<FNavigationOctreeElement>& Elements);

protected:
	void RegisterComponentToNavOctree(UActorComponent* Comp);
	void UnregisterComponentToNavOctree(UActorComponent* Comp);

	FNavigationOctreeController DefaultOctreeController;
};

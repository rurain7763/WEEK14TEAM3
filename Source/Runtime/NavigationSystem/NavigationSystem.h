#pragma once

#include "NavigationSystemBase.h"
#include "NavigationOctreeController.h"
#include "NavigationDirtyAreasController.h"
#include "NavigationSystemTypes.h"
#include "NavigationSystem.generated.h"

class UActorComponent;
class ANavigationData;
class ANavMeshBoundsVolume;
struct FPathFindingQuery;
struct FPathFindingResult;

// UE: NavigationSystem/Public/NavigationSystem.h
UCLASS()
class UNavigationSystemV1 : public UNavigationSystemBase
{
	GENERATED_BODY()

public:
	virtual ~UNavigationSystemV1() override = default;

	// 1) 볼륨 변경 반영 2) 등록 대기열 → 옥트리 3) 빠진 NavMesh 액터 생성 4) 빌드 요청 · dirty 영역 처리
	virtual void Tick(float DeltaSeconds) override;

	// UE: InitializeForWorld → OnWorldInitDone → DoInitialSetup → ConditionalPopulateNavOctree
	virtual void InitializeForWorld(UWorld& World) override;

	// UE: CleanUp(ECleanupMode::CleanupWithWorld). 옥트리와 대기 중인 요청을 버린다.
	virtual void CleanUp() override;

	// 옥트리를 만들고 지오메트리 export 함수를 연결한 뒤, 대기 중인 요청을 바로 처리한다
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

	// ---- 내비게이션 영역 (NavMeshBoundsVolume) ----

	void OnNavigationBoundsAdded(ANavMeshBoundsVolume* NavVolume);
	void OnNavigationBoundsRemoved(ANavMeshBoundsVolume* NavVolume);
	void OnNavigationBoundsUpdated(ANavMeshBoundsVolume* NavVolume);

	// 등록된 볼륨 영역들. 생성기는 이 영역 안만 만든다.
	const TArray<FNavigationBounds>& GetNavigationBounds() const { return RegisteredNavBounds; }

	// ---- 내비 데이터 (ARecastNavMesh) ----

	// ANavigationData가 월드에 들어오고 나갈 때 스스로 부른다
	void RegisterNavData(ANavigationData* NavData);
	void UnregisterNavData(ANavigationData* NavData);

	ANavigationData* GetDefaultNavDataInstance() const { return MainNavData; }

	// 내비 데이터 전체를 다음 Tick에 처음부터 다시 만든다
	void RequestFullRebuild() { bFullRebuildRequested = true; }

	// ---- 경로 질의 ----

	// UE: FindPathSync(const FNavAgentProperties&, FPathFindingQuery Query, ...). 에이전트가 하나라 뺐다.
	// 질의의 NavData가 비어 있으면 MainNavData를 쓰고, 그것도 없으면 Error다.
	FPathFindingResult FindPathSync(FPathFindingQuery Query) const;

	// 내비 데이터가 빌드를 끝냈다 (UE: OnNavigationGenerationFinishedDelegate.Broadcast).
	// Kurisu는 델리게이트가 없어 같은 월드의 ANavigationTestingActor를 직접 다시 찾게 한다.
	void OnNavigationGenerationFinished(ANavigationData& NavData);

	// ---- 갱신 잠금 ----

	virtual void AddNavigationUpdateLock(uint8 Flags) override { NavUpdateLockFlags |= Flags; }
	virtual void RemoveNavigationUpdateLock(uint8 Flags) override { NavUpdateLockFlags &= ~Flags; }
	bool IsNavigationUpdateLocked() const { return NavUpdateLockFlags != 0; }

protected:
	void RegisterComponentToNavOctree(UActorComponent* Comp);
	void UnregisterComponentToNavOctree(UActorComponent* Comp);

	void AddNavigationBoundsUpdateRequest(const FNavigationBoundsUpdateRequest& UpdateRequest);

	// 쌓인 볼륨 요청을 RegisteredNavBounds에 반영하고, 영역이 바뀌었으면 내비 데이터에 알린다
	void PerformNavigationBoundsUpdate(const TArray<FNavigationBoundsUpdateRequest>& UpdateRequests);

	// 볼륨은 있는데 내비 데이터가 없으면 ARecastNavMesh를 월드에 만든다 (UE: bAutoCreateNavigationData)
	void SpawnMissingNavigationData();

	// dirty 영역을 모을지. 게임 월드는 정적 내비게이션이라 처음 한 번만 만든다.
	bool IsEditorWorld() const;

	FNavigationOctreeController DefaultOctreeController;
	FNavigationDirtyAreasController DefaultDirtyAreasController;

	TArray<FNavigationBounds> RegisteredNavBounds;
	TArray<FNavigationBoundsUpdateRequest> PendingNavBoundsUpdates;

	TArray<ANavigationData*> NavDataSet;
	ANavigationData* MainNavData = nullptr;

	bool bFullRebuildRequested = false;

	// ENavigationLockReason 비트. 0이 아니면 Tick이 옥트리 갱신과 재빌드를 미룬다.
	uint8 NavUpdateLockFlags = 0;
};

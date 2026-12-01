#pragma once

#include "GameFramework/Actor.h"
#include "NavDataGenerator.h"
#include "NavigationDirtyArea.h"
#include "NavigationTypes.h"
#include "NavigationData.generated.h"

class UPrimitiveComponent;
class ANavigationData;
class FRecastQueryFilter;
class FLineBatcher;

// UE: NavigationSystem/Public/NavigationData.h의 FNavigationPath
// 질의 결과 경로. 꺾임점 배열과 상태를 들고, 여러 곳이 TSharedPtr로 공유한다.
struct FNavigationPath
{
	virtual ~FNavigationPath() = default;

	TArray<FNavPathPoint> PathPoints;              // 꺾임점 (시작점 ~ 끝점)
	ANavigationData* NavigationDataUsed = nullptr; // 이 경로를 만든 NavData
	bool bIsReady = false;                         // 질의가 끝났다
	bool bIsPartial = false;                       // 목표에 못 닿고 가장 가까운 곳까지만 간다
	bool bUpToDate = true;                         // NavMesh가 바뀌면 false (Invalidate)

	bool IsValid() const { return bIsReady && PathPoints.Num() > 1; }
	void Invalidate() { bUpToDate = false; }

	// UE: FNavigationPath::DebugDraw. 경로를 선과 점으로 그린다.
	// NextPathPointIndex보다 앞(이미 지난 구간)은 회색, 남은 구간은 노랑(부분 경로면 주황)이다.
	void DebugDraw(FLineBatcher& LineBatcher, int32 NextPathPointIndex = 0) const;
};

using FNavPathSharedPtr = TSharedPtr<FNavigationPath>;
using FNavPathWeakPtr = TWeakPtr<FNavigationPath>;

// UE: FPathFindingQuery. 질의 입력. 액터가 아니라 위치만 받는다.
struct FPathFindingQuery
{
	const ANavigationData* NavData = nullptr;        // 비어 있으면 FindPathSync가 MainNavData를 넣는다
	FVector StartLocation;
	FVector EndLocation;
	TSharedPtr<const FRecastQueryFilter> QueryFilter; // 비어 있으면 NavMesh 기본 필터
	FNavPathSharedPtr PathInstanceToFill;             // 기존 경로 객체를 재사용할 때
	float CostLimit = FLT_MAX;                        // UE 전용(수정된 Detour). Kurisu Detour는 받지 않는다
	bool bAllowPartialPaths = true;                   // false면 부분 경로를 Fail로 돌려준다
};

// UE: FPathFindingResult. 질의 출력.
struct FPathFindingResult
{
	FPathFindingResult() = default;
	explicit FPathFindingResult(ENavigationQueryResult::Type InResult) : Result(InResult) {}

	ENavigationQueryResult::Type Result = ENavigationQueryResult::Invalid;
	FNavPathSharedPtr Path;

	bool IsSuccessful() const { return Result == ENavigationQueryResult::Success; }
	bool IsPartial() const { return Path && Path->bIsPartial; }
};


// UE: NavigationSystem/Public/NavigationData.h
// 월드에 놓이는 내비 데이터 액터의 공통 부모. 데이터를 들고, 그 데이터를 만드는 생성기를 소유한다.
UCLASS()
class ANavigationData : public AActor
{
	GENERATED_BODY()

public:
	ANavigationData();
	virtual ~ANavigationData() override;

	// 월드에 들어오면 내비 시스템에 등록하고, 나가면 해제한다 (UE: PostInitializeComponents → RegisterNavData)
	virtual void PostRegisterAllComponents() override;
	virtual void PostUnregisterAllComponents() override;

	// 생성기가 없으면 만들고, 모든 데이터를 다시 만든다
	virtual void RebuildAll();

	// 지오메트리가 바뀐 영역만 다시 만든다 (UE: RebuildDirtyAreas)
	virtual void RebuildDirtyAreas(const TArray<FNavigationDirtyArea>& DirtyAreas);

	// 생성기가 아직 없으면 ConstructGenerator()로 만든다
	void ConditionalConstructGenerator();

	FNavDataGenerator* GetGenerator() { return NavDataGeneratorPtr.get(); }
	const FNavDataGenerator* GetGenerator() const { return NavDataGeneratorPtr.get(); }

	// 데이터가 바뀌었으니 디버그 그림을 다시 만들라고 요청한다
	void RequestDrawingUpdate();

	// ---- 경로 질의 ----

	// UE: 가상 함수 대신 함수 포인터. 자식(ARecastNavMesh)이 생성자에서 자기 static FindPath를 넣는다
	// 작업 스레드의 비동기 질의에서도 사용하기 위함
	using FFindPathPtr = FPathFindingResult (*)(const FPathFindingQuery& Query);
	FFindPathPtr FindPathImplementation = nullptr;

	// 구현이 없으면 Error
	FPathFindingResult FindPath(const FPathFindingQuery& Query) const;

	// ---- 경로 무효화 ----

	// 찾아 준 경로를 weak로 보관한다. 같은 경로는 한 번만 넣는다
	void RegisterActivePath(const FNavPathSharedPtr& Path) const;
	// NavMesh가 바뀌었으니 보관한 경로를 모두 낡음으로 표시한다. 이미 사라진 경로는 정리한다.
	// (UE: InvalidateAffectedPaths는 바뀐 타일을 지나는 경로만 고른다)
	void InvalidateActivePaths();

protected:
	// 데이터 종류에 맞는 생성기를 만들어 NavDataGeneratorPtr에 넣는다 (UE: pure virtual)
	virtual void ConstructGenerator() {}

	TSharedPtr<FNavDataGenerator> NavDataGeneratorPtr;

	// 디버그 그리기 컴포넌트 (ARecastNavMesh는 UNavMeshRenderingComponent)
	UPrimitiveComponent* RenderingComp = nullptr;

	// 질의(const)에서 등록하므로 mutable
	mutable TArray<FNavPathWeakPtr> ActivePaths;
};
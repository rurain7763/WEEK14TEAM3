#pragma once

#include "GameFramework/Actor.h"
#include "NavDataGenerator.h"
#include "NavigationDirtyArea.h"
#include "NavigationData.generated.h"

class UPrimitiveComponent;

// UE: NavigationSystem/Public/NavigationData.h
// 월드에 놓이는 내비 데이터 액터의 공통 부모. 데이터를 들고, 그 데이터를 만드는 생성기를 소유한다.
// 경로 질의(FindPath · ProjectPoint)는 2단계에서 추가한다.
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

protected:
	// 데이터 종류에 맞는 생성기를 만들어 NavDataGeneratorPtr에 넣는다 (UE: pure virtual)
	virtual void ConstructGenerator() {}

	TSharedPtr<FNavDataGenerator> NavDataGeneratorPtr;

	// 디버그 그리기 컴포넌트 (ARecastNavMesh는 UNavMeshRenderingComponent)
	UPrimitiveComponent* RenderingComp = nullptr;
};

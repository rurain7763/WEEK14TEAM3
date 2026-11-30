#pragma once

#include "GameFramework/Actor.h"
#include "NavDataGenerator.h"
#include "NavigationData.generated.h"

// UE: NavigationSystem/Public/NavigationData.h
// 월드에 놓이는 내비 데이터 액터의 공통 부모. 데이터를 들고, 그 데이터를 만드는 생성기를 소유한다.
// 경로 질의(FindPath · ProjectPoint)는 2단계에서 추가한다.
UCLASS()
class ANavigationData : public AActor
{
	GENERATED_BODY()

public:
	virtual ~ANavigationData() override;

	// 생성기가 없으면 만들고, 모든 데이터를 다시 만든다
	virtual void RebuildAll();

	// 생성기가 아직 없으면 ConstructGenerator()로 만든다
	void ConditionalConstructGenerator();

	FNavDataGenerator* GetGenerator() { return NavDataGeneratorPtr.get(); }
	const FNavDataGenerator* GetGenerator() const { return NavDataGeneratorPtr.get(); }

protected:
	// 데이터 종류에 맞는 생성기를 만들어 NavDataGeneratorPtr에 넣는다 (UE: pure virtual)
	virtual void ConstructGenerator() {}

	TSharedPtr<FNavDataGenerator> NavDataGeneratorPtr;
};

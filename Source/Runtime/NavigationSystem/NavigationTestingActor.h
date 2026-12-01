#pragma once

#include "GameFramework/Actor.h"
#include "NavigationData.h"
#include "NavigationTestingActor.generated.h"

class FLineBatcher;
class UWorld;

// UE: NavigationSystem/Public/NavigationTestingActor.h
// 에디터에서 경로 질의를 눈으로 확인하는 액터. 자기 위치에서 GoalLocation까지 경로를 찾아 그린다.
// UE는 상대 액터(OtherActor)를 가리키지만, Kurisu는 액터 참조 속성이 없어 목표를 위치로 받는다.
UCLASS()
class ANavigationTestingActor : public AActor
{
	GENERATED_BODY()

public:
	ANavigationTestingActor();

	// 경로의 목표 위치 (월드 좌표)
	UPROPERTY(EditAnywhere)
	FVector GoalLocation = FVector(1000.f, 0.f, 0.f);

	// 내 위치 → GoalLocation으로 다시 찾고 결과를 로그로 남긴다
	void UpdatePathfinding();

	// 배치 · 로드 직후 한 번 찾는다. NavMesh가 아직 없으면 빌드가 끝날 때 다시 찾는다
	virtual void PostRegisterAllComponents() override;
	// 기즈모를 놓았을 때만 다시 찾는다 (끄는 도중에는 찾지 않는다)
	virtual void PostEditMove(bool bFinished) override;
	// GoalLocation이 바뀌면 다시 찾는다
	virtual void PostEditChangeProperty(const FProperty& Property) override;

	// 내비 시스템이 빌드가 끝났다고 알려 준다 (UE: OnNavigationGenerationFinished 델리게이트에 묶는다)
	void OnNavigationGenerationFinished(ANavigationData& NavData);

	const FNavPathSharedPtr& GetLastPath() const { return LastPath; }
	ENavigationQueryResult::Type GetLastResult() const { return LastResult; }

private:
	FNavPathSharedPtr LastPath;
	ENavigationQueryResult::Type LastResult = ENavigationQueryResult::Invalid;
};

// 이 월드의 테스트 액터마다 시작 · 목표 구와 경로 꺾은선을 그린다. 낡은 경로는 그리기 전에 다시 찾는다.
// 색: 성공 노랑, 부분 경로 주황, 실패 빨강(시작 → 목표 직선)
void DrawNavigationTestingActors(UWorld* World, FLineBatcher* LineBatcher);

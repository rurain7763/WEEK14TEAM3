#pragma once

#include "UObject/Object.h"
#include "Components/PrimitiveComponent.h"

#include "UObject/Class.h"
#include "UObject/UObjectGlobals.h"
#include "Containers/Set.h"
#include "Engine/EngineBaseTypes.h"
#include "Engine/EngineTypes.h"
#include "Actor.generated.h"

class UWorld;
class ULevel;
struct FMinimalViewInfo;

UENUM()
enum class ESpawnActorCollisionHandlingMethod : uint8
{
	Undefined,
	AlwaysSpawn,
	AdjustIfPossibleButAlwaysSpawn,
	AdjustIfPossibleButDontSpawnIfColliding,
	DontSpawnIfColliding,
};

UCLASS()
class AActor : public UObject
{
	GENERATED_BODY()
public:
	AActor();
	virtual ~AActor();

	UPROPERTY(EditAnywhere)
	ESpawnActorCollisionHandlingMethod SpawnCollisionHandlingMethod = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;

	virtual void BeginPlay(); // xx World->AddPrimitive 책임이동 필요
	bool HasActorBegunPlay() const { return bHasBegunPlay; }
	// 액터 자신의 로직. 컴포넌트는 각자의 PrimaryComponentTick으로 따로 실행된다.
	virtual void Tick(float DeltaTime) {}
	void RouteEndPlay(EEndPlayReason::Type EndPlayReason);
	virtual void Destroyed() { RouteEndPlay(EEndPlayReason::Destroyed); }
	bool IsActorBeingDestroyed() const { return bActorIsBeingDestroyed; }
	virtual void EndPlay(EEndPlayReason::Type EndPlayReason);

	virtual void PreInitializeComponents() {}
	void InitializeComponents();
	void UninitializeComponents();
	virtual void PostInitializeComponents() { bActorInitialized = true; }
	bool IsActorInitialized() const { return bActorInitialized; }
	// FActorTickFunction이 호출하는 진입점
	void TickActor(float DeltaTime);

	// Actor 위치의 시점 계산
	virtual void CalcCamera(float DeltaTime, FMinimalViewInfo& OutPOV);

	UWorld* GetWorld() const { return World; }
	ULevel* GetLevel() const { return Level; }

	const TArray<UActorComponent*>& GetComponents() const { return Components; }
	USceneComponent* GetRootComponent() const { return RootComponent; }
	void SetRootComponent(USceneComponent* SceneComponent) { RootComponent = SceneComponent; }
	bool MakeRootComponent(USceneComponent* SceneComponent);
	void SetActorEnableCollision(bool bEnabled) { bActorEnableCollision = bEnabled; }
	bool GetActorEnableCollision() const { return bActorEnableCollision; }

	void RemoveOwnedComponent(UActorComponent* Component);

	FVector GetActorLocation() const;
	FRotator GetActorRotation() const;
	FVector GetActorScale3D() const;
	FQuat GetActorQuat() const; // xx 타입명변경
	FTransform GetActorTransform() const;
	bool TryGetActorBounds(FBox& OutBounds) const;

	bool Destroy();

	// xx삭제 예정
	friend class UWorld;

	// bDeferredRegister가 true면 만들기만 하고 등록하지 않는다. 값을 다 채운 뒤 호출한 쪽이
	// RegisterComponent / RegisterAllComponents로 등록한다. (UE: AddComponentByClass의 bDeferredFinish → FinishAddComponent)
	UActorComponent* AddComponent(UClass* ComponentClass, FName Name, bool bDeferredRegister = false);
	void DestroyComponent(UActorComponent* Component);

	// bCanEverTick이 켜진 액터·컴포넌트의 Tick 함수만 World의 FTickTaskManager에 등록하거나 해제한다.
	void RegisterAllActorTickFunctions(bool bRegister);

	// UE와 같이 기본값은 bCanEverTick = false. 생성자에서 Target = this
	FActorTickFunction PrimaryActorTick;

	using Super::Serialize;
	virtual void Serialize(FStructuredArchive::FRecord Record) override;
	UActorComponent* FindComponentByName(FName Name) const;

	virtual void RegisterAllComponents();
	// Parameter : 바로 다시 Register 할껀지
	virtual void UnregisterAllComponents();

	// UE: 모든 컴포넌트가 월드에 등록된 직후 / 해제된 직후에 불린다 (스폰, 씬 로드, 복제, 삭제)
	virtual void PostRegisterAllComponents() {}
	virtual void PostUnregisterAllComponents() {}

	// UE: 에디터에서 액터를 옮긴 뒤 불린다. 기즈모로 끄는 동안은 매 프레임 bFinished = false,
	// 마우스를 뗄 때 · 디테일 패널에서 값을 바꿀 때 · 되돌리기 할 때 bFinished = true로 한 번 불린다.
	// 무거운 갱신(NavMesh 재빌드 등)은 bFinished일 때만 한다.
	virtual void PostEditMove(bool bFinished) {}

	// Lua 스크립트는 UScriptComponent가 맡는다. 액터 하나에 여러 개를 붙일 수 있다.
	// 옛 씬(액터에 절대 경로 하나를 저장하던 형식)을 읽기 위한 자리. 로드 직후 UScriptComponent로 옮기고 비운다.
	UPROPERTY()
	FString ScriptPath;

	// 컴포넌트 충돌 이벤트를 액터 단위로 받는 지점 (C가 호출, A가 Lua로 넘김)
	virtual void NotifyActorBeginOverlap(AActor* OtherActor);
	virtual void NotifyActorEndOverlap(AActor* OtherActor);
	virtual void NotifyHit(AActor* OtherActor);
	virtual void NotifyDeath(AActor* OtherActor);
	// 이 액터에 붙은 모든 스크립트의 같은 이름 함수를 붙인 순서대로 부른다.
	void CallScripts(const char* Name, AActor* Other);

	// 담당: C
	bool IsOverlappingActor(const AActor* Other) const;
	void GetOverlappingActors(TArray<AActor*>& OutActors) const;
	// 루트를 정하지 않은 액터: 씬 컴포넌트가 있으면 첫 번째를 루트로, 없으면 DefaultSceneRoot를 만든다.
	virtual void PostConstruct() override;

protected:
	virtual void OnDefaultSubobjectCreated(UObject* Subobject) override;
	// TSet<TObjectPtr<UActorComponent>> OwnedComponents;
	TArray<UActorComponent*> Components;
	USceneComponent* RootComponent = nullptr;

	UWorld* World = nullptr;
	ULevel* Level = nullptr;

private:
	bool PostActorConstruction(const FTransform& SpawnTransform);

	UPROPERTY(EditAnywhere)
	bool bActorEnableCollision = true;
	bool bHasBegunPlay = false;
	bool bActorInitialized = false;
	bool bActorIsBeingDestroyed = false;
};

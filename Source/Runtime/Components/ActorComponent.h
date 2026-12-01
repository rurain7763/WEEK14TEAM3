#pragma once

#include "UObject/Object.h"
#include "UObject/Class.h"
#include "Engine/EngineBaseTypes.h"
#include "ActorComponent.generated.h"

class AActor;
class UWorld;

UCLASS()
class UActorComponent : public UObject
{
	GENERATED_BODY()

public:
	UActorComponent() { PrimaryComponentTick.Target = this; }
	virtual ~UActorComponent() override;

	virtual void InitializeComponent() { bHasBeenInitialized = true; }
	virtual void UninitializeComponent() { bHasBeenInitialized = false; }
	bool HasBeenInitialized() const { return bHasBeenInitialized; }
	virtual void BeginPlay() {};
	void BeginPlayComponent();
	virtual void EndPlay() {}
	// BeginPlay를 거친 컴포넌트만 EndPlay를 한 번 받는다.
	void EndPlayComponent();
	bool HasBegunPlay() const { return bHasBegunPlay; }
	virtual void TickComponent(float DeltaTime) {
	};

	void SetOwner(AActor* InOwner) { Owner = InOwner; }
	AActor* GetOwner() const { return Owner; }

	// 디테일 패널에서 이 컴포넌트를 통째로 숨긴다 (에디터 시각화용 빌보드 등)
	void SetHiddenInDetails(bool bInHidden) { bHiddenInDetails = bInHidden; }
	bool IsHiddenInDetails() const { return bHiddenInDetails; }

	// UE와 같이 기본값은 bCanEverTick = false. Tick이 필요한 컴포넌트만 생성자에서 켠다.
	FActorComponentTickFunction PrimaryComponentTick;

	virtual void Activate(bool bReset = false);
	virtual void Deactivate();
	virtual bool ShouldActivate() const { return !bIsActive; }
	virtual void SetActive(bool bNewActive);
	bool IsActive() const { return bIsActive; }
	void SetAutoActivate(bool bNewAutoActivate);
	bool IsAutoActivate() const { return bAutoActivate; }
	bool IsVisible() const { return bVisible; }
	bool IsHiddenInGame() const { return bHiddenInGame; }
	virtual bool IsShown(bool bGameView) const { return bVisible && !(bGameView && bHiddenInGame); }
	virtual void SetVisibility(bool bNewVisibility);
	virtual void SetHiddenInGame(bool bNewHidden);
	virtual void MarkRenderStateDirty() {}
	virtual void PostEditChangeProperty(const FProperty& Property) override;
	void SetComponentTickEnabled(bool bEnabled);
	bool IsComponentTickEnabled() const { return PrimaryComponentTick.bCanEverTick && PrimaryComponentTick.IsTickFunctionEnabled(); }
	void RegisterComponentTickFunctions(bool bRegister);

	using Super::Serialize;
	virtual void Serialize(FStructuredArchive::FRecord Record);

	void RegisterComponent();
	void RegisterComponentWithWorld(UWorld* InWorld);
	void UnregisterComponent();

	bool CreatePhysicsState();
	void DestroyPhysicsState();
	bool RecreatePhysicsState();
	bool IsPhysicsStateCreated() const { return bPhysicsStateCreated; }
	bool IsRegistered() const { return bRegistered; }
	bool IsRenderStateCreated() const { return bRenderStateCreated; }

	UWorld* GetWorld() const { return WorldPrivate; }

	// 내비 메시 생성에 영향을 줄 수 있는 컴포넌트인지 (UE: UActorComponent::bCanEverAffectNavigation)
	bool CanEverAffectNavigation() const { return bCanEverAffectNavigation; }

	// 바꾸면 이미 등록된 컴포넌트는 바로 옥트리에 등록 · 해제된다 (UE: SetCanEverAffectNavigation)
	void SetCanEverAffectNavigation(bool bRelevant);

	// 마지막으로 계산한 IsNavigationRelevant() 결과. 갱신 흐름이 "원래 들어가 있던 컴포넌트인지" 판단하는 데 쓴다.
	// 등록 · 충돌 설정 변경 · 메시 교체 때 다시 계산한다. (UE: public 비트필드)
	bool bNavigationRelevant = false;

protected:
	// UE는 UMeshComponent 등 생성자에서 켠다. 등록 · 해제 알림을 보낼지 결정한다.
	bool bCanEverAffectNavigation = false;

	// bCanEverAffectNavigation이 바뀐 뒤 등록 상태에 맞춰 내비 시스템에 알린다
	void HandleCanEverAffectNavigationChange(bool bForceUpdate = false);

	virtual bool ShouldCreatePhysicsState() const { return false; }
	virtual bool OnCreatePhysicsState() { return false; }
	virtual void OnDestroyPhysicsState() {}
	virtual void OnRegister();
	virtual void OnUnregister();
	virtual bool ShouldCreateRenderState() const
	{
		return false;
	}

	// 원래는 _Concurrent 병렬처리 -> 현재 엔진에서는 멀티 스레드 사용 X
	virtual void CreateRenderState();
	virtual void DestroyRenderState();
	UPROPERTY(EditAnywhere)
	bool bAutoActivate = true;
	UPROPERTY(EditAnywhere)
	bool bVisible = true;
	UPROPERTY(EditAnywhere)
	bool bHiddenInGame = false;

	void ExecuteRegisterEvents();
	void ExecuteUnregisterEvents();

private:
	AActor* Owner = nullptr;
	bool bHiddenInDetails = false;
	bool bIsActive = false;
	bool bRegistered = false;
	bool bHasBeenInitialized = false;
	bool bHasBegunPlay = false;

	UWorld* WorldPrivate = nullptr;
	bool bRenderStateCreated = false;
	bool bPhysicsStateCreated = false;
};

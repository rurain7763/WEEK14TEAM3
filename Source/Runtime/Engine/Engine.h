#pragma once

#include "UObject/Object.h"
#include "UObject/Class.h"

#include "Containers/IndirectArray.h"

#include "Engine/World.h"
#include "EngineTypes.h"

#include "Asset/AssetManager.h"
#include "Engine.generated.h"

class UGameInstance;
class FGameViewportClient;
class FAudioDevice;

struct FWorldContext
{
	EWorldType WorldType;
	FName ContextHandle;
	UGameInstance* OwningGameInstance = nullptr;
	int32 PIEInstance = 0;
	TSharedPtr<FGameViewportClient> GameViewport;

	FString TravelURL;
	ETravelType TravelType = TRAVEL_Absolute;
	FURL LastURL;

	void AddRef(UWorld*& WorldPtr);

	void SetCurrentWorld(UWorld* World);

	inline UWorld* World() const
	{
		return ThisCurrentWorld;
	}

	FWorldContext()
	    : WorldType(EWorldType::None), ContextHandle(NAME_None), ThisCurrentWorld(nullptr)
	{
	}

private:
	UWorld* ThisCurrentWorld = nullptr;
	TArray<UWorld**> ExternalReferences;
};

class FEngineLoop;

// 엔진 모드별 실행 설정. UE에서는 ini가 맡는 부분이다.
// Width·Height가 0이면 주 모니터 해상도를 쓴다.
struct FEngineConfig
{
	const wchar_t* Title = L"Kurisu Engine";
	uint32 Width = 0;
	uint32 Height = 0;
	bool bBorderless = true;
	uint32 SyncInterval = 0;        // 0 = VSync 끔 (FPS 측정용)
	bool bCreateDepthBuffer = true; // 백버퍼에 3D를 직접 그리지 않는 엔진(에디터)은 끈다.
	bool bExitOnEscape = true;      // 테두리 없는 창에는 닫기 버튼이 없다.
	const char* SplashImage = nullptr;
};

// 모든 엔진 모드의 베이스. 플랫폼·루프·Present는 FEngineLoop가 맡고,
// 서브클래스(Game, Editor)는 Tick에서 한 프레임의 갱신과 렌더를 채운다.
UCLASS()
class UEngine : public UObject
{
	GENERATED_BODY()
	friend class FEngineLoop;

public:
	// 창을 만들기 전에, GEngine이 아니라 클래스 기본 객체(CDO)에서 호출된다.
	virtual FEngineConfig GetConfig() const { return {}; }

	// Device·Window·Swapchain·AssetManager가 준비된 뒤 호출된다.
	virtual bool Init();
	// Init이 끝난 뒤 게임을 시작한다. UE의 UEngine::Start와 같은 자리다.
	// 게임 엔진은 여기서 시작 맵을 연다. 실패하면 false를 돌려주고 실행을 끝낸다.
	virtual bool Start() { return true; }
	// 한 프레임의 갱신과 모든 렌더 패스를 기록한다. Present는 FEngineLoop가 호출 직후에 한다.
	virtual void Tick(float DeltaTime) = 0;
	virtual void OnResize(uint32 Width, uint32 Height) {}
	// UObject 일괄 정리와 GPU 자원 해제 전에 호출된다.
	virtual void PreExit() {};

	// UWorld* GetWorld() const { return World; }

	FWorldContext& CreateNewWorldContext(EWorldType WorldType);
	FWorldContext* GetWorldContextFromWorld(const UWorld* InWorld);
	FWorldContext* GetWorldContextFromType(EWorldType WorldType);
	FWorldContext* GetWorldContextFromPIEInstance(int32 PIEInstance);
	UWorld* GetEditorWorld() const;
	virtual UWorld* CreatePIEWorldByDuplication(FWorldContext& Context, UWorld* SourceWorld);
	// Unregister the context after its world and session have been released.
	void DestroyWorldContext(FWorldContext& Context);
	void DestroyWorld(UWorld* InWorld, EEndPlayReason::Type EndPlayReason = EEndPlayReason::Destroyed);

	// Travel is processed before the next world tick.
	void SetClientTravel(UWorld* InWorld, const FString& NextURL, ETravelType InTravelType);
	void TickWorldTravel(FWorldContext& Context);
	bool Browse(FWorldContext& Context, FURL URL, FString& Error);
	bool MakeSureMapNameIsValid(const FString& MapName) const;
	bool LoadMap(FWorldContext& Context, const FURL& URL, FString& Error);
	virtual bool PostCreatePIEWorld(UWorld* World);

	FAudioDevice* GetMainAudioDevice() const { return MainAudioDevice; }
	void InitializeAudioDevice(); // UE UEngine::InitializeAudioDeviceManager
	void ShutdownAudioDevice();

	// 창, 스왑체인, 렌더러를 가진 엔진 루프. UE에서는 전역 GEngineLoop로 어디서나 접근한다.
	FEngineLoop& GetEngineLoop() const { return *EngineLoop; }

protected:
	// Map hooks for editor presentation. SetCurrentWorld synchronizes the PlayWorld pointer.
	virtual void PreLoadMap(FWorldContext& Context) {}
	virtual void PostLoadMap(FWorldContext& Context) {}

	bool CreateGameViewport(FWorldContext& Context);
	void ShutdownWorld(FWorldContext& Context, EEndPlayReason::Type EndPlayReason);
	void DestroyLocalPlayerActors(FWorldContext& Context);

	FAudioDevice* MainAudioDevice = nullptr;

	TIndirectArray<FWorldContext> WorldList;
	// UWorld* World = nullptr;
	int32 NextWorldContextHandle = 0;

private:
	void BrowseToDefaultMap(FWorldContext& Context);
	void CleanupWorld(FWorldContext& Context);
	FEngineLoop* EngineLoop = nullptr;
};

// FEngineLoop::Init에서 설정되고 Exit에서 해제된다.
extern UEngine* GEngine;

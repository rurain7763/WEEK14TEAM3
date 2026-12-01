#pragma once

#include "UObject/Object.h"
#include "UObject/Class.h"
#include "Containers/Array.h"
#include "GameInstance.generated.h"

class UWorld;
class UEngine;
class ULocalPlayer;
class AGameModeBase;
struct FURL;
struct FWorldContext;

UCLASS()
class UGameInstance : public UObject
{
	GENERATED_BODY()
public:
	virtual void Init() {}
	virtual void Shutdown();
	UWorld* GetWorld() const;
	FWorldContext* GetWorldContext() const { return WorldContext; }

	virtual bool InitializeForPlayInEditor(int32 PIEInstance);
	virtual bool StartPlayInEditorGameInstance(const FString& MapName, ULocalPlayer* LocalPlayer);
	virtual void OnWorldChanged(UWorld* OldWorld, UWorld* NewWorld) {}

	virtual bool InitializeStandalone();
	virtual bool StartGameInstance();
	virtual AGameModeBase* CreateGameModeForURL(const FURL& URL, UWorld* InWorld);
	ULocalPlayer* GetFirstGamePlayer() const { return LocalPlayers.IsEmpty() ? nullptr : LocalPlayers[0]; }
	const TArray<ULocalPlayer*>& GetLocalPlayers() const { return LocalPlayers; }
	ULocalPlayer* CreateLocalPlayer();

	void SetValue(const FString& Key, double Value) { Values.FindOrAdd(Key) = Value; }
	double GetValue(const FString& Key, double Default = 0.0) const
	{
		const double* Found = Values.Find(Key);
		return Found ? *Found : Default;
	}

	UEngine* GetEngine() const;

private:
	FWorldContext* WorldContext = nullptr;
	TArray<ULocalPlayer*> LocalPlayers;
	TMap<FString, double> Values;
};

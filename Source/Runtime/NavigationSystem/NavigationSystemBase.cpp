#include "EnginePCH.h"
#include "NavigationSystemBase.h"
#include "NavigationSystem.h"
#include "Engine/World.h"
#include "UObject/UObjectGlobals.h"
#include "UObject/Casts.h"
#include "Components/ActorComponent.h"

FNavigationLockContext::FNavigationLockContext(UWorld* InWorld, const uint8 InFlags)
    : MyWorld(InWorld), LockReason(InFlags)
{
	if (MyWorld && MyWorld->GetNavigationSystem())
	{
		MyWorld->GetNavigationSystem()->AddNavigationUpdateLock(LockReason);
	}
}

FNavigationLockContext::~FNavigationLockContext()
{
	// 월드가 먼저 정리됐으면 내비 시스템도 없다
	if (MyWorld && MyWorld->GetNavigationSystem())
	{
		MyWorld->GetNavigationSystem()->RemoveNavigationUpdateLock(LockReason);
	}
}

namespace FNavigationSystem
{
	void AddNavigationSystemToWorld(UWorld& World)
	{
		if (World.GetNavigationSystem() != nullptr)
		{
			return;
		}

		// UE는 NavigationSystem 모듈에 있는 클래스를 엔진 모듈이 직접 모르게 설정 클래스로 만든다.
		// Kurisu는 한 라이브러리라 바로 만든다.
		UNavigationSystemV1* NavSys = NewObject<UNavigationSystemV1>(&World);
		if (NavSys == nullptr)
		{
			return;
		}

		World.SetNavigationSystem(NavSys);
		NavSys->InitializeForWorld(World);
	}

	// UE는 엔진 모듈이 내비 모듈을 모르게 델리게이트(OnComponentRegisteredDelegate)로 넘긴다. Kurisu는 한 라이브러리라 바로 부른다.
	static UNavigationSystemV1* GetNavigationSystemOf(const UActorComponent& Comp)
	{
		UWorld* World = Comp.GetWorld();
		return World ? Cast<UNavigationSystemV1>(World->GetNavigationSystem()) : nullptr;
	}

	void OnComponentRegistered(UActorComponent& Comp)
	{
		// 내비 시스템이 없는 월드(에셋 미리보기)는 무시한다
		if (UNavigationSystemV1* NavSys = GetNavigationSystemOf(Comp))
		{
			NavSys->OnComponentRegistered(&Comp);
		}
	}

	void OnComponentUnregistered(UActorComponent& Comp)
	{
		if (UNavigationSystemV1* NavSys = GetNavigationSystemOf(Comp))
		{
			NavSys->OnComponentUnregistered(&Comp);
		}
	}

	void UpdateComponentData(UActorComponent& Comp)
	{
		if (UNavigationSystemV1* NavSys = GetNavigationSystemOf(Comp))
		{
			NavSys->UpdateComponentInNavOctree(Comp);
		}
	}
}

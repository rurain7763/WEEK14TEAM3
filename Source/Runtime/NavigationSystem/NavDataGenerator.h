#pragma once

#include "Containers/Array.h"
#include "NavigationDirtyArea.h"

// UE: Engine/Public/AI/NavDataGenerator.h
// 내비 데이터(ANavigationData)를 만드는 쪽의 공통 부모. 데이터 종류마다 생성기가 다르다 (NavMesh → FRecastNavMeshGenerator).
// 데이터 액터는 생성기를 소유만 하고, 무엇을 어떻게 만드는지는 모른다.
class FNavDataGenerator
{
public:
	virtual ~FNavDataGenerator() = default;

	// 모든 타일을 처음부터 다시 만든다. 시작했으면 true
	// UE는 작업을 비동기 태스크로 띄우고 바로 돌아온다. Kurisu는 이 안에서 끝까지 만든다.
	virtual bool RebuildAll() { return false; }

	// 지오메트리가 바뀐 영역과 겹치는 부분만 다시 만든다
	virtual void RebuildDirtyAreas(const TArray<FNavigationDirtyArea>& DirtyAreas) {}

	// 진행 중인 빌드가 끝날 때까지 기다린다 (Kurisu는 동기 빌드라 할 일이 없다)
	virtual void EnsureBuildCompletion() {}

	// 진행 중인 빌드를 버린다
	virtual void CancelBuild() {}

	virtual bool IsBuildInProgress() const { return false; }
};

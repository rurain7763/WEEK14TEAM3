#include "EnginePCH.h"
#include "NavigationData.h"

ANavigationData::~ANavigationData()
{
	// 생성기는 이 액터(DestNavMesh)를 가리키므로 액터보다 먼저 정리한다
	if (NavDataGeneratorPtr)
	{
		NavDataGeneratorPtr->CancelBuild();
		NavDataGeneratorPtr.reset();
	}
}

void ANavigationData::RebuildAll()
{
	ConditionalConstructGenerator();

	if (NavDataGeneratorPtr)
	{
		NavDataGeneratorPtr->RebuildAll();
	}
}

void ANavigationData::ConditionalConstructGenerator()
{
	// UE는 월드 설정(런타임 생성 모드, 에디터 여부)을 보고 생성기를 만들지 정한다. Kurisu는 없으면 항상 만든다.
	if (NavDataGeneratorPtr == nullptr)
	{
		ConstructGenerator();
	}
}

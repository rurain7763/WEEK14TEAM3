#include "EnginePCH.h"
#include "NavigationElement.h"
#include "UObject/Object.h"
#include "UObject/UObjectHash.h"
#include "Core/EngineLog.h"

FNavigationElementHandle::FNavigationElementHandle(const UObject* Object, uint64 InSubElementId)
    : OwnerUObject(Object)
    , OwnerUUID(Object ? Object->GetUUID() : 0)
    , SubElementId(InSubElementId)
{
}

const UObject* FNavigationElementHandle::GetLiveUObject() const
{
	uint32 LiveUUID = 0;
	if (TryGetLiveObjectUUID(OwnerUObject, nullptr, LiveUUID) && LiveUUID == OwnerUUID)
	{
		return OwnerUObject;
	}
	return nullptr;
}

FNavigationElement::FNavigationElement(const INavRelevantInterface& NavRelevant, uint64 InSubElementId)
    : OwnerUObject(dynamic_cast<const UObject*>(&NavRelevant))
    , SubElementId(InSubElementId)
{
	InitializeFromInterface(&NavRelevant);
}

TSharedPtr<const FNavigationElement> FNavigationElement::CreateFromNavRelevantInterface(const INavRelevantInterface& NavRelevantInterface)
{
	return MakeShared<FNavigationElement>(NavRelevantInterface);
}

void FNavigationElement::InitializeFromInterface(const INavRelevantInterface* NavRelevantInterface)
{
	if (NavRelevantInterface == nullptr)
	{
		return;
	}

	Bounds = NavRelevantInterface->GetNavigationBounds();
	GeometryTransform = NavRelevantInterface->GetNavigableGeometryTransform();
	GeometryExportType = NavRelevantInterface->HasCustomNavigableGeometry();

	// UE는 BindWeakLambda로 객체가 사라지면 호출되지 않게 한다. 여기서는 등록 해제 시 요소를 버리는 것으로 대신한다.
	CustomGeometryExportDelegate.Add(
	    [NavRelevantInterface](const FNavigationElement&, FNavigableGeometryExport& OutGeometry, bool& bOutShouldExportDefaultGeometry)
	    {
		    bOutShouldExportDefaultGeometry = NavRelevantInterface->DoCustomNavigableGeometryExport(OutGeometry);
	    });

	if (!Bounds.IsValid())
	{
		KRS_LOG(Warning, "Initializing a FNavigationElement from '{}' that provides invalid navigation bounds.", GetName());
	}

	if (!NavRelevantInterface->IsNavigationRelevant())
	{
		KRS_LOG(Warning, "Initializing a FNavigationElement from '{}' for which 'IsNavigationRelevant()' returns 'false'.", GetName());
	}
}

FString FNavigationElement::GetName() const
{
	return OwnerUObject ? OwnerUObject->GetName() : FString("None");
}

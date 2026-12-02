#pragma once

#include "GameFramework/Actor.h"
#include "TriggerBase.generated.h"

class UShapeComponent;

UCLASS()
class ATriggerBase : public AActor
{
	GENERATED_BODY()

public:
	ATriggerBase();
	UShapeComponent* GetCollisionComponent() const;

protected:
	void SetCollisionComponent(UShapeComponent* InCollisionComponent);
};

UCLASS()
class ATriggerBox : public ATriggerBase
{
	GENERATED_BODY()

public:
	ATriggerBox();
};

UCLASS()
class ATriggerSphere : public ATriggerBase
{
	GENERATED_BODY()

public:
	ATriggerSphere();
};

UCLASS()
class ATriggerCapsule : public ATriggerBase
{
	GENERATED_BODY()

public:
	ATriggerCapsule();
};

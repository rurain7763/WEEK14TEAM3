#include "EnginePCH.h"
#include "GameFramework/TriggerBase.h"
#include "Components/BoxComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/ScriptComponent.h"
#include "Components/SphereComponent.h"

ATriggerBase::ATriggerBase()
{
	CreateDefaultSubobject<UScriptComponent>("Script");
}

UShapeComponent* ATriggerBase::GetCollisionComponent() const
{
	return Cast<UShapeComponent>(GetRootComponent());
}

void ATriggerBase::SetCollisionComponent(UShapeComponent* InCollisionComponent)
{
	InCollisionComponent->SetCollisionProfileName(FName("Trigger"));
	SetRootComponent(InCollisionComponent);
}

ATriggerBox::ATriggerBox()
{
	auto* Box = CreateDefaultSubobject<UBoxComponent>("CollisionComp");
	Box->BoxExtent = FVector(40.0f, 40.0f, 40.0f);
	SetCollisionComponent(Box);
}

ATriggerSphere::ATriggerSphere()
{
	auto* Sphere = CreateDefaultSubobject<USphereComponent>("CollisionComp");
	Sphere->SphereRadius = 40.0f;
	SetCollisionComponent(Sphere);
}

ATriggerCapsule::ATriggerCapsule()
{
	auto* Capsule = CreateDefaultSubobject<UCapsuleComponent>("CollisionComp");
	Capsule->CapsuleRadius = 40.0f;
	Capsule->CapsuleHalfHeight = 80.0f;
	SetCollisionComponent(Capsule);
}

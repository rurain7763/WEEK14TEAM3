#pragma once

#include "TopDown/TopDownGameMode.h"
#include "WorldTravelDemoGameMode.generated.h"

UCLASS()
class AWorldTravelDemoGameMode : public ATopDownGameMode
{
	GENERATED_BODY()

public:
	virtual void StartToLeaveMap() override;
};

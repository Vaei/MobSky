// Copyright (c) Jared Taylor

#include "MobSkyActors.h"

#include "MobCloudComponent.h"
#include "MobDayCycleComponent.h"
#include "MobWeatherComponent.h"
#include "Components/PostProcessComponent.h"
#include "MobSkyComponent.h"

AMobSky::AMobSky()
{
	PrimaryActorTick.bCanEverTick = false;

	Sky = CreateDefaultSubobject<UMobSkyComponent>(TEXT("Sky"));
	RootComponent = Sky;
}

AMobDayCycle::AMobDayCycle()
{
	PrimaryActorTick.bCanEverTick = false;

	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));

	Exposure = CreateDefaultSubobject<UPostProcessComponent>(TEXT("Exposure"));
	Exposure->SetupAttachment(RootComponent);
	Exposure->bUnbound = true;
	Exposure->Priority = 10.f;

	DayCycle = CreateDefaultSubobject<UMobDayCycleComponent>(TEXT("DayCycle"));

#if WITH_EDITORONLY_DATA
	// The clock runs wherever the player is, so World Partition must never stream it out.
	bIsSpatiallyLoaded = false;
#endif
}

AMobWeather::AMobWeather()
{
	PrimaryActorTick.bCanEverTick = false;

	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	Weather = CreateDefaultSubobject<UMobWeatherComponent>(TEXT("Weather"));

#if WITH_EDITORONLY_DATA
	// The weather is everywhere the player is, so World Partition must never stream it out.
	bIsSpatiallyLoaded = false;
#endif
}

AMobCloud::AMobCloud()
{
	PrimaryActorTick.bCanEverTick = false;

	// A scene root, so a volume can be moved while a layer's proxy stays on the camera.
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));

	Cloud = CreateDefaultSubobject<UMobCloudComponent>(TEXT("Cloud"));
	Cloud->SetupAttachment(RootComponent);
}

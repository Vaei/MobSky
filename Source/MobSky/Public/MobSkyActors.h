// Copyright (c) Jared Taylor

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "MobSkyActors.generated.h"

class UMobCloudComponent;
class UMobDayCycleComponent;
class UMobWeatherComponent;
class UPostProcessComponent;
class UMobSkyComponent;

/** The sky, placed in a level. Where it is placed does not matter: the dome follows the camera. */
UCLASS(ClassGroup=(Mob), HideCategories=(Input, Replication, Collision, HLOD, Physics, Networking, Cooking))
class MOBSKY_API AMobSky : public AActor
{
	GENERATED_BODY()

public:
	AMobSky();

	UMobSkyComponent* GetSky() const { return Sky; }

protected:
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Sky", meta=(AllowPrivateAccess="true"))
	TObjectPtr<UMobSkyComponent> Sky;
};

/**
 * The time of day, placed in a level. Turns the level's directional light into the sun and the moon and drives
 * the sky's look from the clock. Where it is placed does not matter.
 */
UCLASS(ClassGroup=(Mob), HideCategories=(Input, Collision, HLOD, Physics, Networking, Cooking))
class MOBSKY_API AMobDayCycle : public AActor
{
	GENERATED_BODY()

public:
	AMobDayCycle();

	UMobDayCycleComponent* GetDayCycle() const { return DayCycle; }

protected:
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Time", meta=(AllowPrivateAccess="true"))
	TObjectPtr<UMobDayCycleComponent> DayCycle;

	/** Carries each look's exposure bias. Unbound, and above the level's own volumes for that one setting. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Time", meta=(AllowPrivateAccess="true"))
	TObjectPtr<UPostProcessComponent> Exposure;
};

/** The weather, placed in a level. Drives the clouds, rain, wind, lightning and wetness. Where it is placed does not matter. */
UCLASS(ClassGroup=(Mob), HideCategories=(Input, Collision, HLOD, Physics, Networking, Cooking))
class MOBSKY_API AMobWeather : public AActor
{
	GENERATED_BODY()

public:
	AMobWeather();

	UMobWeatherComponent* GetWeather() const { return Weather; }

protected:
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Weather", meta=(AllowPrivateAccess="true"))
	TObjectPtr<UMobWeatherComponent> Weather;
};

/** A cloud layer or volume, placed in a level. A layer ignores where it is placed; a volume is where it is placed. */
UCLASS(ClassGroup=(Mob), HideCategories=(Input, Replication, Collision, HLOD, Physics, Networking, Cooking))
class MOBSKY_API AMobCloud : public AActor
{
	GENERATED_BODY()

public:
	AMobCloud();

	UMobCloudComponent* GetCloud() const { return Cloud; }

protected:
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Clouds", meta=(AllowPrivateAccess="true"))
	TObjectPtr<UMobCloudComponent> Cloud;
};

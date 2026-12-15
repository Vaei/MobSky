// Copyright (c) Jared Taylor

#pragma once

#include "CoreMinimal.h"
#include "MobWeatherTypes.generated.h"

/** The kinds of weather. A storm is typhoon grade. */
UENUM(BlueprintType)
enum class EMobWeatherType : uint8
{
	Clear,
	/** Heat haze: a white, washed-out sky and short visibility, with little cloud. */
	Hazy,
	Overcast,
	Rain,
	Storm,
	Count UMETA(Hidden),
};

/**
 * Everything one kind of weather changes. The weather blends between these, so every field has to make
 * sense halfway between two of them.
 */
USTRUCT(BlueprintType)
struct MOBSKY_API FMobWeatherState
{
	GENERATED_BODY()

	/** Added to each cloud layer's own coverage. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Clouds", meta=(UIMin="-1", UIMax="1"))
	float CloudCoverage = 0.f;

	/** Each cloud layer's density, scaled. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Clouds", meta=(UIMin="0.25", UIMax="3", ClampMin="0"))
	float CloudDensity = 1.f;

	/** Added to each layer's variety: up builds towers, down flattens them into sheets. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Clouds", meta=(UIMin="-1", UIMax="1"))
	float CloudTowers = 0.f;

	/** How dark and heavy the cloud is underneath, 0 to 1. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Clouds", meta=(UIMin="0", UIMax="1", ClampMin="0", ClampMax="1"))
	float CloudGloom = 0.f;

	/** The wind at the ground, in metres a second. The cloud layers' own winds are scaled with it. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Wind", meta=(UIMin="0", UIMax="50", ClampMin="0"))
	float WindSpeed = 3.f;

	/** How much of the wind comes in gusts, 0 to 1. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Wind", meta=(UIMin="0", UIMax="1", ClampMin="0", ClampMax="1"))
	float Gusts = 0.2f;

	/** How hard it rains, 0 to 1. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Rain", meta=(UIMin="0", UIMax="1", ClampMin="0", ClampMax="1"))
	float Rain = 0.f;

	/** Lightning strikes a minute. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Rain", meta=(UIMin="0", UIMax="10", ClampMin="0"))
	float Lightning = 0.f;

	/** The haze's density, scaled. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Air", meta=(UIMin="0.25", UIMax="8", ClampMin="0"))
	float Haze = 1.f;

	/** The haze's colour, multiplied. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Air", meta=(HideAlphaChannel))
	FLinearColor HazeTint = FLinearColor::White;

	/** How much of the sun gets through: the key light and the sunrise and sunset glow, scaled. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Light", meta=(UIMin="0", UIMax="1", ClampMin="0", ClampMax="1"))
	float Sun = 1.f;

	/** How far the sky's colours go to grey, 0 to 1. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Light", meta=(UIMin="0", UIMax="1", ClampMin="0", ClampMax="1"))
	float SkyGrey = 0.f;

	/** Stops of exposure added, so a dark storm still reads. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Light", meta=(UIMin="-2", UIMax="2"))
	float Exposure = 0.f;

	static FMobWeatherState Lerp(const FMobWeatherState& A, const FMobWeatherState& B, float Alpha);
};

/** How long one kind of weather lasts when the scheduler picks it, and how likely it is to be picked. */
USTRUCT(BlueprintType)
struct MOBSKY_API FMobWeatherOdds
{
	GENERATED_BODY()

	/** Relative chance of being picked next, among the kinds that may follow the current one. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Schedule", meta=(ClampMin="0"))
	float Weight = 1.f;

	/** How many game hours it lasts, picked between these. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Schedule", meta=(ClampMin="0"))
	FVector2D Hours = FVector2D(2.f, 6.f);
};

/** What the weather lays over one cloud layer's authored values. */
struct MOBSKY_API FMobCloudWeather
{
	float CoverageOffset = 0.f;
	float DensityScale = 1.f;
	float VarietyOffset = 0.f;
	float Gloom = 0.f;
	float WindScale = 1.f;
};

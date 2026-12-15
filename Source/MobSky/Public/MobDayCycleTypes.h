// Copyright (c) Jared Taylor

#pragma once

#include "CoreMinimal.h"
#include "MobDayCycleTypes.generated.h"

/** Where the day is, by the sun rather than the clock, so it holds at any latitude and season. */
UENUM(BlueprintType)
enum class EMobDayPhase : uint8
{
	Night,
	/** From first light until the sun has cleared the horizon. */
	Dawn,
	Day,
	/** From the sun reaching the horizon until the last light has gone. */
	Dusk,
};

/**
 * How everything looks at one point of the day. The day cycle blends between these by the sun's height.
 *
 * Sky colours are final: what the dome draws, not a tint the sun multiplies. Night is never black: it is
 * a lit blue and violet sky that fills the world through the sky light, with the moon as the key.
 */
USTRUCT(BlueprintType)
struct MOBSKY_API FMobDayLook
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Sky", meta=(HideAlphaChannel))
	FLinearColor Zenith = FLinearColor(0.12f, 0.3f, 0.8f);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Sky", meta=(HideAlphaChannel))
	FLinearColor Horizon = FLinearColor(0.6f, 0.75f, 0.95f);

	/** The planet below the horizon, seen from height. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Sky", meta=(HideAlphaChannel))
	FLinearColor Ground = FLinearColor(0.05f, 0.08f, 0.12f);

	/** The hot band on the horizon under the sun. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Glow", meta=(HideAlphaChannel))
	FLinearColor GlowColor = FLinearColor(1.f, 0.35f, 0.08f);

	/** Added over the sky, so above 1 it burns. 0 by day. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Glow", meta=(UIMin="0", UIMax="6", ClampMin="0"))
	float GlowIntensity = 0.f;

	/** How far up the sky the glow climbs, as a share of the way to the zenith. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Glow", meta=(UIMin="0.02", UIMax="1", ClampMin="0.01"))
	float GlowHeight = 0.2f;

	/** How tightly the glow gathers under the sun. Low wraps it round the whole horizon. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Glow", meta=(UIMin="0.25", UIMax="8", ClampMin="0.1"))
	float GlowFocus = 2.f;

	/** The wider, higher band over the glow: pink and violet where the glow is orange. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Glow", meta=(HideAlphaChannel))
	FLinearColor AfterglowColor = FLinearColor(0.9f, 0.3f, 0.6f);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Glow", meta=(UIMin="0", UIMax="3", ClampMin="0"))
	float AfterglowIntensity = 0.f;

	/** The dusky band rising opposite the sun at twilight: the planet's own shadow on the air. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Glow", meta=(HideAlphaChannel))
	FLinearColor ShadowColor = FLinearColor(0.2f, 0.16f, 0.45f);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Glow", meta=(UIMin="0", UIMax="1", ClampMin="0", ClampMax="1"))
	float ShadowAmount = 0.f;

	/** How strongly the glow breaks into rays fanning out of the sun. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Glow", meta=(UIMin="0", UIMax="1", ClampMin="0", ClampMax="1"))
	float Rays = 0.f;

	/** How much of the stars, the galaxy and the nebulae show through the air. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Sky", meta=(UIMin="0", UIMax="1", ClampMin="0", ClampMax="1"))
	float SpaceVisibility = 0.f;

	/** The sun's disc and halo. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Sun", meta=(HideAlphaChannel))
	FLinearColor SunColor = FLinearColor(1.f, 0.97f, 0.9f);

	/** How many times its size the sun's disc grows to on the horizon. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Sun", meta=(UIMin="1", UIMax="5", ClampMin="1"))
	float SunSwell = 1.f;

	/** The key light: the sun by day, the moon by night. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Light", meta=(HideAlphaChannel))
	FLinearColor KeyColor = FLinearColor(1.f, 0.96f, 0.9f);

	/** The key light's intensity against the level's own setting for it. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Light", meta=(UIMin="0", UIMax="2", ClampMin="0"))
	float KeyIntensity = 1.f;

	/** What fills the shade: the sky light's intensity, and the ambient clouds and fog take. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Light", meta=(UIMin="0", UIMax="4", ClampMin="0"))
	float SkyLightIntensity = 1.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Light", meta=(HideAlphaChannel))
	FLinearColor Ambient = FLinearColor(0.35f, 0.45f, 0.6f);

	/** Haze over the world: how thick, and its colour. Night reads as night through blue haze rather than black. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Haze", meta=(UIMin="0", UIMax="40", ClampMin="0"))
	float HazeDensity = 4.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Haze", meta=(HideAlphaChannel))
	FLinearColor HazeAlbedo = FLinearColor(0.9f, 0.9f, 0.9f);

	/** Stops of exposure added on top of auto exposure. Positive keeps night readable. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Camera", meta=(UIMin="-3", UIMax="3"))
	float ExposureBias = 0.f;

	static FMobDayLook Lerp(const FMobDayLook& A, const FMobDayLook& B, float Alpha);
};

/** What a day cycle tells the sky, over what the sky has authored. */
struct MOBSKY_API FMobSkyDrive
{
	FLinearColor Zenith = FLinearColor::Black;
	FLinearColor Horizon = FLinearColor::Black;
	FLinearColor Ground = FLinearColor::Black;
	FLinearColor Glow = FLinearColor::Black;
	FLinearColor Afterglow = FLinearColor::Black;
	FLinearColor Shadow = FLinearColor::Black;
	FLinearColor SunColor = FLinearColor::White;
	FLinearColor MoonColor = FLinearColor::White;
	FLinearColor Ambient = FLinearColor::Black;
	FLinearColor HazeAlbedo = FLinearColor::White;

	/** Towards each, in world space. */
	FVector SunDirection = FVector::UpVector;
	FVector MoonDirection = -FVector::UpVector;

	float GlowIntensity = 0.f;
	float GlowHeight = 0.2f;
	float GlowFocus = 2.f;
	float AfterglowIntensity = 0.f;
	float ShadowAmount = 0.f;
	float Rays = 0.f;
	float SunSwell = 1.f;
	float SpaceVisibility = 0.f;
	float MoonRadius = 1.f;
	float MoonHalo = 0.f;
	float SkyLightIntensity = 1.f;
	float HazeDensity = 4.f;
	/** How much of the lens flare shows: none once the sun is down. */
	float FlareScale = 1.f;
};

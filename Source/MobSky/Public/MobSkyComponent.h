// Copyright (c) Jared Taylor

#pragma once

#include "CoreMinimal.h"
#include "Components/StaticMeshComponent.h"
#include "MobCloudTypes.h"
#include "MobDayCycleTypes.h"
#include "MobSkyComponent.generated.h"

class UMaterialInstanceDynamic;
class USceneCaptureComponentCube;
class USkyLightComponent;
class UTextureCube;
class UTextureRenderTargetCube;

/** A nebula on the backdrop. Far enough away to have no parallax; fly-through nebulae are cloud volumes. */
USTRUCT(BlueprintType)
struct MOBSKY_API FMobSkyNebula
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Nebula")
	bool bEnabled = true;

	/** Where it is in the sky. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Nebula", meta=(Units="Degrees"))
	float Yaw = 0.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Nebula", meta=(Units="Degrees", UIMin="-90", UIMax="90"))
	float Pitch = 20.f;

	/** How much sky it covers, as an angular radius. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Nebula", meta=(Units="Degrees", UIMin="1", UIMax="60", ClampMin="0.5", ClampMax="80"))
	float Radius = 12.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Nebula", meta=(HideAlphaChannel))
	FLinearColor ColorA = FLinearColor(0.9f, 0.2f, 0.45f);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Nebula", meta=(HideAlphaChannel))
	FLinearColor ColorB = FLinearColor(0.2f, 0.5f, 1.f);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Nebula", meta=(ClampMin="0"))
	float Brightness = 1.5f;

	/** How much dark dust is threaded through it. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Nebula", meta=(UIMin="0", UIMax="2", ClampMin="0"))
	float Dust = 0.8f;

	/** How finely the gas breaks up. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Nebula", meta=(UIMin="0.2", UIMax="3", ClampMin="0.05"))
	float NoiseScale = 0.8f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Nebula")
	float Seed = 0.f;

	/**
	 * How far away it is: the nearer, the more it moves against the stars as the camera moves, and the more
	 * its near and far sides part. 0 puts it infinitely far, with no parallax.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Nebula", meta=(Units="Centimeters", ClampMin="0"))
	float Distance = 20000000.f;
};

/**
 * The sky: atmosphere, planet, stars, galaxy and nebulae, on a dome that follows the camera.
 *
 * How much air is above the camera decides how much of the atmosphere is drawn, so the sky goes from
 * blue on the ground to black with the planet's rim below you in space, with no game code. Set
 * GroundZ and VacuumZ to the world's own.
 *
 * The galaxy and nebulae are static, so in a game they are baked into a cube once at BeginPlay and the
 * dome reads that. The editor always marches them live, which is what lets you tune them.
 */
UCLASS(ClassGroup=(Mob), meta=(BlueprintSpawnableComponent),
	HideCategories=(Collision, Physics, Lighting, HLOD, Navigation, VirtualTexture, Mobile, RayTracing, Materials))
class MOBSKY_API UMobSkyComponent : public UStaticMeshComponent
{
	GENERATED_BODY()

public:
	UMobSkyComponent();

	/** World Z of the ground: full air. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Air")
	float GroundZ = 0.f;

	/** World Z where the air runs out. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Air")
	float VacuumZ = 6096000.f;

	/** Radius of the planet, for how far the horizon dips and how big the planet looks from above. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Air", meta=(ClampMin="100000"))
	float PlanetRadius = 637100000.f;

	/** Writes the ambient into MobLights' fog collection, so clouds and fog go blue by day and dark in vacuum. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Air")
	bool bDrivesAmbient = true;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Air", meta=(HideAlphaChannel, EditCondition="bDrivesAmbient"))
	FLinearColor DayAmbient = FLinearColor(0.35f, 0.45f, 0.6f);

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Air", meta=(HideAlphaChannel, EditCondition="bDrivesAmbient"))
	FLinearColor NightAmbient = FLinearColor(0.02f, 0.025f, 0.04f);

	/** The ambient above the air, where only starlight and the planet's glow are left. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Air", meta=(HideAlphaChannel, EditCondition="bDrivesAmbient"))
	FLinearColor SpaceAmbient = FLinearColor(0.03f, 0.035f, 0.05f);

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Atmosphere", meta=(HideAlphaChannel))
	FLinearColor Zenith = FLinearColor(0.12f, 0.3f, 0.8f);

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Atmosphere", meta=(HideAlphaChannel))
	FLinearColor Horizon = FLinearColor(0.6f, 0.75f, 0.95f);

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Atmosphere", meta=(HideAlphaChannel))
	FLinearColor Sunset = FLinearColor(1.f, 0.42f, 0.15f);

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Atmosphere", meta=(HideAlphaChannel))
	FLinearColor Night = FLinearColor(0.004f, 0.006f, 0.015f);

	/** The planet below the horizon, lit. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Atmosphere", meta=(HideAlphaChannel))
	FLinearColor Ground = FLinearColor(0.05f, 0.08f, 0.12f);

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Atmosphere", meta=(UIMin="1", UIMax="12", ClampMin="0.5"))
	float HorizonExponent = 4.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Atmosphere", meta=(Units="Degrees", UIMin="0.1", UIMax="3", ClampMin="0.01"))
	float SunRadius = 1.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Atmosphere", meta=(ClampMin="0"))
	float SunIntensity = 20.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Atmosphere", meta=(UIMin="2", UIMax="2000", ClampMin="1"))
	float HaloExponent = 250.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Atmosphere", meta=(ClampMin="0"))
	float HaloIntensity = 0.8f;

	/** How far the sun's rim melts into the sky: 0 is a hard edge, 1 a soft milky ball. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Sun and Moon", meta=(UIMin="0", UIMax="1", ClampMin="0", ClampMax="1"))
	float SunSoftness = 0.35f;

	/** How much the sun wavers near the horizon, its rows sliding sideways as through rising heat. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Sun and Moon", meta=(UIMin="0", UIMax="2", ClampMin="0"))
	float SunShimmer = 1.f;

	/** Thin strips of air cut across the lower half of a setting sun. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Sun and Moon", meta=(UIMin="0", UIMax="1", ClampMin="0", ClampMax="1"))
	float SunBands = 0.6f;

	/** The milky glow that whitens the sun's middle and spills past its rim. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Sun and Moon", meta=(UIMin="0", UIMax="1", ClampMin="0", ClampMax="1"))
	float SunMilk = 0.5f;

	/** The same for the moon, which a day cycle draws. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Sun and Moon", meta=(UIMin="0", UIMax="1", ClampMin="0", ClampMax="1"))
	float MoonSoftness = 0.4f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Sun and Moon", meta=(UIMin="0", UIMax="2", ClampMin="0"))
	float MoonShimmer = 0.5f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Sun and Moon", meta=(UIMin="0", UIMax="1", ClampMin="0", ClampMax="1"))
	float MoonMilk = 0.6f;

	/** How thick the band of air on the planet's rim looks from above it. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Atmosphere", meta=(UIMin="0.001", UIMax="0.1", ClampMin="0.0001"))
	float LimbWidth = 0.012f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Atmosphere", meta=(ClampMin="0"))
	float LimbIntensity = 1.2f;

	/** Turns the whole of space round the vertical. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Space", meta=(Units="Degrees"))
	float SpaceYaw = 0.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Stars", meta=(ClampMin="0"))
	float StarBrightness = 1.f;

	/** How many cells cross a cube face for the faint and the bright stars, and how many cells hold one. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Stars", meta=(ClampMin="8"))
	float FaintStarCells = 700.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Stars", meta=(UIMin="0", UIMax="1", ClampMin="0", ClampMax="1"))
	float FaintStarChance = 0.2f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Stars", meta=(ClampMin="8"))
	float BrightStarCells = 140.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Stars", meta=(UIMin="0", UIMax="1", ClampMin="0", ClampMax="1"))
	float BrightStarChance = 0.25f;

	/** How steeply brightness falls away. High is mostly faint stars and a few bright ones. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Stars", meta=(UIMin="1", UIMax="30", ClampMin="1"))
	float StarMagnitude = 16.f;

	/** How much stars shimmer through air. None in vacuum, whatever this says. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Stars", meta=(UIMin="0", UIMax="1", ClampMin="0"))
	float Twinkle = 0.35f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Galaxy", meta=(ClampMin="0"))
	float GalaxyBrightness = 10.f;

	/** Tilt and turn of the galaxy's plane, which is where the band crosses the sky. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Galaxy", meta=(Units="Degrees"))
	float GalaxyTilt = 60.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Galaxy", meta=(Units="Degrees"))
	float GalaxyYaw = 30.f;

	/** Which way along the band the core lies. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Galaxy", meta=(Units="Degrees"))
	float GalaxySpin = 0.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Galaxy", meta=(UIMin="0", UIMax="3", ClampMin="0"))
	float GalaxyDust = 1.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Galaxy", meta=(UIMin="1", UIMax="6", ClampMin="1"))
	float GalaxyArms = 2.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Galaxy", meta=(UIMin="0.1", UIMax="1", ClampMin="0.05"))
	float GalaxyArmTightness = 0.3f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Galaxy", meta=(ClampMin="0"))
	float GalaxyBulge = 2.5f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Galaxy", meta=(HideAlphaChannel))
	FLinearColor GalaxyDiscColor = FLinearColor(0.75f, 0.82f, 1.f);

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Galaxy", meta=(HideAlphaChannel))
	FLinearColor GalaxyBulgeColor = FLinearColor(1.f, 0.8f, 0.55f);

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Galaxy", meta=(UIMin="8", UIMax="48", ClampMin="4", ClampMax="48"))
	int32 GalaxySteps = 24;

	/** Other galaxies, as sprites: how many cells cross a cube face and how many hold one. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Galaxy", meta=(ClampMin="1"))
	float DistantGalaxyCells = 6.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Galaxy", meta=(UIMin="0", UIMax="1", ClampMin="0", ClampMax="1"))
	float DistantGalaxyChance = 0.35f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Galaxy", meta=(ClampMin="0"))
	float DistantGalaxyBrightness = 1.5f;

	/** Angular radius of the largest. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Galaxy", meta=(Units="Degrees", ClampMin="0.05"))
	float DistantGalaxySize = 1.2f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Nebulae", meta=(TitleProperty="Radius"))
	TArray<FMobSkyNebula> Nebulae;

	/**
	 * Draws the sun's lens flare over the view: ghosts, a halo and a starburst. It fades as opaque geometry,
	 * the horizon or the cloud layers cover the sun, and translucent glass does not cover it.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Lens Flare")
	bool bLensFlare = true;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Lens Flare", meta=(EditCondition="bLensFlare", ClampMin="0"))
	float FlareIntensity = 1.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Lens Flare", meta=(EditCondition="bLensFlare", ClampMin="0"))
	float GhostAmount = 0.3f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Lens Flare", meta=(EditCondition="bLensFlare", ClampMin="0"))
	float HaloAmount = 0.025f;

	/** The spikes' brightness where they leave the sun's disc, against the disc's own. 1 makes the sun and its star one shape. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Lens Flare", meta=(EditCondition="bLensFlare", ClampMin="0"))
	float StarburstAmount = 1.f;

	/** How far the starburst's spikes reach at f/16, in screen heights. They stretch and shrink with the f-number. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Lens Flare", meta=(EditCondition="bLensFlare", UIMin="0.02", UIMax="1", ClampMin="0.001"))
	float StarburstLength = 0.3f;

	/**
	 * The aperture's blade count. An even count gives that many spikes and an odd count twice as many, so 7 blades
	 * make a 14-point star. Overridden by the camera's depth of field blade count when it sets one.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Lens Flare", meta=(EditCondition="bLensFlare", ClampMin="3", ClampMax="16"))
	int32 ApertureBlades = 7;

	/** The f-number: f/16 and up throws long sharp spikes, f/4 and below a soft round glow. Overridden by the camera's depth of field f-stop when it sets one. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Lens Flare", meta=(EditCondition="bLensFlare", UIMin="1.4", UIMax="32", ClampMin="1"))
	float ApertureFStop = 16.f;

	/** Turns the blades, and with them the spikes and the ghosts' corners, on the screen. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Lens Flare", meta=(EditCondition="bLensFlare", Units="Degrees"))
	float ApertureRotation = 15.f;

	/** How strongly the spikes split into colour as they widen away from the sun. 0 leaves them the sun's colour. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Lens Flare", meta=(EditCondition="bLensFlare", UIMin="0", UIMax="2", ClampMin="0"))
	float StarburstFringe = 1.f;

	/** Scene depth past which a pixel counts as sky, so anything nearer covers the sun. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Lens Flare", AdvancedDisplay, meta=(EditCondition="bLensFlare", Units="Centimeters", ClampMin="0"))
	float FlareSkyDepth = 10000000.f;

	/** How far past the screen's edge, in screen heights, the sun keeps a fading flare. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Lens Flare", AdvancedDisplay, meta=(EditCondition="bLensFlare", ClampMin="0.001"))
	float FlareEdgeMargin = 0.08f;

	/**
	 * Draws the air between the camera and the world. Distance turns blue and pale and fades into the sky
	 * behind it, thinner the higher it is seen from. The cloud layers fade through the same air.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Haze")
	bool bHaze = true;

	/** Clean air, against Earth's at sea level. Thicker air turns distance blue sooner. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Haze", meta=(EditCondition="bHaze", UIMin="0", UIMax="10", ClampMin="0"))
	float AirDensity = 1.f;

	/**
	 * Water droplets, dust and smoke, against the clearest day's. How far you can see: 1 is about 100 km,
	 * 4 about 35 km, 20 a smoggy city's 8 km.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Haze", meta=(EditCondition="bHaze", UIMin="0", UIMax="40", ClampMin="0"))
	float HazeDensity = 4.f;

	/** Height over which the haze thins by e. Low keeps it in the valleys and lets peaks stand clear of it. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Haze", meta=(EditCondition="bHaze", Units="Centimeters", ClampMin="1000"))
	float HazeHeight = 120000.f;

	/** What the haze scatters of the light it stops: pale grey for water, warm for dust, brown for smog. The rest is absorbed. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Haze", meta=(EditCondition="bHaze", HideAlphaChannel))
	FLinearColor HazeAlbedo = FLinearColor(0.9f, 0.9f, 0.9f);

	/** How strongly the haze glows round the sun. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Haze", meta=(EditCondition="bHaze", UIMin="0", UIMax="1", ClampMin="0"))
	float HazeSunScatter = 0.2f;

	/** How much of its light the haze throws forward, which is how tight the glow round the sun is. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Haze", meta=(EditCondition="bHaze", UIMin="0", UIMax="0.95", ClampMin="0", ClampMax="0.99"))
	float HazeAnisotropy = 0.76f;

	/** Height over which clean air thins by e. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Haze", AdvancedDisplay, meta=(EditCondition="bHaze", Units="Centimeters", ClampMin="1000"))
	float AirHeight = 800000.f;

	/** Clean air's scattering per channel, scaled by AirScatteringScale. Blue scatters most, which is why the sky and distance are blue. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Haze", AdvancedDisplay, meta=(EditCondition="bHaze", HideAlphaChannel))
	FLinearColor AirScattering = FLinearColor(0.175f, 0.409f, 1.f);

	/** Clean air's scattering per kilometre at sea level. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Haze", AdvancedDisplay, meta=(EditCondition="bHaze", ClampMin="0"))
	float AirScatteringScale = 0.0331f;

	/** The clearest day's haze extinction per kilometre at the ground, which HazeDensity scales. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Haze", AdvancedDisplay, meta=(EditCondition="bHaze", ClampMin="0"))
	float HazeExtinctionScale = 0.0233f;

	/** Bakes the galaxy and nebulae into a cube at BeginPlay, so a game never marches them per pixel. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Cost")
	bool bBakeSpace = true;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Cost", meta=(EditCondition="bBakeSpace", ClampMin="64", ClampMax="4096"))
	int32 BakeResolution = 1024;

	/**
	 * Lights the world from this sky with a movable sky light of its own: the ambient that fills what the sun
	 * does not reach, blue under air and next to nothing in space. It is recaptured as the air above the view
	 * or the sun changes, not every frame. Skipped when the world already has a sky light.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Sky Light")
	bool bDrivesSkyLight = true;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Sky Light", meta=(EditCondition="bDrivesSkyLight", ClampMin="0"))
	float SkyLightIntensity = 1.f;

	/**
	 * Draws the sky into the panorama target in MobSky's settings, which is what a MobMaterials surface with
	 * Sky Reflection reads. Recaptured with the sky light.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Sky Light")
	bool bDrivesPanorama = true;

	/**
	 * A cubemap reflected in place of the dome while there is air above the view, for the detail a reflection
	 * shows that the dome does not draw, such as clouds. Above the horizon only, and it gives way to the dome as the air runs out.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Sky Light", meta=(EditCondition="bDrivesPanorama"))
	TSoftObjectPtr<UTextureCube> PanoramaCubemap;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Sky Light", meta=(EditCondition="bDrivesPanorama", ClampMin="0"))
	float PanoramaCubemapIntensity = 1.f;

	/** Recaptures once the air above the view has changed by this much since the last capture. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Sky Light", AdvancedDisplay, meta=(ClampMin="0.001", ClampMax="0.5"))
	float RecaptureAirStep = 0.02f;

	/** Resolution of each face of the cube the panorama is drawn from. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Sky Light", AdvancedDisplay, meta=(ClampMin="16", ClampMax="1024"))
	int32 PanoramaCaptureResolution = 128;

	/** Radius of the dome. Larger than anything you can see, and no more. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Cost", AdvancedDisplay, meta=(ClampMin="100000"))
	float DomeRadius = 50000000.f;

	UFUNCTION(BlueprintCallable, Category="Sky")
	void RefreshSky();

	/** Bakes space again, after changing the galaxy or a nebula at runtime. */
	UFUNCTION(BlueprintCallable, Category="Sky")
	void BakeSpace();

	/** The haze as MPC_MobSky carries it, seen from a camera at ViewZ. All zero extinction while bHaze is off. */
	void PackHaze(float ViewZ, FLinearColor (&Out)[MobSkyParams::HazeVectorCount]) const;

	/** How much air is above a height: 1 at GroundZ, 0 at VacuumZ, thinning fastest near the ground. */
	UFUNCTION(BlueprintPure, Category="Sky")
	float GetAirAmount(float WorldZ) const;

	/** Keeps the dome on the view and tells it how much air is overhead. The subsystem calls this every frame. */
	void FollowView(const FVector& ViewLocation);

	/** Takes a pending bake's captures. The subsystem calls this every frame. */
	void TickBake(float DeltaTime);

	/** Recaptures the sky light and the panorama when the sky has changed enough. The subsystem calls this every frame. */
	void TickEnvironment(float DeltaTime, const FVector& ViewLocation, const FVector& KeyDirection);

	/**
	 * Takes the sky's colours, sun, moon, ambient, sky light and haze from a day cycle instead of the authored
	 * values, until ClearDrive. The day cycle calls this every tick.
	 */
	void SetDrive(const FMobSkyDrive& InDrive);

	/** Goes back to the authored look. */
	void ClearDrive();

	/** What a day cycle is driving, or null while the authored look holds. */
	const FMobSkyDrive* GetDrive() const { return bDriven ? &Drive : nullptr; }

	/** Recaptures the sky light and the panorama on the next tick, however little the sky has changed. */
	UFUNCTION(BlueprintCallable, Category="Sky")
	void RecaptureEnvironment();

	virtual void OnRegister() override;
	virtual void OnUnregister() override;
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

#if WITH_EDITOR
	virtual void PostEditChangeProperty(FPropertyChangedEvent& PropertyChangedEvent) override;
#endif

protected:
	void ApplyParameters(UMaterialInstanceDynamic* Target) const;

	/** Writes the driven look over the authored one, or switches the dome back to the authored look. */
	void ApplyDrive(UMaterialInstanceDynamic* Target) const;

	FMobSkyDrive Drive;
	bool bDriven = false;

	/** The sun as of the last environment capture, and real seconds since it. */
	FVector CapturedSun = FVector::ZeroVector;
	float SinceCapture = 0.f;
	UMaterialInstanceDynamic* MakeInstance(UMaterialInterface* Parent);

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> Instance;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> SpaceInstance;

	UPROPERTY(Transient)
	TObjectPtr<UStaticMeshComponent> SpaceDome;

	UPROPERTY(Transient)
	TObjectPtr<USceneCaptureComponentCube> Capture;

	UPROPERTY(Transient)
	TObjectPtr<UTextureRenderTargetCube> SpaceTarget;

	/** Creates the sky light and the panorama capture, in a game world that has none of its own. */
	void SetupEnvironment();
	void CaptureEnvironment(const FVector& ViewLocation);

	UPROPERTY(Transient)
	TObjectPtr<USkyLightComponent> SkyLight;

	UPROPERTY(Transient)
	TObjectPtr<USceneCaptureComponentCube> PanoramaCapture;

	UPROPERTY(Transient)
	TObjectPtr<UTextureRenderTargetCube> PanoramaCube;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> PanoramaInstance;

	/** The air and the sun as of the last capture; air below zero forces the next. */
	float CapturedAir = -1.f;
	FVector CapturedKey = FVector::ZeroVector;
	/** Captures taken while shaders may still be compiling, and the time until the next. */
	int32 EnvironmentRetakes = 0;
	float EnvironmentClock = 0.f;
	bool bEnvironmentWasCompiling = false;

	FLinearColor LastState = FLinearColor(-1.f, -1.f, -1.f, -1.f);

	/** Captures a bake still has to take, the time until the next, and whether its material was compiling. */
	int32 BakeRetakes = 0;
	float BakeClock = 0.f;
	bool bWasCompiling = false;
};

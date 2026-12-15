# Mob Sky

Sky for the mobile forward rendering path: volumetric clouds you fly through, an atmosphere that thins to space with altitude, and a space backdrop of stars, a galaxy, distant galaxies and nebulae. All of it is evaluated in materials.

Requires **MobLights**: it reuses MobLights' shader library, fog noise and material generator helpers, and takes the key light, ambient and clock from `MPC_MobFog`.

UE5.8+

> [!CAUTION]
> Under heavy development - changelog not progressed yet

## Setting up

1. Enable MobSky. Run **Light → Generate Fog Materials** once if MobLights' fog was never generated.
2. **Sky → Generate Materials.**
3. **Sky → Place → Sky**, then **Sky → Place → Cloud Layer** for each deck.
4. On the sky, set **GroundZ** and **VacuumZ** to your world's ground and the height where the air runs out.
5. Use a Directional Light **actor** for the sun. MobLights' fog subsystem follows the brightest one, and the sky and clouds read it from there.

For day and night, **Sky → Place → Day Cycle**. It turns the level's directional light into the sun by day and the moon by night, and sets the sky's look from the clock. Drag **TimeOfDay** in its details to preview any hour in the viewport. In play, `mob.Time.Debug 1` shows the clock, rates and what it drives.

For weather, **Sky → Place → Weather**. It drives the clouds and the rain, and wets the ground MobMaterials draws. Through the day cycle it also dims the sun and greys the sky. Set **StartWeather** to preview a weather in the viewport. In play, `mob.Weather.Set Rain` turns to rain and `mob.Weather.Debug 1` shows what it is doing. Run **Sky → Generate Materials** once for the rain's materials, then build `NS_MobRain` with `Tools/Weather/build_rain.py`.

A layer follows the camera, so where it is placed does not matter; set **BaseHeight** and **TopHeight**. A **Cloud Volume** stays where it is put. Give it an **EmissiveColor** and it becomes a nebula you can fly into.

Cloud layers render in a **render pass** by default: marched at half resolution before the base pass, accumulated over frames, and composited into the translucency pass by `M_MobCloudComposite`. Only the view being played through (or the realtime editor viewport) runs it; every other view, and anything with the pass off, marches the layers in their own material at full resolution. Volumes always use their material.

From above the air, the sky paints the heaviest deck onto the planet past the layer's reach, so storms carry on to the horizon.

## Troubleshooting

| Symptom | Cause |
|---|---|
| Clouds and sky lit from straight above | No directional light *actor*. A light component on some other actor is not found |
| Space is black or green in play but fine in the editor | The bake captured before the space shaders compiled. It retakes itself for the first few seconds; `mob.Sky.Bake 0` in DefaultEngine.ini `[ConsoleVariables]` marches space live to confirm |
| Stars show in daylight | **VacuumZ** is too low, so the camera is treated as being above the air |
| Clouds grainy at their edges | With `mob.Clouds.RenderPass 0`, the material march only averages its dither across 2x2 pixel quads, and only on D3D. Raise **StepCount**, or leave the pass on |
| Clouds trail behind a fast turn | Lower `mob.Clouds.History`, or `mob.Clouds.Checkerboard 0` |
| Clouds shimmer while the view is still | `mob.Clouds.History` is too low. At 0.985 a still view averages about 66 marches of each pixel |
| No clouds for the first second of play | The pass waits for its noise textures to finish building in an uncooked build |
| Clouds vanish in the distance | **MaxDistance** / **ReachPerHeight** on the layer |
| No haze on the world | **bHaze** off, `mob.Sky.Haze 0`, or `M_MobHazeTransmit` / `M_MobHazeInscatter` not generated |
| Water, glass or particles stand out unhazed in the distance | Translucency draws after the haze. Call `MobHazeUnpack` and `MobHazeApply` from `/MobSky/Public/MobHaze.ush` in that material, fed the eight `Haze*` vectors of `MPC_MobSky` |
| Nothing renders at all | Materials not generated, or MobLights' `MPC_MobFog` missing |
| Day cycle does nothing | Run **Sky → Generate Materials** again after updating, so the dome has the day cycle's parameters. `mob.Time` in the console says whether a light and a sky were found |
| Day cycle's light snaps back or never turns | The light isn't movable. Play makes it movable and logs a warning; set it in the level |
| Night is too bright or too dark | **ExposureBias** and **SkyLightIntensity** on **NightLook**. A post process volume in the level with a priority above 10 overrides the exposure bias |
| Clock stops in play | Something froze it. `mob.Time` lists the reasons it is held for |
| No rain | `NS_MobRain` missing or **RainSystem** empty on the weather. The rain only spawns in play |
| Streets stay dry in rain | The material's weather collection is not in **WetnessCollections** on the weather |
| Clouds don't change with the weather | The layers are volumes. Weather only drives cloud layers |
| No lens flare | `M_MobLensFlare` not generated, **bLensFlare** off, or the sun is behind anything nearer than **FlareSkyDepth** |
| Lens flare shows through a hull or frame | That surface is translucent and writes no depth. Only opaque geometry covers the sun |

Console: `mob.Clouds.Enable`, `mob.Sky.Enable` (show/hide, for measuring cost), `mob.Sky.Haze`, `mob.Sky.Bake`, `mob.Clouds.RenderPass`, `mob.Clouds.Resolution` (0.5 is half resolution), `mob.Clouds.History` (0.985), `mob.Clouds.Checkerboard` (1 marches one pixel of each 2x2 block a frame and rebuilds the rest from history), `mob.Sky.LensFlare`. Set `mob.Clouds.RenderPass` in `[ConsoleVariables]` to A/B from the first frame; `-ExecCmds` arrives after BeginPlay.

## Tuning

**Day cycle:**
- **Rate** is game seconds per real second: 30 is a 48 minute day. **SunriseRate** and **SunsetRate** multiply it while the sun is inside **HorizonWindow**, so 0.25 makes a sunset last four times as long.
- **Latitude**, **Declination** and **SolarNoon** decide when the sun rises and how high it climbs. The defaults are Tokyo in mid August.
- **Drama** makes sunrise and sunset stronger or weaker in one go.
- **DayLook**, **SunriseLook**, **SunsetLook**, **TwilightLook** and **NightLook** are blended by the sun's height, at the angles in **LookElevations**. A look has the sky and light settings for that time of day.
- From code or Blueprint, `TravelTo` runs the clock forward to a time over a few seconds, `SetTimeOfDay` cuts to it, and `Freeze` stops it until each reason is released. Missions, crowds and stealth can ask `GetPhase`, `IsTimeBetween` or `GetDarkness`, or bind `OnPhaseChanged` and `OnHourChanged`.

**Weather:**
- **Presets** hold what each weather looks like. Most of a preset is about the clouds and the light; **Rain**, **Lightning** and **WindSpeed** set the rest.
- **Odds** set how likely each weather is to come next and how many game hours it lasts. A storm only follows rain, and rain only follows overcast or a storm.
- **TransitionHours** is how long one weather takes to turn into the next. Time skips speed it up.
- From code or Blueprint, `SetWeather` turns to a weather over some seconds and `Freeze` holds it. Police, traffic and anything else can read `GetWeather`, `GetRainIntensity`, `GetVisibility` (in centimetres), `GetWindVelocity` and `GetWetness`.
- Audio hooks: `OnLightning` gives the strike's place, distance and thunder delay, and **RainSound** and **WindSound** loops get an `Intensity` parameter.

Weather console: `mob.Weather` prints the state, `mob.Weather.Set Storm 20` turns to a storm over 20 seconds, `mob.Weather.Auto 0` stops the scheduler, `mob.Weather.Next` moves on now and `mob.Weather.Strike` throws a lightning strike.

**Nebulae** each have a **Distance**. Nearer nebulae move against the stars as the camera moves, and 0 puts one infinitely far.

Console: `mob.Time` prints the state. `mob.Time.Set 1830` cuts to a time, `mob.Time.Travel 600 4` runs there over 4 seconds and `mob.Time.Skip 3` runs 3 hours on. `mob.Time.Rate`, `mob.Time.SunriseRate`, `mob.Time.SunsetRate` and `mob.Time.Drama` read or set those values. `mob.Time.Freeze 1` stops the clock.

**Cloud layer:**
- **Coverage** is the share of sky that is cloud: the weather map is equalised, so 0.45 covers about 45%. Drive it at runtime with `SetCoverage`.
- **Density** controls how quickly light dies inside the cloud.
- **CoverageScale** is the size of the weather tile (a few clusters of cloud cross it), **ShapeScale** how big a billow is.
- **BottomFade** and **TopFade** set a flat base or towering tops.
- **Powder** darkens thin edges seen away from the sun. Distant cloud fades through the sky's **Haze**.
- **MacroScale** and **MacroAmount** are the planet's weather: cyclones, fronts and clear regions that push Coverage up and down across hundreds of kilometres. 0 gives the same weather everywhere.
- **Detail** and **Shadow** are shader permutations. Turn them off for a thin, cheap layer such as cirrus.
- **StepCount** is the march budget.

**Sky:**
- Atmosphere colours, sun disc and halo, and the planet limb.
- **Sun and Moon**: **SunSoftness** melts the rim into the sky. **SunShimmer** makes a low sun waver as if seen through rising heat, and **SunBands** cuts thin strips of air across it. **SunMilk** whitens its middle and spreads a soft glow round it. The moon has its own softness, shimmer and milk. Set them all to 0 for a hard disc.
- Stars: cell counts, chance and magnitude.
- Galaxy: tilt, yaw, spin, arms, dust and bulge.
- **Nebulae**: up to two, placed by yaw, pitch and radius.
- **bBakeSpace** bakes the galaxy and nebulae into a cube at BeginPlay, so a game never marches them per pixel. The editor always marches them live.
- **DayAmbient**, **NightAmbient** and **SpaceAmbient** feed `MPC_MobFog.AmbientColor` while **bDrivesAmbient** is on.

**Haze:**
- Distance turns blue and pale and fades into the sky colour behind it, thinner the higher the camera. Two full-screen passes, nothing marched.
- **HazeDensity** sets how far you can see: 1 is about 100 km, 4 about 35 km, 20 a smoggy city's 8 km. **AirDensity** sets how blue distance goes.
- **HazeHeight** keeps the haze in the valleys; peaks above a few multiples of it stand clear.
- **HazeAlbedo** tints it: pale grey for water haze, warm for dust, brown for smog. **HazeSunScatter** and **HazeAnisotropy** set the glow round the sun.

**Lens flare:**
- **FlareIntensity** scales **GhostAmount**, **HaloAmount** and **StarburstAmount**; **StarburstLength** is in screen heights.
- The flare fades as opaque geometry, the horizon or the cloud render pass covers the sun. Glass covers nothing.
- For a matching glare on glass, call `MobSunVisibility` from `/MobSky/Public/MobLensFlare.ush` in a translucent material that reads `MPC_MobFog.SunPlanet`.

## Changelog

### 1.0.0

* Initial release
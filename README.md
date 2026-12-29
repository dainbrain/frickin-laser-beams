# Frickin Laser Beams

Arma Reforger mod that gives every laser built on the **RHS: Status Quo** light system a visible beam, so IR lasers are actually usable for lasing targets and deconfliction.

- **IR lasers**: faint, see-through beam through night vision (RHS NVGs, NV-System, or any mod using base-game night-vision gadgets), tinted by the NODs like the rest of the scene. Visible to you, other players and aircraft.
- **Visible lasers**: red or green beam shown to everyone at night. It fades out around sunrise and is hidden in daylight, then fades back in after sunset.
- **Low / high power**: on lasers with both IR modes, high power is brighter. Detected from RHS's own light settings, not names.
- **Realistic range**: the beam dims and widens with distance, and dies out smoothly toward the end of its rated range. IR high power 2 km and low power 600 m (AN/PEQ-15 specs), visible lasers 1 km.
- **Uneven air**: within about 60 m a beam is slowly drifting brighter and fainter stretches, never an even rod, and the part within a few metres of your eyes carries a few dust specks. Edges stay soft.
- **Weather**: beams are faintest on a clear night and brighter in fog and rain.
- **Glow at the laser**: a small soft glow that gets bigger and brighter the more the laser points at you, and smaller and dimmer with distance.
- **In vehicles**: the beam of a rifle carried by someone sitting in a vehicle is hidden, so it doesn't shine through the cab.
- Works with any mod's lasers that use `RHS_LightDevice` (RHS PEQs, NGAL, LTSU, PERST, Bundeswehr LLM01, WCS NcSTAR, ...). Lasers are detected by their narrow cone, not by name.
- Also lets RHS IR dots show through NV-System goggles.
- **Sensors** (with the compat mods below): a TV / night-vision sensor view shows IR beams without NODs; a thermal view shows none, since near-IR lasers don't show on thermal. A sensor shown on a screen in the world (targeting-pod MFD, tablet) shows IR beams on that screen only.

## Requirements

RHS: Status Quo. Nothing else: beam meshes are built in script, and the glow materials ship with this mod.

## Compat mods

Separate small mods, so this one keeps RHS as its only requirement. Each needs this mod plus the mod it bridges.

| Mod | Adds |
|---|---|
| Frickin Laser Beams - SOFLAM | A beam and target sparkle for every SOFLAM designation (SOFLAM Integration Core). NV mode of GTG devices sees IR beams, thermal doesn't. |
| Frickin Laser Beams - AC-130 | The AC-130U Spooky laser leaves from its real aperture and lights up the ground where it lands. Console TV mode sees IR beams, WHOT/BHOT don't. Needs the SOFLAM compat. |
| Frickin Laser Beams - GRS NVGs | GRS goggles count as night vision, and GRS weapon lasers (NGAL, MAWL) get this beam in place of their own. |
| Frickin Laser Beams - RVX | A beam and target sparkle for every RVX laser spot (A-10, AAWS pods, RVX handheld designators). A targeting pod in TV mode shows IR beams on its MFD picture only. |
| Frickin Laser Beams - WCS | A beam and target sparkle for WCS handheld laser designators, and an IR pointer from AH-64D / AH-6M sights to their designated target for buddy sparkle. WCS gun cameras see IR beams in day and night mode, weapon sights in night mode only (in day mode your NODs decide), thermal never. WCS thermal goggles don't. |

## Multiplayer

Each client draws the beams locally from laser state RHS already replicates, so the mod adds no network traffic. Put it on the server's mod list so every client loads it.

## Performance

Two small meshes per active laser, attached to the laser so the engine moves them every frame. Script only re-measures beam length (one raycast per active laser) every 50 ms, rebuilds the beam (about 0.05 ms) when your view of it has changed enough (12 times a second for a beam within 60 m, where the drifting haze shows), and drops to a check every 250 ms while no beam is showing. Lasers from compat mods are re-placed every frame while one is on, because they are not attached to anything. Nothing runs on the dedicated server.

## Tuning

Constants at the top of `IRB_LaserBeams` in `Scripts/Game/IRB_LaserBeams.c`:

- `LEVEL_IR_HIGH`, `LEVEL_IR_LOW`, `LEVEL_VISIBLE`: brightness (+4 = half as bright)
- `RANGE_IR_HIGH`, `RANGE_IR_LOW`, `RANGE_VISIBLE`, `FADE_START`: rated range and where the fade begins
- `BEAM_PIXEL`: on-screen thickness
- `PER_CAMERA`: set to `false` to ignore sensors that show IR on their own screen only
- `DAY_FADE_HOURS`, `DAY_FADE_LEVELS`: how long and how far visible beams fade around sunset and sunrise
- `SPARKLE_LEVEL`, `SPARKLE_PIXELS`: the target sparkle of compat-mod lasers
- `POWER_GUNSHIP`, `POWER_JET`, `POWER_HELI`, `POWER_DESIGNATOR`, `POWER_BEAM`: how much brighter than a PEQ on high the lasers of compat mods are
- `AIR_FOG`, `AIR_RAIN`: how much fog and rain brighten beams

And at the top of `IRB_Strip` in `Scripts/Game/IRB_Strip.c`: `GLOW_SIZE`, `GLOW_LEVEL`, `GLOW_AIM` and the rest of the glow, the softness of the beam (`WIDTH_SCALE`), the haze (`HAZE_*`) and the dust specks (`DUST_*`).

Materials live in `FrickenLaserBeams/Materials/` (additive glow, one file per brightness step and colour), listed in `Scripts/Game/IRB_Strip.c`.

## Writing a compat mod

Depend on this mod and the mod you bridge, then register once per game start on the client (for example from a modded `ArmaReforgerScripted.OnGameStart`):

- `IRB_Viewer`: override `GetView()` to say what the local player is looking through: `IRB_EView.SEES_IR` (TV, CCD or night vision filling the view), `IRB_EView.NO_IR` (thermal), `IRB_EView.SCREEN_IR` (TV, CCD or night vision on a screen in the world; also override `GetCameraIndex()` to return the world camera index that renders it) or `IRB_EView.NONE` (not in use). Optionally override `GetCamera()` when the picture comes from a separate sensor camera. Register with `IRB_LaserBeams.RegisterViewer()`.
- `IRB_LaserSource`: override `CollectLasers()` and call `IRB_LaserBeams.AddLaser(emitter, spot)` for each active laser (with a third argument above 1 for a high-power aircraft laser: how many times wider than a PEQ-15 it spreads; and a fourth for its power, one of `IRB_LaserBeams.POWER_*`), or `AddSpot(spot)` when only the spot is known. Register with `IRB_LaserBeams.RegisterSource()`.
- `IRB_MountedLaser`: a weapon laser of another system, drawn exactly like an RHS laser (beam and glow ride on the weapon). Override `GetDevice()`, `GetKind()` and `GetBeam()`, make one per laser and register it with `IRB_LaserBeams.RegisterMounted()`.
- Night-vision goggles from another mod: mod `IRB_LaserBeams.OtherNVOn()` to return true while they are on, and `NVDimmer()` if their look needs beams drawn dimmer.

Use laser state the other mod already syncs to clients, so nothing new goes over the network.

## Credits

Mesh-stretching idea from IZLID by Tonic.

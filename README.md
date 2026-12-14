# Fricken' Laser Beams

Arma Reforger mod that gives every laser built on the **RHS: Status Quo** light system a visible beam, so IR lasers are actually usable for lasing targets and deconfliction.

- **IR lasers**: faint, see-through beam through night vision (RHS NVGs, NV-System, or any mod using base-game night-vision gadgets), tinted by the NODs like the rest of the scene. Visible to you, other players and aircraft.
- **Visible lasers**: red or green beam shown to everyone.
- **Low / high power**: on lasers with both IR modes, high power is brighter. Detected from RHS's own light settings, not names.
- **Realistic range**: the beam fades out smoothly over the second half of its rated range. IR high power 2 km and low power 600 m (AN/PEQ-15 specs), visible lasers 1 km.
- Works with any mod's lasers that use `RHS_LightDevice` (RHS PEQs, NGAL, LTSU, PERST, Bundeswehr LLM01, WCS NcSTAR, ...). Lasers are detected by their narrow cone, not by name.
- Also lets RHS IR dots show through NV-System goggles.

## Requirements

RHS: Status Quo. Nothing else: beam meshes are built in script, and the glow materials ship with this mod.

## Multiplayer

Each client draws the beams locally from laser state RHS already replicates, so the mod adds no network traffic. Put it on the server's mod list so every client loads it.

## Performance

A few small meshes per active laser, attached to the laser so the engine moves them every frame. Script only re-measures beam length (one raycast per active laser) every 50 ms. Nothing runs on the dedicated server.

## Tuning

Constants at the top of `IRB_LaserBeams` in `Scripts/Game/IRB_LaserBeams.c`:

- `LEVEL_IR_HIGH`, `LEVEL_IR_LOW`, `LEVEL_VISIBLE`: brightness (+4 = half as bright)
- `RANGE_IR_HIGH`, `RANGE_IR_LOW`, `RANGE_VISIBLE`, `FADE_START`: rated range and where the fade begins
- `BEAM_PIXEL`: on-screen thickness

Materials live in `FrickenLaserBeams/Materials/` (additive glow, one file per brightness level and colour).

## Credits

Mesh-stretching idea from IZLID by Tonic.

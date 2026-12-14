# Fricken' Laser Beams

Arma Reforger mod that gives every laser built on the **RHS: Status Quo** light system a visible beam.

- **IR lasers**: beam shows through night vision (RHS NVGs, NV-System, or any mod using base-game night-vision gadgets). Visible to you, other players, and aircraft, out to 4 km.
- **Visible lasers**: coloured beam (red / green / yellow) shown to everyone.
- Works with any mod's lasers that use `RHS_LightDevice` (RHS PEQs, NGAL, LTSU, PERST, Bundeswehr LLM01, WCS NcSTAR, ...). Lasers are detected by their narrow cone, not by name.
- Also lets RHS IR dots show through NV-System goggles.

## Requirements

- RHS: Status Quo. Nothing else: the beam uses base-game tracer mesh and glow materials.

## Multiplayer

The beam is drawn locally by each client from laser state RHS already replicates, so it adds no network traffic. Put the mod on the server's mod list so every client loads it.

## Performance

One mesh per beam segment, attached to the laser so the engine moves it every frame. Script only re-measures beam length (one raycast per active laser) every 50 ms. Nothing runs on the dedicated server.

## Tuning

Constants at the top of `IRB_LaserBeams` in `Scripts/Game/IRB_LaserBeams.c`: beam width, minimum on-screen thickness, range, own-beam start distance, debug logging.

## Credits

Mesh-stretching idea from IZLID by Tonic.

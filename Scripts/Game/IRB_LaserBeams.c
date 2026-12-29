// Frickin Laser Beams - gives every laser built on the RHS light system a visible beam.
//
// Why: RHS lasers only show a beam through volumetric fog scattering, so on clear
// nights the beam is invisible: useless for lasing targets or deconfliction.
//
// How: each laser gets two glowing parts (local only, never replicated), attached to the laser device so the
// engine moves them with the weapon every frame for free. IRB_Strip builds them:
//   - beam: a flat strip with soft edges, always turned to this client's camera. Never thinner than a pixel,
//     so no dots, and the same thickness through binoculars and scopes. It widens (SPREAD) and dims with
//     distance as real light thins out, down to nothing at the rated range (IR high 2 km / low 600 m like a PEQ-15)
//   - glow: a soft disc on the laser, bigger and brighter the more the laser points at this client
// Materials (IRB_Strip.MAT_*) are our own additive glow: see-through like real beam scatter, no shadows.
// Script only re-measures the beam length (one raycast) every TICK_MS.
// Method credit: IZLID / Tonic (a beam mesh up to the hit point).
//
// Which lights: any RHS light with a pencil-thin cone (lasers). Illuminators, flashlights,
// chemlights etc. have wide cones and are skipped. Works for any mod using RHS_LightDevice.
// IR lasers show only through this client's night vision (RHS NVGs, or any base-game
// NIGHT_VISION gadget such as NV-System); visible lasers show to everyone.
// Devices with two IR lasers: the brighter one (RHS LV) is high power.
// Visible (red/green) beams fade out around sunset/sunrise and are hidden in daylight.
//
// Hooks for compat mods (no dependency the other way):
//   - IRB_Viewer: "the local player is looking through a sensor" - TV/CCD/NV sees IR beams,
//     thermal sees no beams at all (near-IR lasers don't show on thermal), even with NODs on.
//     A sensor shown on a screen in the world (targeting-pod MFD, tablet) can show IR beams on
//     that screen only: the beams are then masked to its camera.
//   - IRB_LaserSource: lasers from other systems (designators, targeting pods) drawn as a beam
//     from the emitter plus a sparkle on the spot, IR only. High-power ones (gunships) can spread:
//     a glow at the aircraft, a beam that widens and dims on the way down. Light on the ground is up to the source.
//   - IRB_MountedLaser: weapon lasers of other systems, drawn exactly like an RHS laser.
// What shows is decided per client; IR beams can also be limited to chosen cameras (screens).
// RHS's own IR lights and dots stay per client.
//
// Client-side visual only. Must still be on the server mod list so clients load it.

enum IRB_EView
{
	NONE,    // no sensor in use: the player's own NODs decide
	SEES_IR, // TV / CCD / NV sensor filling the view: IR beams show
	NO_IR,   // thermal etc.: no beams at all
	SCREEN_IR // TV / CCD / NV sensor on a screen in the world: IR beams show on that camera only
}

enum IRB_ELaserKind
{
	NONE,
	IR_LOW,  // IR: shown only through this client's night vision
	IR_HIGH,
	VISIBLE  // shown to everyone, coloured like the laser
}

//! Compat mods: subclass and register once on the client (IRB_LaserBeams.RegisterViewer).
//! Reports what the local player is looking through right now.
class IRB_Viewer
{
	IRB_EView GetView()
	{
		return IRB_EView.NONE;
	}

	//! Optional: the sensor camera, so beams keep their thin look at its position and zoom.
	//! false = use the screen camera.
	bool GetCamera(out vector pos, out float fovDeg)
	{
		return false;
	}

	//! SCREEN_IR only: world camera index (0-31) that renders the sensor's picture
	int GetCameraIndex()
	{
		return -1;
	}
}

//! Compat mods: subclass and register once on the client (IRB_LaserBeams.RegisterSource).
class IRB_LaserSource
{
	//! Called while IR can be seen here (NODs, or a sensor view or screen): every frame while any laser is on, a few times a
	//! second otherwise. For each active laser call IRB_LaserBeams.AddLaser(emitter, spot), or
	//! AddSpot(spot) when the emitter isn't known here. Keep the order stable from call to call.
	void CollectLasers()
	{
	}
}

//! Compat mods: a laser of another system fixed on a weapon, drawn like an RHS laser: beam and glow ride on the device.
//! Subclass, make one per laser and register it on the client (IRB_LaserBeams.RegisterMounted). It is dropped
//! once GetDevice() is gone.
class IRB_MountedLaser
{
	ref array<IEntity> m_aParts = {};        // IRB_Strip.PARTS: strip and glow
	ref array<ref Resource> m_aMesh = {};    // their meshes; must outlive the entities
	ref array<float> m_aBuilt = {};          // IRB_Strip.BUILT_SIZE
	int m_iMask = -1;                        // cameras the parts are set to render in

	void IRB_MountedLaser()
	{
		m_aParts.Resize(IRB_Strip.PARTS);
		m_aMesh.Resize(IRB_Strip.PARTS);
		for (int b = 0; b < IRB_Strip.BUILT_SIZE; b++)
		{
			m_aBuilt.Insert(-1);
		}
	}

	//! The entity the beam rides on; null once it is deleted
	IEntity GetDevice()
	{
		return null;
	}

	//! NONE while it is off
	IRB_ELaserKind GetKind()
	{
		return IRB_ELaserKind.NONE;
	}

	//! Of a visible laser: 1 = red, 2 = green
	int GetColour()
	{
		return 2;
	}

	//! Where it shines from and which way, in world space
	void GetBeam(out vector from, out vector dir)
	{
	}
}

modded class RHS_LightDevice
{
	// parallel to m_aLightEntities; null until the lights exist and are classified
	protected ref array<IRB_ELaserKind> m_aIRB_Kind;
	protected ref array<IEntity> m_aIRB_Beam; // IRB_Strip.PARTS per light: strip and glow
	protected ref array<ref Resource> m_aIRB_Mesh = {}; // their meshes, IRB_Strip.PARTS per light; must outlive the entities
	protected ref array<float> m_aIRB_Built = {}; // IRB_Strip.BUILT_SIZE per light: the view its strip was built for
	protected int m_iIRB_Mask = -1;           // cameras the IR beams are set to render in (-1 = all)
	protected bool m_bIRB_NoLasers;           // classified and none of the lights is a laser

	override void EOnInit(IEntity owner)
	{
		super.EOnInit(owner);
		IRB_LaserBeams.RegisterDevice(this);
	}

	override void OnDelete(IEntity owner)
	{
		if (m_aIRB_Kind)
		{
			for (int i = 0; i < m_aIRB_Kind.Count(); i++)
			{
				IRB_DeleteLaser(i);
			}
		}
		super.OnDelete(owner);
	}

	//! Flashlights etc.: nothing here will ever get a beam
	bool IRB_HasNoLasers()
	{
		return m_bIRB_NoLasers;
	}

	protected void IRB_DeleteLaser(int idx)
	{
		int first = idx * IRB_Strip.PARTS;
		for (int p = first; p < first + IRB_Strip.PARTS; p++)
		{
			if (m_aIRB_Beam[p])
				SCR_EntityHelper.DeleteEntityAndChildren(m_aIRB_Beam[p]);
			m_aIRB_Beam[p] = null;
		}
	}

	protected void IRB_SetLaserMask(int idx, int mask)
	{
		int first = idx * IRB_Strip.PARTS;
		for (int p = first; p < first + IRB_Strip.PARTS; p++)
		{
			if (m_aIRB_Beam[p])
				m_aIRB_Beam[p].SetCameraMask(mask);
		}
	}

	//! Checked every tick: the game can show hidden parts again (see IRB_LaserBeams.HidePart)
	protected void IRB_HideLaser(int idx)
	{
		int first = idx * IRB_Strip.PARTS;
		if (!m_aIRB_Beam[first])
			return; // never built

		for (int p = first; p < first + IRB_Strip.PARTS; p++)
		{
			IRB_LaserBeams.HidePart(m_aIRB_Beam[p]);
		}
	}

	//! Classify lights once: lasers vs not, and low/high power among IR lasers
	protected void IRB_InitKinds()
	{
		if (m_aLightEntities.IsEmpty())
			return; // lights not created yet: try again next tick

		m_aIRB_Kind = {};
		m_aIRB_Beam = {};
		m_bIRB_NoLasers = true;
		float maxIRLV = -1000;
		int irCount = 0;
		foreach (RHS_LightEntity l : m_aLightEntities)
		{
			IRB_ELaserKind kind = IRB_LaserBeams.LaserKind(l);
			if (kind != IRB_ELaserKind.NONE)
				m_bIRB_NoLasers = false;
			if (kind == IRB_ELaserKind.IR_HIGH)
			{
				irCount++;
				maxIRLV = Math.Max(maxIRLV, IRB_LaserBeams.DefaultLV(l));
			}
			m_aIRB_Kind.Insert(kind);
			for (int r = 0; r < IRB_Strip.PARTS; r++)
			{
				m_aIRB_Mesh.Insert(null);
				m_aIRB_Beam.Insert(null);
			}
			for (int b = 0; b < IRB_Strip.BUILT_SIZE; b++)
			{
				m_aIRB_Built.Insert(-1);
			}
		}

		// more than one IR laser: all but the brightest are low power
		if (irCount < 2)
			return;

		for (int i = 0; i < m_aIRB_Kind.Count(); i++)
		{
			if (m_aIRB_Kind[i] == IRB_ELaserKind.IR_HIGH && IRB_LaserBeams.DefaultLV(m_aLightEntities[i]) < maxIRLV)
				m_aIRB_Kind[i] = IRB_ELaserKind.IR_LOW;
		}
	}

	//! Update beams of this device. irMask: cameras that see IR (-1 all, 0 none). Returns beams shown.
	int IRB_Update(BaseWorld world, int irMask, bool visibleOn, bool dbg)
	{
		if (!m_aIRB_Kind)
		{
			IRB_InitKinds();
			if (!m_aIRB_Kind)
				return 0;
		}

		// IR beams follow the cameras that see IR; visible beams always render everywhere
		if (irMask != m_iIRB_Mask)
		{
			for (int m = 0; m < m_aIRB_Kind.Count(); m++)
			{
				if (m_aIRB_Kind[m] == IRB_ELaserKind.IR_LOW || m_aIRB_Kind[m] == IRB_ELaserKind.IR_HIGH)
					IRB_SetLaserMask(m, irMask);
			}
			m_iIRB_Mask = irMask;
		}

		int shown = 0;
		for (int idx = 0; idx < m_aIRB_Kind.Count(); idx++)
		{
			IRB_ELaserKind kind = m_aIRB_Kind[idx];
			if (kind == IRB_ELaserKind.NONE || !m_aLightEntities.IsIndexValid(idx))
				continue;

			RHS_LightEntity light = m_aLightEntities[idx];
			int first = idx * IRB_Strip.PARTS;
			bool active = IRB_IsLightActive(idx);

			if (dbg && m_bIsTurnedOn && light)
				Print("[IRB] " + light.GetPrefabData().GetPrefabName() + " kind=" + kind + " active=" + active + " rhsEnabled=" + light.IsEnabled() + " irMask=" + irMask + " visibleOn=" + visibleOn + " beam=" + (m_aIRB_Beam[first] != null));

			bool seen = visibleOn;
			if (kind != IRB_ELaserKind.VISIBLE)
				seen = irMask != 0;

			if (!light || !seen || !active)
			{
				IRB_HideLaser(idx);
				continue;
			}

			if (!m_aIRB_Beam[first])
			{
				bool ok = true;
				m_aIRB_Built[idx * IRB_Strip.BUILT_SIZE + 4] = -1; // new entities: they need their meshes again
				for (int n = first; n < first + IRB_Strip.PARTS; n++)
				{
					m_aIRB_Beam[n] = IRB_LaserBeams.SpawnPart(GetOwner());
					m_aIRB_Mesh[n] = null;
					if (!m_aIRB_Beam[n])
						ok = false;
				}
				if (!ok)
				{
					IRB_DeleteLaser(idx); // no half-built beams
					continue;
				}
				if (kind != IRB_ELaserKind.VISIBLE && m_iIRB_Mask != -1)
					IRB_SetLaserMask(idx, m_iIRB_Mask);
			}

			IRB_LaserBeams.DrawDevice(world, GetOwner(), light, kind, m_aIRB_Beam, m_aIRB_Mesh, first, m_aIRB_Built, idx * IRB_Strip.BUILT_SIZE);
			shown++;
		}
		return shown;
	}

	//! On a gun carried by someone sitting in a vehicle: RHS leaves the laser on, it would shine through the cab
	protected bool IRB_IsRiding()
	{
		IEntity holder = GetOwner();
		while (holder)
		{
			ChimeraCharacter man = ChimeraCharacter.Cast(holder);
			if (man)
				return man.IsInVehicle();
			holder = holder.GetParent();
		}
		return false; // on the ground, or a gun mounted on the vehicle itself
	}

	//! Is light entity #idx one of the modes currently emitting
	protected bool IRB_IsLightActive(int idx)
	{
		if (!m_bIsTurnedOn || IRB_IsRiding())
			return false;

		foreach (int lightId : m_iActiveLightId)
		{
			if (m_iAvailableLightTypes.IsIndexValid(lightId) && m_mLightEntityTypeMap.Get(m_iAvailableLightTypes[lightId]) == idx)
				return true;
		}
		return false;
	}
}

//! One laser to draw (IRB_LaserBeams.LayLaser)
class IRB_Beam
{
	int m_iColour;      // 0 = IR/white, 1 = red, 2 = green
	float m_fStart;     // m along the beam
	float m_fEnd;
	float m_fRange;     // m, where it has died out completely
	float m_fFadeStart; // m, where it starts to dim
	float m_fLevel;     // brightness at the laser
	float m_fSpread;    // m wider per metre
	bool m_bGlow;
	float m_fGlowDimmer; // levels
	float m_fGlowPower;  // levels brighter than a rifle laser: seen from further away, and from behind too
	float m_fGlowLift;   // m toward the camera, clear of what carries the laser
	float m_fGlowSight;  // m from the laser that don't count when checking for something in the way
}

class IRB_LaserBeams
{
	// ---------------- TUNING ----------------
	// brightness level of the main beam per mode: 0 = brightest ... 68 = dimmest; +4 = half as bright
	static const int LEVEL_IR_HIGH = 36;
	static const int LEVEL_IR_LOW  = 44;
	static const int LEVEL_VISIBLE = 36;

	// rated beam range per mode (m); beam stops at the first hit or here
	static const float RANGE_IR_HIGH = 2000; // AN/PEQ-15 high power
	static const float RANGE_IR_LOW  = 600;  // AN/PEQ-15 low power
	static const float RANGE_VISIBLE = 1000;
	static const float FADE_START    = 0.15; // fraction of the range where the fade begins

	// every laser widens on its way out. Real ones: AN/PEQ-15 0.5 mrad, SOFLAM 0.3 mrad; tripled for the bloom in NODs
	static const float SPREAD      = 0.0015; // beam width in metres per metre: 0.45 m wide at 300 m

	static const float BEAM_WIDTH = 0.002;  // m, beam thickness up close
	static const float BEAM_PIXEL = 0.0012; // rad, on-screen thickness (~1.2 px at 1080p); raise if it looks dotted
	static const float BEAM_START = -0.02;  // m from the emitter; negative starts inside the laser body so there's no gap
	static const float LASER_MAX_CONE = 1;  // deg, lights narrower than this are lasers (RHS lasers ~0.03, illuminators 15+)
	static const int   TICK_MS    = 50;     // beam length re-measured this often (position follows the gun every frame regardless)
	static const int   IDLE_TICKS = 5;      // while no beam is showing anywhere, only check every this many ticks
	static const bool  DEBUG      = false;  // log status every 2 s
	static const bool  PER_CAMERA = true;   // false: ignore sensors that show IR on their own screen only (SCREEN_IR)

	// visible (red/green) beams vs daylight: hidden from sunrise to sunset, fading in over this long after
	// sunset (and out before sunrise), DAY_FADE_LEVELS levels dimmer at the sunset end
	static const float DAY_FADE_HOURS  = 0.75;
	static const int   DAY_FADE_LEVELS = 12;

	// beams vs the air: faint on a clear night, brighter with more to scatter off (fog, rain, snow; snow mods drive rain)
	static const float AIR_FOG  = 3;   // fog 0..1: up to 1 + AIR_FOG times as bright
	static const float AIR_RAIN = 1;   // rain/snow 0..1, likewise

	// lasers from other systems (compat mods: designators, targeting pods)
	static const int   SPARKLE_LEVEL   = 23;   // middle of the spot sparkle
	static const float SPARKLE_PIXELS  = 30;   // smallest spot sparkle on screen, out to where its haze ends, in beam widths
	static const float SPARKLE_MIN     = 0.1;  // m, smallest sparkle up close
	static const float SENSOR_NEAR     = 3;    // m, no glow this close to the emitter: it would fill the sensor's own picture
	static const float SPOT_SMOOTH_S    = 0.1;  // s, the spot glides to each new report (sources report only a few times a second)
	static const float SPOT_SNAP        = 30;   // m, a jump this big is a new target: no glide

	// high-power aircraft lasers (AddLaser with a scale): an AN/PEQ-15 scaled up, same widening and dimming
	// outside lasers (see AddLaser): levels brighter than a PEQ-15 on high power (25 mW), +4 = twice as powerful
	static const float POWER_GUNSHIP    = 19;   // AC-130: 700 mW like a WESCAM MX-15 illuminator
	static const float POWER_JET        = 12;   // A-10 targeting pod
	static const float POWER_HELI       = 9;    // AH-64, AH-6/MH-6 sights
	static const float POWER_DESIGNATOR = 6;    // SOFLAM and other tripod or handheld designators
	static const float POWER_BEAM       = 0.7;  // share of that which shows in the beam: the rest is held back, so you can still see through it
	static const float SPREAD_NEAR      = 30;   // m, closer to the emitter than this (crew, sensors) it is drawn as a normal laser without glow: no glare down the beam
	// ----------------------------------------

	// parts per outside laser (world space): IRB_Strip's strip and glow, plus
	static const int EXT_SPARKLE = 2;
	static const int EXT_PARTS   = 3;

	protected static ref array<RHS_LightDevice> s_aDevices = {};
	protected static ref TraceParam s_Trace = new TraceParam();
	protected static ref IRB_Beam s_Beam = new IRB_Beam(); // the laser being drawn
	protected static float s_fNextDebug;
	protected static float s_fPixel = BEAM_PIXEL; // BEAM_PIXEL scaled down by the current zoom
	protected static vector s_vCamPos;            // camera the beams are shaped for
	protected static int s_iIRMask;               // cameras that see IR right now: -1 all (NODs etc.), 0 none, else screens
	protected static int s_iDayShift;             // current daylight dimming of visible beams, DAY_FADE_LEVELS = hidden
	protected static float s_fNextDayCheck;
	protected static float s_fAir;                // levels the beams are drawn brighter (negative) for fog and rain
	protected static float s_fNVDimmer;           // levels dimmer for the night vision in use (NVDimmer)
	protected static bool s_bIdle;                // nothing showed last tick
	protected static int s_iIdleTicks;

	protected static ref array<ref IRB_Viewer> s_aViewers = {};
	protected static IRB_Viewer s_ActiveViewer;   // the sensor filling the view, if any
	protected static IRB_Viewer s_ScreenViewer;   // first sensor showing IR on a screen only, if any
	protected static ref array<ref IRB_LaserSource> s_aSources = {};
	protected static ref array<ref IRB_MountedLaser> s_aMounted = {};
	protected static ref array<IEntity> s_aExtParts = {}; // pool, EXT_PARTS per outside laser
	protected static ref array<vector> s_aExtSpot = {};   // smoothed spot per outside laser
	protected static ref array<ref Resource> s_aExtMesh = {}; // meshes of s_aExtParts; must outlive SetObject, or the engine frees them
	protected static ref array<float> s_aExtBuilt = {};  // IRB_Strip.BUILT_SIZE per outside laser
	protected static int s_iExtUsed = -1;  // outside lasers drawn so far this pass; -1 outside CollectLasers
	protected static int s_iExtShown;      // outside lasers drawn last pass
	protected static int s_iExtMask = -1;  // cameras the pool parts are set to render in
	protected static bool s_bExtDue;       // a tick asked for a pass
	protected static float s_fExtTime;     // world time of the last pass
	protected static float s_fExtDt;       // seconds since then

	//------------------------------------------------------------------------------------------------
	static void RegisterDevice(RHS_LightDevice device)
	{
		if (!device || System.IsConsoleApp()) // dedicated server: never draws
			return;

		if (s_aDevices.Contains(device))
			return;

		s_aDevices.Insert(device);
		Arm();
	}

	//------------------------------------------------------------------------------------------------
	//! Compat mods: a sensor the local player can look through (see IRB_Viewer). Call on every game start.
	static void RegisterViewer(IRB_Viewer viewer)
	{
		if (!viewer || System.IsConsoleApp())
			return;

		if (!s_aViewers.Contains(viewer))
			s_aViewers.Insert(viewer);
		Arm();
	}

	//------------------------------------------------------------------------------------------------
	//! Compat mods: lasers from another system (see IRB_LaserSource). Call on every game start.
	static void RegisterSource(IRB_LaserSource source)
	{
		if (!source || System.IsConsoleApp())
			return;

		if (!s_aSources.Contains(source))
			s_aSources.Insert(source);
		Arm();
	}

	//------------------------------------------------------------------------------------------------
	//! Compat mods: a laser of another system fixed on a weapon (see IRB_MountedLaser)
	static void RegisterMounted(IRB_MountedLaser laser)
	{
		if (!laser || System.IsConsoleApp())
			return;

		s_aMounted.Insert(laser);
		Arm();
	}

	//------------------------------------------------------------------------------------------------
	//! (Re)arm on the current game's callqueue. Statics survive a new game or world, but its
	//! callqueue is new and its clock restarts, so timers left from the last one must be reset.
	protected static void Arm()
	{
		ScriptCallQueue cq = GetGame().GetCallqueue();
		cq.Remove(Tick);
		cq.CallLater(Tick, TICK_MS, true);
		cq.Remove(Frame);
		if (!s_aSources.IsEmpty())
			cq.CallLater(Frame, 0, true); // outside lasers follow moving emitters every frame

		s_fNextDayCheck = 0;
		s_fNextDebug = 0;
		s_bIdle = false;
	}

	//------------------------------------------------------------------------------------------------
	//! From IRB_LaserSource.CollectLasers only: IR beam from the emitter to the spot, plus a sparkle on it.
	//! scale: for high-power aircraft lasers, how many times wider than a PEQ-15 it spreads; 1 = normal beam.
	//! power: one of POWER_*: brighter at the laser, and it carries further before it fades
	static void AddLaser(vector emitter, vector spot, float scale = 1, float power = 0)
	{
		if (scale > 1 && power == 0)
			power = POWER_GUNSHIP; // compat mods from before 'power'
		DrawExternal(emitter, spot, true, scale, power);
	}

	//------------------------------------------------------------------------------------------------
	//! From IRB_LaserSource.CollectLasers only: sparkle on the spot, emitter unknown on this client
	static void AddSpot(vector spot)
	{
		DrawExternal(spot, spot, false, 1, 0);
	}

	//------------------------------------------------------------------------------------------------
	//! IR_HIGH / VISIBLE for lasers (low power is decided per device), NONE otherwise
	static IRB_ELaserKind LaserKind(RHS_LightEntity light)
	{
		if (!light || light.GetConeAngle() >= LASER_MAX_CONE)
			return IRB_ELaserKind.NONE;

		if (light.IsIR())
			return IRB_ELaserKind.IR_HIGH;

		return IRB_ELaserKind.VISIBLE;
	}

	//------------------------------------------------------------------------------------------------
	static float DefaultLV(RHS_LightEntity light)
	{
		RHS_LightEntityClass data = RHS_LightEntityClass.Cast(light.GetPrefabData());
		if (!data)
			return 0;

		return data.GetDefaultLV();
	}

	//------------------------------------------------------------------------------------------------
	protected static float Range(IRB_ELaserKind kind)
	{
		if (kind == IRB_ELaserKind.IR_HIGH)
			return RANGE_IR_HIGH;
		if (kind == IRB_ELaserKind.IR_LOW)
			return RANGE_IR_LOW;
		return RANGE_VISIBLE;
	}

	//------------------------------------------------------------------------------------------------
	//! Colour the light actually shines: RHS only applies m_cLightColor when LV/colour is adjustable,
	//! otherwise the prefab's own Color is used (e.g. LLM01: Color red, m_cLightColor green).
	protected static Color LightColor(RHS_LightEntity light)
	{
		RHS_LightEntityClass data = RHS_LightEntityClass.Cast(light.GetPrefabData());
		if (data && !data.CanAdjustLV() && !data.CanAdjustColor())
		{
			Color c;
			if (data.GetPrefab() && data.GetPrefab().Get("Color", c) && c)
				return c;
		}
		return light.GetLightColor();
	}

	//------------------------------------------------------------------------------------------------
	//! IRB_Beam.m_iColour
	protected static int LaserColour(RHS_LightEntity light, IRB_ELaserKind kind)
	{
		if (kind != IRB_ELaserKind.VISIBLE)
			return 0; // NV is monochrome: IR only needs brightness

		Color c = LightColor(light);
		if (c && c.R() > c.G() && c.R() > c.B())
			return 1;
		if (!c || (c.G() >= c.R() && c.G() >= c.B()))
			return 2;
		return 0; // ponytail: other colours (blue NcSTAR etc.) glow white
	}

	//------------------------------------------------------------------------------------------------
	//! Brightness level of the main beam
	protected static int LaserLevel(IRB_ELaserKind kind)
	{
		if (kind == IRB_ELaserKind.VISIBLE)
			return LEVEL_VISIBLE + s_iDayShift;
		if (kind == IRB_ELaserKind.IR_LOW)
			return LEVEL_IR_LOW;
		return LEVEL_IR_HIGH;
	}

	//------------------------------------------------------------------------------------------------
	//! Night vision from any non-RHS mod that uses base-game NIGHT_VISION gadgets (NV-System etc.).
	//! No dependency on those mods: only base-game classes are used.
	static bool OtherNVOn(IEntity character)
	{
		if (!character)
			return false;

		SCR_GadgetManagerComponent gm = SCR_GadgetManagerComponent.GetGadgetManager(character);
		if (!gm)
			return false;

		array<SCR_GadgetComponent> nvgs = gm.GetGadgetsByType(EGadgetType.NIGHT_VISION);
		if (!nvgs)
			return false;

		foreach (SCR_GadgetComponent g : nvgs)
		{
			if (g && !RHS_NightVisionComponent.Cast(g) && g.IsToggledOn() && (g.GetMode() == EGadgetMode.IN_SLOT || g.GetMode() == EGadgetMode.IN_HAND))
				return true;
		}
		return false;
	}

	//------------------------------------------------------------------------------------------------
	//! Point the beams are shaped for: the camera of the sensor in use if it has its own, else the
	//! screen camera. While IR shows on a sensor screen only, that sensor's camera.
	//! Returns the sensor's FOV, or -1.
	protected static float UpdateCamera(BaseWorld world)
	{
		vector cam[4];
		world.GetCurrentCamera(cam);
		s_vCamPos = cam[3];

		// ponytail: one shape for all beams, so visible beams seen by eye are then shaped for the sensor too
		IRB_Viewer viewer = s_ActiveViewer;
		if (s_ScreenViewer && s_iIRMask != -1)
		{
			viewer = s_ScreenViewer;
			world.GetCamera(s_ScreenViewer.GetCameraIndex(), cam);
			s_vCamPos = cam[3];
		}

		vector sensorPos;
		float sensorFov;
		if (viewer && viewer.GetCamera(sensorPos, sensorFov))
		{
			s_vCamPos = sensorPos;
			return sensorFov;
		}
		return -1;
	}

	//------------------------------------------------------------------------------------------------
	//! < 1 while zoomed (binoculars, scopes, vehicle optics): current view FOV vs the player's normal
	//! first-person FOV, so the beam keeps its on-screen width instead of being magnified. Never > 1.
	protected static float ZoomScale(IEntity character, float sensorFov)
	{
		CameraManager cm = GetGame().GetCameraManager();
		if (!cm || !cm.CurrentCamera())
			return 1;

		float fov = cm.CurrentCamera().GetVerticalFOV();

		// sensor from a compat mod (gunship TV, targeting pod) reports its own camera
		if (sensorFov > 0)
			fov = sensorFov;
		// picture-in-picture scope: the zoomed image comes from the scope's own camera
		else if (character)
		{
			BaseWeaponManagerComponent wm = BaseWeaponManagerComponent.Cast(character.FindComponent(BaseWeaponManagerComponent));
			if (wm)
			{
				SCR_2DPIPSightsComponent pip = SCR_2DPIPSightsComponent.Cast(wm.GetCurrentSights());
				if (pip && pip.IsPIPEnabled() && pip.GetPIPCamera())
					fov = pip.GetPIPCamera().GetVerticalFOV();
			}
		}

		float normal = cm.GetFirstPersonFOV();
		if (fov <= 0 || normal <= 0)
			return 1;

		return Math.Min(1, Math.Tan(fov * 0.5 * Math.DEG2RAD) / Math.Tan(normal * 0.5 * Math.DEG2RAD));
	}

	//------------------------------------------------------------------------------------------------
	//! Every TICK_MS: what this client can see, then every RHS laser's beam
	protected static void Tick()
	{
		if (s_bIdle)
		{
			s_iIdleTicks++;
			if (s_iIdleTicks < IDLE_TICKS)
				return;
		}
		s_iIdleTicks = 0;

		BaseWorld world = GetGame().GetWorld();
		if (!world)
			return;

		SCR_PlayerController pc = SCR_PlayerController.Cast(GetGame().GetPlayerController());
		if (!pc)
			return;

		// first sensor filling the view (compat mods) decides what this client sees, else the player's
		// NODs; sensors on a screen add their camera
		IRB_EView view = IRB_EView.NONE;
		int screens = 0;
		s_ActiveViewer = null;
		s_ScreenViewer = null;
		foreach (IRB_Viewer viewer : s_aViewers)
		{
			IRB_EView v = viewer.GetView();
			if (v == IRB_EView.SCREEN_IR)
			{
				int camIdx = viewer.GetCameraIndex();
				if (!PER_CAMERA || camIdx < 0 || camIdx > 31)
					continue;

				screens = screens | (1 << camIdx);
				if (!s_ScreenViewer)
					s_ScreenViewer = viewer;
			}
			else if (v != IRB_EView.NONE && !s_ActiveViewer)
			{
				view = v;
				s_ActiveViewer = viewer;
			}
		}

		pc.IRB_PollNV(view);
		s_iIRMask = screens;
		if (!pc.RHS_IsNVOff()) // includes the sensor: SEES_IR on, NO_IR off
			s_iIRMask = -1;
		s_fPixel = BEAM_PIXEL * ZoomScale(pc.GetControlledEntity(), UpdateCamera(world));
		s_fNVDimmer = NVDimmer();

		IRB_Strip.s_fTime = Math.Floor(world.GetWorldTime() * 0.001 * IRB_Strip.HAZE_FPS) / IRB_Strip.HAZE_FPS;
		if (world.GetWorldTime() >= s_fNextDayCheck)
		{
			s_fNextDayCheck = world.GetWorldTime() + 2000;
			s_iDayShift = ComputeDayShift();
			ComputeAir();
		}
		bool visibleOn = view != IRB_EView.NO_IR && s_iDayShift < DAY_FADE_LEVELS;

		int beams = 0;
		bool dbg = DEBUG && world.GetWorldTime() >= s_fNextDebug;
		if (dbg)
			s_fNextDebug = world.GetWorldTime() + 2000;

		for (int d = s_aDevices.Count() - 1; d >= 0; d--)
		{
			RHS_LightDevice device = s_aDevices[d];
			if (!device || device.IRB_HasNoLasers())
			{
				s_aDevices.Remove(d);
				continue;
			}

			beams += device.IRB_Update(world, s_iIRMask, visibleOn, dbg);
		}

		for (int m = s_aMounted.Count() - 1; m >= 0; m--)
		{
			IRB_MountedLaser laser = s_aMounted[m];
			IEntity device = laser.GetDevice();
			if (!device)
			{
				s_aMounted.Remove(m); // its parts went with the device
				continue;
			}

			beams += UpdateMounted(world, laser, device, visibleOn);
		}

		s_bExtDue = true; // Frame draws the outside lasers
		s_bIdle = beams == 0 && s_iExtShown == 0;

		if (dbg)
			Print("[IRB] tick: devices=" + s_aDevices.Count() + " beams=" + beams + " outside=" + s_iExtShown + " irMask=" + s_iIRMask + " view=" + view + " dayShift=" + s_iDayShift + " zoom=" + (BEAM_PIXEL / s_fPixel));
	}

	//------------------------------------------------------------------------------------------------
	//! Outside lasers are in world space, so they are re-laid every frame while any is on (a gunship
	//! moves metres per tick). While none is on, sources are only asked when a tick says so.
	protected static void Frame()
	{
		if (!s_bExtDue && s_iExtShown == 0)
			return;
		s_bExtDue = false;

		BaseWorld world = GetGame().GetWorld();
		if (!world)
			return;

		s_fExtDt = Math.Clamp((world.GetWorldTime() - s_fExtTime) * 0.001, 0, 1);
		s_fExtTime = world.GetWorldTime();
		UpdateCamera(world);

		// pool parts render only in the cameras that see IR
		if (s_iIRMask != 0 && s_iIRMask != s_iExtMask)
		{
			foreach (IEntity part : s_aExtParts)
			{
				if (part)
					part.SetCameraMask(s_iIRMask);
			}
			s_iExtMask = s_iIRMask;
		}

		// sources re-add every active laser each pass; pool parts left over are hidden
		s_iExtUsed = 0;
		if (s_iIRMask != 0)
		{
			foreach (IRB_LaserSource source : s_aSources)
			{
				source.CollectLasers();
			}
		}
		for (int e = s_iExtUsed * EXT_PARTS; e < s_aExtParts.Count(); e++)
		{
			HidePart(s_aExtParts[e]);
		}
		s_iExtShown = s_iExtUsed;
		s_iExtUsed = -1;
	}

	//------------------------------------------------------------------------------------------------
	//! Compat mods: levels to draw beams dimmer through the night vision in use, for an NV look that clips them to white.
	//! Asked every tick
	static float NVDimmer()
	{
		return 0;
	}

	//------------------------------------------------------------------------------------------------
	//! Fog and rain/snow: beams brighter (s_fAir) and the haze in them livelier
	protected static void ComputeAir()
	{
		ChimeraWorld world = ChimeraWorld.CastFrom(GetGame().GetWorld());
		if (!world || !world.GetTimeAndWeatherManager())
			return;

		TimeAndWeatherManagerEntity tm = world.GetTimeAndWeatherManager();
		float rain = Math.Clamp(tm.GetRainIntensity(), 0, 1);
		s_fAir = -4 * Math.Log2(1 + AIR_FOG * Math.Clamp(tm.GetFogAmount(), 0, 1) + AIR_RAIN * rain);
	}

	//------------------------------------------------------------------------------------------------
	//! Daylight dimming for visible beams: 0 at night ... DAY_FADE_LEVELS (hidden) from sunrise to sunset
	protected static int ComputeDayShift()
	{
		ChimeraWorld world = ChimeraWorld.CastFrom(GetGame().GetWorld());
		if (!world)
			return 0;

		TimeAndWeatherManagerEntity tm = world.GetTimeAndWeatherManager();
		if (!tm)
			return 0;

		float rise;
		float sunset;
		if (!tm.GetSunriseHour(rise) || !tm.GetSunsetHour(sunset))
			return 0; // ponytail: polar day/night maps show beams; real latitudes always have both

		float t = tm.GetTimeOfTheDay();
		if (t >= rise && t <= sunset)
			return DAY_FADE_LEVELS;

		float sinceSet = t - sunset;
		if (sinceSet < 0)
			sinceSet += 24;
		float toRise = rise - t;
		if (toRise < 0)
			toRise += 24;

		float dark = Math.Min(sinceSet, toRise); // hours from the nearest sunset/sunrise
		float levels = Math.Round(DAY_FADE_LEVELS * Math.Clamp(1 - dark / DAY_FADE_HOURS, 0, 1));
		int shift = levels;
		return shift;
	}

	//------------------------------------------------------------------------------------------------
	//! Lay out one outside laser from the pool: beam emitter -> spot (if known), glow, and the spot sparkle
	protected static void DrawExternal(vector emitter, vector spot, bool beam, float scale, float power)
	{
		if (s_iExtUsed < 0)
			return; // only valid during CollectLasers

		int slot = s_iExtUsed;
		int first = slot * EXT_PARTS;
		if (s_aExtSpot.Count() <= slot)
		{
			s_aExtSpot.Insert(spot);
			for (int b = 0; b < IRB_Strip.BUILT_SIZE; b++)
			{
				s_aExtBuilt.Insert(-1);
			}
			for (int n = 0; n < EXT_PARTS; n++)
			{
				s_aExtParts.Insert(null);
				s_aExtMesh.Insert(null);
			}
		}

		beam = beam && vector.Distance(emitter, spot) > 1;
		float camDist = vector.Distance(s_vCamPos, emitter);
		bool big = beam && scale > 1 && camDist > SPREAD_NEAR;
		for (int k = 0; k < EXT_PARTS; k++)
		{
			if (k < EXT_SPARKLE && !beam)
			{
				HidePart(s_aExtParts[first + k]);
				continue;
			}

			if (!s_aExtParts[first + k])
			{
				if (!SpawnExtPart(first, k))
					return;
				if (k == IRB_Strip.STRIP)
					s_aExtBuilt[slot * IRB_Strip.BUILT_SIZE + 4] = -1; // new entity: build the strip
			}
		}
		s_iExtUsed++;

		// glide to the reported spot instead of stepping; a new laser in this slot or a big jump snaps
		vector glide = s_aExtSpot[slot];
		if (slot >= s_iExtShown || vector.DistanceSq(glide, spot) > SPOT_SNAP * SPOT_SNAP)
			glide = spot;
		else
			glide = glide + (spot - glide) * Math.Min(1, s_fExtDt / SPOT_SMOOTH_S);
		s_aExtSpot[slot] = glide;
		spot = glide;

		vector mat[4];
		mat[2] = spot - emitter;
		float len = Math.Max(mat[2].Length(), 0.01);
		mat[2] = mat[2] / len;
		mat[3] = emitter;
		if (!beam)
		{
			PlaceSparkle(s_aExtParts[first + EXT_SPARKLE], spot, 0);
			return;
		}
		vector right;
		vector up;
		Axes(mat[2], right, up);
		mat[0] = right;
		mat[1] = up;

		s_Beam.m_iColour = 0;
		s_Beam.m_fStart = 0;
		s_Beam.m_fEnd = len;
		float reach = RANGE_IR_HIGH * Math.Pow(2, power / 8); // twice the power: 1.4 times as far
		s_Beam.m_fFadeStart = reach * FADE_START;
		s_Beam.m_fLevel = LEVEL_IR_HIGH - power * POWER_BEAM;
		s_Beam.m_fSpread = SPREAD;
		s_Beam.m_bGlow = camDist > SENSOR_NEAR;
		s_Beam.m_fGlowDimmer = 0;
		s_Beam.m_fGlowPower = power;
		s_Beam.m_fGlowLift = 0.3 + camDist * 0.002;
		s_Beam.m_fGlowSight = 1.5 + camDist * 0.002;
		float width = len * SPREAD;
		if (big)
		{
			// WIDTH_SCALE is out to the edge of the haze, this width is at half brightness; runs on past the spot so the ground cuts it off
			width = width * scale;
			s_Beam.m_fSpread = SPREAD * scale * 2 / IRB_Strip.WIDTH_SCALE;
			s_Beam.m_fEnd = len + width;
			s_Beam.m_fLevel += 4 * Math.Log2(scale); // dimmer for its width
			width = 0; // a small sparkle marks the spot from far off
		}
		else if (scale > 1)
		{
			// seen from beside its own turret: a plain beam, no glare
			s_Beam.m_bGlow = false;
			s_Beam.m_fLevel = LEVEL_IR_HIGH;
			s_Beam.m_fGlowPower = 0;
		}
		s_Beam.m_fRange = Math.Max(reach, s_Beam.m_fEnd * 1.25); // fades on the way for its power, but does reach its spot
		PlaceSparkle(s_aExtParts[first + EXT_SPARKLE], spot, width);
		LayLaser(GetGame().GetWorld(), mat, mat, s_aExtParts, s_aExtMesh, first, s_aExtBuilt, slot * IRB_Strip.BUILT_SIZE);

		// nothing else moves these: without a parent the engine only applies a new position on Update()
		s_aExtParts[first + IRB_Strip.STRIP].Update();
		s_aExtParts[first + IRB_Strip.GLOW].Update();
	}

	//------------------------------------------------------------------------------------------------
	//! Width in metres, haze included, that a high-power laser's beam is drawn with at this spot for the current view:
	//! up close it is kept thinner than it really is. For compat mods that light up the ground under it
	static float BeamWidthAt(vector emitter, vector spot, float scale)
	{
		float width = vector.Distance(emitter, spot) * SPREAD * scale * 2;
		return Math.Min(width, vector.Distance(s_vCamPos, spot) * s_fPixel * IRB_Strip.MAX_WIDE);
	}

	//------------------------------------------------------------------------------------------------
	//! Sparkle on the spot: a soft disc facing the camera, lifted toward it so the ground doesn't swallow it.
	//! At least 'width' metres wide, and never too small to see
	protected static void PlaceSparkle(IEntity part, vector spot, float width)
	{
		vector toCam = s_vCamPos - spot;
		float camDist = Math.Max(0.1, toCam.Length());
		toCam = toCam / camDist;
		vector right;
		vector up;
		Axes(toCam, right, up);
		float size = Math.Max(Math.Max(SPARKLE_MIN, width), camDist * s_fPixel * SPARKLE_PIXELS);
		PlaceGlow(part, spot + toCam * (0.3 + camDist * 0.002), right * size, up * size, toCam * (size * 0.01));
		part.Update();
	}

	//------------------------------------------------------------------------------------------------
	protected static void PlaceGlow(IEntity part, vector pos, vector x, vector y, vector z)
	{
		vector local[4];
		local[0] = x;
		local[1] = y;
		local[2] = z;
		local[3] = pos;
		part.SetLocalTransform(local);
		part.SetFlags(EntityFlags.VISIBLE, true);
	}

	//------------------------------------------------------------------------------------------------
	//! Part k of the outside laser whose parts start at 'first'. World space. Strip and glow get their meshes in LayLaser.
	protected static bool SpawnExtPart(int first, int k)
	{
		Resource res;
		if (k == EXT_SPARKLE)
			res = IRB_Strip.GlowMesh(0, SPARKLE_LEVEL);
		if (!res && k >= EXT_SPARKLE)
			return false;

		IEntity ent = GetGame().SpawnEntity(GenericEntity, GetGame().GetWorld());
		if (!ent)
			return false;

		if (res)
			ent.SetObject(res.GetResource().ToMeshObject(), "");
		ShrinkPart(ent);
		if (s_iExtMask != -1)
			ent.SetCameraMask(s_iExtMask);
		s_aExtParts[first + k] = ent;
		s_aExtMesh[first + k] = res;
		return true;
	}

	//------------------------------------------------------------------------------------------------
	//! Two unit axes perpendicular to 'axis'
	protected static void Axes(vector axis, out vector right, out vector up)
	{
		vector refAxis = "0 1 0";
		if (Math.AbsFloat(axis[1]) > 0.99)
			refAxis = "1 0 0";
		right = Cross(refAxis, axis).Normalized();
		up = Cross(axis, right);
	}

	//------------------------------------------------------------------------------------------------
	protected static vector Cross(vector a, vector b)
	{
		return Vector(a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]);
	}

	//------------------------------------------------------------------------------------------------
	//! Strip or glow of an RHS laser, gets its mesh in LayLaser. Rides on the device item (PEQ etc.), not the light:
	//! RHS light entities are not real hierarchy parents (a child of one ended up kilometres away).
	static IEntity SpawnPart(IEntity parent)
	{
		IEntity ent = GetGame().SpawnEntity(GenericEntity, parent.GetWorld());
		if (!ent)
			return null;

		parent.AddChild(ent, -1, EAddChildFlags.AUTO_TRANSFORM);
		ShrinkPart(ent);
		return ent;
	}

	//------------------------------------------------------------------------------------------------
	//! Draw s_Beam as a soft flat strip and a glow. mat: the laser in world space, unit axes, shining along mat[2];
	//! local: the same in the parts' own space
	protected static void LayLaser(BaseWorld world, vector mat[4], vector local[4], array<IEntity> parts, array<ref Resource> meshes, int first, array<float> built, int builtFirst)
	{
		// where the camera is, seen from the beam: 'along' it, and 'off' its line in direction (x, y)
		vector rel = s_vCamPos - mat[3];
		float x = vector.Dot(rel, mat[0]);
		float y = vector.Dot(rel, mat[1]);
		float along = vector.Dot(rel, mat[2]);
		float off = Math.Sqrt(x * x + y * y);
		if (off < 0.0001)
		{
			y = 1;
			off = 1;
		}
		x = x / off;
		y = y / off;

		float level = s_Beam.m_fLevel + IRB_Strip.BEAM_DIMMER + s_fAir + s_fNVDimmer;
		IEntity strip = parts[first + IRB_Strip.STRIP];
		if (IRB_Strip.NeedsBuild(built, builtFirst, off, along, s_Beam.m_fEnd, level, s_fPixel))
		{
			Resource res = IRB_Strip.BuildStrip(s_Beam.m_iColour, off, along, s_Beam.m_fEnd, s_Beam.m_fRange, s_Beam.m_fFadeStart, level, s_Beam.m_fSpread, s_fPixel, s_Beam.m_fStart, BEAM_WIDTH);
			if (res)
			{
				strip.SetObject(res.GetResource().ToMeshObject(), "");
				meshes[first + IRB_Strip.STRIP] = res; // only now: the old mesh must outlive SetObject
			}
		}
		PlaceGlow(strip, local[3], local[0] * y - local[1] * x, local[0] * x + local[1] * y, local[2]); // flat side to the camera

		IEntity glow = parts[first + IRB_Strip.GLOW];
		float size;
		Resource glowMesh;
		if (s_Beam.m_bGlow)
			glowMesh = IRB_Strip.UpdateGlow(world, s_Beam, mat[3], mat[2], s_vCamPos, s_fPixel / BEAM_PIXEL, size);
		if (!glowMesh)
		{
			HidePart(glow);
			return;
		}
		if (meshes[first + IRB_Strip.GLOW] != glowMesh)
		{
			glow.SetObject(glowMesh.GetResource().ToMeshObject(), "");
			meshes[first + IRB_Strip.GLOW] = glowMesh;
		}

		// on the laser, turned to the camera
		vector toCam = ((local[0] * x + local[1] * y) * off + local[2] * along).Normalized();
		vector glowX;
		vector glowY;
		Axes(toCam, glowX, glowY);
		PlaceGlow(glow, local[3] + toCam * s_Beam.m_fGlowLift, glowX * size, glowY * size, toCam * (size * 0.01));
	}

	//------------------------------------------------------------------------------------------------
	//! One RHS laser
	static void DrawDevice(BaseWorld world, IEntity parent, RHS_LightEntity light, IRB_ELaserKind kind, array<IEntity> parts, array<ref Resource> meshes, int first, array<float> built, int builtFirst)
	{
		vector mat[4];
		light.GetWorldTransform(mat);
		mat[0] = mat[0].Normalized();
		mat[1] = mat[1].Normalized();
		mat[2] = mat[2].Normalized(); // light forward axis
		light.SetVolumeEffect(0, 0, 1); // the light's own shaft in rain and fog: a hard thin line down the middle of the beam
		DrawBeam(world, parent, mat, light.GetRootParent(), kind, LaserColour(light, kind), parts, meshes, first, built, builtFirst);
	}

	//------------------------------------------------------------------------------------------------
	//! One laser of another system (see IRB_MountedLaser): its parts, then the beam. Returns beams shown.
	protected static int UpdateMounted(BaseWorld world, IRB_MountedLaser laser, IEntity device, bool visibleOn)
	{
		IRB_ELaserKind kind = laser.GetKind();
		bool seen = visibleOn;
		if (kind != IRB_ELaserKind.VISIBLE)
			seen = s_iIRMask != 0;

		array<IEntity> parts = laser.m_aParts;
		if (kind == IRB_ELaserKind.NONE || !seen)
		{
			HidePart(parts[IRB_Strip.STRIP]);
			HidePart(parts[IRB_Strip.GLOW]);
			return 0;
		}

		if (!parts[IRB_Strip.STRIP] || !parts[IRB_Strip.GLOW])
		{
			for (int n = 0; n < IRB_Strip.PARTS; n++)
			{
				if (parts[n])
					SCR_EntityHelper.DeleteEntityAndChildren(parts[n]);
				parts[n] = SpawnPart(device);
				laser.m_aMesh[n] = null;
			}
			if (!parts[IRB_Strip.STRIP] || !parts[IRB_Strip.GLOW])
				return 0;

			laser.m_aBuilt[4] = -1; // new entities: they need their meshes again
			laser.m_iMask = -1;
		}

		// IR beams follow the cameras that see IR; visible beams render everywhere
		int mask = -1;
		if (kind != IRB_ELaserKind.VISIBLE)
			mask = s_iIRMask;
		if (mask != laser.m_iMask)
		{
			parts[IRB_Strip.STRIP].SetCameraMask(mask);
			parts[IRB_Strip.GLOW].SetCameraMask(mask);
			laser.m_iMask = mask;
		}

		vector from;
		vector dir;
		vector right;
		vector up;
		laser.GetBeam(from, dir);
		dir = dir.Normalized();
		Axes(dir, right, up);
		vector mat[4] = {right, up, dir, from};
		int colour = 0; // NV is monochrome: IR only needs brightness
		if (kind == IRB_ELaserKind.VISIBLE)
			colour = laser.GetColour();
		DrawBeam(world, device, mat, device.GetRootParent(), kind, colour, parts, laser.m_aMesh, 0, laser.m_aBuilt, 0);
		return 1;
	}

	//------------------------------------------------------------------------------------------------
	//! One weapon laser: raycast, then draw it up to the hit point. mat: where it shines from in world space, unit
	//! axes, along mat[2]. parent: what its parts ride on. shooter: not hit by the raycast
	protected static void DrawBeam(BaseWorld world, IEntity parent, vector mat[4], IEntity shooter, IRB_ELaserKind kind, int colour, array<IEntity> parts, array<ref Resource> meshes, int first, array<float> built, int builtFirst)
	{
		float range = Range(kind);

		s_Trace.Start = mat[3] + mat[2] * 0.05;
		s_Trace.End = mat[3] + mat[2] * range;
		s_Trace.Flags = TraceFlags.WORLD | TraceFlags.ENTS;
		s_Trace.LayerMask = EPhysicsLayerPresets.Projectile;
		s_Trace.Exclude = shooter;

		s_Beam.m_iColour = colour;
		s_Beam.m_fStart = BEAM_START;
		s_Beam.m_fEnd = 0.05 + world.TraceMove(s_Trace, null) * (range - 0.05);
		s_Beam.m_fRange = range;
		s_Beam.m_fFadeStart = range * FADE_START;
		s_Beam.m_fLevel = LaserLevel(kind);
		s_Beam.m_fSpread = SPREAD;
		s_Beam.m_bGlow = true;
		s_Beam.m_fGlowDimmer = 0;
		if (kind == IRB_ELaserKind.IR_LOW)
			s_Beam.m_fGlowDimmer = IRB_Strip.GLOW_LOW;
		else if (kind == IRB_ELaserKind.VISIBLE)
			s_Beam.m_fGlowDimmer = IRB_Strip.GLOW_VISIBLE + s_iDayShift;
		s_Beam.m_fGlowPower = 0;
		s_Beam.m_fGlowLift = 0.05;
		s_Beam.m_fGlowSight = 0.2;

		// beam pose relative to what it rides on
		vector parentMat[4];
		parent.GetWorldTransform(parentMat);
		vector local[4];
		Math3D.MatrixInvMultiply4(parentMat, mat, local);
		local[0] = local[0].Normalized();
		local[1] = local[1].Normalized();
		local[2] = local[2].Normalized();
		LayLaser(world, mat, local, parts, meshes, first, built, builtFirst);
	}

	//------------------------------------------------------------------------------------------------
	//! Hide one part and make it tiny. The flag alone isn't enough: leaving a 2D sight sets VISIBLE again
	//! on the item, or the whole character, with all children, rifle beam parts included.
	static void HidePart(IEntity part)
	{
		if (!part || !(part.GetFlags() & EntityFlags.VISIBLE))
			return;

		part.ClearFlags(EntityFlags.VISIBLE, true);
		ShrinkPart(part);
	}

	//------------------------------------------------------------------------------------------------
	//! Too small to see until placed; the raw mesh is 1 m wide and 1 m long
	protected static void ShrinkPart(IEntity part)
	{
		vector local[4];
		part.GetLocalTransform(local);
		local[0] = "0.0001 0 0";
		local[1] = "0 0.0001 0";
		local[2] = "0 0 0.0001";
		part.SetLocalTransform(local);
	}
}

modded class SCR_PlayerController
{
	protected bool m_bIRB_OtherNV;
	protected IRB_EView m_eIRB_View; // the sensor in use, from compat mods

	//! Non-RHS night vision and sensors (compat mods) also count, so RHS IR dots, beams and other
	//! mods' IR lights show through NV-System, a gunship TV etc. Thermal sensors hide them.
	override bool RHS_IsNVOff()
	{
		if (m_eIRB_View == IRB_EView.NO_IR)
			return true;
		if (m_eIRB_View == IRB_EView.SEES_IR)
			return false;
		if (!super.RHS_IsNVOff())
			return false;

		return !m_bIRB_OtherNV;
	}

	//! RHS only re-checks IR lights on its own NVG toggles; tell it when other night vision or the sensor view flips
	void IRB_PollNV(IRB_EView view)
	{
		bool on = IRB_LaserBeams.OtherNVOn(GetLocalControlledEntity());
		if (on == m_bIRB_OtherNV && view == m_eIRB_View)
			return;

		m_bIRB_OtherNV = on;
		m_eIRB_View = view;
		RHS_SwitchNearbyIRLights();
	}
}

// Frickin Laser Beams - gives every laser built on the RHS light system a visible beam.
//
// Why: RHS lasers only show a beam through volumetric fog scattering, so on clear
// nights the beam is invisible: useless for lasing targets or deconfliction.
//
// How: each laser gets a few glowing meshes (local only, never replicated), attached to the
// laser device so the engine moves them with the weapon every frame for free:
//   - core: thin dim cylinder along the bright part (soft near the rifle, no NOD bloom)
//   - two cones pointing away from the point of the beam closest to this client's camera, so the
//     beam keeps about the same on-screen thickness everywhere, at any zoom: never shrinking below
//     a pixel (dots), never fat near a far-away viewer (bloom) or through binoculars and scopes
//   - fade: many sections over the second half of the rated range, each a little dimmer, the last
//     narrowing to a point, so the beam fades out (IR high 2 km / low 600 m like a PEQ-15)
// Materials (IRB_Materials) are our own additive glow: see-through like real beam scatter, no shadows.
// Script only re-measures the beam length (one raycast) every TICK_MS.
// Method credit: IZLID / Tonic (stretch a mesh to the hit point).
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
//     from the emitter plus a sparkle on the spot, IR only.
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

modded class RHS_LightDevice
{
	// parallel to m_aLightEntities; null until the lights exist and are classified
	protected ref array<IRB_ELaserKind> m_aIRB_Kind;
	protected ref array<bool> m_aIRB_Shown;
	protected ref array<IEntity> m_aIRB_Beam; // IRB_LaserBeams.PART_COUNT per light
	protected int m_iIRB_DayShift;            // daylight dimming the visible beams were built with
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
		int first = idx * IRB_LaserBeams.PART_COUNT;
		for (int p = first; p < first + IRB_LaserBeams.PART_COUNT; p++)
		{
			if (m_aIRB_Beam[p])
				SCR_EntityHelper.DeleteEntityAndChildren(m_aIRB_Beam[p]);
			m_aIRB_Beam[p] = null;
		}
		m_aIRB_Shown[idx] = false;
	}

	protected void IRB_SetLaserMask(int idx, int mask)
	{
		int first = idx * IRB_LaserBeams.PART_COUNT;
		for (int p = first; p < first + IRB_LaserBeams.PART_COUNT; p++)
		{
			if (m_aIRB_Beam[p])
				m_aIRB_Beam[p].SetCameraMask(mask);
		}
	}

	protected void IRB_HideLaser(int idx)
	{
		if (!m_aIRB_Shown[idx])
			return;

		int first = idx * IRB_LaserBeams.PART_COUNT;
		for (int p = first; p < first + IRB_LaserBeams.PART_COUNT; p++)
		{
			if (m_aIRB_Beam[p])
				m_aIRB_Beam[p].ClearFlags(EntityFlags.VISIBLE, true);
		}
		m_aIRB_Shown[idx] = false;
	}

	//! Classify lights once: lasers vs not, and low/high power among IR lasers
	protected void IRB_InitKinds()
	{
		if (m_aLightEntities.IsEmpty())
			return; // lights not created yet: try again next tick

		m_aIRB_Kind = {};
		m_aIRB_Shown = {};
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
			m_aIRB_Shown.Insert(false);
			for (int p = 0; p < IRB_LaserBeams.PART_COUNT; p++)
			{
				m_aIRB_Beam.Insert(null);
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
	int IRB_Update(BaseWorld world, int irMask, bool visibleOn, vector camPos, bool dbg)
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

		// daylight dimming changed: visible beams are rebuilt with the new brightness
		int shift = IRB_LaserBeams.DayShift();
		bool rebuildVisible = shift != m_iIRB_DayShift;
		m_iIRB_DayShift = shift;

		int shown = 0;
		for (int idx = 0; idx < m_aIRB_Kind.Count(); idx++)
		{
			IRB_ELaserKind kind = m_aIRB_Kind[idx];
			if (kind == IRB_ELaserKind.NONE || !m_aLightEntities.IsIndexValid(idx))
				continue;

			if (rebuildVisible && kind == IRB_ELaserKind.VISIBLE)
				IRB_DeleteLaser(idx);

			RHS_LightEntity light = m_aLightEntities[idx];
			int first = idx * IRB_LaserBeams.PART_COUNT;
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
				for (int n = 0; n < IRB_LaserBeams.PART_COUNT; n++)
				{
					m_aIRB_Beam[first + n] = IRB_LaserBeams.SpawnPart(GetOwner(), light, kind, n);
					if (!m_aIRB_Beam[first + n])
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

			IRB_LaserBeams.Stretch(world, GetOwner(), light, kind, m_aIRB_Beam, first, camPos);
			m_aIRB_Shown[idx] = true;
			shown++;
		}
		return shown;
	}

	//! Is light entity #idx one of the modes currently emitting
	protected bool IRB_IsLightActive(int idx)
	{
		if (!m_bIsTurnedOn)
			return false;

		foreach (int lightId : m_iActiveLightId)
		{
			if (m_iAvailableLightTypes.IsIndexValid(lightId) && m_mLightEntityTypeMap.Get(m_iAvailableLightTypes[lightId]) == idx)
				return true;
		}
		return false;
	}
}

class IRB_LaserBeams
{
	// ---------------- TUNING ----------------
	// brightness level of the main beam per mode: 0 = brightest ... 68 = dimmest; +4 = half as bright
	static const int LEVEL_IR_HIGH = 36;
	static const int LEVEL_IR_LOW  = 44;
	static const int LEVEL_VISIBLE = 36;
	static const int CORE_DIMMER   = 4;     // core (visible near the laser) is this many levels dimmer than the main beam
	static const int FADE_STEPS    = 12;    // fade sections over the end of the range, each one level dimmer; last narrows to a point

	// rated beam range per mode (m); beam stops at the first hit or here
	static const float RANGE_IR_HIGH = 2000; // AN/PEQ-15 high power
	static const float RANGE_IR_LOW  = 600;  // AN/PEQ-15 low power
	static const float RANGE_VISIBLE = 1000;
	static const float FADE_START    = 0.5;  // fraction of the range where the fade begins

	static const float BEAM_WIDTH = 0.002;  // m, core thickness up close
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

	// lasers from other systems (compat mods: designators, targeting pods)
	static const int   SPARKLE_BRIGHTER = 8;    // spot sparkle is this many levels brighter than the beam
	static const float SPARKLE_PIXELS   = 5;    // spot sparkle size, in beam widths
	static const float SPARKLE_MIN      = 0.05; // m, smallest sparkle up close
	static const float SPOT_SMOOTH_S    = 0.1;  // s, the spot glides to each new report (sources report only a few times a second)
	static const float SPOT_SNAP        = 30;   // m, a jump this big is a new target: no glide
	// ----------------------------------------

	// mesh parts per laser
	static const int PART_CORE      = 0;
	static const int PART_CONE_FWD  = 1;
	static const int PART_CONE_BACK = 2;
	static const int PART_FADE      = 3; // first of FADE_STEPS fade sections; the last narrows to a point
	static const int PART_COUNT     = 15; // PART_FADE + FADE_STEPS

	// mesh parts per outside laser (world space, no fade: designators reach the spot at full strength)
	static const int EXT_SPARKLE = 3; // after PART_CORE, PART_CONE_FWD, PART_CONE_BACK
	static const int EXT_PARTS   = 4;

	static const int MESH_SIDES = 6;

	protected static ref array<RHS_LightDevice> s_aDevices = {};
	protected static ref TraceParam s_Trace = new TraceParam();
	protected static ref map<string, ref Resource> s_mMeshes = new map<string, ref Resource>(); // must outlive SetObject, or the engine frees the mesh
	protected static float s_fNextDebug;
	protected static float s_fPixel = BEAM_PIXEL; // BEAM_PIXEL scaled down by the current zoom
	protected static vector s_vCamPos;            // camera the beams are shaped for
	protected static int s_iIRMask;               // cameras that see IR right now: -1 all (NODs etc.), 0 none, else screens
	protected static int s_iDayShift;             // current daylight dimming of visible beams, DAY_FADE_LEVELS = hidden
	protected static float s_fNextDayCheck;
	protected static bool s_bIdle;                // nothing showed last tick
	protected static int s_iIdleTicks;

	protected static ref array<ref IRB_Viewer> s_aViewers = {};
	protected static IRB_Viewer s_ActiveViewer;   // the sensor filling the view, if any
	protected static IRB_Viewer s_ScreenViewer;   // first sensor showing IR on a screen only, if any
	protected static ref array<ref IRB_LaserSource> s_aSources = {};
	protected static ref array<IEntity> s_aExtParts = {}; // pool, EXT_PARTS per outside laser
	protected static ref array<vector> s_aExtSpot = {};   // smoothed spot per outside laser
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
	//! From IRB_LaserSource.CollectLasers only: IR beam from the emitter to the spot, plus a sparkle on it
	static void AddLaser(vector emitter, vector spot)
	{
		DrawExternal(emitter, spot, true);
	}

	//------------------------------------------------------------------------------------------------
	//! From IRB_LaserSource.CollectLasers only: sparkle on the spot, emitter unknown on this client
	static void AddSpot(vector spot)
	{
		DrawExternal(spot, spot, false);
	}

	//------------------------------------------------------------------------------------------------
	static int DayShift()
	{
		return s_iDayShift;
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
	//! Material for one mesh part: colour set by laser colour, brightness level by mode and part
	protected static ResourceName PartMaterial(RHS_LightEntity light, IRB_ELaserKind kind, int part)
	{
		array<ResourceName> mats = IRB_Materials.IR; // NV is monochrome: IR only needs brightness
		int level = LEVEL_IR_HIGH;
		if (kind == IRB_ELaserKind.IR_LOW)
			level = LEVEL_IR_LOW;

		if (kind == IRB_ELaserKind.VISIBLE)
		{
			level = LEVEL_VISIBLE + s_iDayShift;
			Color c = LightColor(light);
			if (c && c.R() > c.G() && c.R() > c.B())
				mats = IRB_Materials.RED;
			else if (!c || (c.G() >= c.R() && c.G() >= c.B()))
				mats = IRB_Materials.GREEN;
			// ponytail: other colours (blue NcSTAR etc.) glow white
		}

		if (part == PART_CORE)
			level += CORE_DIMMER;
		else if (part >= PART_FADE)
			level += part - PART_FADE + 1;

		return mats[Math.ClampInt(level, 0, mats.Count() - 1)];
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

		if (world.GetWorldTime() >= s_fNextDayCheck)
		{
			s_fNextDayCheck = world.GetWorldTime() + 2000;
			s_iDayShift = ComputeDayShift();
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

			beams += device.IRB_Update(world, s_iIRMask, visibleOn, s_vCamPos, dbg);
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
			if (s_aExtParts[e])
				s_aExtParts[e].ClearFlags(EntityFlags.VISIBLE, true);
		}
		s_iExtShown = s_iExtUsed;
		s_iExtUsed = -1;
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
	//! Lay out one outside laser from the pool: beam emitter -> spot (if known) and the spot sparkle
	protected static void DrawExternal(vector emitter, vector spot, bool beam)
	{
		if (s_iExtUsed < 0)
			return; // only valid during CollectLasers

		int slot = s_iExtUsed;
		int first = slot * EXT_PARTS;
		for (int k = 0; k < EXT_PARTS; k++)
		{
			if (s_aExtParts.Count() <= first + k)
				s_aExtParts.Insert(null);
			if (!s_aExtParts[first + k])
				s_aExtParts[first + k] = SpawnExtPart(k);
			if (!s_aExtParts[first + k])
				return;
		}
		if (s_aExtSpot.Count() <= slot)
			s_aExtSpot.Insert(spot);
		s_iExtUsed++;

		// glide to the reported spot instead of stepping; a new laser in this slot or a big jump snaps
		vector glide = s_aExtSpot[slot];
		if (slot >= s_iExtShown || vector.DistanceSq(glide, spot) > SPOT_SNAP * SPOT_SNAP)
			glide = spot;
		else
			glide = glide + (spot - glide) * Math.Min(1, s_fExtDt / SPOT_SMOOTH_S);
		s_aExtSpot[slot] = glide;
		spot = glide;

		// sparkle: a small disc facing the camera, lifted toward it so the ground doesn't swallow it
		vector toCam = s_vCamPos - spot;
		float camDist = Math.Max(0.1, toCam.Length());
		toCam = toCam / camDist;
		vector sRight;
		vector sUp;
		Axes(toCam, sRight, sUp);
		float size = Math.Max(SPARKLE_MIN, camDist * s_fPixel * SPARKLE_PIXELS);
		float lift = 0.3 + camDist * 0.002;
		PlaceCone(s_aExtParts[first + EXT_SPARKLE], spot + toCam * (lift + size), toCam * -1, sRight, sUp, size, 1);

		vector dir = spot - emitter;
		float len = dir.Length();
		if (!beam || len < 1)
		{
			for (int h = first; h < first + EXT_SPARKLE; h++)
			{
				s_aExtParts[h].ClearFlags(EntityFlags.VISIBLE, true);
			}
			return;
		}

		dir = dir / len;
		vector right;
		vector up;
		Axes(dir, right, up);
		float camAlong = vector.Dot(s_vCamPos - emitter, dir);
		float t0 = Math.Clamp(camAlong, 0, len);
		vector apex = emitter + dir * t0;
		PlaceCyl(s_aExtParts[first + PART_CORE], emitter, dir, right, up, 0, len, Width(s_vCamPos, emitter, dir, camAlong, 0, len));
		PlaceCone(s_aExtParts[first + PART_CONE_FWD], apex, dir, right, up, len - t0, s_fPixel);
		PlaceCone(s_aExtParts[first + PART_CONE_BACK], apex, dir * -1, right, up, t0, s_fPixel);
	}

	//------------------------------------------------------------------------------------------------
	//! Outside-laser part: IR beam (core dimmer, like RHS lasers) or the brighter spot sparkle. World space.
	protected static IEntity SpawnExtPart(int part)
	{
		int level = LEVEL_IR_HIGH;
		if (part == PART_CORE)
			level += CORE_DIMMER;
		else if (part == EXT_SPARKLE)
			level -= SPARKLE_BRIGHTER;

		Resource res = GetMesh(part != PART_CORE, IRB_Materials.IR[Math.ClampInt(level, 0, IRB_Materials.IR.Count() - 1)]);
		if (!res)
			return null;

		IEntity ent = GetGame().SpawnEntity(GenericEntity, GetGame().GetWorld());
		if (!ent)
			return null;

		ent.SetObject(res.GetResource().ToMeshObject(), "");
		if (s_iExtMask != -1)
			ent.SetCameraMask(s_iExtMask);
		return ent;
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
	//! Unit beam mesh along +Z from z=0 to z=1: width 1 (cylinder), or width 0 -> 1 (cone).
	//! Built once per shape+material and shared by every beam.
	protected static Resource GetMesh(bool cone, ResourceName material)
	{
		string key = cone.ToString() + material;
		Resource res = s_mMeshes.Get(key);
		if (res)
			return res;

		float r0 = 0.5;
		if (cone)
			r0 = 0;
		float r1 = 0.5;

		int cols = MESH_SIDES + 1;
		vector verts[14];
		float uvs[28];
		for (int i = 0; i < cols; i++)
		{
			float a = i * (Math.PI2 / MESH_SIDES);
			float x = Math.Cos(a);
			float y = Math.Sin(a);
			verts[i] = Vector(x * r0, y * r0, 0);
			verts[i + cols] = Vector(x * r1, y * r1, 1);
		}

		// two triangles per side, both windings so it is visible from any side
		int indices[72];
		int n = 0;
		for (int s = 0; s < MESH_SIDES; s++)
		{
			int a1 = s;
			int a2 = s + 1;
			int b1 = s + cols;
			int b2 = s + 1 + cols;
			indices[n] = a1; n++;
			indices[n] = a2; n++;
			indices[n] = b1; n++;
			indices[n] = a2; n++;
			indices[n] = b2; n++;
			indices[n] = b1; n++;
			indices[n] = a1; n++;
			indices[n] = b1; n++;
			indices[n] = a2; n++;
			indices[n] = a2; n++;
			indices[n] = b1; n++;
			indices[n] = b2; n++;
		}

		int numVerts[] = {14};
		int numIndices[] = {72};
		string materials[1] = {material};
		res = MeshObject.Create(1, numVerts, numIndices, materials, 0);
		if (!res || !res.GetResource())
			return null;

		MeshObject mesh = res.GetResource().ToMeshObject();
		if (!mesh)
			return null;

		mesh.UpdateVerts(0, verts, uvs);
		mesh.UpdateIndices(0, indices);
		s_mMeshes.Set(key, res);
		return res;
	}

	//------------------------------------------------------------------------------------------------
	//! Beam parts are parented to the device item (PEQ etc.), not the light: RHS light entities are
	//! not real hierarchy parents (a child of one ended up kilometres away).
	static IEntity SpawnPart(IEntity parent, RHS_LightEntity light, IRB_ELaserKind kind, int part)
	{
		ResourceName mat = PartMaterial(light, kind, part);
		bool cone = part == PART_CONE_FWD || part == PART_CONE_BACK || part == PART_COUNT - 1;
		Resource res = GetMesh(cone, mat);
		if (!res)
		{
			Print("[IRB] could not build beam mesh with " + mat, LogLevel.ERROR);
			return null;
		}

		IEntity beam = GetGame().SpawnEntity(GenericEntity, light.GetWorld());
		if (!beam)
			return null;

		beam.SetObject(res.GetResource().ToMeshObject(), "");
		parent.AddChild(beam, -1, EAddChildFlags.AUTO_TRANSFORM);

		if (DEBUG)
			Print("[IRB] beam part " + part + " kind=" + kind + " mat=" + mat + " on " + light.GetPrefabData().GetPrefabName());

		return beam;
	}

	//------------------------------------------------------------------------------------------------
	//! Raycast from the laser, then lay out all parts up to the hit point
	static void Stretch(BaseWorld world, IEntity parent, RHS_LightEntity light, IRB_ELaserKind kind, array<IEntity> parts, int first, vector camPos)
	{
		vector mat[4];
		light.GetWorldTransform(mat);
		vector dir = mat[2].Normalized(); // light forward axis
		float range = Range(kind);

		s_Trace.Start = mat[3] + dir * 0.05;
		s_Trace.End = mat[3] + dir * range;
		s_Trace.Flags = TraceFlags.WORLD | TraceFlags.ENTS;
		s_Trace.LayerMask = EPhysicsLayerPresets.Projectile;
		s_Trace.Exclude = light.GetRootParent(); // shooter

		float hit = 0.05 + world.TraceMove(s_Trace, null) * (range - 0.05);
		float start = BEAM_START;

		// bright part ends where the fade begins (or at the hit)
		float fadeStart = range * FADE_START;
		float fadeLen = (range - fadeStart) / FADE_STEPS;
		float brightEnd = Math.Min(hit, fadeStart);

		// light pose relative to the device
		vector parentMat[4];
		parent.GetWorldTransform(parentMat);
		vector lightLocal[4];
		Math3D.MatrixInvMultiply4(parentMat, mat, lightLocal);
		vector fwd = lightLocal[2].Normalized();
		vector right = lightLocal[0].Normalized();
		vector up = lightLocal[1].Normalized();
		float camAlong = vector.Dot(camPos - mat[3], dir); // camera projected on the beam

		// bright part: core plus two cones out from the point closest to the camera
		float t0 = Math.Clamp(camAlong, start, brightEnd);
		PlaceCyl(parts[first + PART_CORE], lightLocal[3], fwd, right, up, start, brightEnd, Width(camPos, mat[3], dir, camAlong, start, brightEnd));
		vector apex = lightLocal[3] + fwd * t0;
		PlaceCone(parts[first + PART_CONE_FWD], apex, fwd, right, up, brightEnd - t0, s_fPixel);
		PlaceCone(parts[first + PART_CONE_BACK], apex, fwd * -1, right, up, t0 - start, s_fPixel);

		// fade sections, each one level dimmer; the last narrows to a point. All cut at the hit.
		float from = brightEnd;
		for (int j = 0; j < FADE_STEPS; j++)
		{
			IEntity part = parts[first + PART_FADE + j];
			float to = Math.Min(hit, fadeStart + fadeLen * (j + 1));
			float width = Width(camPos, mat[3], dir, camAlong, from, to);
			if (j < FADE_STEPS - 1)
			{
				PlaceCyl(part, lightLocal[3], fwd, right, up, from, to, width);
			}
			else
			{
				float slope = 0;
				if (to - from > 0)
					slope = width / (to - from);
				PlaceCone(part, lightLocal[3] + fwd * to, fwd * -1, right, up, to - from, slope);
			}
			from = Math.Max(from, to);
		}
	}

	//------------------------------------------------------------------------------------------------
	//! Thickness for a beam section [from, to] so it is BEAM_PIXEL wide where it is closest to the camera
	protected static float Width(vector camPos, vector origin, vector dir, float camAlong, float from, float to)
	{
		float t = Math.Clamp(camAlong, from, to);
		return Math.Max(BEAM_WIDTH, vector.Distance(camPos, origin + dir * t) * s_fPixel);
	}

	//------------------------------------------------------------------------------------------------
	//! Cylinder from 'from' to 'to' metres along the beam
	protected static void PlaceCyl(IEntity cyl, vector origin, vector fwd, vector right, vector up, float from, float to, float width)
	{
		if (to - from < 0.05)
		{
			cyl.ClearFlags(EntityFlags.VISIBLE, true);
			return;
		}

		vector local[4];
		local[0] = right * width;
		local[1] = up * width;
		local[2] = fwd * (to - from);
		local[3] = origin + fwd * from;
		cyl.SetLocalTransform(local);
		cyl.SetFlags(EntityFlags.VISIBLE, true);
	}

	//------------------------------------------------------------------------------------------------
	//! Cone with its tip at apex, running length metres along axis, slope metres wide per metre
	protected static void PlaceCone(IEntity cone, vector apex, vector axis, vector right, vector up, float length, float slope)
	{
		if (length < 0.05 || slope <= 0)
		{
			cone.ClearFlags(EntityFlags.VISIBLE, true);
			return;
		}

		vector local[4];
		local[0] = right * (slope * length);
		local[1] = up * (slope * length);
		local[2] = axis * length;
		local[3] = apex;
		cone.SetLocalTransform(local);
		cone.SetFlags(EntityFlags.VISIBLE, true);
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

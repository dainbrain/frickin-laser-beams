// Fricken' Laser Beams - gives every laser built on the RHS light system a visible beam.
//
// Why: RHS lasers only show a beam through volumetric fog scattering, so on clear
// nights the beam is invisible.
//
// How: a glowing mesh is spawned once per laser (local only, never replicated) and attached
// as a child of the laser device, so the engine moves it with the weapon every frame for
// free. Script only re-measures the beam length (one raycast) every TICK_MS.
// Mesh and glow materials are base-game tracer assets: no extra mod needed.
// Method credit: IZLID / Tonic (stretch a mesh to the hit point).
//
// Which lights: any RHS light with a pencil-thin cone (lasers). Illuminators, flashlights,
// chemlights etc. have wide cones and are skipped. Works for any mod using RHS_LightDevice.
// IR lasers show only through this client's night vision (RHS NVGs, or any base-game
// NIGHT_VISION gadget such as NV-System); visible lasers show to everyone.
// The beam is split into segments that thicken with distance from the camera, so it stays
// a solid line on screen instead of breaking into dots far away.
//
// Client-side visual only. Must still be on the server mod list so clients load it.

modded class RHS_LightDevice
{
	// parallel to m_aLightEntities; filled on first use
	protected ref array<int> m_aIRB_Kind; // IRB_LaserBeams.KIND_*
	protected ref array<IEntity> m_aIRB_Beam; // SEGMENTS entries per light

	override void EOnInit(IEntity owner)
	{
		super.EOnInit(owner);
		IRB_LaserBeams.RegisterDevice(this);
	}

	override void OnDelete(IEntity owner)
	{
		IRB_DeleteBeams();
		super.OnDelete(owner);
	}

	void IRB_DeleteBeams()
	{
		if (!m_aIRB_Beam)
			return;

		foreach (IEntity beam : m_aIRB_Beam)
		{
			if (beam)
				SCR_EntityHelper.DeleteEntityAndChildren(beam);
		}
		m_aIRB_Beam = null;
		m_aIRB_Kind = null;
	}

	//! Update beams of this device. Returns beams shown.
	int IRB_Update(BaseWorld world, bool nvOn, IEntity localChar, vector camPos, bool dbg)
	{
		if (!m_aIRB_Kind)
		{
			m_aIRB_Kind = {};
			m_aIRB_Beam = {};
			foreach (RHS_LightEntity l : m_aLightEntities)
			{
				m_aIRB_Kind.Insert(IRB_LaserBeams.LaserKind(l));
				for (int s = 0; s < IRB_LaserBeams.SEGMENTS; s++)
				{
					m_aIRB_Beam.Insert(null);
				}
			}
		}

		int shown = 0;
		for (int idx = 0; idx < m_aLightEntities.Count(); idx++)
		{
			if (!m_aIRB_Kind.IsIndexValid(idx) || m_aIRB_Kind[idx] == IRB_LaserBeams.KIND_NONE)
				continue;

			int kind = m_aIRB_Kind[idx];
			RHS_LightEntity light = m_aLightEntities[idx];
			int first = idx * IRB_LaserBeams.SEGMENTS;
			bool spawned = m_aIRB_Beam[first] != null;
			bool active = IRB_IsLightActive(idx);

			if (dbg && m_bIsTurnedOn && light)
				Print("[IRB] " + light.GetPrefabData().GetPrefabName() + " kind=" + kind + " active=" + active + " rhsEnabled=" + light.IsEnabled() + " nvOn=" + nvOn + " beam=" + spawned);

			if (!light || (kind == IRB_LaserBeams.KIND_IR && !nvOn) || !active)
			{
				for (int h = first; h < first + IRB_LaserBeams.SEGMENTS; h++)
				{
					if (m_aIRB_Beam[h])
						m_aIRB_Beam[h].ClearFlags(EntityFlags.VISIBLE, true);
				}
				continue;
			}

			if (!spawned)
			{
				for (int n = first; n < first + IRB_LaserBeams.SEGMENTS; n++)
				{
					m_aIRB_Beam[n] = IRB_LaserBeams.SpawnBeam(GetOwner(), light, kind);
				}
				if (!m_aIRB_Beam[first])
					continue;
			}

			IRB_LaserBeams.Stretch(world, GetOwner(), light, m_aIRB_Beam, first, camPos, light.GetRootParent() == localChar);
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
	static const float MAX_RANGE  = 4000;  // m, beam stops at first hit or here
	static const int   TICK_MS    = 50;    // beam length re-measured this often (position follows the gun every frame regardless)
	static const float BEAM_WIDTH = 0.003; // m, beam thickness up close
	static const float BEAM_PIXEL = 0.0015; // rad, minimum on-screen thickness (~1.5 px at 1080p); raise if the beam looks dotted far away
	static const float OWN_START  = 0.25;  // m, your own beam starts this far out so it doesn't bloom your NODs
	static const float LASER_MAX_CONE = 1; // deg, lights narrower than this are lasers (RHS lasers ~0.03, illuminators 15+)
	static const bool  DEBUG      = false; // log status every 2 s
	// ----------------------------------------

	// beam segment ends (m from the laser); each segment gets its own width
	static const int SEGMENTS = 6;
	static const ref array<float> SEGMENT_ENDS = {2, 8, 32, 128, 512, MAX_RANGE};

	static const int KIND_NONE    = 0;
	static const int KIND_IR      = 1; // shown only through this client's night vision
	static const int KIND_VISIBLE = 2; // shown to everyone, coloured like the laser

	// base-game tracer mesh: 10 cm wide, runs from z = TRACER_Z_MIN (tail) to TRACER_Z_MAX (tip)
	// ponytail: bounds hardcoded from Tracer.xob; re-measure if BI changes the asset
	static const ResourceName TRACER_MESH = "{D807332FCA58B894}Assets/Weapons/Ammo/Tracers/Tracer_red.xob";
	static const string TRACER_SLOT = "tracer_green_ca"; // material name inside the mesh
	static const float TRACER_Z_MIN = -3.2736;
	static const float TRACER_Z_MAX = 0.0254;
	static const float TRACER_WIDTH = 0.1;
	static const ResourceName MAT_IR     = "{A2F0354B64E9070D}Assets/Weapons/Ammo/Tracers/Data/Tracer_White_emit.emat";
	static const ResourceName MAT_RED    = "{5B3D79BE9384766B}Assets/Weapons/Ammo/Tracers/Data/Tracer_Red_emit.emat";
	static const ResourceName MAT_GREEN  = "{655B6224E1A2A44E}Assets/Weapons/Ammo/Tracers/Data/Tracer_Green_emit.emat";
	static const ResourceName MAT_YELLOW = "{23F5DDCEC73A5278}Assets/Weapons/Ammo/Tracers/Data/Tracer_Yellow_emit.emat";
	static const ResourceName MAT_WHITE  = "{A2F0354B64E9070D}Assets/Weapons/Ammo/Tracers/Data/Tracer_White_emit.emat";

	protected static ref array<RHS_LightDevice> s_aDevices = {};
	protected static ref TraceParam s_Trace = new TraceParam();
	protected static ref Resource s_MeshRes; // must outlive SetObject, or the engine frees the mesh
	protected static float s_fNextDebug;

	//------------------------------------------------------------------------------------------------
	static void RegisterDevice(RHS_LightDevice device)
	{
		if (!device || System.IsConsoleApp()) // dedicated server: never draws
			return;

		if (s_aDevices.Contains(device))
			return;

		s_aDevices.Insert(device);

		// (Re)arm on the current game's callqueue: each Workbench Play makes a new one, statics survive
		ScriptCallQueue cq = GetGame().GetCallqueue();
		cq.Remove(Tick);
		cq.CallLater(Tick, TICK_MS, true);
	}

	//------------------------------------------------------------------------------------------------
	//! KIND_IR / KIND_VISIBLE for lasers, KIND_NONE for illuminators, flashlights, chemlights etc.
	static int LaserKind(RHS_LightEntity light)
	{
		if (!light || light.GetConeAngle() >= LASER_MAX_CONE)
			return KIND_NONE;

		if (light.IsIR())
			return KIND_IR;

		return KIND_VISIBLE;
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
	//! Nearest base-game glow colour to the laser colour
	protected static ResourceName VisibleMaterial(RHS_LightEntity light)
	{
		Color c = LightColor(light);
		if (!c)
			return MAT_GREEN;

		float r = c.R();
		float g = c.G();
		float b = c.B();
		if (b > r && b > g)
			return MAT_WHITE; // ponytail: no blue tracer in the base game, blue lasers glow white
		if (r > 0.5 && g > 0.5)
			return MAT_YELLOW;
		if (r > g)
			return MAT_RED;
		return MAT_GREEN;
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
	protected static void Tick()
	{
		BaseWorld world = GetGame().GetWorld();
		if (!world)
			return;

		SCR_PlayerController pc = SCR_PlayerController.Cast(GetGame().GetPlayerController());
		if (!pc)
			return;

		pc.IRB_PollOtherNV();
		bool nvOn = !pc.RHS_IsNVOff();
		IEntity localChar = pc.GetControlledEntity();
		vector cam[4];
		world.GetCurrentCamera(cam);
		int beams = 0;
		bool dbg = DEBUG && world.GetWorldTime() >= s_fNextDebug;
		if (dbg)
			s_fNextDebug = world.GetWorldTime() + 2000;

		for (int d = s_aDevices.Count() - 1; d >= 0; d--)
		{
			RHS_LightDevice device = s_aDevices[d];
			if (!device)
			{
				s_aDevices.Remove(d);
				continue;
			}

			beams += device.IRB_Update(world, nvOn, localChar, cam[3], dbg);
		}

		if (dbg)
			Print("[IRB] tick: devices=" + s_aDevices.Count() + " beams=" + beams + " nvOn=" + nvOn);
	}

	//------------------------------------------------------------------------------------------------
	//! Beam is parented to the device item (PEQ etc.), not the light: RHS light entities are not
	//! real hierarchy parents (a child of one ended up kilometres away).
	static IEntity SpawnBeam(IEntity parent, RHS_LightEntity light, int kind)
	{
		if (!s_MeshRes)
			s_MeshRes = Resource.Load(TRACER_MESH);

		if (!s_MeshRes.IsValid() || !s_MeshRes.GetResource())
		{
			Print("[IRB] beam mesh missing: " + TRACER_MESH, LogLevel.ERROR);
			return null;
		}

		IEntity beam = GetGame().SpawnEntity(GenericEntity, light.GetWorld());
		if (!beam)
			return null;

		ResourceName mat = MAT_IR;
		if (kind == KIND_VISIBLE)
			mat = VisibleMaterial(light);

		beam.SetObject(s_MeshRes.GetResource().ToVObject(), string.Format("$remap '%1' '%2';", TRACER_SLOT, mat));
		parent.AddChild(beam, -1, EAddChildFlags.AUTO_TRANSFORM);

		if (DEBUG)
			Print("[IRB] beam spawned kind=" + kind + " mat=" + mat + " on " + light.GetPrefabData().GetPrefabName());

		return beam;
	}

	//------------------------------------------------------------------------------------------------
	//! Raycast from the laser, then lay the segments end to end from start to the hit point.
	//! Each segment is as thick as BEAM_PIXEL needs at its distance from the camera.
	static void Stretch(BaseWorld world, IEntity parent, RHS_LightEntity light, array<IEntity> beams, int first, vector camPos, bool own)
	{
		vector mat[4];
		light.GetWorldTransform(mat);
		vector dir = mat[2].Normalized(); // light forward axis

		s_Trace.Start = mat[3] + dir * 0.05;
		s_Trace.End = mat[3] + dir * MAX_RANGE;
		s_Trace.Flags = TraceFlags.WORLD | TraceFlags.ENTS;
		s_Trace.LayerMask = EPhysicsLayerPresets.Projectile;
		s_Trace.Exclude = light.GetRootParent(); // shooter

		float len = 0.05 + world.TraceMove(s_Trace, null) * (MAX_RANGE - 0.05);
		float segStart = 0.05;
		if (own)
			segStart = OWN_START;

		// light pose relative to the device
		vector parentMat[4];
		parent.GetWorldTransform(parentMat);
		vector lightLocal[4];
		Math3D.MatrixInvMultiply4(parentMat, mat, lightLocal);
		vector fwd = lightLocal[2].Normalized();
		vector right = lightLocal[0].Normalized();
		vector up = lightLocal[1].Normalized();
		float camAlong = vector.Dot(camPos - mat[3], dir); // camera position projected on the beam

		for (int s = 0; s < SEGMENTS; s++)
		{
			IEntity beam = beams[first + s];
			if (!beam)
				continue;

			float segEnd = Math.Min(SEGMENT_ENDS[s], len);
			if (segEnd <= segStart)
			{
				beam.ClearFlags(EntityFlags.VISIBLE, true);
				continue;
			}

			// closest point of this segment to the camera sets its width
			float t = Math.Clamp(camAlong, segStart, segEnd);
			float camDist = vector.Distance(camPos, mat[3] + dir * t);
			float width = Math.Max(BEAM_WIDTH, camDist * BEAM_PIXEL);

			// map the mesh's z range onto [segStart, segEnd]
			float zScale = (segEnd - segStart) / (TRACER_Z_MAX - TRACER_Z_MIN);
			float wScale = width / TRACER_WIDTH;
			vector local[4];
			local[0] = right * wScale;
			local[1] = up * wScale;
			local[2] = fwd * zScale;
			local[3] = lightLocal[3] + fwd * (segStart - TRACER_Z_MIN * zScale);
			beam.SetLocalTransform(local);
			beam.SetFlags(EntityFlags.VISIBLE, true);

			segStart = segEnd;
		}
	}
}

modded class SCR_PlayerController
{
	protected bool m_bIRB_OtherNV;

	//! Non-RHS night vision also counts, so RHS IR dots and beams show through NV-System etc.
	override bool RHS_IsNVOff()
	{
		if (!super.RHS_IsNVOff())
			return false;

		return !m_bIRB_OtherNV;
	}

	//! RHS only re-checks IR lights on its own NVG toggles; tell it when other night vision flips
	void IRB_PollOtherNV()
	{
		bool on = IRB_LaserBeams.OtherNVOn(GetLocalControlledEntity());
		if (on == m_bIRB_OtherNV)
			return;

		m_bIRB_OtherNV = on;
		RHS_SwitchNearbyIRLights();
	}
}

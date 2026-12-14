// Fricken' Laser Beams - gives every laser built on the RHS light system a visible beam.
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
// Materials are our own additive glow (see-through like real beam scatter, no shadows), in
// brightness levels: each level is half as bright as the one before.
// Script only re-measures the beam length (one raycast) every TICK_MS.
// Method credit: IZLID / Tonic (stretch a mesh to the hit point).
//
// Which lights: any RHS light with a pencil-thin cone (lasers). Illuminators, flashlights,
// chemlights etc. have wide cones and are skipped. Works for any mod using RHS_LightDevice.
// IR lasers show only through this client's night vision (RHS NVGs, or any base-game
// NIGHT_VISION gadget such as NV-System); visible lasers show to everyone.
// Devices with two IR lasers: the brighter one (RHS LV) is high power.
//
// Client-side visual only. Must still be on the server mod list so clients load it.

modded class RHS_LightDevice
{
	// parallel to m_aLightEntities; filled on first use
	protected ref array<int> m_aIRB_Kind; // IRB_LaserBeams.KIND_*
	protected ref array<IEntity> m_aIRB_Beam; // IRB_LaserBeams.PART_COUNT per light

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

	//! Classify lights once: lasers vs not, and low/high power among IR lasers
	protected void IRB_InitKinds()
	{
		m_aIRB_Kind = {};
		m_aIRB_Beam = {};
		float maxIRLV = -1000;
		int irCount = 0;
		foreach (RHS_LightEntity l : m_aLightEntities)
		{
			int kind = IRB_LaserBeams.LaserKind(l);
			if (kind == IRB_LaserBeams.KIND_IR_HIGH)
			{
				irCount++;
				maxIRLV = Math.Max(maxIRLV, IRB_LaserBeams.DefaultLV(l));
			}
			m_aIRB_Kind.Insert(kind);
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
			if (m_aIRB_Kind[i] == IRB_LaserBeams.KIND_IR_HIGH && IRB_LaserBeams.DefaultLV(m_aLightEntities[i]) < maxIRLV)
				m_aIRB_Kind[i] = IRB_LaserBeams.KIND_IR_LOW;
		}
	}

	//! Update beams of this device. Returns beams shown.
	int IRB_Update(BaseWorld world, bool nvOn, IEntity localChar, vector camPos, bool dbg)
	{
		if (!m_aIRB_Kind)
			IRB_InitKinds();

		int shown = 0;
		for (int idx = 0; idx < m_aLightEntities.Count(); idx++)
		{
			if (!m_aIRB_Kind.IsIndexValid(idx) || m_aIRB_Kind[idx] == IRB_LaserBeams.KIND_NONE)
				continue;

			int kind = m_aIRB_Kind[idx];
			RHS_LightEntity light = m_aLightEntities[idx];
			int first = idx * IRB_LaserBeams.PART_COUNT;
			bool active = IRB_IsLightActive(idx);

			if (dbg && m_bIsTurnedOn && light)
				Print("[IRB] " + light.GetPrefabData().GetPrefabName() + " kind=" + kind + " active=" + active + " rhsEnabled=" + light.IsEnabled() + " nvOn=" + nvOn + " beam=" + (m_aIRB_Beam[first] != null));

			if (!light || (kind != IRB_LaserBeams.KIND_VISIBLE && !nvOn) || !active)
			{
				for (int h = first; h < first + IRB_LaserBeams.PART_COUNT; h++)
				{
					if (m_aIRB_Beam[h])
						m_aIRB_Beam[h].ClearFlags(EntityFlags.VISIBLE, true);
				}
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
					continue;
			}

			IRB_LaserBeams.Stretch(world, GetOwner(), light, kind, m_aIRB_Beam, first, camPos, light.GetRootParent() == localChar);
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
	static const bool  DEBUG      = false;  // log status every 2 s
	// ----------------------------------------

	static const int KIND_NONE    = 0;
	static const int KIND_IR_LOW  = 1; // IR: shown only through this client's night vision
	static const int KIND_IR_HIGH = 2;
	static const int KIND_VISIBLE = 3; // shown to everyone, coloured like the laser

	// mesh parts per laser
	static const int PART_CORE      = 0;
	static const int PART_CONE_FWD  = 1;
	static const int PART_CONE_BACK = 2;
	static const int PART_FADE      = 3; // first of FADE_STEPS fade sections; the last narrows to a point
	static const int PART_COUNT     = 15; // PART_FADE + FADE_STEPS

	static const int MESH_SIDES = 6;

	// our additive glow materials: level i = EmissiveLV 3 - i/4 (each level ~16% dimmer, 4 levels = half)
	static const ref array<ResourceName> MAT_IR = {
		"{9808EF9C213EDF5B}FrickenLaserBeams/Materials/Beam_IR_00.emat",
		"{9BB1192FE97B11BF}FrickenLaserBeams/Materials/Beam_IR_01.emat",
		"{1FD38A1ED6B1D199}FrickenLaserBeams/Materials/Beam_IR_02.emat",
		"{9B1C54E81B4AF606}FrickenLaserBeams/Materials/Beam_IR_03.emat",
		"{B06F9E70D877A1F8}FrickenLaserBeams/Materials/Beam_IR_04.emat",
		"{61A2A9243403C736}FrickenLaserBeams/Materials/Beam_IR_05.emat",
		"{291038379F7B8146}FrickenLaserBeams/Materials/Beam_IR_06.emat",
		"{67526383CEBC7C52}FrickenLaserBeams/Materials/Beam_IR_07.emat",
		"{AFB83079D12512E4}FrickenLaserBeams/Materials/Beam_IR_08.emat",
		"{D05F5A4826968364}FrickenLaserBeams/Materials/Beam_IR_09.emat",
		"{CAB67E492DA9FD2F}FrickenLaserBeams/Materials/Beam_IR_10.emat",
		"{ABC6773B24079030}FrickenLaserBeams/Materials/Beam_IR_11.emat",
		"{ABE6E22ED0B6C06D}FrickenLaserBeams/Materials/Beam_IR_12.emat",
		"{D126093AC0BB7EB2}FrickenLaserBeams/Materials/Beam_IR_13.emat",
		"{42234BA776FF6714}FrickenLaserBeams/Materials/Beam_IR_14.emat",
		"{F299FA763A136E95}FrickenLaserBeams/Materials/Beam_IR_15.emat",
		"{3AD08AE44613C4FC}FrickenLaserBeams/Materials/Beam_IR_16.emat",
		"{E56366967FAA76B5}FrickenLaserBeams/Materials/Beam_IR_17.emat",
		"{0636E265489E1634}FrickenLaserBeams/Materials/Beam_IR_18.emat",
		"{61A7AE060222B6DE}FrickenLaserBeams/Materials/Beam_IR_19.emat",
		"{7685A763F502FCF7}FrickenLaserBeams/Materials/Beam_IR_20.emat",
		"{237795C0E54EDF70}FrickenLaserBeams/Materials/Beam_IR_21.emat",
		"{06E2DA2E64320461}FrickenLaserBeams/Materials/Beam_IR_22.emat",
		"{A3BCE49D26C8802F}FrickenLaserBeams/Materials/Beam_IR_23.emat",
		"{04C7EAE3ACA9189C}FrickenLaserBeams/Materials/Beam_IR_24.emat",
		"{00F34649F768DAED}FrickenLaserBeams/Materials/Beam_IR_25.emat",
		"{1308A5ADEE3C8DBE}FrickenLaserBeams/Materials/Beam_IR_26.emat",
		"{CC218DBA606F664F}FrickenLaserBeams/Materials/Beam_IR_27.emat",
		"{63003C694BA3D72F}FrickenLaserBeams/Materials/Beam_IR_28.emat",
		"{BE70B26D7D7B3398}FrickenLaserBeams/Materials/Beam_IR_29.emat",
		"{A821E1C58DB75020}FrickenLaserBeams/Materials/Beam_IR_30.emat",
		"{88B57E034835E680}FrickenLaserBeams/Materials/Beam_IR_31.emat",
		"{905B40928ED7643A}FrickenLaserBeams/Materials/Beam_IR_32.emat",
		"{235132E18B300969}FrickenLaserBeams/Materials/Beam_IR_33.emat",
		"{254CCDAE9CFC0855}FrickenLaserBeams/Materials/Beam_IR_34.emat",
		"{3E29655B03596200}FrickenLaserBeams/Materials/Beam_IR_35.emat",
		"{2A95EC0A6E7870BE}FrickenLaserBeams/Materials/Beam_IR_36.emat",
		"{28AFF849F1F220D0}FrickenLaserBeams/Materials/Beam_IR_37.emat",
		"{6B7392505A6D3E36}FrickenLaserBeams/Materials/Beam_IR_38.emat",
		"{BE002FFB649B9EBA}FrickenLaserBeams/Materials/Beam_IR_39.emat",
		"{F07DB442B0F4BAAA}FrickenLaserBeams/Materials/Beam_IR_40.emat",
		"{0D978C683A7A657F}FrickenLaserBeams/Materials/Beam_IR_41.emat",
		"{28F084D4D3CBBC6F}FrickenLaserBeams/Materials/Beam_IR_42.emat",
		"{BB11CDABAE8CEF8D}FrickenLaserBeams/Materials/Beam_IR_43.emat",
		"{D2F75064793D6DB2}FrickenLaserBeams/Materials/Beam_IR_44.emat",
		"{F9551F7382694961}FrickenLaserBeams/Materials/Beam_IR_45.emat",
		"{CABCB7BFF2407F22}FrickenLaserBeams/Materials/Beam_IR_46.emat",
		"{3B3A7745D5F464CE}FrickenLaserBeams/Materials/Beam_IR_47.emat",
		"{756D522D466B2B02}FrickenLaserBeams/Materials/Beam_IR_48.emat",
		"{BF4B05308047EA61}FrickenLaserBeams/Materials/Beam_IR_49.emat",
		"{4095084DA23714A7}FrickenLaserBeams/Materials/Beam_IR_50.emat",
		"{DD2151442C4C261C}FrickenLaserBeams/Materials/Beam_IR_51.emat",
		"{D2C6CC8B8635B6A4}FrickenLaserBeams/Materials/Beam_IR_52.emat",
		"{E500A85DA1893B8F}FrickenLaserBeams/Materials/Beam_IR_53.emat",
		"{F020500D4DC67548}FrickenLaserBeams/Materials/Beam_IR_54.emat",
		"{5C093F7D98F8E7A1}FrickenLaserBeams/Materials/Beam_IR_55.emat",
		"{CCDC33940DAADB57}FrickenLaserBeams/Materials/Beam_IR_56.emat",
		"{27A7831980FA33A7}FrickenLaserBeams/Materials/Beam_IR_57.emat",
		"{A70F0F38C28E81EB}FrickenLaserBeams/Materials/Beam_IR_58.emat",
		"{2A282044C0BD9002}FrickenLaserBeams/Materials/Beam_IR_59.emat",
		"{165B6D321496334F}FrickenLaserBeams/Materials/Beam_IR_60.emat",
		"{1219F2B077FC85B0}FrickenLaserBeams/Materials/Beam_IR_61.emat",
		"{5D2981E13C7B116E}FrickenLaserBeams/Materials/Beam_IR_62.emat",
		"{24925E84212BE62F}FrickenLaserBeams/Materials/Beam_IR_63.emat",
		"{CE124E7E9A309AE6}FrickenLaserBeams/Materials/Beam_IR_64.emat",
		"{D6D4DDD4E606BDD3}FrickenLaserBeams/Materials/Beam_IR_65.emat",
		"{F88BAE899759A9DB}FrickenLaserBeams/Materials/Beam_IR_66.emat",
		"{7F144002FD307234}FrickenLaserBeams/Materials/Beam_IR_67.emat",
		"{0CD674D1655EA587}FrickenLaserBeams/Materials/Beam_IR_68.emat"
	};
	static const ref array<ResourceName> MAT_RED = {
		"{3FE5E4B2566882CF}FrickenLaserBeams/Materials/Beam_Red_00.emat",
		"{319E9692951E27AE}FrickenLaserBeams/Materials/Beam_Red_01.emat",
		"{957C8444DCF6A521}FrickenLaserBeams/Materials/Beam_Red_02.emat",
		"{C0C20FEA30602D32}FrickenLaserBeams/Materials/Beam_Red_03.emat",
		"{3A012C576BF47B48}FrickenLaserBeams/Materials/Beam_Red_04.emat",
		"{996EF3E16C403565}FrickenLaserBeams/Materials/Beam_Red_05.emat",
		"{B744ED9BCDD1467D}FrickenLaserBeams/Materials/Beam_Red_06.emat",
		"{7A86636958B87744}FrickenLaserBeams/Materials/Beam_Red_07.emat",
		"{7EDCB388C57B2DA8}FrickenLaserBeams/Materials/Beam_Red_08.emat",
		"{1F51293FD48F97F9}FrickenLaserBeams/Materials/Beam_Red_09.emat",
		"{435314EE3843BD1A}FrickenLaserBeams/Materials/Beam_Red_10.emat",
		"{85E4571948F6691A}FrickenLaserBeams/Materials/Beam_Red_11.emat",
		"{B71C8706F1B40227}FrickenLaserBeams/Materials/Beam_Red_12.emat",
		"{C702ECCEA5DF335D}FrickenLaserBeams/Materials/Beam_Red_13.emat",
		"{00E2B3F990F577A2}FrickenLaserBeams/Materials/Beam_Red_14.emat",
		"{240DF1FA97CAB4C4}FrickenLaserBeams/Materials/Beam_Red_15.emat",
		"{4E8BA60463616AC8}FrickenLaserBeams/Materials/Beam_Red_16.emat",
		"{E4D2578BBFC02850}FrickenLaserBeams/Materials/Beam_Red_17.emat",
		"{406239EDA061814C}FrickenLaserBeams/Materials/Beam_Red_18.emat",
		"{F16E7CCE77F339AD}FrickenLaserBeams/Materials/Beam_Red_19.emat",
		"{C381D058B1B8E9E2}FrickenLaserBeams/Materials/Beam_Red_20.emat",
		"{243D9ADDD24ECE35}FrickenLaserBeams/Materials/Beam_Red_21.emat",
		"{F1E7DDB78E312186}FrickenLaserBeams/Materials/Beam_Red_22.emat",
		"{0019F7FB248E5F5A}FrickenLaserBeams/Materials/Beam_Red_23.emat",
		"{FB0066708351A0AB}FrickenLaserBeams/Materials/Beam_Red_24.emat",
		"{32E2866B9A5EAF86}FrickenLaserBeams/Materials/Beam_Red_25.emat",
		"{1470664CF53D1316}FrickenLaserBeams/Materials/Beam_Red_26.emat",
		"{C127DB31B68EF221}FrickenLaserBeams/Materials/Beam_Red_27.emat",
		"{9D02B9F93334152B}FrickenLaserBeams/Materials/Beam_Red_28.emat",
		"{966228F6ADE3C074}FrickenLaserBeams/Materials/Beam_Red_29.emat",
		"{93C5ED9AC39A8029}FrickenLaserBeams/Materials/Beam_Red_30.emat",
		"{3064A1DAFF6F3217}FrickenLaserBeams/Materials/Beam_Red_31.emat",
		"{38946A6AC92E041F}FrickenLaserBeams/Materials/Beam_Red_32.emat",
		"{61EC77229055976B}FrickenLaserBeams/Materials/Beam_Red_33.emat",
		"{675601613DF24DA6}FrickenLaserBeams/Materials/Beam_Red_34.emat",
		"{D6300E9A77EB52AB}FrickenLaserBeams/Materials/Beam_Red_35.emat",
		"{8D2AC0B1B6F05732}FrickenLaserBeams/Materials/Beam_Red_36.emat",
		"{458AA3FE03294BA0}FrickenLaserBeams/Materials/Beam_Red_37.emat",
		"{A1A548D72A562E89}FrickenLaserBeams/Materials/Beam_Red_38.emat",
		"{21304F6636A4402A}FrickenLaserBeams/Materials/Beam_Red_39.emat",
		"{1C09F7CA69A320AA}FrickenLaserBeams/Materials/Beam_Red_40.emat",
		"{3E9B8797BDDED471}FrickenLaserBeams/Materials/Beam_Red_41.emat",
		"{79A111E994141C1E}FrickenLaserBeams/Materials/Beam_Red_42.emat",
		"{F68211FA76286C2B}FrickenLaserBeams/Materials/Beam_Red_43.emat",
		"{9292386A27BAC546}FrickenLaserBeams/Materials/Beam_Red_44.emat",
		"{A3A9ED7F25810B3D}FrickenLaserBeams/Materials/Beam_Red_45.emat",
		"{97ABAF705CCF264E}FrickenLaserBeams/Materials/Beam_Red_46.emat",
		"{4CF03556468D127F}FrickenLaserBeams/Materials/Beam_Red_47.emat",
		"{372189BC600C629D}FrickenLaserBeams/Materials/Beam_Red_48.emat",
		"{FD10F3EC86930402}FrickenLaserBeams/Materials/Beam_Red_49.emat",
		"{CECC1C29336C2FAE}FrickenLaserBeams/Materials/Beam_Red_50.emat",
		"{7C728BD60782EB25}FrickenLaserBeams/Materials/Beam_Red_51.emat",
		"{191D8BC5AA0B4D92}FrickenLaserBeams/Materials/Beam_Red_52.emat",
		"{3939CDB40892A77E}FrickenLaserBeams/Materials/Beam_Red_53.emat",
		"{73773812CFAFE4E4}FrickenLaserBeams/Materials/Beam_Red_54.emat",
		"{D2F274623B8CD9AC}FrickenLaserBeams/Materials/Beam_Red_55.emat",
		"{0B35D5803570A90F}FrickenLaserBeams/Materials/Beam_Red_56.emat",
		"{6741195473661E57}FrickenLaserBeams/Materials/Beam_Red_57.emat",
		"{F08B7BC1ACB677E0}FrickenLaserBeams/Materials/Beam_Red_58.emat",
		"{7F2026FFF3FF8D31}FrickenLaserBeams/Materials/Beam_Red_59.emat",
		"{DBB2C7E11663B25A}FrickenLaserBeams/Materials/Beam_Red_60.emat",
		"{C3AED6A4F911E084}FrickenLaserBeams/Materials/Beam_Red_61.emat",
		"{E6675A677AE8B1D4}FrickenLaserBeams/Materials/Beam_Red_62.emat",
		"{8A0AEC532621DDF6}FrickenLaserBeams/Materials/Beam_Red_63.emat",
		"{6561E0ADF7A929B2}FrickenLaserBeams/Materials/Beam_Red_64.emat",
		"{97698481DEDB5EBA}FrickenLaserBeams/Materials/Beam_Red_65.emat",
		"{57F5ED50A29E8423}FrickenLaserBeams/Materials/Beam_Red_66.emat",
		"{6D58286B1D8C0367}FrickenLaserBeams/Materials/Beam_Red_67.emat",
		"{F01906843F391815}FrickenLaserBeams/Materials/Beam_Red_68.emat"
	};
	static const ref array<ResourceName> MAT_GREEN = {
		"{B8E5591787E64996}FrickenLaserBeams/Materials/Beam_Green_00.emat",
		"{0CA200C144A864D9}FrickenLaserBeams/Materials/Beam_Green_01.emat",
		"{5C75E4B8DB412C55}FrickenLaserBeams/Materials/Beam_Green_02.emat",
		"{1440E3661D684634}FrickenLaserBeams/Materials/Beam_Green_03.emat",
		"{6809C95CAA4CCDE6}FrickenLaserBeams/Materials/Beam_Green_04.emat",
		"{501C5129104E63A8}FrickenLaserBeams/Materials/Beam_Green_05.emat",
		"{9048BA3352FA368A}FrickenLaserBeams/Materials/Beam_Green_06.emat",
		"{3F818C2AE7C6C362}FrickenLaserBeams/Materials/Beam_Green_07.emat",
		"{78CC43F1A479C0A5}FrickenLaserBeams/Materials/Beam_Green_08.emat",
		"{DF102DCAE806A07A}FrickenLaserBeams/Materials/Beam_Green_09.emat",
		"{7ECE38BEC631F2E8}FrickenLaserBeams/Materials/Beam_Green_10.emat",
		"{BE888F59FCEBAA84}FrickenLaserBeams/Materials/Beam_Green_11.emat",
		"{758012EA4C800C7D}FrickenLaserBeams/Materials/Beam_Green_12.emat",
		"{10BEF4F10FA80CA7}FrickenLaserBeams/Materials/Beam_Green_13.emat",
		"{F78AA992DD6547A9}FrickenLaserBeams/Materials/Beam_Green_14.emat",
		"{3990C7A51F0C06D5}FrickenLaserBeams/Materials/Beam_Green_15.emat",
		"{65F8A5AFEFF525C2}FrickenLaserBeams/Materials/Beam_Green_16.emat",
		"{67B6DDC784FF0256}FrickenLaserBeams/Materials/Beam_Green_17.emat",
		"{2F82D4148CB3C7A0}FrickenLaserBeams/Materials/Beam_Green_18.emat",
		"{A44D253A7D6A1CDD}FrickenLaserBeams/Materials/Beam_Green_19.emat",
		"{F67603C9F29D0326}FrickenLaserBeams/Materials/Beam_Green_20.emat",
		"{04859A57DC88BA0D}FrickenLaserBeams/Materials/Beam_Green_21.emat",
		"{D46726932B37D294}FrickenLaserBeams/Materials/Beam_Green_22.emat",
		"{3CB129A856F1469C}FrickenLaserBeams/Materials/Beam_Green_23.emat",
		"{82A3C05033A7D05D}FrickenLaserBeams/Materials/Beam_Green_24.emat",
		"{AC166E9680530C15}FrickenLaserBeams/Materials/Beam_Green_25.emat",
		"{0708B554CC2A7E51}FrickenLaserBeams/Materials/Beam_Green_26.emat",
		"{83B4C306F0BC2478}FrickenLaserBeams/Materials/Beam_Green_27.emat",
		"{7C0B9EE63A1457FC}FrickenLaserBeams/Materials/Beam_Green_28.emat",
		"{9AA7F05BF263AC24}FrickenLaserBeams/Materials/Beam_Green_29.emat",
		"{CE51DBAD82D7EB35}FrickenLaserBeams/Materials/Beam_Green_30.emat",
		"{17A88A772C4F29B2}FrickenLaserBeams/Materials/Beam_Green_31.emat",
		"{1603FD18290F3B54}FrickenLaserBeams/Materials/Beam_Green_32.emat",
		"{BF82FF2E9F56474C}FrickenLaserBeams/Materials/Beam_Green_33.emat",
		"{346AC9059F7EC283}FrickenLaserBeams/Materials/Beam_Green_34.emat",
		"{AFF1ED0BC0EE5A46}FrickenLaserBeams/Materials/Beam_Green_35.emat",
		"{CEA3AD6E451BCA2D}FrickenLaserBeams/Materials/Beam_Green_36.emat",
		"{D17D7CF52FAFACC8}FrickenLaserBeams/Materials/Beam_Green_37.emat",
		"{C650F7C8DC3559AC}FrickenLaserBeams/Materials/Beam_Green_38.emat",
		"{425A653D4AEC0F8B}FrickenLaserBeams/Materials/Beam_Green_39.emat",
		"{00534E21BCA9CD33}FrickenLaserBeams/Materials/Beam_Green_40.emat",
		"{58CC79BFE6FF5EEC}FrickenLaserBeams/Materials/Beam_Green_41.emat",
		"{43F07F8EB2446518}FrickenLaserBeams/Materials/Beam_Green_42.emat",
		"{B6E71EF73F1F8EB3}FrickenLaserBeams/Materials/Beam_Green_43.emat",
		"{DB1DC217BB949647}FrickenLaserBeams/Materials/Beam_Green_44.emat",
		"{27A71C50A3E0D34E}FrickenLaserBeams/Materials/Beam_Green_45.emat",
		"{B01973353026A2F2}FrickenLaserBeams/Materials/Beam_Green_46.emat",
		"{5071B5096E62689E}FrickenLaserBeams/Materials/Beam_Green_47.emat",
		"{CA725000AEA020B5}FrickenLaserBeams/Materials/Beam_Green_48.emat",
		"{7553000E85AFBF02}FrickenLaserBeams/Materials/Beam_Green_49.emat",
		"{A4EADB78DFF648EF}FrickenLaserBeams/Materials/Beam_Green_50.emat",
		"{51744D1FFF115360}FrickenLaserBeams/Materials/Beam_Green_51.emat",
		"{71A462FFEDA07515}FrickenLaserBeams/Materials/Beam_Green_52.emat",
		"{6044E3E705E38E77}FrickenLaserBeams/Materials/Beam_Green_53.emat",
		"{D13C185313275317}FrickenLaserBeams/Materials/Beam_Green_54.emat",
		"{B10BA1582CE537B3}FrickenLaserBeams/Materials/Beam_Green_55.emat",
		"{5A0BABA1EF53ABE3}FrickenLaserBeams/Materials/Beam_Green_56.emat",
		"{8E0E90E3B1D85BC7}FrickenLaserBeams/Materials/Beam_Green_57.emat",
		"{C3027AD1C16D3CCB}FrickenLaserBeams/Materials/Beam_Green_58.emat",
		"{A6AF635E23313F77}FrickenLaserBeams/Materials/Beam_Green_59.emat",
		"{245F4E13EB3D9851}FrickenLaserBeams/Materials/Beam_Green_60.emat",
		"{FFC5B5C45C986BA8}FrickenLaserBeams/Materials/Beam_Green_61.emat",
		"{C951819026F9C796}FrickenLaserBeams/Materials/Beam_Green_62.emat",
		"{9E88F7CA9F34AA2E}FrickenLaserBeams/Materials/Beam_Green_63.emat",
		"{2708170BD4C5F40F}FrickenLaserBeams/Materials/Beam_Green_64.emat",
		"{C0E4797578CA61EB}FrickenLaserBeams/Materials/Beam_Green_65.emat",
		"{A8B01FB9746E8A64}FrickenLaserBeams/Materials/Beam_Green_66.emat",
		"{D71D4733A43C2F98}FrickenLaserBeams/Materials/Beam_Green_67.emat",
		"{9BA31BEE326D2960}FrickenLaserBeams/Materials/Beam_Green_68.emat"
	};

	protected static ref array<RHS_LightDevice> s_aDevices = {};
	protected static ref TraceParam s_Trace = new TraceParam();
	protected static ref map<string, ref Resource> s_mMeshes = new map<string, ref Resource>(); // must outlive SetObject, or the engine frees the mesh
	protected static float s_fNextDebug;
	protected static float s_fPixel = BEAM_PIXEL; // BEAM_PIXEL scaled down by the current zoom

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
	//! KIND_IR_HIGH / KIND_VISIBLE for lasers (low power is decided per device), KIND_NONE otherwise
	static int LaserKind(RHS_LightEntity light)
	{
		if (!light || light.GetConeAngle() >= LASER_MAX_CONE)
			return KIND_NONE;

		if (light.IsIR())
			return KIND_IR_HIGH;

		return KIND_VISIBLE;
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
	static float Range(int kind)
	{
		if (kind == KIND_IR_HIGH)
			return RANGE_IR_HIGH;
		if (kind == KIND_IR_LOW)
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
	protected static ResourceName PartMaterial(RHS_LightEntity light, int kind, int part)
	{
		array<ResourceName> mats = MAT_IR; // NV is monochrome: IR only needs brightness
		int level = LEVEL_IR_HIGH;
		if (kind == KIND_IR_LOW)
			level = LEVEL_IR_LOW;

		if (kind == KIND_VISIBLE)
		{
			level = LEVEL_VISIBLE;
			Color c = LightColor(light);
			if (c && c.R() > c.G() && c.R() > c.B())
				mats = MAT_RED;
			else if (!c || (c.G() >= c.R() && c.G() >= c.B()))
				mats = MAT_GREEN;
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
	//! < 1 while zoomed (binoculars, scopes, vehicle optics): current view FOV vs the player's normal
	//! first-person FOV, so the beam keeps its on-screen width instead of being magnified. Never > 1.
	protected static float ZoomScale(IEntity character)
	{
		CameraManager cm = GetGame().GetCameraManager();
		if (!cm || !cm.CurrentCamera())
			return 1;

		float fov = cm.CurrentCamera().GetVerticalFOV();

		// picture-in-picture scope: the zoomed image comes from the scope's own camera
		if (character)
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
		s_fPixel = BEAM_PIXEL * ZoomScale(localChar);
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
			Print("[IRB] tick: devices=" + s_aDevices.Count() + " beams=" + beams + " nvOn=" + nvOn + " zoom=" + (BEAM_PIXEL / s_fPixel));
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
	static IEntity SpawnPart(IEntity parent, RHS_LightEntity light, int kind, int part)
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
	static void Stretch(BaseWorld world, IEntity parent, RHS_LightEntity light, int kind, array<IEntity> parts, int first, vector camPos, bool own)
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

// Frickin Laser Beams - soft flat beam and glow.
//
// Beam: one flat strip per laser, turned to face this client's camera, with a soft-edged texture.
// Glow: a soft disc mounted on the laser that swells and brightens as the laser points at the camera. Gone from behind.
//
// A script mesh can't be reshaped: without DYNAMIC_VERTEXES it freezes after its first frame, with it the texture
// is scrambled. So the strip is built anew when the view of it has changed enough, as RHS does with tow cables.
//
// Beam_Ramp.edds: across = soft edge (black at both sides, bright in the middle), down = dimmer and dimmer, so
// any point of the strip can have any brightness, with no steps.
//
// Haze: the air is never even, so a beam is fainter along some stretches than others, slowly drifting. That is only
// each row's brightness, nudged by a few waves of different lengths: the beam's soft edges are untouched. It costs
// a rebuild a few times a second for the beams near the camera.
//
// Specks: a second layer with Dust_00.edds, along x across = dots, laid from a new place in the texture every haze
// step: dust that glints and is gone, only on the part of the beam that is close to the camera. Not a flipbook the
// material plays itself (AlbedoMap ... anim): that drew the layer as one bright line for a frame now and then.
// No dimming in the texture: one brightness for the whole layer, by its material.
// (No rain or snow in the beam: rain does not fall indoors, and a beam cannot cheaply tell which part of it is under a roof.)
class IRB_Strip
{
	// ---------------- TUNING ----------------
	// brightness levels: 0 = brightest, +4 = half as bright
	static const float BEAM_DIMMER   = 10;    // beams in clear air, seen square on, are drawn this many levels dimmer than IRB_LaserBeams.LEVEL_*: faint, see-through
	static const float WIDTH_SCALE   = 6;     // strip width / beam width: room for the soft edge on both sides
	static const float MAX_WIDE      = 42;    // widest the strip may look, in IRB_LaserBeams.BEAM_PIXEL: no sheet of light when a beam passes your head
	static const float END_FADE      = 0.8;   // last part of the rated range over which the beam dies out completely
	static const float END_TAPER     = 50;    // a beam running away from the camera fades out over this last stretch on screen (in IRB_LaserBeams.BEAM_PIXEL) before the point it runs off to

	static const float GLOW_AIM      = 3;     // deg off the beam where the glow is at half strength
	static const float GLOW_RANGE    = 300;   // m, distance where the glow is at half strength
	static const float GLOW_SIZE     = 0.17;  // rad, full glow on screen, out to where its haze ends
	static const float GLOW_CORE     = 0.2;   // bright core of the glow, as part of that
	static const float GLOW_STEP     = 8;     // levels from the core to the glow around it, and on to the wide haze
	static const float GLOW_MIN      = 0.012; // rad, the dot seen from the side
	static const float GLOW_LEVEL    = 17;    // full glow brightness
	static const float GLOW_DIMMEST  = 30;    // the dot seen from the side
	static const float GLOW_BEHIND   = 0.75;  // high-power lasers: share of the front brightness that is left from behind
	static const float GLOW_LOW      = 8;     // levels dimmer for low power
	static const float GLOW_VISIBLE  = 6;     // levels dimmer for red/green lasers: no night vision to amplify them

	static const float VIEW_ALONG    = 2;     // looking along a beam there is more lit air behind each pixel: up to this many times as bright as square on
	static const float VIEW_TOWARD   = 2;     // and haze scatters forward: a beam coming at the camera is up to 1 + this times as bright again

	static const float HAZE_DIM      = 7;     // levels the uneven air makes the beam dimmer along its length where it is thinnest
	static const float HAZE_BRIGHT   = 2;     // and brighter where it is thickest
	static const float HAZE_SHORT    = 0.4;   // m, the shortest of its waves; each next one is 2.5 times as long
	static const int HAZE_WAVES      = 6;
	static const float HAZE_DRIFT    = 0.25;  // m/s the air drifts along the beam
	static const float HAZE_FPS      = 12;    // times a second it moves
	static const float HAZE_FAR      = 60;    // m from the camera where a beam no longer shows it (fading out from half that)

	static const float DUST_LEVELS   = -18;   // the brightest specks, levels from the beam's middle where the camera is nearest (negative: brighter)
	static const float DUST_FAR      = 5;     // specks only show on the part of the beam within this many metres of the camera, shrinking away towards it: motes are tiny
	static const float DUST_WIDE     = 14;    // width of the speck layer on screen, in IRB_LaserBeams.BEAM_PIXEL: its 8 texels are a pixel or two each, whatever the distance
	static const float DUST_LONG     = 128;   // the speck texture is this many times as long as it is wide: keeps the specks round
	// ----------------------------------------

	static const int STRIP = 0; // parts per laser
	static const int GLOW  = 1;
	static const int PARTS = 2;

	static const int ROWS = 112; // strip: rows of 3 verts
	static const float V_EDGE    = 0.04; // stay off the texture's top and bottom edge
	static const float V_LEVELS  = 18.2; // levels from the texture's top row to its bottom row
	static const int MAT_FIRST   = 8;    // level of the first material; each next one is 4 dimmer
	static const int RINGS       = 9;    // each disc of the glow
	static const int SIDES       = 24;
	static const int BUILT_SIZE  = 6;    // floats per laser in 'built'

	static float s_fTime;                    // s, in steps of 1 / HAZE_FPS: set by IRB_LaserBeams every frame
	static float s_fHaze = 1;                // knobs for testing: haze strength
	static float s_fDustBoost;               // levels the specks are brighter

	// 'Color 0 0 0 1' in these matters: otherwise the world's light on the texture drowns the brightness set here
	static const ref array<ResourceName> MAT_IR = {
		"{3C3FB1471BE4000A}FrickenLaserBeams/Materials/Strip_IR_00.emat",
		"{A459CBF2A86A2E09}FrickenLaserBeams/Materials/Strip_IR_01.emat",
		"{CCFF86545CF74EB1}FrickenLaserBeams/Materials/Strip_IR_02.emat",
		"{6F88C83F7EE7C59B}FrickenLaserBeams/Materials/Strip_IR_03.emat",
		"{7241950C4D8F4E63}FrickenLaserBeams/Materials/Strip_IR_04.emat",
		"{FF7BFF72E2307BFD}FrickenLaserBeams/Materials/Strip_IR_05.emat",
		"{2C05D50DEBB0E35F}FrickenLaserBeams/Materials/Strip_IR_06.emat",
		"{CE1E4DC536781931}FrickenLaserBeams/Materials/Strip_IR_07.emat",
		"{A26F0A533B917E49}FrickenLaserBeams/Materials/Strip_IR_08.emat",
		"{9FDC11231C63D252}FrickenLaserBeams/Materials/Strip_IR_09.emat",
		"{554DC229D1714473}FrickenLaserBeams/Materials/Strip_IR_10.emat",
		"{9AD0A01BEBDBAF2E}FrickenLaserBeams/Materials/Strip_IR_11.emat",
		"{62358DCA5238A615}FrickenLaserBeams/Materials/Strip_IR_12.emat",
		"{5F6F8A75D3097E3F}FrickenLaserBeams/Materials/Strip_IR_13.emat",
		"{948F1AC9EFBD31C4}FrickenLaserBeams/Materials/Strip_IR_14.emat",
		"{7CD256B2A961FF28}FrickenLaserBeams/Materials/Strip_IR_15.emat"
	};
	static const ref array<ResourceName> MAT_RED = {
		"{26B471F768C36213}FrickenLaserBeams/Materials/Strip_Red_00.emat",
		"{C949BDD3DF2CF761}FrickenLaserBeams/Materials/Strip_Red_01.emat",
		"{C70CB91D26BD99E5}FrickenLaserBeams/Materials/Strip_Red_02.emat",
		"{82E037904026A0B6}FrickenLaserBeams/Materials/Strip_Red_03.emat",
		"{37FB2DB57FB73A85}FrickenLaserBeams/Materials/Strip_Red_04.emat",
		"{377584E70DE3719F}FrickenLaserBeams/Materials/Strip_Red_05.emat",
		"{CF799C9AF4BBB913}FrickenLaserBeams/Materials/Strip_Red_06.emat",
		"{FA7F7BADBEA924EC}FrickenLaserBeams/Materials/Strip_Red_07.emat",
		"{81ED2AA73963C0D4}FrickenLaserBeams/Materials/Strip_Red_08.emat",
		"{7108465412C32575}FrickenLaserBeams/Materials/Strip_Red_09.emat",
		"{E920C100EE51EA03}FrickenLaserBeams/Materials/Strip_Red_10.emat",
		"{F4F5B4E8AEEA9E3D}FrickenLaserBeams/Materials/Strip_Red_11.emat",
		"{17201976F9A66DF1}FrickenLaserBeams/Materials/Strip_Red_12.emat",
		"{C614D18589421EE7}FrickenLaserBeams/Materials/Strip_Red_13.emat",
		"{904E4DF49470D408}FrickenLaserBeams/Materials/Strip_Red_14.emat",
		"{E032990620723224}FrickenLaserBeams/Materials/Strip_Red_15.emat"
	};
	static const ref array<ResourceName> MAT_GREEN = {
		"{AE5BA54333AA3524}FrickenLaserBeams/Materials/Strip_Green_00.emat",
		"{9A91F733392640FD}FrickenLaserBeams/Materials/Strip_Green_01.emat",
		"{E8DE9E55681071D8}FrickenLaserBeams/Materials/Strip_Green_02.emat",
		"{666EACA785B57F67}FrickenLaserBeams/Materials/Strip_Green_03.emat",
		"{D73F9F99882DA81F}FrickenLaserBeams/Materials/Strip_Green_04.emat",
		"{2336C653F5D204F9}FrickenLaserBeams/Materials/Strip_Green_05.emat",
		"{77F1FEC01E397946}FrickenLaserBeams/Materials/Strip_Green_06.emat",
		"{627483F648B835F6}FrickenLaserBeams/Materials/Strip_Green_07.emat",
		"{462239D77C52EBD3}FrickenLaserBeams/Materials/Strip_Green_08.emat",
		"{9ECBD9128A706897}FrickenLaserBeams/Materials/Strip_Green_09.emat",
		"{324E9AE49AA7034F}FrickenLaserBeams/Materials/Strip_Green_10.emat",
		"{A3BD8ECDD8E9E39A}FrickenLaserBeams/Materials/Strip_Green_11.emat",
		"{986989DD8920011B}FrickenLaserBeams/Materials/Strip_Green_12.emat",
		"{2FB6529868E81F9E}FrickenLaserBeams/Materials/Strip_Green_13.emat",
		"{2BA3E945A8A4984C}FrickenLaserBeams/Materials/Strip_Green_14.emat",
		"{7DFD5F1AA2E98282}FrickenLaserBeams/Materials/Strip_Green_15.emat"
	};

	static const ref array<ResourceName> DUST_IR = {
		"{251565A7DBAA4426}FrickenLaserBeams/Materials/Dust_IR_00.emat",
		"{C2C5A5ECA3DC70EC}FrickenLaserBeams/Materials/Dust_IR_01.emat",
		"{1DC16E093DD36CEC}FrickenLaserBeams/Materials/Dust_IR_02.emat",
		"{271C3E3B915361E0}FrickenLaserBeams/Materials/Dust_IR_03.emat",
		"{B8D737415FAB5DE1}FrickenLaserBeams/Materials/Dust_IR_04.emat",
		"{7C1091F83C0B60DD}FrickenLaserBeams/Materials/Dust_IR_05.emat",
		"{BB5DA7D9EF79AE9A}FrickenLaserBeams/Materials/Dust_IR_06.emat",
		"{A458A7C792CCA4AA}FrickenLaserBeams/Materials/Dust_IR_07.emat",
		"{F7D6EA3D41D71A5D}FrickenLaserBeams/Materials/Dust_IR_08.emat",
		"{0CD6B8F2221751B2}FrickenLaserBeams/Materials/Dust_IR_09.emat",
		"{5DA288D1347DBF96}FrickenLaserBeams/Materials/Dust_IR_10.emat",
		"{7BF769095254AC26}FrickenLaserBeams/Materials/Dust_IR_11.emat",
		"{784B9D4CBC322D6C}FrickenLaserBeams/Materials/Dust_IR_12.emat",
		"{07DA859B0851D297}FrickenLaserBeams/Materials/Dust_IR_13.emat",
		"{38206268CE3E087E}FrickenLaserBeams/Materials/Dust_IR_14.emat",
		"{B4642233BA8EB0B8}FrickenLaserBeams/Materials/Dust_IR_15.emat"
	};
	static const ref array<ResourceName> DUST_RED = {
		"{A881B3F24BF4E350}FrickenLaserBeams/Materials/Dust_Red_00.emat",
		"{BCD2B82DCF9C247B}FrickenLaserBeams/Materials/Dust_Red_01.emat",
		"{C57EAEC716A7287D}FrickenLaserBeams/Materials/Dust_Red_02.emat",
		"{582CE7725707DC23}FrickenLaserBeams/Materials/Dust_Red_03.emat",
		"{51A842BBBC16CE35}FrickenLaserBeams/Materials/Dust_Red_04.emat",
		"{4516FBA002D782D7}FrickenLaserBeams/Materials/Dust_Red_05.emat",
		"{55A354AC4772B443}FrickenLaserBeams/Materials/Dust_Red_06.emat",
		"{931472DE09420046}FrickenLaserBeams/Materials/Dust_Red_07.emat",
		"{C273C99140D36B00}FrickenLaserBeams/Materials/Dust_Red_08.emat",
		"{2B06FE68447248A3}FrickenLaserBeams/Materials/Dust_Red_09.emat",
		"{BCE98CBCA79F13A0}FrickenLaserBeams/Materials/Dust_Red_10.emat",
		"{B796477A209424A6}FrickenLaserBeams/Materials/Dust_Red_11.emat",
		"{5A2C2C8CEFC09FA5}FrickenLaserBeams/Materials/Dust_Red_12.emat",
		"{F53B9ACD30F03A86}FrickenLaserBeams/Materials/Dust_Red_13.emat",
		"{698BB6A95946BB2A}FrickenLaserBeams/Materials/Dust_Red_14.emat",
		"{4AF566E50D31ACDB}FrickenLaserBeams/Materials/Dust_Red_15.emat"
	};
	static const ref array<ResourceName> DUST_GREEN = {
		"{F495FF1DE97ACB1E}FrickenLaserBeams/Materials/Dust_Green_00.emat",
		"{AB10540BA822BD91}FrickenLaserBeams/Materials/Dust_Green_01.emat",
		"{9B0E7EF3E44E436A}FrickenLaserBeams/Materials/Dust_Green_02.emat",
		"{BD4EE750510F3290}FrickenLaserBeams/Materials/Dust_Green_03.emat",
		"{B191FCC71D211C47}FrickenLaserBeams/Materials/Dust_Green_04.emat",
		"{BB7BC7EDB30115CF}FrickenLaserBeams/Materials/Dust_Green_05.emat",
		"{14E5E5D551C55D25}FrickenLaserBeams/Materials/Dust_Green_06.emat",
		"{1B46337F3CF7D6CA}FrickenLaserBeams/Materials/Dust_Green_07.emat",
		"{704DA7F045DAEBDE}FrickenLaserBeams/Materials/Dust_Green_08.emat",
		"{C8AD49F2567D25AA}FrickenLaserBeams/Materials/Dust_Green_09.emat",
		"{F584356E4AAD25A1}FrickenLaserBeams/Materials/Dust_Green_10.emat",
		"{9DE3ACE6B8AE1004}FrickenLaserBeams/Materials/Dust_Green_11.emat",
		"{43AAF7E27C7B7322}FrickenLaserBeams/Materials/Dust_Green_12.emat",
		"{89BBC2E213658925}FrickenLaserBeams/Materials/Dust_Green_13.emat",
		"{5F430C286A95FBC0}FrickenLaserBeams/Materials/Dust_Green_14.emat",
		"{C87A2F4D584EB2BD}FrickenLaserBeams/Materials/Dust_Green_15.emat"
	};

	protected static ref TraceParam s_Trace = new TraceParam();
	protected static ref array<float> s_aRows = {};
	protected static ref map<int, ref Resource> s_mGlow = new map<int, ref Resource>(); // shared; must outlive SetObject

	//------------------------------------------------------------------------------------------------
	//! colour: 0 = IR/white, 1 = red, 2 = green
	protected static array<ResourceName> Materials(int colour)
	{
		if (colour == 1)
			return MAT_RED;
		if (colour == 2)
			return MAT_GREEN;
		return MAT_IR;
	}

	protected static array<ResourceName> DustMaterials(int colour)
	{
		if (colour == 1)
			return DUST_RED;
		if (colour == 2)
			return DUST_GREEN;
		return DUST_IR;
	}

	//------------------------------------------------------------------------------------------------
	//! Levels a point of the beam (t metres along) is dimmer than at the laser, for a camera at (off, along):
	//! the light spreading out with distance, less what is gained by looking along the beam or into it
	protected static float Dimmer(float t, float off, float along, float fadeStart)
	{
		float far = t / fadeStart;
		float dist = Math.Max(Math.Sqrt(off * off + (along - t) * (along - t)), 0.001);
		float across = Math.Max(off / dist, 1 / VIEW_ALONG); // sine of the angle between the view and the beam
		float toward = Math.Max((along - t) / dist, 0);       // 1 = the beam comes straight at the camera
		return 2 * Math.Log2(1 + far * far) + 4 * Math.Log2(across) - 4 * Math.Log2(1 + VIEW_TOWARD * toward * toward);
	}

	//------------------------------------------------------------------------------------------------
	//! Haze: -1..1, how much thinner or thicker the air is at a point of the beam (t metres along) just now.
	//! step: metres to the neighbouring rows; waves too short for the rows to follow are left out
	protected static float Haze(float t, float step)
	{
		float n = 0;
		float len = HAZE_SHORT;
		for (int i = 0; i < HAZE_WAVES; i++)
		{
			float w = Math.Clamp(len / step * 0.5 - 1, 0, 1); // in full once a wave is four rows long
			if (w > 0)
			{
				// two waves against each other: it churns rather than slides
				float drift = s_fTime * HAZE_DRIFT / len;
				n += w * (Math.Sin(Math.PI2 * (t / len + drift) + i * 2.4) + Math.Sin(Math.PI2 * (t / (len * 1.37) - drift * 0.8) + i * 4.1));
			}
			len = len * 2.5;
		}
		return Math.Clamp(n * 0.2, -1, 1);
	}

	//------------------------------------------------------------------------------------------------
	//! The material whose texture starts just above this brightness level
	protected static int MaterialFor(float level)
	{
		return Math.ClampInt((level - V_EDGE * V_LEVELS - MAT_FIRST) / 4, 0, MAT_IR.Count() - 1);
	}

	//------------------------------------------------------------------------------------------------
	//! Texture row for a brightness level in that material
	protected static float RowFor(float level, int matIdx)
	{
		return Math.Clamp(V_EDGE + (level - MAT_FIRST - matIdx * 4) / V_LEVELS, V_EDGE, 1 - V_EDGE);
	}

	//------------------------------------------------------------------------------------------------
	//! Has the view of a strip changed enough to build it anew? off, along: the camera's distance from the beam's
	//! line, and how far along it. built: what the strip was last built for
	static bool NeedsBuild(array<float> built, int first, float off, float along, float end, float level, float pixel)
	{
		float near = Math.Max(off, Math.Max(-along, along - end)); // about the distance to the nearest point of the beam
		float moved = Math.AbsFloat(off - built[first]) + Math.AbsFloat(along - built[first + 1]);
		bool same = moved < Math.Max(near, 0.1) * 0.04 && Math.AbsFloat(end - built[first + 2]) < 0.02 + end * 0.002 && Math.AbsFloat(level - built[first + 3]) < 0.3 && Math.AbsFloat(pixel / built[first + 4] - 1) < 0.04;
		if (same && (near >= HAZE_FAR || s_fTime == built[first + 5]))
			return false; // near beams are built anew for the haze to move

		built[first] = off;
		built[first + 1] = along;
		built[first + 2] = end;
		built[first + 3] = level;
		built[first + 4] = pixel;
		built[first + 5] = s_fTime;
		return true;
	}

	//------------------------------------------------------------------------------------------------
	//! Strip along +Z in the XZ plane, for a camera at (0, off, along). level: brightness near the laser.
	//! spread, pixel: beam width per metre of beam, and per metre from the camera
	static Resource BuildStrip(int colour, float off, float along, float end, float range, float fadeStart, float level, float spread, float pixel, float start, float minWidth)
	{
		// rows: dense near the point nearest the camera, where the width changes fastest and the haze shows finest
		float nearest = Math.Clamp(along, start, end);
		float rowStep = Math.Max(off, 0.3) * 0.12;
		s_aRows.Clear();
		s_aRows.Insert(start);
		s_aRows.Insert(end);
		s_aRows.Insert(nearest);
		for (float d = rowStep; d < range; d = d * 1.3)
		{
			if (nearest + d < end)
				s_aRows.Insert(nearest + d);
			if (nearest - d > start)
				s_aRows.Insert(nearest - d);
		}
		for (int f = 0; f < 8; f++)
		{
			float tf = range * (1 - END_FADE * (1 - f / 8.0));
			if (tf < end)
				s_aRows.Insert(tf);
		}
		s_aRows.Sort();

		// the material sets the brightness of the brightest row, the texture takes it down from there
		float brightest = 1000;
		foreach (float tb : s_aRows)
		{
			brightest = Math.Min(brightest, Dimmer(tb, off, along, fadeStart));
		}
		float air = s_fHaze * Math.Clamp(2 - 2 * Math.Max(off, Math.Max(start - along, along - end)) / HAZE_FAR, 0, 1);
		int matIdx = MaterialFor(level + brightest - air * HAZE_BRIGHT);

		// specks: one brightness for the whole layer, set where the camera is nearest
		float dustLevel = level + Dimmer(nearest, off, along, fadeStart) + DUST_LEVELS - s_fDustBoost;
		int dustIdx = Math.ClampInt(Math.Round((dustLevel - MAT_FIRST) / 4), 0, MAT_IR.Count() - 1);
		bool dust = off < DUST_FAR && dustLevel < MAT_FIRST + MAT_IR.Count() * 4 && nearest < range * (1 - END_FADE * 0.5);

		vector verts[336];
		float uvs[672];
		int indices[2664];
		float dustU = Math.Mod(s_fTime * HAZE_FPS * 0.618, 1); // a new stretch of the speck texture every step: specks come and go
		float dustT = 0;
		float dustW = 0;
		vector dVerts[224]; // specks: rows of 2 verts
		float dUvs[448];
		int dIndices[1332];
		int row = 0;
		float last = -1000;
		foreach (float t : s_aRows)
		{
			if (t - last < 0.001 || row >= ROWS)
				continue;
			last = t;

			float dist = Math.Max(Math.Sqrt(off * off + (along - t) * (along - t)), 0.001);
			float width = Math.Max(minWidth + Math.Max(t, 0) * spread, dist * pixel) * WIDTH_SCALE;
			width = Math.Min(width, Math.Max(dist * pixel * MAX_WIDE, minWidth));

			// dimmer as the light spreads out (halves with every doubling of distance, easing in), brighter seen along the beam
			float dimmer = Dimmer(t, off, along, fadeStart);
			if (air > 0)
			{
				// thin air takes more away than thick air adds: stretches of the beam nearly drop out
				float thin = Haze(t, Math.Max(Math.AbsFloat(t - nearest) * 0.3, rowStep));
				if (thin > 0)
					dimmer += air * HAZE_DIM * thin;
				else
					dimmer += air * HAZE_BRIGHT * thin;
			}
			float v = RowFor(level + dimmer, matIdx);

			// then the bright middle slides to the texture's black edge: a tip that melts away
			float tail = Math.Clamp((t / range - 1 + END_FADE) / END_FADE, 0, 1);
			tail = tail * tail * (3 - 2 * tail);

			// running away from the camera it shrinks into one point: fade there, or it seems to stop dead
			float seen = 1;
			if (t > along)
				seen = Math.Min(off / (t - along) / (pixel * END_TAPER), 1);

			int k = row * 3;
			verts[k] = Vector(-width * 0.5, 0, t);
			verts[k + 1] = Vector(0, 0, t);
			verts[k + 2] = Vector(width * 0.5, 0, t);
			uvs[k * 2] = 0;
			uvs[k * 2 + 1] = v;
			uvs[k * 2 + 2] = 0.5 * (1 - tail) * seen;
			uvs[k * 2 + 3] = v;
			uvs[k * 2 + 4] = 0;
			uvs[k * 2 + 5] = v;

			// specks: a narrow layer down the middle, sized by the distance from the camera, not by the beam: a speck is
			// a pixel or two wherever it is. Along the beam the texture is stretched by how flat the camera looks along it,
			// so they stay round dots on screen (and do not blur away) even seen from the laser's end.
			float dustWide = dist * pixel * DUST_WIDE;
			float dustLong = dustWide * Math.Min(dist / Math.Max(off, 0.02), 50);
			if (row > 0)
				dustU += (t - dustT) / (DUST_LONG * 0.5 * (dustLong + dustW));
			dustT = t;
			dustW = dustLong;
			float du = dustU;
			float dw = 0;
			if (dust)
				dw = dustWide * 0.5 * Math.Clamp((DUST_FAR - dist) / (DUST_FAR * 0.6), 0, 1); // shrinking to nothing further off
			dVerts[row * 2] = Vector(-dw, 0, t);
			dVerts[row * 2 + 1] = Vector(dw, 0, t);
			dUvs[row * 4] = du;
			dUvs[row * 4 + 1] = 0;
			dUvs[row * 4 + 2] = du;
			dUvs[row * 4 + 3] = 1;
			row++;
		}

		int n = 0;
		for (int r = 0; r < row - 1; r++)
		{
			for (int c = 0; c < 2; c++)
			{
				int a1 = r * 3 + c;
				int a2 = a1 + 1;
				int b1 = a1 + 3;
				int b2 = a1 + 4;
				// both windings so it is visible from either side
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
		}

		int dn = 0;
		for (int dr = 0; dr < row - 1; dr++)
		{
			int e1 = dr * 2;
			dIndices[dn] = e1; dn++;
			dIndices[dn] = e1 + 1; dn++;
			dIndices[dn] = e1 + 2; dn++;
			dIndices[dn] = e1 + 1; dn++;
			dIndices[dn] = e1 + 3; dn++;
			dIndices[dn] = e1 + 2; dn++;
			dIndices[dn] = e1; dn++;
			dIndices[dn] = e1 + 2; dn++;
			dIndices[dn] = e1 + 1; dn++;
			dIndices[dn] = e1 + 1; dn++;
			dIndices[dn] = e1 + 2; dn++;
			dIndices[dn] = e1 + 3; dn++;
		}

		int numVerts[2] = {row * 3, row * 2};
		int numIndices[2] = {n, dn};
		string materials[2] = {Materials(colour)[matIdx], DustMaterials(colour)[dustIdx]};
		Resource res = MeshObject.Create(2, numVerts, numIndices, materials, 0);
		if (!res || !res.GetResource())
			return null;

		MeshObject mesh = res.GetResource().ToMeshObject();
		if (!mesh)
			return null;

		mesh.UpdateVerts(0, verts, uvs);
		mesh.UpdateIndices(0, indices);
		mesh.UpdateVerts(1, dVerts, dUvs);
		mesh.UpdateIndices(1, dIndices);
		return res;
	}

	//------------------------------------------------------------------------------------------------
	//! Glow, 1 m across on the XY plane, bulging up to 1 m along +Z in the middle, shared per brightness: three soft discs over each other, each wider and dimmer
	static Resource GlowMesh(int colour, float level)
	{
		int rounded = Math.Round(level);
		int key = colour * 1000 + rounded;
		Resource res = s_mGlow.Get(key);
		if (res)
			return res;

		// sizes as literals: constants multiplied inside { } come out wrong
		int numVerts[3] = {216, 216, 216};     // RINGS * SIDES
		int numIndices[3] = {2304, 2304, 2304}; // (RINGS - 1) * SIDES * 12
		string materials[3];
		for (int m = 0; m < 3; m++)
		{
			materials[m] = Materials(colour)[MaterialFor(rounded + m * GLOW_STEP)];
		}
		res = MeshObject.Create(3, numVerts, numIndices, materials, 0);
		if (!res || !res.GetResource() || !res.GetResource().ToMeshObject())
			return null;

		MeshObject mesh = res.GetResource().ToMeshObject();
		float radius = 0.5 * GLOW_CORE;
		for (int disc = 0; disc < 3; disc++)
		{
			float discLevel = rounded + disc * GLOW_STEP;
			float v = RowFor(discLevel, MaterialFor(discLevel));
			vector verts[216];
			float uvs[432];
			int indices[2304];
			int n = 0;
			for (int r = 0; r < RINGS; r++)
			{
				float reach = r / (RINGS - 1.0);
				float soft = Math.Pow(1 - reach * reach, 5); // close to a bell curve: the discs blend into one glow
				for (int s = 0; s < SIDES; s++)
				{
					float angle = s * Math.PI2 / SIDES;
					int k = r * SIDES + s;
					verts[k] = Vector(Math.Cos(angle) * reach * radius, Math.Sin(angle) * reach * radius, 1 - 2 * reach * radius);
					uvs[k * 2] = 0.0156 + 0.4844 * soft; // the texture's first column is the black one
					uvs[k * 2 + 1] = v;
					if (r == RINGS - 1)
						continue;

					int k2 = r * SIDES + (s + 1) % SIDES;
					indices[n] = k; n++;
					indices[n] = k2; n++;
					indices[n] = k + SIDES; n++;
					indices[n] = k2; n++;
					indices[n] = k2 + SIDES; n++;
					indices[n] = k + SIDES; n++;
					indices[n] = k; n++;
					indices[n] = k + SIDES; n++;
					indices[n] = k2; n++;
					indices[n] = k2; n++;
					indices[n] = k + SIDES; n++;
					indices[n] = k2 + SIDES; n++;
				}
			}
			mesh.UpdateVerts(disc, verts, uvs);
			mesh.UpdateIndices(disc, indices);
			radius = radius / Math.Sqrt(GLOW_CORE); // the last one is the full size
		}
		s_mGlow.Set(key, res);
		return res;
	}

	//------------------------------------------------------------------------------------------------
	//! 1 = the laser at pos, shining along dir, points right at the camera; 0.5 = 'half' degrees off ...
	static float PointedAt(vector pos, vector dir, vector camPos, float half)
	{
		vector toCam = (camPos - pos).Normalized();
		float off = Math.Acos(Math.Clamp(vector.Dot(toCam, dir), -1, 1)) * Math.RAD2DEG / half;
		return 1 / (1 + off * off);
	}

	//------------------------------------------------------------------------------------------------
	//! Mesh for one laser's glow as seen from here, null: not seen. size: metres across
	static Resource UpdateGlow(BaseWorld world, IRB_Beam beam, vector pos, vector dir, vector camPos, float zoom, out float size)
	{
		vector toCam = camPos - pos;
		float dist = toCam.Length();
		if (dist < 0.3)
			return null;

		// gone from behind, fading over the last few degrees
		float front = Math.Clamp(vector.Dot(toCam, dir) / dist * 4, 0, 1);
		if (beam.m_fGlowPower > 0)
			front = Math.Max(front, GLOW_BEHIND);
		if (front <= 0)
			return null;

		float away = dist / (GLOW_RANGE * Math.Pow(2, beam.m_fGlowPower / 8)); // 4 times the power: seen twice as far
		float strength = PointedAt(pos, dir, camPos, GLOW_AIM) / (1 + away * away);
		float wide = (GLOW_MIN * Math.Pow(2, beam.m_fGlowPower / 12) + GLOW_SIZE * Math.Sqrt(strength)) * zoom;

		size = wide * dist;

		// a wide glow would stick out from behind cover: none when the laser itself is hidden
		if (wide > 0.05)
		{
			s_Trace.Start = camPos;
			s_Trace.End = pos + toCam * (Math.Min(beam.m_fGlowSight, dist * 0.5) / dist);
			s_Trace.Flags = TraceFlags.WORLD | TraceFlags.ENTS;
			s_Trace.TargetLayers = EPhysicsLayerDefs.ViewGeometry | EPhysicsLayerDefs.Terrain; // what blocks sight: glass doesn't
			s_Trace.Exclude = SCR_PlayerController.GetLocalControlledEntity();
			if (s_Trace.Exclude)
				s_Trace.Exclude = s_Trace.Exclude.GetRootParent(); // the vehicle we sit in
			if (world.TraceMove(s_Trace, null) < 0.999)
				return null;
		}

		float level = Math.Min(GLOW_LEVEL - 4 * Math.Log2(Math.Max(strength, 0.00001)), GLOW_DIMMEST - beam.m_fGlowPower / 3);
		return GlowMesh(beam.m_iColour, level + beam.m_fGlowDimmer + (1 - front) * 16);
	}
}

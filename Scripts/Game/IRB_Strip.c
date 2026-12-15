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
class IRB_Strip
{
	// ---------------- TUNING ----------------
	// brightness levels: 0 = brightest, +4 = half as bright
	static const float BEAM_BRIGHTER = 2;     // beams are drawn this many levels brighter than IRB_LaserBeams.LEVEL_*
	static const float WIDTH_SCALE   = 6;     // strip width / beam width: room for the soft edge on both sides
	static const float MAX_WIDE      = 42;    // widest the strip may look, in IRB_LaserBeams.BEAM_PIXEL: no sheet of light when a beam passes your head
	static const float END_FADE      = 0.8;   // last part of the rated range over which the beam dies out completely
	static const float END_TAPER     = 12;    // likewise, the beam fades over this last bit before the point it runs off to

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
	// ----------------------------------------

	static const int STRIP = 0; // parts per laser
	static const int GLOW  = 1;
	static const int PARTS = 2;

	static const int ROWS = 48; // strip: rows of 3 verts
	static const float V_EDGE    = 0.04; // stay off the texture's top and bottom edge
	static const float V_LEVELS  = 18.2; // levels from the texture's top row to its bottom row
	static const int MAT_FIRST   = 8;    // level of the first material; each next one is 4 dimmer
	static const int RINGS       = 9;    // each disc of the glow
	static const int SIDES       = 24;
	static const int BUILT_SIZE  = 5;    // floats per laser in 'built'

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
		if (moved < Math.Max(near, 0.1) * 0.04 && Math.AbsFloat(end - built[first + 2]) < 0.02 + end * 0.002 && Math.AbsFloat(level - built[first + 3]) < 0.3 && Math.AbsFloat(pixel / built[first + 4] - 1) < 0.04)
			return false;

		built[first] = off;
		built[first + 1] = along;
		built[first + 2] = end;
		built[first + 3] = level;
		built[first + 4] = pixel;
		return true;
	}

	//------------------------------------------------------------------------------------------------
	//! Strip along +Z in the XZ plane, for a camera at (0, off, along). level: brightness near the laser.
	//! spread, pixel: beam width per metre of beam, and per metre from the camera
	static Resource BuildStrip(int colour, float off, float along, float end, float range, float fadeStart, float level, float spread, float pixel, float start, float minWidth)
	{
		// rows: dense near the point nearest the camera, where the width changes fastest
		float nearest = Math.Clamp(along, start, end);
		s_aRows.Clear();
		s_aRows.Insert(start);
		s_aRows.Insert(end);
		s_aRows.Insert(nearest);
		for (float d = Math.Max(off, 0.05) * 0.5; d < range; d = d * 1.9)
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

		// the material sets the brightness at the laser, the texture takes it down from there
		int matIdx = MaterialFor(level);

		vector verts[144];
		float uvs[288];
		int indices[1128];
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

			// dimmer as the light spreads out: halves with every doubling of distance, easing in
			float far = t / fadeStart;
			float v = RowFor(level + 2 * Math.Log2(1 + far * far), matIdx);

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

		int numVerts[1] = {row * 3};
		int numIndices[1] = {n};
		string materials[1] = {Materials(colour)[matIdx]};
		Resource res = MeshObject.Create(1, numVerts, numIndices, materials, 0);
		if (!res || !res.GetResource())
			return null;

		MeshObject mesh = res.GetResource().ToMeshObject();
		if (!mesh)
			return null;

		mesh.UpdateVerts(0, verts, uvs);
		mesh.UpdateIndices(0, indices);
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

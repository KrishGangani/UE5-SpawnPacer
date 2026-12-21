"""Build the Showcase map /Game/Showcase/Maps/Showcase: "Smugglers' Cove", a beach between two headlands at sunset, a ship
at anchor, and waves of cargo (crates, barrels, chests, lanterns) that SpawnPacer brings onto the sand. Every piece of
cargo is one of the benchmark's own wave actors (ASPCrate, ASPGrunt, ASPBoss), placed by ASPShowcaseDirector, which gives
its mesh components props to show. Media only: the benchmark map is never opened or changed here.

Runs inside the editor (UE 5.8.4 Python) through the queue, after ue_import_assets.py:
    Tools/showcase/ue_python.bat Tools/showcase/ue_build_scene.py
The map and every material are rebuilt from scratch on each run, so the scene is reproducible from this file alone.

Units are centimetres. The sea is +X and the water line runs along Y at X = 0. The sand is one plane that rises 3 degrees
towards -X; the director is tilted the same way, so the cargo stands on it. Cliffs close the beach at the back and on
both sides; the pier runs out from the middle of the beach, and the cargo spreads from its foot.
"""
import math

import unreal

ART = "/Game/Showcase/Art"
MAT = "/Game/Showcase/Materials"
MAP = "/Game/Showcase/Maps/Showcase"
MEL = unreal.MaterialEditingLibrary
assets = unreal.EditorAssetLibrary
actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)

SLOPE_DEG = 3.0
SLOPE = math.tan(math.radians(SLOPE_DEG))
BARRELS = {"barrel_a": "Plane_018", "barrel_b": "Plane_025"}   # the two whole barrels of wooden_barrels_01 (import report)


def log(msg):
    unreal.log("SHOWCASE_SCENE " + msg)


def ground_z(x):
    """Height of the sand at X (the plane goes on under the water)."""
    return -x * SLOPE


def mesh(asset_id):
    if asset_id in BARRELS:
        return unreal.load_asset(f"{ART}/wooden_barrels_01/wooden_barrels_01_2k/StaticMeshes/{BARRELS[asset_id]}")
    return unreal.load_asset(f"{ART}/{asset_id}/{asset_id}_2k/StaticMeshes/{asset_id}_2k")


def tex(path):
    return unreal.load_asset(f"{ART}/{path}")


# --- Materials ------------------------------------------------------------------------------------------------------------------
def new_material(name):
    path = f"{MAT}/{name}"
    if assets.does_asset_exist(path):
        assets.delete_asset(path)
    return unreal.AssetToolsHelpers.get_asset_tools().create_asset(name, MAT, unreal.Material, unreal.MaterialFactoryNew())


def expr(mat, cls, x, y, **props):
    e = MEL.create_material_expression(mat, cls, x, y)
    for k, v in props.items():
        e.set_editor_property(k, v)
    return e


def scalar(mat, name, value, x, y):
    return expr(mat, unreal.MaterialExpressionScalarParameter, x, y, parameter_name=name, default_value=value)


def vector(mat, name, rgb, x, y):
    return expr(mat, unreal.MaterialExpressionVectorParameter, x, y, parameter_name=name,
                default_value=unreal.LinearColor(rgb[0], rgb[1], rgb[2], 1.0))


def custom_input(name):
    """A Custom node input (the struct has no keyword constructor in Python, so its field is set by name)."""
    ci = unreal.CustomInput()
    ci.set_editor_property("input_name", name)
    return ci


def link(a, b, b_input, a_output=""):
    if not MEL.connect_material_expressions(a, a_output, b, b_input):
        raise RuntimeError(f"connect failed: {a.get_name()}.{a_output} -> {b.get_name()}.{b_input}")


def to_prop(a, prop, a_output=""):
    if not MEL.connect_material_property(a, a_output, prop):
        raise RuntimeError(f"property connect failed: {a.get_name()} -> {prop}")


def world_uv(mat, tile_cm, x, y, speed=None):
    """World XY / tile size, optionally panned: UVs that don't depend on a mesh's own UVs (large planes, no stretching)."""
    wp = expr(mat, unreal.MaterialExpressionWorldPosition, x, y)
    xy = expr(mat, unreal.MaterialExpressionComponentMask, x + 150, y, r=True, g=True, b=False, a=False)
    link(wp, xy, "")
    div = expr(mat, unreal.MaterialExpressionDivide, x + 300, y, const_b=tile_cm)
    link(xy, div, "A")
    if speed is None:
        return div
    pan = expr(mat, unreal.MaterialExpressionPanner, x + 450, y, speed_x=speed[0], speed_y=speed[1])
    link(div, pan, "Coordinate")
    return pan


def texture_sample(mat, texture, uv, x, y, normal=False):
    t = expr(mat, unreal.MaterialExpressionTextureSample, x, y, texture=texture)
    if normal:
        t.set_editor_property("sampler_type", unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL)
    elif not texture.get_editor_property("srgb"):
        t.set_editor_property("sampler_type", unreal.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR)
    link(uv, t, "UVs")
    return t


def finish(mat):
    MEL.layout_material_expressions(mat)
    MEL.recompile_material(mat)
    assets.save_loaded_asset(mat)
    return mat


def make_sky():
    """Unlit sky dome: the HDRI cube map seen along the view direction, rotated by Yaw so the sun sits over the sea."""
    m = new_material("M_SC_Sky")
    m.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
    m.set_editor_property("two_sided", True)
    m.set_editor_property("is_sky", True)
    cam = expr(m, unreal.MaterialExpressionCameraVectorWS, -900, 0)
    yaw = scalar(m, "YawDegrees", SKY_YAW, -900, 150)
    rot = expr(m, unreal.MaterialExpressionCustom, -600, 0, output_type=unreal.CustomMaterialOutputType.CMOT_FLOAT3,
               code="float s = sin(radians(Yaw)); float c = cos(radians(Yaw)); float3 d = -Dir;\n"
                    "return float3(c * d.x - s * d.y, s * d.x + c * d.y, d.z);",
               inputs=[custom_input("Dir"), custom_input("Yaw")])
    link(cam, rot, "Dir")
    link(yaw, rot, "Yaw")
    cube = expr(m, unreal.MaterialExpressionTextureSampleParameterCube, -300, 0, parameter_name="Sky", texture=tex(HDRI))
    link(rot, cube, "UVs")
    gain = scalar(m, "Intensity", SKY_INTENSITY, -300, 250)
    mul = expr(m, unreal.MaterialExpressionMultiply, 0, 0)
    link(cube, mul, "A", "RGB")
    link(gain, mul, "B")
    to_prop(mul, unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    return finish(m)


def make_water():
    """Calm opaque sea: dark base, water's 2% reflectance, two panned ripple normals that flatten with distance."""
    m = new_material("M_SC_Water")
    n_tex = tex("generated/T_WaterRipples_N")
    a = texture_sample(m, n_tex, world_uv(m, 1800.0, -1500, -300, (0.006, 0.002)), -800, -300, normal=True)
    b = texture_sample(m, n_tex, world_uv(m, 5600.0, -1500, 100, (-0.002, 0.003)), -800, 100, normal=True)
    depth = expr(m, unreal.MaterialExpressionPixelDepth, -800, 400)
    strength = scalar(m, "RippleStrength", 0.11, -800, 500)
    blend = expr(m, unreal.MaterialExpressionCustom, -450, 0, output_type=unreal.CustomMaterialOutputType.CMOT_FLOAT3,
                 code="float s = S * lerp(1.0, 0.3, saturate(D / 30000.0));\n"
                      "float3 n = float3(A.xy + B.xy, A.z * B.z); n.xy *= s; return normalize(n);",
                 inputs=[custom_input("A"), custom_input("B"),
                         custom_input("D"), custom_input("S")])
    link(a, blend, "A", "RGB")
    link(b, blend, "B", "RGB")
    link(depth, blend, "D")
    link(strength, blend, "S")
    to_prop(blend, unreal.MaterialProperty.MP_NORMAL)
    to_prop(vector(m, "Color", (0.010, 0.022, 0.028), -450, -400), unreal.MaterialProperty.MP_BASE_COLOR)
    to_prop(scalar(m, "Specular", 0.25, -450, -250), unreal.MaterialProperty.MP_SPECULAR)
    to_prop(scalar(m, "Roughness", 0.07, -450, -150), unreal.MaterialProperty.MP_ROUGHNESS)
    return finish(m)


def make_sand():
    """The beach: Poly Haven's 15 m aerial sand scan on world UVs, a second larger copy mixed in so the repeat doesn't show,
    and a wet band just above the water line (darker and smoother, so it mirrors the sky)."""
    m = new_material("M_SC_Sand")
    uv_a = world_uv(m, 1500.0, -1800, -400)
    uv_b = world_uv(m, 5300.0, -1800, 0)
    col_a = texture_sample(m, tex("coast_sand_01/coast_sand_01_diff_4k"), uv_a, -1100, -500)
    col_b = texture_sample(m, tex("coast_sand_01/coast_sand_01_diff_4k"), uv_b, -1100, -250)
    nrm = texture_sample(m, tex("coast_sand_01/coast_sand_01_nor_gl_4k"), uv_a, -1100, 0, normal=True)
    rgh = texture_sample(m, tex("coast_sand_01/coast_sand_01_rough_4k"), uv_a, -1100, 250)
    wp = expr(m, unreal.MaterialExpressionWorldPosition, -1100, 500)
    wet_top = scalar(m, "WetTopCm", 22.0, -1100, 650)
    shade = expr(m, unreal.MaterialExpressionCustom, -600, -300, output_type=unreal.CustomMaterialOutputType.CMOT_FLOAT3,
                 code="float wet = saturate(1.0 - P.z / Top); wet = wet * wet * (3.0 - 2.0 * wet);\n"
                      "float3 c = lerp(A, B, 0.5) * Tint;\n"
                      "return c * lerp(1.0, 0.45, wet);",
                 inputs=[custom_input("A"), custom_input("B"), custom_input("P"), custom_input("Top"), custom_input("Tint")])
    link(col_a, shade, "A", "RGB")
    link(col_b, shade, "B", "RGB")
    link(wp, shade, "P")
    link(wet_top, shade, "Top")
    link(vector(m, "Tint", (1.0, 0.93, 0.82), -1100, 800), shade, "Tint")
    to_prop(shade, unreal.MaterialProperty.MP_BASE_COLOR)
    rough = expr(m, unreal.MaterialExpressionCustom, -600, 200, output_type=unreal.CustomMaterialOutputType.CMOT_FLOAT1,
                 code="float wet = saturate(1.0 - P.z / Top); wet = wet * wet * (3.0 - 2.0 * wet);\n"
                      "return lerp(max(R, 0.75), 0.16, wet);",
                 inputs=[custom_input("R"), custom_input("P"), custom_input("Top")])
    link(rgh, rough, "R", "R")
    link(wp, rough, "P")
    link(wet_top, rough, "Top")
    to_prop(rough, unreal.MaterialProperty.MP_ROUGHNESS)
    to_prop(nrm, unreal.MaterialProperty.MP_NORMAL, "RGB")
    return finish(m)


def make_glow(name, color, strength, base=(0.9, 0.7, 0.45)):
    """Opaque glowing glass: opaque, so the glow shows up in reflections and in Lumen's screen traces."""
    m = new_material(name)
    to_prop(vector(m, "Base", base, -500, -200), unreal.MaterialProperty.MP_BASE_COLOR)
    to_prop(scalar(m, "Roughness", 0.35, -500, -50), unreal.MaterialProperty.MP_ROUGHNESS)
    glow = vector(m, "GlowColor", color, -700, 100)
    gain = scalar(m, "GlowStrength", strength, -700, 250)
    mul = expr(m, unreal.MaterialExpressionMultiply, -400, 150)
    link(glow, mul, "A")
    link(gain, mul, "B")
    to_prop(mul, unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    MEL.set_base_material_usage(m, unreal.MaterialUsage.MATUSAGE_NANITE, True)   # spawned at run time on a Nanite mesh
    return finish(m)


# --- Actors -------------------------------------------------------------------------------------------------------------------
def spawn(cls, loc, rot=(0.0, 0.0, 0.0), label=None, folder=None):
    a = actors.spawn_actor_from_class(cls, unreal.Vector(*loc), unreal.Rotator(roll=rot[0], pitch=rot[1], yaw=rot[2]))
    if label:
        a.set_actor_label(label)
    if folder:
        a.set_folder_path(folder)
    return a


def place(static_mesh, loc, yaw=0.0, scale=1.0, label=None, folder="Dressing", materials=None, shadows=True, pitch=0.0, roll=0.0):
    a = spawn(unreal.StaticMeshActor, loc, (roll, pitch, yaw), label, folder)
    c = a.static_mesh_component
    c.set_mobility(unreal.ComponentMobility.STATIC)
    c.set_static_mesh(static_mesh)
    c.set_world_scale3d(unreal.Vector(scale, scale, scale) if not isinstance(scale, tuple) else unreal.Vector(*scale))
    c.set_collision_enabled(unreal.CollisionEnabled.NO_COLLISION)
    c.set_editor_property("cast_shadow", shadows)
    for i, mat in (materials or {}).items():
        c.set_material(i, mat)
    return a


def place_centred(asset_id, centre_xy, base_z, yaw=0.0, scale=1.0, folder="Dressing", pitch=0.0, materials=None):
    """Places a mesh by the centre of its bounds (XY) and its lowest point (Z), so a scan's arbitrary pivot doesn't matter."""
    m = mesh(asset_id)
    box = m.get_bounding_box()
    cx, cy = 0.5 * (box.min.x + box.max.x) * scale, 0.5 * (box.min.y + box.max.y) * scale
    r = math.radians(yaw)
    loc = (centre_xy[0] - (cx * math.cos(r) - cy * math.sin(r)), centre_xy[1] - (cx * math.sin(r) + cy * math.cos(r)),
           base_z - box.min.z * scale)
    return place(m, loc, yaw, scale, folder=folder, pitch=pitch, materials=materials)


# --- The cargo: how the benchmark's classes are dressed ---------------------------------------------------------------------
def height(asset_id):
    return mesh(asset_id).get_bounding_box().max.z


def part(asset_id, loc=(0.0, 0.0, 0.0), yaw=0.0, glow=None, pitch=0.0, roll=0.0):
    p = unreal.SPShowcasePart()
    p.set_editor_property("mesh", mesh(asset_id))
    p.set_editor_property("transform", unreal.Transform(location=unreal.Vector(*loc), rotation=unreal.Rotator(roll=roll, pitch=pitch, yaw=yaw),
                                                        scale=unreal.Vector(1.0, 1.0, 1.0)))
    if asset_id == "wooden_lantern_01" and glow:
        p.set_editor_property("materials", [None, glow])   # slot 1 is the glass (import report)
    return p


def look(cls, parts, radius, weight):
    l = unreal.SPShowcaseLook()
    l.set_editor_property("actor_class", cls)
    l.set_editor_property("parts", parts)
    l.set_editor_property("radius", radius)
    l.set_editor_property("weight", weight)
    return l


def cargo_looks(glow):
    """Parts[0] dresses the actor's root (at the spawn point, on the sand); the others are placed relative to it.
    crate_02 is 53 x 117 x 46 cm (long in Y), crate_01 83 x 41 x 35 (long in X), a barrel 74 across and 92 tall."""
    lantern, crate1, crate2, chest = "wooden_lantern_01", "wooden_crate_01", "wooden_crate_02", "treasure_chest"
    bucket1, bucket2, ba, bb = "wooden_bucket_01", "wooden_bucket_02", "barrel_a", "barrel_b"
    h1, h2, hb, hc = height(crate1), height(crate2), height(ba), height(chest)
    crate, grunt, boss = unreal.SPCrate, unreal.SPGrunt, unreal.SPBoss
    looks = [
        # ASPCrate: 3 mesh components.
        look(crate, [part(crate2), part(crate1, (0, 4, h2), 96.0), part(lantern, (3, -18, h2 + h1), 20.0, glow)], 92.0, 16.0),
        look(crate, [part(crate1), part(bucket1, (-8, 62, 0), 40.0), part(lantern, (52, -44, 0), 70.0, glow)], 88.0, 16.0),
        look(crate, [part(ba), part(crate1, (10, 74, 0), 25.0), part(bucket2, (-72, -14, 0), 10.0)], 108.0, 14.0),
        look(crate, [part(crate2), part(crate2, (4, 6, h2), 9.0), part(bucket1, (0, 30, 2 * h2), 120.0)], 88.0, 14.0),
        # ASPGrunt: 6 mesh components.
        look(grunt, [part(ba), part(bb, (78, 8, 0), 50.0), part(ba, (34, 72, 0), 200.0), part(crate1, (-82, 18, 0), 100.0),
                     part(lantern, (-82, 24, h1), 15.0, glow), part(bucket1, (-22, -70, 0), 80.0)], 148.0, 12.0),
        look(grunt, [part(crate2), part(crate2, (58, 3, 0), 3.0), part(crate2, (29, -4, h2), 174.0), part(lantern, (30, 26, 2 * h2), 35.0, glow),
                     part(bb, (-76, -20, 0), 130.0), part(bucket2, (20, 108, 0), 0.0)], 148.0, 12.0),
        look(grunt, [part(chest), part(ba, (-92, 6, 0), 20.0), part(bb, (92, -8, 0), 250.0), part(crate1, (0, 62, 0), 6.0),
                     part(lantern, (-20, 60, h1), 0.0, glow), part(bucket1, (36, -58, 0), 0.0)], 152.0, 10.0),
    ]

    # ASPBoss: 24 mesh components, a cargo stack built from the ground up (the parts register one per job, in this order).
    parts = [part(crate2)]                                             # root: the middle of the bottom row
    for gx, gy in ((-1, 0), (1, 0), (-1, 1), (0, 1), (1, 1)):          # bottom layer: 3 x 2 crates
        parts.append(part(crate2, (gx * 57, gy * 121, 0), 2.0 * gx - 3.0 * gy))
    for gx, gy in ((-0.5, 0), (0.5, 0), (-0.5, 1), (0.5, 1)):          # second layer: 2 x 2
        parts.append(part(crate2, (gx * 58, gy * 119 + 2, h2), 4.0 * gx))
    parts.append(part(crate1, (0, 30, 2 * h2), 92.0))                  # third layer
    parts.append(part(crate1, (2, 92, 2 * h2), 86.0))
    parts.append(part(chest, (0, 60, 2 * h2 + h1), 90.0))              # the prize on top
    for x, y, yaw, which in ((-125, -20, 0, ba), (-128, 62, 70, bb), (-122, 144, 140, ba), (128, 10, 30, bb), (126, 96, 200, ba),
                             (20, -105, 110, bb)):                     # barrels round the stack
        parts.append(part(which, (x, y, 0), yaw))
    parts.append(part(lantern, (-57, -40, h2), 0.0, glow))             # lanterns on the free corners of the bottom layer
    parts.append(part(lantern, (57, 160, h2), 90.0, glow))
    parts.append(part(lantern, (-125, -20, hb), 45.0, glow))           # and on two barrels
    parts.append(part(lantern, (126, 96, hb), 10.0, glow))
    parts.append(part(bucket2, (95, -92, 0), 0.0))
    if len(parts) != 24:
        raise RuntimeError(f"boss look has {len(parts)} parts, the class has 24 mesh components")
    looks.append(look(boss, parts, 250.0, 1.6))
    return looks


def build_map(mats):
    les = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
    if assets.does_asset_exist(MAP):
        assets.delete_asset(MAP)
    if not les.new_level(MAP):
        raise RuntimeError("new_level failed")

    # Sky, light and atmosphere --------------------------------------------------------------------------------------------
    sky = place(unreal.load_asset("/Engine/BasicShapes/Sphere"), (0, 0, 0), scale=200000.0, label="SkyDome", folder="Lighting",
                materials={0: mats["sky"]}, shadows=False)
    sky.static_mesh_component.set_mobility(unreal.ComponentMobility.MOVABLE)

    skylight = spawn(unreal.SkyLight, (0, 0, 2000), label="SkyLight", folder="Lighting")
    slc = skylight.light_component
    slc.set_mobility(unreal.ComponentMobility.MOVABLE)
    # Real-time capture of the sky dome (an is_sky material), so ambient light and the reflections that miss the screen see
    # exactly the sky the camera sees.
    slc.set_editor_property("source_type", unreal.SkyLightSourceType.SLS_CAPTURED_SCENE)
    slc.set_editor_property("real_time_capture", True)
    slc.set_editor_property("intensity", SKYLIGHT_INTENSITY)

    # The sun: the light travels from SUN_AZIMUTH (where the HDRI's sun is) towards the beach, a little downwards.
    sun = spawn(unreal.DirectionalLight, (0, 0, 3000), (0.0, -SUN_ELEVATION, SUN_AZIMUTH + 180.0), label="SunLight", folder="Lighting")
    sc = sun.light_component
    sc.set_mobility(unreal.ComponentMobility.MOVABLE)
    sc.set_editor_property("intensity", SUN_LUX)
    sc.set_editor_property("light_color", unreal.Color(r=SUN_COLOR[0], g=SUN_COLOR[1], b=SUN_COLOR[2], a=255))
    sc.set_editor_property("light_source_angle", 1.2)
    sc.set_editor_property("volumetric_scattering_intensity", 1.6)

    fog = spawn(unreal.ExponentialHeightFog, (0, 0, 0), label="HeightFog", folder="Lighting")
    fc = fog.component
    fc.set_editor_property("fog_density", FOG_DENSITY)
    fc.set_editor_property("fog_height_falloff", 0.05)
    fc.set_editor_property("start_distance", 1500.0)
    # No fog beyond 30 km: the sky dome (100 km away) keeps the HDRI's own clouds and sun instead of the fog's blurred copy.
    fc.set_editor_property("fog_cutoff_distance", 3000000.0)
    # The fog takes its colour from the same HDRI as the sky, so the horizon haze matches the sky behind it.
    fc.set_editor_property("inscattering_color_cubemap", tex(HDRI))
    fc.set_editor_property("inscattering_color_cubemap_angle", SKY_YAW)
    fc.set_editor_property("inscattering_texture_tint", unreal.LinearColor(SKY_INTENSITY, SKY_INTENSITY, SKY_INTENSITY, 1.0))
    fc.set_editor_property("enable_volumetric_fog", True)
    fc.set_editor_property("volumetric_fog_scattering_distribution", 0.7)
    fc.set_editor_property("volumetric_fog_extinction_scale", 0.6)

    ppv = spawn(unreal.PostProcessVolume, (0, 0, 0), label="PostProcess", folder="Lighting")
    ppv.set_editor_property("unbound", True)
    s = ppv.settings
    for prop, value in POST.items():
        s.set_editor_property("override_" + prop, True)
        s.set_editor_property(prop, value)
    ppv.set_editor_property("settings", s)

    # Sea and sand ---------------------------------------------------------------------------------------------------------
    plane = unreal.load_asset("/Engine/BasicShapes/Plane")
    place(plane, (0, 0, 0), scale=(60000.0, 60000.0, 1.0), label="Water", folder="Terrain", materials={0: mats["water"]}, shadows=False)
    place(plane, (0, 0, 0), scale=(700.0, 700.0, 1.0), label="Sand", folder="Terrain", materials={0: mats["sand"]}, shadows=False,
          pitch=-SLOPE_DEG)

    # Cliffs, rocks, pier, ships, props (Poly Haven) -----------------------------------------------------------------------
    for folder, items in SCENE.items():
        for asset_id, centre, base, yaw, scale in items:
            place_centred(asset_id, centre, base, yaw, scale, folder=folder)
    for asset_id, loc, yaw, scale in SHIPS:
        place(mesh(asset_id), loc, yaw, scale, folder="Ships")
    for centre, yaw in LANTERNS:
        place_centred("wooden_lantern_01", centre[:2], centre[2], yaw, 1.0, folder="Props", materials={1: mats["lantern_glass"]})

    # The cargo ------------------------------------------------------------------------------------------------------------
    d = DIRECTOR
    sp = spawn(unreal.SPShowcaseDirector, (d["x"], 0.0, ground_z(d["x"])), (0.0, -SLOPE_DEG, 0.0), label="CargoDirector", folder="Cargo")
    sp.set_editor_property("looks", cargo_looks(mats["lantern_glass"]))
    sp.set_editor_property("wave_size", d["wave_size"])
    sp.set_editor_property("area_half_size", unreal.Vector2D(*d["half_size"]))
    sp.set_editor_property("landing_point", unreal.Vector2D(*d["landing"]))
    sp.set_editor_property("keep_outs", [unreal.Vector(x - d["x"], y, r) for x, y, r in KEEP_OUTS])
    sp.set_editor_property("seed", d["seed"])

    # The default pawn spawns at the PlayerStart; keep it (and its shadow-casting sphere) far below the water, out of every shot.
    spawn(unreal.PlayerStart, (-150000, 0, -20000), label="PlayerStart_OutOfView", folder="Gameplay")

    if not les.save_current_level():
        raise RuntimeError("save_current_level failed")
    log(f"map saved: {MAP}")


# --- Scene data (tuned by looking at preview renders) -----------------------------------------------------------------------
HDRI = "belfast_sunset_puresky/belfast_sunset_puresky_8k"
# Yaw of the HDRI on the sky dome and in the fog's inscattering cube map, chosen from panorama renders so that the HDRI's
# sun stands at SUN_AZIMUTH (degrees from +X towards +Y); the directional light shines from the same place.
SKY_YAW = -46.0
SKY_INTENSITY = 1.0
SKYLIGHT_INTENSITY = 1.0
SUN_AZIMUTH = -8.0
SUN_ELEVATION = 7.0
SUN_LUX = 10.0
SUN_COLOR = (255, 168, 96)
FOG_DENSITY = 0.006
POST = {
    "dynamic_global_illumination_method": unreal.DynamicGlobalIlluminationMethod.LUMEN,
    "reflection_method": unreal.ReflectionMethod.LUMEN,
    "auto_exposure_method": unreal.AutoExposureMethod.AEM_MANUAL,
    "auto_exposure_apply_physical_camera_exposure": False,
    "auto_exposure_bias": -1.0,
    "bloom_intensity": 0.8,
    "bloom_threshold": -1.0,
    "vignette_intensity": 0.35,
    "film_grain_intensity": 0.08,
    "scene_fringe_intensity": 0.15,
    "lumen_final_gather_quality": 2.0,
    "lumen_reflection_quality": 2.0,
}
LANTERN_GLOW = ((1.0, 0.42, 0.12), 380.0)
SCENE = {
    # folder: [(asset id, bounds centre (x, y), lowest point z, yaw, scale)]
    "Cliffs": [
        ("coastal_cliff_04", (-6900, 0), 120, 90.0, 2.2),
        ("coastal_cliff_01", (2500, 8200), -150, 0.0, 2.2),
        ("coastal_cliff_01", (2500, -8200), -150, 180.0, 2.2),
        ("coastal_cliff_02", (-5200, 6900), 100, 45.0, 2.0),
        ("coastal_cliff_02", (-5200, -6900), 100, -45.0, 2.0),
    ],
    "Rocks": [
        ("coast_land_rocks_02", (150, 3600), -30, 20.0, 1.0),
        ("coast_land_rocks_03", (100, -4100), -30, 100.0, 1.0),
        ("coast_land_rocks_04", (-200, 7000), -5, 0.0, 1.0),
        ("coast_land_rocks_04", (-100, -7300), -5, 140.0, 1.0),
        ("coast_rocks_05", (-4400, 2600), ground_z(-4400) - 25, 40.0, 1.0),
        ("coast_rocks_05", (-4300, -3900), ground_z(-4300) - 25, 200.0, 1.2),
        ("sand_rocks_small_01", (-4100, -600), ground_z(-4100) - 8, 0.0, 1.0),
        ("sand_rocks_small_01", (250, 900), -12, 70.0, 1.0),
    ],
    "Pier": [
        ("modular_wooden_pier", (700, 0), -100, 90.0, 1.0),
        ("modular_wooden_pier", (2600, 0), -100, 90.0, 1.0),
    ],
    "Props": [
        ("cannon_01", (-3900, -2300), ground_z(-3900), 170.0, 1.0),
        ("treasure_chest", (-3850, -2050), ground_z(-3850), 200.0, 1.0),
    ],
}
SHIPS = [
    # asset id, pivot location, yaw, scale (the ships' own origin is at their water line)
    ("dutch_ship_large_01", (6200, 1800, 0), 100.0, 1.0),
    ("dutch_ship_medium", (12500, -4200, 0), 60.0, 1.0),
]
LANTERNS = [((-3800, -2050, ground_z(-3800)), 30.0)]
DIRECTOR = dict(x=-2000.0, half_size=(1650.0, 6200.0), landing=(1650.0, 0.0), wave_size=400, seed=2)
# World (x, y, radius): no cargo inside these circles (the pier's foot; the rest of the dressing stands outside the area).
KEEP_OUTS = [(-350.0, 0.0, 300.0)]


def enable_nanite_on_imported_materials():
    """Interchange's glTF material instances don't carry the Nanite usage flag; without it a cooked or -game run draws the
    default material on every Nanite mesh ("missing usage flag Nanite"). An instance-level usage override fixes that."""
    for path in assets.list_assets(ART, recursive=True, include_folder=False):
        mi = unreal.load_asset(path)
        if isinstance(mi, unreal.MaterialInstanceConstant) and not MEL.has_material_usage(mi, unreal.MaterialUsage.MATUSAGE_NANITE):
            MEL.set_material_usage_override(mi, unreal.MaterialUsage.MATUSAGE_NANITE, True, True)
            assets.save_loaded_asset(mi)
            log("nanite usage: " + path)


def main():
    unreal.AssetRegistryHelpers.get_asset_registry().scan_paths_synchronous(["/Game"], True)
    enable_nanite_on_imported_materials()
    mats = {
        "sky": make_sky(),
        "water": make_water(),
        "sand": make_sand(),
        "lantern_glass": make_glow("M_SC_LanternGlass", LANTERN_GLOW[0], LANTERN_GLOW[1]),
    }
    # The lantern's imported glass is translucent, which a Nanite mesh cannot draw (the engine warns every time the mesh
    # is put on a component). The mesh itself gets the glowing glass, so a lantern is right from the frame it is spawned
    # in; the looks still name the material, in case a look ever wants another glow.
    lantern = mesh("wooden_lantern_01")
    lantern.set_material(1, mats["lantern_glass"])
    assets.save_loaded_asset(lantern)
    build_map(mats)


main()

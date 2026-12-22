import unreal, math, os

MAP_PATH = '/Game/Customization/Maps/Lvl_FittingRoom'
MAT_PATH = '/Game/Customization/Materials'
at = unreal.AssetToolsHelpers.get_asset_tools()
mel = unreal.MaterialEditingLibrary
ell = unreal.EditorLevelLibrary

def lin(hexstr):
    h = hexstr.lstrip('#')
    r,g,b = [int(h[i:i+2],16)/255.0 for i in (0,2,4)]
    def s(c): return c/12.92 if c <= 0.04045 else ((c+0.055)/1.055)**2.4
    return unreal.LinearColor(s(r), s(g), s(b), 1.0)

def make_mat(name, color_hex, roughness=0.8, metallic=0.0, specular=0.35, emissive=None, emissive_strength=0.0):
    full = MAT_PATH + '/' + name
    if unreal.EditorAssetLibrary.does_asset_exist(full):
        unreal.EditorAssetLibrary.delete_asset(full)
    mat = at.create_asset(name, MAT_PATH, unreal.Material, unreal.MaterialFactoryNew())
    col = mel.create_material_expression(mat, unreal.MaterialExpressionConstant3Vector, -420, 0)
    col.set_editor_property('constant', lin(color_hex))
    mel.connect_material_property(col, '', unreal.MaterialProperty.MP_BASE_COLOR)
    r = mel.create_material_expression(mat, unreal.MaterialExpressionConstant, -420, 180)
    r.set_editor_property('r', roughness)
    mel.connect_material_property(r, '', unreal.MaterialProperty.MP_ROUGHNESS)
    m = mel.create_material_expression(mat, unreal.MaterialExpressionConstant, -420, 260)
    m.set_editor_property('r', metallic)
    mel.connect_material_property(m, '', unreal.MaterialProperty.MP_METALLIC)
    sp = mel.create_material_expression(mat, unreal.MaterialExpressionConstant, -420, 340)
    sp.set_editor_property('r', specular)
    mel.connect_material_property(sp, '', unreal.MaterialProperty.MP_SPECULAR)
    if emissive:
        e = mel.create_material_expression(mat, unreal.MaterialExpressionConstant3Vector, -420, 460)
        c = lin(emissive)
        c.a = 1.0
        e.set_editor_property('constant', c)
        mel.connect_material_property(e, '', unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    mel.recompile_material(mat)
    unreal.EditorAssetLibrary.save_loaded_asset(mat, False)
    print('MAT', name)
    return mat

def look_rot(loc, target):
    dx = target[0]-loc[0]; dy = target[1]-loc[1]; dz = target[2]-loc[2]
    yaw = math.degrees(math.atan2(dy, dx))
    pitch = math.degrees(math.atan2(dz, math.hypot(dx, dy)))
    return unreal.Rotator(pitch=pitch, yaw=yaw, roll=0.0)

# ------------------------------------------------------------------ materials
M = {}
M['floor']    = make_mat('M_StudioFloor', '#34322D', 0.80, 0.0, 0.22)
M['stage']    = make_mat('M_StudioStage', '#22251E', 0.52, 0.0, 0.32)
M['stagebase']= make_mat('M_StudioStageBase', '#141612', 0.62, 0.0, 0.25)
M['ring']     = make_mat('M_StudioBrass', '#9C6B3B', 0.38, 0.55, 0.50)
M['wall']     = make_mat('M_StudioWall', '#374034', 0.90, 0.0, 0.20)
M['panel']    = make_mat('M_StudioPanel', '#4A5444', 0.86, 0.0, 0.22)
M['slat']     = make_mat('M_StudioSlat', '#2F382D', 0.82, 0.0, 0.22)
M['oak']      = make_mat('M_StudioOakDark', '#3B2A1C', 0.62, 0.0, 0.30)
M['oaklight'] = make_mat('M_StudioOakLight', '#8B6238', 0.58, 0.0, 0.30)
M['crate']    = make_mat('M_StudioCrate', '#5D6448', 0.82, 0.0, 0.22)
M['canvas']   = make_mat('M_StudioCanvas', '#B39B72', 0.95, 0.0, 0.18)
M['muted']    = make_mat('M_StudioLinseed', '#6E664F', 0.92, 0.0, 0.18)

# ------------------------------------------------------------------ level
les = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
if unreal.EditorAssetLibrary.does_asset_exist(MAP_PATH):
    unreal.EditorAssetLibrary.delete_asset(MAP_PATH)
ok = les.new_level(MAP_PATH)
print('NEW_LEVEL', ok, les.get_current_level().get_path_name() if les.get_current_level() else None)

cube = unreal.load_asset('/Engine/BasicShapes/Cube')
cyl = unreal.load_asset('/Engine/BasicShapes/Cylinder')
plane = unreal.load_asset('/Engine/BasicShapes/Plane')

def box(name, loc, scale, mat, yaw=0.0, pitch=0.0, roll=0.0, mesh=cube):
    a = ell.spawn_actor_from_class(unreal.StaticMeshActor, unreal.Vector(*loc), unreal.Rotator(pitch=pitch, yaw=yaw, roll=roll))
    a.set_actor_label(name)
    smc = a.get_component_by_class(unreal.StaticMeshComponent)
    smc.set_static_mesh(mesh)
    if mat: smc.set_material(0, mat)
    a.set_actor_scale3d(unreal.Vector(*scale))
    return a

def light(cls, name, loc, target, intensity, temp=4500.0, outer=40.0, inner=22.0, radius=1800.0, source_radius=12.0, shadows=True, extra=None):
    rot = look_rot(loc, target)
    a = ell.spawn_actor_from_class(cls, unreal.Vector(*loc), rot)
    a.set_actor_label(name)
    comp = a.get_component_by_class(unreal.LightComponentBase)
    try: comp.set_mobility(unreal.ComponentMobility.MOVABLE)
    except Exception as e: print('mob err', e)
    comp.set_editor_property('intensity', intensity)
    try: comp.set_editor_property('attenuation_radius', radius)
    except Exception as e: print('att err', e)
    try:
        comp.set_editor_property('use_temperature', True)
        comp.set_editor_property('temperature', temp)
    except Exception as e: print('temp err', e)
    try: comp.set_editor_property('cast_shadows', shadows)
    except Exception as e: print('shadow err', e)
    if isinstance(comp, unreal.SpotLightComponent):
        comp.set_editor_property('outer_cone_angle', outer)
        comp.set_editor_property('inner_cone_angle', inner)
        try: comp.set_editor_property('source_radius', source_radius)
        except Exception as e: print('sr err', e)
    if extra:
        for k,v in extra.items():
            try: comp.set_editor_property(k, v)
            except Exception as e: print('extra err', k, e)
    return a

# Floor
box('Floor', (0,0,0), (26,26,1), M['floor'], mesh=plane)
# Stage
box('StageBase', (0,0,2.5), (3.62,3.62,0.05), M['stagebase'], mesh=cyl)
box('StageRing', (0,0,5.5), (3.48,3.48,0.06), M['ring'], mesh=cyl)
box('StageTop', (0,0,7.75), (3.32,3.32,0.075), M['stage'], mesh=cyl)

# Backdrop wall
box('BackWall', (-270,0,175), (0.12,9.6,3.9), M['wall'])
box('InsetPanel', (-260,0,152), (0.05,3.45,2.85), M['panel'])
# Oak frame
box('FrameLeft', (-252,-178,152), (0.09,0.09,2.86), M['oak'])
box('FrameRight', (-252,178,152), (0.09,0.09,2.86), M['oak'])
box('FrameTop', (-252,0,297), (0.09,3.65,0.08), M['oak'])
box('FrameBottom', (-252,0,13), (0.07,3.55,0.04), M['oak'])
# Slats inside inset panel
for i,yy in enumerate([-132,-66,0,66,132]):
    box('InsetSlat%d' % i, (-254.5,yy,152), (0.025,0.032,2.80), M['slat'])
# Outer wall battens
for i,yy in enumerate([-248,-308,-368,248,308,368]):
    box('WallBatten%d' % i, (-262,yy,175), (0.07,0.045,3.75), M['slat'])
# Horizontal top rail on wall beyond frame
box('WallRail', (-262,0,330), (0.07,9.3,0.06), M['slat'])

# Props - screen right (+Y) near back wall: crates and canvas rolls
crate1 = box('CrateLow', (-165,132,31), (0.62,0.62,0.62), M['crate'], yaw=8)
box('CrateLowTrimTop', (-165,132,62.5), (0.66,0.66,0.035), M['oak'], yaw=8)
crate2 = box('CrateHigh', (-168,128,88), (0.44,0.46,0.44), M['oaklight'], yaw=-12)
box('CrateHighTrim', (-168,128,110.5), (0.48,0.50,0.03), M['oak'], yaw=-12)
# rolled mats lying on low crate top (z ~ 73)
box('Roll1', (-165,116,74), (0.16,0.16,0.52), M['canvas'], yaw=22, mesh=cyl)
box('Roll2', (-165,132,74), (0.16,0.16,0.54), M['muted'], yaw=0, mesh=cyl)
box('Roll3', (-165,146,74), (0.14,0.14,0.47), M['canvas'], yaw=-16, mesh=cyl)

# Props - screen left (-Y): low bench with folded cloth
box('BenchTop', (-150,-125,42), (0.50,1.05,0.06), M['oak'])
box('BenchLegL', (-150,-170,21), (0.10,0.08,0.42), M['oak'])
box('BenchLegR', (-150,-80,21), (0.10,0.08,0.42), M['oak'])
box('BenchCloth1', (-150,-122,48), (0.40,0.55,0.055), M['canvas'], yaw=4)
box('BenchCloth2', (-150,-138,53.5), (0.38,0.38,0.05), M['muted'], yaw=-6)

# Tall locker on screen right, with doors and brass knobs
box('LockerBody', (-232,232,107.5), (0.44,1.02,2.15), M['oak'])
box('LockerCornice', (-232,232,216.5), (0.50,1.10,0.05), M['oaklight'])
box('LockerPlinth', (-232,232,2.5), (0.50,1.08,0.05), M['stagebase'])
box('LockerDoorL', (-207.5,206.5,108), (0.035,0.44,1.92), M['crate'])
box('LockerDoorR', (-207.5,257.5,108), (0.035,0.44,1.92), M['crate'])
box('LockerKnobL', (-204.5,226.5,108), (0.03,0.03,0.06), M['ring'], pitch=90)
box('LockerKnobR', (-204.5,237.5,108), (0.03,0.03,0.06), M['ring'], pitch=90)
box('LockerBattenTop', (-207.2,232,162), (0.03,1.00,0.035), M['oak'])
box('LockerBattenMid', (-207.2,232,108), (0.03,1.00,0.025), M['oak'])
box('LockerBattenLow', (-207.2,232,54), (0.03,1.00,0.035), M['oak'])
# Boxes on top of the locker
box('LockerBox1', (-228,222,231), (0.32,0.36,0.22), M['crate'], yaw=6)
box('LockerBox2', (-228,264,229.5), (0.28,0.30,0.19), M['muted'], yaw=-8)

# Player start
ps = ell.spawn_actor_from_class(unreal.PlayerStart, unreal.Vector(0,0,107), unreal.Rotator(pitch=0,yaw=0,roll=0))
ps.set_actor_label('PlayerStart')

# Showcase camera
target = (0,0,98)
cam_loc = (372,-236,133)
cam = ell.spawn_actor_from_class(unreal.CameraActor, unreal.Vector(*cam_loc), look_rot(cam_loc, target))
cam.set_actor_label('ShowcaseCamera')
cc = cam.get_component_by_class(unreal.CameraComponent)
cc.set_editor_property('field_of_view', 52.0)
cc.set_editor_property('aspect_ratio', 16.0/9.0)
cc.set_editor_property('constrain_aspect_ratio', True)

# Lights
light(unreal.SpotLight, 'KeyLight', (285,-255,310), (0,0,118), 1500.0, temp=4300.0, outer=34.0, inner=20.0, radius=2000.0, source_radius=22.0, shadows=True)
light(unreal.SpotLight, 'RimLight', (-135,95,325), (0,0,142), 1300.0, temp=3200.0, outer=44.0, inner=26.0, radius=1700.0, source_radius=14.0, shadows=True)
light(unreal.SpotLight, 'WallWash', (-120,0,360), (-260,0,175), 650.0, temp=3900.0, outer=44.0, inner=24.0, radius=1400.0, source_radius=25.0, shadows=False)

# Rect fill light (cool)
fill_loc = (255, 195, 155)
fill = ell.spawn_actor_from_class(unreal.RectLight, unreal.Vector(*fill_loc), look_rot(fill_loc, (0,0,108)))
fill.set_actor_label('FillLight')
fc = fill.get_component_by_class(unreal.RectLightComponent)
fc.set_mobility(unreal.ComponentMobility.MOVABLE)
fc.set_editor_property('intensity', 320.0)
fc.set_editor_property('attenuation_radius', 1400.0)
fc.set_editor_property('source_width', 260.0)
fc.set_editor_property('source_height', 240.0)
fc.set_editor_property('use_temperature', True)
fc.set_editor_property('temperature', 5600.0)
fc.set_editor_property('cast_shadows', False)

# Warm low bounce point light
bounce = ell.spawn_actor_from_class(unreal.PointLight, unreal.Vector(80,-90,35), unreal.Rotator())
bounce.set_actor_label('BounceLight')
bc = bounce.get_component_by_class(unreal.PointLightComponent)
bc.set_mobility(unreal.ComponentMobility.MOVABLE)
bc.set_editor_property('intensity', 45.0)
bc.set_editor_property('attenuation_radius', 420.0)
bc.set_editor_property('use_temperature', True)
bc.set_editor_property('temperature', 3800.0)
bc.set_editor_property('cast_shadows', False)

# Post process - locked exposure so the lighting stays consistent
EXPOSURE_EV = float(os.environ.get('STUDIO_EXPOSURE', '1.0'))
ppv = ell.spawn_actor_from_class(unreal.PostProcessVolume, unreal.Vector(0,0,0), unreal.Rotator())
ppv.set_actor_label('StudioPostProcess')
ppv.set_editor_property('unbound', True)
pps = ppv.get_editor_property('settings')
for k, v in [
    ('override_auto_exposure_min_brightness', True),
    ('auto_exposure_min_brightness', EXPOSURE_EV),
    ('override_auto_exposure_max_brightness', True),
    ('auto_exposure_max_brightness', EXPOSURE_EV),
    ('override_auto_exposure_bias', True),
    ('auto_exposure_bias', 0.0),
    ('override_bloom_intensity', True),
    ('bloom_intensity', 0.12),
    ('override_vignette_intensity', True),
    ('vignette_intensity', 0.18),
]:
    try: pps.set_editor_property(k, v)
    except Exception as e: print('PP_ERR', k, e)
ppv.set_editor_property('settings', pps)
print('EXPOSURE', EXPOSURE_EV)

# save
saved = les.save_current_level()
print('SAVE_LEVEL', saved)
print('ACTORS', len(ell.get_all_level_actors()))
print('STUDIO_DONE')

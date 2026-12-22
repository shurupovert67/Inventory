import unreal, os, glob

ROOT = r'C:/Users/user/Documents/Unreal Projects/Inventory'
TEX_OUT = '/Game/Customization/UI/Textures'
FONT_OUT = '/Game/Customization/UI/Fonts'

at = unreal.AssetToolsHelpers.get_asset_tools()

def import_one(filename, dest_path, dest_name, factory=None):
    task = unreal.AssetImportTask()
    task.filename = filename
    task.destination_path = dest_path
    task.destination_name = dest_name
    task.automated = True
    task.replace_existing = True
    task.save = True
    if factory:
        task.factory = factory
    at.import_asset_tasks([task])
    paths = [str(p) for p in task.get_editor_property('imported_object_paths')]
    print('IMPORT', dest_name, paths)
    return paths

# textures
for png in sorted(glob.glob(os.path.join(ROOT, 'Scripts', 'ui_tex', '*.png'))):
    name = os.path.splitext(os.path.basename(png))[0]
    import_one(png, TEX_OUT, name, unreal.TextureFactory())
    tex = unreal.load_asset(f'{TEX_OUT}/{name}')
    if tex:
        try: tex.set_editor_property('compression_settings', unreal.TextureCompressionSettings.TC_EDITOR_ICON)
        except Exception as e: print('comp err', e)
        try: tex.set_editor_property('lod_group', unreal.TextureGroup.TEXTUREGROUP_UI)
        except Exception as e: print('lod err', e)
        try: tex.set_editor_property('mip_gen_settings', unreal.TextureMipGenSettings.TMGS_NO_MIPMAPS)
        except Exception as e: print('mip err', e)
        try: tex.set_editor_property('never_stream', True)
        except Exception as e: print('stream err', e)
        try: tex.set_editor_property('srgb', True)
        except Exception as e: print('srgb err', e)
        try: tex.set_editor_property('filter', unreal.TextureFilter.TF_BILINEAR)
        except Exception as e: print('filter err', e)
        try:
            tex.set_editor_property('address_x', unreal.TextureAddress.TA_CLAMP)
            tex.set_editor_property('address_y', unreal.TextureAddress.TA_CLAMP)
        except Exception as e: print('addr err', e)
        unreal.EditorAssetLibrary.save_loaded_asset(tex, False)

# fonts
fonts = {
    'F_Oswald_SemiBold': 'Oswald-SemiBold.ttf',
    'F_Oswald_Medium': 'Oswald-Medium.ttf',
    'F_PTSans_Regular': 'PT_Sans-Web-Regular.ttf',
    'F_PTSans_Bold': 'PT_Sans-Web-Bold.ttf',
}
for name, fname in fonts.items():
    path = os.path.join(ROOT, 'Scripts', 'fonts', fname)
    import_one(path, FONT_OUT, name, unreal.FontFileImportFactory())
    a = unreal.load_asset(f'{FONT_OUT}/{name}')
    print('FONT_CLASS', name, a.get_class().get_name() if a else None)

print('IMPORT_DONE')

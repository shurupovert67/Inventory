import unreal, os
ROOT = r'C:/Users/user/Documents/Unreal Projects/Inventory'
FONT_OUT = '/Game/Customization/UI/Fonts'
at = unreal.AssetToolsHelpers.get_asset_tools()
fonts = {
    'F_Oswald_SemiBold': 'Oswald-SemiBold.ttf',
    'F_Oswald_Medium': 'Oswald-Medium.ttf',
    'F_PTSans_Regular': 'PT_Sans-Web-Regular.ttf',
    'F_PTSans_Bold': 'PT_Sans-Web-Bold.ttf',
}
for name, fname in fonts.items():
    path = os.path.join(ROOT, 'Scripts', 'fonts', fname)
    task = unreal.AssetImportTask()
    task.filename = path
    task.destination_path = FONT_OUT
    task.destination_name = name
    task.automated = True
    task.replace_existing = True
    task.save = True
    task.factory = unreal.FontFileImportFactory()
    at.import_asset_tasks([task])
    print('IMPORTED_FONT', name, [str(p) for p in task.get_editor_property('imported_object_paths')])
a = unreal.load_asset('/Game/Customization/UI/Fonts/F_PTSans_Regular')
print('FONT_CLASS', a.get_class().get_name() if a else None)
unreal.SystemLibrary.quit_editor()

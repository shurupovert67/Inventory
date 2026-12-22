# Authoring archive

This folder is **not used by the game at runtime**. It is kept only so the Blueprint/UMG assets and the studio map can be regenerated.

- `../BuilderSource/` — temporary editor module + commandlet that generated:
  - `BP_CustomizationComponent`
  - `WBP_CustomizationHUD`, `WBP_InventoryCard`, `WBP_EquipmentRow`, `WBP_ItemTooltip`
  - the `BeginPlay` integration in `BP_ThirdPersonCharacter`
- `make_ui_textures.py` — 9-slice UI textures (Pillow).
- `import_ui_assets.py`, `import_fonts.py` — import textures / TTF faces into `/Game/Customization/UI` (`import_fonts.py` must be run in a non-commandlet editor, because Slate is required by the font import factory).
- `build_studio.py` — creates materials and `/Game/Customization/Maps/Lvl_FittingRoom` (`STUDIO_EXPOSURE=4.0` locks exposure to EV 4.0).
- `capture_game.ps1` — launches `-game -windowed -ResX=1600 -ResY=900`, moves the mouse through a scripted action list and captures the client area.

The game project itself is Blueprint-only: `Source/`, `Binaries/` and `Intermediate/` were removed from the project root after generation.

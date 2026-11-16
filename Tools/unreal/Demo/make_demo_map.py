"""Startet den Editor mit der Demo-Map (automatische Zuschauer-Runde)."""
import unreal

# Demo-Map bauen (leer; GameMode baut Galaxie + Runde).
EAL = unreal.EditorAssetLibrary
path = "/Game/Pax/Demo"
if not EAL.does_directory_exist(path):
    EAL.make_directory(path)

les = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
map_path = path + "/DemoRound"
les.new_level(map_path)
unreal.log("[PaxDemo] level created: " + map_path)

# Editor mit der Map starten (automatisch abspielen).
unreal.log("[PaxDemo] starting editor with " + map_path)
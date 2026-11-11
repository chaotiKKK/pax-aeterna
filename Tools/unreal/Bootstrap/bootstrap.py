"""PaxAeterna - Editor-Skript: Bootstrap der Graubild-Szene (Task 4).

Wird im Unreal Editor (Python) ausgefuehrt, z.B. ueber die Editor-Python-
Console oder ueber -ExecCmds.

Schritte:
1. Loggt den Bootstrap-Start.
2. Holt die Editor-World ueber unreal.EditorLevelLibrary / UnrealEditorSubsystem.
3. Entfernt veraltete Stern-Platzhalter (Name beginnend mit Graubild_Stern_).
4. Spawnt die Stern-Platzhalter (Sternenfeld) in der World.
5. Loggt das Ergebnis.

Hinweis: Die Unreal-Python-API fuer Worlds und Actor-Spawn ist begrenzt;
dieses Skript ist praegmatisch gehalten (klare Log-Schritte, keine
Content-Assets, keine Heavy-Operationen).
"""

import math

import unreal

STELLAR_COUNT = 12
STAR_FIELD_RADIUS = 5000.0
STELLAR_NAME_PREFIX = "Graubild_Stern_"


def log(message):
    text = "[PaxEditorBootstrap] " + str(message)
    print(text)
    unreal.log(text)


def get_editor_world():
    """Best effort: aktuell geoeffnete Editor-World holen."""
    try:
        subsystem = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem)
        world = subsystem.get_editor_world()
        if world is not None:
            return world
    except Exception:
        pass
    return unreal.EditorLevelLibrary.get_editor_world()


def get_star_actors():
    """Alle aktuellen Stern-Platzhalter im Level sammeln."""
    stars = []
    for actor in unreal.EditorLevelLibrary.get_all_level_actors():
        name = actor.get_fname()
        if name is not None and str(name).startswith(STELLAR_NAME_PREFIX):
            stars.append(actor)
    return stars


def destroy_star(actor):
    """Entfernt einen Stern-Platzhalter (best effort)."""
    try:
        actor.destroy()
        return True
    except Exception:
        return False


def star_location(index):
    angle = 2.0 * math.pi * index / float(STELLAR_COUNT)
    return unreal.Vector(
        STAR_FIELD_RADIUS * math.cos(angle),
        STAR_FIELD_RADIUS * math.sin(angle),
        0.0,
    )


def spawn_star(index):
    """Spawned einen Stern-Platzhalter; gibt den Actor oder None zurueck."""
    actor = unreal.EditorLevelLibrary.spawn_actor_from_class(
        actor_class=unreal.Actor.static_class(),
        location=star_location(index),
        rotation=unreal.Rotator(0.0, 0.0, 0.0),
    )
    if actor is None:
        return None
    try:
        actor.set_actor_label("%s_%d" % (STELLAR_NAME_PREFIX, index))
    except Exception:
        pass
    return actor


def bootstrap():
    """Bootstrap der Graubild-Szene: World mit Stern-Platzhaltern bereitstellen."""
    log("Bootstrap started: Graubild-Szene")

    world = get_editor_world()
    if world is None:
        log("No editor world available - bootstrap aborted")
        return False

    log("Editor world acquired")

    # Veraltete Platzhalter des letzten Laufs entfernen (Idempotenz).
    for actor in get_star_actors():
        if destroy_star(actor):
            log("Removed stale star placeholder: " + str(actor.get_fname()))

    spawned_count = 0
    for index in range(STELLAR_COUNT):
        actor = spawn_star(index)
        if actor is not None:
            spawned_count += 1

    log("Spawned %d star placeholders" % spawned_count)
    return spawned_count > 0


bootstrap()

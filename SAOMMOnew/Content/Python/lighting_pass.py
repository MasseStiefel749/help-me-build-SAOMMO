"""Per-zone lighting/atmosphere pass: backlog #39b (spec section 6).

Run headless: UnrealEditor-Cmd.exe <uproject> -run=pythonscript -script="<this>"

Test-arena-spec section 6 asks for a per-zone tone that a single directional
sun cannot express (spec section 10 status block called this the "later
atmosphere pass"). This pass adds the minimum set of local lights that gives
the three spec zones their tone (Band 5 section 10: readability + atmosphere
+ gameplay + performance + VR comfort - NOT screenshot lighting):

  * Brunnfeld: warm, morning/afternoon, hopeful -> 2x PointLight 4500 K
    (town centre + well/bench landmark), generous radius, no shadows.
  * Grauwaldrand wilderness: cooler, dappled, danger without horror ->
    2x PointLight 9000 K over the traverse/spawn band, mid radius, no
    shadows. TRUE "dappled" would need projected gobos/IES - deliberately
    NOT faked here, named as a follow-up instead (Band 6 section 19:
    do not present an assumption as done).
  * Ruine: dim, accent on the Artifact niche -> the existing warm 3500 K
    accent (dress_arena.py) stays the only bright light; one dim 7500 K
    fill keeps the interior readable without killing the mystery.

VR/performance rules applied to every new light (Band 5 sections 10/17):
mobility MOVABLE (no lightmass dependency - this runs in a commandlet, no
light build is possible there), cast_shadows OFF (fewest dynamic shadow
casters), light count kept at 5, all values plain EditAnywhere floats so
Simon can retune at F5 without touching code. No strobe/flicker anywhere
(spec section 6 VR note).

Idempotent (dedupe by actor label, properties re-applied every run).

Writes <Project>/Saved/LightingPassResult.txt.
"""
import traceback

MAP_PATH = "/Game/Levels/StartingReach/L_StartingReach"

# (label, location, intensity, attenuation radius, temperature K).
# Placement facts read from dress_arena.py / build_blockout.py, not guessed:
#   * Brunnfeld ground slab top is z=0; well (-400,-900), scaffolds
#     x 180..760, barrel (950,-700) -> town light covers x -600..1200.
#   * Path slabs run x 750..13000 along y +-150; Grauwaldrand spawners at
#     (14000,200) + (15400,-600) with SpawnRadius 500, rocks x 13200..14800,
#     trees north of y=2300 -> cool lights sit over the combat band itself.
#   * Ruine walls x 19500..20500, existing accent Light_RuineAccent at
#     (20000,0,900) -> dim fill below it, never brighter than the accent.
LIGHTS = [
    ("Light_Brunnfeld_Warm",     (300.0, -100.0, 650.0),  1000.0, 3500.0, 4500.0),
    ("Light_Brunnfeld_Well",     (-400.0, -900.0, 450.0),  500.0, 1800.0, 4500.0),
    ("Light_Grauwaldrand_Cool_01", (13800.0, 100.0, 750.0), 600.0, 2600.0, 9000.0),
    ("Light_Grauwaldrand_Cool_02", (15500.0, -400.0, 750.0), 600.0, 2600.0, 9000.0),
    ("Light_Ruine_Dim",          (20100.0, 0.0, 450.0),     300.0, 2200.0, 7500.0),
]

lines = []


def log(msg):
    lines.append(msg)
    print("[LIGHT] " + msg)


def set_prop(obj, name, value):
    """set_editor_property with a loud fallback log (dress_arena pattern)."""
    try:
        obj.set_editor_property(name, value)
        return True
    except Exception as exc:
        log("PROP-FAIL %s.%s: %s" % (
            obj.get_name() if hasattr(obj, "get_name") else obj, name, exc))
        return False


def inventory(subsys):
    """Every light actor currently in the level, for the result file.

    Filter on the ACTOR class name: get_component_by_class(unreal.
    LightComponentBase) silently found nothing in run 1 (the python name
    raises AttributeError inside the try - caught, comp stays None), while
    PointLightComponent lookups work fine. Actor-name filtering cannot
    fail that way.
    """
    light_actors = ("PointLight", "DirectionalLight", "SkyLight",
                    "SpotLight", "RectLight")
    found = []
    for a in subsys.get_all_level_actors():
        cls = type(a).__name__
        if cls not in light_actors:
            continue
        loc = a.get_actor_location()
        found.append((a.get_actor_label(), cls, loc.x, loc.y, loc.z))
    return found


def main():
    import unreal

    result_path = unreal.Paths.project_saved_dir() + "LightingPassResult.txt"
    success = False
    try:
        ok_load = unreal.EditorLoadingAndSavingUtils.load_map(MAP_PATH)
        log("load -> %s" % ok_load)
        if not ok_load:
            raise RuntimeError("map load failed")

        subsys = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
        by_label = {}
        for a in subsys.get_all_level_actors():
            try:
                by_label[a.get_actor_label()] = a
            except Exception:
                pass

        before = inventory(subsys)
        log("lights before: %d" % len(before))
        for label, cls, x, y, z in sorted(before):
            log("  before %s [%s] (%.0f, %.0f, %.0f)" % (label, cls, x, y, z))

        light_cls = unreal.load_class(None, "/Script/Engine.PointLight")
        if light_cls is None:
            raise RuntimeError("PointLight class missing")

        placed = kept = 0
        for label, loc, intensity, radius, temp in LIGHTS:
            actor = by_label.get(label)
            first_place = actor is None
            if first_place:
                try:
                    actor = subsys.spawn_actor_from_class(
                        light_cls, unreal.Vector(*loc),
                        unreal.Rotator(0.0, 0.0, 0.0))
                    actor.set_actor_label(label)
                    by_label[label] = actor
                    placed += 1
                except Exception:
                    log("SPAWN-FAIL %s\n%s" % (label, traceback.format_exc()))
                    continue
            else:
                kept += 1
                # Re-apply the target location so a moved light snaps back
                # (same try_place idea as the spawner pass).
                try:
                    actor.set_actor_location(
                        unreal.Vector(*loc), False, False)
                except Exception:
                    log("LOC-FAIL " + label)

            lcomp = actor.get_component_by_class(unreal.PointLightComponent)
            if lcomp is None:
                log("NO-COMP " + label)
                continue
            set_prop(lcomp, "mobility", unreal.ComponentMobility.MOVABLE)
            set_prop(lcomp, "cast_shadows", False)
            set_prop(lcomp, "intensity", intensity)
            set_prop(lcomp, "attenuation_radius", radius)
            set_prop(lcomp, "use_temperature", True)
            set_prop(lcomp, "temperature", temp)

            # Read-back: every property must actually sit on the component,
            # otherwise the saved map would silently carry CDO defaults.
            rb = lcomp.get_editor_property
            cur_loc = actor.get_actor_location()
            log("set %s placed=%s loc=(%.0f, %.0f, %.0f) I=%.0f r=%.0f "
                "T=%.0fK mob=%s shadows=%s" % (
                    label, first_place, cur_loc.x, cur_loc.y, cur_loc.z,
                    rb("intensity"), rb("attenuation_radius"),
                    rb("temperature"), str(rb("mobility")),
                    rb("cast_shadows")))

        log("lights placed=%d kept-existing=%d/%d" % (
            placed, kept, len(LIGHTS)))

        after = inventory(subsys)
        log("lights after: %d" % len(after))
        for label, cls, x, y, z in sorted(after):
            log("  after %s [%s] (%.0f, %.0f, %.0f)" % (label, cls, x, y, z))

        # Save. ADR-013d: EditorAssetLibrary.save_asset() reported True
        # without ever touching the package - the level-specific save_map
        # demonstrably writes (dress_arena.py lesson).
        w = unreal.EditorLevelLibrary.get_editor_world()
        saved = unreal.EditorLoadingAndSavingUtils.save_map(w, MAP_PATH)
        log("save_map -> %s" % saved)
        success = bool(saved)

    except Exception:
        log("TOP-FAIL\n" + traceback.format_exc())

    with open(result_path, "w") as f:
        f.write("success=%s\n" % success)
        f.write("\n".join(lines) + "\n")
    print("[LIGHT] done success=%s" % success)
    return success


if __name__ == "__main__":
    main()

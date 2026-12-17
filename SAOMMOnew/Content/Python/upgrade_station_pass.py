"""Klingenhof anvil + iron-scrap ingredient pickups (ADR-015 ADOPT #1).

Run headless: UnrealEditor-Cmd.exe <uproject> -run=pythonscript -script="<this>"

Why: ADR-015 #1 gives EItemType::Material its first sink, but the level had no
Material item source anywhere - without these pickups the anvil would be
unreachable for a player (Band 1: playable before the next). This is a separate
pass instead of a change to build_blockout.py because that script is a one-shot
builder (its spawn() has no dedupe; re-running it would duplicate the level).

Placement facts read from dress_arena.py / build_blockout.py, not guessed:
  * Klingenhof platform top is z=30, x 4500..7500, y -1500..1500
    (dress_arena.py: Platform_Klingenhof at (6000, 0, 15), scale 30/30/0.3).
  * Blade rack (5600, -300), practice blades (5500..5700, -360), dummies
    (5600/6000/6400, 300), herb pickup (6000, 800) -> the anvil takes the free
    corner at (6400, -250) and covers none of them. A 1.2/0.8/0.6 cube is
    60 cm tall, so its centre sits at 30 + 30 = 60.
  * Grauwaldrand spawners (14000, 0) and (19500, 1500), SpawnRadius 1200
    (build_blockout.py) -> two scrap pickups sit in that combat band, the third
    at the Ruine approach (Medium tier, spec section 5), all at z=100 like the
    existing herb pickup.

Price contract (AAnvil defaults): 3x IronScrap (Material) + 1x HealthHerb.
"IronScrap" is a placeholder id/name until Simon approves a canon one -
logged in Docs/World/open-questions.md.

Idempotent (dedupe by actor label, properties re-applied every run).
Writes <Project>/Saved/UpgradeStationResult.txt.
"""
import traceback

MAP_PATH = "/Game/Levels/StartingReach/L_StartingReach"
ANVIL_LABEL = "Anvil_Klingenhof"
ANVIL_LOCATION = (6400.0, -250.0, 60.0)
ANVIL_SCALE = (1.2, 0.8, 0.6)

# (label, location) - one stack of one each, so the player needs all three.
SCRAP_PICKUPS = (
    ("Pickup_IronScrap_01", (14600.0, -500.0, 100.0)),
    ("Pickup_IronScrap_02", (15400.0, 500.0, 100.0)),
    ("Pickup_IronScrap_03", (19300.0, -700.0, 100.0)),
)
SCRAP_COUNT = 1
SCRAP_ID = "IronScrap"
SCRAP_NAME = "Iron Scrap"
ANVIL_MESH = "/Engine/BasicShapes/Cube.Cube"
ANVIL_MATERIAL = "/Game/Materials/MI_PracticeBlade"

lines = []


def log(msg):
    lines.append(msg)
    print("[ANVIL] " + msg)


def main():
    import unreal

    result_path = unreal.Paths.project_saved_dir() + "UpgradeStationResult.txt"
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

        anvil_cls = unreal.load_class(None, "/Script/SAOMMOnew.Anvil")
        pickup_cls = unreal.load_class(None, "/Script/SAOMMOnew.ItemPickup")
        if anvil_cls is None or pickup_cls is None:
            raise RuntimeError("class missing: anvil=%s pickup=%s" % (
                anvil_cls, pickup_cls))

        cube = unreal.load_asset(ANVIL_MESH)
        mi_metal = unreal.load_asset(ANVIL_MATERIAL)
        log("cube=%s mi=%s" % ("OK" if cube else "MISS",
                               "OK" if mi_metal else "MISS"))

        # --- Anvil (idempotent: existing label is reused, props re-applied) ---
        actor = by_label.get(ANVIL_LABEL)
        placed = actor is None
        if placed:
            actor = subsys.spawn_actor_from_class(
                anvil_cls, unreal.Vector(*ANVIL_LOCATION),
                unreal.Rotator(0.0, 0.0, 0.0))
            actor.set_actor_label(ANVIL_LABEL)
            by_label[ANVIL_LABEL] = actor
            log("spawned %s" % ANVIL_LABEL)
        else:
            actor.set_actor_location(
                unreal.Vector(*ANVIL_LOCATION), False, False)
            log("kept existing %s" % ANVIL_LABEL)
        actor.set_actor_scale3d(unreal.Vector(*ANVIL_SCALE))

        comp = actor.get_component_by_class(unreal.StaticMeshComponent)
        if comp is None:
            raise RuntimeError("anvil has no static mesh component")
        if cube:
            comp.set_static_mesh(cube)
        if mi_metal:
            comp.set_material(0, mi_metal)
        # The eye trace only resolves BLOCKING actors (InteractionComponent,
        # ECC_Visibility) - assert it instead of hoping the mesh default does.
        # Each step gets its own try: one missing Python binding must not skip
        # the rest (run 2 taught that: CollisionResponse.BLOCK does not exist).
        for step, fn in (
            ("profile=BlockAll",
             lambda: comp.set_collision_profile_name("BlockAll")),
            ("enabled=QueryAndPhysics",
             lambda: comp.set_collision_enabled(
                 unreal.CollisionEnabled.QUERY_AND_PHYSICS)),
            ("complex-as-simple",
             lambda: comp.set_editor_property(
                 "use_complex_as_simple_collision", True)),
        ):
            try:
                fn()
                log("anvil collision: %s OK" % step)
            except Exception:
                # Not fatal: the engine cube carries its own simple collision
                # (MeshBodySwapProbe used it as the blocking control), so the
                # eye trace has geometry to hit either way.
                log("anvil collision: %s skipped (%s)" % (
                    step, traceback.format_exc().strip().splitlines()[-1]))
        try:
            log("anvil collision readback: enabled=%s profile=%s" % (
                comp.get_collision_enabled(), comp.get_collision_profile_name()))
        except Exception:
            log("anvil collision readback FAIL\n%s" % traceback.format_exc())
        log("anvil loc=(%.0f, %.0f, %.0f) scale=(%.2f, %.2f, %.2f)" % (
            actor.get_actor_location().x, actor.get_actor_location().y,
            actor.get_actor_location().z, ANVIL_SCALE[0], ANVIL_SCALE[1],
            ANVIL_SCALE[2]))

        # --- Iron-scrap pickups (Material type, the anvil's price) ---
        picked = placed_pickups = kept = 0
        for label, loc in SCRAP_PICKUPS:
            p = by_label.get(label)
            first = p is None
            if first:
                p = subsys.spawn_actor_from_class(
                    pickup_cls, unreal.Vector(*loc),
                    unreal.Rotator(0.0, 0.0, 0.0))
                if p is None:
                    log("SPAWN-FAIL " + label)
                    continue
                p.set_actor_label(label)
                by_label[label] = p
                placed_pickups += 1
            else:
                kept += 1
                p.set_actor_location(unreal.Vector(*loc), False, False)
            try:
                # 4-arg Configure: id, count, item type, display name.
                # The UENUM is exposed to Python as unreal.ItemType (observed
                # in the read-back of run 1: ItemType.CONSUMABLE) - not as the
                # C++ name EItemType. Type/DisplayName are the ADR-015 addition;
                # the 2-arg call keeps its old Consumable behaviour.
                p.call_method("Configure", (
                    SCRAP_ID, SCRAP_COUNT, unreal.ItemType.MATERIAL,
                    SCRAP_NAME))
                picked += 1
            except Exception:
                log("CONFIGURE-FAIL %s\n%s" % (label, traceback.format_exc()))
        log("scrap pickups placed=%d kept-existing=%d configured=%d/%d" % (
            placed_pickups, kept, picked, len(SCRAP_PICKUPS)))

        # --- Read-back: the saved map must carry the contract, not our intent.
        found = {a.get_actor_label(): a
                 for a in subsys.get_all_level_actors()}
        anvil = found.get(ANVIL_LABEL)
        log("readback anvil present=%s class=%s" % (
            anvil is not None,
            type(anvil).__name__ if anvil is not None else "-"))
        for label, _loc in SCRAP_PICKUPS:
            p = found.get(label)
            if p is None:
                log("readback %s MISSING" % label)
                continue
            try:
                item = p.get_editor_property("item")
                log("readback %s id=%s count=%s type=%s name=%s" % (
                    label, item.get_editor_property("item_id"),
                    item.get_editor_property("count"),
                    item.get_editor_property("type"),
                    item.get_editor_property("display_name")))
            except Exception:
                log("readback %s item <unreadable>\n%s" % (
                    label, traceback.format_exc()))

        w = unreal.EditorLevelLibrary.get_editor_world()
        saved = unreal.EditorLoadingAndSavingUtils.save_map(w, MAP_PATH)
        log("save_map -> %s" % saved)
        success = bool(saved) and anvil is not None and picked == len(SCRAP_PICKUPS)

    except Exception:
        log("TOP-FAIL\n" + traceback.format_exc())

    with open(result_path, "w") as f:
        f.write("success=%s\n" % success)
        f.write("\n".join(lines) + "\n")
    print("[ANVIL] done success=%s" % success)
    return success


if __name__ == "__main__":
    main()

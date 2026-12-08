"""Backlog #44 - Nanite/LOD decision for SM_IslandTree_Grauwaldrand (headless).

Decision (see Saved/NaniteLodResult.txt): enable Nanite on the tree mesh.
The only supported LOD-building surface in a commandlet
(unreal.EditorStaticMeshLibrary.set_lods / StaticMeshEditorSubsystem) is NOT
available headless - the subsystem is None, get_lod_count() returns -1
(Evidence: Engine/Plugins/Editor/EditorScriptingUtilities/.../
EditorStaticMeshLibrary.cpp:83-85 forwards to the subsystem and returns -1).
Nanite on the other hand is a plain UStaticMesh property
(Engine/Source/Runtime/Runtime/Engine/Classes/Engine/StaticMesh.h:745-746
FMeshNaniteSettings NaniteSettings, UPROPERTY EditAnywhere) and
unreal.UObject.set_editor_property() runs Pre/PostEditChange, which triggers
UStaticMesh::Build() incl. the Nanite build
(Engine/.../Private/StaticMesh.cpp:5447-5462).

Modes (env SAOMMO_NANITE_MODE):
  apply   (default) - set nanite_settings.enabled=True if needed, save asset
  verify             - read-only fresh-process readback

Scope: tree only. SM_TreeStump_Grauwaldrand stays untouched (41k tris, 1 LOD,
not part of this backlog line - documented in the result file).

Run:
  UnrealEditor-Cmd.exe <uproject> -run=pythonscript ^
    -script=<project>/Content/Python/set_nanite_tree.py -stdout -unattended -nosplash
Writes <Project>/Saved/NaniteLodResult.txt.
"""
import os
import traceback

MESH_PATH = "/Game/Props/SM_IslandTree_Grauwaldrand"
MAP_PATH = "/Game/Levels/StartingReach/L_StartingReach"
EXPECTED_TRIS = 1072213
EXPECTED_TREE_LABELS = ["veg_tree_gw_%d" % i for i in range(1, 6)]

lines = []


def log(msg):
    lines.append(str(msg))
    print("[NANITE44] " + str(msg))


def main():
    import unreal

    mode = os.environ.get("SAOMMO_NANITE_MODE", "apply").strip().lower()
    log("mode=%s" % mode)

    mesh = unreal.EditorAssetLibrary.load_asset(MESH_PATH)
    if mesh is None:
        log("ERROR: mesh not found: %s" % MESH_PATH)
        return False

    lods_before = mesh.get_num_lods()
    tris_before = mesh.get_num_triangles(0)
    ns_before = mesh.get_editor_property("nanite_settings")
    nanite_tris_before = mesh.get_num_nanite_triangles()
    log("BEFORE: lods=%d tris=%d nanite_enabled=%s nanite_tris=%d" % (
        lods_before, tris_before, ns_before.enabled, nanite_tris_before))

    ok = True

    # --- 1) apply -------------------------------------------------------
    if mode == "apply":
        if not ns_before.enabled:
            ns = mesh.get_editor_property("nanite_settings")
            ns.enabled = True
            # set_editor_property runs Pre/PostEditChange -> UStaticMesh::Build
            mesh.set_editor_property("nanite_settings", ns)
            log("set nanite_settings.enabled=True (PostEditChange -> Build)")
        else:
            log("nanite already enabled, nothing to set")

        saved = unreal.EditorAssetLibrary.save_asset(MESH_PATH, only_if_is_dirty=False)
        log("save_asset(%s) -> %s" % (MESH_PATH, saved))
        if not saved:
            ok = False
    else:
        log("verify mode: no mutation, no save")

    # --- 2) readback (same process) ------------------------------------
    ns_after = mesh.get_editor_property("nanite_settings")
    nanite_tris_after = mesh.get_num_nanite_triangles()
    log("READBACK(in-process): nanite_enabled=%s nanite_tris=%d lods=%d tris=%d" % (
        ns_after.enabled, nanite_tris_after, mesh.get_num_lods(),
        mesh.get_num_triangles(0)))

    # --- 3) fresh asset readback (disk truth) --------------------------
    mesh2 = unreal.EditorAssetLibrary.load_asset(MESH_PATH)
    ns2 = mesh2.get_editor_property("nanite_settings")
    lods2 = mesh2.get_num_lods()
    tris2 = mesh2.get_num_triangles(0)
    nanite_tris2 = mesh2.get_num_nanite_triangles()
    log("DISK-READBACK: nanite_enabled=%s nanite_tris=%d lods=%d tris=%d" % (
        ns2.enabled, nanite_tris2, lods2, tris2))

    if ns2.enabled is not True:
        log("FAIL: nanite_settings.enabled != True")
        ok = False
    if nanite_tris2 <= 0:
        log("FAIL: no Nanite data built (get_num_nanite_triangles()==0)")
        ok = False
    if lods2 != 1 or tris2 != EXPECTED_TRIS:
        log("FAIL: mesh metrics changed unexpectedly (lods=%d tris=%d)" % (lods2, tris2))
        ok = False

    # --- 4) collision + materials (independent of Nanite) --------------
    try:
        coll_flag = mesh2.get_editor_property("collision_trace_flag")
        log("collision_trace_flag (unchanged, Nanite-independent) = %r" % coll_flag)
    except Exception as e:
        log("collision_trace_flag read err %r" % e)
    try:
        slots = mesh2.get_editor_property("static_materials")
        for i, sm in enumerate(slots):
            mat = sm.material_interface
            log("slot[%d] name=%s material=%s" % (
                i, sm.material_slot_name, mat.get_path_name() if mat else None))
    except Exception as e:
        log("material slot read err %r" % e)

    # --- 5) level instances --------------------------------------------
    ok_load = unreal.EditorLoadingAndSavingUtils.load_map(MAP_PATH)
    log("load_map(%s) -> %s" % (MAP_PATH, ok_load))
    tree_labels = []
    if ok_load:
        subsys = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
        for a in subsys.get_all_level_actors():
            try:
                label = a.get_actor_label()
            except Exception:
                continue
            if label in EXPECTED_TREE_LABELS:
                sm = a.static_mesh_component.get_editor_property("static_mesh")
                tree_labels.append(label)
                log("instance %s -> %s" % (label, sm.get_path_name() if sm else None))
    if sorted(tree_labels) != sorted(EXPECTED_TREE_LABELS):
        log("FAIL: expected tree labels %s, found %s" % (EXPECTED_TREE_LABELS, tree_labels))
        ok = False
    else:
        log("tree instances: %d/5 present, all bound to %s" % (len(tree_labels), MESH_PATH))

    # stump decision: untouched (documented)
    stumps = []
    if ok_load:
        subsys = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
        for a in subsys.get_all_level_actors():
            try:
                label = a.get_actor_label()
            except Exception:
                continue
            if label.startswith("veg_stump"):
                stumps.append(label)
    log("stumps untouched by design: %s (SM_TreeStump_Grauwaldrand keeps 1 LOD, no Nanite)" % sorted(stumps))

    log("RESULT: ok=%s" % ok)
    return ok


try:
    ok_main = main()
except Exception:
    traceback.print_exc()
    lines.append("EXCEPTION:\n" + traceback.format_exc())
    ok_main = False

result_path = os.path.join(
    os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))),
    "Saved", "NaniteLodResult.txt")
# fall back to project saved dir if layout differs
try:
    import unreal
    result_path = unreal.Paths.project_saved_dir() + "NaniteLodResult.txt"
except Exception:
    pass

with open(result_path, "w", encoding="utf-8") as fh:
    fh.write("\n".join(lines) + "\n")
print("[NANITE44] wrote %s" % result_path)

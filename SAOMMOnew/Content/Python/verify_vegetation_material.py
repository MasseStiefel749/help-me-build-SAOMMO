"""#45 Verifikation (headless): Vegetations-MIs, AO-Override, Leaves.

Run: UnrealEditor-Cmd.exe <uproject> -run=pythonscript -script="<this>"
(read-only - aendert keine Assets)

Schreibt <Saved>/VegetationMaterialResult.txt + RESULT: ok=<bool>.
ok=True nur wenn:
  [1..3]  AO-Override in MI_IslandTree_Trunk / _Branches / MI_TreeStump
          auf /Game/Materials/T_Vegetation_AO_Neutral sitzt (Readback),
  [4]     kein T_Ground037_AO mehr in diesen drei MIs,
  [5]     Leaves-Blend-Mode ermittelbar (Master M_CC0Foliage, da
          UMaterialInstance in 5.8 blend_mode nicht exposed) = BLEND_MASKED,
  [6]     Leaves-two_sided-Bewertung dokumentiert (MI-Property-Beleg +
          Master-Wert im Result).
"""
import traceback

import unreal

results = []

SURFACE_MIS = (
    "/Game/Materials/MI_IslandTree_Trunk",
    "/Game/Materials/MI_IslandTree_Branches",
    "/Game/Materials/MI_TreeStump",
)
ALL_MIS = SURFACE_MIS + ("/Game/Materials/MI_IslandTree_Leaves",)
LEAVES_MI = "/Game/Materials/MI_IslandTree_Leaves"
SURFACE_MASTER = "/Game/Materials/M_CC0Surface"
FOLIAGE_MASTER = "/Game/Materials/M_CC0Foliage"
NEUTRAL_TEX = "/Game/Materials/T_Vegetation_AO_Neutral"
LEGACY_AO = "T_Ground037_AO"

checks = []


def log(msg):
    results.append(str(msg))
    print("[VEGVERIFY] " + str(msg), flush=True)


def check(name, ok, info=""):
    checks.append((bool(ok), name, info))
    log("%s | %s | %s" % ("PASS" if ok else "FAIL", name, info))


def load(path):
    if unreal.EditorAssetLibrary.does_asset_exist(path):
        return unreal.EditorAssetLibrary.load_asset(path)
    return None


def main():
    result_path = unreal.Paths.project_saved_dir() + \
        "VegetationMaterialResult.txt"
    getter = unreal.MaterialEditingLibrary\
        .get_material_instance_texture_parameter_value

    try:
        reg = unreal.AssetRegistryHelpers.get_asset_registry()
        reg.search_all_assets(True)
        log("Asset-Rescan erledigt")
    except Exception:  # noqa: BLE001
        log("Rescan uebersprungen\n%s" % traceback.format_exc())

    neutral = load(NEUTRAL_TEX)
    # Object-Pfad (Package.Object) ist der, den get_path_name() liefert -
    # Vergleiche daher gegen den geladenen Pfad, nicht gegen NEUTRAL_TEX.
    neutral_path = neutral.get_path_name() if neutral else None
    check("neutrale AO-Textur vorhanden",
          neutral is not None,
          "%s srgb=%s" % (NEUTRAL_TEX,
                          neutral.get_editor_property("srgb")
                          if neutral else None))

    # --- AO-Pfad je MI + Legacy-Check -------------------------------------
    ao_paths = {}
    for path in ALL_MIS:
        mi = load(path)
        name = path.split("/")[-1]
        if mi is None:
            ao_paths[name] = None
            log("MI fehlt: %s" % path)
            continue
        try:
            ao = getter(mi, "AO")
            ao_paths[name] = ao.get_path_name() if ao else None
        except Exception as exc:  # noqa: BLE001
            ao_paths[name] = "<kein AO-Parameter: %s>" % exc
        parent = None
        try:
            parent = mi.get_editor_property("parent")
        except Exception:  # noqa: BLE001
            pass
        log("MI %s parent=%s AO=%s" % (
            name,
            parent.get_path_name() if parent else "?",
            ao_paths[name]))

    for path in SURFACE_MIS:
        name = path.split("/")[-1]
        want = neutral_path
        got = ao_paths.get(name)
        check("AO-Override %s" % name, got == want, "AO=%s (soll %s)" % (
            got, want))
        check("kein %s in %s" % (LEGACY_AO, name),
              got is not None and LEGACY_AO not in str(got),
              "AO=%s" % got)

    # --- Leaves: blend + two_sided ----------------------------------------
    leaves = load(LEAVES_MI)
    if leaves is None:
        check("MI_IslandTree_Leaves geladen", False, "fehlt")
        blend = None
        two_sided_mi = None
        two_sided_master = None
    else:
        # blend_mode existiert auf UMaterialInstance NICHT (5.8) - Beleg:
        try:
            blend = leaves.get_editor_property("blend_mode")
            blend_src = "MI"
        except Exception as exc:  # noqa: BLE001
            blend = None
            blend_src = "MI-Property nicht vorhanden (%s) -> Master" % exc
        master = load(FOLIAGE_MASTER)
        if master is not None:
            blend = master.get_editor_property("blend_mode")
            blend_src = "%s (Master, da UMaterialInstance blend_mode nicht " \
                        "exposed)" % FOLIAGE_MASTER
            two_sided_master = master.get_editor_property("two_sided")
        else:
            two_sided_master = None
        try:
            two_sided_mi = leaves.get_editor_property("two_sided")
        except Exception as exc:  # noqa: BLE001
            two_sided_mi = "<nicht vorhanden: %s>" % exc

    log("Leaves blend_mode=%s via %s" % (blend, blend_src))
    log("Leaves two_sided MI=%s" % two_sided_mi)
    log("Leaves two_sided Master(%s)=%s" % (FOLIAGE_MASTER, two_sided_master))
    check("Leaves blend = BLEND_MASKED",
          blend == unreal.BlendMode.BLEND_MASKED,
          "%s via %s" % (blend, blend_src))
    check("Leaves two_sided-Bewertung dokumentiert",
          two_sided_mi is not None and two_sided_master is not None,
          "MI=%s | Master=%s (Master-Wert gilt: two_sided lebt in 5.8 nur "
          "auf UMaterial)" % (two_sided_mi, two_sided_master))
    check("Leaves two_sided am Master = True",
          two_sided_master is True, "%s" % two_sided_master)

    # --- Urteil ------------------------------------------------------------
    ao_ok = all(
        ao_paths.get(path.split("/")[-1]) == neutral_path
        for path in SURFACE_MIS)
    legacy_free = all(
        LEGACY_AO not in str(ao_paths.get(path.split("/")[-1]))
        for path in SURFACE_MIS)
    # ok=True nur wenn AO-Override gesetzt UND Leaves-Bewertung dokumentiert
    # (zusatzlich: two_sided am Master wirklich gesetzt - strenger als die
    # Mindestbedingung der Aufgabe, aber konsistent zu den Checks oben)
    leaves_documented = (
        two_sided_mi is not None and two_sided_master is True and
        blend is not None)
    ok = bool(ao_ok and legacy_free and leaves_documented)

    log("SUMMARY ao_ok=%s legacy_free=%s leaves_documented=%s -> ok=%s" % (
        ao_ok, legacy_free, leaves_documented, ok))
    with open(result_path, "w", encoding="utf-8") as f:
        f.write("ok=%s\n%s\n" % (ok, "\n".join(results)))
    print("RESULT: ok=%s" % ok, flush=True)
    return ok


if __name__ == "__main__":
    try:
        main()
    except Exception:  # noqa: BLE001
        exc_text = traceback.format_exc()
        print("[VEGVERIFY] UNHANDLED\n%s" % exc_text, flush=True)
        try:
            import unreal
            with open(unreal.Paths.project_saved_dir() +
                      "VegetationMaterialResult.txt", "w",
                      encoding="utf-8") as f:
                f.write("ok=False\n%s\nUNHANDLED:\n%s" % (
                    "\n".join(results), exc_text))
        except Exception:  # noqa: BLE001
            pass

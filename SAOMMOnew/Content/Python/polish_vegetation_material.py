"""#45 Vegetation-Material-Polish: neutraler AO-Override + two_sided Leaves.

Run: UnrealEditor-Cmd.exe <uproject> -run=pythonscript -script="<this>"

Problem (offene Punkte aus #41d/#41f):
  Die MIs MI_IslandTree_Trunk / MI_IslandTree_Branches / MI_TreeStump haengen
  an M_CC0Surface und erben dort den AO-Parameter-Default T_Ground037_AO -
  eine Ground-Textur, die zu unseren CC0-Vegetations-Saetzen gehoert (unsere
  Sets haben ueberhaupt keine AO-Karte).

Loesung (Option A, minimal - Begruendung):
  Selbst generierte 1x1-weisse Textur T_Vegetation_AO_Neutral (sRGB=False)
  erzeugen und als AO-Parameter in die drei MIs setzen. Weiss heisst
  Ambient-Occlusion = 1 = neutral, d.h. exakt der Zustand "keine AO-Karte" -
  ohne dass der falsche Ground-Default durchschlaegt. Option B (opaker
  Master ohne AO-Parameter) waere aufwändiger: sie aendert den Master-Graph
  und betreffe alle M_CC0Surface-Instanzen ausserhalb der Vegetation.
  Weisse Engine-Texturen (/Engine/...WhiteTexture) sind headless NICHT
  ladbar (in #45 geprueft: alle Kandidaten None), darum die eigene Karte.
  Die Karte ist selbst generiert (1x1 PNG aus Python, weiss) - keine
  externe Quelle, deshalb keine ASSET-LICENSES.csv-Zeile.

Two-sided Leaves (Bewertung + Entscheidung):
  MI_IslandTree_Leaves liegt an M_CC0Foliage (BLEND_MASKED). In UE 5.8
  existiert "two_sided" nur auf UMaterial (bTwoSided), NICHT auf
  UMaterialInstance: get_editor_property("two_sided") auf der MI wirft
  "Failed to find property 'two_sided' ... on 'MaterialInstanceConstant'"
  (Beleg steht im Result). Setzen geht also nur am Master - und der
  Master M_CC0Foliage wird ausschliesslich von Foliage-Instanzen
  genutzt, zwei-seitige Blätter sind genau das, was man fuer
  Laubflaechen will (kein Culled-Backface-Rueckseitenloch der Blätter).
  -> two_sided=True auf M_CC0Foliage.

Idempotent. Schreibt <Saved>/VegetationMaterialPolishResult.txt und
RESULT: ok=<bool>. Die unabhaengige Nachpruefung macht
verify_vegetation_material.py (frischer Editor-Lauf).
"""
import os
import struct
import traceback
import zlib

import unreal

results = []

SURFACE_MIS = (
    "/Game/Materials/MI_IslandTree_Trunk",
    "/Game/Materials/MI_IslandTree_Branches",
    "/Game/Materials/MI_TreeStump",
)
LEAVES_MI = "/Game/Materials/MI_IslandTree_Leaves"
FOLIAGE_MASTER = "/Game/Materials/M_CC0Foliage"
NEUTRAL_TEX = "/Game/Materials/T_Vegetation_AO_Neutral"
LEGACY_AO = "T_Ground037_AO"


def log(msg):
    results.append(str(msg))
    print("[VEGPOLISH] " + str(msg), flush=True)


def safe(label, fn):
    try:
        return fn()
    except Exception:  # noqa: BLE001 - Probeschleife, Beleg ins Result
        log("%s EXC:\n%s" % (label, traceback.format_exc()))
        return None


def load(path):
    if unreal.EditorAssetLibrary.does_asset_exist(path):
        return unreal.EditorAssetLibrary.load_asset(path)
    return None


def write_png_1x1_white(path):
    """1x1 weisses RGBA-PNG - selbst generiert, keine externe Quelle."""
    def chunk(tag, data):
        c = tag + data
        return struct.pack(">I", len(data)) + c + struct.pack(
            ">I", zlib.crc32(c) & 0xffffffff)
    raw = b"\x00" + bytes((255, 255, 255, 255))  # Filter0 + weiss
    ihdr = struct.pack(">IIBBBBB", 1, 1, 8, 6, 0, 0, 0)
    png = (b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", ihdr) +
           chunk(b"IDAT", zlib.compress(raw)) + chunk(b"IEND", b""))
    with open(path, "wb") as f:
        f.write(png)


def ensure_neutral_texture():
    """T_Vegetation_AO_Neutral anlegen (falls weg) und sRGB=False erzwingen."""
    dest_path = NEUTRAL_TEX
    if not unreal.EditorAssetLibrary.does_asset_exist(dest_path):
        tmp_png = os.path.join(os.environ.get("TEMP", "."),
                               "veg_ao_white_1x1.png")
        write_png_1x1_white(tmp_png)
        log("1x1 weisses PNG erzeugt: %s (%d bytes, self-generated)"
            % (tmp_png, os.path.getsize(tmp_png)))
        task = unreal.AssetImportTask()
        task.filename = os.path.abspath(tmp_png)
        task.destination_path = "/Game/Materials"
        task.destination_name = "T_Vegetation_AO_Neutral"
        task.automated = True
        task.save = False
        task.replace_existing = False
        try:
            unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks(
                [task])
            log("import ok: %s" % dest_path)
        except Exception:  # noqa: BLE001
            log("IMPORT-FAIL\n%s" % traceback.format_exc())
            return None
    tex = load(dest_path)
    if tex is None:
        log("FAIL: %s fehlt nach Import" % dest_path)
        return None
    # AO ist linear auszuwerten: sRGB muss aus sein (sonst wird Weiss
    # beim Srgb-decode "heller" interpretiert - hier eh 255, aber sauber).
    try:
        tex.set_editor_property("srgb", False)
    except Exception:  # noqa: BLE001
        log("srgb=False fehlgeschlagen\n%s" % traceback.format_exc())
    saved = unreal.EditorAssetLibrary.save_asset(dest_path)
    srgb = tex.get_editor_property("srgb")
    log("neutral AO-Textur: %s srgb=%s saved=%s"
        % (tex.get_path_name(), srgb, saved))
    if not saved:
        log("FAIL: %s nicht gespeichert" % dest_path)
        return None
    if srgb is not False:
        log("FAIL: srgb=%s (muss False sein - AO ist linear)" % srgb)
        return None
    return tex


def apply_ao_override(neutral):
    """AO-Override auf die drei M_CC0Surface-Instanzen + Readback."""
    getter = unreal.MaterialEditingLibrary\
        .get_material_instance_texture_parameter_value
    ok = True
    for path in SURFACE_MIS:
        mi = load(path)
        if mi is None:
            ok = False
            log("FAIL: MI fehlt %s" % path)
            continue
        try:
            unreal.MaterialEditingLibrary\
                .set_material_instance_texture_parameter_value(
                    mi, "AO", neutral)
            log("AO-Override gesetzt: %s.AO = %s" % (
                path.split("/")[-1], neutral.get_path_name()))
        except Exception:  # noqa: BLE001
            ok = False
            log("FAIL: AO-Setzen %s\n%s" % (path, traceback.format_exc()))
            continue
        saved = unreal.EditorAssetLibrary.save_asset(path)
        got = getter(mi, "AO")
        got_path = got.get_path_name() if got else None
        same = (got_path == neutral.get_path_name())
        ok = ok and same and bool(saved)
        log("Readback %s.AO = %s (soll %s) saved=%s -> %s" % (
            path.split("/")[-1], got_path, neutral.get_path_name(), saved,
            same))
    return ok


def apply_two_sided():
    """two_sided bewerten: MI-Property existiert nicht, Master-Setzung."""
    mi = load(LEAVES_MI)
    if mi is None:
        log("FAIL: %s fehlt" % LEAVES_MI)
        return False, "MI fehlt"

    # Beweis, dass die MI-Property in 5.8 nicht existiert:
    mi_probe = None
    try:
        mi_probe = mi.get_editor_property("two_sided")
        log("MI two_sided direkt lesbar: %s" % mi_probe)
    except Exception as exc:  # noqa: BLE001
        log("MI hat KEINE two_sided-Property (UE 5.8, UMaterialInstance "
            "erbt bTwoSided nur vom UMaterial-Master): %s" % exc)

    master = load(FOLIAGE_MASTER)
    if master is None:
        log("FAIL: %s fehlt" % FOLIAGE_MASTER)
        return False, "Master fehlt"
    before = master.get_editor_property("two_sided")
    try:
        master.set_editor_property("two_sided", True)
    except Exception:  # noqa: BLE001
        log("two_sided setzen fehlgeschlagen\n%s" % traceback.format_exc())
        return False, "setzen fehlgeschlagen"
    after = master.get_editor_property("two_sided")
    saved = unreal.EditorAssetLibrary.save_asset(FOLIAGE_MASTER)
    log("M_CC0Foliage two_sided %s -> %s saved=%s (Begruendung: zwei-"
        "seitige Blätter gegen Culled-Backface; betrifft nur Foliage)"
        % (before, after, saved))
    documented = True  # Bewertung steht im Result (MI-Weg gescheitert,
    # Master-Weg gesetzt + belegt)
    return (bool(after) and bool(saved)), documented


def main():
    result_path = unreal.Paths.project_saved_dir() + \
        "VegetationMaterialPolishResult.txt"
    all_ok = True

    neutral = ensure_neutral_texture()
    if neutral is None:
        all_ok = False
    else:
        all_ok = apply_ao_override(neutral) and all_ok

    ts_ok, ts_doc = apply_two_sided()
    all_ok = all_ok and ts_ok and bool(ts_doc)

    # Kein Legacy-AO mehr in den drei MIs?
    getter = unreal.MaterialEditingLibrary\
        .get_material_instance_texture_parameter_value
    legacy_free = True
    for path in SURFACE_MIS:
        mi = load(path)
        got = safe("legacy read %s" % path,
                   lambda mi=mi: getter(mi, "AO"))
        gp = got.get_path_name() if got else None
        if gp is None or LEGACY_AO in gp:
            legacy_free = False
        log("Legacy-Check %s AO=%s (kein %s=%s)" % (
            path.split("/")[-1], gp, LEGACY_AO,
            gp is not None and LEGACY_AO not in gp))
    all_ok = all_ok and legacy_free

    ok = all_ok
    log("polish verify: neutral=%s two_sided_ok=%s legacy_free=%s -> %s" % (
        neutral is not None, ts_ok, legacy_free, ok))
    with open(result_path, "w", encoding="utf-8") as f:
        f.write("ok=%s\n%s\n" % (ok, "\n".join(results)))
    log("Result geschrieben: %s" % result_path)
    print("RESULT: ok=%s" % ok, flush=True)
    return ok


if __name__ == "__main__":
    try:
        main()
    except Exception:  # noqa: BLE001
        exc_text = traceback.format_exc()
        print("[VEGPOLISH] UNHANDLED\n%s" % exc_text, flush=True)
        try:
            import unreal
            with open(unreal.Paths.project_saved_dir() +
                      "VegetationMaterialPolishResult.txt", "w",
                      encoding="utf-8") as f:
                f.write("ok=False\n%s\nUNHANDLED:\n%s" % (
                    "\n".join(results), exc_text))
        except Exception:  # noqa: BLE001
            pass

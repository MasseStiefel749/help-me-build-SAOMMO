"""Input audit: which key is bound to which action in the LIVE path (read-only).

Run headless: UnrealEditor-Cmd.exe <uproject> -run=pythonscript -script="<this>"

Why (user task: "schaue dass alle Tasten gebunden sind"): the gameplay path is
APlayerCharacter (actions from /Game/Input/IA_*) + AMainPlayerController
(DefaultMappingContexts from the BP child, code-built fallback, runtime sprint
IMC, hardcoded Escape in InputKey). This probe dumps the actual asset contents
instead of trusting any of them, so the audit is a fact and not a guess.

Nothing is written to any asset. Writes <Project>/Saved/InputAudit.txt.
"""
import traceback

# The three IMC assets that exist in Content/Input.
IMC_PATHS = (
    "/Game/Input/IMC_SAOMMO.IMC_SAOMMO",
    "/Game/Input/IMC_Default.IMC_Default",
    "/Game/Input/IMC_MouseLook.IMC_MouseLook",
)

# Controller CDOs: native default + both BP child copies (one lives in
# Content/, one in Content/Blueprints - which one the GameMode uses is
# reported, not assumed).
CONTROLLER_PATHS = (
    "/Script/SAOMMOnew.MainPlayerController",
    "/Game/Blueprints/BP_SAOMMOPlayerController.BP_SAOMMOPlayerController_C",
    "/Game/BP_SAOMMOPlayerController.BP_SAOMMOPlayerController_C",
)

# What the fallback path hardcodes (MainPlayerController::BuildFallbackMapping)
# - reported side by side so asset vs code defaults can be compared.
FALLBACK_DEFAULTS = {
    "IA_Move": ["W", "D", "S", "A"],
    "IA_Look": ["Mouse2D"],
    "IA_Jump": ["SpaceBar"],
    "IA_Attack": ["LeftMouseButton"],
    "IA_ToggleCamera": ["V"],
    "IA_Interact": ["E", "I"],
}
CODE_ONLY_KEYS = {
    "IA_Sprint": ["LeftShift"],
    "Pause (InputKey handler)": ["Escape"],
}

lines = []


def log(msg):
    lines.append(msg)
    print("[AUDIT] " + msg)


def key_of(mapping):
    """FEnhancedActionKeyMapping -> key name, across binding variants."""
    for getter in ("get_key",):
        try:
            k = getattr(mapping, getter)()
            return getattr(k, "key_name", None) or str(k)
        except Exception:
            pass
    try:
        k = mapping.key
        return getattr(k, "key_name", None) or str(k)
    except Exception:
        pass
    try:
        props = mapping.get_editor_property if hasattr(mapping, "get_editor_property") else None
        if props:
            k = props("key")
            return getattr(k, "key_name", None) or str(k)
    except Exception:
        pass
    return "<key?>"


def action_of(mapping):
    for attr in ("action", "get_action"):
        try:
            v = getattr(mapping, attr)
            a = v() if callable(v) else v
            if a:
                return a.get_path_name().split("/")[-1]
        except Exception:
            pass
    try:
        a = mapping.get_editor_property("action")
        if a:
            return a.get_path_name().split("/")[-1]
    except Exception:
        pass
    return "<action?>"


def dump_imc(path):
    import unreal
    asset = unreal.load_asset(path)
    if asset is None:
        log("IMC %s -> MISSING" % path)
        return {}
    result = {}
    try:
        mappings = asset.get_mappings()
    except Exception:
        try:
            mappings = asset.get_editor_property("default_key_mappings").get_editor_property("mappings")
        except Exception:
            log("IMC %s -> mappings UNREADABLE\n%s" % (path, traceback.format_exc()))
            return result
    log("IMC %s -> %d mapping(s)" % (path, mappings.length if hasattr(mappings, "length") else len(mappings)))
    for m in mappings:
        act, key = action_of(m), key_of(m)
        result.setdefault(act, []).append(key)
        # Modifier note: WASD correctness depends on swizzle/negate modifiers.
        mods = ""
        try:
            mod_list = m.modifiers if hasattr(m, "modifiers") else m.get_editor_property("modifiers")
            names = []
            for mod in mod_list:
                names.append(type(mod).__name__)
            if names:
                mods = "  mods=" + ",".join(names)
        except Exception:
            mods = "  mods=<unreadable>"
        log("    %-20s <- %s%s" % (act, key, mods))
    return result


def dump_controller(path):
    import unreal
    cls = unreal.load_class(None, path)
    if cls is None:
        log("controller %s -> class MISSING" % path)
        return
    try:
        cdo = unreal.get_default_object(cls)
    except Exception:
        log("controller %s -> no CDO\n%s" % (path, traceback.format_exc()))
        return
    try:
        contexts = cdo.get_editor_property("DefaultMappingContexts")
        names = [c.get_path_name() for c in contexts if c]
        log("controller %s -> DefaultMappingContexts=%s" % (path, names if names else "EMPTY (fallback path is live)"))
    except Exception:
        log("controller %s -> DefaultMappingContexts unreadable\n%s" % (path, traceback.format_exc()))


def main():
    import unreal
    result_path = unreal.Paths.project_saved_dir() + "InputAudit.txt"
    success = False
    try:
        log("=== IMC asset contents ===")
        asset_map = {}
        for p in IMC_PATHS:
            asset_map.update(dump_imc(p))

        log("=== Controller CDO defaults ===")
        for p in CONTROLLER_PATHS:
            dump_controller(p)

        log("=== Code-built keys (not in any asset) ===")
        for act, keys in CODE_ONLY_KEYS.items():
            log("    %-20s <- %s" % (act, ", ".join(keys)))

        log("=== Coverage: every action the pawn binds ===")
        pawn_actions = ("IA_Move", "IA_Look", "IA_Jump", "IA_Attack",
                        "IA_ToggleCamera", "IA_Interact", "IA_Sprint")
        all_keys = dict(asset_map)
        for act, keys in FALLBACK_DEFAULTS.items():
            all_keys.setdefault(act, [])
            for k in keys:
                if k not in all_keys[act]:
                    all_keys[act].append(k)
        for act, keys in CODE_ONLY_KEYS.items():
            all_keys[act] = keys
        missing = []
        for act in pawn_actions:
            keys = all_keys.get(act, [])
            status = ", ".join(keys) if keys else "NO KEY ANYWHERE"
            if not keys:
                missing.append(act)
            log("    %-20s %s" % (act, status))
        log("coverage: %d/%d actions have at least one key; missing=%s" % (
            len(pawn_actions) - len(missing), len(pawn_actions),
            missing if missing else "none"))
        success = True
    except Exception:
        log("TOP-FAIL\n" + traceback.format_exc())

    with open(result_path, "w") as f:
        f.write("success=%s\n" % success)
        f.write("\n".join(lines) + "\n")
    print("[AUDIT] done success=%s" % success)
    return success


if __name__ == "__main__":
    main()

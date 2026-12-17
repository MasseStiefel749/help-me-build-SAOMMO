"""Read-only lighting/exposure probe (follow-up to backlog #39b).

Run headless: UnrealEditor-Cmd.exe <uproject> -run=pythonscript -script="<this>"

Why: the three zone screenshots (Saved/Screenshots/zone*_*.png, run
2026-12-10) are blown out - the per-zone tone of the atmosphere pass is not
readable. Before touching any value we need the ACTUAL numbers in the map:
sun, skylight, atmosphere, post-process exposure. Band 6 section 10 (read
the current implementation first) / section 19 (no assumptions).

Writes <Project>/Saved/LightingProbe.txt. Never writes to the map.
"""
import traceback

MAP_PATH = "/Game/Levels/StartingReach/L_StartingReach"

lines = []


def log(msg):
    lines.append(msg)
    print("[LPROBE] " + msg)


def dump(obj, names):
    for n in names:
        try:
            v = obj.get_editor_property(n)
        except Exception as exc:
            log("    %s = <unreadable: %s>" % (n, exc))
            continue
        if hasattr(v, "__class__") and v.__class__.__module__ == "unreal":
            v = str(v)
        log("    %s = %s" % (n, v))


def main():
    import unreal

    result_path = unreal.Paths.project_saved_dir() + "LightingProbe.txt"
    ok = False
    try:
        ok_load = unreal.EditorLoadingAndSavingUtils.load_map(MAP_PATH)
        log("load -> %s" % ok_load)
        if not ok_load:
            raise RuntimeError("map load failed")

        subsys = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
        wanted = ("DirectionalLight", "SkyLight", "SkyAtmosphere",
                  "PostProcessVolume", "PostProcessComponent",
                  "ExponentialHeightFog", "VolumetricCloud", "PointLight")
        for a in subsys.get_all_level_actors():
            cls = type(a).__name__
            if cls not in wanted:
                continue
            loc = a.get_actor_location()
            log("ACTOR %s [%s] (%.0f, %.0f, %.0f)" % (
                a.get_actor_label(), cls, loc.x, loc.y, loc.z))
            comps = []
            for c in ("LightComponent", "PostProcessComponent"):
                comp = a.get_component_by_class(getattr(unreal, c, None)) \
                    if getattr(unreal, c, None) is not None else None
                if comp is not None:
                    comps.append((c, comp))
            if not comps:
                # Component name differs per actor type: try the generic
                # walk instead of guessing class names.
                try:
                    for comp in a.components:
                        comps.append((type(comp).__name__, comp))
                except Exception:
                    pass
            for cname, comp in comps:
                log("  COMPONENT %s" % cname)
                if "Light" in cname:
                    dump(comp, ("intensity", "attenuation_radius",
                                "use_temperature", "temperature",
                                "mobility", "cast_shadows",
                                "light_source_type", "inner_cone_angle",
                                "outer_cone_angle", "volumetric_scattering_intensity"))
                if "PostProcess" in cname:
                    dump(comp, ("priority", "unbound", "blend_radius",
                                "blend_weight"))
                    try:
                        s = comp.get_editor_property("settings")
                        dump(s, ("override_auto_exposure_method",
                                 "auto_exposure_method",
                                 "override_auto_exposure_bias",
                                 "auto_exposure_bias",
                                 "override_auto_exposure_min_brightness",
                                 "auto_exposure_min_brightness",
                                 "override_auto_exposure_max_brightness",
                                 "auto_exposure_max_brightness",
                                 "override_bloom_intensity",
                                 "bloom_intensity",
                                 "override_white_balance_temp",
                                 "white_balance_temp",
                                 "override_color_saturation",
                                 "color_saturation"))
                    except Exception as exc:
                        log("    settings <unreadable: %s>" % exc)

        # World / post-process defaults from the world settings + console
        # variables that steer exposure.
        try:
            world = unreal.EditorLevelLibrary.get_editor_world()
            log("WORLD %s" % world.get_path_name())
            for n in ("default_post_process_settings",):
                try:
                    s = world.get_editor_property(n)
                    dump(s, ("override_auto_exposure_method",
                             "auto_exposure_method",
                             "override_auto_exposure_bias",
                             "auto_exposure_bias",
                             "override_auto_exposure_min_brightness",
                             "auto_exposure_min_brightness",
                             "override_auto_exposure_max_brightness",
                             "auto_exposure_max_brightness",
                             "override_bloom_intensity", "bloom_intensity"))
                except Exception as exc:
                    log("  world.%s <unreadable: %s>" % (n, exc))
        except Exception as exc:
            log("WORLD <unreadable: %s>" % exc)

        for cv in ("r.DefaultFeature.AutoExposure",
                   "r.DefaultFeature.Bloom",
                   "r.DefaultFeature.MotionBlur",
                   "r.ScreenPercentage"):
            try:
                log("CVAR %s = %s" % (cv, unreal.SystemLibrary.get_cvar_value(cv)))
            except Exception as exc:
                log("CVAR %s <unreadable: %s>" % (cv, exc))

        ok = True
    except Exception:
        log("TOP-FAIL\n" + traceback.format_exc())

    with open(result_path, "w") as f:
        f.write("success=%s\n" % ok)
        f.write("\n".join(lines) + "\n")
    print("[LPROBE] done success=%s" % ok)
    return ok


if __name__ == "__main__":
    main()

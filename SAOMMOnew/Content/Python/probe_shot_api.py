"""Probe: which screenshot/camera APIs does python expose in UE 5.8?

Run headless: UnrealEditor-Cmd.exe <uproject> -run=pythonscript -script="<this>"
Writes <Project>/Saved/ShotApiProbeResult.txt (backlog #39 visual review tooling).
"""
import traceback


def main():
    import unreal
    lines = []

    def scan(obj, label, needle):
        try:
            names = [n for n in dir(obj) if needle in n.lower()]
            lines.append("%s: %s" % (label, names))
        except Exception:
            lines.append("%s: <err>" % label)

    lines.append("has take_high_res_screenshot: %s" % hasattr(
        unreal.AutomationLibrary, "take_high_res_screenshot"))
    scan(unreal.AutomationLibrary, "AutomationLibrary/*screen*", "screen")
    scan(unreal.AutomationLibrary, "AutomationLibrary/*shot*", "shot")
    scan(unreal, "unreal/*screenshot*", "screenshot")
    scan(unreal, "unreal/*high_res*", "high_res")
    try:
        scan(unreal.UnrealEditorSubsystem, "UnrealEditorSubsystem/*viewport*",
             "viewport")
        scan(unreal.UnrealEditorSubsystem, "UnrealEditorSubsystem/*camera*",
             "camera")
    except Exception:
        lines.append("UnrealEditorSubsystem: missing")
    scan(unreal.EditorLevelLibrary, "EditorLevelLibrary/*camera*", "camera")
    scan(unreal.EditorLevelLibrary, "EditorLevelLibrary/*viewport*", "viewport")
    lines.append("has register_slate_post_tick_callback: %s" % hasattr(
        unreal, "register_slate_post_tick_callback"))

    try:
        import unreal as u2  # noqa
        sig = u2.AutomationLibrary.take_high_res_screenshot.__doc__
        lines.append("take_high_res_screenshot doc: %s" % sig)
    except Exception as exc:
        lines.append("doc fail: %s" % exc)

    out = unreal.Paths.project_saved_dir() + "ShotApiProbeResult.txt"
    with open(out, "w") as f:
        f.write("\n".join(lines) + "\n")
    print("[SHOTPROBE] written " + out)
    return True


if __name__ == "__main__":
    try:
        main()
    except Exception:
        print("[SHOTPROBE] FAIL\n" + traceback.format_exc())

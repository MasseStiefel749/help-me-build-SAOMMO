"""Headless zone screenshots for the visual self-review (backlog #39b/#39).

Run in EDITOR mode (renders, no GUI) with -ExecutePythonScript:
  UnrealEditor-Cmd.exe <uproject> -unattended -nosplash -stdout \\
    -abslog=<log> -ExecutePythonScript=<this file>

DO NOT use -ExecCmds="py <this file>": Start-Process quoting strips the
path and the engine executes a bare `Cmd: py` (log line, run 2026-12-10).
-ExecutePythonScript is the supported editor-mode entry (EditorPythonExecuter)
and takes a space-free path verbatim.

EditorPythonScripting.set_keep_python_script_alive(True) is required:
with the default (False) the UnrealEditor-Cmd editor closes on the next
tick after the script returns, before the slate tick callback ever fires.
After the last capture the script flips it back to False, which closes
the editor cleanly (no external kill needed).

Sets the level viewport camera per zone (Brunnfeld warm / Grauwaldrand
cool / Ruine dim+accent) and fires take_high_res_screenshot with a delay
so each capture happens while ITS camera is still active - orchestrated
via a slate tick callback, because changing the camera right after
queuing a shot would race the capture.

Writes <Project>/Saved/Screenshots/zone{1,2,3}_*.png.

REENTRANCY (observed 2026-12-10, run zoneshots3): take_high_res_screenshot
pumps nested slate ticks while it waits for its delay - the tick callback
re-entered itself 75 deep (idx still 0, so every level re-queued zone1)
and printed descending frames 164..90 while unwinding. Only one capture
per zone actually happened (three "Tracing Screenshot ... taken" lines),
but the queueing is wrong. Two guards now: advance `next` BEFORE the
latent call, and a `busy` flag that makes re-entrant invocations return
immediately.
"""
import os
import traceback

# (filename, camera location, (pitch, yaw, roll)) - placements read from
# lighting_pass.py / dress_arena.py, not guessed.
SHOTS = [
    ("zone1_brunnfeld.png",
     (1600.0, -2400.0, 850.0), (-12.8, 119.5, 0.0)),
    ("zone2_grauwaldrand.png",
     (11600.0, -1600.0, 850.0), (-9.8, 32.3, 0.0)),
    ("zone3_ruine.png",
     (17600.0, -2000.0, 850.0), (-7.1, 38.7, 0.0)),
    # Klingenhof anvil (ADR-015 #1) - added with the gear-upgrade pass so the
    # new interactable and the scrap pickups get the same visual review as the
    # three atmosphere zones. Camera looks from the platform edge at
    # Anvil_Klingenhof (6400, -250, 60).
    ("zone4_klingenhof_anvil.png",
     (5900.0, -700.0, 200.0), (-11.8, 42.0, 0.0)),
]
START_FRAME = 90    # let the editor finish loading/viewport warm-up
FRAME_GAP = 150     # ~2.5 s at 60 fps between captures
CLOSE_AFTER = 240   # frames after the last capture before closing editor
RES = (1920, 1080)


def main():
    import unreal

    out_dir = unreal.Paths.project_saved_dir() + "Screenshots"
    os.makedirs(out_dir, exist_ok=True)

    # Keep the editor alive after this script returns (see module doc).
    unreal.EditorPythonScripting.set_keep_python_script_alive(True)

    ubs = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem)
    state = {"frame": 0, "next": 0, "tasks": [], "closed": False,
             "busy": False}

    def on_tick(_dt):
        # Re-entrancy guard: take_high_res_screenshot pumps nested slate
        # ticks during its delay (see module doc) - those invocations
        # must not re-enter the queueing path.
        if state["busy"]:
            return
        state["frame"] += 1
        frame = state["frame"]
        idx = state["next"]
        if idx >= len(SHOTS):
            # All shots queued: give the last capture its delay + write
            # time, then release the keep-alive so the editor exits.
            last = START_FRAME + (len(SHOTS) - 1) * FRAME_GAP + CLOSE_AFTER
            if not state["closed"] and frame >= last:
                state["closed"] = True
                print("[SHOT] all shots queued at frame %d - closing "
                      "editor (keep-alive -> False)" % frame)
                unreal.EditorPythonScripting.set_keep_python_script_alive(
                    False)
            return
        if frame < START_FRAME + idx * FRAME_GAP:
            return
        name, loc, rot = SHOTS[idx]
        path = out_dir + "/" + name
        # Advance BEFORE the latent call: if it pumps nested ticks, they
        # see the next index and hit the frame threshold instead of
        # re-queueing this shot.
        state["next"] = idx + 1
        state["busy"] = True
        try:
            ubs.set_level_viewport_camera_info(
                unreal.Vector(*loc),
                unreal.Rotator(pitch=rot[0], yaw=rot[1], roll=rot[2]))
            task = unreal.AutomationLibrary.take_high_res_screenshot(
                RES[0], RES[1], path, force_game_view=False, delay=0.5)
            state["tasks"].append(task)
            print("[SHOT] queued %s from (%.0f, %.0f, %.0f) at frame %d" % (
                name, loc[0], loc[1], loc[2], frame))
        except Exception:
            print("[SHOT] FAIL %s\n%s" % (name, traceback.format_exc()))
        state["busy"] = False

    handle = unreal.register_slate_post_tick_callback(on_tick)
    print("[SHOT] callback registered, %d shots scheduled, keep_alive=%s" % (
        len(SHOTS), unreal.EditorPythonScripting.get_keep_python_script_alive()))


if __name__ == "__main__":
    try:
        main()
    except Exception:
        print("[SHOT] TOP-FAIL\n" + traceback.format_exc())

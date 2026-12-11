"""Check one game window and graphics session across native menus, racing and results."""
import argparse
import json
import os
from pathlib import Path
import subprocess
import tempfile
import time

from validate_game_flow import BOOT, ESCAPE, START, GameFlow, user, wait_for, window_text


def xr_navigation_environment(directory, runtime, *, small_views=False):
    manifest = directory / "runtime.json"
    manifest.write_text(json.dumps({"file_format_version": "1.0.0", "runtime": {
        "name": "xr-sim", "library_path": str(runtime.resolve(strict=True))}}))
    headset = Path(__file__).resolve().parents[1] / "tests/fixtures/xrsim_headset.json"
    if small_views:
        config = json.loads(headset.read_text())
        for view in config["views"]:
            view.update(recommendedImageRectWidth=768, recommendedImageRectHeight=640,
                        maxImageRectWidth=768, maxImageRectHeight=640)
        headset = directory / "headset.json"
        headset.write_text(json.dumps(config))
    return dict(XR_RUNTIME_JSON=str(manifest), XRSIM_DIR=str(directory), XRSIM_HEADSET_CONFIG=str(headset))


def headset_capture(run, label, expected):
    from PIL import Image

    command = run / "command.tmp"
    command.write_text(f"capture size 480 360\nshot {label}\n", encoding="ascii")
    command.replace(run / "command.txt")

    def receipt():
        try:
            return json.loads((run / "capture" / (label + ".json")).read_text())
        except (OSError, ValueError):
            return None
    frame = wait_for(label + " headset capture", receipt)
    assert frame["sessionState"] == "FOCUSED"
    assert [layer["type"] for layer in frame["layers"]] == expected, frame["layers"]
    assert frame["gate"]["outOfOrder"] == frame["gate"]["discarded"] == 0
    for side in ("left", "right"):
        with Image.open(run / "capture" / f"{label}_{side}.png") as eye:
            low, high = eye.convert("L").getextrema()
            assert high - low > 20, f"{label}: empty {side} eye"
    print(label, expected, "XR frame", frame["frameIndex"], flush=True)
    return frame["frameIndex"]


def blue_lake(flow, host, run, vr, check):
    from PIL import ImageGrab

    def screen(caption, key=None, timeout=40):
        source = window_text(host)
        next_press = 0
        def current():
            nonlocal next_press
            assert flow.owned(host), "Game window replaced"
            if not vr and user.GetForegroundWindow() != host:
                try:
                    flow.focus(host)
                except AssertionError:
                    return False
            if flow.find_window(BOOT, caption) == host:
                return True
            if key and window_text(host) == source and time.monotonic() >= next_press:
                flow.key(host, key)
                next_press = time.monotonic() + 2.75
        wait_for(caption, current, timeout)
        check(caption)

    def confirm(caption):
        screen(caption, START)

    def select(key, caption):
        screen(caption, key)

    def capture(name, layers):
        if vr:
            headset_capture(run, name, layers)
        else:
            ImageGrab.grab(window=host).save(run / (name + ".png"))

    select(0x28, "Stunt Trax — Game Selection")
    confirm("Car Selection")
    confirm("Input Your Name")
    confirm("Stunt Trax — ROCK FIELD")
    select(0x26, "Stunt Trax — ICE DANCE")
    select(0x27, "Stunt Trax — BLUE LAKE")
    capture("board", ["quad"])
    confirm("Stunt Trax Records")
    confirm("Blue Lake — Trailer")
    for attempt in range(2):
        screen("Blue Lake — Driving")
        if attempt == 0:
            # Capture the course in motion after the trailer has cleared the playfield.
            time.sleep(20)
            screen("Blue Lake — Driving")
        capture(f"driving-{attempt+1}", ["projection", "quad"])
        screen("Blue Lake — Finish", timeout=190)
        confirm("Blue Lake — Records")
        capture(f"records-{attempt+1}", ["quad"])
        scores = (run / "blue-lake.sav").read_text().splitlines()
        assert scores == [f"BLUE-LAKE-1 {attempt+1}"] + ["1 AAA 36 35"] * (attempt+1), scores
        confirm("Blue Lake — Try Again")
        print(f"{run.name} finish {attempt+1}: 36 stars, 35 seconds", flush=True)
        if attempt == 0:
            confirm("Blue Lake — Trailer")
        else:
            flow.key(host, 0x28)
            confirm("Stunt Trax — BLUE LAKE")


def vr_picker(flow, run, course):
    # Direct launch lands on the Easy Ride grid. Target only this process with
    # window messages; menu input in VR follows headset focus.
    host = flow.window(BOOT, "Easy Ride VR")
    def key(vk):
        assert user.PostMessageW(host, 0x0100, vk, 1)
        time.sleep(.12)
        assert user.PostMessageW(host, 0x0101, vk, 0xC0000001)
    def screen(title):
        assert flow.window(BOOT, title) == host
    key(ESCAPE)
    screen("Easy Ride  /  Coupe — Quick Race")
    if course == "Night Owl":
        key(0x25)
    else:
        key(0x27)
        screen("Aqua Tunnel  /  Coupe — Quick Race")
        key(0x27)
    screen(f"{course}  /  Coupe — Quick Race")
    key(0x26)
    screen(f"{course}  /  F-Type — Quick Race")
    headset_capture(run, "picker", ["quad"])
    key(START)
    screen(f"{course} VR")
    headset_capture(run, "grid", ["projection", "quad"])
    key(ESCAPE)
    screen(f"{course}  /  F-Type — Quick Race")
    headset_capture(run, "returned-picker", ["quad"])
    user.PostMessageW(host, 0x10, 0, 0)


def exercise(args, style, folder):
    run = folder / style
    run.mkdir()
    env = os.environ.copy()
    vr = style.startswith("VR")
    flags = {"Original": [], "N64": ["--n64", "--n64-240p", "--borderless"],
             "Remastered": ["--remastered", "--msaa", "4"], "VR": ["--vr", "--vr-scale", "60"],
             "VR N64": ["--vr", "--n64", "--vr-scale", "60"],
             "VR Remastered": ["--vr", "--remastered", "--vr-scale", "60"]}[style]
    if vr:
        env.update(xr_navigation_environment(run, args.xrsim))
    command = [args.preview, "--race" if args.vr_picker else "--game", "--world", args.world, "--rom", args.rom,
               "--progress-file", run / "progress.sav", "--width", "960", "--height", "540", *flags]
    if args.vr_picker:
        command.extend(["--car", "coupe"])
    if args.blue_lake:
        command.extend(["--stunt-replay", "blue-lake",
                        Path(__file__).resolve().parents[1] / "tests/fixtures/blue_lake_4wd_inputs.csv"])
    log = run / "game.log"
    with log.open("wb") as stream:
        proc = subprocess.Popen(command, cwd=run, env=env, stdout=stream, stderr=subprocess.STDOUT,
                                creationflags=subprocess.CREATE_NO_WINDOW)
    try:
        flow = GameFlow(proc.pid)
        if args.vr_picker:
            def grid_ready():
                try:
                    state = json.loads((run / "state.json").read_bytes())
                except (OSError, ValueError):
                    return False
                return state["sessionState"] == "FOCUSED" and state["layeredFrames"] >= 2
            wait_for("initial headset grid", grid_ready)
            vr_picker(flow, run, args.vr_picker)
            assert proc.wait(12) == 0
            assert log.read_bytes().count(b"Desktop renderer ready") == 1
            print(f"{args.vr_picker} VR picker, grid and back passed", flush=True)
            return
        host = flow.window(BOOT, "Stunt Race FX")
        flow.focus(host)
        initial_style = user.GetWindowLongW(host, -16)
        def check(caption):
            assert flow.window(BOOT, caption) == host
            assert user.GetWindowLongW(host, -16) == initial_style
            assert log.read_bytes().count(b"Desktop renderer ready") == 1
        if vr:
            wait_for("headset focus", lambda: (run / "state.json").exists())
        time.sleep(9.2)
        if vr:
            headset_capture(run, "title", ["quad"])
        flow.confirm_to(host, BOOT, "Speed Trax — Game Selection")
        if args.blue_lake:
            blue_lake(flow, host, run, vr, check)
            user.PostMessageW(host, 0x10, 0, 0)
            assert proc.wait(12) == 0
            assert b"Stunt audio:" not in log.read_bytes(), "Blue Lake audio failed to initialize"
            if vr:
                assert (run / "openxr-last-drive.log").read_text().count("Eye targets ") == 1
            print(f"{style}: Blue Lake passed on one HWND {host:#x} and one renderer", flush=True)
            return
        flow.confirm_to(host, BOOT, "Car Selection")
        flow.confirm_to(host, BOOT, "Input Your Name")
        flow.confirm_to(host, BOOT, "Speed Trax")
        flow.confirm_to(host, BOOT, "Play")
        suffix = {"Original": "", "N64": " (N64 mode)", "Remastered": " Remastered", "VR": "",
                  "VR N64": " (N64 mode)", "VR Remastered": " Remastered"}[style]
        flow.confirm_to(host, BOOT, "Easy Ride" + suffix)
        check("Easy Ride" + suffix)
        if vr:
            headset_capture(run, "championship-race", ["projection", "quad"])
        flow.key(host, ord("R"))
        check("RETIRE FROM RACE? — Retire")
        if vr:
            headset_capture(run, "retire", ["quad"])
        flow.confirm_to(host, BOOT, "RETIRED — Use spare and retry")
        flow.confirm_to(host, BOOT, "Easy Ride" + suffix)
        check("Easy Ride" + suffix)
        flow.key(host, ESCAPE)
        check("Speed Trax — Game Selection")
        flow.key(host, 0x09)
        check("Easy Ride  /  4WD — Quick Race")
        def aqua_selected():
            if window_text(host).endswith("Easy Ride  /  4WD — Quick Race"):
                flow.key(host, 0x27)
            return flow.find_window(BOOT, "Aqua Tunnel  /  4WD — Quick Race")
        wait_for("Aqua Tunnel highlighted", aqua_selected)
        check("Aqua Tunnel  /  4WD — Quick Race")
        flow.confirm_to(host, BOOT, "Aqua Tunnel" + (" VR" if vr else suffix))
        check("Aqua Tunnel" + (" VR" if vr else suffix))
        if vr:
            headset_capture(run, "quick-race", ["projection", "quad"])
        flow.key(host, ESCAPE)
        check("Quick Race")
        flow.key(host, ESCAPE)
        check("Speed Trax — Game Selection")
        if vr:
            headset_capture(run, "returned-menu", ["quad"])
            flow.key(host, 0x28)
            check("Stunt Trax — Game Selection")
            flow.confirm_to(host, BOOT, "Car Selection")
            flow.confirm_to(host, BOOT, "Input Your Name")
            flow.confirm_to(host, BOOT, "Stunt Trax — ROCK FIELD")
            flow.confirm_to(host, BOOT, "Stunt Trax Records")
            flow.confirm_to(host, BOOT, "Rock Field — Trailer")
            check("Rock Field — Driving")
            headset_capture(run, "stunt-race", ["projection", "quad"])
            flow.key(host, ord("R"))
            check("Rock Field — Trailer")
            flow.key(host, ESCAPE)
            check("Stunt Trax — ROCK FIELD")
            headset_capture(run, "stunt-board", ["quad"])
        user.PostMessageW(host, 0x10, 0, 0)
        assert proc.wait(12) == 0
        if vr:
            xr_log = (run / "openxr-last-drive.log").read_text()
            assert xr_log.count("Eye targets ") == 1 and "Menu panel submissions " in xr_log
        print(f"{style}: one HWND {host:#x} and one renderer", flush=True)
    except Exception:
        if proc.poll() is None and (active := flow.find_window(BOOT)):
            print("Last screen", window_text(active), flush=True)
        raise
    finally:
        if proc.poll() is None:
            proc.terminate()
            proc.wait(10)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ("preview", "world", "rom", "output"):
        parser.add_argument("--" + name, type=Path, required=True)
    parser.add_argument("--xrsim", type=Path)
    parser.add_argument("--blue-lake", action="store_true", help="Finish Blue Lake twice from its Stunt Trax card")
    parser.add_argument("--vr-picker", nargs="?", const="Sunset Valley", choices=["Sunset Valley", "Night Owl"], help="Check car selection, grid and return in xr-sim")
    parser.add_argument("--style", choices=["Original", "N64", "Remastered", "VR", "VR N64", "VR Remastered"], action="append")
    args = parser.parse_args()
    for name in ("preview", "world", "rom"):
        setattr(args, name, getattr(args, name).resolve(strict=True))
    if args.vr_picker and (args.blue_lake or args.style not in (None, ["VR"])):
        parser.error("--vr-picker requires VR and cannot be combined with --blue-lake")
    styles = args.style or (["VR"] if args.vr_picker else ["VR", "Original", "N64", "Remastered"])
    if any(style.startswith("VR") for style in styles) and not args.xrsim:
        parser.error("VR requires --xrsim with the simulator runtime DLL")
    args.output.mkdir(parents=True, exist_ok=True)
    folder = Path(tempfile.mkdtemp(prefix="navigation-", dir=args.output.resolve()))
    print(folder, flush=True)
    for style in styles:
        exercise(args, style, folder)


if __name__ == "__main__":
    main()

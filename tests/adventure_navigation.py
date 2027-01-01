"""Exercise the island from Game Selection and share one test profile between desktop and OpenXR."""
import argparse
import os
from pathlib import Path
import subprocess
import sys
import tempfile
import time

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
from validate_game_flow import BOOT, START, GameFlow, run_on_private_desktop, user, wait_for, window_text
from validate_seamless_navigation import headset_capture, xr_navigation_environment


def visit(args, run, vr, returning=False, race_bay=False, arena=False, vendor=None, home=None):
    from PIL import Image, ImageChops, ImageStat
    directory = run / ("arena-entry" if arena else "race-start" if race_bay else "desktop-return" if returning else "vr" if vr else "desktop")
    env = os.environ.copy()
    if vendor is not None:
        directory = run / ("dealer-" + str(vendor))
        env["SRF_TEST_ISLAND_VENDOR"] = str(vendor)
    if home:
        directory = run / home
        if home == "purchase":
            env["SRF_TEST_ISLAND_HOUSE"] = "1"
    directory.mkdir()
    if arena:
        env["SRF_TEST_ISLAND_ARENA"] = "1"
    if race_bay:
        env["SRF_TEST_ISLAND_RACE_BAY"] = "1"
    if vr:
        env.update(xr_navigation_environment(directory, args.xrsim, small_views=True))
    command = [args.preview.resolve(), "--world", args.world.resolve(), "--rom", args.rom.resolve(),
               "--progress-file", run / "progress.sav", "--game", "--custom-content",
               "--width", "1280" if args.pause else "800", "--height", "720" if args.pause else "600"]
    if args.style != "classic":
        command.append("--"+args.style)
    if vr:
        command.extend(["--vr", "--vr-scale", "75"])
    with (directory / "game.log").open("w") as log:
        process = subprocess.Popen(command, cwd=directory, env=env, stdout=log, stderr=log)
    try:
        flow = GameFlow(process.pid, directory)
        hwnd = flow.window(BOOT, "Stunt Race FX")
        flow.confirm_to(hwnd, BOOT, "Game Selection")
        time.sleep(1.1)
        flow.key(hwnd, 0x72)
        if not (race_bay or arena or vendor is not None or home == "purchase"):
            flow.window(BOOT, "Home garage")
            time.sleep(.5)
            if vr:
                headset_capture(directory, "home", ["projection", "quad"])
            else:
                flow.frame(hwnd).save(directory / "home.png")
            if home == "restart":
                flow.key(hwnd, 0x27)
                flow.frame(hwnd).save(directory / "choose-car.png")
                flow.key(hwnd, 0x26)
                for i in range(4):
                    if i:
                        flow.key(hwnd, 0x28)
                    flow.key(hwnd, 0x27)
                time.sleep(.5)
                flow.frame(hwnd).save(directory / "customize.png")
                flow.key(hwnd, START)
                flow.key(hwnd, 0x26)
                flow.key(hwnd, 0x27)
                flow.key(hwnd, 0x1b)  # discard a second edit
            flow.key(hwnd, START)
            flow.window(BOOT, "Leaving garage")
            if not vr:
                for i in range(3):
                    time.sleep(.55)
                    flow.frame(hwnd).save(directory / f"exit-{i}.png")
        flow.window(BOOT, "Stunt Island")
        time.sleep(1)
        if home:
            def capture(name):
                time.sleep(.45)
                frame = flow.frame(hwnd).convert("RGB")
                frame.save(directory / (name + ".png"))
                return frame
            capture("road")
            if home == "purchase":
                user.PostMessageW(hwnd, 0x100, ord("W"), 1)
                try:
                    time.sleep(1.6)
                    capture("arrival")
                    flow.window(BOOT, "Buy & save")
                    assert "Coral House" in window_text(hwnd)
                finally:
                    user.PostMessageW(hwnd, 0x101, ord("W"), 0xc0000001)
                capture("property")
                flow.key(hwnd, START)
                flow.window(BOOT, "Stunt Island")
                capture("saved")
            else:
                flow.key(hwnd, ord("P"))
                capture("pause-home")
                flow.key(hwnd, 0x28)
                flow.key(hwnd, START)
                def check_resolution(prefix):
                    high = capture(prefix + "normal")
                    flow.key(hwnd, ord("V"))
                    low = capture(prefix + "classic")
                    flow.key(hwnd, ord("V"))
                    restored = capture(prefix + "restored")
                    # Only the 3D scene changes raster. The opaque menu covers the center.
                    rect = (7*high.width//8, high.height//3, high.width, high.height*3//4)
                    def difference(a, b):
                        return max(ImageStat.Stat(ImageChops.difference(a.crop(rect), b.crop(rect))).mean)
                    assert difference(high, low) > 1 and difference(high, restored) < 1, prefix + "Classic resolution switch failed"
                check_resolution("")
                if args.style == "n64":
                    flow.key(hwnd, 0x25)
                    check_resolution("snes-")
                flow.key(hwnd, ord("P"))
                time.sleep(.3)
                flow.key(hwnd, ord("M"))
                flow.window(BOOT, "Island map")
                flow.key(hwnd, ord("G"))
                capture("property-map")
                flow.key(hwnd, ord("M"))
                time.sleep(.5)
            lines = (run / "adventure-trax.sav").read_text().splitlines()
            assert lines[4]=="3 1", lines
            if home == "restart":
                assert lines[0]=="ADVENTURE12" and lines[11].split()[:4]==["1"]*4, lines
                assert lines[10].split()==["0"]*8, lines
            else:
                assert lines[0]=="ADVENTURE7", lines
            assert list(map(int,lines[1].split()))[:3] == [900,7,int(home=="restart")], lines
            flow.key(hwnd, 0x1b)
            flow.window(BOOT, "Leave island")
            flow.key(hwnd, START)
            flow.window(BOOT, "Game Selection")
            user.PostMessageW(hwnd, 0x10, 0, 0)
            assert process.wait(12)==0
            return
        if vendor == 5:
            flow.key(hwnd, START)
            flow.window(BOOT, "Quay Works")
            flow.frame(hwnd).save(directory / "workshop.png")
            for line in range(4):
                if line:
                    flow.key(hwnd, 0x28)
                flow.key(hwnd, START)
            flow.frame(hwnd).save(directory / "installed.png")
            flow.key(hwnd, 0x1b)
            flow.window(BOOT, "Stunt Island")
            data = (run / "adventure-trax.sav").read_text().splitlines()
            assert data[0] == "ADVENTURE12" and data[6].split() == ["0"]*4, data
            assert data[10].split()[4:] == ["1"]*4 and int(data[1].split()[0]) == 3600, data
            flow.key(hwnd, 0x1b)
            flow.window(BOOT, "Leave island")
            flow.key(hwnd, START)
            flow.window(BOOT, "Game Selection")
            user.PostMessageW(hwnd, 0x10, 0, 0)
            assert process.wait(12) == 0
            return
        if vendor is not None:
            def capture(name):
                time.sleep(.5)
                shot = flow.frame(hwnd).convert("RGB")
                shot.save(directory / (name + ".png"))
                return shot
            capture("approach")
            flow.key(hwnd, START)
            flow.window(BOOT, "Sound Docks" if vendor == 1 else "Vale Airport")
            first = capture("shop")
            assert any(ImageChops.difference(first, capture("talk")).getbbox()
                       for _ in range(5)), "dealer never animated"
            if args.dispatch:
                flow.key(hwnd, 0x25)  # Wrap to the Airflap.
                capture("airflap")
                flow.key(hwnd, START)
                flow.window(BOOT, "Stunt Island")
                capture("hover")
                save = run / "adventure-trax.sav"
                lines = save.read_text().splitlines()
                assert lines[0] == "ADVENTURE8" and lines[3] == "512 0" and lines[1].startswith("3900 "), lines
                assert Path(str(save)+".v7.bak").read_text().startswith("ADVENTURE7")
                for name in ("tow", "mountain", "fire"):
                    flow.key(hwnd, START)
                    capture(name)
                    flow.key(hwnd, 0x1b)
                    flow.window(BOOT, "Leave event")
                    flow.key(hwnd, START)
                    flow.window(BOOT, "Stunt Island")
                    time.sleep(.35)
                    flow.key(hwnd, 0x09)
                flow.key(hwnd, 0x1b)
                flow.window(BOOT, "Leave island")
                flow.key(hwnd, START)
                flow.window(BOOT, "Game Selection")
                user.PostMessageW(hwnd, 0x10, 0, 0)
                assert process.wait(12) == 0
                assert save.read_text().splitlines()[7].split() == ["0"]*4
                return
            flow.key(hwnd, START)
            flow.window(BOOT, "Stunt Island")
            capture("ride")
            data = (run / "adventure-trax.sav").read_text().splitlines()
            assert data[0] == "ADVENTURE7"
            assert int(data[1].split()[0]) == (4750 if vendor == 1 else 3850)
            assert int(data[3].split()[0]) == (16 if vendor == 1 else 80)
            flow.key(hwnd, ord("P"))
            capture("pause")
            flow.key(hwnd, 0x28)
            flow.key(hwnd, START)
            for _ in range(2):
                flow.key(hwnd, 0x28)
            flow.key(hwnd, START)
            flow.window(BOOT, "Vehicle wheel")
            capture("wheel")
            for _ in range(3 if vendor == 1 else 5):
                flow.key(hwnd, 0x25)
            flow.key(hwnd, START)
            flow.window(BOOT, "Stunt Island")
            capture("land")
            if vendor == 2:
                # The closest road after takeoff ends at the hangar. Re-enter
                # twice to install both tanks, then buy the unlimited variant.
                for upgrade in (1, 2):
                    flow.key(hwnd, START)
                    flow.window(BOOT, "Vale Airport")
                    flow.key(hwnd, 0x27)
                    capture("tank-" + str(upgrade))
                    flow.key(hwnd, START)
                    flow.window(BOOT, "Stunt Island")
                    time.sleep(.3)
                    saved = (run / "adventure-trax.sav").read_text().splitlines()
                    assert list(map(int, saved[3].split())) == [80, upgrade]
                    assert int(saved[1].split()[0]) == 3850 - 450*upgrade
                flow.key(hwnd, START)
                flow.window(BOOT, "Vale Airport")
                for _ in range(2):
                    flow.key(hwnd, 0x27)
                capture("unlimited")
                flow.key(hwnd, START)
                flow.window(BOOT, "Stunt Island")
                capture("solar")
                saved = (run / "adventure-trax.sav").read_text().splitlines()
                assert list(map(int, saved[3].split())) == [336, 2]
                assert int(saved[1].split()[0]) == 550
                flow.key(hwnd, START)
                capture("invasion")
                user.PostMessageW(hwnd, 0x100, 0x10, 1)
                try:
                    capture("pulses")
                finally:
                    user.PostMessageW(hwnd, 0x101, 0x10, 0xc0000001)
                flow.key(hwnd, 0x1b)
                flow.window(BOOT, "Leave event")
                flow.key(hwnd, START)
                flow.window(BOOT, "Stunt Island")
                flow.key(hwnd, ord("R"))
                time.sleep(.4)
            flow.key(hwnd, ord("M"))
            flow.window(BOOT, "Island map")
            for _ in range(vendor+1):
                flow.key(hwnd, 0x09)
            capture("dealers")
            flow.key(hwnd, ord("M"))
            time.sleep(.3)
            flow.key(hwnd, 0x1b)
            flow.window(BOOT, "Leave island")
            flow.key(hwnd, START)
            flow.window(BOOT, "Game Selection")
            user.PostMessageW(hwnd, 0x10, 0, 0)
            assert process.wait(12) == 0
            return
        if arena:
            flow.frame(hwnd).save(directory / "trailhead.png")
            flow.key(hwnd, START)
            wait_for("Rock Field stunt event", lambda: "Rock Field" in window_text(hwnd))
            time.sleep(.8)
            flow.frame(hwnd).save(directory / "stunt-event.png")
            flow.key(hwnd, 0x1b)
            flow.window(BOOT, "Stunt Island")
            flow.key(hwnd, ord("M"))
            time.sleep(.4)
            flow.frame(hwnd).save(directory / "return-map.png")
            flow.key(hwnd, ord("M"))
            flow.key(hwnd, 0x1b)
            flow.window(BOOT, "Leave island")
            flow.key(hwnd, START)
            flow.window(BOOT, "Game Selection")
            user.PostMessageW(hwnd, 0x10, 0, 0)
            assert process.wait(12) == 0
            return
        if race_bay:
            def capture(name):
                shot = flow.frame(hwnd).convert("RGB")
                shot.save(directory / (name+".png"))
                return shot
            # Wait for the suspension to settle before sending the race button.
            time.sleep(1.5)
            bay = capture("parked")
            flow.key(hwnd, START)
            time.sleep(.8)
            card = capture("briefing")
            time.sleep(1.8)
            grid = capture("countdown")
            def change(a,b):
                return max(ImageStat.Stat(ImageChops.difference(a,b)).mean)
            assert change(bay,card)>6, "no event briefing"
            assert change(card,grid)>6, "the briefing did not hand off to the grid"
            time.sleep(3.6)
            running = capture("racing")
            assert change(grid,running)>1, "the rivals and countdown did not advance"
            for bounds, color in [((0, 0, 250, 100), (255,188,83)), ((550, 0, 800, 100), (112,211,182))]:
                assert sum(px == color for px in running.crop(bounds).getdata()) > 40, "missing position or lap"
            # Inspect the actual inset, including the tightly packed grid.
            for shot in (grid, running):
                pixels = {rgb: n for n, rgb in shot.crop((12,420,230,580)).getcolors(65536)}
                for color in ((255,94,96), (89,201,255), (215,138,255)):
                    assert pixels.get(color,0)>15, f"missing GPS rival {color}"
            flow.key(hwnd, ord("R"))
            time.sleep(.4)
            recovered = capture("recovered")
            time.sleep(3.3)
            assert change(recovered,capture("resumed"))>1, "reset countdown did not finish"
            flow.key(hwnd, 0x1b)
            flow.window(BOOT, "Leave event")
            flow.key(hwnd, START)
            flow.window(BOOT, "Stunt Island")
            flow.key(hwnd, 0x1b)
            flow.window(BOOT, "Leave island")
            flow.key(hwnd, START)
            flow.window(BOOT, "Game Selection")
            user.PostMessageW(hwnd, 0x10, 0, 0)
            assert process.wait(12)==0
            return
        if vr:
            headset_capture(directory, "harbor", ["projection", "quad"])
            def eye(label, side):
                return Image.open(directory / "capture" / f"{label}_{side}.png").convert("RGB")
            assert ImageChops.difference(eye("harbor", "left"), eye("harbor", "right")).getbbox()
            flow.key(hwnd, ord("P"))
            time.sleep(.4)
            headset_capture(directory, "pause-home", ["projection", "quad"])
            flow.key(hwnd, 0x28)
            flow.key(hwnd, START)
            for label, key in (("paused", None), ("previous-style", 0x25), ("restored", 0x27)):
                if key:
                    flow.key(hwnd, key)
                time.sleep(.4)
                headset_capture(directory, label, ["projection", "quad"])
            for side in ("left", "right"):
                paused = eye("paused", side)
                change = ImageChops.difference(paused, eye("previous-style", side))
                restored = ImageChops.difference(paused, eye("restored", side))
                assert max(ImageStat.Stat(change).mean) > 2, f"{side} eye stayed in the launch style"
                assert max(ImageStat.Stat(restored).mean) < 2, f"{side} eye failed to restore the launch style"
            flow.key(hwnd, ord("P"))
            temp = directory / "command.tmp"
            temp.write_text("head rot 40 0 0\n", encoding="ascii")
            temp.replace(directory / "command.txt")
            time.sleep(.8)
            headset_capture(directory, "head-turn", ["projection", "quad"])
            for side in ("left", "right"):
                assert max(ImageStat.Stat(ImageChops.difference(eye("harbor", side), eye("head-turn", side))).mean) > 3
            temp.write_text("head rot 0 0 0\n", encoding="ascii")
            temp.replace(directory / "command.txt")
            time.sleep(.5)
        else:
            flow.frame(hwnd).save(directory / "harbor.png")
            if not returning:
                flow.key(hwnd, ord("P"))
                def panel(name):
                    time.sleep(.4)
                    image = flow.frame(hwnd).convert("RGB")
                    image.save(directory / ("pause-" + name + ".png"))
                    return image
                home_screen = panel("home")
                flow.key(hwnd, START)
                recommended = panel("recommended")
                flow.key(hwnd, 0x27)
                history = panel("completed")
                assert ImageChops.difference(home_screen, recommended).getbbox()
                assert ImageChops.difference(recommended, history).getbbox()
                flow.key(hwnd, 0x1b)
                flow.key(hwnd, 0x25)
                flow.key(hwnd, START)
                stats = panel("profile")
                assert ImageChops.difference(stats, home_screen).getbbox()
                if args.pause:
                    flow.key(hwnd, START)
                    completed = panel("records")
                    assert not ImageChops.difference(history, completed).getbbox()
                    flow.key(hwnd, 0x25)
                    flow.key(hwnd, 0x28)
                    panel("selection")
                    flow.key(hwnd, START)
                    gps = panel("gps")
                    assert ImageChops.difference(gps, home_screen).getbbox()
                    flow.key(hwnd, 0x1b)
                    flow.window(BOOT, "Leave island")
                    flow.key(hwnd, START)
                    flow.window(BOOT, "Game Selection")
                    user.PostMessageW(hwnd, 0x10, 0, 0)
                    assert process.wait(12)==0
                    return
                flow.key(hwnd, 0x1b)
                flow.key(hwnd, 0x28)
                flow.key(hwnd, START)
                styles = ["classic", "n64", "remastered"]
                start = styles.index(args.style)
                frames = []
                for i in range(4):
                    if i:
                        flow.key(hwnd, 0x27)
                    frame = flow.frame(hwnd).convert("RGB")
                    frame.save(directory / f"paused-{i}-{styles[(start+i)%3]}.png")
                    # Compare the scenery outside the pause panel and GPS.
                    w, h = frame.size
                    frames.append(frame.crop((7*w//8, h//3, w, 3*h//4)))
                def difference(a, b):
                    return max(ImageStat.Stat(ImageChops.difference(a, b)).mean)
                for a, b in zip(frames, frames[1:]):
                    assert difference(a, b) > 2, "style changed only the pause menu"
                assert difference(frames[0], frames[-1]) < 2, "full cycle did not restore the paused scene"
                if args.style != "remastered":
                    flow.key(hwnd, 0x28)
                flow.key(hwnd, 0x28)
                flow.key(hwnd, START)
                muted = flow.frame(hwnd)
                muted.save(directory / "music-muted.png")
                flow.key(hwnd, START)
                flow.key(hwnd, 0x27)
                flow.key(hwnd, START)
                skipped = flow.frame(hwnd)
                skipped.save(directory / "music-skip.png")
                assert ImageChops.difference(muted.convert("RGB"), skipped.convert("RGB")).getbbox(), "no music change"
                for _ in range(3):
                    flow.key(hwnd, 0x28)
                flow.key(hwnd, START)
                flow.window(BOOT, "Island map")
                flow.key(hwnd, 0x1b)
                flow.window(BOOT, "Stunt Island")
                flow.key(hwnd, 0x1b)
                flow.key(hwnd, 0x1b)
        flow.key(hwnd, ord("M"))
        flow.window(BOOT, "Island map")
        if vr:
            headset_capture(directory, "map", ["quad"])
        else:
            overview=flow.frame(hwnd).convert("RGB")
            overview.save(directory / "map.png")
            flow.key(hwnd, 0x26)
            time.sleep(.4)
            local_map=flow.frame(hwnd).convert("RGB")
            local_map.save(directory / "local-map.png")
            assert max(ImageStat.Stat(ImageChops.difference(local_map,overview)).mean)>4, "up did not zoom into local roads"
            flow.key(hwnd, 0x28)
        flow.key(hwnd, ord("M"))
        time.sleep(.3)
        flow.key(hwnd, START)
        flow.window(BOOT, "Harbor Motors")
        profile = run / "adventure-trax.sav"
        def wallet():
            def read_wallet():
                try:
                    return list(map(int, profile.read_text().splitlines()[1].split()))
                except (FileNotFoundError, PermissionError):
                    return None  # The game atomically replaces the live save.
            return wait_for("readable Adventure Trax save", read_wallet, 5)
        def fitted_kit():
            lines = profile.read_text().splitlines()
            return (lines[0] in ("ADVENTURE12", "ADVENTURE13") and lines[11].split()[5] == "1"
                    and lines[10].split()[5] == "0")
        if vr:
            # The dealer popup is composited over the frozen island, like pause.
            headset_capture(directory, "garage", ["projection", "quad"])
            assert wallet()[:4] == [600, 3, 1, 0], "desktop car lost on VR entry"
            for _ in range(2):
                flow.key(hwnd, 0x27)
            flow.key(hwnd, START)
            wait_for("VR boost purchase", lambda: wallet()[:3] == [0, 3, 1] and fitted_kit())
        elif returning:
            assert wallet()[:3] == [0, 3, 1] and fitted_kit(), "VR upgrade lost on desktop return"
            flow.key(hwnd, 0x25)
            flow.key(hwnd, START)
            wait_for("switch to owned Coupe", lambda: wallet()[:3] == [0, 3, 0] and fitted_kit())
        else:
            flow.key(hwnd, 0x27)
            flow.frame(hwnd).save(directory / "garage.png")
            flow.key(hwnd, START)
            wait_for("desktop 4WD purchase", lambda: wallet()[:4] == [600, 3, 1, 0])
        flow.window(BOOT, "Stunt Island")
        time.sleep(.4)
        def reached_marina():
            version = int(profile.read_text().splitlines()[0][9:])
            index = 19 if version >= 14 else 14 if version >= 11 else 12 if version >= 9 else 10 if version >= 7 else 7
            return bool(wallet()[4] & (1 << index))
        if vr:
            assert reached_marina(), "desktop marina discovery lost on VR entry"
        assert user.PostMessageW(hwnd, 0x100, ord("W"), 1)
        try:
            if vr:
                time.sleep(2.5)
                headset_capture(directory, "crossing", ["projection", "quad"])
            else:
                wait_for("drive out of garage and discover the marina", reached_marina, 20)
                flow.frame(hwnd).save(directory / "marina.png")
                if not returning:
                    time.sleep(5)
                    flow.frame(hwnd).save(directory / "marina-road.png")
        finally:
            user.PostMessageW(hwnd, 0x101, ord("W"), 0xc0000001)
        flow.key(hwnd, ord("R"))
        time.sleep(.3)
        flow.key(hwnd, 0x1b)
        flow.window(BOOT, "Leave island")
        flow.key(hwnd, START)
        flow.window(BOOT, "Game Selection")
        user.PostMessageW(hwnd, 0x10, 0, 0)
        assert process.wait(12) == 0
    finally:
        if process.poll() is None:
            process.terminate()
            process.wait(10)


def party(args, run):
    from PIL import Image, ImageChops, ImageStat
    # Each process has its own career. Air crews start above the same pickup.
    clients = []
    try:
        for joining in (False, True):
            folder = run / ("guest" if joining else "host")
            folder.mkdir()
            env = dict(os.environ, SRF_TEST_ISLAND_PARTY_LOCAL="1")
            if args.dispatch:
                env["SRF_TEST_ISLAND_DISPATCH"] = str(int(joining))
                (folder / "adventure-trax.sav").write_text("ADVENTURE8\n3900 1 0 0 1 1150\n" + "0 "*30 +
                                                          "\n512 0\n1 0\n0\n0 0 0 0\n0 0 0 0\nEND\n")
            elif args.social:
                env["SRF_TEST_ISLAND_SOCIAL"] = str(int(joining))
            elif args.showdown:
                env["SRF_TEST_ISLAND_TRAIN"] = "1"
                (folder / "adventure-trax.sav").write_text("ADVENTURE8\n3900 1 0 0 1 1150\n" + "0 "*30 +
                                                          "\n0 0\n1 0\n0\n0 0 0 0\n0 0 0 0\nEND\n")
            elif args.finale:
                env["SRF_TEST_ISLAND_FINALE"] = "1"
                if not joining:
                    env["SRF_TEST_ISLAND_NIGHT"] = "1"
                # Independent careers with five cups, different earned cars and no finale result.
                events = [0]*11
                events[4] = events[9] = 100
                circuits = [0]*23
                circuits[0] = circuits[6] = 200
                times = " ".join(map(str, events + circuits))
                (folder / "adventure-trax.sav").write_text(
                    f"ADVENTURE12\n3900 1 {12 if joining else 10} 0 1 3900\n{times}\n"
                    "64 0\n1 0\n0\n0 0 0 0\n0 0 0 0\n" + "350 "*14 + "\n0\n" +
                    "".join(("3 2 1 1" if joining and car == 12 else
                             "1 7 3 2" if not joining and car == 10 else "0 0 0 0") + " 0 0 0 0\n"
                            for car in (0, 1, 2, 10, 11, 12, 13, 14, 15)) + "END\n")
            else:
                env["SRF_TEST_ISLAND_ARENA" if joining else "SRF_TEST_ISLAND_RACE_BAY"] = "1"
            cmd = [args.preview.resolve(), "--world", args.world.resolve(), "--rom", args.rom.resolve(),
                   "--progress-file", folder / "progress.sav", "--game", "--custom-content", "--remastered",
                   "--width", "800", "--height", "600"]
            with (folder / "game.log").open("w") as log:
                process = subprocess.Popen(cmd, cwd=folder, env=env, stdout=log, stderr=log)
            flow = GameFlow(process.pid, folder)
            clients.append((process, flow))
            hwnd = flow.window(BOOT, "Stunt Race FX")
            flow.confirm_to(hwnd, BOOT, "Game Selection")
            time.sleep(1.1)
            flow.key(hwnd, 0x72)
            flow.window(BOOT, "Stunt Island")
            time.sleep(1.1)
            if args.finale:
                flow.frame(hwnd).save(folder / "before-lan.png")
            flow.key(hwnd, ord("P"))
            time.sleep(.4)
            flow.frame(hwnd).save(folder / "pause.png")
            flow.key(hwnd, 0x09)
            flow.window(BOOT, "LAN party")
            if joining:
                flow.key(hwnd, 0x27)
                wait_for("Join selected", lambda: "Join" in window_text(hwnd))
            time.sleep(.45)
            flow.frame(hwnd).save(folder / "party.png")
            flow.key(hwnd, START)
            flow.window(BOOT, "Stunt Island")
        def capture(name):
            positions = []
            for _, flow in clients:
                hwnd = flow.window(BOOT, "Stunt Island")
                image = flow.frame(hwnd)
                image.save(flow.directory / (name + ".png"))
                if name == "racing":
                    positions.append(image.crop((174, 31, 202, 70)).tobytes())
                    colors = {rgb: n for n, rgb in image.crop((12,420,230,580)).getcolors(65536)}
                    for pin in ((255,94,96), (89,201,255), (215,138,255)):
                        assert colors.get(pin,0)>15, f"{flow.directory} missing race pin {pin}"
            if name == "racing":
                assert positions[0] != positions[1], "host and guest HUD show the same position"
        time.sleep(1.5)
        capture("connected")
        host, guest = (f for _, f in clients)
        hwnd = host.window(BOOT, "Stunt Island")
        if args.finale:
            # The guest leaves a daylight session to join a host at midnight.
            def sky(driver, frame):
                with Image.open(driver.directory / (frame + ".png")) as picture:
                    # Sample the strip above the title and difficulty selector on both clients.
                    return ImageStat.Stat(picture.crop((90, 4, 710, 26))).mean[1]
            day, night = sky(guest, "before-lan"), sky(guest, "connected")
            assert day > night + 35, (day, night)
            assert abs(sky(host, "connected") - night) < 15, "guest did not adopt the host sky"
            # Share a custom point, then opt into the route on the other PC.
            # Both players start at the finale, so their destination labels
            # and route distances should agree only after the guest copies it.
            other = guest.window(BOOT, "Stunt Island")
            def island_map(flow, window, *buttons):
                for key in buttons:
                    flow.key(window, key)
                flow.window(BOOT, "Island map")
                time.sleep(.45)
                return flow.frame(window)
            island_map(host, hwnd, ord("M"))
            island_map(host, hwnd, START, 0x28, START)
            island_map(host, hwnd, *([0x27]*8), START)
            host_pin = island_map(host, hwnd, START, 0x28, 0x28, 0x28, START)
            host_pin.save(host.directory / "shared.png")
            before = island_map(guest, other, ord("M"))
            copied = island_map(guest, other, START, 0x28, 0x28, 0x28, 0x28, START)
            copied.save(guest.directory / "copied.png")
            title = (20, 497, 410, 532)
            distance = (650, 468, 782, 490)
            assert host_pin.crop(distance).tobytes() == copied.crop(distance).tobytes(), "different routes"
            assert before.crop(title).tobytes() != copied.crop(title).tobytes(), "guest GPS unchanged"
            assert host_pin.crop(title).tobytes() == copied.crop(title).tobytes(), "shared GPS not copied"
            for driver, window in ((host, hwnd), (guest, other)):
                driver.key(window, ord("M"))
                driver.window(BOOT, "Stunt Island")
            # Stay on the wheel longer than a peer timeout. The host start
            # must dismiss the wheel and put both customized cars on the grid.
            for key in (ord("P"), 0x28, START, 0x28, 0x28, START):
                guest.key(other, key)
            guest.window(BOOT, "Vehicle wheel")
            time.sleep(16)
            guest.frame(other).save(guest.directory / "wheel.png")
        if args.dispatch:
            # Start the first Airflap mission from Events while already flying.
            host.key(hwnd, ord("P"))
            time.sleep(.4)
            host.key(hwnd, START)
            time.sleep(.4)
            host.frame(hwnd).save(host.directory / "mission-menu.png")
        if args.showdown:
            host.key(hwnd, 0x25)  # Relaxed on both machines
            time.sleep(.5)
            capture("difficulty")
        if not args.social:
            host.key(hwnd, START)
            time.sleep(.5)
        if args.social:
            def activity(steps, name):
                host.key(hwnd, ord("P"))
                time.sleep(.45)
                host.key(hwnd, 0x09)
                time.sleep(.45)
                for _ in range(steps):
                    host.key(hwnd, 0x28)
                time.sleep(.5)
                host.frame(hwnd).save(host.directory / (name + "-menu.png"))
                host.key(hwnd, START)
            activity(4, "photo")
            time.sleep(2)
            capture("gather")
            def photos(flow):
                return list((flow.directory / "Photos").glob("*.png"))
            wait_for("group photo on both PCs", lambda: all(photos(flow) for _, flow in clients))
            time.sleep(1)
            capture("result")
            for _, flow in clients:
                assert len(photos(flow)) == 1
                with Image.open(photos(flow)[0]) as picture:
                    assert picture.size == (800, 600)
                    picture.verify()
            time.sleep(5)
            activity(3, "chase")
            time.sleep(2.5)
            # P1 drives away while P2 stays put. Each client sees both pursuits.
            assert user.PostMessageW(hwnd, 0x100, ord("W"), 1)
            try:
                time.sleep(2)
                capture("chase")
            finally:
                user.PostMessageW(hwnd, 0x101, ord("W"), 0xc0000001)
            for _, flow in clients:
                assert len(photos(flow)) == 1
                with Image.open(flow.directory / "chase.png") as picture:
                    panel = picture.crop((120, 26, 680, 136))
                    assert ImageStat.Stat(panel).mean[0] < 80, "missing police HUD"
            host.key(hwnd, 0x1b)
            time.sleep(1)
            capture("cancelled")
            for _, flow in clients:
                with Image.open(flow.directory / "connected.png") as original, \
                     Image.open(flow.directory / "cancelled.png") as restored:
                    title = (47, 546, 124, 561)
                    assert original.crop(title).tobytes() == restored.crop(title).tobytes(), "GPS not restored"
                    assert ImageStat.Stat(restored.crop((120, 26, 680, 136))).mean[0] > 80, "stale police HUD"
        elif args.showdown:
            capture("briefing")
            time.sleep(2.1)
            capture("grid")
            windows = (hwnd, guest.window(BOOT, "Stunt Island"))
            def result(flow):
                lines = (flow.directory / "adventure-trax.sav").read_text().splitlines()
                return int(lines[1].split()[0]), int(lines[2].split()[7])
            for w in windows:
                for key in (ord("W"), 0x20):
                    assert user.PostMessageW(w, 0x100, key, 1)
            try:
                time.sleep(7)
                capture("crossing")
                wait_for("both drivers beat the train", lambda: all(result(f)[1] for _, f in clients), 25)
                capture("paid")
            finally:
                for w in windows:
                    for key in (ord("W"), 0x20):
                        user.PostMessageW(w, 0x101, key, 0xc0000001)
            time.sleep(5)
            capture("returned")
            for _, f in clients:
                wallet = (f.directory / "adventure-trax.sav").read_text().splitlines()[1].split()
                assert (wallet[0], wallet[5]) == ("4200", "1350"), wallet
        elif args.dispatch:
            capture("pickup")
            other = guest.window(BOOT, "Stunt Island")
            user.PostMessageW(other, 0x100, 0x10, 1)
            try:
                time.sleep(2)
                capture("winch")
            finally:
                user.PostMessageW(other, 0x101, 0x10, 0xc0000001)
            time.sleep(3)
            capture("loaded")
            for _, flow in clients:
                # P2 carrying the car is shown in the same gold title on both clients.
                title = (200, 21, 600, 51)
                before = Image.open(flow.directory / "pickup.png").convert("RGB").crop(title)
                after = Image.open(flow.directory / "loaded.png").convert("RGB").crop(title)
                assert ImageChops.difference(before, after).getbbox(), "pickup never reached the HUD"
                assert (flow.directory / "adventure-trax.sav").read_text().splitlines()[7].split() == ["0"]*4
        else:
            capture("briefing")
            time.sleep(2.1)
            capture("grid")
            # Wait through the countdown and both CPU passes. Capturing midway
            # through the overtakes can catch each stationary car in third.
            time.sleep(6.8)
            capture("racing")
        if not args.showdown and not args.social:
            host.key(hwnd, 0x1b)
            host.window(BOOT, "Leave event")
            host.key(hwnd, START)
            host.window(BOOT, "Stunt Island")
            time.sleep(1)
            capture("cancelled")
        if not args.finale and not args.dispatch and not args.showdown and not args.social:
            # From the circuit, send only the guest back to Quay Cottage.
            other = guest.window(BOOT, "Stunt Island")
            guest.key(other, ord("M"))
            guest.window(BOOT, "Island map")
            time.sleep(.45)
            for key in (START, 0x28, 0x28):
                guest.key(other, key)
            time.sleep(.4)
            guest.frame(other).save(guest.directory / "travel.png")
            guest.key(other, START)
            guest.window(BOOT, "Stunt Island")
            time.sleep(1)
            capture("travelled")
            guest.key(other, START)
            guest.window(BOOT, "Harbor Motors")
            guest.key(other, 0x1b)
            guest.window(BOOT, "Stunt Island")
        for process, flow in reversed(clients):
            hwnd = flow.window(BOOT, "Stunt Island")
            flow.key(hwnd, 0x1b)
            flow.window(BOOT, "Leave island")
            flow.frame(hwnd).save(flow.directory / "leave.png")
            flow.key(hwnd, START)
            flow.window(BOOT, "Game Selection")
            user.PostMessageW(hwnd, 0x10, 0, 0)
            assert process.wait(12) == 0
    finally:
        for process, _ in clients:
            if process.poll() is None:
                process.terminate()
                process.wait(10)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ("preview", "world", "private-desktop", "output"):
        parser.add_argument("--"+name, type=Path, required=True)
    parser.add_argument("--rom", type=Path, default=os.environ.get("SRF_ROM"))
    parser.add_argument("--xrsim", type=Path)
    parser.add_argument("--style", choices=("remastered","classic","n64"), default="remastered")
    parser.add_argument("--fleet", action="store_true")
    parser.add_argument("--dispatch", action="store_true")
    parser.add_argument("--homes", action="store_true")
    parser.add_argument("--party", action="store_true")
    parser.add_argument("--finale", action="store_true")
    parser.add_argument("--showdown", action="store_true")
    parser.add_argument("--social", action="store_true")
    parser.add_argument("--pause", action="store_true")
    args = parser.parse_args()
    if args.rom is None:
        sys.exit(77)
    run_on_private_desktop(args.private_desktop)
    args.output.mkdir(parents=True, exist_ok=True)
    run = Path(tempfile.mkdtemp(prefix="island-", dir=args.output.resolve()))
    print(run, flush=True)
    if args.pause:
        (run / "adventure-trax.sav").write_text("ADVENTURE8\n2850 3 0 0 31 1475\n" +
            "150 1005 1140 0 0 0 0 1785 1612 0 " + "0 "*20 + "\n528 0\n3 0\n7\n0 0 0 0\n1 0 0 0\nEND\n")
        visit(args, run, False)
        sys.exit(0)
    if args.party:
        party(args, run)
        sys.exit(0)
    if args.homes:
        (run / "adventure-trax.sav").write_text("ADVENTURE4\n1200 7 0 0 1 3900\n" + "0 "*27 + "\n80 1\nEND\n")
        visit(args, run, False, home="purchase")
        visit(args, run, False, home="restart")
        sys.exit(0)
    if args.dispatch:
        (run / "adventure-trax.sav").write_text("ADVENTURE7\n5000 1 0 0 1 1150\n" + "0 "*30 +
                                                "\n0 0\n1 0\n0\n0 0 0 0\nEND\n")
        visit(args, run, False, vendor=2)
        sys.exit(0)
    if args.fleet:
        # Two sessions share a pre-fleet career. Exercise the real vendor and pause inputs.
        (run / "adventure-trax.sav").write_text("ADVENTURE3\n5000 1 0 0 1 3900\n" + "0 "*27 + "END\n")
        visit(args, run, False, vendor=1)
        visit(args, run, False, vendor=2)
        (run / "adventure-trax.sav").write_text("ADVENTURE6\n5000 1 0 0 1 3900\n" + "0 "*27 + "\n0 0\n1 0\n0\nEND\n")
        visit(args, run, False, vendor=5)
        sys.exit(0)
    # Native driving tests earn these credits. Seed only spending money here to exercise the UI.
    (run / "adventure-trax.sav").write_text("ADVENTURE1\n1200 1 0 0 0 1\n0 0 0 0 END\n")
    visit(args, run, False)
    if args.preview.stem=="srf_navigation_preview":
        visit(args, run, False, race_bay=True)
        visit(args, run, False, arena=True)
    if args.xrsim:
        visit(args, run, True)
        visit(args, run, False, returning=True)

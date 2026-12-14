# Stunt Race FX PC

An unofficial native Windows port of the SNES racer, with desktop and OpenXR VR play, Quick Race, LAN multiplayer, and three graphics styles.

## Play

You need Windows x64 and your own **Stunt Race FX (USA) (Rev 1)** ROM. The launcher builds the game locally from your ROM. Keep it available when you play.

1. Extract the portable launcher and open `StuntRaceFX.Launcher.exe`.
2. Open **Settings → Game files**, select your ROM and a writable build folder, then click **Build game**.
3. Open **Play**, choose **Full game** or **Quick Race**, and start. Choose **VR** to use your active OpenXR runtime.

Under **Settings → Graphics → VR**, **OpenXR runtime** defaults to Automatic. It tries the Windows OpenXR runtime first, then other discovered runtimes if the first cannot start or find a headset. You can also choose an installed runtime or select **Choose runtime file…**. Explicit choices and inherited `XR_RUNTIME_JSON` overrides apply to the game process. The panel reports the last launch result.

Press **Y** on an Xbox controller to cycle cameras in Classic, N64 Mode, and Remastered VR. You can also press **C** with the game’s companion window focused.

Under **Settings → Graphics → Remastered**, select **DLSS** or **FSR** and choose **Quality**, **Balanced**, or **Performance** for desktop Quick Race. Rebuild the game after updating. FSR is included. To use experimental DLSS on an NVIDIA RTX GPU, place a compatible `nvngx_dlss.dll` beside `StuntRaceFX.Launcher.exe`. The renderer uses NGX Core from your NVIDIA driver. This path was tested with driver 616.92 and DLL version 310.9.16. The launcher uses MSAA Off with either upscaler.

Use **WASD** or the arrow keys to drive, **Space** to boost, and **P** to pause. Adjust gamepad bindings in **Settings → Controls**.

In **Full game → Battle Trax**, two to four local players can race on the original Battle courses or any Speed Trax circuit. Join with **A** or **Start** on a controller, or use **W** and **Up** for the two keyboard setups. P1 confirms the course before the timer starts. Press **B** or **Backspace** to return to track selection, or ready up to start early when everyone is ready.

Custom courses and vehicles are enabled by default for Quick Race, LAN and Battle Trax. You can turn them off in **Settings → Content**.

Choose **Lunar Outpost** under **Custom add-ons** in Quick Race to drive its low-gravity jumps and underground tunnel. The **Lunar Rover** appears in the custom vehicle section.

The portable launcher checks for stable GitHub releases at startup. Use **Settings → Game files → Check for updates** to check manually. Accept the download to install a verified copy under `.launcher-updates`. Your usual shortcut opens the new version. When an update changes the game, **Play → Rebuild game** uses your saved ROM and build folder. If you moved the ROM, choose its new location. You can keep playing the existing build and rebuild later.

## Adventure Trax

After updating, choose **Rebuild game** with **Custom content** enabled. On Play, select **Adventure Trax** to start your island career on the selected Desktop or VR display. In Full Game you can also press **F3** or **right bumper** at Game Selection. Open the map with **M** or **left bumper** and select a destination to follow the GPS. Start an event while stopped in its checkered bay.

**Showdowns** let you race a ferry to the drawbridge at level 1, a train to the orchard crossing at level 2 and a passenger jet taking off at Vale Airport at level 3. Select an event from the pause menu to set your GPS, then stop at the checkered arch and press **Enter / A**. Each first win pays 300 Trax Bux and 200 XP. Repeat wins pay 100 Trax Bux and 80 XP.

**Save compatibility** — Your first train or jet win upgrades your career to version 9. Build 154 cannot read version 9. The game keeps the previous save as a versioned backup alongside `adventure-trax.sav`. If you downgrade, restore a copy of that backup.

For an Adventure Trax LAN party, open the pause menu and select **Settings** then **LAN party**. Host on one PC and join from the others. All players need the same rebuilt game on the same local network.

## Build from source

From a source checkout on Windows x64 with PowerShell 7 and the .NET 10 SDK:

```powershell
./tools/Bootstrap-Toolchain.ps1
./tools/Build-Launcher.ps1 -BundleToolchain
```

Open the launcher in `artifacts/launcher` and follow the steps above. To rebuild the package, pass a fresh path with `-OutputDirectory`.

Stunt Race FX and its original game content belong to their respective rights holders. See [third-party notices](THIRD_PARTY_NOTICES.md).

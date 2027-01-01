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

**Island championships.** Open **Pause → Events → Cups** to see two rounds in each of five regional cups. Complete all five to unlock the 46-gate **Island Grand Tour**. Previous results count. At a race, mission or Showdown start, use **Left / Right** to choose Relaxed, Standard or Expert. Try Shore Duel, Bay Duel, Handle with Care, Avalanche Run and Lava Rush as you level up.

**Free drive.** Chain drifts, drafting, jumps and near misses, then drive calmly for three seconds to bank XP and Trax Bux. On the map, use **C / RB** to browse the 14 skill challenges or **Enter / A** to filter icons, drop a pin or fast travel to an owned garage. The map tracks the roads you’ve driven. At a garage, press **Up** to customize your selected car. Look for barn clues to find the Pine Scout and Dusk.

**LAN parties.** Pause and press **Tab / Back** to host or join on the same local network. Once connected, open the same page again. The host starts activities for two to four drivers in road vehicles. Use the same rebuilt game on every PC. The host controls the day and night cycle, weather, traffic, race difficulty and shared scores.

- **Convoy / Destination Race** — Set the host’s GPS at least 100 m away and gather within 80 m of P1. Stay together and fill the convoy meter or race to be first within 15 m of the flag.
- **Skill Clash / Crew Target** — Compete for the best banked chain or select a roadside challenge with left or right. In Crew Target, every driver must contribute to a shared goal of 500 points per player.
- **Group Photo** — Choose the current location or one of five scenic spots. Stop together in the circle for two seconds. Each PC saves one PNG in `Photos` beside its career save.
- **King of the Hill / Infection / Police Chase** — Hold the circle alone for 20 seconds, avoid infected drivers for 90 seconds or keep clear of the police for a minute.

The host can cancel with **Esc** while driving. Leaving the party ends an active round. The original GPS routes return after the activity. Social standings last for the session. Normal skill rewards remain in each driver’s career.

Choose **Rebuild game** with **Custom content** enabled after updating. Everyone in a LAN party must update and rebuild on the same version.

**Keep a copy of your save if you plan to downgrade.** Your existing career carries forward. Recording roads, car changes or new event results can upgrade your save beyond Build 155. Before changing formats, the game keeps a versioned backup such as `adventure-trax.sav.v9.bak` next to `adventure-trax.sav`. To go back, restore a copy of the backup from before the update. Progress made in the newer format won’t carry back.

## Build from source

From a source checkout on Windows x64 with PowerShell 7 and the .NET 10 SDK:

```powershell
./tools/Bootstrap-Toolchain.ps1
./tools/Build-Launcher.ps1 -BundleToolchain
```

Open the launcher in `artifacts/launcher` and follow the steps above. To rebuild the package, pass a fresh path with `-OutputDirectory`.

Stunt Race FX and its original game content belong to their respective rights holders. See [third-party notices](THIRD_PARTY_NOTICES.md).

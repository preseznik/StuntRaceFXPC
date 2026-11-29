namespace StuntRaceFX.Launcher;

internal sealed record DesktopUpscaling(string Method = "off", string Preset = "quality")
{
    internal const string CapabilityFile = "srf-temporal-upscaling";
    internal const string DriverDlssCapabilityFile = "srf-driver-dlss";
    internal const string UserDlssPathVariable = "SRF_USER_DLSS_DLL";
    private const string UserDlssFile = "nvngx_dlss.dll";
    internal static readonly string[] Methods = ["off", "dlss", "fsr"];
    internal static readonly string[] Presets = ["quality", "balanced", "performance"];
    private static readonly string[] FsrFiles = ["srf_fsr11.dll", "amd_fidelityfx_loader_dx12.dll", "amd_fidelityfx_upscaler_dx12.dll"];
    private static readonly string[] VisualCppFiles = ["msvcp140.dll", "vcruntime140.dll", "vcruntime140_1.dll"];

    internal bool Enabled => Method is "dlss" or "fsr";
    internal static bool AppliesTo(bool quickRace, bool vr, RaceStyle style) => quickRace && !vr && style == RaceStyle.Remastered;
    internal static string MethodName(string method) => method switch { "dlss" => "DLSS", "fsr" => "FSR", _ => "Off" };
    internal static string PresetName(string preset) => preset switch { "balanced" => "Balanced", "performance" => "Performance", _ => "Quality" };
    internal static DesktopUpscaling Read(LauncherSettings settings) => Normalize(settings.Upscaling);
    internal static DesktopUpscaling Normalize(DesktopUpscaling? settings) => new(
        settings?.Method is "dlss" or "fsr" ? settings.Method : "off",
        settings?.Preset is "balanced" or "performance" ? settings.Preset : "quality");

    internal static bool Supported(string? native) => native != null && File.Exists(Path.Combine(native, CapabilityFile));

    internal static string? UserDlssRuntime(string native, string? launcherHome = null)
    {
        var besideGame = Path.Combine(native, UserDlssFile);
        if (File.Exists(besideGame)) return besideGame;
        var besideLauncher = Path.Combine(launcherHome ?? LauncherUpdate.Home, UserDlssFile);
        return File.Exists(besideLauncher) ? besideLauncher : null;
    }

    internal string? BlockReason(string? native)
    {
        if (!Enabled) return null;
        if (native == null || !Supported(native)) return "Rebuild the game from Game files to use DLSS or FSR.";
        if (Method == "dlss")
        {
            if (!File.Exists(Path.Combine(native, DriverDlssCapabilityFile)))
                return "Rebuild the game from Game files to use driver-backed DLSS.";
            return UserDlssRuntime(native) != null ? null :
                "Add nvngx_dlss.dll next to StuntRaceFX.Launcher.exe to use DLSS, or choose FSR or Off.";
        }
        return FsrFiles.All(file => File.Exists(Path.Combine(native, file))) ? null :
            "Install the FSR runtime beside srf_preview.exe in this build, or set Upscaler to Off.";
    }

    internal string? Hint(string? native) => !Supported(native) ? "Build the game from Game files to enable upscaling." :
        Enabled ? BlockReason(native) ?? "MSAA is off while upscaling is active." : null;

    internal static void StageRuntimes(string directory, string native)
    {
        if (!Supported(native) || !FsrFiles.All(file => File.Exists(Path.Combine(directory, file)))) return;
        foreach (var file in FsrFiles) File.Copy(Path.Combine(directory, file), Path.Combine(native, file));
        if (VisualCppFiles.All(file => File.Exists(Path.Combine(directory, file))))
            foreach (var file in VisualCppFiles) File.Copy(Path.Combine(directory, file), Path.Combine(native, file));
        var agility = Path.Combine(directory, "D3D12", "D3D12Core.dll");
        if (File.Exists(agility))
        {
            Directory.CreateDirectory(Path.Combine(native, "D3D12"));
            File.Copy(agility, Path.Combine(native, "D3D12", "D3D12Core.dll"));
        }
    }
}

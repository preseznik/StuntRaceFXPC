using Microsoft.Win32;
using System.Diagnostics;
using System.Reflection.PortableExecutable;
using System.Security;
using System.Text.Json;
using System.Text.RegularExpressions;

namespace StuntRaceFX.Launcher;

internal sealed record OpenXrRuntime(string Id, string Name, string? Manifest)
{
    public override string ToString() => Name;
    private const string RegistryPath = @"SOFTWARE\Khronos\OpenXR\1";
    private const string CandidatesVariable = "SRF_OPENXR_CANDIDATES";
    private static readonly StringComparer Paths = StringComparer.OrdinalIgnoreCase;

    internal static string SavedChoice(JsonElement settings, string? choice) =>
        !settings.TryGetProperty("VrRuntime", out _) && settings.TryGetProperty("UseSteamVr", out var old) && old.ValueKind == JsonValueKind.True
            ? "SteamVR" : choice ?? "";

    // Read a manifest as data. Only the game's OpenXR loader loads the runtime.
    internal static OpenXrRuntime ReadManifest(string path)
    {
        if (!Path.IsPathFullyQualified(path) || !Path.GetExtension(path).Equals(".json", StringComparison.OrdinalIgnoreCase))
            throw new InvalidDataException("Choose an OpenXR runtime JSON file.");
        using var doc = JsonDocument.Parse(File.ReadAllText(path));
        var root = doc.RootElement;
        if (root.ValueKind != JsonValueKind.Object || !root.TryGetProperty("file_format_version", out var version) ||
            version.ValueKind != JsonValueKind.String || !Version.TryParse(version.GetString(), out var format) || format.Major != 1 ||
            !root.TryGetProperty("runtime", out var runtime) || runtime.ValueKind != JsonValueKind.Object ||
            !runtime.TryGetProperty("library_path", out var library) || library.ValueKind != JsonValueKind.String || string.IsNullOrWhiteSpace(library.GetString()))
            throw new InvalidDataException("This file does not describe an OpenXR runtime.");
        var dll = library.GetString()!;
        var libraryPath = Path.GetFullPath(dll, Path.GetDirectoryName(path)!);
        // A bare filename can also resolve through the loader's DLL search path.
        if (dll != Path.GetFileName(dll) || File.Exists(libraryPath))
        {
            using var image = new PEReader(File.OpenRead(libraryPath));
            if (image.PEHeaders.CoffHeader.Machine != Machine.Amd64 || image.PEHeaders.PEHeader?.Magic != PEMagic.PE32Plus)
                throw new InvalidDataException($"{Path.GetFileName(path)} must reference a Windows x64 OpenXR runtime.");
        }
        string name = runtime.TryGetProperty("name", out var label) && label.ValueKind == JsonValueKind.String && !string.IsNullOrWhiteSpace(label.GetString())
            ? label.GetString()! : Path.GetFileNameWithoutExtension(path);
        return Path.GetFileName(path).ToLowerInvariant() switch
        {
            "steamxr_win64.json" => new("SteamVR", "SteamVR", path),
            "virtualdesktop-openxr.json" => new("VDXR", "Virtual Desktop (VDXR)", path),
            _ => new(path, name, path)
        };
    }

    internal static bool DiscoveryError(Exception e) => e is IOException or UnauthorizedAccessException or SecurityException or JsonException or ArgumentException or InvalidDataException or BadImageFormatException;

    private static (string? SystemManifest, List<OpenXrRuntime> Installed) Discover()
    {
        var installed = new List<OpenXrRuntime>();
        var seen = new HashSet<string>(Paths);
        var disabled = new HashSet<string>(Paths);
        OpenXrRuntime? Add(string? path)
        {
            if (string.IsNullOrWhiteSpace(path)) return null;
            try
            {
                path = Environment.ExpandEnvironmentVariables(path);
                if (!Path.IsPathFullyQualified(path)) return null;
                path = Path.GetFullPath(path);
                if (disabled.Contains(path) || !seen.Add(path) || !File.Exists(path)) return null;
                var item = ReadManifest(path);
                installed.Add(item);
                return item;
            }
            catch (Exception e) when (DiscoveryError(e)) { return null; }
        }
        string? system = null;
        try
        {
            using var machine = RegistryKey.OpenBaseKey(RegistryHive.LocalMachine, RegistryView.Registry64);
            using var xr = machine.OpenSubKey(RegistryPath);
            system = xr?.GetValue("ActiveRuntime") as string;
            system = Add(system)?.Manifest ?? system;
            using var available = xr?.OpenSubKey("AvailableRuntimes");
            if (available != null)
            {
                var paths = available.GetValueNames();
                foreach (var path in paths.Where(p => available.GetValue(p) is not 0))
                    disabled.Add(Environment.ExpandEnvironmentVariables(path));
                foreach (var path in paths.Order(Paths)) Add(path);
            }
        }
        catch (Exception e) when (DiscoveryError(e)) { }
        if (!installed.Any(r => r.Id == "SteamVR"))
        {
            var registration = Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData), "openvr", "openvrpaths.vrpath");
            try
            {
                if (File.Exists(registration))
                {
                    using var doc = JsonDocument.Parse(File.ReadAllText(registration));
                    if (doc.RootElement.ValueKind == JsonValueKind.Object && doc.RootElement.TryGetProperty("runtime", out var dirs) && dirs.ValueKind == JsonValueKind.Array)
                        foreach (var dir in dirs.EnumerateArray())
                        {
                            if (dir.ValueKind != JsonValueKind.String || dir.GetString() is not string p || !Path.IsPathFullyQualified(p)) continue;
                            if (Add(Path.Combine(p, "steamxr_win64.json")) != null) break;
                        }
                }
            }
            catch (Exception e) when (DiscoveryError(e)) { }
        }
        if (!installed.Any(r => r.Id == "SteamVR"))
        {
            var defaultSteam = Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.ProgramFilesX86), "Steam");
            string? steam = null;
            try
            {
                using var key = Registry.CurrentUser.OpenSubKey(@"Software\Valve\Steam");
                steam = key?.GetValue("SteamPath") as string;
            }
            catch (Exception e) when (DiscoveryError(e)) { }
            foreach (var root in new[] { steam, defaultSteam }.OfType<string>().Distinct(Paths))
            {
                if (!Path.IsPathFullyQualified(root)) continue;
                if (SteamVrManifests(root).Any(path => Add(path) != null)) break;
            }
        }
        if (!installed.Any(r => r.Id == "VDXR"))
        {
            var path = Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.ProgramFiles), "Virtual Desktop Streamer", "OpenXR", "virtualdesktop-openxr.json");
            Add(path);
        }
        return (system, installed);
    }

    private static IEnumerable<string> SteamVrManifests(string root)
    {
        var libraries = new List<string> { root };
        try
        {
            var file = new FileInfo(Path.Combine(root, "steamapps", "libraryfolders.vdf"));
            if (file.Exists && file.Length <= 1024 * 1024)
                foreach (Match match in Regex.Matches(File.ReadAllText(file.FullName), @"""path""\s*""([^""]+)"""))
                {
                    var path = match.Groups[1].Value.Replace(@"\\", @"\");
                    if (Path.IsPathFullyQualified(path)) libraries.Add(path);
                }
        }
        catch (Exception e) when (DiscoveryError(e)) { }
        return libraries.Distinct(Paths).Select(path => Path.Combine(path, "steamapps", "common", "SteamVR", "steamxr_win64.json"));
    }

    internal static List<OpenXrRuntime> Choices(string selected)
    {
        var (system, installed) = Discover();
        var inherited = Environment.GetEnvironmentVariable("XR_RUNTIME_JSON");
        var automatic = new OpenXrRuntime("", "Automatic (Windows OpenXR runtime)", system);
        if (!string.IsNullOrWhiteSpace(inherited))
        {
            try
            {
                var item = ReadManifest(inherited);
                automatic = new("", $"Automatic ({item.Name} override)", item.Manifest);
                installed.Insert(0, item);
            }
            catch (Exception e) when (DiscoveryError(e)) { automatic = new("", "Automatic (XR_RUNTIME_JSON override)", inherited); }
        }
        var choices = installed.DistinctBy(r => r.Id, Paths).OrderBy(r => r.Name, Paths).ToList();
        choices.Insert(0, automatic);
        if (!choices.Any(r => Paths.Equals(r.Id, selected)))
        {
            try
            {
                var custom = ReadManifest(selected);
                choices.Add(new(selected, $"{custom.Name} ({Path.GetFileName(selected)})", custom.Manifest));
            }
            catch (Exception e) when (DiscoveryError(e)) { choices.Add(new(selected, $"{selected} (unavailable)", null)); }
        }
        return choices;
    }

    internal static void Configure(ProcessStartInfo launch, string selected)
    {
        launch.Environment.Remove(CandidatesVariable);
        if (!string.IsNullOrEmpty(selected))
        {
            launch.Environment["XR_RUNTIME_JSON"] = Resolve(selected);
            return;
        }
        if (launch.Environment.TryGetValue("XR_RUNTIME_JSON", out var inherited) && !string.IsNullOrWhiteSpace(inherited)) return;
        launch.Environment.Remove("XR_RUNTIME_JSON");
        var (system, installed) = Discover();
        var candidates = installed.Where(r => !Paths.Equals(r.Manifest, system)).Select(r => r.Manifest);
        var list = string.Join('\n', candidates);
        if (list.Length != 0) launch.Environment[CandidatesVariable] = list;
    }

    internal static string Resolve(string selected)
    {
        if (Path.IsPathFullyQualified(selected)) return ReadManifest(selected).Manifest!;
        return Choices(selected).First(r => r.Id.Equals(selected, StringComparison.OrdinalIgnoreCase)).Manifest
            ?? throw new FileNotFoundException($"The selected OpenXR runtime ({selected}) is unavailable. Check Settings → Graphics → VR.");
    }

    internal static string LastSession(string? stage)
    {
        if (stage != null)
        {
            try
            {
                using var file = new FileStream(Path.Combine(stage, "native", "openxr-last-drive.log"), FileMode.Open, FileAccess.Read, FileShare.ReadWrite | FileShare.Delete);
                using var reader = new StreamReader(file);
                string? runtime = null;
                string? headset = null, failure = null;
                for (int i = 0; i < 256 && reader.ReadLine() is string line; ++i)
                {
                    if (line.StartsWith("OpenXR startup failed: ", StringComparison.Ordinal))
                    {
                        failure = line["OpenXR startup failed: ".Length..];
                        runtime = headset = null;
                    }
                    if (line.StartsWith("Runtime ", StringComparison.Ordinal) && !line.StartsWith("Runtime controls ", StringComparison.Ordinal)) runtime = line[8..];
                    if (line.StartsWith("Headset ", StringComparison.Ordinal)) headset = line[8..];
                    if (runtime != null && line.StartsWith("Eye targets ", StringComparison.Ordinal))
                        return headset == null ? $"Last VR run used {runtime}." : $"Last VR run used {runtime} with {headset}.";
                }
                if (failure != null) return $"Last VR launch failed. {failure}";
            }
            catch (Exception e) when (e is IOException or UnauthorizedAccessException) { }
        }
        return "The game reports the runtime and headset here after a VR launch.";
    }
}

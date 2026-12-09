using System.Text.Json;

namespace StuntRaceFX.Launcher;

internal sealed partial class BuildPipeline
{
    private static readonly string[] StockPreviewCars = ["4wd", "coupe", "f-type"];
    private static readonly RaceStyle[] PreviewStyles = [RaceStyle.Original, RaceStyle.N64, RaceStyle.Remastered];
    private static int PreviewSteps => GameContent.Courses.Length + GameContent.CustomCourses.Length + 2;

    internal static bool CanRebuildPreviews(BuildRecord? record) =>
        record is { ContentVersion: <= GameContent.CurrentVersion, RecipeVersion: <= CurrentRecipeVersion,
            FlightVisualStyles: true, WatercraftReady: true } &&
        record.ContentVersion >= Math.Max(GameContent.CalderaRun.MinimumContentVersion, GameContent.CoralWake.MinimumContentVersion);

    internal async Task RebuildPreviewsAsync(string rom, string output, IProgress<BuildProgress> progress, CancellationToken cancel)
    {
        output = Path.GetFullPath(output);
        using var buildLock = new FileStream(Path.Combine(output, ".build.lock"), FileMode.OpenOrCreate,
            FileAccess.ReadWrite, FileShare.None);
        var current = LastSuccess(output);
        if (current == null || !CanRebuildPreviews(current))
            throw new InvalidOperationException("Build the game first to update the installed preview renderer.");

        rom = File.Exists(rom) ? rom : current.RomPath;
        VerifyInstalledRom(current with { RomPath = rom });
        rom = Path.GetFullPath(rom);
        var builds = Path.Combine(output, "builds");
        var installed = Path.Combine(builds, current.Directory);
        var native = Path.Combine(installed, "native");
        var id = NewBuildId();
        var stage = Directory.CreateDirectory(Path.Combine(builds, id)).FullName;
        bool promoted = false;
        try
        {
            await RenderCoursePreviewsAsync(installed, stage, rom, ReplayDirectory(source), null,
                args => RunAsync(Path.Combine(native, "srf_preview.exe"), args, native, report, cancel),
                (step, index) => progress.Report(new(step, 100 * index / (PreviewSteps + 1))), report, cancel);

            progress.Report(new("Installing previews…", 100 * PreviewSteps / (PreviewSteps + 1)));
            // Use a new stage so readers and the previous build stay consistent until promotion.
            foreach (var directory in Directory.EnumerateDirectories(installed))
                if ((File.GetAttributes(directory) & FileAttributes.ReparsePoint) == 0)
                    NativeBuildWorkspace.CopyDirectory(directory, Path.Combine(stage, Path.GetFileName(directory)), cancel);
            foreach (var file in Directory.EnumerateFiles(installed))
            {
                cancel.ThrowIfCancellationRequested();
                var name = Path.GetFileName(file);
                if (name != "build-record.json" && !System.IO.Enumeration.FileSystemName.MatchesSimpleExpression("preview-*.png", name))
                    File.Copy(file, Path.Combine(stage, name));
            }
            var record = current with { Directory = id, RomPath = rom, PreviewsSkipped = false };
            var json = JsonSerializer.Serialize(record, JsonOptions);
            AtomicWrite(Path.Combine(stage, "build-record.json"), json);
            cancel.ThrowIfCancellationRequested();
            AtomicWrite(Path.Combine(output, "last-success.json"), json);
            promoted = true;
            progress.Report(new("Course previews rebuilt.", 100));
        }
        finally
        {
            if (!promoted && IsWithin(stage, builds))
            {
                try { Directory.Delete(stage, recursive: true); }
                catch (IOException error) { report(error.Message); }
                catch (UnauthorizedAccessException error) { report(error.Message); }
            }
        }
    }

    private static async Task RenderCoursePreviewsAsync(string assets, string output, string rom, string replays,
        (string Stage, int Version)? previous, Func<string[], Task> run, Action<string, int> step, Action<string> log, CancellationToken cancel)
    {
        int reused = 0, rendered = 0, completed = 0;
        async Task Preview(string name, string[] arguments, string? existingName)
        {
            cancel.ThrowIfCancellationRequested();
            var target = Path.Combine(output, name);
            if (previous is { } installed && existingName != null &&
                TryReusePreview(Path.Combine(installed.Stage, existingName), target))
            {
                ++reused;
                return;
            }
            await run([.. arguments, "--width", "960", "--height", "540", "--screenshot", target]);
            if (!File.Exists(target)) throw new InvalidDataException($"The game did not render {name}.");
            ++rendered;
        }

        Task RoadPreview(GameCourse course, string car, RaceStyle style, string[] arguments)
        {
            var name = GameContent.CaptureName(course.Id, car, style, GameContent.CurrentVersion);
            var existing = previous is { } installed && !GameContent.PreviewNeedsRebuild(course, car, style, installed.Version)
                ? GameContent.CaptureName(course.Id, car, style, installed.Version) : null;
            return Preview(name, arguments, existing);
        }

        foreach (var course in GameContent.Courses.Concat(GameContent.CustomCourses))
        {
            step($"Preparing {course.Name} previews…", completed++);
            var world = Path.Combine(GameContent.AssetDirectory(assets, course.Id), "world.srfworld");
            string[] common = ["--world", world, "--race", "--rom", rom, "--course", course.Id, "--screenshot-no-hud"];
            bool custom = GameContent.IsCustomCourse(course.Id);
            if (!custom)
                foreach (var car in StockPreviewCars)
                    foreach (var style in PreviewStyles)
                    {
                        string[] options;
                        if (style == RaceStyle.Original)
                            options = ["--steps", "50", "--restart-check"];
                        else
                        {
                            var key = course.Id.Replace('-', '_');
                            var fixture = car == "4wd" ? $"{key}_clean_inputs.csv" : $"{key}_{car.Replace('-', '_')}_inputs.csv";
                            var frames = course.Id switch
                            {
                                "aqua-tunnel" => "380", "sunset-valley" => "1391", "night-owl" => "388",
                                "kings-forest" => "1853", "sea-breeze" => "505", "white-land" => "1994",
                                "night-cruise" => "1609", "lake-side" => "458", "big-ravine" => "605",
                                "sky-ramp" => "1165", "harbor-city" => "2200", _ => "245"
                            };
                            options = [.. GameContent.FlightStyleArguments(style, false), "--replay-input", Path.Combine(replays, fixture), "--steps", frames];
                        }
                        await RoadPreview(course, car, style, [.. common, "--car", car, .. options]);
                    }

            var models = custom ? StockPreviewCars.Concat(GameContent.CustomCars) : GameContent.CustomCars;
            foreach (var model in models)
                foreach (var style in PreviewStyles)
                    await RoadPreview(course, model, style,
                        [.. common, "--custom-content", "--car", model, "--steps", "60", .. GameContent.FlightStyleArguments(style, false)]);
        }

        step("Preparing Caldera Run previews…", completed++);
        foreach (var style in PreviewStyles)
        {
            var name = GameContent.FlightPreviewName(style);
            await Preview(name, ["--flight", GameContent.FlightTrack, .. GameContent.FlightStyleArguments(style, true)], name);
        }
        step("Preparing Coral Wake previews…", completed);
        foreach (var model in GameContent.WatercraftModels)
            foreach (var style in PreviewStyles)
            {
                var name = GameContent.WatercraftPreviewName(style, model);
                await Preview(name, ["--watercraft", GameContent.WatercraftEvent, "--watercraft-models", model, .. GameContent.FlightStyleArguments(style, true)], name);
            }
        log($"Course previews: {reused} reused, {rendered} rendered.");
    }

    private static (string Stage, int Version)? PreviousPreviewStage(string output, JsonElement rom, Action<string> log)
    {
        try
        {
            var record = LastSuccess(output);
            if (record == null || record.PreviewsSkipped) return null;
            using var previous = JsonDocument.Parse(record.RomManifest);
            return previous.RootElement.TryGetProperty("sha256", out var hash) &&
                string.Equals(hash.GetString(), rom.GetProperty("sha256").GetString(), StringComparison.OrdinalIgnoreCase)
                ? (Path.Combine(output, "builds", record.Directory), record.ContentVersion) : null;
        }
        catch (Exception error) when (error is JsonException or IOException or UnauthorizedAccessException or InvalidOperationException or ArgumentException)
        {
            log($"Existing previews could not be read. Rendering a new set. {error.Message}");
            return null;
        }
    }

    private static bool TryReusePreview(string source, string target)
    {
        if (!File.Exists(source)) return false;
        byte[] bytes;
        try
        {
            bytes = File.ReadAllBytes(source);
            using var stream = new MemoryStream(bytes, writable: false);
            using var image = Image.FromStream(stream, useEmbeddedColorManagement: false, validateImageData: true);
            if (image.RawFormat.Guid != System.Drawing.Imaging.ImageFormat.Png.Guid) return false;
        }
        catch (Exception error) when (error is ArgumentException or IOException or UnauthorizedAccessException or OutOfMemoryException) { return false; }
        File.WriteAllBytes(target, bytes);
        return true;
    }

    private static string NewBuildId() => DateTime.UtcNow.ToString("yyyyMMdd-HHmmss") + "-" + Guid.NewGuid().ToString("N")[..8];

    private static string ReplayDirectory(string root)
    {
        var packaged = Path.Combine(root, "replays");
        return Directory.Exists(packaged) ? packaged : Path.Combine(root, "tests", "fixtures");
    }
}

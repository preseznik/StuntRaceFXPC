namespace StuntRaceFX.Launcher;

internal sealed class NativeBuildWorkspace(string root, Action<string> log) : IDisposable
{
    // Leave room for compiler headers and CMake's nested probe directories.
    private const int NativeRootLimit = 120;
    private const string Prefix = "srf-build-";

    internal string Root { get; } = root;
    internal string Source => Path.Combine(Root, "src");

    internal static Task<NativeBuildWorkspace?> PrepareAsync(string source, string output, Toolchain tools,
        Action<string> log, CancellationToken cancel)
    {
        if (tools.DevelopmentOnly || (source.Length <= NativeRootLimit && output.Length <= NativeRootLimit))
            return Task.FromResult<NativeBuildWorkspace?>(null);

        return Task.Run<NativeBuildWorkspace?>(() =>
        {
            var workspace = new NativeBuildWorkspace(CreateRoot(), log);
            try
            {
                log($"Using a short temporary directory for the portable compiler: {workspace.Root}");
                workspace.CopyInputs(source, tools, cancel);
                return workspace;
            }
            catch
            {
                workspace.Dispose();
                throw;
            }
        }, cancel);
    }

    private static string CreateRoot()
    {
        Exception? failure = null;
        foreach (var parent in new[] { Path.GetTempPath(), Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData) })
        {
            if (string.IsNullOrWhiteSpace(parent) || Path.GetPathRoot(parent) is not { Length: 3 }) continue;
            var path = Path.GetFullPath(Path.Combine(parent, Prefix + Guid.NewGuid().ToString("N")[..16]));
            if (path.Length > NativeRootLimit - 5) continue;
            try { return Directory.CreateDirectory(path).FullName; }
            catch (IOException error) { failure = error; }
            catch (UnauthorizedAccessException error) { failure = error; }
        }
        throw new IOException("The portable compiler needs a short, writable local temporary folder. Check your Windows TEMP location.", failure);
    }

    private void CopyInputs(string source, Toolchain tools, CancellationToken cancel)
    {
        Directory.CreateDirectory(Source);
        File.Copy(Path.Combine(source, "CMakeLists.txt"), Path.Combine(Source, "CMakeLists.txt"));
        foreach (var path in new[] { "src", "include", Directory.Exists(Path.Combine(source, "replays")) ? "replays" : "tests/fixtures" })
            CopyDirectory(Path.Combine(source, path), Path.Combine(Source, path), cancel);

        var originalTools = Path.Combine(source, ".tools");
        var stagedTools = Path.Combine(Source, ".tools");
        Directory.CreateDirectory(stagedTools);
        foreach (var name in new[] { "toolchain.json", "dependencies.json" })
            File.Copy(Path.Combine(originalTools, name), Path.Combine(stagedTools, name));

        var directories = new[] { tools.Compiler, tools.CMake, tools.Ninja }
            .Select(path => Path.GetRelativePath(originalTools, path).Split(Path.DirectorySeparatorChar)[0])
            .Concat(["sdl3-3.4.16", "openxr-1.1.53"]).Distinct(StringComparer.OrdinalIgnoreCase);
        foreach (var name in directories)
        {
            var input = Path.Combine(originalTools, name);
            var target = Path.Combine(stagedTools, name);
            if (File.Exists(input)) File.Copy(input, target);
            else CopyDirectory(input, target, cancel);
        }
    }

    internal static void CopyDirectory(string source, string destination, CancellationToken cancel)
    {
        Directory.CreateDirectory(destination);
        var options = new EnumerationOptions { RecurseSubdirectories = true, IgnoreInaccessible = false,
            AttributesToSkip = FileAttributes.ReparsePoint };
        foreach (var file in Directory.EnumerateFiles(source, "*", options))
        {
            cancel.ThrowIfCancellationRequested();
            var target = Path.Combine(destination, Path.GetRelativePath(source, file));
            Directory.CreateDirectory(Path.GetDirectoryName(target)!);
            File.Copy(file, target);
        }
    }

    public void Dispose()
    {
        try { Directory.Delete(Root, recursive: true); }
        catch (IOException error) { log($"Could not remove temporary compiler files: {error.Message}"); }
        catch (UnauthorizedAccessException error) { log($"Could not remove temporary compiler files: {error.Message}"); }
    }
}

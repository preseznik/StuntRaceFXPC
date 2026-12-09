namespace StuntRaceFX.Launcher;

internal sealed record DogfightCoopLeaderboard(string Solo, string Lan)
{
    private static string DirectoryPath(DogfightDifficulty difficulty, EventSpeed speed) =>
        Path.Combine(LauncherUpdate.Home, "records", "dogfight-coop", $"{difficulty}-{speed}");

    internal static string NewSoloSession(DogfightDifficulty difficulty, EventSpeed speed)
    {
        var directory = Directory.CreateDirectory(DirectoryPath(difficulty, speed)).FullName;
        return Path.Combine(directory, $"solo-{Guid.NewGuid():N}.tsv");
    }

    internal static void RecordLan(Guid run, DogfightDifficulty difficulty, EventSpeed speed, int waves, string squad)
    {
        if (waves <= 0) return;
        var directory = Directory.CreateDirectory(DirectoryPath(difficulty, speed)).FullName;
        var path = Path.Combine(directory, $"lan-{run:N}.tsv");
        if (File.Exists(path)) return;
        var pending = Path.Combine(directory, $"{Guid.NewGuid():N}.tmp");
        try
        {
            File.WriteAllText(pending, $"1\t{waves}\t{squad}\n");
            File.Move(pending, path);
        }
        catch (IOException) when (File.Exists(path)) { } // Another launcher in this install saved the match.
        finally { File.Delete(pending); }
    }

    internal static DogfightCoopLeaderboard Read(DogfightDifficulty difficulty, EventSpeed speed)
    {
        var solo = new List<(int Waves, string Squad)>();
        var lan = new List<(int Waves, string Squad)>();
        var directory = DirectoryPath(difficulty, speed);
        if (Directory.Exists(directory)) foreach (var path in Directory.EnumerateFiles(directory, "*.tsv"))
        {
            var file = Path.GetFileName(path);
            bool isLan = file.StartsWith("lan-", StringComparison.Ordinal);
            if (!isLan && !file.StartsWith("solo-", StringComparison.Ordinal)) continue;
            var runs = new Dictionary<int, (int Waves, string Squad)>();
            try
            {
                using var stream = File.Open(path, FileMode.Open, FileAccess.Read, FileShare.ReadWrite | FileShare.Delete);
                using var reader = new StreamReader(stream);
                while (reader.ReadLine() is { } line)
                {
                    var fields = line.Split('\t');
                    if (fields.Length != (isLan ? 3 : 2) || !int.TryParse(fields[0], out int attempt) || attempt <= 0 ||
                        !int.TryParse(fields[1], out int waves) || waves <= 0 || waves <= runs.GetValueOrDefault(attempt).Waves) continue;
                    runs[attempt] = (waves, isLan ? fields[2] : "");
                }
            }
            catch (IOException) { continue; }
            catch (UnauthorizedAccessException) { continue; }
            (isLan ? lan : solo).AddRange(runs.Values);
        }

        static string Scores(List<(int Waves, string Squad)> runs) => runs.Count == 0 ? "No waves cleared yet" : string.Join(Environment.NewLine,
            runs.OrderByDescending(run => run.Waves).ThenBy(run => run.Squad).Take(5)
                .Select(run => $"{run.Waves} {(run.Waves == 1 ? "wave" : "waves")}" + (run.Squad.Length == 0 ? "" : $"  ·  {run.Squad}")));
        return new(Scores(solo), Scores(lan));
    }
}

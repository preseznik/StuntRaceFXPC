namespace StuntRaceFX.Launcher;

internal sealed record WatercraftLeaderboard(string Fastest, string BestTricks)
{
    private static string DirectoryPath => Path.Combine(LauncherUpdate.Home, "records", "coral-wake");

    internal static string NewSession()
    {
        Directory.CreateDirectory(DirectoryPath);
        return Path.Combine(DirectoryPath, $"{Guid.NewGuid():N}.tsv");
    }

    internal static WatercraftLeaderboard Read(string vehicle, EventSpeed speed)
    {
        var laps = new List<(long Ticks, uint Score)>();
        int model = Array.IndexOf(GameContent.WatercraftModels, vehicle);
        if (Directory.Exists(DirectoryPath))
        {
            foreach (var path in Directory.EnumerateFiles(DirectoryPath, "*.tsv"))
            {
                try
                {
                    using var file = File.Open(path, FileMode.Open, FileAccess.Read, FileShare.ReadWrite);
                    using var reader = new StreamReader(file);
                    while (reader.ReadLine() is { } line)
                    {
                        var fields = line.Split('\t');
                        if (fields.Length != 4 || !int.TryParse(fields[0], out int lapModel) || lapModel != model ||
                            !int.TryParse(fields[1], out int lapSpeed) || lapSpeed != (int)speed ||
                            !long.TryParse(fields[2], out long ticks) || ticks is <= 0 or > long.MaxValue / 100 ||
                            !uint.TryParse(fields[3], out uint score)) continue;
                        laps.Add((ticks, score));
                    }
                }
                catch (IOException) { }
                catch (UnauthorizedAccessException) { }
            }
        }

        static string Time(long ticks)
        {
            long centiseconds = ticks * 100 / 120;
            return $"{centiseconds / 6000:00}:{centiseconds / 100 % 60:00}.{centiseconds % 100:00}";
        }
        var fastest = laps.OrderBy(lap => lap.Ticks).ThenByDescending(lap => lap.Score).Take(5)
            .Select((lap, index) => $"{index + 1}.  {Time(lap.Ticks)}");
        var tricks = laps.Where(lap => lap.Score > 0).OrderByDescending(lap => lap.Score).ThenBy(lap => lap.Ticks).Take(5)
            .Select((lap, index) => $"{index + 1}.  {lap.Score:N0} pts");
        return new(laps.Count == 0 ? "No laps yet" : string.Join(Environment.NewLine, fastest),
            laps.Any(lap => lap.Score > 0) ? string.Join(Environment.NewLine, tricks) : "No scores yet");
    }
}

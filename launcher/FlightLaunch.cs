using System.Diagnostics;

namespace StuntRaceFX.Launcher;

internal static class FlightLaunch
{
    internal static FlightControls? Choose(LauncherSettings settings, LauncherLook look, IWin32Window owner, bool race = false)
    {
        var stage = ReadyStage(settings, race);
        using var dialog = new FlightDialog(settings, look, stage, race);
        return dialog.ShowDialog(owner) == DialogResult.OK ? dialog.SelectedControls : null;
    }

    internal static Process Start(LauncherSettings settings) => BuildPipeline.Start(Prepare(settings));

    internal static ProcessStartInfo Prepare(LauncherSettings settings, bool race = false, LanGrid? lan = null, RaceStyle? lanStyle = null)
    {
        var stage = ReadyStage(settings, race, lan != null) ??
            throw new InvalidOperationException("Enable Custom content and rebuild from Game files to play Caldera Run.");
        var style = lanStyle ?? RaceLaunch.Style(settings);
        var info = PrepareDesktopEvent(settings, stage, style, "--flight", GameContent.FlightTrack, lan?.Speed);
        var goal = lan?.DogfightGoal ?? GameContent.DogfightGoal(settings);
        bool coop = lan?.DogfightCoop ?? settings.FlightDogfightCoop;
        if (race || goal != 0 || coop)
        {
            info.ArgumentList.Add("--flight-drivers");
            info.ArgumentList.Add((lan?.Cars.Length ?? LanLobby.MaxDrivers).ToString(System.Globalization.CultureInfo.InvariantCulture));
        }
        if (coop)
        {
            var waves = lan?.CoopWaveLimit ?? GameContent.CoopWaves(settings.DogfightCoopWaveLimit);
            info.ArgumentList.Add("--dogfight-coop");
            info.ArgumentList.Add("--coop-waves");
            info.ArgumentList.Add(waves.ToString(System.Globalization.CultureInfo.InvariantCulture));
            if (waves == 0 && lan == null)
            {
                info.ArgumentList.Add("--coop-record-file");
                info.ArgumentList.Add(DogfightCoopLeaderboard.NewSoloSession(GameContent.AiDifficulty(settings.DogfightAi), GameContent.SpeedFor(settings, GameContent.FlightTrack)));
            }
        }
        if (goal != 0)
        {
            info.ArgumentList.Add("--dogfight");
            info.ArgumentList.Add(goal.ToString(System.Globalization.CultureInfo.InvariantCulture));
        }
        if (goal != 0 || coop)
        {
            info.ArgumentList.Add("--dogfight-ai");
            info.ArgumentList.Add(GameContent.AiDifficulty(lan?.DogfightAi ?? settings.DogfightAi).ToString().ToLowerInvariant());
        }
        else if (race && lan == null) AddLaps(info, settings);
        if (lan != null)
        {
            info.RedirectStandardInput = info.RedirectStandardOutput = true;
            info.StandardInputEncoding = new System.Text.UTF8Encoding(false);
            info.ArgumentList.Add("--lan-seat");
            info.ArgumentList.Add(lan.Seat.ToString(System.Globalization.CultureInfo.InvariantCulture));
            if (lan.DropIn) info.ArgumentList.Add("--lan-drop-in");
        }
        if (settings.FlightRightStick) info.ArgumentList.Add("--flight-right-stick");
        if (settings.InvertFlightPitch) info.ArgumentList.Add("--invert-flight-pitch");
        return info;
    }

    internal static ProcessStartInfo PrepareDesktopEvent(LauncherSettings settings, string stage, RaceStyle style, string mode, string eventId, EventSpeed? speed = null)
    {
        var native = Path.Combine(stage, "native");
        var display = RaceLaunch.Display(settings, style == RaceLaunch.Style(settings) ?
            RaceLaunch.Profile(settings with { QuickRace = true, EasyRideVr = false, NormalVr = false }) : RaceLaunch.StyleName(style));
        var dimensions = display.Resolution.Split('x', StringSplitOptions.TrimEntries);
        var info = new ProcessStartInfo(Path.Combine(native, "srf_preview.exe")) { WorkingDirectory = native, UseShellExecute = false };
        foreach (var arg in new[] { mode, eventId, "--width", dimensions[0], "--height", dimensions[1],
            "--controller-config", Path.GetFullPath(ControllerProfile.FilePath(settings.OutputPath)) })
            info.ArgumentList.Add(arg);
        info.ArgumentList.Add("--event-speed");
        info.ArgumentList.Add((speed ?? GameContent.SpeedFor(settings, eventId)).ToString().ToLowerInvariant());
        foreach (var arg in GameContent.FlightStyleArguments(style, settings.N64LowRaster)) info.ArgumentList.Add(arg);
        if (style == RaceStyle.Remastered)
        {
            var quality = RemasteredQuality.Read(settings, false);
            info.ArgumentList.Add("--time-of-day");
            info.ArgumentList.Add(Math.Clamp(settings.RemasteredHour, 0, 23).ToString(System.Globalization.CultureInfo.InvariantCulture));
            info.ArgumentList.Add("--msaa");
            info.ArgumentList.Add(quality.RemasteredMsaa.ToString(System.Globalization.CultureInfo.InvariantCulture));
            info.ArgumentList.Add("--weather");
            info.ArgumentList.Add(GameContent.WeatherIds.Contains(settings.RemasteredWeather) ? settings.RemasteredWeather : "clear");
            if (quality.RayTracedReflections && eventId == GameContent.FlightTrack)
                info.ArgumentList.Add("--ray-traced-reflections");
        }
        if (display.WindowMode == 1) info.ArgumentList.Add("--borderless");
        if (display.WindowMode == 2) info.ArgumentList.Add("--exclusive-fullscreen");
        if (display.DesktopFps != 0)
        {
            info.ArgumentList.Add("--desktop-fps");
            info.ArgumentList.Add(display.DesktopFps.ToString(System.Globalization.CultureInfo.InvariantCulture));
        }
        return info;
    }
    internal static void AddLaps(ProcessStartInfo info, LauncherSettings settings)
    {
        info.ArgumentList.Add("--laps");
        info.ArgumentList.Add(GameContent.RaceLaps(settings).ToString(System.Globalization.CultureInfo.InvariantCulture));
    }

    private static string? ReadyStage(LauncherSettings settings, bool race = false, bool lan = false)
    {
        if (!settings.CustomContent || (!lan && (!settings.QuickRace || RaceLaunch.Vr(settings))) || string.IsNullOrWhiteSpace(settings.OutputPath))
            return null;
        var record = BuildPipeline.LastSuccess(settings.OutputPath);
        if (record is not { FlightReady: true, FlightRevision: GameContent.FlightRulesRevision } || (race && !record.FlightRaces) ||
            (RaceLaunch.Style(settings) != RaceStyle.Original && !record.FlightVisualStyles))
            return null;
        return Path.Combine(Path.GetFullPath(settings.OutputPath), "builds", record.Directory);
    }
}

internal sealed record FlightControls(bool RightStick, bool InvertPitch, EventSpeed Speed, bool Dogfight, int KillLimit, DogfightDifficulty Ai, bool Coop, int CoopWaves);

internal sealed class FlightDialog : Form
{
    private readonly ComboBox stick = new() { DropDownStyle = ComboBoxStyle.DropDownList, Width = 125, AccessibleName = "Flight stick" };
    private readonly CheckBox invert = new() { Text = "Invert Xbox pitch", AutoSize = true };
    private readonly ComboBox speed = new() { DropDownStyle = ComboBoxStyle.DropDownList, Width = 190, AccessibleName = "Speed class" };
    private readonly ComboBox mode = new() { DropDownStyle = ComboBoxStyle.DropDownList, Width = 150, AccessibleName = "Flight launch mode" };
    private readonly TrackBar kills = new() { Minimum = 1, Maximum = GameContent.MaxKillLimit, Width = 200, AutoSize = true, AccessibleName = "Kill limit" };
    private readonly ComboBox ai = new() { Width = 150, DropDownStyle = ComboBoxStyle.DropDownList, AccessibleName = "AI difficulty" };
    private readonly ComboBox waves = new() { Width = 150, DropDownStyle = ComboBoxStyle.DropDownList, AccessibleName = "Enemy waves" };
    internal FlightControls SelectedControls => new(stick.SelectedIndex == 1, invert.Checked, ((SpeedOption)speed.SelectedItem!).Speed,
        mode.SelectedIndex == 1, kills.Value, (DogfightDifficulty)ai.SelectedItem!, mode.SelectedIndex == 2, waves.SelectedIndex);

    internal FlightDialog(LauncherSettings settings, LauncherLook look, string? stage, bool race)
    {
        Text = "Caldera Run · Tern-7";
        StartPosition = FormStartPosition.CenterParent;
        FormBorderStyle = FormBorderStyle.FixedDialog;
        MinimizeBox = MaximizeBox = false;
        AutoScaleMode = AutoScaleMode.Dpi;
        ClientSize = new Size(548, 620);
        var panel = new FlowLayoutPanel { Dock = DockStyle.Fill, Padding = new Padding(14), FlowDirection = FlowDirection.TopDown, WrapContents = false, AutoScroll = true };
        var preview = new PictureBox { Size = new Size(490, 218), SizeMode = PictureBoxSizeMode.Zoom };
        var style = RaceLaunch.Style(settings);
        var previewPath = stage == null ? null : Path.Combine(stage, GameContent.FlightPreviewName(style));
        if (File.Exists(previewPath))
        {
            using var image = Image.FromFile(previewPath!);
            preview.Image = new Bitmap(image);
        }
        else preview.Image = new Bitmap(PreviewArt.WinForms);
        Disposed += (_, _) => preview.Image?.Dispose();
        panel.Controls.Add(preview);
        var format = new Label { AutoSize = true, Margin = new Padding(3, 10, 3, 3) };
        panel.Controls.Add(format);
        var guide = new Label { AutoSize = true, MaximumSize = new Size(494, 0) };
        panel.Controls.Add(guide);
        var controls = new FlowLayoutPanel { AutoSize = true };
        controls.Controls.Add(new Label { Text = "Flight stick", AutoSize = true, Margin = new Padding(3, 7, 3, 3) });
        stick.Items.AddRange(["Left stick", "Right stick"]);
        stick.SelectedIndex = settings.FlightRightStick ? 1 : 0;
        invert.Checked = settings.InvertFlightPitch;
        controls.Controls.AddRange([stick, invert]);
        panel.Controls.Add(controls);
        speed.Items.AddRange(GameContent.SpeedOptions(GameContent.FlightTrack));
        speed.SelectedIndex = Array.IndexOf(GameContent.EventSpeeds, GameContent.ValidSpeed(settings.FlightSpeed));
        var power = new FlowLayoutPanel { AutoSize = true };
        power.Controls.AddRange([new Label { Text = "Speed class", AutoSize = true, Margin = new Padding(3, 7, 3, 3) }, speed]);
        panel.Controls.Add(power);
        mode.Items.AddRange([race ? "Quick Race" : "Time trial", "Dogfight", GameContent.DogfightCoopName]);
        ai.Items.AddRange(Enum.GetValues<DogfightDifficulty>().Cast<object>().ToArray());
        ai.SelectedItem = GameContent.AiDifficulty(settings.DogfightAi);
        kills.Value = GameContent.KillLimit(settings.FlightKillLimit);
        var goal = new Label { AutoSize = true, Margin = new Padding(3, 7, 3, 3) };
        var config = new FlowLayoutPanel { AutoSize = true };
        config.Controls.AddRange([goal, kills]);
        var difficulty = LauncherDesign.FieldBox("AI difficulty", ai);
        waves.Items.AddRange(GameContent.CoopWaveChoices);
        waves.SelectedIndex = GameContent.CoopWaves(settings.DogfightCoopWaveLimit);
        var wavesField = LauncherDesign.FieldBox("Enemy waves", waves);
        panel.Controls.Add(LauncherDesign.FieldBox("Flight launch mode", mode));
        panel.Controls.Add(difficulty);
        panel.Controls.Add(config);
        panel.Controls.Add(wavesField);
        if (stage == null)
            panel.Controls.Add(new Label { Text = "Rebuild in Settings → Game files to fly Caldera Run in this style.", AutoSize = true });
        var actions = new FlowLayoutPanel { AutoSize = true };
        var launch = new Button { Text = "Fly Caldera Run", AutoSize = true, DialogResult = DialogResult.OK, Enabled = stage != null, Tag = SurfaceRole.Primary };
        var close = new Button { Text = "Close", AutoSize = true, DialogResult = DialogResult.Cancel };
        var records = new Button { Text = "Endless leaderboard", AutoSize = true };
        records.Click += (_, _) => DogfightCoopLeaderboardDialog.Show(this, look, (DogfightDifficulty)ai.SelectedItem!, (SpeedOption)speed.SelectedItem!);
        actions.Controls.AddRange([launch, close, records]); panel.Controls.Add(actions);
        void RefreshMode()
        {
            bool dogfight = mode.SelectedIndex == 1;
            bool coop = mode.SelectedIndex == 2;
            config.Visible = dogfight;
            difficulty.Visible = dogfight || coop;
            wavesField.Visible = records.Visible = coop;
            goal.Text = $"Kill limit · {kills.Value}";
            format.Text = coop ? $"{GameContent.CoopWaveLabel(waves.SelectedIndex)} · 3 AI wingmates · {RaceLaunch.StyleName(style)}" :
                dogfight ? $"Dogfight against 3 bots · {RaceLaunch.StyleName(style)}" :
                (race ? $"Quick Race · {GameContent.RaceLaps(settings)} laps · {GameContent.CalderaRunRingCount} rings per lap · {RaceLaunch.StyleName(style)}" :
                    $"Solo time trial · Unlimited laps · {GameContent.CalderaRunRingCount} rings per lap · {RaceLaunch.StyleName(style)}");
            guide.Text = "WASD / Xbox stick to fly · Up / A to accelerate · Down / LT to brake\nSpace / X to boost · F / RT to fire\n" +
                "LB / RB (L1 / R1) or Z / X to roll left / right.\n" +
                "Hold Shift / Y. Flick left–right or right–left (A–D or D–A) to roll.\nFlick down–up (S–W) to loop. Release upward input at the top to reverse." +
                (dogfight || coop ? "\nCollect cyan shields and fly through rotating gold rings for a speed surge.\nHull regenerates after three seconds without a hit." : " · Backspace / View to recover");
            launch.Text = coop ? "Start Co-op" : dogfight ? "Start Dogfight" : "Fly Caldera Run";
        }
        kills.ValueChanged += (_, _) => RefreshMode();
        waves.SelectedIndexChanged += (_, _) => RefreshMode();
        mode.SelectedIndexChanged += (_, _) => RefreshMode();
        mode.SelectedIndex = settings.FlightDogfightCoop ? 2 : settings.FlightDogfight ? 1 : 0;
        AcceptButton = launch; CancelButton = close;
        Controls.Add(panel);
        LauncherDesign.For(look).Apply(this);
    }
}

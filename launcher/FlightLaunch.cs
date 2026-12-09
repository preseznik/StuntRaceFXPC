using System.Diagnostics;

namespace StuntRaceFX.Launcher;

internal static class FlightLaunch
{
    internal static FlightControls? Choose(LauncherSettings settings, LauncherLook look, IWin32Window owner)
    {
        var stage = ReadyStage(settings);
        using var dialog = new FlightDialog(settings, look, stage);
        return dialog.ShowDialog(owner) == DialogResult.OK ? dialog.SelectedControls : null;
    }

    internal static Process Start(LauncherSettings settings) => BuildPipeline.Start(Prepare(settings));

    internal static ProcessStartInfo Prepare(LauncherSettings settings, bool race = false, LanGrid? lan = null, RaceStyle? lanStyle = null)
    {
        var stage = ReadyStage(settings, race, lan != null) ??
            throw new InvalidOperationException("Enable Custom content and rebuild from Game files to play Caldera Run.");
        var style = lanStyle ?? RaceLaunch.Style(settings);
        var info = PrepareDesktopEvent(settings, stage, style, "--flight", GameContent.FlightTrack, lan?.Speed);
        if (race)
        {
            info.ArgumentList.Add("--flight-drivers");
            info.ArgumentList.Add((lan?.Cars.Length ?? LanLobby.MaxDrivers).ToString(System.Globalization.CultureInfo.InvariantCulture));
        }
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
        var display = RaceLaunch.Display(settings, RaceLaunch.StyleName(style));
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

internal sealed record FlightControls(bool RightStick, bool InvertPitch, EventSpeed Speed);

internal sealed class FlightDialog : Form
{
    private readonly ComboBox stick = new() { DropDownStyle = ComboBoxStyle.DropDownList, Width = 125, AccessibleName = "Flight stick" };
    private readonly CheckBox invert = new() { Text = "Invert Xbox pitch", AutoSize = true };
    private readonly ComboBox speed = new() { DropDownStyle = ComboBoxStyle.DropDownList, Width = 190, AccessibleName = "Speed class" };
    internal FlightControls SelectedControls => new(stick.SelectedIndex == 1, invert.Checked, ((SpeedOption)speed.SelectedItem!).Speed);

    internal FlightDialog(LauncherSettings settings, LauncherLook look, string? stage)
    {
        Text = "Caldera Run · Tern-7";
        StartPosition = FormStartPosition.CenterParent;
        FormBorderStyle = FormBorderStyle.FixedDialog;
        MinimizeBox = MaximizeBox = false;
        AutoScaleMode = AutoScaleMode.Dpi;
        ClientSize = new Size(530, 498);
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
        panel.Controls.Add(new Label { Text = $"Solo time trial · 20 rings · Tern-7 · {RaceLaunch.StyleName(style)}", AutoSize = true, Margin = new Padding(3, 10, 3, 3) });
        panel.Controls.Add(new Label { Text = "WASD / Xbox stick to fly · Up / A to accelerate · Down / LT to brake\nSpace / X to boost · F / RT to fire · Backspace / View to recover", AutoSize = true });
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
        if (stage == null)
            panel.Controls.Add(new Label { Text = "Rebuild in Settings → Game files to fly Caldera Run in this style.", AutoSize = true });
        var actions = new FlowLayoutPanel { AutoSize = true };
        var launch = new Button { Text = "Fly Caldera Run", AutoSize = true, DialogResult = DialogResult.OK, Enabled = stage != null, Tag = SurfaceRole.Primary };
        var close = new Button { Text = "Close", AutoSize = true, DialogResult = DialogResult.Cancel };
        actions.Controls.AddRange([launch, close]); panel.Controls.Add(actions);
        AcceptButton = launch; CancelButton = close;
        Controls.Add(panel);
        LauncherDesign.For(look).Apply(this);
    }
}

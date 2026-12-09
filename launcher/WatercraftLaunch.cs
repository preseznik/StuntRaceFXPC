using System.Diagnostics;

namespace StuntRaceFX.Launcher;

internal static class WatercraftLaunch
{
    internal static bool SupportsRaces(BuildRecord? record) =>
        record is { WatercraftReady: true, WatercraftRevision: GameContent.WatercraftRulesRevision };

    internal static ProcessStartInfo Prepare(LauncherSettings settings, bool race = false, LanGrid? lan = null, RaceStyle? lanStyle = null)
    {
        var stage = ReadyStage(settings, lan != null) ??
            throw new InvalidOperationException("Enable Custom content and rebuild from Game files to play Coral Wake.");
        var info = FlightLaunch.PrepareDesktopEvent(settings, stage, lanStyle ?? RaceLaunch.Style(settings), "--watercraft", GameContent.WatercraftEvent, lan?.Speed);
        var model = GameContent.WatercraftModel(settings.Watercraft);
        var models = lan?.Cars ?? (race ? [model, GameContent.Switchback, GameContent.Skimmer, GameContent.Switchback] : [model]);
        info.ArgumentList.Add("--watercraft-models");
        info.ArgumentList.Add(string.Join(",", models));
        if (race && lan == null) FlightLaunch.AddLaps(info, settings);
        if (!race && lan == null)
        {
            info.ArgumentList.Add("--water-record-file");
            info.ArgumentList.Add(WatercraftLeaderboard.NewSession());
        }
        if (lan != null)
        {
            info.RedirectStandardInput = info.RedirectStandardOutput = true;
            info.StandardInputEncoding = new System.Text.UTF8Encoding(false);
            info.ArgumentList.Add("--lan-seat");
            info.ArgumentList.Add(lan.Seat.ToString(System.Globalization.CultureInfo.InvariantCulture));
            if (lan.DropIn) info.ArgumentList.Add("--lan-drop-in");
        }
        return info;
    }

    private static string? ReadyStage(LauncherSettings settings, bool lan)
    {
        if (!settings.CustomContent || (!lan && (!settings.QuickRace || RaceLaunch.Vr(settings))) ||
            string.IsNullOrWhiteSpace(settings.OutputPath)) return null;
        var record = BuildPipeline.LastSuccess(settings.OutputPath);
        return SupportsRaces(record) ? Path.Combine(Path.GetFullPath(settings.OutputPath), "builds", record!.Directory) : null;
    }

    internal static LauncherSettings? Choose(LauncherSettings settings, LauncherLook look, IWin32Window owner)
    {
        var style = RaceLaunch.Style(settings);
        var stage = ReadyStage(settings, false);
        using var dialog = new Form
        {
            Text = "Coral Wake · Time trial", StartPosition = FormStartPosition.CenterParent,
            FormBorderStyle = FormBorderStyle.FixedDialog, MinimizeBox = false, MaximizeBox = false,
            AutoScaleMode = AutoScaleMode.Dpi, ClientSize = new Size(530, 505)
        };
        var panel = new FlowLayoutPanel { Dock = DockStyle.Fill, Padding = new Padding(14), FlowDirection = FlowDirection.TopDown, WrapContents = false, AutoScroll = true };
        var preview = new PictureBox { Size = new Size(490, 218), SizeMode = PictureBoxSizeMode.Zoom };
        panel.Controls.Add(preview);
        panel.Controls.Add(new Label { Text = $"Solo time trial · Unlimited laps · {GameContent.CoralWakeGateCount} gates per lap · {RaceLaunch.StyleName(style)}", AutoSize = true, Margin = new Padding(3, 10, 3, 3) });
        var craft = new ComboBox { Width = 190, DropDownStyle = ComboBoxStyle.DropDownList, AccessibleName = "Watercraft" };
        craft.Items.AddRange(["Skimmer (seated)", "Switchback (stand-up)"]);
        string Model() => GameContent.WatercraftModels[Math.Max(0, craft.SelectedIndex)];
        craft.SelectedIndexChanged += (_, _) =>
        {
            string? path = stage == null ? null : Path.Combine(stage, GameContent.WatercraftPreviewName(style, Model()));
            using var source = File.Exists(path) ? Image.FromFile(path!) : null;
            var old = preview.Image;
            preview.Image = new Bitmap(source ?? PreviewArt.WinForms);
            old?.Dispose();
        };
        dialog.Disposed += (_, _) => preview.Image?.Dispose();
        craft.SelectedIndex = Array.IndexOf(GameContent.WatercraftModels, GameContent.WatercraftModel(settings.Watercraft));
        panel.Controls.Add(craft);
        var speed = new ComboBox { Width = 190, DropDownStyle = ComboBoxStyle.DropDownList, AccessibleName = "Speed class" };
        speed.Items.AddRange(GameContent.SpeedOptions(GameContent.WatercraftEvent));
        speed.SelectedIndex = Array.IndexOf(GameContent.EventSpeeds, GameContent.ValidSpeed(settings.WatercraftSpeed));
        var power = new FlowLayoutPanel { AutoSize = true };
        power.Controls.AddRange([new Label { Text = "Speed class", AutoSize = true, Margin = new Padding(3, 7, 3, 3) }, speed]);
        panel.Controls.Add(power);
        panel.Controls.Add(new Label { Text = "WASD / arrows or Xbox left stick + RT / LT\nQ / E or stick forward / back to lean · Backspace / View to recover", AutoSize = true });
        panel.Controls.Add(new Label { Text = "LB / RB (L1 / R1) or Z / X to punch left / right.\nA punch can wipe out a rider alongside you.", AutoSize = true });
        panel.Controls.Add(new Label { Text = "In the air, flick forward then back to flip, side to side to roll,\nor back then forward to dive. Hold the final direction to keep spinning.\nAfter a wipeout, swim to your ski or wait 10 seconds to respawn.", AutoSize = true });
        panel.Controls.Add(new Label { Text = "On water, Down then Up, E then Q, or stick back then forward\nstarts a handstand. Steer gently and release when the legs wobble.\nAlternate lean on shore to rock the ski forward.", AutoSize = true });
        if (stage == null)
            panel.Controls.Add(new Label { Text = "Rebuild in Settings → Game files to play Coral Wake.", AutoSize = true });
        var actions = new FlowLayoutPanel { AutoSize = true };
        var launch = new Button { Text = "Ride Coral Wake", AutoSize = true, DialogResult = DialogResult.OK, Enabled = stage != null, Tag = SurfaceRole.Primary };
        var close = new Button { Text = "Close", AutoSize = true, DialogResult = DialogResult.Cancel };
        var records = new Button { Text = "Local leaderboard", AutoSize = true };
        records.Click += (_, _) =>
        {
            var board = WatercraftLeaderboard.Read(Model(), ((SpeedOption)speed.SelectedItem!).Speed);
            using var table = new Form
            {
                Text = $"Coral Wake · {craft.SelectedItem} · {speed.SelectedItem}", StartPosition = FormStartPosition.CenterParent,
                FormBorderStyle = FormBorderStyle.FixedDialog, MinimizeBox = false, MaximizeBox = false,
                AutoScaleMode = AutoScaleMode.Dpi, ClientSize = new Size(390, 195)
            };
            var columns = new TableLayoutPanel { Dock = DockStyle.Fill, ColumnCount = 2, Padding = new Padding(15) };
            columns.ColumnStyles.Add(new ColumnStyle(SizeType.Percent, 50));
            columns.ColumnStyles.Add(new ColumnStyle(SizeType.Percent, 50));
            columns.Controls.Add(new Label { Text = "Fastest laps\n\n" + board.Fastest, AutoSize = true }, 0, 0);
            columns.Controls.Add(new Label { Text = "Best trick laps\n\n" + board.BestTricks, AutoSize = true }, 1, 0);
            table.Controls.Add(columns);
            LauncherDesign.For(look).Apply(table);
            table.ShowDialog(dialog);
        };
        actions.Controls.AddRange([launch, close, records]); panel.Controls.Add(actions);
        dialog.AcceptButton = launch; dialog.CancelButton = close;
        dialog.Controls.Add(panel);
        LauncherDesign.For(look).Apply(dialog);
        return dialog.ShowDialog(owner) == DialogResult.OK && stage != null ? settings with
        { Watercraft = Model(), WatercraftSpeed = ((SpeedOption)speed.SelectedItem!).Speed } : null;
    }
}

namespace StuntRaceFX.Launcher;

internal static class DogfightCoopLeaderboardDialog
{
    internal static void Show(IWin32Window owner, LauncherLook look, DogfightDifficulty difficulty, SpeedOption speed)
    {
        var board = DogfightCoopLeaderboard.Read(difficulty, speed.Speed);
        using var dialog = new Form
        {
            Text = $"Endless leaderboard · {difficulty} · {speed.Label}", StartPosition = FormStartPosition.CenterParent,
            FormBorderStyle = FormBorderStyle.FixedDialog, MinimizeBox = false, MaximizeBox = false,
            AutoScaleMode = AutoScaleMode.Dpi, ClientSize = new Size(420, 345)
        };
        var panel = new FlowLayoutPanel { Dock = DockStyle.Fill, FlowDirection = FlowDirection.TopDown, WrapContents = false, AutoScroll = true, Padding = new Padding(12) };
        var solo = LauncherDesign.CardBox("Solo");
        var lan = LauncherDesign.CardBox("LAN squads");
        solo.Controls.Add(new Label { Text = board.Solo, AutoSize = true, MaximumSize = new Size(360, 0) });
        lan.Controls.Add(new Label { Text = board.Lan, AutoSize = true, MaximumSize = new Size(360, 0) });
        var close = new Button { Text = "Close", AutoSize = true, DialogResult = DialogResult.Cancel };
        panel.Controls.AddRange([solo, lan, close]);
        dialog.Controls.Add(panel);
        dialog.CancelButton = close;
        LauncherDesign.For(look).Apply(dialog);
        dialog.ShowDialog(owner);
    }
}

using System.Windows;

namespace StuntRaceFX.Launcher.Modern;

internal partial class CoopLeaderboardDialog : Window
{
    internal CoopLeaderboardDialog(Window owner, DogfightDifficulty difficulty, EventSpeed speed)
    {
        InitializeComponent();
        Owner = owner;
        Resources.MergedDictionaries.Add(owner.Resources);
        Width = Math.Min(Width, SystemParameters.WorkArea.Width);
        MaxHeight = SystemParameters.WorkArea.Height;
        var option = GameContent.SpeedOptions(GameContent.FlightTrack).Single(option => option.Speed == speed);
        RankingClass.Text = $"{difficulty} · {option.Label}";
        var board = DogfightCoopLeaderboard.Read(difficulty, speed);
        SoloScores.Text = board.Solo;
        SquadScores.Text = board.Lan;
    }
}

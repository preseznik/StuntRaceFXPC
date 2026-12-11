using System.Windows;
using System.Windows.Automation.Peers;
using System.Windows.Automation.Provider;
using System.Windows.Input;
using System.Windows.Threading;

using Button = System.Windows.Controls.Button;
using CheckBox = System.Windows.Controls.CheckBox;
using ComboBox = System.Windows.Controls.ComboBox;
using ComboBoxItem = System.Windows.Controls.ComboBoxItem;

namespace StuntRaceFX.Launcher.Modern;

internal partial class EventSetupDialog : Window
{
    private readonly string course;
    private readonly LauncherSettings initial;
    private readonly DispatcherTimer padTimer = new() { Interval = TimeSpan.FromMilliseconds(90) };
    private ushort lastButtons = ushort.MaxValue;
    private bool polling;
    internal LauncherSettings Choice { get; private set; }

    internal EventSetupDialog(Window owner, LauncherGamepad pad, LauncherSettings settings, InstalledContent installed, CaptureLibrary pictures,
        string course, bool race)
    {
        this.course = course;
        Choice = initial = settings;
        InitializeComponent();
        Owner = owner;
        Resources.MergedDictionaries.Add(owner.Resources);
        Width = Math.Min(Width, SystemParameters.WorkArea.Width);
        MaxHeight = SystemParameters.WorkArea.Height;

        bool flight = course == GameContent.FlightTrack;
        var style = RaceLaunch.Style(settings);
        EventTitle.Text = GameContent.Course(course).Name;
        Title = EventTitle.Text + (race ? " · Quick Race" : " · Time trial");
        var format = flight ? $"{GameContent.CalderaRunRingCount} rings per lap" : $"{GameContent.CoralWakeGateCount} gates per lap";
        void RefreshMode()
        {
            bool dogfight = flight && FlightMode.SelectedIndex == 1;
            bool coop = flight && FlightMode.SelectedIndex == 2;
            KillLimitField.Visibility = dogfight || coop ? Visibility.Visible : Visibility.Collapsed;
            KillLimitControls.Visibility = dogfight ? Visibility.Visible : Visibility.Collapsed;
            CoopWavesField.Visibility = coop ? Visibility.Visible : Visibility.Collapsed;
            RaceLapsField.Visibility = race && !dogfight && !coop ? Visibility.Visible : Visibility.Collapsed;
            KillLimitLabel.Text = $"Kill limit · {(int)KillLimit.Value}";
            var laps = (int)(RaceLapsChoice.SelectedItem ?? GameContent.RaceLaps(settings));
            EventFormat.Text = coop ? $"{GameContent.CoopWaveLabel(CoopWaves.SelectedIndex)} · 3 AI wingmates · {RaceLaunch.StyleName(style)}" :
                dogfight ? $"Dogfight against 3 bots · First to {(int)KillLimit.Value} · {RaceLaunch.StyleName(style)}" :
                $"{(race ? $"Quick Race against 3 bots · {laps} {(laps == 1 ? "lap" : "laps")}" : "Solo time trial · Unlimited laps")} · {format} · {RaceLaunch.StyleName(style)}";
            LaunchEvent.Content = coop ? "Start Co-op" : dogfight ? "Start Dogfight" : race ? "Start race" : "Start time trial";
            if (flight)
                ControlGuide.Text = "WASD / Xbox stick to fly. Up / A to accelerate, Down / LT to brake, Space / X to boost, F / RT to fire. " +
                    "LB / RB (L1 / R1) or Z / X roll left or right. Hold Shift / Y and flick left–right or right–left to roll, or down–up to loop. Release the upward input at the top to reverse course. " +
                    (dogfight || coop ? "Collect cyan shields and fly through rotating gold rings for a surge of speed. Hull regenerates after three seconds without a hit." : "Backspace / View to recover.") +
                    (coop ? " Downed pilots rejoin when the squad clears the wave." : "");
        }
        VehicleChoice.ItemsSource = flight ? new[] { "Tern-7" } : new[] { "Skimmer (seated)", "Switchback (stand-up)" };
        VehicleChoice.IsEnabled = !flight;
        VehicleChoice.SelectedIndex = flight || settings.Watercraft != GameContent.Switchback ? 0 : 1;
        SpeedChoice.ItemsSource = GameContent.SpeedOptions(course);
        SpeedChoice.SelectedIndex = Array.IndexOf(GameContent.EventSpeeds, GameContent.SpeedFor(settings, course));
        FlightControls.Visibility = flight ? Visibility.Visible : Visibility.Collapsed;
        FlightMode.ItemsSource = new[] { race ? "Quick Race" : "Time trial", "Dogfight", GameContent.DogfightCoopName };
        FlightMode.SelectedIndex = settings.FlightDogfightCoop ? 2 : settings.FlightDogfight ? 1 : 0;
        RaceLapsChoice.ItemsSource = Enumerable.Range(1, GameContent.MaxRaceLaps).ToArray();
        RaceLapsChoice.SelectedItem = GameContent.RaceLaps(settings);
        AiDifficultyChoice.ItemsSource = Enum.GetValues<DogfightDifficulty>();
        AiDifficultyChoice.SelectedItem = GameContent.AiDifficulty(settings.DogfightAi);
        CoopWaves.ItemsSource = GameContent.CoopWaveChoices;
        CoopWaves.SelectedIndex = GameContent.CoopWaves(settings.DogfightCoopWaveLimit);
        KillLimit.Value = GameContent.KillLimit(settings.FlightKillLimit);
        FlightMode.SelectionChanged += (_, _) => RefreshMode();
        KillLimit.ValueChanged += (_, _) => RefreshMode();
        CoopWaves.SelectionChanged += (_, _) => RefreshMode();
        RaceLapsChoice.SelectionChanged += (_, _) => RefreshMode();
        RefreshMode();
        StickChoice.ItemsSource = new[] { "Left stick", "Right stick" };
        StickChoice.SelectedIndex = settings.FlightRightStick ? 1 : 0;
        InvertPitch.IsChecked = settings.InvertFlightPitch;
        if (!flight)
            ControlGuide.Text = "WASD / arrows or left stick + RT / LT. Q / E or stick forward / back to lean. LB / RB (L1 / R1) or Z / X punch left or right. A punch can wipe out a rider alongside you. Alternate lean on shore to rock the ski forward. In the air, flick forward then back to flip, side to side to roll, or back then forward to dive. Hold the final direction to keep spinning. On water, press Down then Up (or E then Q, or stick back then forward) and hold to handstand. Steer gently and release when the legs wobble. After a wipeout, swim to your ski or wait 10 seconds.";
        LocalLeaderboard.Visibility = flight ? Visibility.Collapsed : Visibility.Visible;
        void RefreshLeaderboard()
        {
            if (flight || !LocalLeaderboard.IsExpanded || SpeedChoice.SelectedItem is not SpeedOption speed) return;
            var board = WatercraftLeaderboard.Read(Watercraft(), speed.Speed);
            FastestLaps.Text = board.Fastest;
            BestTrickLaps.Text = board.BestTricks;
        }
        LocalLeaderboard.Expanded += (_, _) => RefreshLeaderboard();
        VehicleChoice.SelectionChanged += (_, _) => RefreshLeaderboard();
        SpeedChoice.SelectionChanged += (_, _) => RefreshLeaderboard();

        var reason = installed.BlockReason(RaceLaunch.DesktopEvent(settings) with { Course = course });
        LaunchEvent.IsEnabled = reason == null;
        if (reason != null) { Blocked.Text = reason; Blocked.Visibility = Visibility.Visible; }

        int generation = 0;
        async Task LoadPreview()
        {
            int current = ++generation;
            var name = flight ? GameContent.FlightPreviewName(style) : GameContent.WatercraftPreviewName(style, Watercraft());
            var image = await pictures.Load(installed.Stage, name, 440, installed.PreviewsSkipped);
            if (generation == current && IsLoaded) Preview.Source = image ?? PreviewArt.Wpf;
        }
        Preview.Source = PreviewArt.Wpf;
        Loaded += async (_, _) => { (flight ? FlightMode : SpeedChoice).Focus(); await LoadPreview(); };
        VehicleChoice.SelectionChanged += async (_, _) => await LoadPreview();
        padTimer.Tick += async (_, _) => await PollPad(pad);
        Activated += (_, _) => { lastButtons = ushort.MaxValue; padTimer.Start(); };
        Deactivated += (_, _) => padTimer.Stop();
    }

    private string Watercraft() => GameContent.WatercraftModels[Math.Max(0, VehicleChoice.SelectedIndex)];

    private void OpenCoopLeaderboard(object sender, RoutedEventArgs e) =>
        new CoopLeaderboardDialog(this, (DogfightDifficulty)AiDifficultyChoice.SelectedItem, ((SpeedOption)SpeedChoice.SelectedItem).Speed).ShowDialog();

    private void Confirm(object sender, RoutedEventArgs e)
    {
        var edits = course == GameContent.FlightTrack
            ? initial with { FlightRightStick = StickChoice.SelectedIndex == 1, InvertFlightPitch = InvertPitch.IsChecked == true,
                FlightDogfight = FlightMode.SelectedIndex == 1, FlightDogfightCoop = FlightMode.SelectedIndex == 2, FlightKillLimit = (int)KillLimit.Value,
                DogfightAi = (DogfightDifficulty)AiDifficultyChoice.SelectedItem, DogfightCoopWaveLimit = CoopWaves.SelectedIndex }
            : initial with { Watercraft = Watercraft() };
        if (RaceLapsField.Visibility == Visibility.Visible) edits = edits with { QuickRaceLaps = (int)RaceLapsChoice.SelectedItem };
        Choice = GameContent.WithSpeed(edits, course, ((SpeedOption)SpeedChoice.SelectedItem).Speed);
        DialogResult = true;
    }

    private void DragHeader(object sender, MouseButtonEventArgs e)
    {
        if (e.ButtonState == MouseButtonState.Pressed) DragMove();
    }

    private async Task PollPad(LauncherGamepad pad)
    {
        if (polling) return;
        polling = true;
        ushort? buttons;
        try { buttons = await Task.Run(() => pad.TryRead(out var down) ? (ushort?)down : null); }
        finally { polling = false; }
        if (!IsActive) return;
        padTimer.Interval = buttons.HasValue ? TimeSpan.FromMilliseconds(90) : TimeSpan.FromSeconds(3);
        if (buttons is not ushort down) { lastButtons = ushort.MaxValue; return; }
        int pressed = down & ~lastButtons;
        lastButtons = down;
        var focus = Keyboard.FocusedElement as UIElement;
        var picker = focus as ComboBox ?? (focus is ComboBoxItem item
            ? System.Windows.Controls.ItemsControl.ItemsControlFromItemContainer(item) as ComboBox : null);
        if (picker is { IsDropDownOpen: true })
        {
            if ((pressed & 3) != 0) MovePicker(picker, (pressed & 1) != 0 ? -1 : 1);
            if ((pressed & 0x3000) != 0) picker.IsDropDownOpen = false;
        }
        else if ((pressed & 0x2000) != 0) DialogResult = false;
        else if ((pressed & 0x10) != 0 && LaunchEvent.IsEnabled) Confirm(this, new RoutedEventArgs());
        else if ((pressed & 0x1000) != 0 && picker != null) picker.IsDropDownOpen = true;
        else if ((pressed & 0x1000) != 0 && focus is CheckBox check)
            ((IToggleProvider)new CheckBoxAutomationPeer(check)).Toggle();
        else if ((pressed & 0x1000) != 0 && focus is System.Windows.Controls.Primitives.ToggleButton
                 { TemplatedParent: System.Windows.Controls.Expander controls }) controls.IsExpanded = !controls.IsExpanded;
        else if ((pressed & 0x1000) != 0 && focus is Button { IsEnabled: true } button)
            ((IInvokeProvider)new ButtonAutomationPeer(button)).Invoke();
        else if ((pressed & 12) != 0 && picker != null) MovePicker(picker, (pressed & 4) != 0 ? -1 : 1);
        else if ((pressed & 12) != 0 && focus == KillLimit)
            KillLimit.Value = GameContent.KillLimit((int)KillLimit.Value + ((pressed & 4) != 0 ? -1 : 1));
        else if ((pressed & 3) != 0) (focus ?? this).MoveFocus(new TraversalRequest((pressed & 1) != 0
            ? FocusNavigationDirection.Previous : FocusNavigationDirection.Next));
    }

    private static void MovePicker(ComboBox picker, int delta) =>
        picker.SelectedIndex = Math.Clamp(picker.SelectedIndex + delta, 0, picker.Items.Count - 1);
}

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
        EventFormat.Text = $"{(race ? "Quick Race against 3 bots" : "Solo time trial")} · {(flight ? "20 rings" : "16 buoy gates")} · {RaceLaunch.StyleName(style)}";
        LaunchEvent.Content = race ? "Start race" : "Start time trial";
        VehicleChoice.ItemsSource = flight ? new[] { "Tern-7" } : new[] { "Skimmer (seated)", "Switchback (stand-up)" };
        VehicleChoice.IsEnabled = !flight;
        VehicleChoice.SelectedIndex = flight || settings.Watercraft != GameContent.Switchback ? 0 : 1;
        SpeedChoice.ItemsSource = GameContent.SpeedOptions(course);
        SpeedChoice.SelectedIndex = Array.IndexOf(GameContent.EventSpeeds, GameContent.SpeedFor(settings, course));
        FlightControls.Visibility = flight ? Visibility.Visible : Visibility.Collapsed;
        StickChoice.ItemsSource = new[] { "Left stick", "Right stick" };
        StickChoice.SelectedIndex = settings.FlightRightStick ? 1 : 0;
        InvertPitch.IsChecked = settings.InvertFlightPitch;
        ControlGuide.Text = flight
            ? "WASD / Xbox stick to fly. Up / A to accelerate, Down / LT to brake, Space / X to boost, F / RT to fire. Backspace / View to recover."
            : "WASD / arrows or left stick + RT / LT. Q / E or stick forward / back to lean. Airborne, flick forward then back to flip, side to side to roll, or back then forward to dive. Keyboard: Q then E, A / D, E then Q. Backspace / View to recover.";

        var reason = installed.BlockReason(settings with { Course = course, QuickRace = true });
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
        Loaded += async (_, _) => { SpeedChoice.Focus(); await LoadPreview(); };
        VehicleChoice.SelectionChanged += async (_, _) => await LoadPreview();
        padTimer.Tick += async (_, _) => await PollPad(pad);
        Activated += (_, _) => { lastButtons = ushort.MaxValue; padTimer.Start(); };
        Deactivated += (_, _) => padTimer.Stop();
    }

    private string Watercraft() => GameContent.WatercraftModels[Math.Max(0, VehicleChoice.SelectedIndex)];

    private void Confirm(object sender, RoutedEventArgs e)
    {
        var edits = course == GameContent.FlightTrack
            ? initial with { FlightRightStick = StickChoice.SelectedIndex == 1, InvertFlightPitch = InvertPitch.IsChecked == true }
            : initial with { Watercraft = Watercraft() };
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
        else if ((pressed & 3) != 0) (focus ?? this).MoveFocus(new TraversalRequest((pressed & 1) != 0
            ? FocusNavigationDirection.Previous : FocusNavigationDirection.Next));
    }

    private static void MovePicker(ComboBox picker, int delta) =>
        picker.SelectedIndex = Math.Clamp(picker.SelectedIndex + delta, 0, picker.Items.Count - 1);
}

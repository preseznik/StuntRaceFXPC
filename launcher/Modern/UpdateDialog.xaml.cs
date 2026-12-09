using System.ComponentModel;
using System.Windows;
using System.Windows.Input;

namespace StuntRaceFX.Launcher.Modern;

internal partial class UpdateDialog : Window
{
    private readonly UpdateDownload? download;

    internal UpdateDialog(Window owner, string message, string? action = null, UpdateDownload? download = null)
    {
        this.download = download;
        InitializeComponent();
        Owner = owner;
        Resources.MergedDictionaries.Add(owner.Resources);
        Width = Math.Min(Width, SystemParameters.WorkArea.Width);
        MaxHeight = SystemParameters.WorkArea.Height;
        Message.Text = message;
        PrimaryAction.Content = action;
        PrimaryAction.Visibility = action == null ? Visibility.Collapsed : Visibility.Visible;
        SecondaryAction.Content = action == null && download == null ? "OK" : "Cancel";
        SecondaryAction.IsDefault = action == null && download == null;
        DownloadProgress.Visibility = download == null ? Visibility.Collapsed : Visibility.Visible;
        DownloadProgress.IsIndeterminate = download != null;
        Loaded += (_, _) => (action == null ? SecondaryAction : PrimaryAction).Focus();
    }

    protected override async void OnContentRendered(EventArgs e)
    {
        base.OnContentRendered(e);
        if (download == null) return;
        await download.Run(Display);
        Close();
    }

    protected override void OnClosing(CancelEventArgs e)
    {
        base.OnClosing(e);
        if (download is not { Finished: false }) return;
        e.Cancel = true;
        download.Cancel(Display);
        SecondaryAction.IsEnabled = CloseAction.IsEnabled = false;
    }

    private void Display(UpdateStatus status)
    {
        Message.Text = status.Message;
        DownloadProgress.IsIndeterminate = status.Percent == null;
        DownloadProgress.Value = status.Percent ?? 0;
    }

    private void Confirm(object sender, RoutedEventArgs e) => DialogResult = true;
    private void Dismiss(object sender, RoutedEventArgs e)
    {
        e.Handled = true;
        Close();
    }

    private void DragHeader(object sender, MouseButtonEventArgs e)
    {
        if (e.ButtonState == MouseButtonState.Pressed) DragMove();
    }
}

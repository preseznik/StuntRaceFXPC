using System.Runtime.ExceptionServices;

namespace StuntRaceFX.Launcher;

internal sealed class UpdatePrompt
{
    internal const string Title = "Launcher updates";
    private bool checking;

    internal async Task Check(bool manual, Func<bool> available, Func<string, string?, bool> showMessage,
        Action<UpdateDownload> showDownload, Action restart)
    {
        if (checking || !available() || (!manual && !LauncherUpdate.Portable)) return;
        checking = true;
        bool installing = false;
        try
        {
            var release = await LauncherRelease.LatestAsync();
            if (!available()) return;
            if (release == null)
            {
                if (manual) showMessage($"Build {GameContent.CurrentVersion} is up to date.", null);
                return;
            }
            if (!LauncherUpdate.Portable)
            {
                if (manual) showMessage($"Build {release.Build} is available. Open the portable launcher to install it.", null);
                return;
            }
            if (LauncherUpdate.ActiveBuild(LauncherUpdate.Home) < release.Build)
            {
                var offer = $"Build {release.Build} is available from GitHub ({release.Size / 1_000_000.0:F0} MB).";
                if (!showMessage(offer, "Download and install")) return;
                installing = true;
                using var download = new UpdateDownload((progress, cancel) => release.DownloadAsync(LauncherUpdate.Home, progress, cancel));
                showDownload(download);
                if (!download.Succeeded()) return;
            }
            if (available() && showMessage($"Build {release.Build} is ready. Restart the launcher to apply it.", "Restart launcher"))
                restart();
        }
        catch (Exception e)
        {
            if ((manual || installing) && available()) showMessage(e.Message, null);
        }
        finally { checking = false; }
    }
}

internal sealed class UpdateDownload(Func<IProgress<UpdateStatus>, CancellationToken, Task> install) : IDisposable
{
    internal const string Connecting = "Connecting to GitHub…";
    private readonly CancellationTokenSource cancellation = new();
    private ExceptionDispatchInfo? failure;
    private bool cancelled;
    internal bool Finished { get; private set; }

    internal async Task Run(Action<UpdateStatus> display)
    {
        var progress = new Progress<UpdateStatus>(status =>
        {
            if (!Finished && !cancellation.IsCancellationRequested) display(status);
        });
        try { await Task.Run(() => install(progress, cancellation.Token)); }
        catch (OperationCanceledException) when (cancellation.IsCancellationRequested) { cancelled = true; }
        catch (Exception error) { failure = ExceptionDispatchInfo.Capture(error); }
        finally { Finished = true; }
    }

    internal void Cancel(Action<UpdateStatus> display)
    {
        if (Finished || cancellation.IsCancellationRequested) return;
        cancellation.Cancel();
        display(new("Cancelling…"));
    }

    internal bool Succeeded()
    {
        failure?.Throw();
        return Finished && !cancelled;
    }

    public void Dispose() => cancellation.Dispose();
}

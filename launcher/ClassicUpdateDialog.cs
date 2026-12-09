using System.ComponentModel;

namespace StuntRaceFX.Launcher;

internal sealed class ClassicUpdateDialog : Form
{
    private readonly UpdateDownload? download;
    private readonly Label message;
    private readonly ProgressBar progress;
    private readonly Button secondary;

    internal ClassicUpdateDialog(MainForm owner, LauncherDesign design, string text, string? action = null, UpdateDownload? download = null)
    {
        this.download = download;
        Text = UpdatePrompt.Title;
        Font = owner.Font;
        AutoScaleDimensions = new SizeF(96, 96);
        AutoScaleMode = AutoScaleMode.Dpi;
        AutoSizeMode = AutoSizeMode.GrowAndShrink;
        AutoSize = true;
        StartPosition = FormStartPosition.CenterParent;
        FormBorderStyle = FormBorderStyle.FixedDialog;
        MinimizeBox = MaximizeBox = ShowInTaskbar = false;
        // A top-docked table contributes its preferred height to an auto-sized form.
        // Give the dialog a client width so the label and actions have room to lay out.
        MinimumSize = SizeFromClientSize(new Size(440, 0));

        var content = LauncherDesign.Column();
        content.Padding = new Padding(18, 16, 18, 12);
        message = new Label { Text = text, AutoSize = true, MaximumSize = new Size(404, 0), Margin = new Padding(0, 0, 0, 12) };
        content.Controls.Add(message);
        progress = new ProgressBar { AccessibleName = "Launcher update progress", Dock = DockStyle.Fill,
            Height = 8, Margin = new Padding(0, 0, 0, 14), Style = ProgressBarStyle.Marquee };
        if (download != null) content.Controls.Add(progress);

        var buttons = new FlowLayoutPanel { Dock = DockStyle.Fill, FlowDirection = FlowDirection.RightToLeft,
            WrapContents = false, AutoSize = true, Margin = Padding.Empty, Tag = SurfaceRole.Card };
        if (action != null)
        {
            var primary = new Button { Text = action, AutoSize = true, Tag = SurfaceRole.Primary, DialogResult = DialogResult.OK };
            buttons.Controls.Add(primary);
            AcceptButton = primary;
        }
        bool notice = action == null && download == null;
        secondary = new Button { Text = notice ? "OK" : "Cancel", AutoSize = true, MinimumSize = new Size(86, 0) };
        buttons.Controls.Add(secondary);
        // Keep the modal open while cancellation finishes.
        secondary.Click += (_, _) => Close();
        CancelButton = secondary;
        secondary.DialogResult = DialogResult.None;
        if (notice) AcceptButton = secondary;
        content.Controls.Add(buttons);
        Controls.Add(content);
        design.Apply(this);
    }

    protected override async void OnShown(EventArgs e)
    {
        base.OnShown(e);
        if (download == null) return;
        await download.Run(Display);
        Close();
    }

    protected override void OnFormClosing(FormClosingEventArgs e)
    {
        base.OnFormClosing(e);
        if (download is not { Finished: false }) return;
        e.Cancel = true;
        download.Cancel(Display);
        secondary.Enabled = false;
    }

    private void Display(UpdateStatus status)
    {
        message.Text = status.Message;
        progress.Style = status.Percent == null ? ProgressBarStyle.Marquee : ProgressBarStyle.Blocks;
        progress.Value = status.Percent ?? 0;
    }
}

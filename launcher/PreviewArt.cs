using System.Windows.Media.Imaging;

namespace StuntRaceFX.Launcher;

internal static class PreviewArt
{
    private static readonly Lazy<Bitmap> winForms = new(() =>
    {
        using var stream = Open();
        using var image = Image.FromStream(stream);
        return new Bitmap(image);
    });

    private static readonly Lazy<BitmapImage> wpf = new(() =>
    {
        using var stream = Open();
        var image = new BitmapImage();
        image.BeginInit();
        image.CacheOption = BitmapCacheOption.OnLoad;
        image.StreamSource = stream;
        image.EndInit();
        image.Freeze();
        return image;
    });

    internal static Bitmap WinForms => winForms.Value;
    internal static BitmapImage Wpf => wpf.Value;

    private static Stream Open() => typeof(PreviewArt).Assembly.GetManifestResourceStream("SkippedCoursePreview.png")
        ?? throw new InvalidOperationException("The course preview placeholder is missing.");
}

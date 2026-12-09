namespace StuntRaceFX.Launcher;

internal sealed class ContentComboBox : ComboBox
{
    [System.ComponentModel.DefaultValue(false)]
    internal bool VehicleSections { get; init; }
    internal ContentComboBox()
    {
        DropDownStyle = ComboBoxStyle.DropDownList;
        DrawMode = DrawMode.OwnerDrawVariable;
    }

    private string Section(int index)
    {
        if (Items[index] is GameCourse course) return course.ContentSection;
        var id = GameContent.VehicleId(GetItemText(Items[index]) ?? "");
        return VehicleSections ? GameContent.VehicleSection(id) : GameContent.CustomCars.Contains(id)
            ? GameContent.CustomSection : GameContent.OfficialSection;
    }

    private bool StartsSection(int index) => index == 0 || Section(index) != Section(index - 1);
    private int HeadingHeight => Font.Height + LogicalToDeviceUnits(6);

    protected override void OnMeasureItem(MeasureItemEventArgs e)
    {
        base.OnMeasureItem(e);
        e.ItemHeight = Font.Height + LogicalToDeviceUnits(4);
        if (e.Index >= 0 && e.Index < Items.Count && StartsSection(e.Index)) e.ItemHeight += HeadingHeight;
    }

    protected override void OnDrawItem(DrawItemEventArgs e)
    {
        if (e.Index < 0 || e.Index >= Items.Count) { e.DrawBackground(); return; }
        var bounds = e.Bounds;
        if (!e.State.HasFlag(DrawItemState.ComboBoxEdit) && StartsSection(e.Index))
        {
            var rule = new Rectangle(bounds.X, bounds.Y, bounds.Width, HeadingHeight);
            using var background = new SolidBrush(BackColor);
            using var line = new Pen(ForeColor);
            using var heading = new Font(Font, FontStyle.Bold);
            e.Graphics.FillRectangle(background, rule);
            TextRenderer.DrawText(e.Graphics, Section(e.Index), heading, rule, ForeColor,
                TextFormatFlags.VerticalCenter | TextFormatFlags.SingleLine);
            e.Graphics.DrawLine(line, rule.Left, rule.Bottom - 1, rule.Right, rule.Bottom - 1);
            bounds.Y += HeadingHeight;
            bounds.Height -= HeadingHeight;
        }

        var choice = new DrawItemEventArgs(e.Graphics, e.Font, bounds, e.Index, e.State, ForeColor, BackColor);
        choice.DrawBackground();
        TextRenderer.DrawText(e.Graphics, GetItemText(Items[e.Index]), Font, bounds, choice.ForeColor,
            TextFormatFlags.VerticalCenter | TextFormatFlags.SingleLine | TextFormatFlags.EndEllipsis);
        choice.DrawFocusRectangle();
    }
}

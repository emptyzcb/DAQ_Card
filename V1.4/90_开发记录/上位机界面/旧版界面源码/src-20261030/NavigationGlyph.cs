using System.Drawing.Drawing2D;
using System.ComponentModel;

namespace IndustrialFieldDataAcquisitionTerminal;

internal enum NavigationGlyphKind
{
    Monitor,
    Rs485,
    Logic,
    Trends,
    Serial,
    Test,
    Devices,
    Can,
    Tools
}

internal sealed class NavigationGlyph : Control
{
    private readonly NavigationGlyphKind kind;
    private bool active;

    public NavigationGlyph(NavigationGlyphKind kind)
    {
        this.kind = kind;
        SetStyle(ControlStyles.AllPaintingInWmPaint | ControlStyles.OptimizedDoubleBuffer |
                 ControlStyles.UserPaint, true);
        BackColor = UiPalette.Sidebar;
    }

    [DesignerSerializationVisibility(DesignerSerializationVisibility.Hidden)]
    public bool Active
    {
        get => active;
        set
        {
            active = value;
            BackColor = value ? UiPalette.BlueSoft : UiPalette.Sidebar;
            Invalidate();
        }
    }

    protected override void OnPaint(PaintEventArgs e)
    {
        base.OnPaint(e);
        e.Graphics.SmoothingMode = SmoothingMode.AntiAlias;
        var size = Math.Min(26f * DeviceDpi / 96f, Math.Min(Width - 6f, Height - 6f));
        var y = Math.Min(Height - size - 3f, (Height - size) / 2f + 4f * DeviceDpi / 96f);
        e.Graphics.TranslateTransform((Width - size) / 2f, y);
        e.Graphics.ScaleTransform(size / 20f, size / 20f);
        using var pen = new Pen(active ? UiPalette.Blue : UiPalette.Ink, 1.55f)
        {
            StartCap = LineCap.Round,
            EndCap = LineCap.Round,
            LineJoin = LineJoin.Round
        };
        switch (kind)
        {
            case NavigationGlyphKind.Monitor:
                e.Graphics.DrawRectangle(pen, 1, 2, 18, 14);
                e.Graphics.DrawLines(pen, new[] { new Point(3, 11), new Point(7, 11),
                    new Point(9, 6), new Point(12, 13), new Point(14, 9), new Point(17, 9) });
                e.Graphics.DrawLine(pen, 7, 19, 13, 19);
                break;
            case NavigationGlyphKind.Rs485:
                e.Graphics.DrawRectangle(pen, 2, 2, 6, 6);
                e.Graphics.DrawRectangle(pen, 12, 12, 6, 6);
                e.Graphics.DrawLine(pen, 8, 5, 15, 5);
                e.Graphics.DrawLine(pen, 15, 5, 15, 12);
                e.Graphics.DrawLine(pen, 2, 15, 12, 15);
                e.Graphics.DrawLine(pen, 5, 8, 5, 15);
                break;
            case NavigationGlyphKind.Logic:
                e.Graphics.DrawLines(pen, new[] { new Point(7, 3), new Point(2, 10), new Point(7, 17) });
                e.Graphics.DrawLines(pen, new[] { new Point(13, 3), new Point(18, 10), new Point(13, 17) });
                e.Graphics.DrawLine(pen, 11, 2, 9, 18);
                break;
            case NavigationGlyphKind.Trends:
                e.Graphics.DrawLine(pen, 2, 17, 18, 17);
                e.Graphics.DrawLine(pen, 2, 17, 2, 3);
                e.Graphics.DrawLines(pen, new[] { new Point(4, 13), new Point(8, 9),
                    new Point(11, 12), new Point(16, 4), new Point(18, 6) });
                break;
            case NavigationGlyphKind.Serial:
                e.Graphics.DrawRectangle(pen, 2, 5, 16, 10);
                e.Graphics.DrawLine(pen, 5, 8, 15, 8);
                e.Graphics.DrawLine(pen, 5, 12, 15, 12);
                using (var dot = new SolidBrush(pen.Color))
                {
                    e.Graphics.FillEllipse(dot, 5, 8, 2, 2);
                    e.Graphics.FillEllipse(dot, 13, 12, 2, 2);
                }
                break;
            case NavigationGlyphKind.Test:
                e.Graphics.DrawEllipse(pen, 2, 2, 16, 16);
                e.Graphics.DrawLines(pen, new[] { new Point(4, 11), new Point(8, 11),
                    new Point(10, 6), new Point(12, 14), new Point(15, 9), new Point(17, 9) });
                break;
            case NavigationGlyphKind.Tools:
                e.Graphics.DrawEllipse(pen, 3, 3, 6, 6);
                e.Graphics.DrawLine(pen, 8, 8, 17, 17);
                e.Graphics.DrawEllipse(pen, 15, 15, 3, 3);
                break;
            case NavigationGlyphKind.Can:
                e.Graphics.DrawRectangle(pen, 4, 4, 12, 12);
                e.Graphics.DrawLine(pen, 1, 7, 4, 7); e.Graphics.DrawLine(pen, 1, 13, 4, 13);
                e.Graphics.DrawLine(pen, 16, 7, 19, 7); e.Graphics.DrawLine(pen, 16, 13, 19, 13);
                e.Graphics.DrawLine(pen, 7, 7, 13, 7); e.Graphics.DrawLine(pen, 7, 10, 13, 10);
                e.Graphics.DrawLine(pen, 7, 13, 13, 13);
                break;
            case NavigationGlyphKind.Devices:
                e.Graphics.DrawRectangle(pen, 2, 3, 16, 6);
                e.Graphics.DrawRectangle(pen, 2, 12, 16, 6);
                e.Graphics.DrawLine(pen, 5, 6, 6, 6);
                e.Graphics.DrawLine(pen, 5, 15, 6, 15);
                e.Graphics.DrawLine(pen, 10, 6, 15, 6);
                e.Graphics.DrawLine(pen, 10, 15, 15, 15);
                break;
        }
    }
}

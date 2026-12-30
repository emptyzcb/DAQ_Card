using System.Drawing.Drawing2D;
using System.Runtime.CompilerServices;

namespace IndustrialFieldDataAcquisitionTerminal;

// Shared WinForms design tokens and control styling. Business state remains in each page.
internal static class UiPalette
{
    public static readonly Color Canvas = Color.FromArgb(246, 247, 249);
    public static readonly Color Surface = Color.White;
    public static readonly Color Sidebar = Color.FromArgb(249, 250, 252);
    public static readonly Color SurfaceMuted = Color.FromArgb(248, 249, 251);
    public static readonly Color RowHover = Color.FromArgb(246, 248, 252);
    public static readonly Color Border = Color.FromArgb(226, 230, 236);
    public static readonly Color Ink = Color.FromArgb(36, 42, 53);
    public static readonly Color Muted = Color.FromArgb(103, 113, 128);
    public static readonly Color Blue = Color.FromArgb(65, 105, 194);
    public static readonly Color BlueSoft = Color.FromArgb(235, 240, 251);
    public static readonly Color Green = Color.FromArgb(37, 126, 91);
    public static readonly Color Red = Color.FromArgb(181, 73, 73);
    public static readonly Color Warning = Color.FromArgb(151, 107, 43);
    public static readonly Color CodeBackground = Color.FromArgb(250, 251, 253);
    public static readonly Color CodeReadOnlyBackground = Color.FromArgb(247, 249, 251);
    public static readonly Color CodeChrome = Color.FromArgb(242, 245, 249);
    public static readonly Color CodeText = Color.FromArgb(39, 49, 65);
    public static readonly Color CodeMuted = Color.FromArgb(107, 125, 145);
    public static readonly Color CodeKeyword = Color.FromArgb(46, 93, 167);
    public static readonly Color CodeType = Color.FromArgb(0, 118, 126);
    public static readonly Color CodeIo = Color.FromArgb(5, 105, 159);
    public static readonly Color CodeComment = Color.FromArgb(84, 120, 81);
    public static readonly Color CodeString = Color.FromArgb(168, 72, 51);
    public static readonly Color CodeDirective = Color.FromArgb(130, 74, 154);
    public static readonly Color CodeNumber = Color.FromArgb(143, 65, 131);
    public static readonly Color CodeFunction = Color.FromArgb(122, 87, 31);
    public static readonly Color LogText = Color.FromArgb(76, 88, 104);
    public static readonly Color LogTx = Color.FromArgb(35, 119, 92);
    public static readonly Color LogRx = Color.FromArgb(54, 96, 166);
    public static readonly Color LogError = Color.FromArgb(181, 73, 73);
    public static readonly Font BodyFont = new("Microsoft YaHei UI", 9F);
    public static readonly Font SectionFont = new("Microsoft YaHei UI", 11F, FontStyle.Bold);
    public static readonly Font PageTitleFont = new("Microsoft YaHei UI", 14F, FontStyle.Bold);
    public static readonly Font NavigationFont = new("Microsoft YaHei UI", 10F);
    public static readonly Font NavigationActiveFont = new("Microsoft YaHei UI", 10F, FontStyle.Bold);
    public static readonly Font NavigationCompactFont = new("Microsoft YaHei UI", 9F);
    public static readonly Font NavigationCompactActiveFont = new("Microsoft YaHei UI", 9F, FontStyle.Bold);
    public const int ButtonCornerRadius = 7;
    public const int GridRowHeight = 40;
    public const int GridHeaderHeight = 40;
    private static readonly ConditionalWeakTable<Control, object> RoundedControls = new();
    private static readonly ConditionalWeakTable<Button, ButtonState> ButtonStates = new();
    private sealed class ButtonState { public Color Back; public Color Fore; public bool Muted; }
    private static readonly ConditionalWeakTable<DataGridView, object> StyledGrids = new();

    public static void StyleButton(Button button, bool primary = false)
    {
        button.UseVisualStyleBackColor = false;
        button.FlatStyle = FlatStyle.Flat;
        button.FlatAppearance.BorderSize = primary ? 0 : 1;
        button.FlatAppearance.BorderColor = Border;
        button.FlatAppearance.MouseOverBackColor = primary ? Color.FromArgb(53, 91, 178) : BlueSoft;
        button.FlatAppearance.MouseDownBackColor = primary ? Color.FromArgb(47, 80, 157) : Color.FromArgb(224, 232, 247);
        button.BackColor = primary ? Blue : Surface;
        button.ForeColor = primary ? Color.White : Ink;
        button.Cursor = Cursors.Hand;
        if (!ButtonStates.TryGetValue(button, out var state))
        {
            state = new ButtonState();
            ButtonStates.Add(button, state);
            button.EnabledChanged += (_, _) => UpdateButtonEnabledState(button, state);
        }
        // StyleButton may be called again while disabled; remember the new intended style.
        state.Muted = false;
        UpdateButtonEnabledState(button, state);
        RoundControl(button, ButtonCornerRadius);
    }

    private static void UpdateButtonEnabledState(Button button, ButtonState state)
    {
        var disabledBack = Color.FromArgb(240, 242, 246);
        var disabledFore = Color.FromArgb(145, 154, 166);
        if (!button.Enabled && !state.Muted)
        {
            state.Back = button.BackColor;
            state.Fore = button.ForeColor;
            state.Muted = true;
            button.BackColor = disabledBack;
            button.ForeColor = disabledFore;
        }
        else if (button.Enabled && state.Muted)
        {
            if (button.BackColor == disabledBack) button.BackColor = state.Back;
            if (button.ForeColor == disabledFore) button.ForeColor = state.Fore;
            state.Muted = false;
        }
    }

    public static void RoundControl(Control control, int radius)
    {
        if (RoundedControls.TryGetValue(control, out _)) return;
        RoundedControls.Add(control, new object());
        void UpdateRegion()
        {
            if (control.IsDisposed || control.Width < 18 || control.Height < 18) return;
            using var path = RoundedPath(new Rectangle(0, 0, control.Width, control.Height), radius);
            var previous = control.Region;
            control.Region = new Region(path);
            previous?.Dispose();
        }
        control.SizeChanged += (_, _) => UpdateRegion();
        UpdateRegion();
    }

    public static GraphicsPath RoundedPath(Rectangle bounds, int radius)
    {
        var result = new GraphicsPath();
        var diameter = Math.Max(2, Math.Min(radius * 2, Math.Min(bounds.Width, bounds.Height)));
        result.AddArc(bounds.Left, bounds.Top, diameter, diameter, 180, 90);
        result.AddArc(bounds.Right - diameter, bounds.Top, diameter, diameter, 270, 90);
        result.AddArc(bounds.Right - diameter, bounds.Bottom - diameter, diameter, diameter, 0, 90);
        result.AddArc(bounds.Left, bounds.Bottom - diameter, diameter, diameter, 90, 90);
        result.CloseFigure();
        return result;
    }

    public static void ApplyWorkbenchTheme(Control root)
    {
        foreach (Control control in root.Controls)
        {
            if (control is Button button && button.FlatStyle == FlatStyle.Flat) RoundControl(button, ButtonCornerRadius);
            if (control is ComboBox combo) combo.FlatStyle = FlatStyle.Flat;
            if (control is TextBox text && !text.Multiline && text.BorderStyle != BorderStyle.None)
                text.BorderStyle = BorderStyle.FixedSingle;
            if (control is NumericUpDown number && number.BorderStyle != BorderStyle.None)
                number.BorderStyle = BorderStyle.FixedSingle;
            if (control is DataGridView grid) ApplyGrid(grid);
            if (control is ToolStrip strip)
            {
                strip.Renderer = new ToolStripProfessionalRenderer(new WorkbenchColorTable()) { RoundedEdges = false };
                strip.ForeColor = Ink;
            }
            ApplyWorkbenchTheme(control);
        }
    }

    private static void ApplyGrid(DataGridView grid)
    {
        if (StyledGrids.TryGetValue(grid, out _)) return;
        StyledGrids.Add(grid, new object());
        grid.BackgroundColor = Surface;
        grid.BorderStyle = BorderStyle.None;
        grid.EnableHeadersVisualStyles = false;
        grid.ColumnHeadersBorderStyle = DataGridViewHeaderBorderStyle.None;
        grid.ColumnHeadersHeightSizeMode = DataGridViewColumnHeadersHeightSizeMode.DisableResizing;
        grid.ColumnHeadersHeight = GridHeaderHeight;
        grid.RowTemplate.Height = GridRowHeight;
        if (!grid.VirtualMode && grid.AutoSizeRowsMode == DataGridViewAutoSizeRowsMode.None && grid.Rows.Count < 500)
            foreach (DataGridViewRow row in grid.Rows) row.Height = GridRowHeight;
        grid.GridColor = Color.FromArgb(237, 239, 243);
        grid.CellBorderStyle = DataGridViewCellBorderStyle.SingleHorizontal;
        grid.ColumnHeadersDefaultCellStyle.BackColor = SurfaceMuted;
        grid.ColumnHeadersDefaultCellStyle.ForeColor = Muted;
        grid.ColumnHeadersDefaultCellStyle.SelectionBackColor = SurfaceMuted;
        grid.ColumnHeadersDefaultCellStyle.SelectionForeColor = Muted;
        grid.ColumnHeadersDefaultCellStyle.Padding = new Padding(8, 0, 4, 0);
        grid.ColumnHeadersDefaultCellStyle.Font = new Font(BodyFont, FontStyle.Bold);
        grid.DefaultCellStyle.BackColor = Surface;
        grid.DefaultCellStyle.ForeColor = Ink;
        grid.DefaultCellStyle.SelectionBackColor = BlueSoft;
        grid.DefaultCellStyle.SelectionForeColor = Ink;
        grid.AlternatingRowsDefaultCellStyle.BackColor = Surface;
        grid.AlternatingRowsDefaultCellStyle.ForeColor = Ink;
        grid.AlternatingRowsDefaultCellStyle.SelectionBackColor = BlueSoft;
        grid.AlternatingRowsDefaultCellStyle.SelectionForeColor = Ink;
        // Repaint only the rows under the pointer; keep selection and cell editing intact.
        var hoverRow = -1;
        grid.CellMouseEnter += (_, e) =>
        {
            if (e.RowIndex == hoverRow) return;
            var old = hoverRow; hoverRow = e.RowIndex;
            if (old >= 0 && old < grid.RowCount) grid.InvalidateRow(old);
            if (hoverRow >= 0 && hoverRow < grid.RowCount) grid.InvalidateRow(hoverRow);
        };
        grid.MouseLeave += (_, _) =>
        {
            var old = hoverRow; hoverRow = -1;
            if (old >= 0 && old < grid.RowCount) grid.InvalidateRow(old);
        };
        grid.RowPrePaint += (_, e) =>
        {
            if (e.RowIndex == hoverRow && (e.State & DataGridViewElementStates.Selected) == 0 && e.InheritedRowStyle is not null)
                e.InheritedRowStyle.BackColor = RowHover;
        };
        if (grid.Columns.Contains("state")) grid.CellPainting += PaintStatusCell;
    }

    private static void PaintStatusCell(object? sender, DataGridViewCellPaintingEventArgs e)
    {
        if (sender is not DataGridView grid || e.Graphics is not { } graphics || e.RowIndex < 0 || e.ColumnIndex < 0 ||
            grid.Columns[e.ColumnIndex].Name != "state" || e.FormattedValue is not string text || string.IsNullOrWhiteSpace(text)) return;
        var success = text.StartsWith("正常", StringComparison.Ordinal);
        var error = text.Contains("异常", StringComparison.Ordinal) || text.Contains("失败", StringComparison.Ordinal);
        var warning = text.Contains("等待", StringComparison.Ordinal);
        var foreground = success ? Green : error ? Red : warning ? Warning : Muted;
        var background = success ? Color.FromArgb(234, 247, 240) : error ? Color.FromArgb(252, 237, 236) :
            warning ? Color.FromArgb(251, 246, 233) : Color.FromArgb(242, 244, 247);
        e.Paint(e.ClipBounds, DataGridViewPaintParts.All & ~DataGridViewPaintParts.ContentForeground);
        var font = e.CellStyle?.Font ?? BodyFont;
        var width = Math.Min(e.CellBounds.Width - 12, TextRenderer.MeasureText(text, font).Width + 12);
        var height = Math.Min(24, e.CellBounds.Height - 6);
        if (width > 12 && height > 6)
        {
            var rect = new Rectangle(e.CellBounds.Left + 6, e.CellBounds.Top + (e.CellBounds.Height - height) / 2, width, height);
            using var path = RoundedPath(rect, 6);
            using var fill = new SolidBrush(background);
            var smoothing = graphics.SmoothingMode; graphics.SmoothingMode = SmoothingMode.AntiAlias;
            graphics.FillPath(fill, path); graphics.SmoothingMode = smoothing;
            TextRenderer.DrawText(graphics, text, font, rect, foreground,
                TextFormatFlags.HorizontalCenter | TextFormatFlags.VerticalCenter | TextFormatFlags.SingleLine | TextFormatFlags.EndEllipsis);
        }
        e.Handled = true;
    }

    private sealed class WorkbenchColorTable : ProfessionalColorTable
    {
        public override Color ToolStripGradientBegin => Surface;
        public override Color ToolStripGradientMiddle => Surface;
        public override Color ToolStripGradientEnd => Surface;
        public override Color MenuItemSelected => BlueSoft;
        public override Color MenuItemBorder => Border;
        public override Color MenuBorder => Border;
        public override Color MenuStripGradientBegin => Surface;
        public override Color MenuStripGradientEnd => Surface;
        public override Color ButtonSelectedHighlight => BlueSoft;
        public override Color ButtonSelectedHighlightBorder => BlueSoft;
        public override Color SeparatorDark => Border;
        public override Color SeparatorLight => Surface;
        public override Color ImageMarginGradientBegin => Surface;
        public override Color ImageMarginGradientMiddle => Surface;
        public override Color ImageMarginGradientEnd => Surface;
    }
}

namespace IndustrialFieldDataAcquisitionTerminal;

internal sealed partial class MainForm
{
    private void ShowCellularDialog()
    {
        using var dialog = new Form
        {
            Text = "4G 状态与设置 · EG800Z-CN", StartPosition = FormStartPosition.CenterParent,
            ClientSize = new Size(696, 490), MinimumSize = new Size(580, 440),
            Font = Font, BackColor = UiPalette.Surface, MaximizeBox = false, MinimizeBox = false
        };
        using var timer = new System.Windows.Forms.Timer { Interval = 3000 };
        using var heading = new Font(dialog.Font.FontFamily, 12F, FontStyle.Bold);
        var scroll = new Panel { AutoScroll = true, Dock = DockStyle.Fill };
        var grid = new TableLayoutPanel
        {
            Dock = DockStyle.Top, AutoSize = true, ColumnCount = 4, RowCount = 11,
            Padding = new Padding(20, 16, 20, 16), MinimumSize = new Size(610,0)
        };
        foreach (var pc in new[] { 17F, 32F, 17F, 34F }) grid.ColumnStyles.Add(new ColumnStyle(SizeType.Percent, pc));
        dialog.Controls.Add(scroll);
        scroll.Controls.Add(grid);
        Label Add(string text, int row, int col, int span = 1, bool title = false)
        {
            var l = new Label { Text = text, AutoSize = true, Dock = DockStyle.Fill,
                Font = title ? heading : dialog.Font, ForeColor = title || col % 2 == 1 ? UiPalette.Ink : UiPalette.Muted,
                Margin = new Padding(4, title ? 12 : 7, 4, 7), TextAlign = ContentAlignment.MiddleLeft };
            grid.Controls.Add(l, col, row); grid.SetColumnSpan(l, span);
            return l;
        }
        var stage = Add("4G 模块", 0, 0, 4, true);
        Add("SIM 卡", 1, 0); var sim = Add("—", 1, 1);
        Add("信号强度", 1, 2); var signal = Add("—", 1, 3);
        Add("网络注册", 2, 0); var network = Add("—", 2, 1);
        Add("数据网络", 2, 2); var data = Add("—", 2, 3);
        Add("服务器", 3, 0); var server = Add("—", 3, 1, 3);
        Add("诊断", 4, 0); var diagnostic = Add("—", 4, 1, 3);
        var counts = Add("正在读取板卡…", 5, 0, 4);
        Add("上传设置", 6, 0, 4, true);
        var editor = new FlowLayoutPanel { Dock = DockStyle.Fill, AutoSize = true, Enabled = false, WrapContents = true };
        grid.Controls.Add(editor, 0, 7); grid.SetColumnSpan(editor, 4);
        var mode = new ComboBox { DropDownStyle = ComboBoxStyle.DropDownList, Width = 122 };
        mode.Items.AddRange(new object[] { "仅监测", "TCP", "MQTT" });
        var port = new NumericUpDown { Minimum = 1, Maximum = 65535, Width = 88 };
        var interval = new NumericUpDown { Minimum = 1, Maximum = 3600, Width = 85 };
        void Field(string caption, Control input)
        {
            editor.Controls.Add(new Label { Text = caption, AutoSize = true, ForeColor = UiPalette.InkSecondary,
                Margin = new Padding(4, 7, 4, 2) });
            editor.Controls.Add(input);
        }
        Field("协议", mode); Field("端口", port); Field("上传周期（秒）", interval);
        var tip = Add("当前版本未设置服务器地址。保存后可掉电保留，但不会向外上传。", 8, 0, 4);
        var message = Add("每 3 秒自动刷新，刷新不覆盖正在编辑的设置。", 9, 0, 4);
        var actions = new FlowLayoutPanel { AutoSize = true, Dock = DockStyle.Fill, Padding = new Padding(0, 6, 0, 0) };
        grid.Controls.Add(actions, 0, 10); grid.SetColumnSpan(actions, 4);
        var save = new Button { Text = "保存到板卡", AutoSize = true, Enabled = false };
        var read = new Button { Text = "重新读取设置", AutoSize = true };
        var close = new Button { Text = "关闭", AutoSize = true, DialogResult = DialogResult.Cancel };
        UiPalette.StyleButton(save, true); UiPalette.StyleButton(read); UiPalette.StyleButton(close);
        actions.Controls.AddRange(new Control[] { save, read, close }); dialog.CancelButton = close;

        bool busy = false, loaded = false, saving = false;
        int epoch = Volatile.Read(ref connectionEpoch);
        async Task Exchange(bool overwrite, bool commit = false)
        {
            if (busy || dialog.IsDisposed) return;
            var change = commit ? new CellularSettings((ushort)mode.SelectedIndex,
                (ushort)port.Value, (ushort)interval.Value) : (CellularSettings?)null;
            busy = true; saving = commit;
            save.Enabled = read.Enabled = false;
            if (commit) { editor.Enabled = false; message.Text = "正在保存并回读配置…"; }
            try
            {
                if (!client.IsOpen) throw new InvalidOperationException("请先连接板卡，再打开 4G 设置。");
                if (epoch != Volatile.Read(ref connectionEpoch))
                    throw new InvalidOperationException("连接已切换，请关闭并重新打开 4G 设置。");
                await pollGate.WaitAsync();
                CellularReport r;
                try
                {
                    if (dialog.IsDisposed || !dialog.Visible) return;
                    r = await Task.Run(() =>
                    {
                        if (epoch != Volatile.Read(ref connectionEpoch) || !client.IsOpen)
                            throw new InvalidOperationException("连接已变化，请重新打开 4G 设置。");
                        return CellularProtocol.Exchange(client, change);
                    });
                }
                finally { pollGate.Release(); }
                if (dialog.IsDisposed || !dialog.Visible) return;
                stage.Text = "4G 模块 · " + r.Stage;
                stage.ForeColor = r.Has(8) ? UiPalette.Green : UiPalette.Ink;
                sim.Text = r.Sim; signal.Text = r.Signal; network.Text = r.Network;
                data.Text = r.Has(8) ? "已激活" : "未激活";
                server.Text = r.Server; counts.Text = r.Counts; diagnostic.Text = r.Diagnostic;
                tip.Text = r.Has(32) ? "TCP 和 MQTT 使用明文传输，请在可信网络使用。" :
                    "服务器地址留空。可预先保存设置，板卡暂不外发数据。";
                if (overwrite || !loaded)
                {
                    mode.SelectedIndex = r.Settings.Mode; port.Value = r.Settings.Port; interval.Value = r.Settings.Interval;
                    message.Text = commit ? "已保存并回读确认，掉电保留。" :
                        (r.Has(64) ? "已读取板卡保存的配置。" : "当前使用出厂默认值。") + " 每 3 秒刷新状态。";
                    message.ForeColor = commit ? UiPalette.Green : UiPalette.Muted;
                }
                loaded = true;
                timer.Start();
            }
            catch (Exception ex)
            {
                if (dialog.IsDisposed) return;
                timer.Stop(); loaded = false;
                stage.Text = "4G 状态不可用"; stage.ForeColor = UiPalette.Red;
                sim.Text = signal.Text = network.Text = data.Text = server.Text = diagnostic.Text = counts.Text = "—";
                message.Text = (commit ? "保存结果待核对，请重新读取。 " : "需 V2.0.1 及以上固件。 ") + ex.Message;
                message.ForeColor = UiPalette.Red;
            }
            finally
            {
                busy = saving = false;
                if (!dialog.IsDisposed) { editor.Enabled = save.Enabled = loaded; read.Enabled = true; }
            }
        }
        timer.Tick += async (_, _) => await Exchange(false);
        save.Click += async (_, _) => await Exchange(true, true);
        read.Click += async (_, _) => await Exchange(true);
        dialog.Shown += async (_, _) => await Exchange(true);
        dialog.FormClosing += (_, e) => { if (saving) e.Cancel = true; else timer.Stop(); };
        dialog.ShowDialog(this);
    }
}

using System.Globalization;
using System.Text.Json;

namespace IndustrialFieldDataAcquisitionTerminal;

internal sealed partial class MainForm
{
    private Dictionary<Guid, List<EngineeringChannel>>? workbenchEngineering;
    private List<EngineeringChannel> currentEngineering = new();
    private List<Rs485SensorConfig>? verifiedEngineeringRs485;

    private List<EngineeringChannel> ReadEngineeringForDevice(Guid id)
    {
        if (workbenchSensors is not null)
            return workbenchEngineering?.GetValueOrDefault(id)?.ToList() ?? new();
        var path = Path.Combine(Path.GetDirectoryName(DeviceSensorConfigurationPath(id))!, "engineering.json");
        if (!File.Exists(path)) return new();
        var items = JsonSerializer.Deserialize<List<EngineeringChannel>>(File.ReadAllText(path))
            ?? throw new InvalidDataException("工程量配置文件无效，请检查原文件。");
        EngineeringChannel.Validate(items);
        return items;
    }

    private void SaveEngineeringForDevice(Guid id, List<EngineeringChannel> items)
    {
        EngineeringChannel.Validate(items);
        if (workbenchSensors is not null)
        {
            workbenchEngineering ??= new();
            workbenchEngineering[id] = items.ToList();
            MarkWorkbenchDirty();
            return;
        }
        var path = Path.Combine(Path.GetDirectoryName(DeviceSensorConfigurationPath(id))!, "engineering.json");
        Directory.CreateDirectory(Path.GetDirectoryName(path)!);
        var temp = path + "." + Guid.NewGuid().ToString("N") + ".tmp";
        try
        {
            File.WriteAllText(temp, JsonSerializer.Serialize(items, new JsonSerializerOptions { WriteIndented = true }));
            File.Move(temp, path, overwrite: true);
        }
        finally { if (File.Exists(temp)) File.Delete(temp); }
    }

    private void ClearEngineeringContext()
    {
        verifiedEngineeringRs485 = null;
        latestSnapshotForDisplay = null;
        latestRs485ForDisplay = null;
        pendingSnapshotDisplay = null;
        currentEngineering = new();
        trendRecorder.SetEngineeringChannels(new Dictionary<string, EngineeringChannel>());
    }

    private Dictionary<string, EngineeringChannel> EffectiveEngineeringChannels()
    {
        var result = currentEngineering.Where(item => item.Source.StartsWith("AD:", StringComparison.Ordinal))
            .ToDictionary(item => item.Source, StringComparer.Ordinal);
        if (verifiedEngineeringRs485 is null) return result;
        IReadOnlyList<Rs485SensorConfig> current;
        try { current = ReadRs485ConfigurationFromGrid(); }
        catch (Exception ex) when (ex is ArgumentException or InvalidOperationException or FormatException or OverflowException) { return result; }
        foreach (var item in currentEngineering.Where(item => item.Source.StartsWith("RS:", StringComparison.Ordinal)))
        {
            var parts = item.Source.Split(':');
            if (parts.Length != 6 || !int.TryParse(parts[1], out var index) || index >= current.Count || index >= verifiedEngineeringRs485.Count ||
                !int.TryParse(parts[5], out var offset)) continue;
            var sensor = current[index]; var verified = verifiedEngineeringRs485[index];
            if (!sensor.Enabled || !verified.Enabled || sensor.SlaveAddress != verified.SlaveAddress ||
                sensor.Function != verified.Function || sensor.StartRegister != verified.StartRegister || sensor.Quantity != verified.Quantity ||
                offset < 0 || offset >= sensor.Quantity || item.Source != EngineeringChannel.RsSource(index, sensor.SlaveAddress, sensor.Function, sensor.StartRegister, offset)) continue;
            result[$"RS:{index}:{sensor.SlaveAddress}:{sensor.Function:X2}:{offset}"] = item;
        }
        return result;
    }

    private static string FormatRs485Engineering(IReadOnlyDictionary<string, EngineeringChannel> effective, int index, Rs485SensorTelemetry item, int offset, ushort value)
    {
        var source = $"RS:{index}:{item.SlaveAddress}:{item.Function:X2}:{offset}";
        return effective.TryGetValue(source, out var config)
            ? $"{config.Name}: {(double.IsFinite(config.Convert(value)) ? EngineeringChannel.Format(config.Convert(value)) : "计算无效")} {config.Unit} (原始 {value})"
            : $"{value} [0x{value:X4}]";
    }

    private void EditEngineeringChannels(int? sensorIndex = null)
    {
        if (selectedDeviceId is not Guid id) { SetStatus("请先进入设备，再配置工程量。"); return; }
        try
        {
            if (!rs485Grid.EndEdit()) throw new InvalidOperationException("请先完成 RS485 表格编辑。");
            var sensors = ReadRs485ConfigurationFromGrid();
            using var dialog = new EngineeringDialog(currentEngineering, sensors, sensorIndex);
            if (dialog.ShowDialog(this) != DialogResult.OK || dialog.Result is null) return;
            var updated = dialog.Result;
            if (updated.SequenceEqual(currentEngineering)) return;
            // A new recording keeps each curve and CSV segment tied to one conversion definition.
            SaveEngineeringForDevice(id, updated);
            currentEngineering = updated;
            trendRecorder.StartNewSession();
            trendRecordingFailed = trendPaused = false;
            frozenTrendPoints = null; frozenTrendChannels = null;
            trendPauseButton.Text = "暂停查看";
            trendExportButton.Enabled = false;
            ResetTrendView();
            RefreshTrendChannels();
            UpdateTrendStatus();
            SetStatus("工程量已保存，已开始新的趋势记录。RS485 换算需读取板卡已保存的配置或下载采集表。");
        }
        catch (Exception ex) { MessageBox.Show(this, ex.Message, "工程量配置", MessageBoxButtons.OK, MessageBoxIcon.Error); }
    }
}

internal sealed class EngineeringDialog : Form
{
    private readonly DataGridView grid = new();
    private readonly List<EngineeringChannel> preservedChannels;
    public List<EngineeringChannel>? Result { get; private set; }
    public EngineeringDialog(IReadOnlyList<EngineeringChannel> existing, IReadOnlyList<Rs485SensorConfig> sensors, int? sensorIndex = null)
    {
        if (sensorIndex is int selected && (selected < 0 || selected >= sensors.Count))
            throw new ArgumentOutOfRangeException(nameof(sensorIndex));
        Text = sensorIndex is int current ? $"{sensors[current].Name} · 计算公式" : "工程量与计算公式";
        StartPosition = FormStartPosition.CenterParent;
        MinimumSize = new Size(1050, 550); Size = new Size(1250, 700);
        Font = new Font("Microsoft YaHei UI", 9F); BackColor = UiPalette.Surface;
        var root = new TableLayoutPanel { Dock = DockStyle.Fill, ColumnCount = 1, RowCount = 3, Padding = new Padding(16) };
        root.RowStyles.Add(new RowStyle(SizeType.Absolute, 76)); root.RowStyles.Add(new RowStyle(SizeType.Percent, 100)); root.RowStyles.Add(new RowStyle(SizeType.Absolute, 52));
        var instructions = new Label { Dock = DockStyle.Fill, Text = "填写公式即可启用，例如 x/10；x 表示原始值。温度为补码时勾选有符号16位。\r\n两点换算请勾选下方选项并清空公式。RS485 换算需读取板卡已保存的配置或下载采集表。", ForeColor = UiPalette.Ink };
        root.Controls.Add(instructions, 0, 0);
        grid.Dock = DockStyle.Fill; grid.AllowUserToAddRows = false; grid.AllowUserToDeleteRows = false;
        grid.RowHeadersVisible = false; grid.AutoSizeColumnsMode = DataGridViewAutoSizeColumnsMode.Fill;
        grid.BackgroundColor = UiPalette.Surface; grid.SelectionMode = DataGridViewSelectionMode.FullRowSelect;
        grid.Columns.Add(new DataGridViewCheckBoxColumn { Name = "use", HeaderText = "启用", FillWeight = 45 });
        grid.Columns.Add(new DataGridViewCheckBoxColumn { Name = "signed", HeaderText = "有符号16位", FillWeight = 70 });
        foreach (var (name, label, weight) in new[] { ("source", "原始通道", 135), ("name", "名称", 100), ("unit", "单位", 65),
            ("rawLow", "原始点 1", 85), ("valueLow", "工程值 1", 85), ("rawHigh", "原始点 2", 85), ("valueHigh", "工程值 2", 85), ("formula", "公式 (x=原始值)", 125) })
            grid.Columns.Add(new DataGridViewTextBoxColumn { Name = name, HeaderText = label, FillWeight = weight, ReadOnly = name == "source" });
        var sources = new List<(string Key, string Label)>();
        if (sensorIndex is null)
            for (var i = 0; i < 8; i++) sources.Add(($"AD:{i}", $"AD7606 CH{i + 1}"));
        for (var i = 0; i < sensors.Count; i++)
        {
            if (sensorIndex is int only && only != i) continue;
            for (var offset = 0; offset < sensors[i].Quantity; offset++)
            {
                var sensor = sensors[i];
                sources.Add((EngineeringChannel.RsSource(i, sensor.SlaveAddress, sensor.Function, sensor.StartRegister, offset),
                    $"{sensor.Name} · {sensor.SlaveAddress}/{sensor.Function:X2} · 寄存器 {sensor.StartRegister + offset}"));
            }
        }
        if (sensorIndex is null)
            foreach (var obsolete in existing.Where(c => !sources.Any(s => s.Key == c.Source)))
                sources.Add((obsolete.Source, "未匹配 · " + obsolete.Source));
        var visibleKeys = sources.Select(s => s.Key).ToHashSet(StringComparer.Ordinal);
        preservedChannels = existing.Where(c => !visibleKeys.Contains(c.Source)).ToList();
        foreach (var (key, label) in sources)
        {
            var c = existing.FirstOrDefault(x => x.Source == key);
            var index = grid.Rows.Add(c is not null, c?.Signed16 ?? false, label, c?.Name ?? label, c?.Unit ?? "", c?.RawLow ?? 0, c?.ValueLow ?? 0, c?.RawHigh ?? 1, c?.ValueHigh ?? 1, c?.Formula ?? "");
            grid.Rows[index].Tag = key;
        }
        root.Controls.Add(grid, 0, 1);
        grid.CurrentCellDirtyStateChanged += (_, _) => { if (grid.IsCurrentCellDirty) grid.CommitEdit(DataGridViewDataErrorContexts.Commit); };
        grid.CellValueChanged += (_, e) =>
        {
            if (e.RowIndex < 0 || e.ColumnIndex < 0 || grid.Columns[e.ColumnIndex].Name != "formula") return;
            var row = grid.Rows[e.RowIndex];
            if (!string.IsNullOrWhiteSpace(Convert.ToString(row.Cells["formula"].Value))) row.Cells["use"].Value = true;
        };
        void ShowCalibration(bool visible)
        {
            foreach (var name in new[] { "rawLow", "valueLow", "rawHigh", "valueHigh" }) grid.Columns[name]!.Visible = visible;
        }
        ShowCalibration(false);
        var buttons = new FlowLayoutPanel { Dock = DockStyle.Fill, FlowDirection = FlowDirection.RightToLeft, Padding = new Padding(0, 8, 0, 0) };
        var save = new Button { Text = "保存配置", Width = 100, Height = 32 }; UiPalette.StyleButton(save, true);
        var cancel = new Button { Text = "取消", Width = 80, Height = 32, DialogResult = DialogResult.Cancel }; UiPalette.StyleButton(cancel);
        var calibration = new CheckBox { Text = "显示两点校准", AutoSize = true, Margin = new Padding(15, 7, 12, 0) };
        calibration.CheckedChanged += (_, _) => ShowCalibration(calibration.Checked);
        save.Click += (_, _) => Save(); buttons.Controls.Add(save); buttons.Controls.Add(cancel); buttons.Controls.Add(calibration); root.Controls.Add(buttons, 0, 2);
        Controls.Add(root); UiPalette.ApplyWorkbenchTheme(this); AcceptButton = save; CancelButton = cancel;
    }
    private void Save()
    {
        try
        {
            if (!grid.EndEdit()) throw new InvalidOperationException("请先完成当前单元格编辑。");
            var result = new List<EngineeringChannel>(preservedChannels);
            foreach (DataGridViewRow row in grid.Rows)
            {
                if (!Convert.ToBoolean(row.Cells["use"].Value)) continue;
                double Number(string name)
                {
                    var text = Convert.ToString(row.Cells[name].Value) ?? "";
                    if (!double.TryParse(text, NumberStyles.Float, CultureInfo.CurrentCulture, out var value) &&
                        !double.TryParse(text, NumberStyles.Float, CultureInfo.InvariantCulture, out value))
                        throw new InvalidDataException($"{row.Cells["source"].Value}：{grid.Columns[name]!.HeaderText}不是有效数字。");
                    return value;
                }
                var unit = Convert.ToString(row.Cells["unit"].Value)?.Trim();
                result.Add(new EngineeringChannel((string)row.Tag!, Convert.ToString(row.Cells["name"].Value)?.Trim() ?? "",
                    string.IsNullOrWhiteSpace(unit) ? "无" : unit, Number("rawLow"), Number("rawHigh"), Number("valueLow"), Number("valueHigh"), Convert.ToString(row.Cells["formula"].Value)?.Trim() ?? "", Convert.ToBoolean(row.Cells["signed"].Value ?? false)));
            }
            EngineeringChannel.Validate(result);
            Result = result; DialogResult = DialogResult.OK; Close();
        }
        catch (Exception ex) { MessageBox.Show(this, ex.Message, "无法保存", MessageBoxButtons.OK, MessageBoxIcon.Warning); }
    }
}

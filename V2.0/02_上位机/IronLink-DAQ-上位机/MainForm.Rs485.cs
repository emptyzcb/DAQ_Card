using System.Diagnostics;
using System.ComponentModel;
using System.Runtime.InteropServices;
using System.Security.Cryptography;
using System.Text;
using System.Text.Json;
using System.Text.RegularExpressions;

namespace IndustrialFieldDataAcquisitionTerminal;

internal sealed partial class MainForm
{
    private Control BuildRs485Page()
    {
        var root = new TableLayoutPanel
        {
            Dock = DockStyle.Fill,
            ColumnCount = 1,
            RowCount = 3,
            BackColor = UiPalette.Surface
        };
        root.RowStyles.Add(new RowStyle(SizeType.Absolute, 50));
        root.RowStyles.Add(new RowStyle(SizeType.Absolute, 48));
        root.RowStyles.Add(new RowStyle(SizeType.Percent, 100));
        root.Controls.Add(SectionTitle("RS485 传感器配置"), 0, 0);

        var toolbar = new FlowLayoutPanel
        {
            Dock = DockStyle.Fill,
            FlowDirection = FlowDirection.LeftToRight,
            WrapContents = false,
            Padding = new Padding(10, 9, 10, 7),
            BackColor = UiPalette.Surface
        };
        ConfigureRs485Button(rs485AddButton, "添加传感器", (_, _) => AddRs485GridRow());
        ConfigureRs485Button(rs485RemoveButton, "删除选中", (_, _) => RemoveSelectedRs485Rows());
        ConfigureRs485Button(rs485UploadButton, "下载配置", async (_, _) => await UploadRs485ConfigurationAsync());
        ConfigureRs485Button(rs485ReadButton, "读取板卡配置", async (_, _) => await ReadRs485ConfigurationAsync());
        toolbar.Controls.AddRange(new Control[]
        {
            rs485AddButton, rs485RemoveButton, rs485UploadButton, rs485ReadButton
        });
        toolbar.Controls.Add(new Label
        {
            AutoSize = true,
            Text = "最多 32 项 · V2.0.3 起下载后掉电保留 · 名称和公式存于上位机",
            ForeColor = UiPalette.Muted,
            Margin = new Padding(14, 6, 0, 0)
        });
        root.Controls.Add(toolbar, 0, 1);

        ConfigureRs485Grid();
        var gridHost = new Panel
        {
            Dock = DockStyle.Fill,
            Padding = new Padding(10),
            BackColor = UiPalette.Surface
        };
        gridHost.Controls.Add(rs485Grid);
        root.Controls.Add(gridHost, 0, 2);
        return root;
    }

    private static void ConfigureRs485Button(Button button, string text, EventHandler handler)
    {
        button.Text = text;
        button.AutoSize = true;
        button.Height = 29;
        button.Margin = new Padding(0, 0, 6, 0);
        UiPalette.StyleButton(button, text == "下载配置");
        button.Click += handler;
    }

    private void ConfigureRs485Grid()
    {
        rs485Grid.Dock = DockStyle.Fill;
        rs485Grid.AllowUserToAddRows = false;
        rs485Grid.AllowUserToDeleteRows = false;
        rs485Grid.AllowUserToResizeRows = false;
        rs485Grid.RowHeadersVisible = false;
        rs485Grid.MultiSelect = true;
        rs485Grid.SelectionMode = DataGridViewSelectionMode.FullRowSelect;
        rs485Grid.BackgroundColor = UiPalette.Surface;
        rs485Grid.BorderStyle = BorderStyle.None;
        rs485Grid.GridColor = UiPalette.Border;
        ConfigureOperationalGridStyle(rs485Grid);
        rs485Grid.EnableHeadersVisualStyles = false;
        rs485Grid.ColumnHeadersDefaultCellStyle = new DataGridViewCellStyle
        {
            BackColor = UiPalette.Canvas,
            ForeColor = UiPalette.Ink,
            Font = new Font(Font, FontStyle.Bold),
            Alignment = DataGridViewContentAlignment.MiddleLeft,
            Padding = new Padding(6, 0, 0, 0)
        };
        rs485Grid.Columns.Add(new DataGridViewTextBoxColumn
        {
            Name = "index", HeaderText = "#", Width = 42, ReadOnly = true
        });
        rs485Grid.Columns.Add(new DataGridViewCheckBoxColumn
        {
            Name = "enabled", HeaderText = "启用", Width = 54
        });
        rs485Grid.Columns.Add(new DataGridViewTextBoxColumn
        {
            Name = "sensorName", HeaderText = "名称", Width = 140
        });
        rs485Grid.Columns.Add(new DataGridViewTextBoxColumn
        {
            Name = "slave", HeaderText = "从站", Width = 60
        });
        var functionColumn = new DataGridViewComboBoxColumn
        {
            Name = "function", HeaderText = "功能码", Width = 118,
            FlatStyle = FlatStyle.Flat
        };
        functionColumn.Items.AddRange("03 保持寄存器", "04 输入寄存器");
        rs485Grid.Columns.Add(functionColumn);
        rs485Grid.Columns.Add(new DataGridViewTextBoxColumn
        {
            Name = "start", HeaderText = "起始寄存器", Width = 104
        });
        rs485Grid.Columns.Add(new DataGridViewTextBoxColumn
        {
            Name = "quantity", HeaderText = "数量", Width = 58
        });
        rs485Grid.Columns.Add(new DataGridViewTextBoxColumn
        {
            Name = "interval", HeaderText = "周期(ms)", Width = 82
        });
        var baudColumn = new DataGridViewComboBoxColumn { Name = "baud", HeaderText = "波特率", Width = 90, FlatStyle = FlatStyle.Flat };
        baudColumn.Items.AddRange("1200", "2400", "4800", "9600", "19200", "38400", "57600", "115200");
        rs485Grid.Columns.Add(baudColumn);
        var parityColumn = new DataGridViewComboBoxColumn { Name = "parity", HeaderText = "校验", Width = 76, FlatStyle = FlatStyle.Flat };
        parityColumn.Items.AddRange("无", "偶", "奇");
        rs485Grid.Columns.Add(parityColumn);
        var stopColumn = new DataGridViewComboBoxColumn { Name = "stop", HeaderText = "停止位", Width = 76, FlatStyle = FlatStyle.Flat };
        stopColumn.Items.AddRange("1", "2");
        rs485Grid.Columns.Add(stopColumn);
        baudColumn.Visible = parityColumn.Visible = stopColumn.Visible = false;
        rs485Grid.Columns["slave"]!.Visible = functionColumn.Visible = rs485Grid.Columns["start"]!.Visible = rs485Grid.Columns["quantity"]!.Visible = false;
        rs485Grid.Columns.Add(new DataGridViewButtonColumn { Name = "serialSettings", HeaderText = "通信参数", Text = "参数设置", UseColumnTextForButtonValue = true, Width = 94 });
        rs485Grid.Columns.Add(new DataGridViewButtonColumn { Name = "conversionSettings", HeaderText = "物理量", Text = "公式配置", UseColumnTextForButtonValue = true, Width = 94 });
        rs485Grid.CellContentClick += (_, e) =>
        {
            if (e.RowIndex < 0) return;
            if (rs485Grid.Columns[e.ColumnIndex].Name == "serialSettings") EditRs485SerialSettings(rs485Grid.Rows[e.RowIndex]);
            else if (rs485Grid.Columns[e.ColumnIndex].Name == "conversionSettings") EditEngineeringChannels(e.RowIndex);
        };
        rs485Grid.Columns.Add(new DataGridViewTextBoxColumn
        {
            Name = "state", HeaderText = "采集状态", Width = 96, ReadOnly = true
        });
        rs485Grid.Columns.Add(new DataGridViewTextBoxColumn
        {
            Name = "values", HeaderText = "最新数据", ReadOnly = true,
            AutoSizeMode = DataGridViewAutoSizeColumnMode.Fill,
            MinimumWidth = 180
        });
        rs485Grid.DataError += (_, _) => { };
    }

    private void AddRs485GridRow(Rs485SensorConfig? config = null)
    {
        if (rs485Grid.Rows.Count >= Rs485ConfigurationProtocol.MaximumItems)
        {
            SetStatus("RS485 采集项已达 32 项上限");
            return;
        }

        config ??= new Rs485SensorConfig(
            $"传感器 {rs485Grid.Rows.Count + 1}", true, 1, 0x04, 0, 1, 500);
        rs485Grid.Rows.Add(
            rs485Grid.Rows.Count + 1,
            config.Enabled,
            config.Name,
            config.SlaveAddress,
            config.Function == 0x03 ? "03 保持寄存器" : "04 输入寄存器",
            $"0x{config.StartRegister:X4}",
            config.Quantity,
            config.IntervalMs,
            config.BaudRate.ToString(System.Globalization.CultureInfo.InvariantCulture),
            config.Parity == "Even" ? "偶" : config.Parity == "Odd" ? "奇" : "无",
            config.StopBits.ToString(System.Globalization.CultureInfo.InvariantCulture),
            "参数设置", "公式配置",
            "未下载",
            "--");
    }

    private void EditRs485SerialSettings(DataGridViewRow row)
    {
        rs485Grid.EndEdit();
        using var dialog = new Form { Text = "RS485 通信参数", StartPosition = FormStartPosition.CenterParent,
            FormBorderStyle = FormBorderStyle.FixedDialog, MaximizeBox = false, MinimizeBox = false,
            ClientSize = new Size(420, 390), Font = new Font("Microsoft YaHei UI", 9F), BackColor = UiPalette.Surface };
        var layout = new TableLayoutPanel { Dock = DockStyle.Fill, ColumnCount = 2, RowCount = 9, Padding = new Padding(18) };
        layout.ColumnStyles.Add(new ColumnStyle(SizeType.Absolute, 115)); layout.ColumnStyles.Add(new ColumnStyle(SizeType.Percent, 100));
        var slave = new NumericUpDown { Minimum = 1, Maximum = 247, Dock = DockStyle.Fill, Value = ParseUShortCell(row, "slave", row.Index, "从站地址") };
        var function = new ComboBox { DropDownStyle = ComboBoxStyle.DropDownList, Dock = DockStyle.Fill };
        function.Items.AddRange("03 保持寄存器", "04 输入寄存器"); function.SelectedItem = Convert.ToString(row.Cells["function"].Value);
        var start = new TextBox { Dock = DockStyle.Fill, Text = Convert.ToString(row.Cells["start"].Value) };
        var quantity = new NumericUpDown { Minimum = 1, Maximum = 16, Dock = DockStyle.Fill, Value = ParseUShortCell(row, "quantity", row.Index, "采集数量") };
        var baud = new ComboBox { DropDownStyle = ComboBoxStyle.DropDownList, Dock = DockStyle.Fill };
        baud.Items.AddRange("1200", "2400", "4800", "9600", "19200", "38400", "57600", "115200");
        var parity = new ComboBox { DropDownStyle = ComboBoxStyle.DropDownList, Dock = DockStyle.Fill }; parity.Items.AddRange("无", "偶", "奇");
        var stop = new ComboBox { DropDownStyle = ComboBoxStyle.DropDownList, Dock = DockStyle.Fill }; stop.Items.AddRange("1", "2");
        baud.SelectedItem = Convert.ToString(row.Cells["baud"].Value); parity.SelectedItem = Convert.ToString(row.Cells["parity"].Value); stop.SelectedItem = Convert.ToString(row.Cells["stop"].Value);
        var controls = new[] { ("从站地址", (Control)slave), ("功能码", function), ("起始寄存器", start), ("寄存器数量", quantity), ("波特率", baud), ("校验", parity), ("停止位", stop) };
        for (var i = 0; i < controls.Length; i++) { layout.RowStyles.Add(new RowStyle(SizeType.Absolute, 38)); layout.Controls.Add(new Label { Text = controls[i].Item1, AutoSize = true, Anchor = AnchorStyles.Left }, 0, i); layout.Controls.Add(controls[i].Item2, 1, i); }
        layout.RowStyles.Add(new RowStyle(SizeType.Absolute, 28));
        layout.Controls.Add(new Label { Text = "数据位固定 8 位；地址支持十进制或 0x 十六进制", AutoSize = true, ForeColor = UiPalette.Muted }, 0, 7); layout.SetColumnSpan(layout.GetControlFromPosition(0, 7)!, 2);
        var buttons = new FlowLayoutPanel { Dock = DockStyle.Fill, FlowDirection = FlowDirection.RightToLeft };
        var save = new Button { Text = "确定", AutoSize = true }; UiPalette.StyleButton(save, true);
        var cancel = new Button { Text = "取消", DialogResult = DialogResult.Cancel, AutoSize = true }; UiPalette.StyleButton(cancel);
        buttons.Controls.Add(save); buttons.Controls.Add(cancel); layout.Controls.Add(buttons, 0, 8); layout.SetColumnSpan(buttons, 2);
        save.Click += (_, _) =>
        {
            var text = (start.Text ?? string.Empty).Trim(); var hex = text.StartsWith("0x", StringComparison.OrdinalIgnoreCase);
            if (!ushort.TryParse(hex ? text[2..] : text, hex ? System.Globalization.NumberStyles.AllowHexSpecifier : System.Globalization.NumberStyles.None,
                System.Globalization.CultureInfo.InvariantCulture, out var address) || (uint)address + (uint)quantity.Value > 65536)
            { MessageBox.Show(dialog, "请输入有效的起始寄存器和数量，地址范围不能超过 0xFFFF。", "通信参数", MessageBoxButtons.OK, MessageBoxIcon.Warning); return; }
            if (function.SelectedItem is null || baud.SelectedItem is null || parity.SelectedItem is null || stop.SelectedItem is null)
            { MessageBox.Show(dialog, "请选择完整的通信参数。", "通信参数", MessageBoxButtons.OK, MessageBoxIcon.Warning); return; }
            row.Cells["slave"].Value = (ushort)slave.Value; row.Cells["function"].Value = function.SelectedItem;
            row.Cells["start"].Value = $"0x{address:X4}"; row.Cells["quantity"].Value = (ushort)quantity.Value;
            row.Cells["baud"].Value = baud.SelectedItem; row.Cells["parity"].Value = parity.SelectedItem; row.Cells["stop"].Value = stop.SelectedItem;
            row.Cells["state"].Value = "需重新下载"; dialog.DialogResult = DialogResult.OK; dialog.Close();
        };
        dialog.Controls.Add(layout); dialog.AcceptButton = save; dialog.CancelButton = cancel;
        dialog.ShowDialog(this);
    }

    private void RemoveSelectedRs485Rows()
    {
        foreach (DataGridViewRow row in rs485Grid.SelectedRows.Cast<DataGridViewRow>()
                     .OrderByDescending(row => row.Index))
        {
            if (!row.IsNewRow)
            {
                rs485Grid.Rows.RemoveAt(row.Index);
            }
        }
        RenumberRs485Rows();
    }

    private void RenumberRs485Rows()
    {
        for (var index = 0; index < rs485Grid.Rows.Count; index++)
        {
            rs485Grid.Rows[index].Cells["index"].Value = index + 1;
        }
    }

    private IReadOnlyList<Rs485SensorConfig> ReadRs485ConfigurationFromGrid()
    {
        rs485Grid.EndEdit();
        var entries = new List<Rs485SensorConfig>(rs485Grid.Rows.Count);
        for (var index = 0; index < rs485Grid.Rows.Count; index++)
        {
            var row = rs485Grid.Rows[index];
            var name = Convert.ToString(row.Cells["sensorName"].Value)?.Trim();
            var enabled = Convert.ToBoolean(row.Cells["enabled"].Value ?? false);
            var slave = ParseUShortCell(row, "slave", index, "从站地址");
            var functionText = Convert.ToString(row.Cells["function"].Value) ?? string.Empty;
            var function = functionText.TrimStart().StartsWith("03", StringComparison.Ordinal) ? 0x03 :
                           functionText.TrimStart().StartsWith("04", StringComparison.Ordinal) ? 0x04 : -1;
            if (function < 0)
            {
                throw new ArgumentException($"第 {index + 1} 项功能码必须选择 03 或 04。");
            }

            entries.Add(new Rs485SensorConfig(
                string.IsNullOrWhiteSpace(name) ? $"传感器 {index + 1}" : name,
                enabled,
                checked((byte)slave),
                checked((byte)function),
                ParseUShortCell(row, "start", index, "起始寄存器"),
                ParseUShortCell(row, "quantity", index, "采集数量"),
                ParseUShortCell(row, "interval", index, "轮询周期"),
                int.Parse(Convert.ToString(row.Cells["baud"].Value) ?? "115200", System.Globalization.CultureInfo.InvariantCulture),
                Convert.ToString(row.Cells["parity"].Value) switch { "偶" => "Even", "奇" => "Odd", _ => "None" },
                int.Parse(Convert.ToString(row.Cells["stop"].Value) ?? "1", System.Globalization.CultureInfo.InvariantCulture)));
        }

        Rs485ConfigurationProtocol.Validate(entries);
        return entries;
    }

    private static ushort ParseUShortCell(DataGridViewRow row,
                                          string columnName,
                                          int rowIndex,
                                          string fieldName)
    {
        var text = Convert.ToString(row.Cells[columnName].Value)?.Trim() ?? string.Empty;
        var isHex = text.StartsWith("0x", StringComparison.OrdinalIgnoreCase);
        var numberText = isHex ? text[2..] : text;
        var style = isHex ? System.Globalization.NumberStyles.AllowHexSpecifier :
                            System.Globalization.NumberStyles.None;
        if (!ushort.TryParse(numberText, style, System.Globalization.CultureInfo.InvariantCulture, out var value))
        {
            throw new ArgumentException($"第 {rowIndex + 1} 项{fieldName}不是有效的 0~65535 整数。");
        }
        return value;
    }

    private bool rs485ConfigBusy;

    private void SetRs485Busy(bool busy)
    {
        rs485ConfigBusy = busy;
        rs485Grid.Enabled = rs485AddButton.Enabled = rs485RemoveButton.Enabled = !busy;
        rs485UploadButton.Enabled = !busy && client.CanWrite;
        rs485ReadButton.Enabled = !busy && client.IsOpen;
    }

    private void ReportRs485(string message, bool failed = false)
    {
        SetStatus(message);
        OnClientLog($"{DateTime.Now:HH:mm:ss.fff}  {(failed ? "ERROR  " : "")}{message}");
    }

    private void ShowVerifiedTable(IReadOnlyList<Rs485SensorConfig> entries, bool verified)
    {
        verifiedEngineeringRs485 = verified ? entries.ToList() : null;
        latestRs485ForDisplay = null;
        foreach (DataGridViewRow row in rs485Grid.Rows)
        {
            row.Cells["state"].Value = !verified ? "旧版暂存" : entries[row.Index].Enabled ? "等待采集" : "已停用";
            row.Cells["values"].Value = "--";
        }
        RefreshTrendChannels();
        nextRs485TelemetryPollUtc = DateTime.MinValue;
    }

    private async Task UploadRs485ConfigurationAsync()
    {
        if (rs485ConfigBusy) return;
        if (!client.IsOpen) { SetStatus("请先连接板卡"); return; }
        var device = selectedDeviceId;
        try
        {
            var entries = ReadRs485ConfigurationFromGrid();
            if (entries.Count == 0 && MessageBox.Show(this,
                "下载空表会清除板卡上的 RS485 采集配置，确认继续吗？", "清空板卡采集表",
                MessageBoxButtons.YesNo, MessageBoxIcon.Warning, MessageBoxDefaultButton.Button2) != DialogResult.Yes)
                return;

            verifiedEngineeringRs485 = null;
            SetRs485Busy(true);
            SetStatus("正在下载并核对 RS485 配置，请勿断电…");
            Rs485Storage storage;
            await pollGate.WaitAsync();
            try
            {
                if (device != selectedDeviceId || !client.CanWrite) return;
                storage = await Task.Run(() => rs485Protocol.Download(entries));
            }
            finally { pollGate.Release(); }

            if (device != selectedDeviceId || IsDisposed) return;
            ShowVerifiedTable(entries, true);
            ReportRs485(storage == Rs485Storage.Saved
                ? $"RS485 已保存到板卡并回读一致，共 {entries.Count} 项，掉电保留"
                : $"RS485 已应用 {entries.Count} 项，旧固件仅临时生效，掉电需重新下载");
            SaveRs485Configuration(entries);
        }
        catch (Exception ex) when ((ex is IOException or UnauthorizedAccessException) && verifiedEngineeringRs485 != null)
        {
            ReportRs485($"板卡已应用，本地配置保存失败。{ex.Message}", true);
        }
        catch (Exception ex)
        {
            ReportRs485($"RS485 下载未确认，请读取板卡配置核对。{ex.Message}", true);
        }
        finally { if (!IsDisposed) SetRs485Busy(false); }
    }

    private async Task ReadRs485ConfigurationAsync()
    {
        if (rs485ConfigBusy) return;
        if (!client.IsOpen) { SetStatus("请先连接板卡"); return; }
        var device = selectedDeviceId;
        try
        {
            rs485Grid.EndEdit();
            SetRs485Busy(true);
            Rs485BoardConfiguration board;
            await pollGate.WaitAsync();
            try
            {
                if (device != selectedDeviceId || !client.IsOpen) return;
                board = await Task.Run(() => rs485Protocol.ReadConfiguration());
            }
            finally { pollGate.Release(); }

            if (device != selectedDeviceId || IsDisposed) return;
            verifiedEngineeringRs485 = null;
            if (board.Entries.Count == 0)
            {
                MarkRs485TelemetryUnavailable();
                foreach (DataGridViewRow row in rs485Grid.Rows) row.Cells["state"].Value = "未在活动表";
                ReportRs485(board.Storage == Rs485Storage.Empty
                    ? "板卡尚未保存 RS485 配置，已保留本地表格。请先下载配置。"
                    : "板卡当前采集表为空，已保留本地表格。");
                return;
            }

            // Sensor aliases belong to the project. Match by identity, not row number.
            var aliases = new List<Rs485SensorConfig>();
            try { aliases.AddRange(ReadRs485ConfigurationFromGrid()); }
            catch (Exception ex) when (ex is ArgumentException or FormatException or OverflowException or InvalidOperationException)
            {
                OnClientLog($"{DateTime.Now:HH:mm:ss.fff}  本地参数无效，读回时使用默认名称。");
            }
            rs485Grid.Rows.Clear();
            foreach (var entry in board.Entries)
            {
                int match = aliases.FindIndex(s => s.SlaveAddress == entry.SlaveAddress &&
                    s.Function == entry.Function && s.StartRegister == entry.StartRegister);
                AddRs485GridRow(match < 0 ? entry : entry with { Name = aliases[match].Name });
                if (match >= 0) aliases.RemoveAt(match);
            }
            var loaded = ReadRs485ConfigurationFromGrid();
            ShowVerifiedTable(loaded, board.Storage == Rs485Storage.Saved);
            SaveRs485Configuration(loaded);
            ReportRs485(board.Storage == Rs485Storage.Saved
                ? $"已读取板卡保存的 RS485 配置，共 {loaded.Count} 项"
                : $"旧固件仅支持读取暂存表，共 {loaded.Count} 项，无法确认掉电保存");
        }
        catch (Exception ex)
        {
            ReportRs485($"读取 RS485 配置失败。{ex.Message}", true);
        }
        finally { if (!IsDisposed) SetRs485Busy(false); }
    }

    private static string LegacyRs485ConfigurationPath => Path.Combine(
        Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData),
        "IndustrialFieldDataAcquisitionTerminal",
        "rs485-sensors.json");

    private string Rs485ConfigurationPath => selectedDeviceId is Guid id
        ? DeviceSensorConfigurationPath(id) : LegacyRs485ConfigurationPath;

    private void SaveRs485Configuration(IReadOnlyList<Rs485SensorConfig> entries)
    {
        if (workbenchSensors is not null)
        {
            if (selectedDeviceId is Guid deviceId)
            {
                if (!workbenchSensors.TryGetValue(deviceId, out var previous) || !previous.SequenceEqual(entries)) MarkWorkbenchDirty();
                workbenchSensors[deviceId] = entries.ToList();
            }
            return;
        }
        var path = Rs485ConfigurationPath;
        Directory.CreateDirectory(Path.GetDirectoryName(path)!);
        File.WriteAllText(path, JsonSerializer.Serialize(entries,
            new JsonSerializerOptions { WriteIndented = true }));
    }

    private void LoadRs485Configuration()
    {
        try
        {
            var path = Rs485ConfigurationPath;
            if (File.Exists(path))
            {
                var entries = JsonSerializer.Deserialize<List<Rs485SensorConfig>>(File.ReadAllText(path));
                if (entries is not null)
                {
                    Rs485ConfigurationProtocol.Validate(entries);
                    foreach (var entry in entries)
                    {
                        AddRs485GridRow(entry);
                    }
                    return;
                }
            }
        }
        catch (Exception ex)
        {
            OnClientLog($"{DateTime.Now:HH:mm:ss.fff}  ERROR  加载 RS485 本地配置失败：{ex.Message}");
        }

        AddRs485GridRow();
    }

    private void UpdateRs485Telemetry(IReadOnlyList<Rs485SensorTelemetry> telemetry)
    {
        if (rs485ConfigBusy) return;
        var engineering = EffectiveEngineeringChannels();
        while (rs485Grid.Rows.Count < telemetry.Count)
        {
            var item = telemetry[rs485Grid.Rows.Count];
            AddRs485GridRow(new Rs485SensorConfig(
                $"传感器 {item.Index + 1}", item.Enabled, item.SlaveAddress,
                item.Function, 0, Math.Max((ushort)1, item.Quantity), 500));
        }

        for (var index = 0; index < rs485Grid.Rows.Count; index++)
        {
            var row = rs485Grid.Rows[index];
            if (index >= telemetry.Count)
            {
                if (!Equals(row.Cells["state"].Value, "未在活动表")) row.Cells["state"].Value = "未在活动表";
                if (!Equals(row.Cells["values"].Value, "--")) row.Cells["values"].Value = "--";
                continue;
            }

            var item = telemetry[index];
            var state = !item.Configured ? "等待采集" : !item.Enabled ? "已停用" :
                item.LastOk ? "正常" : $"异常 ({item.ErrorCount})";
            var values = !item.Configured || !item.Enabled || !item.LastOk || item.Values.Length == 0 ? "--" :
                string.Join("  ", item.Values.Select((value, offset) => FormatRs485Engineering(engineering, index, item, offset, value)));
            if (!Equals(row.Cells["state"].Value, state)) row.Cells["state"].Value = state;
            if (!Equals(row.Cells["values"].Value, values)) row.Cells["values"].Value = values;
            const string statusTip = "括号内为累计采集失败次数；当前异常时不显示上一次的旧数值。";
            if (row.Cells["state"].ToolTipText != statusTip) row.Cells["state"].ToolTipText = statusTip;
            var color = !item.Configured || !item.Enabled ? UiPalette.Muted : item.LastOk ?
                Color.FromArgb(20, 112, 72) : Color.FromArgb(190, 72, 62);
            if (row.Cells["state"].Style.ForeColor != color) row.Cells["state"].Style.ForeColor = color;
        }
    }

    private void MarkRs485TelemetryUnavailable()
    {
        latestRs485ForDisplay = null;
        foreach (DataGridViewRow row in rs485Grid.Rows)
        {
            row.Cells["state"].Value = "状态读取失败";
            row.Cells["state"].Style.ForeColor = Color.FromArgb(190, 72, 62);
            row.Cells["values"].Value = "--";
        }
    }

}

namespace IndustrialFieldDataAcquisitionTerminal;

internal sealed record Rs485SensorConfig(
    string Name,
    bool Enabled,
    byte SlaveAddress,
    byte Function,
    ushort StartRegister,
    ushort Quantity,
    ushort IntervalMs,
    int BaudRate = 115200,
    string Parity = "None",
    int StopBits = 1);

internal sealed record Rs485SensorTelemetry(
    int Index,
    byte SlaveAddress,
    byte Function,
    byte Quantity,
    bool Configured,
    bool Enabled,
    bool LastOk,
    uint ErrorCount,
    uint TimestampMs,
    ushort[] Values);

internal enum Rs485Storage { Legacy, Empty, Saved }
internal sealed record Rs485BoardConfiguration(IReadOnlyList<Rs485SensorConfig> Entries, Rs485Storage Storage);

internal sealed class Rs485ConfigurationProtocol
{
    public const int MaximumItems = 32;
    public const int RegistersPerItem = 16;
    public const ushort MinimumIntervalMs = 20;
    public const ushort MaximumIntervalMs = 60000;

    private const ushort ActiveCountRegister = 0x0280;
    private const ushort StagedCountRegister = 0x0284;
    private const ushort ApplyRegister = 0x0285;
    private const ushort ApplyMagic = 0xA55A;
    private const ushort DataBase = 0x0080;
    private const ushort MetadataBase = 0x0300;
    private const ushort StagingBase = 0x0400;
    private const ushort ActiveBase = 0x0500;
    private const int MetadataRegistersPerItem = 8;
    private const int StagingRegistersPerItem = 6;

    private readonly IModbusRegisterClient client;

    public Rs485ConfigurationProtocol(IModbusRegisterClient client)
    {
        this.client = client;
    }

    public Rs485Storage Download(IReadOnlyList<Rs485SensorConfig> entries)
    {
        Validate(entries);
        EnsureConnected();

        for (var index = 0; index < entries.Count; index++)
        {
            var entry = entries[index];
            var baseAddress = checked((ushort)(StagingBase + index * StagingRegistersPerItem));
            client.WriteSingleRegister(baseAddress, entry.Enabled ? (ushort)1 : (ushort)0);
            client.WriteSingleRegister((ushort)(baseAddress + 1),
                (ushort)((entry.Function << 8) | entry.SlaveAddress));
            client.WriteSingleRegister((ushort)(baseAddress + 2), entry.StartRegister);
            client.WriteSingleRegister((ushort)(baseAddress + 3), entry.Quantity);
            client.WriteSingleRegister((ushort)(baseAddress + 4), entry.IntervalMs);
            client.WriteSingleRegister((ushort)(baseAddress + 5), EncodeSerialSettings(entry));
        }

        client.WriteSingleRegister(StagedCountRegister, checked((ushort)entries.Count));
        // Compare the whole staging image before committing anything to Flash.
        if (client.ReadHoldingRegisters(StagedCountRegister, 1)[0] != entries.Count)
            throw new ModbusException("板卡暂存数量不符，未提交配置。");
        Verify(entries, ReadTable(StagingBase, entries.Count), "暂存参数不符，未提交配置");
        client.WriteSingleRegister(ApplyRegister, ApplyMagic);
        var result = ReadConfiguration();
        if (result.Storage == Rs485Storage.Empty)
            throw new ModbusException("板卡未确认配置已保存，请读取板卡配置核对。");
        Verify(entries, result.Entries, "提交后读回不一致，请重新读取板卡配置");
        return result.Storage;
    }

    private static void Verify(IReadOnlyList<Rs485SensorConfig> expected,
                               IReadOnlyList<Rs485SensorConfig> actual, string message)
    {
        if (actual.Count != expected.Count) throw new ModbusException($"RS485 项数不符，{message}。");
        for (int i = 0; i < actual.Count; i++)
            if (actual[i] != (expected[i] with { Name = actual[i].Name }))
                throw new ModbusException($"RS485 第 {i + 1} 项{message}。");
    }

    public Rs485BoardConfiguration ReadConfiguration()
    {
        EnsureConnected();
        var status = ReadRange(ActiveCountRegister, 6);
        var storage = status[5] switch
        {
            0x52A0 => Rs485Storage.Empty,
            0x52A1 => Rs485Storage.Saved,
            0x52A2 => throw new ModbusException("板卡未找到校验通过的 RS485 配置，请核对本地参数后重新下载。"),
            0 or ApplyMagic => Rs485Storage.Legacy,
            _ => throw new ModbusException($"无法识别 RS485 保存状态 0x{status[5]:X4}。")
        };
        var count = status[0];
        if (count > MaximumItems || count > status[1] || (storage == Rs485Storage.Empty && count != 0))
            throw new ModbusException($"板卡返回的 RS485 配置数量异常，活动项数为 {count}。");
        if (storage == Rs485Storage.Legacy && status[4] != count)
            throw new ModbusException("旧固件的暂存项数与活动项数不一致，已保留本地配置。");
        var entries = ReadTable(storage == Rs485Storage.Legacy ? StagingBase : ActiveBase, count);
        var after = ReadRange(ActiveCountRegister, 6);
        if (!status.AsSpan(0, 4).SequenceEqual(after.AsSpan(0, 4)) || status[5] != after[5] ||
            (storage == Rs485Storage.Legacy && status[4] != after[4]))
            throw new ModbusException("读取期间板卡配置发生变化，请重新读取。");
        return new(entries, storage);
    }

    private IReadOnlyList<Rs485SensorConfig> ReadTable(ushort address, int count)
    {
        var raw = ReadRange(address, count * StagingRegistersPerItem);
        var entries = new List<Rs485SensorConfig>(count);
        for (var index = 0; index < count; index++)
        {
            var offset = index * StagingRegistersPerItem;
            if (raw[offset] > 1) throw new ModbusException($"第 {index + 1} 项启用标志无效。");
            var identity = raw[offset + 1];
            var serial = DecodeSerialSettings(raw[offset + 5]);
            entries.Add(new Rs485SensorConfig(
                $"传感器 {index + 1}",
                raw[offset] != 0,
                (byte)identity,
                (byte)(identity >> 8),
                raw[offset + 2],
                raw[offset + 3],
                raw[offset + 4], serial.BaudRate, serial.Parity, serial.StopBits));
        }
        Validate(entries);
        return entries;
    }

    public IReadOnlyList<Rs485SensorTelemetry> ReadTelemetry()
    {
        EnsureConnected();
        var activeCount = client.ReadHoldingRegisters(ActiveCountRegister, 1)[0];
        if (activeCount > MaximumItems)
        {
            throw new ModbusException($"板卡返回的 RS485 活动项数越界：{activeCount}。");
        }
        if (activeCount == 0)
        {
            return Array.Empty<Rs485SensorTelemetry>();
        }

        var metadata = ReadRange(MetadataBase, activeCount * MetadataRegistersPerItem);
        var values = ReadRange(DataBase, activeCount * RegistersPerItem);
        var result = new List<Rs485SensorTelemetry>(activeCount);
        for (var index = 0; index < activeCount; index++)
        {
            var metadataOffset = index * MetadataRegistersPerItem;
            var valueOffset = index * RegistersPerItem;
            var flags = metadata[metadataOffset + 3];
            var quantity = (byte)Math.Min((int)metadata[metadataOffset + 2], RegistersPerItem);
            var itemValues = values.AsSpan(valueOffset, quantity).ToArray();
            result.Add(new Rs485SensorTelemetry(
                index,
                (byte)metadata[metadataOffset],
                (byte)metadata[metadataOffset + 1],
                quantity,
                (flags & 0x0001) != 0,
                (flags & 0x0002) != 0,
                (flags & 0x0004) != 0,
                JoinUInt32(metadata[metadataOffset + 4], metadata[metadataOffset + 5]),
                JoinUInt32(metadata[metadataOffset + 6], metadata[metadataOffset + 7]),
                itemValues));
        }
        return result;
    }

    public static void Validate(IReadOnlyList<Rs485SensorConfig> entries)
    {
        if (entries.Count > MaximumItems)
        {
            throw new ArgumentException($"RS485 采集项最多 {MaximumItems} 个。", nameof(entries));
        }

        for (var index = 0; index < entries.Count; index++)
        {
            var entry = entries[index];
            var prefix = $"第 {index + 1} 项";
            _ = EncodeSerialSettings(entry);
            if (entry.SlaveAddress is 0 or > 247)
            {
                throw new ArgumentException($"{prefix}从站地址必须在 1~247。", nameof(entries));
            }
            if (entry.Function is not (0x03 or 0x04))
            {
                throw new ArgumentException($"{prefix}功能码只能是 03 或 04。", nameof(entries));
            }
            if (entry.Quantity is 0 or > RegistersPerItem)
            {
                throw new ArgumentException($"{prefix}采集寄存器数量必须在 1~{RegistersPerItem}。", nameof(entries));
            }
            if (entry.StartRegister + entry.Quantity > 65536)
                throw new ArgumentException($"{prefix}寄存器范围超出 0xFFFF。", nameof(entries));
            if (entry.IntervalMs is < MinimumIntervalMs or > MaximumIntervalMs)
            {
                throw new ArgumentException($"{prefix}轮询周期必须在 {MinimumIntervalMs}~{MaximumIntervalMs} ms。", nameof(entries));
            }
        }
    }

    private static readonly int[] SupportedBaudRates = { 115200, 1200, 2400, 4800, 9600, 19200, 38400, 57600 };
    public static ushort EncodeSerialSettings(Rs485SensorConfig entry)
    {
        var baudIndex = Array.IndexOf(SupportedBaudRates, entry.BaudRate);
        var parity = entry.Parity switch { "None" => 0, "Even" => 1, "Odd" => 2, _ => -1 };
        if (baudIndex < 0 || parity < 0 || entry.StopBits is not (1 or 2))
            throw new ArgumentException("RS485 串口参数无效：请选择支持的波特率、校验位和停止位。");
        return (ushort)(baudIndex | (parity << 4) | (entry.StopBits == 2 ? 0x40 : 0));
    }

    public static (int BaudRate, string Parity, int StopBits) DecodeSerialSettings(ushort value)
    {
        var baud = value & 0x0F;
        var parity = (value >> 4) & 3;
        if ((value & 0xFF80) != 0 || baud >= SupportedBaudRates.Length || parity > 2)
            throw new ModbusException($"板卡返回了无效的串口配置：0x{value:X4}");
        return (SupportedBaudRates[baud], parity == 1 ? "Even" : parity == 2 ? "Odd" : "None",
                (value & 0x40) != 0 ? 2 : 1);
    }

    private ushort[] ReadRange(ushort startAddress, int count)
    {
        if (count == 0)
        {
            return Array.Empty<ushort>();
        }

        var result = new ushort[count];
        var offset = 0;
        while (offset < count)
        {
            var chunk = Math.Min(125, count - offset);
            var values = client.ReadHoldingRegisters(
                checked((ushort)(startAddress + offset)),
                checked((ushort)chunk));
            if (values.Length != chunk)
            {
                throw new ModbusException("RS485 数据分块读取长度不匹配。");
            }
            values.CopyTo(result, offset);
            offset += chunk;
        }
        return result;
    }

    private void EnsureConnected()
    {
        if (!client.IsOpen)
        {
            throw new InvalidOperationException("以太网尚未连接。");
        }
    }

    private static uint JoinUInt32(ushort high, ushort low)
    {
        return ((uint)high << 16) | low;
    }
}

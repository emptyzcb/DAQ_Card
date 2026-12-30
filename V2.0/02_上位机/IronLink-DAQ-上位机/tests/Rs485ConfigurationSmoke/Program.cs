using IndustrialFieldDataAcquisitionTerminal;

var client = new FakeRegisterClient();
var protocol = new Rs485ConfigurationProtocol(client);
var entries = new[]
{
    new Rs485SensorConfig("Temperature", true, 1, 0x04, 0x0010, 2, 500),
    new Rs485SensorConfig("Pressure", true, 7, 0x03, 0x0100, 4, 1000, 9600, "Even", 2)
};

if (protocol.Download(entries) != Rs485Storage.Legacy)
    throw new InvalidOperationException("Old firmware cannot promise persistent storage.");
ExpectWrite(client, 0x0400, 1);
ExpectWrite(client, 0x0401, 0x0401);
ExpectWrite(client, 0x0402, 0x0010);
ExpectWrite(client, 0x0403, 2);
ExpectWrite(client, 0x0404, 500);
ExpectWrite(client, 0x0406, 1);
ExpectWrite(client, 0x0407, 0x0307);
ExpectWrite(client, 0x0405, 0);
ExpectWrite(client, 0x040B, 0x54);
ExpectWrite(client, 0x0284, 2);
ExpectWrite(client, 0x0285, 0xA55A);
var readback = protocol.ReadConfiguration().Entries;
if (readback.Count != 2 || readback[1].BaudRate != 9600 || readback[1].Parity != "Even" || readback[1].StopBits != 2)
    throw new InvalidOperationException("RS485 per-device serial settings did not round trip.");
var legacy = System.Text.Json.JsonSerializer.Deserialize<Rs485SensorConfig>("{\"Name\":\"Legacy\",\"Enabled\":true,\"SlaveAddress\":1,\"Function\":3,\"StartRegister\":0,\"Quantity\":1,\"IntervalMs\":500}");
if (legacy is null || legacy.BaudRate != 115200 || legacy.Parity != "None" || legacy.StopBits != 1)
    throw new InvalidOperationException("Old saved configurations must retain 115200 8N1.");

// New firmware exposes the committed image even if a later download is interrupted.
client.Set(0x0285, 0x52A1);
client.Set(0x0500, 1, 0x0401, 0x0010, 2, 500, 0, 1, 0x0307, 0x0100, 4, 1000, 0x54);
client.Set(0x0402, 0x7777);
if (protocol.ReadConfiguration().Entries[0].StartRegister != 0x0010)
    throw new InvalidOperationException("An incomplete download replaced board readback.");

var v2 = new FakeRegisterClient { Persistent = true };
v2.Set(0x0281, 32);
v2.Set(0x0285, 0x52A0);
var nv = new Rs485ConfigurationProtocol(v2);
if (nv.ReadConfiguration().Storage != Rs485Storage.Empty) throw new Exception("Blank board");
var many = Enumerable.Range(0,32).Select(i => entries[i % 2] with {
    SlaveAddress = (byte)(i+1), Enabled = i % 3 != 0, StartRegister = (ushort)(768+i) }).ToArray();
if (nv.Download(many) != Rs485Storage.Saved) throw new Exception("Storage acknowledgement");
v2.Set(0x0284, 1);
v2.Set(0x0402, 0x9999);
var saved = nv.ReadConfiguration();
if (saved.Entries.Count != 32 || saved.Entries[0].Enabled || saved.Entries[0].StartRegister != 768 ||
    saved.Entries[31].Parity != "Even" || saved.Entries[31].SlaveAddress != 32)
    throw new Exception("Active table or split read failed.");
v2.ChangeGenerationOnRead = true;
ExpectRejection(() => nv.ReadConfiguration());
v2.ChangeGenerationOnRead = false;
v2.CorruptStage = true;
var before = v2.Writes.Count(x => x.Address == 0x0285);
ExpectRejection(() => nv.Download(entries));
if (v2.Writes.Count(x => x.Address == 0x0285) != before) throw new Exception("Bad staging was committed.");
v2.CorruptStage = false;
v2.CorruptReadback = true;
ExpectRejection(() => nv.Download(entries));
v2.CorruptReadback = false;
if (nv.Download([]) != Rs485Storage.Saved || nv.ReadConfiguration().Entries.Count != 0)
    throw new Exception("Explicit zero-count save failed.");
v2.Set(0x0285, 0x52A2);
ExpectRejection(() => nv.ReadConfiguration());

static void ExpectRejection(Action action)
{
    try { action(); } catch (ModbusException) { return; }
    throw new InvalidOperationException("Expected configuration rejection.");
}

client.Set(0x0300, 1, 4, 2, 7, 0, 0, 0x1234, 0x5678);
client.Set(0x0080, 0x1111, 0x2222);
var telemetry = protocol.ReadTelemetry();
if (telemetry.Count != 2 || !telemetry[0].LastOk || telemetry[0].Values[1] != 0x2222)
{
    throw new InvalidOperationException("RS485 telemetry decoding failed.");
}

try
{
    protocol.Download(new[] { entries[0] with { Quantity = 17 } });
    throw new InvalidOperationException("Invalid register quantity was accepted.");
}
catch (ArgumentException)
{
}

Console.WriteLine("RS485 configuration protocol smoke test passed.");

static void ExpectWrite(FakeRegisterClient client, ushort address, ushort value)
{
    if (!client.Writes.Contains((address, value)))
    {
        throw new InvalidOperationException($"Missing write 0x{address:X4}=0x{value:X4}.");
    }
}

internal sealed class FakeRegisterClient : IModbusRegisterClient
{
    private readonly Dictionary<ushort, ushort> registers = new();
    public List<(ushort Address, ushort Value)> Writes { get; } = new();
    public bool IsOpen => true;
    public bool Persistent, CorruptStage, CorruptReadback, ChangeGenerationOnRead;

    public ushort[] ReadHoldingRegisters(ushort startAddress, ushort quantity)
    {
        if (quantity > 125) throw new Exception("Block too large");
        if (ChangeGenerationOnRead && startAddress==0x500) registers[0x283]++;
        var values = new ushort[quantity];
        for (var index = 0; index < quantity; index++)
        {
            registers.TryGetValue((ushort)(startAddress + index), out values[index]);
        }
        if ((CorruptStage && startAddress==0x400) || (CorruptReadback && startAddress==0x500))
            values[2] ^= 1;
        return values;
    }

    public void WriteSingleRegister(ushort address, ushort value)
    {
        Writes.Add((address, value));
        registers[address] = value;
        if (Persistent && address == 0x0285)
        {
            registers[0x0285] = 0x52A1;
            registers[0x0280] = registers[0x0284];
            registers[0x0283] = (ushort)(registers.GetValueOrDefault((ushort)0x283)+1);
            for (int i = 0; i < registers[0x0280] * 6; i++)
                registers[(ushort)(0x0500+i)] = registers[(ushort)(0x0400+i)];
        }
        if (!Persistent && address == 0x0284)
        {
            registers[0x0280] = value;
            registers[0x0281] = 32;
        }
    }

    public void Set(ushort startAddress, params ushort[] values)
    {
        for (var index = 0; index < values.Length; index++)
        {
            registers[(ushort)(startAddress + index)] = values[index];
        }
    }
}

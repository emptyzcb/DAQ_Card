using IndustrialFieldDataAcquisitionTerminal;

const string source = """
void IO_Logic_Main(void)
{
    if (IO_DI_Level(INPUT_1) == 1)
    {
        IO_DO_Set(RELAY_1, 1);
        IO_DO_Set(RELAY_2, 1);
        IO_DO_Set(RELAY_3, 1);
        IO_DO_Set(RELAY_4, 1);
    }
    else
    {
        IO_DO_Set(RELAY_1, 0);
        IO_DO_Set(RELAY_2, 0);
        IO_DO_Set(RELAY_3, 0);
        IO_DO_Set(RELAY_4, 0);
    }
    if (IO_DI_Rising(INPUT_2))
    {
        IO_DO_Pulse(TRANSISTOR_1, 1000);
        IO_DO_Pulse(TRANSISTOR_2, 1000);
        IO_DO_Pulse(TRANSISTOR_3, 1000);
        IO_DO_Pulse(TRANSISTOR_4, 1000);
    }
    if (IO_DI_Level(INPUT_3) == 1)
    {
        IO_Delay(500);
        IO_AO_SetVoltage(5000);
    }
    if (IO_DI_Level(INPUT_4) == 1)
    {
        IO_AO_SetCurrent(12000);
    }
}
""";

var result = new IoLogicCompiler().Compile(source);
if (!result.Success)
{
    throw new InvalidOperationException(string.Join(Environment.NewLine, result.Errors));
}
if (result.Image is null || result.Image.ProgramSize == 0)
{
    throw new InvalidOperationException("IOCF v2 编译结果为空。");
}

var body = result.Image.Bytes.AsSpan(IoLogicBinaryFormat.BodyOffset);
var requiredOpcodes = new byte[]
{
    IoLogicOpcode.DoSet,
    IoLogicOpcode.DoPulse,
    IoLogicOpcode.AoSetVoltage,
    IoLogicOpcode.AoSetCurrent
};
foreach (var opcode in requiredOpcodes)
{
    if (!body.Contains(opcode))
    {
        throw new InvalidOperationException($"Compiled image is missing opcode 0x{opcode:X2}.");
    }
}

Console.WriteLine($"Logic compiler smoke test passed: {result.Image.ProgramSize} program bytes, {result.Image.Bytes.Length} image bytes.");

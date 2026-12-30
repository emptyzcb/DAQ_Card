using IndustrialFieldDataAcquisitionTerminal;
void Check(string name, string code) {
    var result = new IoLogicCompiler().Compile(code);
    if (!result.Success) throw new Exception(name+" "+string.Join(",",result.Errors));
    Console.WriteLine($"{name} compiled: {result.Image!.ProgramSize} ops, {result.Image.Bytes.Length} B");
}
string Outputs(int r1,int r2,int t1,int t2,int mA) => $"IO_DO_Set(RELAY_1,{r1}); IO_DO_Set(RELAY_2,{r2}); IO_DO_Set(TRANSISTOR_1,{t1}); IO_DO_Set(TRANSISTOR_2,{t2}); IO_AO_SetCurrent({mA*1000});";
string MainCode(string body) => "void IO_Logic_Main(void) { while (1) { "+body+" IO_Delay(10); } }";
Check("Ventilation",MainCode(
   "if (!IO_DI_Level(INPUT_1)) { "+Outputs(0,0,0,0,4)+" } "+
   "else { if (!IO_AI_Valid(3) || !IO_Current_Valid(1) || !IO_RS485_Valid(1)) { "+Outputs(0,1,0,0,4)+" } "+
   "else { if (!(IO_AI_Mv(3) > 2500)) { "+Outputs(0,0,0,0,4)+" } "+
   "else { if (IO_Current_uA(1) > 12000 || IO_RS485_Value(1,0) > 300) { "+Outputs(1,0,1,1,20)+" } "+
   "else { "+Outputs(1,0,1,0,12)+" } } } }"));
var allInputs = Enumerable.Range(1,8).Select(i=>$"IO_DI_Level(INPUT_{i})")
 .Concat(Enumerable.Range(3,4).Select(i=>$"(IO_AI_Valid({i}) && IO_AI_Mv({i}) > 1000)"))
 .Concat(Enumerable.Range(1,2).Select(i=>$"(IO_Current_Valid({i}) && IO_Current_uA({i}) > 10000)"))
 .Append("(IO_RS485_Valid(32) && IO_RS485_Value(32,15) > 55)");
Check("All input and output channels", MainCode("if ("+string.Join(" || ", allInputs)+") { "+ Outputs(1,1,1,1,20) + " } else { "+Outputs(0,0,0,0,4)+" }"));
Check("Modes and timed output","void IO_Mode_0_Callback(void){ if(IO_DI_Rising(INPUT_8)){IO_DO_Pulse(TRANSISTOR_2,500);} } void IO_Mode_15_Callback(void){ if(IO_Freq_Hz(INPUT_2) > 100) { IO_DO_Pulse(RELAY_2,200); } } "+MainCode("IO_SetMode(IO_GetExternalMode());IO_RunCurrentMode();"));
Check("Current cycle","void IO_Logic_Main(void) { IO_AO_BreathCurrent(4000,20000,10000); while(1) { IO_Delay(10); } }");

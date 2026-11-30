using System.Collections;
using System.Reflection;
using System.Windows.Forms;

internal static class Program {
[STAThread]
private static void Main() {
 var a=Assembly.Load("IndustrialFieldDataAcquisitionTerminal");
 var sensor=a.GetType("IndustrialFieldDataAcquisitionTerminal.Rs485SensorConfig",true)!;
 var channel=a.GetType("IndustrialFieldDataAcquisitionTerminal.EngineeringChannel",true)!;
 var dialog=a.GetType("IndustrialFieldDataAcquisitionTerminal.EngineeringDialog",true)!;
 var sensors=(IList)Activator.CreateInstance(typeof(List<>).MakeGenericType(sensor))!;
 sensors.Add(Activator.CreateInstance(sensor,new object[]{"温湿度",true,(byte)2,(byte)3,(ushort)768,(ushort)2,(ushort)500,19200,"None",1})!);
 sensors.Add(Activator.CreateInstance(sensor,new object[]{"光照",true,(byte)1,(byte)3,(ushort)0,(ushort)2,(ushort)500,4800,"None",1})!);
 var channels=(IList)Activator.CreateInstance(typeof(List<>).MakeGenericType(channel))!;
 object Make(string source,string name) => Activator.CreateInstance(channel,new object[]{source,name,"C",0d,1d,0d,1d,"x/10",true})!;
 channels.Add(Make("AD:0","模拟量")); channels.Add(Make("RS:0:2:03:768:0","温度")); channels.Add(Make("RS:1:1:03:0:0","光照湿度")); channels.Add(Make("RS:2:4:03:0:0","旧通道"));
 using var form=(Form)Activator.CreateInstance(dialog,new object[]{channels,sensors,(int?)0})!;
 var grid=(DataGridView)dialog.GetField("grid",BindingFlags.Instance|BindingFlags.NonPublic)!.GetValue(form)!;
 if(grid.Rows.Count!=2) throw new Exception($"Sensor 0 should display exactly two registers, got {grid.Rows.Count}");
 if(!grid.Rows.Cast<DataGridViewRow>().All(r=>((string)r.Tag!).StartsWith("RS:0:2:03:768:"))) throw new Exception("Wrong sensor exposed");
 grid.Rows[0].Cells["formula"].Value="x/100";
 dialog.GetMethod("Save",BindingFlags.NonPublic|BindingFlags.Instance)!.Invoke(form,null);
 var result=(IList)dialog.GetProperty("Result")!.GetValue(form)!;
 var source=channel.GetProperty("Source")!; var formula=channel.GetProperty("Formula")!;
 var map=result.Cast<object>().ToDictionary(x=>(string)source.GetValue(x)!,x=>(string)formula.GetValue(x)!);
 if(map.Count!=4 || map["RS:0:2:03:768:0"]!="x/100" || map["RS:1:1:03:0:0"]!="x/10" || map["AD:0"]!="x/10" || map["RS:2:4:03:0:0"]!="x/10") throw new Exception("Saving changed or removed another channel");
 using var second=(Form)Activator.CreateInstance(dialog,new object[]{channels,sensors,(int?)1})!;
 var grid2=(DataGridView)dialog.GetField("grid",BindingFlags.Instance|BindingFlags.NonPublic)!.GetValue(second)!;
 if(grid2.Rows.Count!=2 || !grid2.Rows.Cast<DataGridViewRow>().All(r=>((string)r.Tag!).StartsWith("RS:1:1:03:0:"))) throw new Exception("Second sensor displayed wrong rows");
 grid2.Rows[0].Cells["use"].Value=false;
 dialog.GetMethod("Save",BindingFlags.NonPublic|BindingFlags.Instance)!.Invoke(second,null);
 var result2=(IList)dialog.GetProperty("Result")!.GetValue(second)!;
 var keys2=result2.Cast<object>().Select(x=>(string)source.GetValue(x)!).ToHashSet();
 if(keys2.Contains("RS:1:1:03:0:0") || !keys2.Contains("RS:0:2:03:768:0") || !keys2.Contains("AD:0")) throw new Exception("Disabling a channel affected another sensor");
 using var all=(Form)Activator.CreateInstance(dialog,new object?[]{channels,sensors,null})!;
 var allGrid=(DataGridView)dialog.GetField("grid",BindingFlags.Instance|BindingFlags.NonPublic)!.GetValue(all)!;
 if(allGrid.Rows.Count!=13) throw new Exception("Global view must retain all channels and unmatched entries");
 using var editing=(Form)Activator.CreateInstance(dialog,new object[]{channels,sensors,(int?)0})!;
 editing.Show(); Application.DoEvents();
 var editGrid=(DataGridView)dialog.GetField("grid",BindingFlags.Instance|BindingFlags.NonPublic)!.GetValue(editing)!;
 editGrid.CurrentCell=editGrid.Rows[1].Cells["formula"]; editGrid.BeginEdit(true);
 ((TextBox)editGrid.EditingControl!).Text="x/10";
 dialog.GetMethod("Save",BindingFlags.NonPublic|BindingFlags.Instance)!.Invoke(editing,null);
 var edited=(IList)dialog.GetProperty("Result")!.GetValue(editing)!;
 var added=edited.Cast<object>().Single(x=>(string)source.GetValue(x)! == "RS:0:2:03:768:1");
 if((string)formula.GetValue(added)!="x/10") throw new Exception("Uncommitted formula or enable flag lost");
 using var reopened=(Form)Activator.CreateInstance(dialog,new object[]{edited,sensors,(int?)0})!;
 var reopenedGrid=(DataGridView)dialog.GetField("grid",BindingFlags.Instance|BindingFlags.NonPublic)!.GetValue(reopened)!;
 if(Convert.ToString(reopenedGrid.Rows[1].Cells["formula"].Value)!="x/10" || !Convert.ToBoolean(reopenedGrid.Rows[1].Cells["use"].Value)) throw new Exception("Saved formula was not restored");
 Console.WriteLine("PASS: sensor-specific dialog filters rows and preserves unrelated and obsolete formulas");
}
}

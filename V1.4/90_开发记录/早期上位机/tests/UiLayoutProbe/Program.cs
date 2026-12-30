using System.Reflection;
using System.Windows.Forms;

if (args.Length != 1)
{
    throw new ArgumentException("Expected application assembly path.");
}

var assembly = Assembly.Load("IndustrialFieldDataAcquisitionTerminal");
var formType = assembly.GetType("IndustrialFieldDataAcquisitionTerminal.MainForm", true)!;
using var form = (Form)Activator.CreateInstance(formType, nonPublic: true)!;
form.Show();
Application.DoEvents();

var splitField = formType.GetField("workspaceSplit", BindingFlags.Instance | BindingFlags.NonPublic)!;
var split = (SplitContainer)splitField.GetValue(form)!;
if (split.Panel2Collapsed || split.Panel2.Height < 120 || split.Panel1.Height < 300)
{
    throw new InvalidOperationException(
        $"Invalid workspace layout: top={split.Panel1.Height}, log={split.Panel2.Height}, collapsed={split.Panel2Collapsed}.");
}

Console.WriteLine($"UI layout probe passed: top={split.Panel1.Height}, log={split.Panel2.Height}.");
form.Close();

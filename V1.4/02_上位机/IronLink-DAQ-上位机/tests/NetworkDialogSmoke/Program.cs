using System.Reflection;

internal static class Program
{
    [STAThread]
    private static void Main()
    {
        Application.EnableVisualStyles();
        var type=Assembly.Load("IndustrialFieldDataAcquisitionTerminal").GetType("IndustrialFieldDataAcquisitionTerminal.MainForm",true)!;
        using var form=(Form)Activator.CreateInstance(type,nonPublic:true)!;
        form.Show(); Application.DoEvents();
        Exception? error=null; bool inspected=false;
        using var timer=new System.Windows.Forms.Timer { Interval=300 };
        timer.Tick += (_,_) => {
            var dialog=Application.OpenForms.Cast<Form>().FirstOrDefault(f=>f.Text=="查找设备与网络配置");
            if (dialog==null) return;
            try {
                var controls=Descendants(dialog).ToArray();
                foreach (var text in new[]{"查找板卡（无需连接）","刷新网卡","读取已连接板卡","使用选中地址连接"}) {
                    var control=controls.Single(c=>c.Text==text);
                    if (!control.Visible) throw new Exception(text+" must be visible");
                    for (var ancestor=control.Parent; ancestor!=null && ancestor!=dialog; ancestor=ancestor.Parent) {
                        var bounds=new Rectangle(ancestor.PointToClient(control.PointToScreen(Point.Empty)),control.Size);
                        if (!ancestor.ClientRectangle.Contains(bounds)) throw new Exception(text+" is clipped by "+ancestor.GetType().Name);
                    }
                }
                inspected=true;
            } catch(Exception ex) { error=ex; }
            finally { timer.Stop(); dialog.Close(); }
        };
        timer.Start(); type.GetMethod("ShowBoardNetworkDialog",BindingFlags.NonPublic|BindingFlags.Instance)!.Invoke(form,null);
        if (error!=null) throw error;
        if (!inspected) throw new Exception("The network dialog was not inspected.");
        Console.WriteLine("Offline discovery controls are visible and not clipped.");
    }
    private static IEnumerable<Control> Descendants(Control parent) {
        foreach (Control child in parent.Controls) { yield return child; foreach(var c in Descendants(child)) yield return c; }
    }
}

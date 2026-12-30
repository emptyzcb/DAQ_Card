using System.Net;
using System.Net.Sockets;
using System.Reflection;

internal static class Program
{
    [STAThread]
    private static void Main()
    {
        var listener=new TcpListener(IPAddress.Loopback,0); listener.Start();
        var port=((IPEndPoint)listener.LocalEndpoint).Port;
        var server=Task.Run(async () => {
            using (var socket=await listener.AcceptTcpClientAsync())
            using (var stream=socket.GetStream()) {
                var request=new byte[12]; await stream.ReadExactlyAsync(request); await Task.Delay(700);
            }
            using (var socket=await listener.AcceptTcpClientAsync().WaitAsync(TimeSpan.FromSeconds(15)))
            using (var stream=socket.GetStream()) {
                while (true) {
                    var request=new byte[12];
                    try { await stream.ReadExactlyAsync(request); } catch (EndOfStreamException) { break; }
                    if(request[7]!=3) throw new Exception("Reconnect must never replay writes.");
                    int count=(request[10]<<8)|request[11];
                    var response=new byte[9+count*2];
                    response[0]=request[0]; response[1]=request[1]; response[5]=(byte)(3+count*2);
                    response[6]=request[6]; response[7]=3; response[8]=(byte)(count*2);
                    await stream.WriteAsync(response);
                }
            }
            listener.Stop();
        });
        var formType=Assembly.Load("IndustrialFieldDataAcquisitionTerminal").GetType("IndustrialFieldDataAcquisitionTerminal.MainForm",true)!;
        using var form=(Form)Activator.CreateInstance(formType,nonPublic:true)!;
        const BindingFlags flags=BindingFlags.NonPublic|BindingFlags.Instance;
        form.Show(); Application.DoEvents();
        ((TextBox)formType.GetField("hostInput",flags)!.GetValue(form)!).Text="127.0.0.1";
        ((NumericUpDown)formType.GetField("ethernetPortInput",flags)!.GetValue(form)!).Value=port;
        var client=formType.GetField("client",flags)!.GetValue(form)!; var clientType=client.GetType();
        clientType.GetProperty("ReadTimeoutMs")!.SetValue(client,100);
        ((Task)clientType.GetMethod("OpenAsync")!.Invoke(client,new object[]{"127.0.0.1",port,(byte)1,CancellationToken.None})!).GetAwaiter().GetResult();
        formType.GetMethod("SetConnectedUi",flags)!.Invoke(form,new object[]{true});
        formType.GetMethod("StartPolling",flags)!.Invoke(form,null);
        var until=DateTime.UtcNow.AddSeconds(5);
        while(DateTime.UtcNow<until) {
            Application.DoEvents();
            if (!(bool)clientType.GetProperty("IsOpen")!.GetValue(client)! &&
                formType.GetField("pollTask",flags)!.GetValue(form)==null) break;
            Thread.Sleep(20);
        }
        Application.DoEvents();
        if ((bool)clientType.GetProperty("IsOpen")!.GetValue(client)! || formType.GetField("pollTask",flags)!.GetValue(form)!=null)
            throw new Exception("A timeout must close the client and stop polling.");
        var button=(Button)formType.GetField("connectButton",flags)!.GetValue(form)!;
        if (button.Text!="停止重连") throw new Exception("A link fault must offer cancellation of automatic reconnection.");
        var retry=(System.Windows.Forms.Timer)formType.GetField("reconnectTimer",flags)!.GetValue(form)!;
        if (!retry.Enabled) throw new Exception("A link fault must schedule automatic reconnection.");
        until=DateTime.UtcNow.AddSeconds(12);
        while(DateTime.UtcNow<until) {
            Application.DoEvents();
            if ((bool)clientType.GetProperty("IsOpen")!.GetValue(client)! &&
                formType.GetField("pollTask",flags)!.GetValue(form)!=null) break;
            Thread.Sleep(20);
        }
        if (!(bool)clientType.GetProperty("IsOpen")!.GetValue(client)! ||
            formType.GetField("pollTask",flags)!.GetValue(form)==null)
            throw new Exception("Reconnect must restore the prior polling session.");
        form.Close(); server.GetAwaiter().GetResult();
        Console.WriteLine("Timeout closes connection, reconnects, and resumes polling without replaying writes.");
    }
}

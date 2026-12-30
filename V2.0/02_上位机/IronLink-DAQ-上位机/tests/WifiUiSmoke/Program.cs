using System.Net;
using System.Net.Sockets;
using System.Reflection;
using System.Diagnostics;

internal static class Program
{
    private const BindingFlags Flags=BindingFlags.Instance | BindingFlags.NonPublic;
    static void Check(bool ok,string message){if(!ok)throw new Exception(message);}
    static void Pump(Func<bool> done,string message){
        var timer=Stopwatch.StartNew();
        while(!done()&&timer.ElapsedMilliseconds<8500){Application.DoEvents();Thread.Sleep(10);}
        Check(done(),message);
    }
    [STAThread]
    static void Main(string[] args){
        SynchronizationContext.SetSynchronizationContext(new WindowsFormsSynchronizationContext());
        var asm=Assembly.Load("IndustrialFieldDataAcquisitionTerminal");
        using(var dlg=(Form)Activator.CreateInstance(asm.GetType("IndustrialFieldDataAcquisitionTerminal.WifiConnectionDialog",true)!,"10.0.0.90")!){
            dlg.ShowInTaskbar=false; dlg.Opacity=0; dlg.Show(); Application.DoEvents();
            T Field<T>(string name) where T : Control => (T)(dlg.Controls.Find(name,true).SingleOrDefault() ?? throw new Exception("Missing "+name));
            Check(Field<TextBox>("wifiAddress").Text=="10.0.0.90","lost previous wireless endpoint");
            Check(Field<Button>("wifiDiscover").Enabled,"discovery inaccessible");
            var key=Field<TextBox>("wifiKey");
            key.Text="";
            Check(!Field<Button>("wifiSetup").Enabled,"configuration enabled without a key");
            var suffix=Field<TextBox>("wifiBoardId");
            suffix.Text="A0B2C3";
            key.Text="0123456789abcdef0123456789abcdef";
            var pass=Field<TextBox>("wifiApPassword");
            Check(key.UseSystemPasswordChar && pass.UseSystemPasswordChar && pass.ReadOnly,"password unmasked");
            Check(pass.Text=="68c0894f0ed452c59081","wrong direct password");
            Check(Field<Button>("wifiSetup").Enabled,"configuration unavailable");
            var endpoint=asm.GetType("IndustrialFieldDataAcquisitionTerminal.WifiEndpoint",true)!;
            var choices=Array.CreateInstance(endpoint,2);
            choices.SetValue(Activator.CreateInstance(endpoint,"IronLink-ABC123","192.168.1.34",true),0);
            choices.SetValue(Activator.CreateInstance(endpoint,"IronLink-123456","192.168.1.35",true),1);
            dlg.GetType().GetMethod("ShowResults",Flags)!.Invoke(dlg,new object[]{choices});
            var list=Field<ComboBox>("wifiResults");
            list.DroppedDown=false;
            Check(list.SelectedIndex==-1,"silently chose a board");
            list.SelectedIndex=1;
            Check(Field<TextBox>("wifiAddress").Text=="192.168.1.35" && suffix.Text=="123456","did not bind chosen board");
            dlg.GetType().GetMethod("ShowResults",Flags)!.Invoke(dlg,new object[]{Array.CreateInstance(endpoint,0)});
            Check(!list.Visible && list.Items.Count==0,"outdated search results remained visible");
            suffix.Text="A0B2C3";
            Check(Field<Button>("wifiConnect")==dlg.AcceptButton,"enter submits configuration");
            Field<Button>("wifiDirect").PerformClick();
            Check(Field<TextBox>("wifiAddress").Text.EndsWith(".1"),"direct IP unavailable");
            if(Environment.GetEnvironmentVariable("DAQ_WIFI_SCREENSHOT") is string target){
                using var bmp=new Bitmap(dlg.Width,dlg.Height);
                dlg.DrawToBitmap(bmp,dlg.ClientRectangle with {Width=dlg.Width,Height=dlg.Height});
                bmp.Save(Path.Combine(target,"wifi-access.png"));
            }
            key.Text="";
            Check(pass.Text.Length==0,"derived secret survived key removal");
            dlg.Close();
            Console.WriteLine("PASS WiFi onboarding, offline AP password, masking, read-only fallback, explicit write");
        }
        var dialogType=asm.GetType("IndustrialFieldDataAcquisitionTerminal.WifiSetupDialog",true)!;
        using(var dlg=(Form)Activator.CreateInstance(dialogType,"127.0.0.1","0123456789abcdef0123456789abcdef","A0B2C3")!){
            var submit=(Button)dlg.Controls.Find("wifiTrial",true).Single();
            var pass=(TextBox)dlg.Controls.Find("wifiRouterPassword",true).Single();
            Check(pass.UseSystemPasswordChar && pass.Text=="" && !submit.Enabled,"initial setup state");
            Check(((TextBox)dlg.Controls.Find("wifiRouterSsid",true).Single()).MaxLength>32 && pass.MaxLength>63,
                "oversized credentials would be silently truncated before validation");
            Check(dlg.AcceptButton!=submit,"enter submits setup without an explicit click");
            var statusType=asm.GetType("IndustrialFieldDataAcquisitionTerminal.WifiSetupStatus",true)!;
            void Status(string id,byte phase,bool store){
                var s=Activator.CreateInstance(statusType,id,phase,true,store,(byte)0,(uint)5,"192.168.4.1","192.168.1.70","实验室")!;
                dialogType.GetMethod("DisplayStatus",Flags)!.Invoke(dlg,new[]{s});
            }
            Status("A0B2C3",2,true);
            Check(!submit.Enabled,"another setup in progress");
            Status("A0B2C3",0,false);
            Check(!submit.Enabled,"storage unavailable");
            Status("A0B2C3",4,true);
            Check(submit.Enabled && pass.Text=="","successful status");
            Console.WriteLine("PASS setup masking, status, busy and unavailable NVS, deliberate submit");
        }
        var type=asm.GetType("IndustrialFieldDataAcquisitionTerminal.MainForm",true)!;
        using var form=(Form)Activator.CreateInstance(type,true)!;
        T Get<T>(string field)=>(T)type.GetField(field,Flags)!.GetValue(form)!;
        void Set(string name,object? value)=>type.GetField(name,Flags)!.SetValue(form,value);
        void Call(string name,params object[] args)=>type.GetMethod(name,Flags)!.Invoke(form,args);
        var root=Path.Combine(Path.GetTempPath(),"daq-wifi-ui-"+Guid.NewGuid().ToString("N"));
        var path=Path.Combine(root,"devices.json");
        var catalog=Activator.CreateInstance(asm.GetType(type.Namespace+".DeviceCatalog",true)!,path)!;
        Set("deviceCatalog",catalog);
        Set("selectedDeviceId",null);Set("workbenchSensors",null);
        Call("LoadDeviceCatalog");
        var profileType=asm.GetType(type.Namespace+".DeviceProfile",true)!;
        var profile=Activator.CreateInstance(profileType,Guid.NewGuid(),"test","DAQ-800","10.0.1.23",5599,(byte)7,250,"")!;
        var devices=Array.CreateInstance(profileType,1);devices.SetValue(profile,0);
        Call("SaveDevices",devices);
        form.ShowInTaskbar=false;form.Opacity=0;form.Show();Call("OpenDeviceWorkspace",profile);
        Application.DoEvents();
        var wifi=form.Controls.Find("wifiConnection",true).SingleOrDefault() as Button;
        Check(wifi is { Visible:true, Enabled:true },"Device header needs a discoverable WiFi entry");
        var connect=Get<Button>("connectButton");
        var host=Get<TextBox>("hostInput");
        var port=Get<NumericUpDown>("ethernetPortInput");
        var unit=Get<NumericUpDown>("slaveAddressInput");
        using var listener=new TcpListener(IPAddress.Loopback,5000);
        listener.Start();
        using var cancel=new CancellationTokenSource(TimeSpan.FromSeconds(25));
        var token=cancel.Token;
        int accepts=0;
        if(args is ["--gateway",string gateway]){
            using var parser=Process.Start(new ProcessStartInfo(gateway,"--stdio"){
                RedirectStandardInput=true,RedirectStandardOutput=true,UseShellExecute=false,CreateNoWindow=true
            })!;
            int submissions=0;
            var bridge=Task.Run(async()=>{
                for (int i=0;i<2;i++) {
                    using var socket=await listener.AcceptTcpClientAsync(token);
                    using var stream=socket.GetStream();
                    while(true){
                        var header=new byte[7];
                        try {await stream.ReadExactlyAsync(header,token);} catch(EndOfStreamException){break;}
                        var body=new byte[(header[4]<<8)+header[5]-1];
                        await stream.ReadExactlyAsync(body,token);
                        if(body is [0x44,1,0x45,2,..]) Interlocked.Increment(ref submissions);
                        Check(body[0]==0x44,"provisioning should not require STM32");
                        await parser.StandardInput.WriteLineAsync(Convert.ToHexString((byte[])[..header,..body]));
                        var line=await parser.StandardOutput.ReadLineAsync(token)?? throw new Exception("parser closed");
                        await stream.WriteAsync(Convert.FromHexString(line),token);
                    }
                }
                parser.StandardInput.Close();
                await parser.WaitForExitAsync(token);
            });
            using var wizard=(Form)Activator.CreateInstance(dialogType,"127.0.0.1","0123456789abcdef0123456789abcdef","A0B2C3")!;
            T Ui<T>(string n) where T:Control=>(T)wizard.Controls.Find(n,true).Single();
            SynchronizationContext.SetSynchronizationContext(new WindowsFormsSynchronizationContext());
            Control.CheckForIllegalCrossThreadCalls=true;
            wizard.Opacity=0;wizard.ShowInTaskbar=false;wizard.Show();
            var submit=Ui<Button>("wifiTrial");
            Pump(()=>submit.Enabled,"failed to read gateway in UI");
            var pass=Ui<TextBox>("wifiRouterPassword");
            Ui<TextBox>("wifiRouterSsid").Text="实验室";
            pass.Text="short";
            submit.PerformClick();
            Check(submissions==0 && Ui<Label>("wifiNotice").Text.Contains("8"),"bad password sent");
            pass.Text="caseSensitive123";
            submit.PerformClick();
            Check(!submit.Enabled,"submit still enabled");
            Pump(()=>submit.Enabled && Ui<Label>("wifiNotice").Text.Contains("已保存"),"no successful status in UI");
            Check(pass.Text=="" && submissions==1 && Ui<Button>("wifiUseRouter").Enabled,"wrong UI state");
            if(Environment.GetEnvironmentVariable("DAQ_WIFI_SCREENSHOT") is string target){
                using var bmp=new Bitmap(wizard.Width,wizard.Height);
                wizard.DrawToBitmap(bmp,new Rectangle(0,0,wizard.Width,wizard.Height));
                bmp.Save(Path.Combine(target,"wifi-setup.png"));
            }
            Ui<Button>("wifiUseRouter").PerformClick();
            Check(dialogType.GetProperty("ResultAddress")!.GetValue(wizard)?.ToString()=="192.168.1.63","handover not offered");
            wizard.Close();
            Control.CheckForIllegalCrossThreadCalls=false;
            Pump(()=>bridge.IsCompleted,"test server still connected");
            bridge.GetAwaiter().GetResult();
            Check(parser.ExitCode==0 && !File.ReadAllText(path).Contains("caseSensitive123"),"credential persisted");
            Console.WriteLine("PASS UI to ESP32 C protocol, read without STM32, reject invalid password, verify single submission, select new IP");
        }
        var server=Task.Run(async ()=>{
            for(int round=0;round<2;round++){
                using var s=await listener.AcceptTcpClientAsync(token);
                Interlocked.Increment(ref accepts);
                using var io=s.GetStream();
                while(true){
                    byte[] h=new byte[7];
                    try{await io.ReadExactlyAsync(h,token);}catch(EndOfStreamException){break;}
                    var p=new byte[h[5]-1];await io.ReadExactlyAsync(p,token);
                    Check(h[6]==1,"wireless unit id must not inherit Ethernet settings");
                    byte[] resp;
                    if(p is [68,0])resp=[68,0,..new byte[16]];
                    else {
                        Check(p[0]==3,"Unexpected wireless write");
                        int addr=p[2],count=p[4];
                        resp=new byte[2+count*2];resp[0]=3;resp[1]=(byte)(count*2);
                        if(p[1]==0)for(int i=0;i<count;i++){
                            int v=(addr+i) switch{7=>512,10=>3,16=>1234,17=>19999,_=>0};
                            resp[2+i*2]=(byte)(v>>8);resp[3+i*2]=(byte)v;
                        }
                    }
                    h[5]=(byte)(1+resp.Length);
                    await io.WriteAsync(h.Concat(resp).ToArray(),token);
                    if(round==0 && p[0]==3&&p[2]==0x77)break;
                }
            }
        });
        var input=new System.Windows.Forms.Timer{Interval=60};
        input.Tick+=(_,_)=>{
            if(Application.OpenForms.Cast<Form>().FirstOrDefault(x=>x.Name=="wifiConnectDialog") is not Form dlg)return;
            input.Stop();
            dlg.Controls.Find("wifiKey",true).Single().Text="0123456789abcdef0123456789abcdef";
            dlg.Controls.Find("wifiAddress",true).Single().Text="127.0.0.1";
            ((Button)dlg.AcceptButton!).PerformClick();
        };
        // A production WinForms/WPF message loop supplies this for UI continuations.
        SynchronizationContext.SetSynchronizationContext(new WindowsFormsSynchronizationContext());
        input.Start();wifi!.PerformClick();input.Dispose();
        Pump(()=>!Get<bool>("isConnecting")&&connect.Text.Contains("WiFi")&&Get<Button>("pollToggleButton").Enabled,"WiFi not connected");
        var tabs=Get<TabControl>("contentTabs");
        foreach(var (index,name) in new[]{(1,"rs485UploadButton"),(2,"downloadLogicButton"),(0,"pollToggleButton")}){
            tabs.SelectedIndex=index; Application.DoEvents();
            var btn=Get<Button>(name);
            Check(btn.Enabled,name+" disabled on WiFi");
        }
        Check(host.Text=="10.0.1.23"&&port.Value==5599&&unit.Value==7,"WiFi overwrote Ethernet");
        Check(File.ReadAllText(path).Contains("127.0.0.1"),"wireless endpoint not remembered");
        Get<Button>("pollToggleButton").PerformClick();
        Pump(()=>Volatile.Read(ref accepts)==2 && Get<DataGridView>("dataGrid").Rows.Cast<DataGridViewRow>()
            .Any(r=>Convert.ToString(r.Cells[2].Value)?.Contains("19999")==true),"WiFi polling did not resume after reconnect");
        Check(Get<Label>("activeDeviceLabel").Text.Contains("127.0.0.1"),"status shows wrong endpoint");
        Check(Get<string>("wirelessKey").Length==32,"lost wireless key during reconnect");
        Check(!File.ReadAllText(path).Contains("0123456789abcdef"),"wireless key saved to catalog");
        connect.PerformClick();Application.DoEvents();
        Check(connect.Text.Contains("以太网")&&host.Enabled&&port.Enabled&&unit.Enabled&&wifi.Enabled,"wired controls not restored");
        server.GetAwaiter().GetResult();
        Check(Get<string>("wirelessKey")=="" && Get<string?>("wirelessTarget")==null,"disconnect retained wireless context");

        // A device switch during the reconnect backoff must release the old target immediately.
        var other=Activator.CreateInstance(profileType,Guid.NewGuid(),"other","DAQ-800","10.0.1.24",5599,(byte)7,250,"")!;
        var all=Array.CreateInstance(profileType,2);
        all.SetValue(profile,0); all.SetValue(other,1);
        Call("SaveDevices",all);
        Set("wirelessTarget","127.0.0.1"); Set("wirelessKey","0123456789abcdef0123456789abcdef");
        Set("reconnectDeviceId",Get<Guid?>("selectedDeviceId"));
        var timer=Get<System.Windows.Forms.Timer>("reconnectTimer");
        timer.Start();
        Call("SetConnectedUi",false);
        Call("OpenDeviceWorkspace",other);
        Check(!timer.Enabled && wifi.Enabled && Get<string>("wirelessKey")=="" && host.Text=="10.0.1.24",
            "stale wireless reconnect carried over to the new device");
        Console.WriteLine("PASS WiFi entry, handshake, polling, reconnect, original register display, separate Ethernet settings");
    }
}

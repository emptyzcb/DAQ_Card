using System.Security.Cryptography;

namespace IndustrialFieldDataAcquisitionTerminal;

// This dialog owns a dedicated, short-lived C3 session. It cannot edit the
// Ethernet profile, take over polling, or send a command to the STM32.
internal sealed class WifiSetupDialog : WifiDialog
{
    private readonly string host,key;
    private readonly Label identity=LabelFor("读取板卡信息…",title:true);
    private readonly Label current=LabelFor("当前 WiFi   ·   等待读取");
    private readonly Label addresses=LabelFor("热点地址   —      局域网地址   —",true);
    private readonly TextBox ssid=new() {Name="wifiRouterSsid",MaxLength=128,PlaceholderText="填写 2.4 GHz WiFi 名称"};
    private readonly TextBox password=new() {Name="wifiRouterPassword",MaxLength=128,UseSystemPasswordChar=true,
        PlaceholderText="输入路由器密码，板卡不会回传密码"};
    private readonly CheckBox reveal=new() {AutoSize=true,Text="显示",Name="wifiRevealRouter"};
    private readonly Button read=ActionButton("wifiReadStatus","读取状态");
    private readonly Button submit=ActionButton("wifiTrial","试连并保存",true);
    private readonly Button router=ActionButton("wifiUseRouter","使用局域网地址");
    private readonly Button direct=ActionButton("wifiUseAp","使用热点地址");
    private readonly Button dismiss=ActionButton("wifiDismiss","返回");
    private WifiSetupStatus? status;
    private bool working;
    public string? ResultAddress {get;private set;}
    public string? ResultId {get;private set;}
    public bool UseRouter {get;private set;}

    public WifiSetupDialog(string address,string controlKey,string? expectedId)
    {
        host=address;key=controlKey;ResultId=expectedId;
        Text="路由器配网";
        Name="wifiSetupDialog";
        identity.Text=$"无线网关   ·   {host}";
        Row(Line(0,identity,read),10);
        Row(current,6);
        Row(addresses,12);
        Row(Line(2,direct,router,new Label{AutoSize=true}),20);
        Row(LabelFor("接入路由器",title:true),6);
        Row(LabelFor("支持 2.4 GHz 加密网络。建议先直连板卡热点，再更换路由器。",true),12);
        Row(Line(1,LabelFor("网络名称"),ssid),10);
        Row(Line(1,LabelFor("网络密码"),password,reveal),10);
        Row(LabelFor("试连成功后自动保存，约 30 秒未连上会恢复原参数。切网过程中可能短暂掉线。",true),12);
        Row(Notice,8);
        Row(Line(0,new Label{AutoSize=true},dismiss,submit),0);
        dismiss.DialogResult=DialogResult.Cancel;
        CancelButton=dismiss;
        direct.Click+=(_,_)=>SelectAddress(false);
        router.Click+=(_,_)=>SelectAddress(true);
        read.Click+=async (_,_)=>await ReadAsync();
        submit.Click+=async (_,_)=>await SaveAsync();
        reveal.CheckedChanged+=(_,_)=>password.UseSystemPasswordChar=!reveal.Checked;
        Shown+=async (_,_)=>await ReadAsync();
        UpdateButtons();
    }

    private void SelectAddress(bool useRouter)
    {
        if (working || status==null || useRouter && !status.Online) return;
        ResultAddress=useRouter ? status.RouterIp : status.AccessIp;
        UseRouter=useRouter;
        DialogResult=DialogResult.OK;
    }

    private void UpdateButtons()
    {
        read.Enabled=!working;
        bool ready=!working && status is {Busy:false};
        direct.Enabled=ready && status!.AccessIp!="0.0.0.0";
        router.Enabled=ready && status!.Online && status.RouterIp!="0.0.0.0";
        ssid.Enabled=password.Enabled=reveal.Enabled=submit.Enabled=ready && status!.CanStore;
    }

    private void DisplayStatus(WifiSetupStatus s)
    {
        if (!Active) return;
        if (ResultId!=null && ResultId!=s.BoardId)
            throw new ModbusException("板卡编号与选中的设备不一致，请返回重新选择。");
        ResultId=s.BoardId;
        status=s;
        identity.Text=$"IronLink-{s.BoardId}   ·   {host}";
        var network=string.IsNullOrEmpty(s.Ssid) ? "未设置" : s.Ssid;
        current.Text=s.Busy ? $"正在试连   {network}" :
            $"当前 WiFi   {network}     ·     {(s.Online?"已连接":"未连接")}";
        addresses.Text=$"热点地址   {s.AccessIp}       局域网地址   {(s.Online?s.RouterIp:"未获取")}";
        UpdateButtons();
        string reason=s.Reason==0 ? "" : $"（原因码 {s.Reason}）";
        var (text,color)=s.Phase switch
        {
            1 => ("板卡已收到参数，准备切换网络。",UiPalette.AccentText),
            2 => ("正在连接路由器并等待分配 IP 地址…",UiPalette.AccentText),
            3 => ("已取得 IP，正在确认连接稳定性…",UiPalette.AccentText),
            4 => (s.Online ? "已保存。电脑接入同一网络后可使用上方局域网地址。" :
                "参数已保存，路由器目前离线。仍可通过热点直连。",UiPalette.Green),
            5 => ($"试连超时{reason}，已恢复原参数。请核对网络名称、密码及 2.4 GHz 信号。",UiPalette.Warning),
            6 => ("存储校验失败，已恢复原参数。请检查板卡存储。",UiPalette.Red),
            _ => ("已确认板卡身份。只需查看地址时，无需重新填写密码。",UiPalette.Green)
        };
        if (!s.CanStore) {text="板卡存储不可用。当前可读取状态，已禁用写入。";color=UiPalette.Red;}
        Message(text,color);
    }

    private async Task<WifiSetupStatus> OpenAsync(ModbusTcpClient client,CancellationToken ct)
    {
        using var timeout=CancellationTokenSource.CreateLinkedTokenSource(ct);
        timeout.CancelAfter(3000);
        try
        {
            return await Task.Run(()=>client.OpenSetupAsync(host,ModbusTcpClient.WifiPort,key,timeout.Token),ct);
        }
        catch (OperationCanceledException) when (!ct.IsCancellationRequested)
        {
            throw new TimeoutException("读取超时，请检查电脑当前网络及板卡无线 IP。");
        }
    }

    private async Task ReadAsync()
    {
        if (working || !Active) return;
        working=true;
        status=null;
        UpdateButtons();
        Message("正在读取 ESP32 无线状态…");
        try
        {
            using var client=new ModbusTcpClient{ReadTimeoutMs=1600};
            var result=await OpenAsync(client,Life);
            OnUi(()=>
            {
                DisplayStatus(result);
                if (result.Busy) Message("板卡正在试连。稍后点击“读取状态”查看结果。",UiPalette.AccentText);
            });
        }
        catch (Exception e)
        {
            OnUi(()=>
            {
                current.Text="当前 WiFi   ·   未确认";
                addresses.Text="热点地址   —      局域网地址   —";
                Message("读取失败。"+e.GetBaseException().Message,UiPalette.Red);
            });
        }
        finally {OnUi(()=>{working=false;UpdateButtons();});}
    }

    private async Task SaveAsync()
    {
        if (working || !Active || status is not {Busy:false,CanStore:true} prior) return;
        string name=ssid.Text,secret=password.Text;
        try {WifiSetup.Validate(name,secret);}
        catch (ArgumentException e) {Message(e.Message,UiPalette.Red);return;}

        working=true;
        reveal.Checked=false;
        UpdateButtons();
        Message("正在确认目标板卡并提交试连。返回会停止查询，已提交的任务仍会继续。");
        var ct=Life;
        try
        {
            using var client=new ModbusTcpClient{ReadTimeoutMs=1600};
            var live=await OpenAsync(client,ct);
            ct.ThrowIfCancellationRequested();
            if (live.BoardId!=prior.BoardId || live.Busy || !live.CanStore || live.Token!=prior.Token)
                throw new ModbusException("板卡或配置状态已变化。请重新读取后再提交。");
            uint token;
            do { token=BitConverter.ToUInt32(RandomNumberGenerator.GetBytes(4)); }
            while (token==0 || token==live.Token);
            OnUi(password.Clear);
            await WifiProvision.RunAsync(live.BoardId,token,
                ()=>Task.Run(()=>client.BeginWifiSetup(live.BoardId,token,name,secret),ct),
                async cancel=>client.IsOpen
                    ? await Task.Run(client.ReadWifiSetup,cancel)
                    : await OpenAsync(client,cancel),
                result=>OnUi(()=>DisplayStatus(result)),ct);
        }
        catch (Exception e)
        {
            OnUi(()=>
            {
                status=null;
                Message(e.Message,UiPalette.Red);
            });
        }
        finally {OnUi(()=>{working=false;UpdateButtons();});}
    }
}

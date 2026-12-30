using System.Net;
using System.Net.Sockets;
using System.Text.RegularExpressions;

namespace IndustrialFieldDataAcquisitionTerminal;

internal abstract class WifiDialog : Form
{
    private readonly TableLayoutPanel body = new()
    {
        AutoSize = true, AutoSizeMode = AutoSizeMode.GrowAndShrink, Padding = new Padding(22,18,22,18),
        ColumnCount = 1, RowCount = 0, Dock = DockStyle.Top
    };
    private readonly CancellationTokenSource lifetime = new();
    protected CancellationToken Life { get; }
    protected bool Active => !IsDisposed && !Disposing && !Life.IsCancellationRequested;
    protected readonly Label Notice = LabelFor("",true);
    protected WifiDialog()
    {
        Life = lifetime.Token;
        Font = UiPalette.BodyFont;
        BackColor = UiPalette.Surface;
        ForeColor = UiPalette.Ink;
        StartPosition = FormStartPosition.CenterParent;
        FormBorderStyle = FormBorderStyle.FixedDialog;
        MinimizeBox = MaximizeBox = ShowInTaskbar = false;
        AutoScaleMode = AutoScaleMode.Font;
        AutoScroll = true;
        Controls.Add(body);
        Notice.Name = "wifiNotice";
        Notice.UseMnemonic = false;
        Notice.MinimumSize = new Size(530, 38);
        Notice.MaximumSize = new Size(540, 0);
    }

    protected override void OnLoad(EventArgs e)
    {
        base.OnLoad(e);
        Fit();
    }

    protected void Fit()
    {
        var work = Screen.FromControl(Owner ?? this).WorkingArea;
        MaximumSize = new Size(work.Width - 24, work.Height - 24);
        var wanted = body.GetPreferredSize(Size.Empty);
        ClientSize = new Size(wanted.Width + (wanted.Height > work.Height-78 ? SystemInformation.VerticalScrollBarWidth+4 : 0),wanted.Height);
        if (Visible && Bottom > work.Bottom - 12) Top = Math.Max(work.Top+12, work.Bottom-Height-12);
    }

    protected static Label LabelFor(string text, bool muted=false, bool title=false) => new()
    {
        Text = text, AutoSize = true, MaximumSize = new Size(540,0), UseMnemonic = false,
        ForeColor = muted ? UiPalette.Muted : UiPalette.Ink,
        Font = title ? UiPalette.CardTitleFont : muted ? UiPalette.MetaFont : UiPalette.BodyFont
    };
    protected static Button ActionButton(string name,string text,bool primary=false)
    {
        var button = new Button { Name = name, Text = text, AutoSize = true,
            Padding = new Padding(6,0,6,0), MinimumSize = new Size(84,35) };
        UiPalette.StyleButton(button,primary:primary);
        return button;
    }

    protected void Row(Control c,int bottom=8)
    {
        c.Margin = new Padding(0,0,0,bottom);
        c.Anchor = AnchorStyles.Left | AnchorStyles.Right;
        body.RowStyles.Add(new RowStyle(SizeType.AutoSize));
        body.Controls.Add(c,0,body.RowCount++);
    }
    protected static TableLayoutPanel Line(int expand, params Control[] fields)
    {
        var line = new TableLayoutPanel { AutoSize = true, AutoSizeMode=AutoSizeMode.GrowAndShrink,
            ColumnCount=fields.Length,RowCount=1,MinimumSize=new Size(540,0),Margin=Padding.Empty };
        for (int i=0;i<fields.Length;i++)
        {
            var c=fields[i];
            c.Margin = new Padding(i==0 ? 0 : 9,0,0,0);
            c.Anchor = i==expand ? AnchorStyles.Left | AnchorStyles.Right : AnchorStyles.Left;
            line.ColumnStyles.Add(i==expand ? new ColumnStyle(SizeType.Percent,100) : new ColumnStyle(SizeType.AutoSize));
            line.Controls.Add(c,i,0);
        }
        return line;
    }

    // A WinForms dialog can be hosted in WPF or run inside another modal
    // message loop. Completion callbacks must always use the owning HWND.
    protected void OnUi(Action update)
    {
        if (!Active || !IsHandleCreated) return;
        if (!InvokeRequired) { update(); return; }
        try { Invoke((Action)(()=>{ if (Active) update(); })); }
        catch (InvalidOperationException) when (!Active || !IsHandleCreated) { }
    }

    protected void Message(string text,Color? color=null)
    {
        if (!Active) return;
        Notice.Text=text;
        Notice.ForeColor=color ?? UiPalette.Muted;
        Fit();
    }
    protected override void OnFormClosed(FormClosedEventArgs e)
    {
        lifetime.Cancel();
        base.OnFormClosed(e);
    }
    protected override void Dispose(bool disposing)
    {
        if (disposing && !IsDisposed) { lifetime.Cancel(); lifetime.Dispose(); }
        base.Dispose(disposing);
    }
}

internal sealed class WifiConnectionDialog : WifiDialog
{
    private readonly TextBox host = new() { Name="wifiAddress", MaxLength=15, PlaceholderText="板卡无线 IPv4 地址" };
    private readonly TextBox key = new() { Name="wifiKey",UseSystemPasswordChar=true,MaxLength=64,
        PlaceholderText="留空可只读采集，控制和配网需要密钥" };
    private readonly TextBox board = new() { Name="wifiBoardId",PlaceholderText="例如 A0B2C3", MaxLength=15,Width=134,
        CharacterCasing=CharacterCasing.Upper };
    private readonly TextBox password = new() { Name="wifiApPassword",ReadOnly=true,
        UseSystemPasswordChar=true,TabStop=false,BackColor=UiPalette.SurfaceMuted };
    private readonly ComboBox devices = new() { Name="wifiResults", DropDownStyle=ComboBoxStyle.DropDownList, Visible=false };
    private readonly Button search=ActionButton("wifiDiscover","查找板卡");
    private readonly Button setup=ActionButton("wifiSetup","路由器配网");
    private readonly Button connect=ActionButton("wifiConnect","连接 WiFi",true);
    private readonly CheckBox reveal = new() { AutoSize=true,Text="显示",Name="wifiRevealAp" };
    private string? selectedId;
    private bool choosing;

    public string Host => host.Text.Trim();
    public string Key => key.Text.Trim().ToLowerInvariant();

    public WifiConnectionDialog(string savedHost)
    {
        Name="wifiConnectDialog";
        Text="WiFi 接入";
        var direct=ActionButton("wifiDirect","直连地址");
        var import=ActionButton("wifiImportKey","导入密钥");
        var cancel=ActionButton("wifiCancel","取消");
        cancel.DialogResult=DialogResult.Cancel;
        host.Text=savedHost;
        Row(Line(0,LabelFor("板卡无线地址",title:true),LabelFor("TCP 5000   ·   Unit ID 1",true)),6);
        Row(Line(0,host,direct,search));
        Row(devices);
        Row(LabelFor("已在同一局域网时点击“查找板卡”。电脑已连接板卡热点时点击“直连地址”。",true),16);
        Row(LabelFor("控制密钥",title:true),6);
        Row(Line(0,key,import));
        Row(LabelFor("导入本板 control.local.h 或填入 32 位密钥。上位机只记住连接成功的地址。",true),16);
        Row(LabelFor("首次直连",title:true),5);
        Row(LabelFor("在 Windows 的 WiFi 列表找到 IronLink-XXXXXX，填入末尾 6 位编号，查看热点密码。",true),8);
        Row(Line(3,LabelFor("热点编号"),board,LabelFor("热点密码"),password,reveal),10);
        Row(Notice,6);
        Row(Line(1,setup,new Label{AutoSize=true},cancel,connect),0);
        AcceptButton=connect;
        CancelButton=cancel;

        key.TextChanged+=(_,_)=>RefreshPassword();
        board.TextChanged+=(_,_)=>RefreshPassword();
        reveal.CheckedChanged+=(_,_)=>password.UseSystemPasswordChar=!reveal.Checked;
        host.TextChanged+=(_,_)=>
        {
            if (!choosing) { selectedId=null; devices.SelectedIndex=-1; }
        };
        direct.Click+=(_,_)=>{
            host.Text=WifiDiscovery.DirectAddress();
            selectedId=null;
            devices.SelectedIndex=-1;
            Message("保持电脑连接本板热点。可直接连接采集，或选择“路由器配网”。");
        };
        import.Click+=(_,_)=>ImportKey();
        search.Click+=async (_,_)=>await Discover();
        devices.SelectedIndexChanged+=(_,_)=>{
            if (devices.SelectedItem is not WifiEndpoint item) return;
            choosing=true;
            try
            {
                host.Text=item.Address;
                selectedId=WifiSetup.Id(item.Name);
                board.Text=selectedId;
            }
            finally { choosing=false; }
        };
        connect.Click+=(_,_)=>{if (ValidInput()) DialogResult=DialogResult.OK;};
        setup.Click+=(_,_)=>{
            if (!ValidInput() || !ModbusTcpClient.ValidWifiKey(Key)) return;
            string? expected=selectedId;
            if (board.Text.Trim().Length>0)
            {
                try { expected=WifiSetup.Id(board.Text); }
                catch (ArgumentException ex) { Message(ex.Message,UiPalette.Red); board.Focus(); return; }
                if (selectedId!=null && selectedId!=expected)
                {
                    Message("热点编号和选中的板卡不一致，请重新选择。",UiPalette.Red);
                    return;
                }
            }
            using var dialog=new WifiSetupDialog(Host,Key,expected);
            if (dialog.ShowDialog(this)==DialogResult.OK && dialog.ResultAddress is string address)
            {
                host.Text=address;
                board.Text=dialog.ResultId;
                selectedId=dialog.ResultId;
                Message(dialog.UseRouter ? "已填入局域网地址。请将电脑连接到相同网络，再点击“连接 WiFi”。" :
                    "已填入热点地址。请将电脑连接到本板热点，再点击“连接 WiFi”。",UiPalette.Green);
            }
        };
        key.Text=FindLocalKey();
        RefreshPassword();
        Notice.Text=key.Text.Length!=0 ? "已加载工程密钥。切换板卡时请确认它使用同一把密钥。" :
            "首次使用请先导入密钥，按上方提示连接热点。无需更改电脑 IP。";
        Shown+=(_,_)=>{host.Focus();host.SelectAll();};
    }

    private void RefreshPassword()
    {
        reveal.Checked=false;
        setup.Enabled=ModbusTcpClient.ValidWifiKey(Key);
        try { password.Text=WifiSetup.AccessPassword(Key,board.Text); }
        catch (ArgumentException) {password.Clear();}
        reveal.Enabled=password.Text.Length!=0;
    }

    private bool ValidInput()
    {
        if (!IPAddress.TryParse(Host,out var ip) || ip.AddressFamily!=AddressFamily.InterNetwork ||
            ip.ToString()!=Host || ip.GetAddressBytes()[0] is 0 or >=224)
        {
            Message("请先填写板卡无线 IPv4 地址，或选择“直连地址”。",UiPalette.Red);host.Focus();return false;
        }
        if (Key.Length!=0 && !ModbusTcpClient.ValidWifiKey(Key))
        {
            Message("控制密钥应为 32 位十六进制字符。只读采集可留空。",UiPalette.Red);key.Focus();return false;
        }
        return true;
    }

    private async Task Discover()
    {
        search.Enabled=false;
        ClearResults();
        Message("正在当前局域网查找 IronLink 板卡…");
        try
        {
            var ct=Life;
            var results=await Task.Run(()=>WifiDiscovery.FindAsync(ct),ct);
            OnUi(()=>ShowResults(results));
        }
        catch (OperationCanceledException) when (!Active) { }
        catch (Exception ex) { OnUi(()=>Message("查找失败。"+ex.Message,UiPalette.Red)); }
        finally { OnUi(()=>search.Enabled=true); }
    }

    private void ClearResults()
    {
        devices.Visible=false;
        devices.Items.Clear();
        selectedId=null;
    }

    private void ShowResults(WifiEndpoint[] results)
    {
        ClearResults();
        if (results.Length==0)
        {
            Message("没有收到发现响应。请确认电脑所在网络、无线固件版本，或手动填写板卡 IP。",UiPalette.Warning);
            return;
        }
        devices.Items.AddRange(results);
        devices.Visible=true;
        if (results.Length==1) devices.SelectedIndex=0;
        Message(results.Length==1 ? "已填入板卡地址。请核对热点编号后再连接。" :
            $"发现 {results.Length} 个无线地址，请从列表中选择板卡。",UiPalette.Green);
        if (results.Length>1) devices.DroppedDown=true;
    }

    private void ImportKey()
    {
        using var picker=new OpenFileDialog { Title="选择当前板卡的控制密钥", FileName="control.local.h",
            Filter="控制密钥 (control.local.h)|control.local.h|头文件 (*.h)|*.h",RestoreDirectory=true };
        if (picker.ShowDialog(this)!=DialogResult.OK) return;
        var value=ReadKey(picker.FileName);
        if (value.Length==0) {Message("未读取到有效的 IRONLINK_KEY，请检查所选头文件。",UiPalette.Red);return;}
        key.Text=value;
        Message("控制密钥已导入。本窗口关闭后不会写入工程。",UiPalette.Green);
    }

    private static string ReadKey(string path)
    {
        try
        {
            if (!File.Exists(path) || new FileInfo(path).Length>4096) return "";
            var match=Regex.Match(File.ReadAllText(path),"(?m)^\\s*#define\\s+IRONLINK_KEY\\s+\"([a-f0-9]{32})\"");
            return match.Success ? match.Groups[1].Value : "";
        }
        catch (Exception ex) when (ex is IOException or UnauthorizedAccessException) {return "";}
    }
    private static string FindLocalKey()
    {
        var location=new DirectoryInfo(AppContext.BaseDirectory);
        for (int level=0;location!=null && level<7;++level,location=location.Parent)
        {
            if (location.Name=="IronLink-DAQ-上位机" && location.Parent!=null)
                return ReadKey(Path.Combine(location.Parent.FullName,"WIFI_code","main","control.local.h"));
        }
        return "";
    }
}

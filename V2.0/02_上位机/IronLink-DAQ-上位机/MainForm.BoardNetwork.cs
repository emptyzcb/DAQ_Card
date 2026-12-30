using System.Net;
using System.Net.NetworkInformation;

namespace IndustrialFieldDataAcquisitionTerminal;

internal sealed partial class MainForm
{
    private void ShowBoardNetworkDialog()
    {
        using var dialog = new Form { Text=client.IsWifi ? "有线网口配置（不修改 WiFi 地址）" : "查找设备与网络配置", StartPosition=FormStartPosition.CenterParent,
            ClientSize=new Size(800,590), MinimumSize=new Size(720,540), BackColor=UiPalette.Surface };
        var layout=new TableLayoutPanel { Dock=DockStyle.Fill, ColumnCount=1, RowCount=7, Padding=new Padding(18) };
        layout.RowStyles.Add(new RowStyle(SizeType.Absolute,38)); layout.RowStyles.Add(new RowStyle(SizeType.Absolute,44));
        layout.RowStyles.Add(new RowStyle(SizeType.Percent,100)); layout.RowStyles.Add(new RowStyle(SizeType.Absolute,90));
        layout.RowStyles.Add(new RowStyle(SizeType.Absolute,52)); layout.RowStyles.Add(new RowStyle(SizeType.Absolute,46));
        layout.RowStyles.Add(new RowStyle(SizeType.Absolute,35));
        var description=new Label { Dock=DockStyle.Fill, Text="忘记 IP？选择连接板卡的网卡并查找，无需先连接；仅限同一局域网。", ForeColor=UiPalette.Muted };
        layout.Controls.Add(description,0,0);
        var searchBar=new FlowLayoutPanel { Dock=DockStyle.Fill, WrapContents=false };
        var adapters=new ComboBox { DropDownStyle=ComboBoxStyle.DropDownList, Width=210 };
        adapters.Items.AddRange(BoardNetworkService.Interfaces()); if (adapters.Items.Count>0) adapters.SelectedIndex=0;
        var search=new Button { Text="查找板卡（无需连接）", AutoSize=true }; UiPalette.StyleButton(search,true);
        var refreshAdapters=new Button { Text="刷新网卡",AutoSize=true }; UiPalette.StyleButton(refreshAdapters);
        var readConnected=new Button { Text="读取已连接板卡",AutoSize=true }; UiPalette.StyleButton(readConnected);
        searchBar.Controls.AddRange(new Control[] { new Label { Text="电脑网卡",AutoSize=true,Margin=new Padding(0,8,8,0) },adapters,refreshAdapters,search,readConnected });
        layout.Controls.Add(searchBar,0,1);
        var devices=new ListBox { Dock=DockStyle.Fill, IntegralHeight=false }; layout.Controls.Add(devices,0,2);
        var fields=new TableLayoutPanel { Dock=DockStyle.Fill, ColumnCount=4, RowCount=2, Padding=new Padding(0,8,0,0) };
        for (int i=0;i<4;i++) fields.ColumnStyles.Add(new ColumnStyle(SizeType.Percent,25));
        var ip=new NetworkConfigTextBox { Dock=DockStyle.Fill }; var mask=new NetworkConfigTextBox { Dock=DockStyle.Fill };
        var gateway=new NetworkConfigTextBox { Dock=DockStyle.Fill }; var port=new NetworkConfigTextBox { Dock=DockStyle.Fill };
        string[] labels={"板卡 IP","子网掩码","网关（无网关填 0.0.0.0）","TCP 端口"};
        var inputs=new[] {ip,mask,gateway,port};
        for(int i=0;i<4;i++) { fields.Controls.Add(new Label { Text=labels[i],Dock=DockStyle.Fill },i,0); fields.Controls.Add(inputs[i],i,1); }
        layout.Controls.Add(fields,0,3);
        var actions=new FlowLayoutPanel { Dock=DockStyle.Fill, WrapContents=false };
        var apply=new Button { Text="保存并重启板卡",AutoSize=true }; var defaults=new Button { Text="填入默认地址",AutoSize=true };
        var useSelected=new Button { Text="使用选中地址连接",AutoSize=true };
        UiPalette.StyleButton(apply,true); UiPalette.StyleButton(defaults); UiPalette.StyleButton(useSelected);
        actions.Controls.AddRange(new Control[]{apply,defaults,useSelected}); layout.Controls.Add(actions,0,4);
        var status=new Label { Dock=DockStyle.Fill, Text="请先查找并选择板卡。",ForeColor=UiPalette.Muted };
        layout.Controls.Add(status,0,5);
        layout.Controls.Add(new Label { Dock=DockStyle.Fill, Text="配置指令在局域网内未加密，请仅在可信网络中使用。",ForeColor=UiPalette.Muted },0,6);
        dialog.Controls.Add(layout);
        devices.SelectedIndexChanged += (_,_) => { if (devices.SelectedItem is not BoardNetworkDevice d) return;
            ip.Text=d.Address.ToString(); mask.Text=d.Mask.ToString(); gateway.Text=d.Gateway.ToString(); port.Text=d.Port.ToString(); };
        defaults.Click += (_,_) => { ip.Text="192.168.1.10"; mask.Text="255.255.255.0"; gateway.Text="192.168.1.1"; port.Text="5000"; };
        void RefreshAdapterList() {
            try {
                var previous=adapters.SelectedItem as BoardNetworkInterface;
                var current=BoardNetworkService.Interfaces();
                var selected=BoardNetworkService.SelectInterface(current,previous);
                adapters.Items.Clear(); adapters.Items.AddRange(current);
                if (selected!=null) adapters.SelectedItem=selected;
                else status.Text="没有可用的 IPv4 网卡，请检查 USB 网口、网线及电脑网卡状态。";
            } catch (NetworkInformationException ex) { status.Text="读取网卡信息失败："+ex.Message; }
        }
        refreshAdapters.Click += (_,_) => RefreshAdapterList();
        NetworkAddressChangedEventHandler addressChanged = (_,_) => {
            if (dialog.IsDisposed || !dialog.IsHandleCreated) return;
            try { dialog.BeginInvoke((Action)(() => { if (!dialog.IsDisposed) RefreshAdapterList(); })); }
            catch (InvalidOperationException) { }
        };
        NetworkChange.NetworkAddressChanged += addressChanged;
        dialog.FormClosed += (_,_) => NetworkChange.NetworkAddressChanged -= addressChanged;
        useSelected.Click += (_,_) => {
            if (devices.SelectedItem is not BoardNetworkDevice d) { status.Text="请先查找并选中板卡。"; return; }
            var conflict=BoardNetworkService.FindLocalConflict(d.Address,BoardNetworkService.LocalAddresses());
            if (conflict!=null) { MessageBox.Show(dialog,conflict,"IP 地址冲突",MessageBoxButtons.OK,MessageBoxIcon.Warning); return; }
            if (client.IsOpen) Disconnect(); hostInput.Text=d.Address.ToString(); ethernetPortInput.Value=d.Port;
            var message="已选择板卡地址，请点击连接以太网。";
            if (selectedDeviceId is Guid id) {
                if (!SyncDeviceEndpointAfterBoardChange(id,d.Address.ToString(),d.Port)) {
                    message="连接地址已更新，但“我的设备”档案未保存，请检查设备档案。";
                    MessageBox.Show(dialog,message+"\n"+deviceInfo.Text,"设备档案未更新",MessageBoxButtons.OK,MessageBoxIcon.Warning);
                } else if (workbenchSensors is not null) message="设备地址已更新，请保存工程以保留修改。";
                else message="设备地址已更新，请点击连接以太网。";
            }
            dialog.Close(); SetStatus(message);
        };
        BoardNetworkDevice? tcpDevice=null;
        void Busy(bool busy) { search.Enabled=!busy; readConnected.Enabled=!busy; apply.Enabled=!busy; useSelected.Enabled=!busy; refreshAdapters.Enabled=!busy; adapters.Enabled=!busy; }
        search.Click += async (_,_) => {
            RefreshAdapterList();
            if (adapters.SelectedItem is not BoardNetworkInterface adapter) { status.Text="请先选择网卡。"; return; }
            Busy(true); status.Text="正在查找设备…";
            try { var result=await BoardNetworkService.DiscoverAsync(adapter.Address,CancellationToken.None);
                if (dialog.IsDisposed) return; tcpDevice=null; devices.Items.Clear(); devices.Items.AddRange(result);
                if (result.Length>0) devices.SelectedIndex=0;
                status.Text=result.Length>0 ? $"找到 {result.Length} 台板卡；选择后可直接使用地址连接。" : "未发现板卡：请检查所选网卡、网线、防火墙和板卡固件版本。";
            } catch(System.Net.Sockets.SocketException ex) when (ex.SocketErrorCode==System.Net.Sockets.SocketError.AddressNotAvailable) {
                if (!dialog.IsDisposed) { RefreshAdapterList(); status.Text="所选网卡地址已失效，请检查 USB 网口并重新查找。"; }
            } catch(Exception ex) { if (!dialog.IsDisposed) status.Text="查找失败："+ex.Message; }
            finally { if (!dialog.IsDisposed) Busy(false); }
        };
        readConnected.Click += async (_,_) => {
            if (!client.IsOpen) { status.Text="请先连接板卡，再读取配置。"; return; }
            Busy(true); status.Text="正在读取当前连接板卡…";
            try {
                var response=await Task.Run(() => client.TransactCustom(0x42,1,Array.Empty<byte>(),30,3000));
                if (response[3]!=0) throw new InvalidOperationException("板卡不支持网络配置或拒绝请求。");
                var d=new BoardNetworkDevice(response[4..16],new IPAddress(response[16..20]),new IPAddress(response[20..24]),
                    new IPAddress(response[24..28]),(response[28]<<8)|response[29]);
                var backupInfo="备份状态未确认（固件可能不支持检查）。";
                try {
                    var backup=await Task.Run(() => client.TransactCustom(0x42,3,Array.Empty<byte>(),4,3000));
                    backupInfo=backup[3]==0 ? "双区备份正常。" : backup[3]==3 ? "警告：双区备份不完整。" : backupInfo;
                } catch(Exception) { /* Older firmware may not implement the backup status command. */ }
                if (dialog.IsDisposed) return; tcpDevice=d; devices.Items.Clear(); devices.Items.Add(d); devices.SelectedIndex=0;
                status.Text="已读取板卡参数。"+backupInfo+" 修改后请点击保存。";
            } catch(Exception ex) { if (!dialog.IsDisposed) status.Text="读取失败："+ex.Message; }
            finally { if (!dialog.IsDisposed) Busy(false); }
        };
        apply.Click += async (_,_) => {
            if (devices.SelectedItem is not BoardNetworkDevice device) { status.Text="请选择目标设备。"; return; }
            var adapter=adapters.SelectedItem as BoardNetworkInterface;
            var useTcp=ReferenceEquals(device,tcpDevice) && client.IsOpen;
            var activeProfile=deviceSnapshot?.Devices.FirstOrDefault(p => p.Id==selectedDeviceId);
            var syncDeviceId=activeProfile!=null && (useTcp ||
                BoardNetworkService.MatchesEndpoint(activeProfile.Host,activeProfile.Port,device) ||
                BoardNetworkService.MatchesEndpoint(hostInput.Text,(int)ethernetPortInput.Value,device))
                ? activeProfile.Id : (Guid?)null;
            if (!useTcp && adapter==null) { status.Text="请先选择网卡。"; return; }
            if (!IPAddress.TryParse(ip.Text,out var address) || !IPAddress.TryParse(mask.Text,out var subnet) ||
                !IPAddress.TryParse(gateway.Text,out var gw) || !int.TryParse(port.Text,out var tcpPort)) { status.Text="请输入有效的 IP、掩码、网关和端口。"; return; }
            string? problem;
            try { problem=BoardNetworkService.ValidateForLocalMachine(address,subnet,gw,tcpPort); }
            catch (Exception ex) { status.Text="无法检查本机网卡地址："+ex.Message; return; }
            if (problem!=null) { status.Text=problem; MessageBox.Show(dialog,problem,"网络参数无效",MessageBoxButtons.OK,MessageBoxIcon.Warning); return; }
            if (MessageBox.Show(dialog,$"确定修改设备 {Convert.ToHexString(device.Id)} 的网络参数？\n板卡保存后会重启，当前连接将中断。", "确认修改",MessageBoxButtons.OKCancel,MessageBoxIcon.Warning)!=DialogResult.OK) return;
            Busy(true); status.Text="正在保存配置，请勿断电…";
            try {
                BoardNetworkSaveResult saveResult;
                if (useTcp) {
                    var payload=new byte[14]; address.GetAddressBytes().CopyTo(payload,0); subnet.GetAddressBytes().CopyTo(payload,4);
                    gw.GetAddressBytes().CopyTo(payload,8); payload[12]=(byte)(tcpPort>>8); payload[13]=(byte)tcpPort;
                    var response=await Task.Run(() => client.TransactCustom(0x42,2,payload,4,20000)); saveResult=BoardNetworkService.DecodeSaveStatus(response[3]);
                } else saveResult=await BoardNetworkService.ApplyAsync(adapter!.Address,device,address,subnet,gw,tcpPort,CancellationToken.None);
                if (dialog.IsDisposed) return;
                if (saveResult==BoardNetworkSaveResult.Failed) {
                    status.Text="写入失败：请重新读取地址和备份状态，确认后再操作。";
                    MessageBox.Show(dialog,"板卡拒绝配置或写入失败。请重新读取当前地址和备份状态；不要假定两份配置仍然完整。","网络配置写入失败",MessageBoxButtons.OK,MessageBoxIcon.Warning);
                    return;
                }
                if (saveResult==BoardNetworkSaveResult.Degraded)
                    MessageBox.Show(dialog,"新地址可能已经生效，但板卡只确认写入一份，双备份不完整。请检查板卡，勿将此状态用于正式交付。","网络配置备份异常",MessageBoxButtons.OK,MessageBoxIcon.Warning);
                // The old TCP socket survives briefly after reset and TcpClient.Connected can be stale.
                // Close it and retain the acknowledged new target even if verification is delayed.
                if (client.IsOpen) Disconnect();
                hostInput.Text=address.ToString(); ethernetPortInput.Value=tcpPort;
                var profileNote="";
                if (syncDeviceId is Guid id) {
                    if (!SyncDeviceEndpointAfterBoardChange(id,address.ToString(),tcpPort)) {
                        profileNote="板卡已确认更改，但设备档案保存失败，请在“我的设备”中检查。";
                        MessageBox.Show(dialog,profileNote+"\n"+deviceInfo.Text,"设备档案未更新",MessageBoxButtons.OK,MessageBoxIcon.Warning);
                    } else if (workbenchSensors is not null) {
                        profileNote="设备档案已更新，请保存工程以保留修改。";
                    }
                } else {
                    profileNote="未确认该板卡与当前设备档案对应，档案未改；请在“我的设备”中核对。";
                    MessageBox.Show(dialog,profileNote,"设备档案未更新",MessageBoxButtons.OK,MessageBoxIcon.Information);
                }
                status.Text="板卡已确认保存，正在等待重启并核验新地址…"; await Task.Delay(1500);
                BoardNetworkDevice? verified=null;
                for (var attempt=0; attempt<5 && verified==null; ++attempt) {
                    if (dialog.IsDisposed) return;
                    status.Text=$"等待板卡重新上线并核验（{attempt+1}/5）…";
                    if (adapter!=null) {
                        var found=await BoardNetworkService.DiscoverAsync(adapter.Address,CancellationToken.None);
                        verified=found.FirstOrDefault(d => d.Id.SequenceEqual(device.Id) && d.Address.Equals(address) && d.Mask.Equals(subnet) && d.Gateway.Equals(gw) && d.Port==tcpPort);
                    }
                    verified ??= await ReadBoardNetworkViaTcpAsync(address,tcpPort,device.Id,subnet,gw);
                    if (verified==null) await Task.Delay(750);
                }
                if (dialog.IsDisposed) return;
                if (verified==null) { status.Text="已收到保存确认，新地址已填入连接栏，但板卡尚未核验。"+profileNote; return; }
                // A TCP verification closes the board's only client socket; allow its listener to reopen.
                await Task.Delay(500);
                if (dialog.IsDisposed) return;
                tcpDevice=null; devices.Items.Clear(); devices.Items.Add(verified); devices.SelectedIndex=0;
                status.Text=saveResult==BoardNetworkSaveResult.Degraded
                    ? "新地址已生效，但仅一份保存成功，双备份异常；请勿视为安全保存。"+profileNote
                    : "新参数已核验。关闭窗口后点击“连接以太网”。"+profileNote;
            } catch(Exception ex) { if (!dialog.IsDisposed) status.Text="配置未确认："+ex.Message; }
            finally { if (!dialog.IsDisposed) Busy(false); }
        };
        dialog.Shown += (_,_) => { if (client.IsWifi) readConnected.PerformClick(); else if (adapters.SelectedIndex>=0) search.PerformClick(); };
        dialog.ShowDialog(this);
    }

    private async Task<BoardNetworkDevice?> ReadBoardNetworkViaTcpAsync(IPAddress address, int port, byte[] id,
        IPAddress mask, IPAddress gateway)
    {
        try {
            using var probe=new ModbusTcpClient { ReadTimeoutMs=1200 };
            using var timeout=new CancellationTokenSource(TimeSpan.FromSeconds(2));
            await probe.OpenAsync(address.ToString(),port,(byte)slaveAddressInput.Value,timeout.Token);
            var response=await Task.Run(() => probe.TransactCustom(0x42,1,Array.Empty<byte>(),30,1200));
            if (response[3]!=0 || !response.AsSpan(4,12).SequenceEqual(id)) return null;
            var result=new BoardNetworkDevice(response[4..16],new IPAddress(response[16..20]),new IPAddress(response[20..24]),
                new IPAddress(response[24..28]),(response[28]<<8)|response[29]);
            return result.Address.Equals(address) && result.Mask.Equals(mask) && result.Gateway.Equals(gateway) && result.Port==port ? result : null;
        } catch (Exception) { return null; }
    }
}

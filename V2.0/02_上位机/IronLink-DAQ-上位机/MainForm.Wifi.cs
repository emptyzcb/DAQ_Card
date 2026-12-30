namespace IndustrialFieldDataAcquisitionTerminal;

internal sealed partial class MainForm
{
    private readonly Button wifiButton = new() { Name = "wifiConnection" };
    // This pair exists only during connection, use and automatic reconnection.
    // The device catalog and workbench projects persist the address only.
    private string? wirelessTarget;
    private string wirelessKey = "";
    private string LinkName => wirelessTarget is null ? "以太网" : "WiFi";
    private string ReconnectEndpoint => wirelessTarget == null
        ? $"{hostInput.Text.Trim()}:{ethernetPortInput.Value}:{slaveAddressInput.Value}"
        : $"WiFi/{wirelessTarget}:{ModbusTcpClient.WifiPort}:1";

    private void ConnectWifiClicked(object? sender, EventArgs e)
    {
        if (client.IsOpen || isConnecting || reconnectTimer.Enabled || selectedDeviceId is not Guid id) return;
        var profile = deviceSnapshot?.Devices.FirstOrDefault(p => p.Id == id);
        using var dialog = new WifiConnectionDialog(profile?.WifiHost ?? "");
        if (dialog.ShowDialog(this) != DialogResult.OK || id != selectedDeviceId || isConnecting || client.IsOpen) return;
        wirelessTarget = dialog.Host;
        wirelessKey = dialog.Key;
        OnConnectClicked(wifiButton, EventArgs.Empty);
    }

    private void RememberWirelessHost(string host)
    {
        if (deviceSnapshot is null || selectedDeviceId is not Guid id) return;
        var active = deviceSnapshot.Devices.FirstOrDefault(p => p.Id == id);
        if (active == null || active.WifiHost == host) return;
        var updated = deviceSnapshot.Devices.Select(p => p.Id == id ? p with { WifiHost = host } : p).ToArray();
        if (!SaveDevices(updated))
            OnClientLog($"{DateTime.Now:HH:mm:ss.fff}  WiFi 已连接，未能保存无线地址。{deviceInfo.Text}");
    }

    private void CancelPendingWifiReconnect()
    {
        if (wirelessTarget == null || !reconnectTimer.Enabled || isConnecting || client.IsOpen) return;
        reconnectTimer.Stop();
        resumePollingAfterReconnect = false;
        SetConnectedUi(false);
        SetStatus("已停止原设备的 WiFi 重连");
    }

    private void ResetWifiSession()
    {
        wirelessTarget = null;
        wirelessKey = "";
    }
}

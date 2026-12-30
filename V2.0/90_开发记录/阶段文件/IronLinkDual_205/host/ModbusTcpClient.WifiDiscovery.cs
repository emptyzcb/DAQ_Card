using System.Buffers.Binary;
using System.Diagnostics;
using System.Net;
using System.Net.NetworkInformation;
using System.Net.Sockets;

namespace IndustrialFieldDataAcquisitionTerminal;

internal sealed record WifiEndpoint(string Name, string Address, bool Joined)
{
    public override string ToString() => $"{Name}     {Address}     {(Joined ? "已接入路由器" : "热点直连")}";
}

internal static class WifiDiscovery
{
    private const int Port = 39592;

    internal static IPAddress? Broadcast(IPAddress address, IPAddress mask)
    {
        if (address.AddressFamily != AddressFamily.InterNetwork ||
            mask.AddressFamily != AddressFamily.InterNetwork || IPAddress.IsLoopback(address)) return null;
        var ip = BinaryPrimitives.ReadUInt32BigEndian(address.GetAddressBytes());
        var net = BinaryPrimitives.ReadUInt32BigEndian(mask.GetAddressBytes());
        if (ip == 0 || net == 0 || net >= 0xfffffffeu || (~net & (~net + 1)) != 0) return null;
        Span<byte> bytes = stackalloc byte[4];
        BinaryPrimitives.WriteUInt32BigEndian(bytes, ip | ~net);
        return new IPAddress(bytes);
    }

    // Only explicit, local discovery. No address scanning or adapter changes.
    private static IEnumerable<IPInterfaceProperties> Adapters(bool wifiOnly)
    {
        foreach (var nic in NetworkInterface.GetAllNetworkInterfaces())
        {
            if (nic.OperationalStatus != OperationalStatus.Up) continue;
            if (nic.NetworkInterfaceType != NetworkInterfaceType.Wireless80211 &&
                (wifiOnly || nic.NetworkInterfaceType != NetworkInterfaceType.Ethernet)) continue;
            IPInterfaceProperties properties;
            try { properties = nic.GetIPProperties(); }
            catch (NetworkInformationException) { continue; }
            yield return properties;
        }
    }

    internal static string DirectAddress()
    {
        // The AP may move if the router already uses its default subnet.
        string[] options = ["192.168.4.1", "192.168.77.1", "172.30.77.1", "10.77.77.1"];
        try
        {
            foreach (var info in Adapters(true))
                foreach (var g in info.GatewayAddresses)
                    if (options.Contains(g.Address.ToString())) return g.Address.ToString();
        }
        catch (NetworkInformationException) { }
        return options[0];
    }

    internal static async Task<WifiEndpoint[]> FindAsync(CancellationToken token)
    {
        var pairs = from info in Adapters(false) from u in info.UnicastAddresses
                    where u.Address.AddressFamily == AddressFamily.InterNetwork
                    let b = Broadcast(u.Address, u.IPv4Mask) where b != null
                    select (Local: u.Address, Broadcast: b);
        var probes = pairs.Distinct().Select(p => ProbeAsync(p.Local, p.Broadcast!, Port, token));
        var results = await Task.WhenAll(probes).ConfigureAwait(false);
        return results.SelectMany(x => x).DistinctBy(x => (x.Name, x.Address))
            .OrderBy(x => x.Name).ThenBy(x => x.Address).ToArray();
    }

    internal static async Task<List<WifiEndpoint>> ProbeAsync(IPAddress local, IPAddress target, int port,
        CancellationToken token)
    {
        List<WifiEndpoint> result = [];
        byte[] query = WifiSetup.CreateDiscovery();
        try
        {
            using var client = new UdpClient(new IPEndPoint(local, 0)) { EnableBroadcast = true };
            var end = new IPEndPoint(target, port);
            for (var i=0; i<2; ++i)
            {
                using var timeout = CancellationTokenSource.CreateLinkedTokenSource(token);
                timeout.CancelAfter(600);
                try
                {
                    await client.SendAsync(query, end, timeout.Token).ConfigureAwait(false);
                    while (result.Count < 64 && !timeout.IsCancellationRequested)
                    {
                        var reply = await client.ReceiveAsync(timeout.Token).ConfigureAwait(false);
                        if (reply.RemoteEndPoint.Port != port) continue;
                        if (WifiSetup.ParseDiscovery(query, reply.Buffer) is not string name) continue;
                        var address = reply.RemoteEndPoint.Address.ToString();
                        if (!result.Any(x => x.Address == address && x.Name == name))
                            result.Add(new WifiEndpoint(name, address, reply.Buffer[15] != 0));
                    }
                }
                catch (OperationCanceledException) when (!token.IsCancellationRequested) { }
            }
        }
        catch (SocketException) { /* another adapter may still be usable */ }
        token.ThrowIfCancellationRequested();
        return result;
    }
}

internal static class WifiProvision
{
    internal static bool Matches(WifiSetupStatus s, string id, uint token) =>
        token != 0 && s.BoardId == id && s.Token == token;

    internal static async Task<WifiSetupStatus> RunAsync(string id, uint token,
        Func<Task<WifiSetupStatus>> submit, Func<CancellationToken,Task<WifiSetupStatus>> query,
        Action<WifiSetupStatus> update, CancellationToken ct,
        int intervalMs = 1000, TimeSpan? limit = null)
    {
        ct.ThrowIfCancellationRequested();
        var watch = Stopwatch.StartNew();
        var budget = limit ?? TimeSpan.FromSeconds(42);
        WifiSetupStatus? result = null;
        // After a possible write, we may retry reads only. A missing receipt
        // does not tell us whether the device accepted the configuration.
        try { result = await submit(); }
        catch (Exception e) when (Transient(e,ct)) { }
        while (watch.Elapsed < budget)
        {
            ct.ThrowIfCancellationRequested();
            if (result != null && Matches(result,id,token))
            {
                update(result);
                if (result.Phase is 4 or 5 or 6) return result;
            }
            result = null;
            await Task.Delay(intervalMs,ct);
            try { result = await query(ct); }
            catch (Exception e) when (Transient(e,ct)) { }
        }
        throw new TimeoutException("未确认保存结果。请重新连上本板热点，点击“读取状态”。上位机没有重复下发。");
    }

    private static bool Transient(Exception e,CancellationToken ct) =>
        !ct.IsCancellationRequested && e is IOException or SocketException or TimeoutException or OperationCanceledException;
}

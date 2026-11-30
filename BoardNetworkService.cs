using System.Net;
using System.Net.NetworkInformation;
using System.Net.Sockets;
using System.Security.Cryptography;

namespace IndustrialFieldDataAcquisitionTerminal;

internal record BoardNetworkDevice(byte[] Id, IPAddress Address, IPAddress Mask, IPAddress Gateway, int Port)
{
    public override string ToString() => $"{Convert.ToHexString(Id)}   {Address}:{Port}   掩码 {Mask}";
}

internal record BoardNetworkInterface(string Name, IPAddress Address)
{
    public override string ToString() => $"{Name}  ({Address})";
}

internal record BoardLocalAddress(string InterfaceName, IPAddress Address, bool IsDuplicate);

internal sealed class BoardAddressConflictException : InvalidOperationException
{
    public BoardAddressConflictException(string message) : base(message) { }
}

internal enum BoardNetworkSaveResult { Failed, Accepted, Degraded }

internal static class BoardNetworkService
{
    private const int RequestPort = 39590, ResponsePort = 39591;

    public static BoardLocalAddress[] LocalAddresses() => NetworkInterface.GetAllNetworkInterfaces()
        .Where(n => n.NetworkInterfaceType != NetworkInterfaceType.Loopback)
        .SelectMany(n => n.GetIPProperties().UnicastAddresses
            .Where(a => a.Address.AddressFamily == AddressFamily.InterNetwork)
            .Select(a => new BoardLocalAddress(n.Name, a.Address,
                OperatingSystem.IsWindows() && a.DuplicateAddressDetectionState == DuplicateAddressDetectionState.Duplicate))).ToArray();

    public static string? FindLocalConflict(IPAddress address, IEnumerable<BoardLocalAddress> locals)
    {
        if (IPAddress.IsLoopback(address)) return null;
        var local = locals.FirstOrDefault(a => a.Address.Equals(address));
        if (local == null) return null;
        var duplicate = local.IsDuplicate ? "Windows 已检测到该地址重复。" : "";
        return $"IP 地址冲突：{address} 已被本机网卡“{local.InterfaceName}”使用。{duplicate}请将板卡和电脑设置为不同的 IP 地址。";
    }

    public static string? ValidateForLocalMachine(IPAddress address, IPAddress mask, IPAddress gateway, int port)
        => Validate(address, mask, gateway, port) ?? FindLocalConflict(address, LocalAddresses());

    internal static bool MatchesEndpoint(string host, int port, BoardNetworkDevice board)
        => port==board.Port && IPAddress.TryParse(host.Trim(),out var address) && address.Equals(board.Address);

    public static BoardNetworkInterface[] Interfaces() => NetworkInterface.GetAllNetworkInterfaces()
        .Where(n => n.OperationalStatus == OperationalStatus.Up && n.NetworkInterfaceType != NetworkInterfaceType.Loopback)
        .OrderBy(n => n.NetworkInterfaceType is NetworkInterfaceType.Ethernet or NetworkInterfaceType.GigabitEthernet ? 0 : 1)
        .SelectMany(n => n.GetIPProperties().UnicastAddresses
            .Where(a => a.Address.AddressFamily == AddressFamily.InterNetwork &&
                (!OperatingSystem.IsWindows() || a.DuplicateAddressDetectionState is not (DuplicateAddressDetectionState.Duplicate or DuplicateAddressDetectionState.Invalid or DuplicateAddressDetectionState.Tentative)))
            .Select(a => new BoardNetworkInterface(n.Name, a.Address))).ToArray();

    internal static BoardNetworkInterface? SelectInterface(IEnumerable<BoardNetworkInterface> interfaces, BoardNetworkInterface? previous)
    {
        var choices=interfaces.ToArray();
        if (previous!=null) {
            var same=choices.FirstOrDefault(a => a.Name==previous.Name && a.Address.Equals(previous.Address));
            if (same!=null) return same;
            var renamedAddress=choices.FirstOrDefault(a => a.Name==previous.Name);
            if (renamedAddress!=null) return renamedAddress;
        }
        return choices.FirstOrDefault();
    }

    public static string? Validate(IPAddress address, IPAddress mask, IPAddress gateway, int port)
    {
        if (address.AddressFamily != AddressFamily.InterNetwork || mask.AddressFamily != AddressFamily.InterNetwork ||
            gateway.AddressFamily != AddressFamily.InterNetwork) return "请输入 IPv4 地址。";
        static uint AsUInt(IPAddress a) { var b=a.GetAddressBytes(); return ((uint)b[0]<<24)|((uint)b[1]<<16)|((uint)b[2]<<8)|b[3]; }
        var ip=AsUInt(address); var m=AsUInt(mask); var g=AsUInt(gateway); var host=ip & ~m;
        var first=address.GetAddressBytes()[0];
        if (first is 0 or 127 or >= 224 || m is 0 or uint.MaxValue || (~m & (~m+1)) != 0 || host == 0 || host == ~m)
            return "IP 地址或子网掩码无效（不能使用网络地址或广播地址）。";
        if (g != 0 && ((g & m)!=(ip & m) || (g & ~m)==0 || (g & ~m)==~m || g==ip))
            return "网关必须为同一子网内的有效地址；无网关可填 0.0.0.0。";
        if (port is < 1 or > 65535 || port is RequestPort or ResponsePort) return "端口无效或与设备发现端口冲突。";
        return null;
    }

    public static async Task<BoardNetworkDevice[]> DiscoverAsync(IPAddress local, CancellationToken token, IPEndPoint? destination = null)
    {
        using var receiver = new UdpClient(new IPEndPoint(IPAddress.Any, ResponsePort));
        using var sender = new UdpClient(new IPEndPoint(local, 0)) { EnableBroadcast = true };
        var nonce=RandomNumberGenerator.GetBytes(4); var request=new byte[12];
        "DQNC"u8.CopyTo(request); request[4]=1; request[5]=1; nonce.CopyTo(request,8);
        var devices=new System.Collections.Concurrent.ConcurrentDictionary<string,BoardNetworkDevice>();
        using var deadline=CancellationTokenSource.CreateLinkedTokenSource(token); deadline.CancelAfter(2200);
        async Task Listen(UdpClient socket) {
            try { while (true) {
                var packet=await socket.ReceiveAsync(deadline.Token);
                var parsed=Parse(packet.Buffer,1,nonce);
                if (parsed!=null && packet.Buffer[6]==0) devices[Convert.ToHexString(parsed.Id)]=parsed;
            } } catch (OperationCanceledException) when (deadline.IsCancellationRequested) { }
        }
        var listening=Task.WhenAll(Listen(sender),Listen(receiver));
        var target=destination ?? new IPEndPoint(IPAddress.Broadcast,RequestPort);
        try { for (int i=0; i<4; ++i) {
            await sender.SendAsync(request,target,deadline.Token);
            await Task.Delay(500,deadline.Token);
        } } catch (OperationCanceledException) when (!token.IsCancellationRequested) { }
        finally { deadline.Cancel(); await listening; }
        token.ThrowIfCancellationRequested();
        return devices.Values.ToArray();
    }

    public static async Task<BoardNetworkSaveResult> ApplyAsync(IPAddress local, BoardNetworkDevice device, IPAddress ip,
        IPAddress mask, IPAddress gateway, int port, CancellationToken token, IPEndPoint? destination = null)
    {
        var problem=ValidateForLocalMachine(ip,mask,gateway,port); if (problem!=null) throw new ArgumentException(problem);
        using var receiver=new UdpClient(new IPEndPoint(IPAddress.Any,ResponsePort));
        using var sender=new UdpClient(new IPEndPoint(local,0)) { EnableBroadcast=true };
        var nonce=RandomNumberGenerator.GetBytes(4); var request=new byte[38];
        "DQNC"u8.CopyTo(request); request[4]=1; request[5]=2; nonce.CopyTo(request,8); device.Id.CopyTo(request,12);
        ip.GetAddressBytes().CopyTo(request,24); mask.GetAddressBytes().CopyTo(request,28);
        gateway.GetAddressBytes().CopyTo(request,32); request[36]=(byte)(port>>8); request[37]=(byte)port;
        using var deadline=CancellationTokenSource.CreateLinkedTokenSource(token); deadline.CancelAfter(20000);
        async Task<BoardNetworkSaveResult> Listen(UdpClient socket) {
            while (true) {
                var packet=await socket.ReceiveAsync(deadline.Token);
                var result=Parse(packet.Buffer,2,nonce);
                if (result != null && result.Id.SequenceEqual(device.Id)) return DecodeSaveStatus(packet.Buffer[6]);
            }
        }
        var direct=Listen(sender); var legacy=Listen(receiver);
        try {
            await sender.SendAsync(request,destination ?? new IPEndPoint(IPAddress.Broadcast,RequestPort),token);
            return await await Task.WhenAny(direct,legacy);
        } catch (OperationCanceledException) when (!token.IsCancellationRequested) {
            throw new TimeoutException("未收到板卡确认。配置可能已经写入，请重新查找设备确认，避免重复操作。");
        } finally { deadline.Cancel(); try { await Task.WhenAll(direct,legacy); } catch (OperationCanceledException) { } }
    }

    internal static BoardNetworkSaveResult DecodeSaveStatus(byte status) => status switch {
        0 => BoardNetworkSaveResult.Accepted,
        3 => BoardNetworkSaveResult.Degraded,
        _ => BoardNetworkSaveResult.Failed
    };

    internal static BoardNetworkDevice? Parse(byte[] bytes, byte command, byte[] nonce)
    {
        if (bytes.Length!=38 || !bytes.AsSpan(0,4).SequenceEqual("DQNC"u8) || bytes[4]!=1 ||
            bytes[5]!=command || !bytes.AsSpan(8,4).SequenceEqual(nonce)) return null;
        return new BoardNetworkDevice(bytes[12..24],new IPAddress(bytes[24..28]),new IPAddress(bytes[28..32]),
            new IPAddress(bytes[32..36]),(bytes[36]<<8)|bytes[37]);
    }
}

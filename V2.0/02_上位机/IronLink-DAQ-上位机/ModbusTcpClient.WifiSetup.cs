using System.Buffers.Binary;
using System.Net;
using System.Security.Cryptography;
using System.Text;

namespace IndustrialFieldDataAcquisitionTerminal;

internal sealed record WifiSetupStatus(string BoardId, byte Phase, bool Online, bool CanStore,
    byte Reason, uint Token, string AccessIp, string RouterIp, string Ssid)
{
    internal bool Busy => Phase is 1 or 2 or 3;
}

internal static class WifiSetup
{
    private static readonly UTF8Encoding Utf8 = new(false, true);
    internal static string Id(string value)
    {
        value = value.Trim().ToUpperInvariant();
        if (value.StartsWith("IRONLINK-", StringComparison.Ordinal)) value = value[9..];
        if (value.Length != 6 || !value.All(Uri.IsHexDigit))
            throw new ArgumentException("输入热点名称末尾的 6 位编号，例如 A0B2C3。");
        return value;
    }

    private static byte[] Derive(string key, string label)
    {
        if (!ModbusTcpClient.ValidWifiKey(key)) throw new ArgumentException("需填写 32 位板卡控制密钥。");
        var secret = Encoding.ASCII.GetBytes(key);
        try { return HMACSHA256.HashData(secret, Encoding.ASCII.GetBytes(label)); }
        finally { CryptographicOperations.ZeroMemory(secret); }
    }

    internal static string AccessPassword(string key, string boardId)
    {
        var bytes = Derive(key, "IronLink-AP-v1:" + Id(boardId));
        try { return Convert.ToHexStringLower(bytes.AsSpan(0, 10)); }
        finally { CryptographicOperations.ZeroMemory(bytes); }
    }

    internal static void Validate(string ssid, string password)
    {
        if (ssid.Contains('\0') || Utf8.GetByteCount(ssid) is < 1 or > 32)
            throw new ArgumentException("WiFi 名称需为 1～32 个 UTF-8 字节，一个汉字通常占 3 字节。");
        if (password.Contains('\0') || Utf8.GetByteCount(password) is < 8 or > 63)
            throw new ArgumentException("路由器密码需为 8～63 个 UTF-8 字节。");
    }

    internal static byte[] Encrypt(string key, string boardId, uint token, string ssid, string password)
    {
        Validate(ssid, password);
        if (token == 0) throw new ArgumentException("配网请求编号无效。");
        byte[] record = new byte[132];
        Convert.FromHexString(Id(boardId)).CopyTo(record, 0);
        BinaryPrimitives.WriteUInt32BigEndian(record.AsSpan(3), token);
        var iv = record.AsSpan(7, 12);
        RandomNumberGenerator.Fill(iv);
        Span<byte> plain = stackalloc byte[97];
        plain.Clear();
        byte[] derived = Derive(key, "IronLink-Setup-v1");
        try
        {
            plain[0] = (byte)Utf8.GetBytes(ssid.AsSpan(), plain[2..34]);
            plain[1] = (byte)Utf8.GetBytes(password.AsSpan(), plain[34..]);
            using var cipher = new AesGcm(derived, 16);
            cipher.Encrypt(iv, plain, record.AsSpan(19,97), record.AsSpan(116), record.AsSpan(0,7));
            return record;
        }
        finally
        {
            CryptographicOperations.ZeroMemory(plain);
            CryptographicOperations.ZeroMemory(derived);
        }
    }

    internal static byte[] CreateDiscovery() => [.. "ILW2"u8, .. RandomNumberGenerator.GetBytes(8)];

    internal static string? ParseDiscovery(byte[] query, byte[] reply)
    {
        if (query.Length != 12 || reply.Length != 16 || !reply.AsSpan(0,12).SequenceEqual(query) ||
            reply[15] > 1) return null;
        return "IronLink-" + Convert.ToHexString(reply.AsSpan(12, 3));
    }

    internal static WifiSetupStatus Decode(byte[] pdu, byte op)
    {
        if (pdu.Length != 55 || pdu[0] != 0x45 || pdu[1] != op || pdu[3] != 1 ||
            pdu[7] > 6 || pdu[22] > 32)
            throw new ModbusException("配网状态格式不匹配，请检查无线固件版本。");
        if (pdu[2] != 0) throw new ModbusException(pdu[2] switch {
            1 => "板卡拒绝了无线参数，请检查名称和密码格式。",
            2 => "已有配网任务正在进行，请稍后查询。",
            3 => "板卡编号已变化，请重新读取状态。",
            4 => "板卡配置存储不可用，已保留原设置。",
            _ => "板卡未接受配网请求。"
        });
        return new WifiSetupStatus(Convert.ToHexString(pdu.AsSpan(4,3)), pdu[7],
            (pdu[8]&1)!=0, (pdu[8]&2)!=0, pdu[9], BinaryPrimitives.ReadUInt32BigEndian(pdu.AsSpan(10)),
            new IPAddress(pdu.AsSpan(14,4)).ToString(), new IPAddress(pdu.AsSpan(18,4)).ToString(),
            Encoding.UTF8.GetString(pdu,23,pdu[22]));
    }
}

internal sealed partial class ModbusTcpClient
{
    // WiFi settings belong to the C3. Recovering them must work with the STM32 offline.
    internal async Task<WifiSetupStatus> OpenSetupAsync(string host, int port, string key, CancellationToken token)
    {
        if (!ValidWifiKey(key)) throw new ArgumentException("配网需要本板的 32 位控制密钥。");
        try
        {
            await OpenCoreAsync(host, port, 1, true, token).ConfigureAwait(false);
            lock (sync) wifiSecret = Encoding.ASCII.GetBytes(key);
            return await Task.Run(ReadWifiSetup, token).ConfigureAwait(false);
        }
        catch { Close(); throw; }
    }

    internal WifiSetupStatus ReadWifiSetup()
    {
        lock (sync)
        {
            if (!IsWifi || wifiSecret == null) throw new InvalidOperationException("请先使用控制密钥连接 WiFi 网关。");
            return WifiSetup.Decode(TransactPdu([0x45,1]),1);
        }
    }

    internal WifiSetupStatus BeginWifiSetup(string boardId, uint token, string ssid, string password)
    {
        lock (sync)
        {
            if (!IsWifi || wifiSecret == null) throw new InvalidOperationException("无线配网需要控制密钥。");
            var packet = WifiSetup.Encrypt(Encoding.ASCII.GetString(wifiSecret), boardId, token, ssid, password);
            var status = WifiSetup.Decode(TransactPdu([0x45,2,..packet]),2);
            if (status.BoardId != WifiSetup.Id(boardId) || status.Token != token)
                throw new ModbusException("配网回执与目标不符，请重新查询当前状态。");
            return status;
        }
    }
}

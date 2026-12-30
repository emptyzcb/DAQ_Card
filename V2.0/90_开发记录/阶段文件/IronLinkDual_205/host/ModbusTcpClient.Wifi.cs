using System.Security.Cryptography;
using System.Text;

namespace IndustrialFieldDataAcquisitionTerminal;

internal sealed partial class ModbusTcpClient
{
    public const int WifiPort = 5000;
    private const byte WifiFunction = 0x44;
    private const int TagSize = 32;

    private byte[]? wifiSecret;
    private System.Threading.Timer? wifiIdleTimer;
    internal int WifiIdleIntervalMs { get; init; } = 45_000;
    public bool CanWrite => IsOpen && (!IsWifi || wifiSecret != null);

    public async Task OpenWifiAsync(string host, int port, CancellationToken token, string key = "")
    {
        if (key.Length > 0 && !ValidWifiKey(key)) throw new ArgumentException("请填写 32 位十六进制 WiFi 密钥。");
        try
        {
            await OpenCoreAsync(host, port, 1, true, token).ConfigureAwait(false);
            await Task.Run(() =>
            {
                lock (sync)
                {
                    token.ThrowIfCancellationRequested();
                    if (ReadHoldingRegisters(7, 1)[0] != 0x0200)
                        throw new ModbusException("设备型号不符，请检查无线 IP 和 V2 固件。");
                    token.ThrowIfCancellationRequested();
                    // The Ethernet interface also has the V2 register. Check the C3 too.
                    _ = WifiChallenge();
                    if (key.Length != 0) wifiSecret = Encoding.ASCII.GetBytes(key);
                    token.ThrowIfCancellationRequested();
                    wifiIdleTimer = new System.Threading.Timer(KeepWifiAlive, tcp, WifiIdleIntervalMs, Timeout.Infinite);
                }
            }, token).ConfigureAwait(false);
        }
        catch
        {
            Close();
            throw;
        }
    }

    private byte[] WifiChallenge()
    {
        var pdu = TransactPdu([WifiFunction, 0], envelope: true);
        if (pdu.Length != 18 || pdu[1] != 0)
            throw new ModbusException("无线网关挑战码格式错误，请核对 ESP32 固件。");
        return pdu[2..];
    }

    public static bool ValidWifiKey(string value) =>
        value.Length == 32 && value.All(c => c is >= '0' and <= '9' or >= 'a' and <= 'f');

    // The key is the literal ASCII text in control.local.h, not its decoded hex bytes.
    private static byte[] WifiMac(byte[] key, byte direction, byte[] challenge, byte[] adu)
    {
        byte[] message = [direction, ..challenge, ..adu.AsSpan(0, adu.Length - TagSize)];
        return HMACSHA256.HashData(key, message);
    }

    // The C3 releases idle peers after 120 s. A challenge is handled entirely
    // by the gateway. It neither polls the board nor updates the trend history.
    private void KeepWifiAlive(object? session)
    {
        lock (sync)
        {
            if (!ReferenceEquals(session, tcp) || !IsWifi || wifiIdleTimer == null) return;
            try { _ = WifiChallenge(); }
            catch (ModbusConnectionLostException) { /* Already reported to the reconnect handler. */ }
            catch (Exception ex) { InvalidateConnection(ex); }
        }
    }

    private void ClearWifiSecret()
    {
        wifiIdleTimer?.Dispose();
        wifiIdleTimer = null;
        if (wifiSecret != null) CryptographicOperations.ZeroMemory(wifiSecret);
        wifiSecret = null;
    }

    // Called inside the same lock as a normal Modbus exchange. Neither polling nor
    // another command may interleave a challenge and the one request using it.
    private byte[] WirelessTransaction(byte[] command, int? timeout)
    {
        var secret = wifiSecret ?? throw new InvalidOperationException("WiFi 当前只读，请断开并填写控制密钥后重连。");
        if (command[0] is not (6 or 0x41 or 0x42 or 0x43 or 0x45) || command.Length > 219)
            throw new ModbusException("WiFi 网关不支持该指令或长度。");
        var challenge = WifiChallenge();
        var tid = nextTransactionId;
        byte[] pdu = [WifiFunction, 1, ..command, ..new byte[TagSize]];
        var request = ModbusTcpAdu.BuildRequest(tid, UnitId, pdu);
        WifiMac(secret, 0, challenge, request).CopyTo(pdu, pdu.Length - TagSize);
        if (command is [0x41, 5 or 8, ..]) timeout = Math.Max(timeout ?? ReadTimeoutMs, 7000);
        var reply = TransactPdu(pdu, timeout, envelope: true);
        if (reply.Length < 4 + TagSize || reply[1] != 1 ||
            !CryptographicOperations.FixedTimeEquals(reply.AsSpan(reply.Length - TagSize),
                WifiMac(secret, 1, challenge, ModbusTcpAdu.BuildRequest(tid, UnitId, reply))))
            throw InvalidateConnection(new ModbusException("无线回执验签失败，请核实实际状态。"));
        var ack = reply[2..^TagSize];
        if (ack.Length == 2 && ack[0] == (command[0] | 0x80))
            throw new ModbusException($"设备返回 Modbus 异常：功能码=0x{command[0]:X2}，异常码=0x{ack[1]:X2}。");
        if (ack[0] != command[0])
            throw InvalidateConnection(new ModbusException("无线回执功能码不匹配。"));
        return ack;
    }
}

using System.Net;
using System.Net.Sockets;
using IndustrialFieldDataAcquisitionTerminal;

var ownAddress = BoardNetworkService.LocalAddresses().FirstOrDefault();
if (ownAddress != null)
{
    using var self = new ModbusTcpClient();
    try
    {
        await self.OpenAsync(ownAddress.Address.ToString(), 5000, 1, CancellationToken.None);
        throw new InvalidOperationException("Connecting to a local adapter address must be rejected.");
    }
    catch (BoardAddressConflictException ex) when (ex.Message.Contains(ownAddress.InterfaceName)) { }
}

var request = ModbusTcpAdu.BuildRequest(
    0x1234,
    1,
    new byte[] { 0x03, 0x00, 0x10, 0x00, 0x02 });
var expectedRequest = new byte[]
{
    0x12, 0x34, 0x00, 0x00, 0x00, 0x06, 0x01,
    0x03, 0x00, 0x10, 0x00, 0x02
};
if (!request.SequenceEqual(expectedRequest))
{
    throw new InvalidOperationException("Modbus TCP MBAP request framing is incorrect.");
}

var readResponse = new byte[]
{
    0x12, 0x34, 0x00, 0x00, 0x00, 0x07, 0x01,
    0x03, 0x04, 0x11, 0x22, 0x33, 0x44
};
var pdu = ModbusTcpAdu.ValidateAndExtractResponse(readResponse, 0x1234, 1);
if (!pdu.SequenceEqual(new byte[] { 0x03, 0x04, 0x11, 0x22, 0x33, 0x44 }))
{
    throw new InvalidOperationException("Modbus TCP response PDU extraction is incorrect.");
}

var writeResponse = new byte[]
{
    0x12, 0x35, 0x00, 0x00, 0x00, 0x06, 0x01,
    0x06, 0x02, 0x84, 0x00, 0x01
};
var writePdu = ModbusTcpAdu.ValidateAndExtractResponse(writeResponse, 0x1235, 1);
if (writePdu.Length != 5 || writePdu[0] != 0x06)
{
    throw new InvalidOperationException("Function 0x06 response must not be parsed as a byte-count response.");
}

try
{
    ModbusTcpAdu.ValidateAndExtractResponse(readResponse, 0x9999, 1);
    throw new InvalidOperationException("Transaction ID mismatch was not rejected.");
}
catch (ModbusException)
{
}

var listener = new TcpListener(IPAddress.Loopback, 0);
listener.Start();
var port = ((IPEndPoint)listener.LocalEndpoint).Port;
var serverTask = RunFakeBoardAsync(listener);

using (var client = new ModbusTcpClient { ReadTimeoutMs = 2000 })
{
    await client.OpenAsync(IPAddress.Loopback.ToString(), port, 1, CancellationToken.None);
    if (client.SocketAddressFamily != AddressFamily.InterNetwork)
    {
        throw new InvalidOperationException("Modbus TCP client must use an IPv4 socket.");
    }

    var values = client.ReadHoldingRegisters(0x0010, 2);
    if (!values.SequenceEqual(new ushort[] { 0x1122, 0x3344 }))
    {
        throw new InvalidOperationException("Fragmented holding-register response was decoded incorrectly.");
    }

    client.WriteSingleRegister(0x0284, 1);

    var custom = client.TransactCustom(0x41, 0x01, ReadOnlySpan<byte>.Empty, 4);
    if (!custom.SequenceEqual(new byte[] { 0x01, 0x41, 0x01, 0x00 }))
    {
        throw new InvalidOperationException("IOCF Modbus TCP response was decoded incorrectly.");
    }

    try
    {
        client.ReadHoldingRegisters(0xFFFF, 1);
        throw new InvalidOperationException("Modbus exception response was not rejected.");
    }
    catch (ModbusException ex) when (ex.Message.Contains("0x02", StringComparison.Ordinal))
    {
        if (!client.IsOpen) throw new InvalidOperationException("A valid Modbus exception must not close the connection.");
    }
}

await serverTask;
var delayedListener=new TcpListener(IPAddress.Loopback,0); delayedListener.Start();
var delayedPort=((IPEndPoint)delayedListener.LocalEndpoint).Port;
var delayedServer=Task.Run(async () => {
    using var socket=await delayedListener.AcceptTcpClientAsync(); using var stream=socket.GetStream();
    var req=await ReadAduAsync(stream); await Task.Delay(400);
    try { await stream.WriteAsync(BuildResponse(req,new byte[]{0x03,0x02,0x12,0x34})); } catch(IOException) { }
    delayedListener.Stop();
});
using (var delayedClient=new ModbusTcpClient { ReadTimeoutMs=100 }) {
    var faults=0; delayedClient.ConnectionFaulted += _ => ++faults;
    await delayedClient.OpenAsync("127.0.0.1",delayedPort,1,CancellationToken.None);
    try { delayedClient.ReadHoldingRegisters(0,1); throw new Exception("Expected timeout"); }
    catch(IOException) { }
    if (delayedClient.IsOpen || faults!=1) throw new Exception("Timed out stream must be closed exactly once.");
    try { delayedClient.ReadHoldingRegisters(0,1); throw new Exception("Closed stream was reused"); }
    catch(InvalidOperationException) { }
    var recoveryListener=new TcpListener(IPAddress.Loopback,0); recoveryListener.Start();
    var recoveryPort=((IPEndPoint)recoveryListener.LocalEndpoint).Port;
    var recoveryServer=Task.Run(async () => {
        using var recoverySocket=await recoveryListener.AcceptTcpClientAsync(); using var recoveryStream=recoverySocket.GetStream();
        var request=await ReadAduAsync(recoveryStream);
        await recoveryStream.WriteAsync(BuildResponse(request,new byte[]{0x03,0x02,0x56,0x78})); recoveryListener.Stop();
    });
    await delayedClient.OpenAsync("127.0.0.1",recoveryPort,1,CancellationToken.None);
    if (delayedClient.ReadHoldingRegisters(0,1)[0]!=0x5678 || !delayedClient.IsOpen)
        throw new Exception("A fresh connection must recover without consuming the late old response.");
    await recoveryServer;
}
await delayedServer;
var invalidListener=new TcpListener(IPAddress.Loopback,0); invalidListener.Start();
var invalidPort=((IPEndPoint)invalidListener.LocalEndpoint).Port;
var invalidServer=Task.Run(async () => {
    using var socket=await invalidListener.AcceptTcpClientAsync(); using var stream=socket.GetStream();
    var req=await ReadAduAsync(stream); var reply=BuildResponse(req,new byte[]{0x03,0x02,0,1});
    reply[1] ^= 1; await stream.WriteAsync(reply); invalidListener.Stop();
});
using(var invalidClient=new ModbusTcpClient { ReadTimeoutMs=1000 }) {
    var faults=0; invalidClient.ConnectionFaulted += _ => ++faults;
    await invalidClient.OpenAsync("127.0.0.1",invalidPort,1,CancellationToken.None);
    try { invalidClient.ReadHoldingRegisters(0,1); throw new Exception("Expected transaction mismatch"); }
    catch(ModbusConnectionLostException ex) when (ex.Message.Contains("事务号不匹配")) { }
    if (invalidClient.IsOpen || faults!=1) throw new Exception("Invalid MBAP must close stream exactly once.");
}
await invalidServer;
await RequireMalformedResponseCloses(new byte[]{0x03,0x04,0x00,0x01}, c => c.ReadHoldingRegisters(0,1));
await RequireMalformedResponseCloses(new byte[]{0x06,0x00,0x01,0x00,0x02}, c => c.WriteSingleRegister(1,1));
await RequireMalformedResponseCloses(new byte[]{0x41,0x02,0x00}, c => c.TransactCustom(0x41,1,ReadOnlySpan<byte>.Empty,4));
var trickleListener=new TcpListener(IPAddress.Loopback,0); trickleListener.Start();
var tricklePort=((IPEndPoint)trickleListener.LocalEndpoint).Port;
var trickleServer=Task.Run(async () => {
    try {
        using var socket=await trickleListener.AcceptTcpClientAsync(); using var stream=socket.GetStream();
        var request=await ReadAduAsync(stream); var reply=BuildResponse(request,new byte[]{0x03,0x02,0,1});
        foreach(var b in reply) { await stream.WriteAsync(new[]{b}); await Task.Delay(70); }
    } catch(IOException) { } finally { trickleListener.Stop(); }
});
using(var trickleClient=new ModbusTcpClient { ReadTimeoutMs=180 }) {
    await trickleClient.OpenAsync("127.0.0.1",tricklePort,1,CancellationToken.None);
    try { trickleClient.ReadHoldingRegisters(0,1); throw new Exception("A slowly trickled response exceeded the total deadline"); }
    catch(ModbusConnectionLostException) { }
    if (trickleClient.IsOpen) throw new Exception("Deadline expiry must close connection.");
}
await trickleServer;
using (var cancelledClient = new ModbusTcpClient())
{
    using var cancelled = new CancellationTokenSource();
    cancelled.Cancel();
    try
    {
        await cancelledClient.OpenAsync(IPAddress.Loopback.ToString(), port, 1, cancelled.Token);
        throw new InvalidOperationException("A cancelled connection attempt unexpectedly succeeded.");
    }
    catch (OperationCanceledException)
    {
        if (cancelledClient.IsOpen)
            throw new InvalidOperationException("A cancelled connection left the socket open.");
    }
}
Console.WriteLine("Modbus TCP codec and socket smoke tests passed.");

static async Task RunFakeBoardAsync(TcpListener listener)
{
    try
    {
        using var socket = await listener.AcceptTcpClientAsync();
        using var stream = socket.GetStream();

        var readRequest = await ReadAduAsync(stream);
        RequirePdu(readRequest, new byte[] { 0x03, 0x00, 0x10, 0x00, 0x02 });
        var fragmentedResponse = BuildResponse(readRequest, new byte[] { 0x03, 0x04, 0x11, 0x22, 0x33, 0x44 });
        await stream.WriteAsync(fragmentedResponse.AsMemory(0, 3));
        await Task.Delay(10);
        await stream.WriteAsync(fragmentedResponse.AsMemory(3, 4));
        await Task.Delay(10);
        await stream.WriteAsync(fragmentedResponse.AsMemory(7));

        var writeRequest = await ReadAduAsync(stream);
        RequirePdu(writeRequest, new byte[] { 0x06, 0x02, 0x84, 0x00, 0x01 });
        await stream.WriteAsync(BuildResponse(writeRequest, writeRequest.AsSpan(7).ToArray()));

        var customRequest = await ReadAduAsync(stream);
        RequirePdu(customRequest, new byte[] { 0x41, 0x01 });
        await stream.WriteAsync(BuildResponse(customRequest, new byte[] { 0x41, 0x01, 0x00 }));

        var invalidReadRequest = await ReadAduAsync(stream);
        RequirePdu(invalidReadRequest, new byte[] { 0x03, 0xFF, 0xFF, 0x00, 0x01 });
        await stream.WriteAsync(BuildResponse(invalidReadRequest, new byte[] { 0x83, 0x02 }));
    }
    finally
    {
        listener.Stop();
    }
}

static async Task RequireMalformedResponseCloses(byte[] pdu,Action<ModbusTcpClient> transact)
{
    var listener=new TcpListener(IPAddress.Loopback,0); listener.Start();
    var port=((IPEndPoint)listener.LocalEndpoint).Port;
    var server=Task.Run(async () => {
        using var socket=await listener.AcceptTcpClientAsync(); using var stream=socket.GetStream();
        var request=await ReadAduAsync(stream); await stream.WriteAsync(BuildResponse(request,pdu)); listener.Stop();
    });
    using var client=new ModbusTcpClient(); var faults=0; client.ConnectionFaulted += _ => ++faults;
    await client.OpenAsync("127.0.0.1",port,1,CancellationToken.None);
    try { transact(client); throw new Exception("Malformed PDU accepted."); }
    catch(ModbusConnectionLostException) { }
    if (client.IsOpen || faults!=1) throw new Exception("Malformed PDU must close the stream.");
    await server;
}

static async Task<byte[]> ReadAduAsync(NetworkStream stream)
{
    var header = new byte[7];
    await stream.ReadExactlyAsync(header);
    var declaredLength = (header[4] << 8) | header[5];
    if (declaredLength is < 2 or > 254)
    {
        throw new InvalidOperationException($"Fake board received invalid MBAP length {declaredLength}.");
    }

    var body = new byte[declaredLength - 1];
    await stream.ReadExactlyAsync(body);
    return header.Concat(body).ToArray();
}

static byte[] BuildResponse(byte[] requestAdu, byte[] responsePdu)
{
    var response = new byte[7 + responsePdu.Length];
    response[0] = requestAdu[0];
    response[1] = requestAdu[1];
    response[4] = (byte)((responsePdu.Length + 1) >> 8);
    response[5] = (byte)(responsePdu.Length + 1);
    response[6] = requestAdu[6];
    responsePdu.CopyTo(response, 7);
    return response;
}

static void RequirePdu(byte[] requestAdu, byte[] expectedPdu)
{
    if (!requestAdu.AsSpan(7).SequenceEqual(expectedPdu))
    {
        throw new InvalidOperationException(
            $"Fake board received unexpected PDU: {Convert.ToHexString(requestAdu.AsSpan(7))}.");
    }
}

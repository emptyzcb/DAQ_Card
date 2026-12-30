using System.Net;
using System.Net.Sockets;
using IndustrialFieldDataAcquisitionTerminal;

static void Check(bool condition, string message) { if (!condition) throw new Exception(message); }
static IPAddress Ip(string value) => IPAddress.Parse(value);
Check(BoardNetworkService.Validate(Ip("192.168.1.10"),Ip("255.255.255.0"),Ip("192.168.1.1"),5000)==null,"valid network");
Check(BoardNetworkService.Validate(Ip("192.168.1.255"),Ip("255.255.255.0"),Ip("192.168.1.1"),5000)!=null,"broadcast IP");
Check(BoardNetworkService.Validate(Ip("192.168.1.10"),Ip("255.0.255.0"),Ip("0.0.0.0"),5000)!=null,"noncontiguous mask");
Check(BoardNetworkService.Validate(Ip("192.168.1.10"),Ip("255.255.255.0"),Ip("192.168.2.1"),5000)!=null,"gateway subnet");
Check(BoardNetworkService.Validate(Ip("192.168.1.10"),Ip("255.255.255.0"),Ip("0.0.0.0"),39590)!=null,"reserved port");
var localAddresses = new[] { new BoardLocalAddress("以太网 3", Ip("192.168.1.51"), false),
    new BoardLocalAddress("无线网卡", Ip("192.168.43.4"), false),
    new BoardLocalAddress("冲突网卡", Ip("192.168.1.50"), true) };
Check(BoardNetworkService.FindLocalConflict(Ip("192.168.1.51"), localAddresses)?.Contains("以太网 3") == true, "reject local IP");
Check(BoardNetworkService.FindLocalConflict(Ip("192.168.1.50"), localAddresses)?.Contains("冲突网卡") == true, "detect Windows duplicate address");
Check(BoardNetworkService.FindLocalConflict(Ip("192.168.1.20"), localAddresses)==null, "allow distinct board address");
Check(BoardNetworkService.FindLocalConflict(Ip("127.0.0.1"), localAddresses)==null, "preserve local simulator");
byte[] frame=new byte[38]; "DQNC"u8.CopyTo(frame); frame[4]=1; frame[5]=1;
byte[] nonce={1,2,3,4}; nonce.CopyTo(frame,8); frame[23]=7;
Ip("192.168.1.10").GetAddressBytes().CopyTo(frame,24); Ip("255.255.255.0").GetAddressBytes().CopyTo(frame,28);
Ip("192.168.1.1").GetAddressBytes().CopyTo(frame,32); frame[36]=0x13; frame[37]=0x88;
var board=BoardNetworkService.Parse(frame,1,nonce);
Check(board != null && board.Address.Equals(Ip("192.168.1.10")) && board.Port==5000 && board.Id[11]==7,"parse response");
Check(BoardNetworkService.MatchesEndpoint("192.168.1.10",5000,board!),"matching selected device endpoint");
Check(!BoardNetworkService.MatchesEndpoint("192.168.1.11",5000,board!),"do not update a different device");
Check(!BoardNetworkService.MatchesEndpoint("192.168.1.10",5001,board!),"do not match a different port");
Check(BoardNetworkService.Parse(frame,2,nonce)==null,"wrong command rejected");
Check(BoardNetworkService.Parse(frame,1,new byte[4])==null,"wrong nonce rejected");
Check(BoardNetworkService.Parse(frame[..37],1,nonce)==null,"truncated frame rejected");
using var simulator = new UdpClient(new IPEndPoint(IPAddress.Loopback, 0));
var destination = (IPEndPoint)simulator.Client.LocalEndPoint!;
var fakeBoard = Task.Run(async () => {
    var packet = await simulator.ReceiveAsync();
    var reply = (byte[])frame.Clone();
    packet.Buffer.AsSpan(8,4).CopyTo(reply.AsSpan(8,4));
    await simulator.SendAsync(reply, packet.RemoteEndPoint);
});
var discovered = await BoardNetworkService.DiscoverAsync(IPAddress.Loopback, CancellationToken.None, destination);
await fakeBoard;
Check(discovered.Any(d => d.Address.Equals(Ip("192.168.1.10"))), "discovery accepts a unicast reply on the request socket");
using var oldBoardSimulator = new UdpClient(new IPEndPoint(IPAddress.Loopback, 0));
var legacyDestination = (IPEndPoint)oldBoardSimulator.Client.LocalEndPoint!;
var legacyBoard = Task.Run(async () => {
    var packet = await oldBoardSimulator.ReceiveAsync();
    var reply = (byte[])frame.Clone(); packet.Buffer.AsSpan(8,4).CopyTo(reply.AsSpan(8,4));
    await oldBoardSimulator.SendAsync(reply,new IPEndPoint(IPAddress.Loopback,39591));
});
var legacyResults=await BoardNetworkService.DiscoverAsync(IPAddress.Loopback,CancellationToken.None,legacyDestination);
await legacyBoard;
Check(legacyResults.Any(d=>d.Address.Equals(Ip("192.168.1.10"))),"legacy fixed-port discovery response");
using var configSimulator = new UdpClient(new IPEndPoint(IPAddress.Loopback, 0));
var configDestination = (IPEndPoint)configSimulator.Client.LocalEndPoint!;
var fakeWrite = Task.Run(async () => {
    var packet = await configSimulator.ReceiveAsync();
    var reply = (byte[])packet.Buffer.Clone(); reply[6]=0;
    await configSimulator.SendAsync(reply,packet.RemoteEndPoint);
});
var applied = await BoardNetworkService.ApplyAsync(IPAddress.Loopback, board!, Ip("192.168.1.10"),
    Ip("255.255.255.0"),Ip("192.168.1.1"),5000,CancellationToken.None,configDestination);
await fakeWrite;
Check(applied==BoardNetworkSaveResult.Accepted, "configuration accepts the matching unicast acknowledgement");
Check(BoardNetworkService.DecodeSaveStatus(3)==BoardNetworkSaveResult.Degraded,"single-copy result must not be reported as fully protected");
Check(BoardNetworkService.DecodeSaveStatus(1)==BoardNetworkSaveResult.Failed,"failed write must be rejected");
var attempts=0;
await NetworkConnectionRetry.ExecuteAsync(_ => {
    if (++attempts<3) throw new SocketException((int)SocketError.ConnectionRefused);
    return Task.CompletedTask;
},CancellationToken.None, TimeSpan.FromSeconds(1), TimeSpan.FromMilliseconds(1));
Check(attempts==3,"retry transient connection refusal");
attempts=0;
try {
    await NetworkConnectionRetry.ExecuteAsync(_ => { ++attempts; throw new BoardAddressConflictException("duplicate"); },
        CancellationToken.None,TimeSpan.FromSeconds(1),TimeSpan.FromMilliseconds(1));
    throw new Exception("conflicting IP must fail");
} catch(BoardAddressConflictException) { Check(attempts==1,"configuration errors must not be retried"); }
attempts=0;
await NetworkConnectionRetry.ExecuteAsync(async token => {
    if (++attempts==1) await Task.Delay(Timeout.InfiniteTimeSpan,token);
},CancellationToken.None,TimeSpan.FromMilliseconds(50),TimeSpan.FromMilliseconds(1));
Check(attempts==2,"retry an individual connection timeout");
attempts=0;
using(var cancel = new CancellationTokenSource()) {
    cancel.Cancel();
    try {
        await NetworkConnectionRetry.ExecuteAsync(_ => { ++attempts; return Task.CompletedTask; },cancel.Token);
        throw new Exception("cancelled operation should fail");
    } catch(OperationCanceledException) { Check(attempts==0,"cancel must stop retries"); }
}
var adapters=new[] { new BoardNetworkInterface("ethernet",Ip("192.168.1.51")),new BoardNetworkInterface("wifi",Ip("192.168.43.4")) };
Check(BoardNetworkService.SelectInterface(adapters,new BoardNetworkInterface("wifi",Ip("192.168.43.4")))?.Name=="wifi", "preserve selected adapter");
Check(BoardNetworkService.SelectInterface(adapters,new BoardNetworkInterface("ethernet",Ip("192.168.1.50")))?.Address.Equals(Ip("192.168.1.51"))==true,"follow changed adapter address");
Check(BoardNetworkService.SelectInterface(adapters,new BoardNetworkInterface("removed",Ip("1.2.3.4")))?.Name=="ethernet","fallback when adapter removed");
Console.WriteLine("Board network tests passed.");

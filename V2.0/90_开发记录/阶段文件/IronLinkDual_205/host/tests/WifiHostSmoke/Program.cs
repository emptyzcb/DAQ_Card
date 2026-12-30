using IndustrialFieldDataAcquisitionTerminal;
using System.Buffers.Binary;
using System.Net;
using System.Net.Sockets;
using System.Security.Cryptography;
using System.Text;

const string Key="0123456789abcdef0123456789abcdef";
static void Check(bool ok,string what) { if(!ok) throw new Exception(what); }
static ushort U(byte[] p,int i) => BinaryPrimitives.ReadUInt16BigEndian(p.AsSpan(i));
static byte[] Adu(byte[] q, params byte[] pdu) =>
    [q[0],q[1],0,0,0,(byte)(pdu.Length+1),1,..pdu];
static byte[] Tag(byte dir,byte[] nonce,byte[] pre) =>
    HMACSHA256.HashData(Encoding.ASCII.GetBytes(Key),(byte[])[dir,..nonce,..pre]);

// Test key and suffix belong only to this fixture.
Check(WifiSetup.AccessPassword(Key, "IronLink-A0B2C3")=="68c0894f0ed452c59081","AP password mismatch");
Check(WifiSetup.AccessPassword(Key, "a0b2c3")=="68c0894f0ed452c59081","AP suffix normalization");
Refuse(()=>WifiSetup.AccessPassword(Key, "ZZZZZZ"),"invalid AP identity");
Refuse(()=>WifiSetup.Encrypt(Key, "A0B2C3", 7, "测试网络测试网络测试网络", "password"),"SSID too long");
Refuse(()=>WifiSetup.Encrypt(Key, "A0B2C3", 7, "valid", "short"),"password too short");
Refuse(()=>WifiSetup.Encrypt(Key, "A0B2C3", 7, "invalid\0name", "password"),"NUL SSID");
var encrypted=WifiSetup.Encrypt(Key,"A0B2C3",7,"实验室","caseSensitive123");
Check(encrypted.Length==132 && !Convert.ToHexString(encrypted).Contains("6361736553656E736974697665313233"),"credential protection");
Check(!encrypted.SequenceEqual(WifiSetup.Encrypt(Key,"A0B2C3",7,"实验室","caseSensitive123")),"must vary per request");
Check(WifiDiscovery.Broadcast(IPAddress.Parse("192.168.4.28"),IPAddress.Parse("255.255.255.0"))?.ToString()=="192.168.4.255","broadcast /24");
Check(WifiDiscovery.Broadcast(IPAddress.Parse("172.18.9.8"),IPAddress.Parse("255.255.254.0"))?.ToString()=="172.18.9.255","broadcast /23");
Check(WifiDiscovery.Broadcast(IPAddress.Loopback,IPAddress.Parse("255.0.0.0"))==null,"loopback");
Check(WifiDiscovery.Broadcast(IPAddress.Parse("10.1.1.10"),IPAddress.Parse("255.255.255.254"))==null,"point to point network");
using (var mock = new UdpClient(new IPEndPoint(IPAddress.Loopback,0)))
using (var deadline = new CancellationTokenSource(TimeSpan.FromSeconds(6)))
{
    var service=Task.Run(async () => {
        for (int k=0;k<2;k++) {
            var req=await mock.ReceiveAsync(deadline.Token);
            Check(req.Buffer.Length==12 && req.Buffer.AsSpan(0,4).SequenceEqual("ILW2"u8),"bad discovery request");
            var response=new byte[]{0}.Concat(req.Buffer.Skip(1)).Concat(new byte[]{1,2,3,1}).ToArray();
            await mock.SendAsync(response,req.RemoteEndPoint,deadline.Token);
            response[0]=req.Buffer[0];
            await mock.SendAsync(response,req.RemoteEndPoint,deadline.Token);
        }
    });
    var reply=await WifiDiscovery.ProbeAsync(IPAddress.Loopback,IPAddress.Loopback,
        ((IPEndPoint)mock.Client.LocalEndPoint!).Port,deadline.Token);
    await service;
    Check(reply.Count==1 && reply[0].Name=="IronLink-010203" && reply[0].Joined,"nonce and discovery dedup");
    Console.WriteLine("PASS UDP search, reject unrelated replies, deduplicate repeated replies");
}
var initial=new WifiSetupStatus("A0B2C3",0,false,true,0,0,"192.168.4.1","0.0.0.0","");
var terminal=initial with {Token=11,Phase=4,Online=true,Ssid="test",RouterIp="192.168.1.18"};
Check(!WifiProvision.Matches(terminal,"A0B2C3",12),"stale trial");
Check(!WifiProvision.Matches(terminal,"A0B2C4",11),"another board");
Check(WifiProvision.Matches(terminal,"A0B2C3",11),"same trial");
var sent=0;
var ticks=0;
var ended=await WifiProvision.RunAsync("A0B2C3",11,
    () => {sent++;throw new IOException("lost ack");},
    _ => Task.FromResult(++ticks switch {
        1 => terminal with {BoardId="A0B2B3"},
        2 => initial,
        3 => throw new IOException("link restarting"),
        4 => terminal with {Phase=2},
        _ => terminal
    }),_=>{},CancellationToken.None,10,TimeSpan.FromSeconds(3));
Check(sent==1 && ticks==5 && ended.Phase==4,"lost receipt triggered duplicate writes or stale success");
sent=ticks=0;
var failed=await WifiProvision.RunAsync("A0B2C3",11,
    () => {sent++;return Task.FromResult(terminal with {Phase=1});},
    _ => {ticks++;return Task.FromResult(terminal with {Phase=5});},
    _=>{},CancellationToken.None,10,TimeSpan.FromSeconds(3));
Check(sent==1 && ticks==1 && failed.Phase==5,"rollback not reported");
using(var cancelled=new CancellationTokenSource()){
    cancelled.Cancel();
    try {await WifiProvision.RunAsync("A0B2C3",11,()=>{sent++;return Task.FromResult(terminal);},
        _=>Task.FromResult(terminal),_=>{},cancelled.Token);throw new Exception("cancellation ignored");}
    catch(OperationCanceledException){}
    Check(sent==1,"sent after cancellation");
}
Console.WriteLine("PASS discovery scope, trial identity, status-only recovery, single submission, cancellation");
var discover=WifiSetup.CreateDiscovery();
byte[] found=[..discover,0xa0,0xb2,0xc3,1];
Check(WifiSetup.ParseDiscovery(discover,found)=="IronLink-A0B2C3","device ID");
found[7]^=1;
Check(WifiSetup.ParseDiscovery(discover,found)==null,"old discovery");
Console.WriteLine("PASS AP derivation, discovery, validation, envelope freshness");
using var listener=new TcpListener(IPAddress.Loopback,0);
listener.Start();
var port=((IPEndPoint)listener.LocalEndpoint).Port;
var log=new List<string>();
using var client=new ModbusTcpClient {ReadTimeoutMs=1200};
client.LogMessage+=msg=>log.Add(msg);
using var limit=new CancellationTokenSource(TimeSpan.FromSeconds(15));
var ct=limit.Token;
int writes=0, rejected=0, queries=0;
async Task Serve(string mode){
    using var socket=await listener.AcceptTcpClientAsync(ct);
    socket.NoDelay=true;
    using var stream=socket.GetStream();
    byte[]? challenge=null;
    while(true) {
        var hdr=new byte[7];
        try{await stream.ReadExactlyAsync(hdr,ct);} catch(EndOfStreamException){return;}
        Check(hdr[6]==1&&U(hdr,2)==0,"wrong unit or protocol");
        var body=new byte[U(hdr,4)-1];
        await stream.ReadExactlyAsync(body,ct);
        byte[] reply;
        if(body[0]==3) {
            int addr=U(body,1),qty=U(body,3);
            if(mode=="idle") Check(addr==7,"idle session triggered sampling");
            var r=new byte[2+2*qty];r[0]=3;r[1]=(byte)(qty*2);
            for(int i=0;i<qty;i++) {
                ushort v=(addr+i) switch {7=>(ushort)(mode=="legacy"?0:512),10=>63,26=>4123,27=>19999,0x77=>256,_=>0};
                BinaryPrimitives.WriteUInt16BigEndian(r.AsSpan(2+2*i),v);
            }
            reply=Adu(hdr,r);
        } else if(body.SequenceEqual(new byte[]{0x44,0})) {
            Interlocked.Increment(ref queries);challenge=RandomNumberGenerator.GetBytes(16);
            reply=mode=="wired"?Adu(hdr,0xc4,1):Adu(hdr,[68,0,..challenge]);
        } else {
            Check(body.Length>=36&&body[0]==68&&body[1]==1&&challenge!=null,"unexpected raw write");
            var nonce=challenge!;challenge=null;
            if (!Tag(0,nonce,[..hdr,..body[..^32]]).SequenceEqual(body[^32..])) {
                rejected++;reply=Adu(hdr,0xc4,3);
            } else {
                var inner=body[2..^32];
                Check(inner is [65,9] or [65,10] or [6,0,5,126,125] or [6,4,0,0,1] or [65,3,..] or [66,1] or [67,1,..],"wrong inner PDU");
                ++writes;
                if(mode=="lost")return;
                byte[] ack=mode=="noimage"?[0xc1,6]:inner.Length==5?inner:[..inner,0];
                if(inner is [65,3,..]) {
                    Check(inner.Length==137 && inner[8]==128 && inner[^1]==127,"broken IOCF block");
                    ack=[65,3,0,0,5,0,0,0,0,0,128];
                }
                if(inner is [66,1])ack=[66,1,0,..new byte[26]];
                if(mode=="echo")ack[4]^=1;
                reply=Adu(hdr,[68,1,..ack,..new byte[32]]);
                Tag(1,nonce,reply[..^32]).CopyTo(reply,reply.Length-32);
                if(mode=="tamper")reply[^1]^=1;
            }
        }
        await stream.WriteAsync(reply.AsMemory(0,5),ct);
        await stream.WriteAsync(reply.AsMemory(5),ct);
    }
}
Task Open(string key=Key)=>client.OpenWifiAsync("127.0.0.1",port,ct,key);
foreach(var mode in new[]{"legacy","wired"}) {
    var peer=Serve(mode);bool refused=false;
    try{await Open();}catch(Exception e) when(e is ModbusException or InvalidOperationException or IOException){refused=true;}
    Check(refused&&!client.IsOpen,"Must reject a "+mode+" endpoint before reporting WiFi connected");
    await peer;
}
Console.WriteLine("PASS WiFi refuses wired and non-V2 endpoints");
static void Refuse(Action action,string msg) {
    try {action();} catch(Exception e) when(e is ModbusException or InvalidOperationException or ArgumentException or IOException) {return;}
    throw new Exception(msg);
}
foreach(var mode in new[]{"success","readonly","wrong","noimage","echo","tamper","lost"}) {
    var peer=Serve(mode);await Open(mode=="readonly"?"":mode=="wrong"?new string('a',32):Key);
    Check(client.IsWifi && client.ReadHoldingRegisters(0,3).Length==3,"original poll failed");
    int before=writes;
    if(mode=="success"){
        client.WriteSingleRegister(0x400,1);
        client.TransactCustom(0x41,3,[0,5,0,0,0,0,128,..Enumerable.Range(0,128).Select(x=>(byte)x)],12);
        client.TransactCustom(0x42,1,[],30);
        client.TransactCustom(0x43,1,[0x4c,1,0,1,0,80,0,5],4);
        var jobs=Enumerable.Range(0,6).Select(i=>Task.Run(()=>{
            if(i==0)client.WriteSingleRegister(5,0x7e7d);
            else if(i%2==0)client.TransactCustom(0x41,(byte)(i==2?9:10),[],4);
            else Check(client.ReadHoldingRegisters(7,1)[0]==512,"poll collision");
        })).ToArray();
        await Task.WhenAll(jobs);
        Check(writes==before+7,"lost or duplicate commands");
    } else if(mode=="readonly" || mode=="wrong"){
        Refuse(()=>client.WriteSingleRegister(0x400,1),"unauthorized write");
        Check(rejected==(mode=="wrong"?1:0)&&client.IsOpen && before==writes,"unauthorized write changed state");
    } else {
        Refuse(()=>{if(mode=="echo")client.WriteSingleRegister(5,0x7e7d);else client.TransactCustom(0x41,9,[],4);},mode+" accepted");
        Check(writes==before+1,"write retried");
        if(mode is "lost" or "tamper")Check(!client.IsOpen,"untrusted session not dropped");
    }
    client.Close(); await peer;
    Console.WriteLine("PASS WiFi "+mode);
}
Check(queries>=7,"no challenges");
Check(log.All(s=>!s.Contains(Key)&&!s.Contains(Convert.ToHexString(Encoding.ASCII.GetBytes(Key)))),"key in log");
Console.WriteLine("PASS original register and custom operations over signed wireless transport");

// The gateway disconnects idle sockets after two minutes. The PC must be
// able to stay in the editor without polling or sending commands to the MCU.
using (var quiet = new ModbusTcpClient { ReadTimeoutMs = 1200, WifiIdleIntervalMs = 200 })
{
    var peer = Serve("idle");
    await quiet.OpenWifiAsync("127.0.0.1", port, ct, Key);
    int previous = Volatile.Read(ref queries), originalWrites = writes;
    var until = Environment.TickCount64 + 1800;
    while (Volatile.Read(ref queries) < previous+2 && Environment.TickCount64 < until)
        await Task.Delay(25, ct);
    Check(Volatile.Read(ref queries) >= previous+2 && writes == originalWrites, "no gateway-only keepalive");
    quiet.Close();
    await peer;
    int stopped = queries;
    await Task.Delay(300, ct);
    Check(queries == stopped && !quiet.IsOpen, "keepalive survived Close");
    Console.WriteLine("PASS idle WiFi sessions stay open without sampling or replaying writes");
}

if (args is ["--gateway", string gateway])
{
    // Host-compiled C3 session code. The only simulated part is the STM32 reply.
    using var parser = System.Diagnostics.Process.Start(new System.Diagnostics.ProcessStartInfo(gateway, "--stdio")
    {
        RedirectStandardInput = true, RedirectStandardOutput = true, UseShellExecute = false, CreateNoWindow = true
    })!;
    var bridge = Task.Run(async () =>
    {
        using var socket = await listener.AcceptTcpClientAsync(ct);
        using var stream = socket.GetStream();
        while (true)
        {
            var header = new byte[7];
            try { await stream.ReadExactlyAsync(header, ct); } catch (EndOfStreamException) { break; }
            var body = new byte[U(header,4)-1];
            await stream.ReadExactlyAsync(body, ct);
            await parser.StandardInput.WriteLineAsync(Convert.ToHexString((byte[])[..header,..body]));
            var line = await parser.StandardOutput.ReadLineAsync(ct) ?? throw new Exception("C3 parser failed");
            await stream.WriteAsync(Convert.FromHexString(line), ct);
        }
    }, ct);
    await Open();
    client.WriteSingleRegister(0x0400, 1);
    client.WriteSingleRegister(0x04bf, 0x7d7e);
    client.WriteSingleRegister(0x0284, 1);
    client.WriteSingleRegister(0x0285, 0xa55a);
    client.TransactCustom(0x41, 2, new byte[14], 8);
    client.TransactCustom(0x41, 3, [0,5,0,0,0,0,128,..Enumerable.Repeat((byte)0x7e,128)], 12);
    client.TransactCustom(0x41, 4, new byte[6], 12);
    client.TransactCustom(0x41, 5, new byte[2], 9);
    client.TransactCustom(0x41, 6, [0,0,0,0,128], 137);
    client.TransactCustom(0x42, 1, [], 30);
    client.TransactCustom(0x42, 2, new byte[14], 4);
    client.TransactCustom(0x43, 1, new byte[8], 4);
    var status=client.ReadWifiSetup();
    Check(status.BoardId=="A0B2C3" && status.AccessIp=="192.168.4.1" && status.Ssid=="old","initial wifi profile");
    Refuse(()=>client.BeginWifiSetup("B0B2C3", 49, "other", "password"),"wrong board accepted");
    var started=client.BeginWifiSetup(status.BoardId, 42,"实验室","caseSensitive123");
    Check(started.Token==42 && started.Phase==1, "not queued");
    var saved=client.ReadWifiSetup();
    Check(saved.Phase==4 && saved.Token==42 && saved.Ssid=="实验室" && saved.RouterIp=="192.168.1.63", "handover");
    Check(log.All(l=>!l.Contains("caseSensitive123") && !l.Contains(Key) && !l.Contains("实验室")),"credential disclosure");
    Console.WriteLine("PASS desktop to C session, authenticated status, encrypted trial and new IP");
    client.Close();
    await bridge;
    parser.StandardInput.Close();
    await parser.WaitForExitAsync(ct);
    Check(parser.ExitCode==0, "C3 session or UART framing failed");
    Console.WriteLine("PASS C# to C3 production session, RS485/IOCF/network settings and both UART frame directions");
}

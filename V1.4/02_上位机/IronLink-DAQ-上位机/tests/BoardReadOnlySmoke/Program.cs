using System.Diagnostics;
using IndustrialFieldDataAcquisitionTerminal;

if (args.Length!=1) throw new ArgumentException("Specify the board IPv4 address; the test only reads status registers.");
using var client=new ModbusTcpClient();
using var timeout=new CancellationTokenSource(TimeSpan.FromSeconds(4));
await client.OpenAsync(args[0],5000,1,timeout.Token);
var times=new List<double>();
for(var i=0;i<10;i++) {
    var watch=Stopwatch.StartNew(); var values=client.ReadHoldingRegisters(0,3); watch.Stop();
    if(values.Length!=3) throw new Exception("Unexpected register count.");
    times.Add(watch.Elapsed.TotalMilliseconds); await Task.Delay(250);
}
Console.WriteLine($"10 read-only polls passed; average {times.Average():0.0} ms, maximum {times.Max():0.0} ms.");

#requires -Version 7.4
[CmdletBinding()]
param(
    [Parameter(Mandatory)][string]$Address,
    [string]$LogPath='build/network-test-listener.log'
)
$ErrorActionPreference='Stop'
$ip=[Net.IPAddress]::Parse($Address)
if($ip.AddressFamily -ne [Net.Sockets.AddressFamily]::InterNetwork){throw 'An IPv4 LAN address is required.'}
$fullLog=[IO.Path]::GetFullPath($LogPath)
$null=[IO.Directory]::CreateDirectory([IO.Path]::GetDirectoryName($fullLog))
Add-Type -TypeDefinition @'
using System;
using System.IO;
using System.Net;
using System.Net.Sockets;
using System.Security.Cryptography;
using System.Threading;
using System.Threading.Tasks;
public static class PicoNetworkTestListener {
    static readonly object gate = new object();
    static string log;
    static void Record(string text) {
        lock(gate) { File.AppendAllText(log,text+Environment.NewLine); Console.WriteLine(text); }
    }
    static async Task Serve(TcpListener listener,int mode,CancellationToken stop) {
        int rounds=mode==0?2:1;
        for(int round=0;round<rounds;++round) {
            using(TcpClient client=await listener.AcceptTcpClientAsync(stop)) {
                Record("ACCEPT port="+((IPEndPoint)listener.LocalEndpoint).Port+" round="+round+" peer="+client.Client.RemoteEndPoint);
                if(mode==1) { client.LingerState=new LingerOption(true,0); continue; }
                if(mode==2) { await Task.Delay(22000,stop); continue; }
                using(NetworkStream stream=client.GetStream()) {
                    byte[] buffer=new byte[255];
                    using(MemoryStream received=new MemoryStream()) {
                        while(true) {
                            int n=await stream.ReadAsync(buffer.AsMemory(),stop);
                            if(n==0) break;
                            received.Write(buffer,0,n);
                            if(mode==0) Record("READ port=19100 bytes="+received.Length);
                            if(received.Length>4096) throw new Exception("Unexpected extra bytes");
                            if(mode==3) for(int i=0;i<n;i+=7)
                                await stream.WriteAsync(buffer.AsMemory(i,Math.Min(7,n-i)),stop);
                        }
                        byte[] bytes=received.ToArray();
                        if(bytes.Length!=4096) throw new Exception("Wrong length: "+bytes.Length);
                        for(int i=0;i<bytes.Length;++i) if(bytes[i]!=(byte)i)
                            throw new Exception("Corrupt byte at "+i);
                        Record("PASS port="+((IPEndPoint)listener.LocalEndpoint).Port+" round="+round+
                            " bytes="+bytes.Length+" sha256="+Convert.ToHexString(SHA256.HashData(bytes)));
                    }
                }
            }
        }
    }
    static async Task CheckedServe(TcpListener listener,int mode,CancellationTokenSource stop) {
        try { await Serve(listener,mode,stop.Token); }
        catch(Exception error) {
            Record("FAIL port="+((IPEndPoint)listener.LocalEndpoint).Port+" "+error.Message);
            stop.Cancel();
            throw;
        }
    }
    public static void Run(string address,string path) {
        log=path;File.WriteAllText(log,"");
        var listeners=new TcpListener[4];
        using(var stop=new CancellationTokenSource(TimeSpan.FromSeconds(120))) {
            try {
                var work=new Task[4];
                for(int i=0;i<4;++i) {
                    listeners[i]=new TcpListener(IPAddress.Parse(address),19100+i);
                    if(i==2) listeners[i].Server.ReceiveBufferSize=1024;
                    listeners[i].Start(2);
                    work[i]=CheckedServe(listeners[i],i,stop);
                }
                Record("READY address="+address+" ports=19100-19103 deadline=120s");
                Task.WhenAll(work).GetAwaiter().GetResult();
                Record("PASS all controlled endpoint checks completed");
            } finally { foreach(var listener in listeners) if(listener!=null) listener.Stop(); }
        }
    }
}
'@
[PicoNetworkTestListener]::Run($Address,$fullLog)

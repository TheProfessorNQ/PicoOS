#requires -Version 7.4
[CmdletBinding()]
param(
    [string]$EthernetAddress='192.168.50.1',
    [string]$WifiAddress='192.168.2.6',
    [ValidateRange(1,60)][int]$Minutes=30,
    [string]$LogPath='build/network-sleep-listener.log',
    [string]$StopFile='build/network-sleep-listener.stop'
)
$ErrorActionPreference='Stop'
$log=[IO.Path]::GetFullPath($LogPath)
$stop=[IO.Path]::GetFullPath($StopFile)
if(Test-Path -LiteralPath $stop){throw 'Stop file already exists; choose a new session path.'}
if(Test-Path -LiteralPath $log){throw 'Log already exists; choose a new session path.'}
$null=[IO.Directory]::CreateDirectory([IO.Path]::GetDirectoryName($log))
Add-Type -TypeDefinition @'
using System;
using System.Collections.Generic;
using System.IO;
using System.Net;
using System.Net.Sockets;
using System.Text;
using System.Threading;
using System.Threading.Tasks;
public static class PicoSleepListener {
    static readonly object gate=new object();
    static readonly Dictionary<string,int> seen=new Dictionary<string,int>();
    static string log; static int nextId;
    static void Record(string value) {
        lock(gate) File.AppendAllText(log,DateTimeOffset.UtcNow.ToString("O")+" "+value+Environment.NewLine);
    }
    static async Task Client(TcpClient client,string route,CancellationToken stop) {
        int id=Interlocked.Increment(ref nextId);
        using(client) {
            client.NoDelay=true;
            Record("CONNECT route="+route+" id="+id+" peer="+client.Client.RemoteEndPoint);
            try {
                var stream=client.GetStream(); byte[] buffer=new byte[128];
                var line=new StringBuilder(32);
                while(true) {
                    int n=await stream.ReadAsync(buffer.AsMemory(),stop);
                    if(n==0) break;
                    for(int i=0;i<n;i++) {
                        byte b=buffer[i];
                        if(b==10 || b==13) {
                            if(line.Length==0) continue;
                            string text=line.ToString();line.Clear();
                            if(text!="PROBE" && text!=route+"1" && text!=route+"2")
                                throw new IOException("unexpected test token");
                            lock(gate) {
                                if(text!="PROBE") {
                                    if(seen.ContainsKey(text)) Record("FAIL DUPLICATE token="+text+" id="+id);
                                    else {
                                        seen[text]=id;
                                        if(text.EndsWith("2") && (!seen.ContainsKey(route+"1") || seen[route+"1"]==id))
                                            Record("FAIL RECONNECT_REQUIRED route="+route);
                                    }
                                }
                                Record("RX route="+route+" id="+id+" token="+text);
                            }
                            byte[] reply=Encoding.ASCII.GetBytes("ECHO "+text+"\r\n");
                            await stream.WriteAsync(reply.AsMemory(),stop);
                            Record("TX route="+route+" id="+id+" token="+text);
                        } else {
                            if(b<32 || b>126 || line.Length>=32) throw new IOException("invalid test line");
                            line.Append((char)b);
                        }
                    }
                }
                if(line.Length!=0) Record("FAIL INCOMPLETE_LINE route="+route+" id="+id);
            } catch(OperationCanceledException) { }
              catch(IOException e) { Record("CLOSE_DETAIL route="+route+" id="+id+" reason="+e.Message); }
            finally {Record("CLOSE route="+route+" id="+id);}
        }
    }
    static async Task Serve(TcpListener listener,string route,CancellationToken stop) {
        var clients=new List<Task>();
        try {
            while(!stop.IsCancellationRequested) {
                TcpClient client=await listener.AcceptTcpClientAsync(stop);
                clients.RemoveAll(t=>t.IsCompleted);
                if(clients.Count>=8) {client.Dispose();Record("FAIL CLIENT_LIMIT route="+route);continue;}
                clients.Add(Client(client,route,stop));
            }
        } catch(OperationCanceledException) { }
        finally {await Task.WhenAll(clients);}
    }
    static async Task Probe(string address,CancellationToken stop) {
        using(var client=new TcpClient()) {
            await client.ConnectAsync(IPAddress.Parse(address),19000,stop);
            var stream=client.GetStream();
            await stream.WriteAsync(Encoding.ASCII.GetBytes("PROBE\r\n").AsMemory(),stop);
            byte[] expected=Encoding.ASCII.GetBytes("ECHO PROBE\r\n"), reply=new byte[expected.Length];
            await stream.ReadExactlyAsync(reply.AsMemory(),stop);
            if(!reply.AsSpan().SequenceEqual(expected)) throw new IOException("local echo self-check failed");
        }
    }
    public static async Task Run(string ethernet,string wifi,string path,string stopFile,int minutes) {
        log=path;
        var a=new TcpListener(IPAddress.Parse(ethernet),19000);
        var b=new TcpListener(IPAddress.Parse(wifi),19000);
        using(var stop=new CancellationTokenSource(TimeSpan.FromMinutes(minutes))) {
            Task ta=Task.CompletedTask,tb=Task.CompletedTask;
            try {
                a.Start(4);b.Start(4);
                ta=Serve(a,"ETH",stop.Token);tb=Serve(b,"WIFI",stop.Token);
                using(var probe=new CancellationTokenSource(TimeSpan.FromSeconds(5))) {
                    await Probe(ethernet,probe.Token);await Probe(wifi,probe.Token);
                }
                Record("READY SELF_CHECK_PASS ethernet="+ethernet+":19000 wifi="+wifi+":19000 minutes="+minutes);
                Console.WriteLine("Both listeners ready; local echo self-checks passed. Log: "+path);
                while(!stop.IsCancellationRequested && !File.Exists(stopFile)) await Task.Delay(250,stop.Token);
            } catch(OperationCanceledException) { }
            finally {
                stop.Cancel();a.Stop();b.Stop();await Task.WhenAll(ta,tb);
                Record("STOP unique_test_tokens="+seen.Count);
            }
        }
    }
}
'@
[PicoSleepListener]::Run($EthernetAddress,$WifiAddress,$log,$stop,$Minutes).GetAwaiter().GetResult()

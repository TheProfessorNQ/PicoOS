// Bounded BOOTP request generator for the isolated Ethernet 2 test cable.
// Never applies returned addresses to Windows and never operates a server.
using System;
using System.Collections;
using System.IO;
using System.Net;
using System.Net.Sockets;

public static class PicoBootpTestClient {
    static readonly byte[] Mac={0x02,0x50,0x49,0x43,0x4f,0x01};
    static readonly byte[] Xid={0x50,0x49,0x43,0x4f};
    static bool Equal(byte[] a,int offset,byte[] b) {
        if(a.Length-offset<b.Length)return false;
        for(int i=0;i<b.Length;i++)if(a[offset+i]!=b[i])return false;
        return true;
    }
    public static byte[] Request(int elapsed) {
        var p=new byte[300];p[0]=1;p[1]=1;p[2]=6;
        Xid.CopyTo(p,4);p[8]=(byte)(elapsed>>8);p[9]=(byte)elapsed;
        p[10]=128; // Broadcast reply; ciaddr/yiaddr/siaddr/giaddr remain zero.
        Mac.CopyTo(p,28);
        new byte[]{99,130,83,99,255}.CopyTo(p,236);
        // RFC1048 cookie, END, padding. No DHCP message-type option: BOOTP.
        return p;
    }
    static bool IsReply(byte[] p,int n) {
        return n>=236 && p[0]==2 && p[1]==1 && p[2]==6 &&
            Equal(p,4,Xid) && Equal(p,28,Mac);
    }
    static Socket Open(IPAddress address) {
        var s=new Socket(AddressFamily.InterNetwork,SocketType.Dgram,ProtocolType.Udp);
        try {
            s.ExclusiveAddressUse=false;
            s.SetSocketOption(SocketOptionLevel.Socket,SocketOptionName.ReuseAddress,true);
            s.SetSocketOption(SocketOptionLevel.IP,SocketOptionName.PacketInformation,true);
            s.EnableBroadcast=true;s.Bind(new IPEndPoint(address,68));return s;
        }catch{s.Dispose();throw;}
    }
    static void SelfTest() {
        var p=Request(258);
        if(p.Length!=300 || p[0]!=1 || p[1]!=1 || p[2]!=6 || p[3]!=0 ||
           p[8]!=1 || p[9]!=2 || p[10]!=128 || !Equal(p,4,Xid) ||
           !Equal(p,28,Mac) || !Equal(p,236,new byte[]{99,130,83,99,255}))
            throw new Exception("BOOTP request layout failed");
        for(int i=12;i<28;i++)if(p[i]!=0)throw new Exception("Unexpected address/relay");
        if(IsReply(p,p.Length))throw new Exception("Request accepted as reply");
        p[0]=2;if(!IsReply(p,p.Length))throw new Exception("Reply match failed");
        p[4]^=1;if(IsReply(p,p.Length))throw new Exception("Foreign transaction accepted");
        p[4]^=1;p[28]^=2;if(IsReply(p,p.Length))throw new Exception("Foreign MAC accepted");
        if(IsReply(p,235))throw new Exception("Short reply accepted");
        Console.WriteLine("BOOTP client packet checks passed");
    }
    public static int Main(string[] args) {
        try {
            if(args.Length==1 && args[0]=="--self-test"){SelfTest();return 0;}
            if(args.Length!=4)throw new ArgumentException("Expected interface, log, stop-file, seconds");
            int index=int.Parse(args[0]),seconds=int.Parse(args[3]);
            if(index<=0 || seconds<1 || seconds>300)throw new ArgumentException("Invalid bounded runtime");
            Action<string> log=t=>File.AppendAllText(args[1],DateTime.UtcNow.ToString("O")+" "+t+Environment.NewLine);
            using(var receive=Open(IPAddress.Any))using(var local=Open(IPAddress.Parse("192.168.50.1"))){
                var clock=System.Diagnostics.Stopwatch.StartNew();long next=0;int sent=0,replies=0,errors=0;
                log("READY interface="+index+" source=192.168.50.1:68 mac=02:50:49:43:4F:01 seconds="+seconds+
                    " rate=1/sec BOOTP-only; replies logged, never applied to Windows");
                while(clock.Elapsed.TotalSeconds<seconds && !File.Exists(args[2])) {
                    if(clock.ElapsedMilliseconds>=next){
                        next=clock.ElapsedMilliseconds+1000;
                        try {local.SendTo(Request((int)clock.Elapsed.TotalSeconds),new IPEndPoint(IPAddress.Broadcast,67));sent++;}
                        catch(SocketException e){errors++;log("SEND ERROR "+e.SocketErrorCode);}
                        log("SENT="+sent+" errors="+errors);
                    }
                    var ready=new ArrayList{receive,local};Socket.Select(ready,null,null,100000);
                    foreach(Socket socket in ready){
                        var p=new byte[2048];EndPoint peer=new IPEndPoint(IPAddress.Any,0);
                        SocketFlags flags=SocketFlags.None;IPPacketInformation info;
                        int n=socket.ReceiveMessageFrom(p,0,p.Length,ref flags,ref peer,out info);
                        if(info.Interface!=index || ((IPEndPoint)peer).Port!=67 ||
                           (flags&SocketFlags.Truncated)!=0 || !IsReply(p,n))continue;
                        replies++;log("BOOTP REPLY socket="+(socket==local?"bound":"wildcard")+" peer="+peer+" bytes="+n+" assigned="+
                            p[16]+"."+p[17]+"."+p[18]+"."+p[19]+" interface="+info.Interface);
                    }
                }
                // Windows may deliver the same broadcast to both bound sockets.
                log("STOPPED sent="+sent+" reply_observations="+replies+" errors="+errors);
            }
            return 0;
        }catch(Exception e){Console.Error.WriteLine(e);return 1;}
    }
}

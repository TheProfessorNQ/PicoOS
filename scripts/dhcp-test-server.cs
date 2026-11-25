// Isolated Windows test helper, not a general-purpose DHCP service.
// One approved interface/MAC/address, no relay, gateway, DNS or address pool.
using System;
using System.Collections;
using System.Collections.Generic;
using System.IO;
using System.Net;
using System.Net.Sockets;

public static class PicoDhcpTestServer {
    static string Hex(byte[] bytes,int offset,int length) {return BitConverter.ToString(bytes,offset,length).Replace("-","");}
    public static int Main(string[] args) {
        try {
            if(args.Length==1 && args[0]=="--self-test"){SelfTest();Console.WriteLine("DHCP helper packet checks passed");return 0;}
            if(args.Length!=4)throw new ArgumentException("Expected interface, log, stop-file, minutes");
            int index=int.Parse(args[0]),minutes=int.Parse(args[3]);
            if(index<=0 || minutes<1 || minutes>45)throw new ArgumentException("Invalid interface/runtime limit");
            Run(index,args[1],args[2],minutes);return 0;
        }catch(Exception e){Console.Error.WriteLine(e);return 1;}
    }
    static readonly byte[] Server={192,168,50,1}, Client={192,168,50,2};
    static readonly byte[] Mac={0x26,0x19,0xcf,0x68,0x2d,0x0d};
    static bool Equal(byte[] a,int at,byte[] b) {
        for(int i=0;i<b.Length;++i) if(a[at+i]!=b[i])return false;
        return true;
    }
    public static byte[] Reply(byte[] p,int n,out string description) {
        description="";
        if(n<240 || n>576 || p[0]!=1 || p[1]!=1 || p[2]!=6 ||
           !Equal(p,28,Mac) || !Equal(p,24,new byte[4]) ||
           !Equal(p,236,new byte[]{99,130,83,99}))return null;
        byte type=0;byte[] requested=null,server=null;bool end=false;
        var seen=new HashSet<byte>();
        for(int i=240;i<n;){
            byte code=p[i++];if(code==255){end=true;break;}if(code==0)continue;
            if(i==n)return null;int size=p[i++];if(size>n-i)return null;
            if(code==53 || code==50 || code==54){
                if(!seen.Add(code) || size!=(code==53?1:4))return null;
                if(code==53)type=p[i];
                else {var v=new byte[4];Array.Copy(p,i,v,0,4);if(code==50)requested=v;else server=v;}
            }
            i+=size;
        }
        if(!end || (type!=1 && type!=3))return null;
        if(server!=null && !Equal(server,0,Server))return null;
        if(type==3 && !(requested!=null?Equal(requested,0,Client):Equal(p,12,Client)))return null;
        var r=new List<byte>(new byte[240]);
        r[0]=2;r[1]=1;r[2]=6;
        for(int i=4;i<8;++i)r[i]=p[i];
        r[10]=p[10];r[11]=p[11];
        for(int i=0;i<4;++i){r[12+i]=p[12+i];r[16+i]=Client[i];r[20+i]=Server[i];}
        for(int i=0;i<6;++i)r[28+i]=Mac[i];
        r[236]=99;r[237]=130;r[238]=83;r[239]=99;
        Action<byte,byte[]> option=(code,v)=>{r.Add(code);r.Add((byte)v.Length);r.AddRange(v);};
        option(53,new byte[]{(byte)(type==1?2:5)});option(54,Server);
        option(1,new byte[]{255,255,255,0});
        option(51,new byte[]{0,0,1,44}); // 300 seconds
        option(58,new byte[]{0,0,0,150});
        option(59,new byte[]{0,0,1,6});  // 262 seconds
        r.Add(255);while(r.Count<300)r.Add(0);
        description=(type==1?"OFFER":Equal(p,12,Client)?"ACK RENEW/REBIND":"ACK INITIAL")+
            " xid="+Hex(p,4,4)+" ip=192.168.50.2 lease=300 t1=150 t2=262";
        return r.ToArray();
    }
    static Socket Open(IPAddress address) {
        var s=new Socket(AddressFamily.InterNetwork,SocketType.Dgram,ProtocolType.Udp);
        try {
            // Own both wildcard broadcast reception and the specific source
            // endpoint. Read both sockets; no unicast renewal is stranded.
            s.ExclusiveAddressUse=false;s.SetSocketOption(SocketOptionLevel.Socket,SocketOptionName.ReuseAddress,true);
            s.SetSocketOption(SocketOptionLevel.IP,SocketOptionName.PacketInformation,true);
            s.EnableBroadcast=true;s.Bind(new IPEndPoint(address,67));return s;
        }catch{s.Dispose();throw;}
    }
    public static void Run(int index,string log,string stop,int minutes) {
        Action<string> record=t=>File.AppendAllText(log,DateTime.UtcNow.ToString("O")+" "+t+Environment.NewLine);
        using(var receive=Open(IPAddress.Any))using(var local=Open(new IPAddress(Server))){
            var deadline=DateTime.UtcNow.AddMinutes(minutes);var bytes=new byte[2048];
            record("READY interface="+index+" server=192.168.50.1 client=192.168.50.2 mac="+Hex(Mac,0,6)+
                " lease=300 t1=150 t2=262 automatic_stop="+deadline.ToString("O"));
            while(DateTime.UtcNow<deadline && !File.Exists(stop)){
                var ready=new ArrayList{receive,local};Socket.Select(ready,null,null,200000);
                foreach(Socket socket in ready){
                    EndPoint peer=new IPEndPoint(IPAddress.Any,0);SocketFlags flags=SocketFlags.None;IPPacketInformation info;
                    int n=socket.ReceiveMessageFrom(bytes,0,bytes.Length,ref flags,ref peer,out info);
                    record("DATAGRAM bytes="+n+" interface="+info.Interface+" destination="+info.Address+" peer="+peer+" flags="+flags);
                    if(info.Interface!=index || ((IPEndPoint)peer).Port!=68 || (flags&SocketFlags.Truncated)!=0)continue;
                    if(n>=34)record("RX bytes="+n+" via="+info.Interface+" peer="+peer+" mac="+Hex(bytes,28,6));
                    string description;var reply=Reply(bytes,n,out description);if(reply==null)continue;
                    bool renew=Equal(bytes,12,Client) && (bytes[10]&128)==0;
                    // Specific bound source plus adapter-scoped firewall rules;
                    // broadcasts cannot leave another PC interface.
                    var destination=new IPEndPoint(renew?new IPAddress(Client):IPAddress.Broadcast,68);
                    local.SendTo(reply,destination);record(description+" via="+info.Interface+" to="+destination);
                }
            }
            record("STOPPED");
        }
    }
    public static void SelfTest() {
        byte[] request=new byte[300];request[0]=1;request[1]=1;request[2]=6;
        Mac.CopyTo(request,28);new byte[]{99,130,83,99}.CopyTo(request,236);
        request[240]=53;request[241]=1;request[242]=1;request[243]=255;
        string description;var reply=Reply(request,request.Length,out description);
        if(reply==null || reply[242]!=2 || !Equal(reply,16,Client))throw new Exception("Offer failed");
        request[242]=3;Client.CopyTo(request,12);
        if(Reply(request,300,out description)==null || !description.StartsWith("ACK RENEW"))throw new Exception("Renewal failed");
        request[28]^=1;if(Reply(request,300,out description)!=null)throw new Exception("Foreign MAC accepted");
        request[28]^=1;request[12]=10;if(Reply(request,300,out description)!=null)throw new Exception("Foreign address accepted");
        if(Reply(request,239,out description)!=null)throw new Exception("Truncated packet accepted");
    }
}

using System;
using System.IO;
using System.Text;
using System.Collections.Generic;
using System.Net;
using System.Net.NetworkInformation;
using System.Net.Sockets;
using System.Net.Security;
using System.Security.Cryptography;
using System.Security.Cryptography.X509Certificates;
using System.Security.Authentication;
using System.Threading;
using System.Windows.Forms;
using System.Drawing;

// Optional process. Nothing listens until the user picks files and presses Start.
static class Usb {
    [System.Runtime.InteropServices.DllImport("kernel32.dll",CharSet=System.Runtime.InteropServices.CharSet.Unicode)]
    static extern Microsoft.Win32.SafeHandles.SafeFileHandle CreateFile(string name,uint access,uint share,IntPtr security,uint creation,uint flags,IntPtr template);
    [System.Runtime.InteropServices.DllImport("kernel32.dll")]
    static extern bool DeviceIoControl(Microsoft.Win32.SafeHandles.SafeFileHandle h,uint code,byte[] input,int length,byte[] output,int size,out int count,IntPtr overlap);
    public static void Require(string path){
        string absolute=Path.GetFullPath(path),root=Path.GetPathRoot(absolute);
        if(root.Length!=3||root[1]!=':'||root.Equals(Path.GetPathRoot(Environment.SystemDirectory),StringComparison.OrdinalIgnoreCase))throw new IOException("External USB storage only.");
        using(var handle=CreateFile(@"\\.\"+root.Substring(0,2),0,7,IntPtr.Zero,3,0,IntPtr.Zero)){
            byte[] descriptor=new byte[4096];int read;
            // IOCTL_STORAGE_QUERY_PROPERTY, StorageDeviceProperty, STORAGE_DEVICE_DESCRIPTOR.BusType
            if(handle.IsInvalid||!DeviceIoControl(handle,0x2d1400,new byte[12],12,descriptor,descriptor.Length,out read,IntPtr.Zero)||read<32||BitConverter.ToInt32(descriptor,28)!=7)
                throw new IOException("Select an external USB drive.");
        }
        for(string p=absolute;p!=null;p=Path.GetDirectoryName(p))
            if((File.GetAttributes(p)&FileAttributes.ReparsePoint)!=0)throw new IOException("Linked folders cannot be shared.");
    }
}
sealed partial class Session : IDisposable {
    readonly string formKey=BitConverter.ToString(RandomBytes(16)).Replace("-","");
    string Form(string html){return html.Replace("method=post>","method=post><input type=hidden name=key value='"+formKey+"'>");}
    readonly object gate=new object();
    readonly Dictionary<string,DateTime> cookies=new Dictionary<string,DateTime>();
    readonly SemaphoreSlim slots=new SemaphoreSlim(12);
    readonly List<TcpClient> live=new List<TcpClient>();
    readonly TcpListener listener;
    readonly X509Certificate2 cert;
    readonly string[] paths;
    readonly List<FileStream> pinned=new List<FileStream>();
    readonly string host;
    readonly bool persist;
    volatile bool stopped;
    string code;
    int errors;
    DateTime expiry;
    static string StateDir {get{return Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData),"DriveX");}}
    static string CertFile {get{return Path.Combine(StateDir,"share-cert.dat");}}
    static string TrustFile {get{return Path.Combine(StateDir,"trusted.dat");}}
    static X509Certificate2 LoadOrCreateCert(IPAddress ip,bool persist){
        if(persist&&File.Exists(CertFile)){
            try{
                byte[] plain=ProtectedData.Unprotect(File.ReadAllBytes(CertFile),null,DataProtectionScope.CurrentUser);
                int sep=Array.IndexOf(plain,(byte)'\n');
                if(sep>0&&Encoding.UTF8.GetString(plain,0,sep)==ip.ToString()){
                    byte[] pfx=new byte[plain.Length-sep-1];
                    Buffer.BlockCopy(plain,sep+1,pfx,0,pfx.Length);
                    var loaded=new X509Certificate2(pfx,"",X509KeyStorageFlags.UserKeySet|X509KeyStorageFlags.Exportable);
                    if(loaded.NotAfter>DateTime.UtcNow.AddDays(1))return loaded;
                    loaded.Dispose();
                }
            }catch{}
        }
        using(var rsa=RSA.Create()){
            rsa.KeySize=2048;
            var req=new CertificateRequest("CN="+ip,rsa,HashAlgorithmName.SHA256,RSASignaturePadding.Pkcs1);
            var san=new SubjectAlternativeNameBuilder();san.AddIpAddress(ip);
            req.CertificateExtensions.Add(san.Build());
            var usages=new OidCollection();usages.Add(new Oid("1.3.6.1.5.5.7.3.1"));
            req.CertificateExtensions.Add(new X509EnhancedKeyUsageExtension(usages,false));
            using(var raw=req.CreateSelfSigned(DateTimeOffset.UtcNow.AddMinutes(-5),DateTimeOffset.UtcNow.AddDays(30))){
                byte[] pfx=raw.Export(X509ContentType.Pfx,"");
                if(persist){
                    try{
                        Directory.CreateDirectory(StateDir);
                        byte[] head=Encoding.UTF8.GetBytes(ip+"\n");
                        byte[] blob=new byte[head.Length+pfx.Length];
                        Buffer.BlockCopy(head,0,blob,0,head.Length);
                        Buffer.BlockCopy(pfx,0,blob,head.Length,pfx.Length);
                        File.WriteAllBytes(CertFile,ProtectedData.Protect(blob,null,DataProtectionScope.CurrentUser));
                    }catch{}
                }
                return new X509Certificate2(pfx,"",X509KeyStorageFlags.UserKeySet);
            }
        }
    }
    void LoadTrusted(){
        if(!persist||!File.Exists(TrustFile))return;
        try{
            byte[] plain=ProtectedData.Unprotect(File.ReadAllBytes(TrustFile),null,DataProtectionScope.CurrentUser);
            foreach(string line in Encoding.UTF8.GetString(plain).Split('\n')){
                string[] parts=line.Trim().Split('|');long ticks;
                if(parts.Length==2&&long.TryParse(parts[1],out ticks)){
                    DateTime until=new DateTime(ticks,DateTimeKind.Utc);
                    if(until>DateTime.UtcNow)cookies[parts[0]]=until;
                }
            }
        }catch{}
    }
    void SaveTrusted(){
        if(!persist)return;
        try{
            Directory.CreateDirectory(StateDir);
            var sb=new StringBuilder();int saved=0;
            foreach(var kv in cookies){
                if(kv.Value>DateTime.UtcNow.AddHours(1)&&saved++<16)sb.Append(kv.Key).Append('|').Append(kv.Value.Ticks).Append('\n');
            }
            if(sb.Length==0){if(File.Exists(TrustFile))File.Delete(TrustFile);return;}
            File.WriteAllBytes(TrustFile,ProtectedData.Protect(Encoding.UTF8.GetBytes(sb.ToString()),null,DataProtectionScope.CurrentUser));
        }catch{}
    }
    public string Url { get {return "https://"+host+"/";} }
    public string Fingerprint {get {using(var sha=SHA256.Create())return BitConverter.ToString(sha.ComputeHash(cert.RawData)).Replace("-","");}}
    public int Count {get {lock(gate){int count=0;foreach(var until in cookies.Values)if(until>DateTime.UtcNow)count++;return count;}}}
    public string Status {get {lock(gate)return code==null||DateTime.UtcNow>=expiry?"Code used or expired":code+"     "+(int)(expiry-DateTime.UtcNow).TotalSeconds+"s";}}
    static byte[] RandomBytes(int n){
        byte[] b=new byte[n];using(var rng=RandomNumberGenerator.Create())rng.GetBytes(b);return b;
    }
    public string NewCode(){
        lock(gate){
            errors=0;expiry=DateTime.UtcNow.AddMinutes(3);
            code=(BitConverter.ToUInt32(RandomBytes(4),0)%1000000).ToString("D6");
            return code;
        }
    }
    public void Revoke(){
        lock(gate){
            code=null;cookies.Clear();
            if(persist)try{if(File.Exists(TrustFile))File.Delete(TrustFile);}catch{}
            foreach(var c in live)c.Close();
        }
    }
    public Session(IPAddress ip,string[] files,int port,string root=null,bool upload=false,bool downloads=false){
        downloadsOnly=downloads;
        drive=root;canUpload=upload;
        persist=!IPAddress.IsLoopback(ip);
        paths=(string[])files.Clone();
        cert=LoadOrCreateCert(ip,persist);
        LoadTrusted();
        listener=new TcpListener(ip,port);listener.ExclusiveAddressUse=true;
        try {
            foreach(var path in paths){
                if(!IPAddress.IsLoopback(ip))Usb.Require(path);
                if((File.GetAttributes(path)&FileAttributes.ReparsePoint)!=0)throw new IOException("Select regular files only.");
                pinned.Add(File.Open(path,FileMode.Open,FileAccess.Read,FileShare.Read));
            }
            listener.Start(24);
        }catch{Dispose();throw;}
        host=listener.LocalEndpoint.ToString();
        NewCode();new Thread(Accept){IsBackground=true}.Start();
    }
    void Accept(){
        while(!stopped){
            try {
                var client=listener.AcceptTcpClient();
                if(!slots.Wait(3000)){client.Close();continue;}
                lock(gate){if(stopped){client.Close();return;}live.Add(client);}
                ThreadPool.QueueUserWorkItem(delegate{
                    try{Serve(client);}catch(Exception){}
                    finally{client.Close();lock(gate)live.Remove(client);slots.Release();}
                });
            } catch(SocketException){if(stopped)return;}
              catch(ObjectDisposedException){return;}
        }
    }
    static string Html(string value){return WebUtility.HtmlEncode(value);}
    const string Head="<!doctype html><meta name=viewport content='width=device-width,initial-scale=1'><meta charset=utf-8><title>DriveX</title><style>body{background:#141619;color:#eee;font:17px system-ui;margin:9vw auto;padding:18px;max-width:520px}h1{font-size:26px}p{color:#bbc4cb}a,button,input{display:block;padding:15px;margin:14px 0;background:#272d33;color:#87d4ff;border:0;border-radius:10px;text-decoration:none;font-size:17px;overflow-wrap:anywhere}button{background:#8ad5ff;color:#111}input[type=text]{width:90%;letter-spacing:5px}small{color:#8ad5ff}[hidden]{display:none}input[type=file],progress{box-sizing:border-box;width:100%}</style><small>DriveX &nbsp; / &nbsp; Wi-Fi</small>";
    const string Login="<h1>Connect this device</h1><p>Enter the code shown on your PC.</p><form action=/pair method=post><input name=code type=text inputmode=numeric pattern='[0-9]{6}' maxlength=6 autocomplete=off required><label><input style='display:inline' type=checkbox name=trust value=1> Trust this browser until sharing stops (up to 8 hours)</label><button>Connect</button></form>";
    static void Send(Stream stream,string status,string body,string extra=""){
        byte[] bytes=Encoding.UTF8.GetBytes(Head+body);
        Headers(stream,status,"text/html; charset=utf-8",bytes.Length,extra);
        stream.Write(bytes,0,bytes.Length);
    }
    static void Headers(Stream stream,string status,string type,long size,string extra){
        string text="HTTP/1.1 "+status+"\r\nConnection: close\r\nCache-Control: no-store\r\nX-Content-Type-Options: nosniff\r\nContent-Security-Policy: default-src 'none'; img-src 'self'; script-src 'self'; connect-src 'self'; style-src 'unsafe-inline'; form-action 'self'; frame-ancestors 'none'\r\nReferrer-Policy: same-origin\r\nContent-Type: "+type+"\r\nContent-Length: "+size+"\r\n"+extra+"\r\n";
        byte[] bytes=Encoding.ASCII.GetBytes(text);stream.Write(bytes,0,bytes.Length);
    }
    static string Line(Stream s,ref int budget){
        var b=new StringBuilder();
        while(--budget>0){
            int ch=s.ReadByte();if(ch<0||ch>126)throw new IOException();
            if(ch==13&&s.ReadByte()==10)return b.ToString();
            if(ch<32)throw new IOException();b.Append((char)ch);
        }
        throw new IOException();
    }
    void Serve(TcpClient client){
        client.ReceiveTimeout=30000;client.SendTimeout=30000;client.NoDelay=true;
        client.ReceiveBufferSize=2097152;client.SendBufferSize=2097152;
        using(var stream=new SslStream(client.GetStream(),false)){
            stream.AuthenticateAsServer(cert,false,SslProtocols.Tls12,false);
            try{
            int budget=12288;
            string[] req=Line(stream,ref budget).Split(' ');
            if(req.Length!=3||req[2]!="HTTP/1.1")throw new IOException();
            var headers=new Dictionary<string,string>(StringComparer.OrdinalIgnoreCase);
            while(true){
                string row=Line(stream,ref budget);if(row=="")break;
                int colon=row.IndexOf(':');if(colon<1)throw new IOException();
                headers.Add(row.Substring(0,colon),row.Substring(colon+1).Trim());
            }
            if(headers["Host"]!=host||headers.ContainsKey("Transfer-Encoding"))throw new IOException();
            string token="";
            if(headers.ContainsKey("Cookie"))foreach(string c in headers["Cookie"].Split(';')){
                string v=c.Trim();if(v.StartsWith("__Host-dx=",StringComparison.Ordinal))token=v.Substring(10);
            }
            if(req[0]=="POST"&&req[1]=="/upload"){Upload(stream,headers,token);return;}
            if(req[0]=="POST"&&req[1]=="/upload-part"){UploadPart(stream,headers,token);return;}
            if(req[0]=="POST"&&req[1]=="/upload-finish"){UploadFinish(stream,headers,token);return;}
            if(req[0]=="POST"&&req[1]=="/clipboard"){SetClipboard(stream,headers,token);return;}
            if(req[0]=="POST"&&req[1]=="/download"){DownloadFromUrl(stream,headers,token);return;}
            if(req[0]=="POST"&&req[1]=="/download-pause"){PauseDownload(stream,token);return;}
            if(req[0]=="POST"&&req[1]=="/download-resume"){ResumeDownload(stream,token);return;}
            if(req[0]=="POST"&&req[1]=="/download-cancel"){CancelDownload(stream,token);return;}
            if(req[0]=="POST"&&req[1]=="/mkdir"){MakeDir(stream,headers,token);return;}
            if(req[0]=="POST"&&req[1]=="/rename"){RenameItem(stream,headers,token);return;}
            if(req[0]=="POST"&&req[1]=="/delete"){DeleteItems(stream,headers,token);return;}
            if(req[0]=="POST"&&req[1]=="/copy"){CopyOrMoveItems(stream,headers,token);return;}
            if(req[0]=="POST"){
                int len=int.Parse(headers["Content-Length"]);
                if(len<0||len>512)throw new IOException();
                string body="";
                for(int i=0;i<len;i++){int ch=stream.ReadByte();if(ch<0)throw new IOException();body+=(char)ch;}
                string origin;
                if((headers.TryGetValue("Origin",out origin)&&origin!="https://"+host&&origin!="null")||
                   !headers["Content-Type"].Split(';')[0].Trim().Equals("application/x-www-form-urlencoded",StringComparison.OrdinalIgnoreCase)||
                   !(body=="key="+formKey||body.StartsWith("key="+formKey+"&",StringComparison.Ordinal))){
                    Send(stream,"403 Forbidden","<p>Reopen the pairing page and enter a new code.</p>"+Form(Login));return;
                }
                body=body.Length>36?body.Substring(37):"";
                if(req[1]=="/logout"){
                    lock(gate)cookies.Remove(token);
                    Send(stream,"303 See Other","","Location: /\r\nSet-Cookie: __Host-dx=; Secure; HttpOnly; Path=/; SameSite=Strict; Max-Age=0\r\n");return;
                }
                if(req[1]!="/pair")throw new IOException();
                bool trusted=body.EndsWith("&trust=1",StringComparison.Ordinal);
                bool valid;
                lock(gate){
                    valid=!stopped&&code!=null&&expiry>DateTime.UtcNow&&body=="code="+code+(trusted?"&trust=1":"");
                    if(valid){
                        code=null;token=BitConverter.ToString(RandomBytes(32)).Replace("-","");
                        cookies[token]=trusted?DateTime.UtcNow.AddDays(30):DateTime.UtcNow.AddMinutes(15);
                        if(trusted)SaveTrusted();
                    }else if(++errors>=5)code=null;
                }
                if(!valid){Send(stream,"403 Forbidden","<p>Invalid or expired code. Check DriveX.</p>"+Form(Login));return;}
                Send(stream,"303 See Other","","Location: /\r\nSet-Cookie: __Host-dx="+token+"; Secure; HttpOnly; Path=/; SameSite=Strict"+(trusted?"; Max-Age=28800":"")+"\r\n");return;
            }
            if(req[0]!="GET")throw new IOException();
            DateTime until;bool allowed;
            lock(gate)allowed=!stopped&&cookies.TryGetValue(token,out until)&&until>DateTime.UtcNow;
            if(!allowed){
                if(req[1]=="/ping"){Send(stream,"401 Unauthorized","<p>Pair required</p>");return;}
                Send(stream,"200 OK",Form(Login));return;
            }
            if(req[1]=="/ping"){byte[] ok=Encoding.ASCII.GetBytes("ok");Headers(stream,"200 OK","text/plain",ok.Length,"");stream.Write(ok,0,ok.Length);return;}
            if(req[1]=="/clipboard"){GetClipboard(stream);return;}
            if(drive!=null&&req[1].StartsWith("/zip/",StringComparison.Ordinal)){ZipFolder(stream,req[1].Substring(5),token);return;}
            if(drive!=null&&req[1]=="/download-status"){DownloadStatus(stream);return;}
            if(canUpload&&drive!=null&&req[1]=="/send.js"){Script(stream);return;}
            if(drive!=null&&req[1].StartsWith("/thumb/",StringComparison.Ordinal)){Thumbnails(stream,req[1].Substring(7),token);return;}
            if(drive!=null&&!downloadsOnly&&req[1].StartsWith("/files/",StringComparison.Ordinal)){MobileList(stream,req[1].Substring(7));return;}
            if(drive!=null && (req[1]=="/downloads"||downloadsOnly&&req[1]=="/")){Downloads(stream,req[1]=="/");return;}
            if(drive!=null){
                string range=null;headers.TryGetValue("Range",out range);
                Browse(stream,req[1],range);return;
            }
            if(req[1]=="/"){
                var body=new StringBuilder("<h1>Shared files</h1><p>Read only · Tap a file to download</p>");
                for(int i=0;i<paths.Length;i++)body.Append("<a href='/get/"+i+"'>"+Html(Path.GetFileName(paths[i]))+"</a>");
                Send(stream,"200 OK",Form(body+"<form method=post action=/logout><button>Disconnect</button></form>"));return;
            }
            int index;
            if(!req[1].StartsWith("/get/",StringComparison.Ordinal)||!int.TryParse(req[1].Substring(5),out index)||index<0||index>=paths.Length){Send(stream,"404 Not Found","Not found");return;}
            string file=paths[index];
            if((File.GetAttributes(file)&FileAttributes.ReparsePoint)!=0)return;
            var input=pinned[index];
            lock(input){
                input.Position=0;
                Headers(stream,"200 OK","application/octet-stream",input.Length,"Content-Disposition: attachment; filename*=UTF-8''"+Uri.EscapeDataString(Path.GetFileName(file))+"\r\n");
                input.CopyTo(stream,262144);
            }
            }catch(Exception){
                Send(stream,"400 Bad Request","<p>Could not process request. <a href='/'>Return to DriveX</a></p>");
            }
        }
    }
    public void Dispose(){stopped=true;listener.Stop();Revoke();foreach(var file in pinned)file.Dispose();cert.Dispose();}
}

sealed partial class ShareWindow : Form {
    readonly ComboBox addresses=new ComboBox();
    readonly CheckedListBox list=new CheckedListBox();
    readonly List<string> files=new List<string>();
    readonly TextBox link=new TextBox();
    readonly Label status=new Label();
    readonly Button start=new Button(),reset=new Button(),forget=new Button();
    readonly System.Windows.Forms.Timer timer=new System.Windows.Forms.Timer();
    Session session;
    readonly CheckBox inbox=new CheckBox();
    readonly PictureBox qr=new PictureBox();
    static bool Private(IPAddress ip){
        byte[] a=ip.GetAddressBytes();
        return a.Length==4&&(a[0]==10||a[0]==192&&a[1]==168||a[0]==172&&a[1]>=16&&a[1]<32);
    }
    static string Request(Session session,string method,string target,string data,string cookie,string uploadPath="sample/doc.txt",string extraHeaders=""){
        Uri uri=new Uri(session.Url);
        using(var c=new TcpClient("127.0.0.1",uri.Port))
        using(var s=new SslStream(c.GetStream(),false,delegate(object sender,X509Certificate remote,X509Chain chain,SslPolicyErrors errors){
            using(var sha=SHA256.Create())return BitConverter.ToString(sha.ComputeHash(remote.GetRawCertData())).Replace("-","")==session.Fingerprint;
        })){
            s.AuthenticateAsClient("127.0.0.1",null,SslProtocols.Tls12,false);
            var req=Encoding.ASCII.GetBytes(method+" "+target+" HTTP/1.1\r\nHost: "+uri.Authority+"\r\nOrigin: null\r\nX-DriveX-Path: "+Convert.ToBase64String(Encoding.UTF8.GetBytes(uploadPath))+"\r\nCookie: "+cookie+"\r\n"+extraHeaders+"Content-Type: application/x-www-form-urlencoded\r\nContent-Length: "+data.Length+"\r\n\r\n"+data);
            s.Write(req,0,req.Length);return new StreamReader(s).ReadToEnd();
        }
    }
    static int Test(){
        using(var qrTest=PairImage.Make("https://127.0.0.1:48173/#"+new string('A',64)))if(qrTest.Width<80)return 10;
        string tmp=Path.GetTempFileName();
        try{
            File.WriteAllText(tmp,"sample-data");
            using(var s=new Session(IPAddress.Loopback,new[]{tmp},0)){
                if(Request(s,"GET","/get/0","","").Contains("sample-data"))return 1;
                string code=s.NewCode();
                string html=Request(s,"GET","/","","");
                string key=html.Split(new[]{"name=key value='" },StringSplitOptions.None)[1].Substring(0,32);
                string prefix="key="+key+"&";
                if(!Request(s,"POST","/pair","code="+code,"").Contains("403 Forbidden"))return 6;
                if(!Request(s,"GET","/ping","","").Contains("401 Unauthorized"))return 31;
                string pair=Request(s,"POST","/pair",prefix+"code="+code+"&trust=1","");
                if(!pair.Contains("303 See Other"))return 2;
                string cookie=pair.Split(new[]{"Set-Cookie: "},StringSplitOptions.None)[1].Split(';')[0];
                if(!Request(s,"GET","/ping","",cookie).Contains("\r\n\r\nok"))return 32;
                if(!Request(s,"GET","/get/0","",cookie).Contains("sample-data"))return 3;
                if(!Request(s,"POST","/pair",prefix+"code="+code,"").Contains("403 Forbidden"))return 4;
                s.Revoke();
                if(Request(s,"GET","/get/0","",cookie).Contains("sample-data"))return 5;
            }
            string root=Path.Combine(Path.GetTempPath(),Guid.NewGuid().ToString("N"));
            Directory.CreateDirectory(root);
            try{
                File.WriteAllText(Path.Combine(root,"read.txt"),"download-test");
                File.WriteAllText(Path.Combine(root,"private.dxv"),"excluded");
                using(var s=new Session(IPAddress.Loopback,new string[0],0,root,true)){
                    string html=Request(s,"GET","/","","");
                    string key=html.Split(new[]{"name=key value='"},StringSplitOptions.None)[1].Substring(0,32);
                    string pair=Request(s,"POST","/pair","key="+key+"&code="+s.NewCode(),"");
                    string cookie=pair.Split(new[]{"Set-Cookie: "},StringSplitOptions.None)[1].Split(';')[0];
                    string listing=Request(s,"GET","/","",cookie);
                    if(!listing.Contains("read.txt")||listing.Contains("private.dxv"))return 11;
                    if(!Request(s,"GET","/item/0","",cookie).Contains("download-test"))return 12;
                    string ranged=Request(s,"GET","/item/0?inline=1","",cookie,"sample/doc.txt","Range: bytes=0-7\r\n");
                    if(!ranged.Contains("206 Partial Content")||!ranged.Contains("Content-Range: bytes 0-7/13")||!ranged.EndsWith("download"))return 33;
                    string mk=Request(s,"POST","/mkdir","",cookie,"sample/doc.txt","X-DriveX-Parent: root\r\nX-DriveX-Name: "+Convert.ToBase64String(Encoding.UTF8.GetBytes("testdir"))+"\r\n");
                    if(!mk.Contains("201 Created"))return 34;
                    Directory.Delete(Path.Combine(root,"testdir"));
                    if(!Request(s,"GET","/download-status","",cookie).Contains("idle\t"))return 35;
                    if(!Request(s,"POST","/clipboard","dx-clip-test",cookie).Contains("Copied"))return 36;
                    if(!Request(s,"GET","/clipboard","",cookie).Contains("dx-clip-test"))return 37;
                    if(!listing.Contains("/send.js")||!Request(s,"GET","/send.js","",cookie).Contains("XMLHttpRequest"))return 29;
                    string photo=Path.Combine(root,"thumb.png");
                    try{
                        using(var sample=new System.Drawing.Bitmap(36,24))sample.Save(photo,System.Drawing.Imaging.ImageFormat.Png);
                        if(!Request(s,"GET","/files/root","",cookie).Contains("P\t1\tthumb.png"))return 26;
                        if(!Request(s,"GET","/thumb/1","",cookie).Contains("Content-Type: image/jpeg"))return 27;
                        if(Request(s,"GET","/thumb/1","","").Contains("Content-Type: image/jpeg"))return 28;
                    }finally{File.Delete(photo);}
                    for(int i=0;i<2;i++)if(!Request(s,"POST","/upload","hello",cookie).Contains("201 Created"))return 13;
                    string folder=Path.Combine(root,"DriveX Inbox","sample");
                    string payload=new string('x',1024*1024);
                    System.Threading.Tasks.Parallel.For(0,2,i=>{
                        if(!Request(s,"POST","/upload",payload,cookie,"sample/bulk.bin").Contains("201 Created"))throw new IOException();
                    });
                    foreach(string bulk in new[]{"bulk.bin","bulk (1).bin"}){
                        if(File.ReadAllText(Path.Combine(folder,bulk))!=payload)return 30;
                        File.Delete(Path.Combine(folder,bulk));
                    }
                    if(File.ReadAllText(Path.Combine(folder,"doc (1).txt"))!="hello")return 14;
                    File.Delete(Path.Combine(folder,"doc.txt"));File.Delete(Path.Combine(folder,"doc (1).txt"));
                    Directory.Delete(folder);Directory.Delete(Path.Combine(root,"DriveX Inbox"));
                }
                using(var s=new Session(IPAddress.Loopback,new string[0],0,root,true,true)){
                    string html=Request(s,"GET","/","","");
                    string key=html.Split(new[]{"name=key value='"},StringSplitOptions.None)[1].Substring(0,32);
                    string pair=Request(s,"POST","/pair","key="+key+"&code="+s.NewCode(),"");
                    string cookie=pair.Split(new[]{"Set-Cookie: "},StringSplitOptions.None)[1].Split(';')[0];
                    if(Request(s,"GET","/","",cookie).Contains("read.txt"))return 21;
                    if(!Request(s,"POST","/upload","abc",cookie,"Downloads/file.txt").Contains("201 Created"))return 22;
                    if(!Request(s,"GET","/downloads","",cookie).Contains("0\tfile.txt"))return 23;
                    if(!Request(s,"GET","/item/0","",cookie).Contains("abc"))return 24;
                    if(!Request(s,"POST","/upload","abc",cookie,"notes/file.txt").Contains("403 Forbidden"))return 25;
                    var downloads=Path.Combine(root,"DriveX Inbox","Downloads");
                    File.Delete(Path.Combine(downloads,"file.txt"));Directory.Delete(downloads);Directory.Delete(Path.Combine(root,"DriveX Inbox"));
                }            }finally{File.Delete(Path.Combine(root,"read.txt"));File.Delete(Path.Combine(root,"private.dxv"));Directory.Delete(root);}
            return 0;
        }finally{File.Delete(tmp);}
    }
    [STAThread] static int Main(string[] args){
        bool test=args.Length==1&&args[0]=="--test";
        try{
            AppDomain.CurrentDomain.AssemblyResolve+=delegate(object src,ResolveEventArgs e){
                if(new System.Reflection.AssemblyName(e.Name).Name!="QRCoder")return null;
                using(var stream=typeof(ShareWindow).Assembly.GetManifestResourceStream("qr.dll")){
                    using(var mem=new MemoryStream()){stream.CopyTo(mem);return System.Reflection.Assembly.Load(mem.ToArray());}
                }
            };
            if(test)return Test();
            if(args.Length==2&&args[0]=="--check-usb"){try{Usb.Require(args[1]);return 0;}catch{return 1;}}
            if(args.Length!=1)return 2;
            Application.EnableVisualStyles();Application.Run(new ShareWindow(args[0]));return 0;
        }catch(Exception ex){
            if(test)Console.Error.WriteLine(ex.ToString());else MessageBox.Show(ex.Message,"DriveX");return 9;
        }
    }
}

using System;
using System.IO;
using System.IO.Compression;
using System.Collections.Generic;
using System.Text;
using System.Net;
using System.Drawing;
using System.Security.Cryptography;
using QRCoder;

static class PairImage {
    public static Bitmap Make(string value){
        using(var gen=new QRCodeGenerator())
        using(var data=gen.CreateQrCode(value,QRCodeGenerator.ECCLevel.M))
        using(var qr=new QRCode(data))return qr.GetGraphic(5);
    }
}
sealed partial class Session {
    readonly string drive;
    readonly bool canUpload,downloadsOnly;
    string DownloadDir {get{return Path.Combine(drive,"DriveX Inbox","Downloads");}}
    void Downloads(Stream stream,bool browser){
        CheckDrive(drive);
        var body=new StringBuilder(browser?"<h1>HDD downloads</h1>"+WebUpload():"");
        if(Directory.Exists(DownloadDir)){
            CheckDrive(DownloadDir);
            foreach(string file in Directory.EnumerateFiles(DownloadDir)){
                if(!Visible(file))continue;
                var id=Id(file);var name=Path.GetFileName(file);
                body.Append(browser?FileLink(file,id):id+"\t"+name+"\n");
            }
        }
        if(browser){Send(stream,"200 OK",Form(body+"<form method=post action=/logout><button>Disconnect</button></form>"));return;}
        var bytes=Encoding.UTF8.GetBytes(body.ToString());
        Headers(stream,"200 OK","text/plain",bytes.Length,"");stream.Write(bytes,0,bytes.Length);
    }
    readonly Dictionary<string,string> nodes=new Dictionary<string,string>();
    readonly Dictionary<string,string> ids=new Dictionary<string,string>();
    readonly object indexGate=new object();
    string Id(string file){
        lock(indexGate){
            string id;
            if(!ids.TryGetValue(file,out id)){
                if(ids.Count>=100000)throw new IOException();
                id=ids.Count.ToString();ids.Add(file,id);nodes.Add(id,file);
            }
            return id;
        }
    }
    bool Visible(string file){
        var attr=File.GetAttributes(file);
        if((attr&(FileAttributes.System|FileAttributes.Hidden|FileAttributes.ReparsePoint))!=0)return false;
        return !Path.GetExtension(file).Equals(".dxv",StringComparison.OrdinalIgnoreCase)
            && !Path.GetExtension(file).Equals(".part",StringComparison.OrdinalIgnoreCase);
    }
    void CheckDrive(string file){
        if(!IPAddress.IsLoopback(((IPEndPoint)listener.LocalEndpoint).Address))Usb.Require(file);
    }
    static string Mime(string file){
        switch(Path.GetExtension(file).ToLowerInvariant()){
            case ".mp4":case ".m4v":return "video/mp4";
            case ".webm":return "video/webm";
            case ".mkv":return "video/x-matroska";
            case ".mov":return "video/quicktime";
            case ".avi":return "video/x-msvideo";
            case ".mp3":return "audio/mpeg";
            case ".m4a":return "audio/mp4";
            case ".wav":return "audio/wav";
            case ".flac":return "audio/flac";
            case ".ogg":return "audio/ogg";
            case ".jpg":case ".jpeg":return "image/jpeg";
            case ".png":return "image/png";
            case ".gif":return "image/gif";
            case ".bmp":return "image/bmp";
            case ".webp":return "image/webp";
            case ".pdf":return "application/pdf";
            case ".txt":case ".log":case ".csv":case ".md":return "text/plain; charset=utf-8";
            default:return "application/octet-stream";
        }
    }
    static void ServeFile(Stream stream,FileStream input,string file,string rangeHeader,bool inline){
        long total=input.Length,start=0,end=total-1;bool partial=false;
        if(!string.IsNullOrEmpty(rangeHeader)&&rangeHeader.StartsWith("bytes=",StringComparison.OrdinalIgnoreCase)&&total>0){
            string spec=rangeHeader.Substring(6).Split(',')[0].Trim();
            int dash=spec.IndexOf('-');
            if(dash>=0){
                string a=spec.Substring(0,dash).Trim(),b=spec.Substring(dash+1).Trim();
                long suffix,s,e;
                if(a.Length==0&&long.TryParse(b,out suffix)&&suffix>0){start=Math.Max(0,total-suffix);partial=true;}
                else if(long.TryParse(a,out s)&&s>=0&&s<total){
                    start=s;
                    if(b.Length>0&&long.TryParse(b,out e)&&e>=start)end=Math.Min(total-1,e);
                    partial=true;
                }
            }
        }
        long count=total==0?0:end-start+1;
        string disp=(inline?"inline":"attachment")+"; filename*=UTF-8''"+Uri.EscapeDataString(Path.GetFileName(file));
        string extra="Accept-Ranges: bytes\r\nContent-Disposition: "+disp+"\r\n"+(partial?"Content-Range: bytes "+start+"-"+end+"/"+total+"\r\n":"");
        Headers(stream,partial?"206 Partial Content":"200 OK",Mime(file),count,extra);
        if(count<=0)return;
        input.Position=start;
        byte[] buf=new byte[2097152];
        long left=count;
        while(left>0){
            int n=input.Read(buf,0,(int)Math.Min(buf.Length,left));
            if(n<=0)break;
            stream.Write(buf,0,n);left-=n;
        }
    }
    void Browse(Stream stream,string target,string rangeHeader=null){
        bool inline=false;
        int q=target.IndexOf('?');
        if(q>=0){inline=target.Substring(q).Contains("inline=1");target=target.Substring(0,q);}
        string file=drive;
        if(target!="/"){
            lock(indexGate){
                if(!target.StartsWith("/item/",StringComparison.Ordinal)||!nodes.TryGetValue(target.Substring(6),out file)){
                    Send(stream,"404 Not Found","Not found");return;
                }
            }
        }
        if(downloadsOnly&&(Path.GetDirectoryName(file)!=DownloadDir||Directory.Exists(file)))throw new IOException();
        CheckDrive(file);
        for(string p=file;p!=drive;p=Path.GetDirectoryName(p))if(p==null||!Visible(p))throw new IOException();
        if(!Directory.Exists(file)){
            using(var input=new FileStream(file,FileMode.Open,FileAccess.Read,FileShare.ReadWrite,524288,FileOptions.SequentialScan)){
                ServeFile(stream,input,file,rangeHeader,inline);
            }
            return;
        }
        var html=new StringBuilder("<h1>"+Html(file==drive?"External HDD":Path.GetFileName(file))+"</h1>");
        if(file!=drive){
            string parent=Path.GetDirectoryName(file);
            html.Append("<a href='"+(parent==drive?"/":"/item/"+Id(parent))+"'>← Up</a>");
        }
        html.Append(WebUpload()+"<p>Tap a file to download</p>");
        foreach(var child in Directory.EnumerateFileSystemEntries(file)){
            try{
                if(!Visible(child))continue;
                bool folder=Directory.Exists(child);
                html.Append(FileLink(child,Id(child),folder));
            }catch(UnauthorizedAccessException){}catch(IOException){}
        }
        Send(stream,"200 OK",Form(html+"<form method=post action=/logout><button>Disconnect</button></form>"));
    }
    bool Valid(string token){
        DateTime until;
        lock(gate)return !stopped&&cookies.TryGetValue(token,out until)&&until>DateTime.UtcNow;
    }
    static string Part(string value){
        if(value.Length==0||value.Length>150||value.Trim()!=value||value.EndsWith(".")||value.IndexOfAny(Path.GetInvalidFileNameChars())>=0||
            System.Text.RegularExpressions.Regex.IsMatch(value,@"^(?:con|prn|aux|nul|com\d|lpt\d)(?:\.|$)",System.Text.RegularExpressions.RegexOptions.IgnoreCase))
            throw new IOException("Invalid name");
        return value;
    }
    void Upload(Stream stream,Dictionary<string,string> headers,string token){
        if(!canUpload||drive==null||!Valid(token)||!headers.ContainsKey("X-DriveX-Path")){
            Send(stream,"403 Forbidden","Uploads disabled or session expired");return;
        }
        long length=long.Parse(headers["Content-Length"]);
        if(length<0||length>64L*1024*1024*1024)throw new IOException();
        string relative=Encoding.UTF8.GetString(Convert.FromBase64String(headers["X-DriveX-Path"]));
        string[] parts=relative.Split('/');
        if(downloadsOnly&&(parts.Length!=2||parts[0]!="Downloads")){Send(stream,"403 Forbidden","Downloads only");return;}
        if(parts.Length>32)throw new IOException();
        foreach(var part in parts)Part(part);
        CheckDrive(drive);
        string dir=drive;
        for(int i=-1;i<parts.Length-1;i++){
            dir=Path.Combine(dir,i<0?"DriveX Inbox":parts[i]);
            Directory.CreateDirectory(dir);CheckDrive(dir);
        }
        string dest=Path.Combine(dir,parts[parts.Length-1]);
        string temp=Path.Combine(dir,Guid.NewGuid().ToString("N")+".part");
        long totalLen=length;
        string batch=headers.ContainsKey("X-DriveX-Batch")?headers["X-DriveX-Batch"].Trim():"";
        lock(dlLock){
            if(upActive==0&&batch.StartsWith("1/",StringComparison.Ordinal)){upOk=0;upFail=0;upLog.Clear();}
            if(upActive==0){upDone=0;upTotal=totalLen;upStarted=DateTime.UtcNow.Ticks;upFile=parts[parts.Length-1];upBatch=batch;}
            else{upTotal+=totalLen;upFile=parts[parts.Length-1]+" (+"+upActive+")";if(batch.Length>0)upBatch=batch;}
            upActive++;
        }
        if(persist)WriteTransferState();
        long lastTick=Environment.TickCount;
        string savedPath="";string failReason="";
        try{
            using(var output=new FileStream(temp,FileMode.CreateNew,FileAccess.Write,FileShare.None,2097152,FileOptions.SequentialScan)){
                byte[] buffer=new byte[2097152];
                long sinceValid=0;
                while(length>0){
                    int n=stream.Read(buffer,0,(int)Math.Min(buffer.Length,length));
                    if(n==0)throw new IOException("Connection interrupted");
                    sinceValid+=n;
                    if(sinceValid>=1048576){sinceValid=0;if(!Valid(token))throw new IOException("Connection interrupted");}
                    output.Write(buffer,0,n);length-=n;
                    System.Threading.Interlocked.Add(ref upDone,n);
                    int now=Environment.TickCount;
                    if(persist&&unchecked(now-lastTick)>=500){lastTick=now;WriteTransferState();}
                }
            }
            if(!Valid(token))throw new IOException("Session expired");
            CheckDrive(dir);
            lock(indexGate){
                string final=dest;
                for(int i=1;File.Exists(final)||Directory.Exists(final);i++)
                    final=Path.Combine(dir,Path.GetFileNameWithoutExtension(dest)+" ("+i+")"+Path.GetExtension(dest));
                File.Move(temp,final);
                savedPath=final;
            }
            AddTransferLog("OK",Path.GetFileName(savedPath),totalLen,savedPath);
        }catch(Exception ex){
            failReason=ex.Message;
            AddTransferLog("FAIL",parts[parts.Length-1],totalLen,failReason);
            throw;
        }finally{lock(dlLock){if(upActive>0)upActive--;}if(persist)WriteTransferState();if(File.Exists(temp))File.Delete(temp);}
        Send(stream,"201 Created","Saved to DriveX Inbox");
    }
    string ResolveUploadTarget(string relative,out string dir){
        string[] parts=relative.Split('/');
        if(downloadsOnly&&(parts.Length!=2||parts[0]!="Downloads"))throw new IOException("Downloads only");
        if(parts.Length>32)throw new IOException();
        foreach(var part in parts)Part(part);
        CheckDrive(drive);
        dir=drive;
        for(int i=-1;i<parts.Length-1;i++){
            dir=Path.Combine(dir,i<0?"DriveX Inbox":parts[i]);
            Directory.CreateDirectory(dir);CheckDrive(dir);
        }
        return Path.Combine(dir,parts[parts.Length-1]);
    }
    void UploadPart(Stream stream,Dictionary<string,string> headers,string token){
        if(!canUpload||drive==null||!Valid(token)||!headers.ContainsKey("X-DriveX-Path")||!headers.ContainsKey("X-DriveX-Id")||!headers.ContainsKey("X-DriveX-Offset")){
            Send(stream,"403 Forbidden","Invalid upload part");return;
        }
        long length=long.Parse(headers["Content-Length"]);
        long offset=long.Parse(headers["X-DriveX-Offset"]);
        long totalLen=headers.ContainsKey("X-DriveX-Total")?long.Parse(headers["X-DriveX-Total"]):(offset+length);
        string partId=Part(headers["X-DriveX-Id"]);
        string relative=Encoding.UTF8.GetString(Convert.FromBase64String(headers["X-DriveX-Path"]));
        string dir;string dest=ResolveUploadTarget(relative,out dir);
        string temp=Path.Combine(dir,"dxp_"+partId+".part");
        lock(dlLock){
            if(upActive==0){upDone=0;upTotal=totalLen;upStarted=DateTime.UtcNow.Ticks;upFile=Path.GetFileName(dest);}
            upActive++;
        }
        long lastTick=Environment.TickCount;
        try{
            using(var output=new FileStream(temp,FileMode.OpenOrCreate,FileAccess.Write,FileShare.ReadWrite,2097152,FileOptions.RandomAccess)){
                output.Position=offset;
                byte[] buffer=new byte[2097152];
                while(length>0){
                    int n=stream.Read(buffer,0,(int)Math.Min(buffer.Length,length));
                    if(n==0)throw new IOException("Connection interrupted");
                    output.Write(buffer,0,n);length-=n;
                    System.Threading.Interlocked.Add(ref upDone,n);
                    int now=Environment.TickCount;
                    if(persist&&unchecked(now-lastTick)>=500){lastTick=now;WriteTransferState();}
                }
            }
        }finally{lock(dlLock){if(upActive>0)upActive--;}if(persist)WriteTransferState();}
        Send(stream,"200 OK","Part saved");
    }
    void UploadFinish(Stream stream,Dictionary<string,string> headers,string token){
        if(!canUpload||drive==null||!Valid(token)||!headers.ContainsKey("X-DriveX-Path")||!headers.ContainsKey("X-DriveX-Id")){
            Send(stream,"403 Forbidden","Invalid finish");return;
        }
        string partId=Part(headers["X-DriveX-Id"]);
        string relative=Encoding.UTF8.GetString(Convert.FromBase64String(headers["X-DriveX-Path"]));
        string dir;string dest=ResolveUploadTarget(relative,out dir);
        string temp=Path.Combine(dir,"dxp_"+partId+".part");
        if(!File.Exists(temp)){Send(stream,"404 Not Found","Missing part file");return;}
        long totalLen=new FileInfo(temp).Length;
        CheckDrive(dir);
        string savedPath="";
        lock(indexGate){
            string final=dest;
            for(int i=1;File.Exists(final)||Directory.Exists(final);i++)
                final=Path.Combine(dir,Path.GetFileNameWithoutExtension(dest)+" ("+i+")"+Path.GetExtension(dest));
            File.Move(temp,final);
            savedPath=final;
        }
        AddTransferLog("OK",Path.GetFileName(savedPath),totalLen,savedPath);
        if(persist)WriteTransferState();
        Send(stream,"201 Created","Saved to DriveX Inbox");
    }
    static bool IsPublicAddress(IPAddress a){
        if(IPAddress.IsLoopback(a)||a.Equals(IPAddress.Any)||a.Equals(IPAddress.IPv6Any))return false;
        byte[] b=a.GetAddressBytes();
        if(b.Length==4){
            if(b[0]==0||b[0]==10||b[0]==127||b[0]>=224)return false;
            if(b[0]==169&&b[1]==254)return false;
            if(b[0]==172&&b[1]>=16&&b[1]<32)return false;
            if(b[0]==192&&b[1]==168)return false;
            return true;
        }
        if(b.Length==16){
            if(a.IsIPv6LinkLocal||a.IsIPv6Multicast||a.IsIPv6SiteLocal||(b[0]&254)==252)return false;
            return true;
        }
        return false;
    }
    readonly object dlLock=new object();
    string dlStatus="idle",dlFile="",dlMsg="",dlMode="",dlUrl="",dlTemp="",dlDest="";
    long dlDone=0,dlTotal=-1,dlStarted=0;
    volatile bool dlCancel=false,dlPaused=false,dlCanSplit=false;
    string upFile="",upBatch="";long upDone=0,upTotal=0,upStarted=0;int upActive=0,upOk=0,upFail=0;
    readonly List<string> upLog=new List<string>();
    readonly long[] partDone=new long[8],partTotal=new long[8];
    int dlSplits=0;
    void AddTransferLog(string status,string name,long size,string info){
        lock(dlLock){
            if(status=="OK")upOk++;else upFail++;
            upLog.Insert(0,status+"\t"+name+"\t"+size+"\t"+info);
            if(upLog.Count>40)upLog.RemoveRange(40,upLog.Count-40);
        }
    }
    public void WriteTransferState(){
        try{
            Directory.CreateDirectory(StateDir);
            string p=Path.Combine(StateDir,"transfer.txt");
            var sb=new StringBuilder();
            lock(dlLock){
                double dlSec=dlStarted>0?Math.Max(0.1,(DateTime.UtcNow.Ticks-dlStarted)/10000000.0):1.0;
                double dlMbs=(dlDone/1048576.0)/dlSec;
                var segs=new StringBuilder();
                for(int i=0;i<dlSplits;i++){
                    if(i>0)segs.Append(',');
                    int pct=partTotal[i]>0?(int)Math.Min(100,100L*partDone[i]/partTotal[i]):0;
                    segs.Append(pct);
                }
                sb.Append("DL\t").Append(dlStatus).Append('\t').Append(dlFile).Append('\t')
                  .Append(dlDone).Append('\t').Append(dlTotal).Append('\t').Append(dlMode).Append('\t')
                  .Append(dlSplits).Append('\t').Append(dlMbs.ToString("0.0",System.Globalization.CultureInfo.InvariantCulture)).Append('\t')
                  .Append(segs).Append('\t').Append(dlMsg).Append('\n');
                double upSec=upStarted>0?Math.Max(0.1,(DateTime.UtcNow.Ticks-upStarted)/10000000.0):1.0;
                double upMbs=(upDone/1048576.0)/upSec;
                sb.Append("UP\t").Append(upActive).Append('\t').Append(upFile).Append('\t')
                  .Append(upDone).Append('\t').Append(upTotal).Append('\t')
                  .Append(upMbs.ToString("0.0",System.Globalization.CultureInfo.InvariantCulture)).Append('\t').Append(upBatch)
                  .Append('\t').Append(upOk).Append('\t').Append(upFail).Append('\n');
                foreach(string row in upLog)sb.Append("LOG\t").Append(row).Append('\n');
            }
            string tmp=p+".tmp";
            File.WriteAllText(tmp,sb.ToString(),new UTF8Encoding(false));
            if(File.Exists(p))File.Replace(tmp,p,null);else File.Move(tmp,p);
        }catch{}
    }
    public int TransferPercent {
        get {
            lock(dlLock){
                if((dlStatus=="running"||dlStatus=="paused")&&dlTotal>0)return (int)Math.Min(100,100L*dlDone/dlTotal);
                if(upActive>0&&upTotal>0)return (int)Math.Min(100,100L*upDone/upTotal);
                return 0;
            }
        }
    }
    public bool DownloadActive { get { lock(dlLock)return dlStatus=="running"||dlStatus=="paused"; } }
    public bool DownloadPaused { get { lock(dlLock)return dlStatus=="paused"; } }
    public bool TransferActive { get { lock(dlLock)return dlStatus=="running"||dlStatus=="paused"||upActive>0; } }
    public string DownloadSummary {
        get {
            lock(dlLock){
                if(dlStatus=="running"||dlStatus=="paused"){
                    double sec=Math.Max(0.1,(DateTime.UtcNow.Ticks-dlStarted)/10000000.0);
                    double mbs=dlStatus=="paused"?0.0:(dlDone/1048576.0)/sec;
                    string pct=dlTotal>0?(100L*dlDone/dlTotal)+"%":"";
                    string tot=dlTotal>0?" / "+(dlTotal/1048576.0).ToString("0.0")+" MiB":"";
                    return (dlStatus=="paused"?"Paused ":"Downloading ")+dlFile+" ("+dlMode+")  "+pct+"  "+(dlDone/1048576.0).ToString("0.0")+tot+(dlStatus=="paused"?"":"  •  "+mbs.ToString("0.0")+" MiB/s");
                }
                if(upActive>0){
                    double sec=Math.Max(0.1,(DateTime.UtcNow.Ticks-upStarted)/10000000.0);
                    double mbs=(upDone/1048576.0)/sec;
                    string pct=upTotal>0?(100L*upDone/upTotal)+"%":"";
                    string tot=upTotal>0?" / "+(upTotal/1048576.0).ToString("0.0")+" MiB":"";
                    return "Receiving "+upFile+"  "+pct+"  "+(upDone/1048576.0).ToString("0.0")+tot+"  •  "+mbs.ToString("0.0")+" MiB/s";
                }
                return "";
            }
        }
    }
    void DownloadStatus(Stream stream){
        string line;
        lock(dlLock){
            double sec=dlStarted>0?Math.Max(0.1,(DateTime.UtcNow.Ticks-dlStarted)/10000000.0):1.0;
            double mbs=(dlDone/1048576.0)/sec;
            line=dlStatus+"\t"+dlDone+"\t"+dlTotal+"\t"+dlFile+"\t"+dlMode+"\t"+mbs.ToString("0.0",System.Globalization.CultureInfo.InvariantCulture)+"\t"+dlMsg;
        }
        byte[] b=Encoding.UTF8.GetBytes(line);
        Headers(stream,"200 OK","text/plain",b.Length,"");stream.Write(b,0,b.Length);
    }
    public void CancelActiveDownload(){
        dlCancel=true;dlPaused=false;
        lock(dlLock){
            if(dlStatus=="paused"){
                if(!string.IsNullOrEmpty(dlTemp)&&File.Exists(dlTemp))try{File.Delete(dlTemp);}catch{}
                dlStatus="error";dlMsg="Cancelled.";
                if(persist)WriteTransferState();
            }
        }
    }
    public void PauseActiveDownload(){
        lock(dlLock){
            if(dlStatus=="running"){dlPaused=true;dlStatus="paused";dlMsg="Paused — tap Resume to continue";if(persist)WriteTransferState();}
        }
    }
    public void ResumeActiveDownload(){
        lock(dlLock){
            if((dlStatus!="paused"&&dlStatus!="error")||string.IsNullOrEmpty(dlUrl))return;
            dlPaused=false;dlCancel=false;dlStatus="running";dlStarted=DateTime.UtcNow.Ticks;dlMsg="Retrying…";
        }
        if(persist)WriteTransferState();
        StartDownloadWorker(dlDone>0&&!string.IsNullOrEmpty(dlTemp)&&File.Exists(dlTemp));
    }
    public void PollExternalCommands(){
        try{
            string cmdPath=Path.Combine(StateDir,"dl_cmd.txt");
            if(!File.Exists(cmdPath))return;
            string cmd=File.ReadAllText(cmdPath,Encoding.UTF8).Trim();
            File.Delete(cmdPath);
            if(cmd=="pause")PauseActiveDownload();
            else if(cmd=="resume")ResumeActiveDownload();
            else if(cmd=="cancel")CancelActiveDownload();
        }catch{}
    }
    void PauseDownload(Stream stream,string token){
        if(!Valid(token)){Send(stream,"403 Forbidden","Session expired");return;}
        PauseActiveDownload();Send(stream,"200 OK","Paused");
    }
    void ResumeDownload(Stream stream,string token){
        if(!Valid(token)){Send(stream,"403 Forbidden","Session expired");return;}
        ResumeActiveDownload();Send(stream,"202 Accepted","Resuming");
    }
    void CancelDownload(Stream stream,string token){
        if(!Valid(token)){Send(stream,"403 Forbidden","Session expired");return;}
        CancelActiveDownload();Send(stream,"200 OK","Cancelling");
    }
    string ResolveDir(string id){
        if(id=="root")return drive;
        string d=Node(id);
        if(!Directory.Exists(d))throw new IOException("Not a folder");
        return d;
    }
    static void CopyTree(string src,string dst){
        if(Directory.Exists(src)){
            Directory.CreateDirectory(dst);
            foreach(var e in Directory.EnumerateFileSystemEntries(src))CopyTree(e,Path.Combine(dst,Path.GetFileName(e)));
        }else File.Copy(src,dst,false);
    }
    void MakeDir(Stream stream,Dictionary<string,string> headers,string token){
        if(!canUpload||drive==null||downloadsOnly||!Valid(token)||!headers.ContainsKey("X-DriveX-Parent")||!headers.ContainsKey("X-DriveX-Name")){
            Send(stream,"403 Forbidden","Write access disabled");return;
        }
        string parent=ResolveDir(headers["X-DriveX-Parent"].Trim());
        string name=Part(Encoding.UTF8.GetString(Convert.FromBase64String(headers["X-DriveX-Name"])).Trim());
        CheckDrive(parent);
        string target=Path.Combine(parent,name);
        if(File.Exists(target)||Directory.Exists(target)){Send(stream,"409 Conflict","Already exists");return;}
        Directory.CreateDirectory(target);
        Send(stream,"201 Created","Created");
    }
    void RenameItem(Stream stream,Dictionary<string,string> headers,string token){
        if(!canUpload||drive==null||downloadsOnly||!Valid(token)||!headers.ContainsKey("X-DriveX-Id")||!headers.ContainsKey("X-DriveX-Name")){
            Send(stream,"403 Forbidden","Write access disabled");return;
        }
        string src=Node(headers["X-DriveX-Id"].Trim());
        if(src==drive)throw new IOException();
        string name=Part(Encoding.UTF8.GetString(Convert.FromBase64String(headers["X-DriveX-Name"])).Trim());
        string dst=Path.Combine(Path.GetDirectoryName(src),name);
        if(File.Exists(dst)||Directory.Exists(dst)){Send(stream,"409 Conflict","Already exists");return;}
        if(Directory.Exists(src))Directory.Move(src,dst);else File.Move(src,dst);
        Send(stream,"200 OK","Renamed");
    }
    void DeleteItems(Stream stream,Dictionary<string,string> headers,string token){
        if(!canUpload||drive==null||downloadsOnly||!Valid(token)||!headers.ContainsKey("X-DriveX-Ids")){
            Send(stream,"403 Forbidden","Write access disabled");return;
        }
        foreach(string raw in headers["X-DriveX-Ids"].Split(',')){
            string id=raw.Trim();if(id.Length==0)continue;
            string src=Node(id);if(src==drive)continue;
            if(Directory.Exists(src))Directory.Delete(src,true);else if(File.Exists(src))File.Delete(src);
        }
        Send(stream,"200 OK","Deleted");
    }
    void CopyOrMoveItems(Stream stream,Dictionary<string,string> headers,string token){
        if(!canUpload||drive==null||downloadsOnly||!Valid(token)||!headers.ContainsKey("X-DriveX-Ids")||!headers.ContainsKey("X-DriveX-Dest")){
            Send(stream,"403 Forbidden","Write access disabled");return;
        }
        string destDir=ResolveDir(headers["X-DriveX-Dest"].Trim());
        bool move=headers.ContainsKey("X-DriveX-Move")&&headers["X-DriveX-Move"]=="1";
        CheckDrive(destDir);
        foreach(string raw in headers["X-DriveX-Ids"].Split(',')){
            string id=raw.Trim();if(id.Length==0)continue;
            string src=Node(id);if(src==drive)continue;
            if(Directory.Exists(src)&&(destDir.Equals(src,StringComparison.OrdinalIgnoreCase)||destDir.StartsWith(src+Path.DirectorySeparatorChar,StringComparison.OrdinalIgnoreCase)))
                throw new IOException("Cannot copy folder into itself");
            string name=Path.GetFileName(src);
            string dst=Path.Combine(destDir,name);
            for(int i=1;File.Exists(dst)||Directory.Exists(dst);i++){
                dst=Directory.Exists(src)
                    ?Path.Combine(destDir,name+" ("+i+")")
                    :Path.Combine(destDir,Path.GetFileNameWithoutExtension(name)+" ("+i+")"+Path.GetExtension(name));
            }
            if(move){if(Directory.Exists(src))Directory.Move(src,dst);else File.Move(src,dst);}
            else CopyTree(src,dst);
        }
        Send(stream,"200 OK",move?"Moved":"Copied");
    }
    void DownloadFromUrl(Stream stream,Dictionary<string,string> headers,string token){
        if(!canUpload||drive==null||!Valid(token)||!headers.ContainsKey("X-DriveX-Path")||!headers.ContainsKey("X-DriveX-Url")){
            Send(stream,"403 Forbidden","Downloads disabled or session expired");return;
        }
        lock(dlLock){if(dlStatus=="running"){Send(stream,"409 Conflict","A PC download is already running");return;}}
        string rawUrl=Encoding.UTF8.GetString(Convert.FromBase64String(headers["X-DriveX-Url"])).Trim();
        string relative=Encoding.UTF8.GetString(Convert.FromBase64String(headers["X-DriveX-Path"]));
        string[] parts=relative.Split('/');
        if(parts.Length!=2||parts[0]!="Downloads"){Send(stream,"403 Forbidden","Downloads only");return;}
        string fileName=Part(parts[1]);
        CheckDrive(drive);
        Directory.CreateDirectory(DownloadDir);CheckDrive(DownloadDir);
        Uri uri;
        if(!Uri.TryCreate(rawUrl,UriKind.Absolute,out uri)||!string.Equals(uri.Scheme,"https",StringComparison.OrdinalIgnoreCase)||!string.IsNullOrEmpty(uri.UserInfo)){
            Send(stream,"400 Bad Request","Only public HTTPS links are supported.");return;
        }
        lock(dlLock){
            if(!string.IsNullOrEmpty(dlTemp)&&File.Exists(dlTemp))try{File.Delete(dlTemp);}catch{}
            dlStatus="running";dlFile=fileName;dlUrl=rawUrl;dlDest=Path.Combine(DownloadDir,fileName);
            dlTemp=Path.Combine(DownloadDir,Guid.NewGuid().ToString("N")+".part");
            dlDone=0;dlTotal=-1;dlMode="connecting";dlSplits=1;dlCanSplit=false;
            Array.Clear(partDone,0,8);Array.Clear(partTotal,0,8);
            dlStarted=DateTime.UtcNow.Ticks;dlMsg="Connecting…";dlCancel=false;dlPaused=false;
        }
        if(persist)WriteTransferState();
        StartDownloadWorker(false);
        Send(stream,"202 Accepted","Started");
    }
    static HttpWebRequest MakeWebReq(Uri u){
        var r=(HttpWebRequest)WebRequest.Create(u);
        r.Method="GET";r.AllowAutoRedirect=false;r.Timeout=30000;r.ReadWriteTimeout=60000;
        r.UserAgent="Mozilla/5.0 (Windows NT 10.0; Win64; x64) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/131.0.0.0 Safari/537.36";
        r.Accept="*/*";r.AutomaticDecompression=DecompressionMethods.None;
        r.ServicePoint.Expect100Continue=false;r.ServicePoint.UseNagleAlgorithm=false;
        return r;
    }
    void StartDownloadWorker(bool resume){
        string temp=dlTemp,dest=dlDest,rawUrl=dlUrl;
        new System.Threading.Thread(()=>{
            bool keepPart=false;
            try{
                ServicePointManager.SecurityProtocol|=SecurityProtocolType.Tls12;
                ServicePointManager.DefaultConnectionLimit=Math.Max(ServicePointManager.DefaultConnectionLimit,32);
                Uri cur=new Uri(rawUrl);HttpWebResponse resp=null;
                for(int step=0;step<6;step++){
                    if(dlCancel)throw new IOException("Cancelled.");
                    if(dlPaused){keepPart=true;return;}
                    if(!string.Equals(cur.Scheme,"https",StringComparison.OrdinalIgnoreCase)||!string.IsNullOrEmpty(cur.UserInfo))
                        throw new IOException("Only public HTTPS links are supported.");
                    var addrs=Dns.GetHostAddresses(cur.DnsSafeHost);
                    if(addrs.Length==0)throw new IOException("Host not found.");
                    foreach(var a in addrs)if(!IsPublicAddress(a))throw new IOException("Use a public download link.");
                    if(resume&&dlCanSplit)break;
                    var req=MakeWebReq(cur);
                    if(resume&&!dlCanSplit&&dlDone>0)req.AddRange(dlDone);
                    resp=(HttpWebResponse)req.GetResponse();
                    int code=(int)resp.StatusCode;
                    if(code==200||code==206){
                        string type=resp.ContentType??"";
                        if(type.IndexOf("text/html",StringComparison.OrdinalIgnoreCase)>=0){
                            resp.Close();throw new IOException("This is a webpage. Paste a direct file link.");
                        }
                        break;
                    }
                    string loc=resp.Headers["Location"];resp.Close();resp=null;
                    if(code<300||code>=400||string.IsNullOrEmpty(loc))throw new IOException("Source returned HTTP "+code+".");
                    cur=new Uri(cur,loc);
                }
                if(resume&&dlCanSplit){
                    int partsCount=dlSplits>1?dlSplits:4;
                    long total=dlTotal,chunk=total/partsCount;
                    lock(dlLock){dlMsg="Resuming ("+partsCount+"-part split)…";}
                    if(persist)WriteTransferState();
                    long lastTick=Environment.TickCount;Exception firstErr=null;
                    var threads=new System.Threading.Thread[partsCount];
                    for(int p=0;p<partsCount;p++){
                        int idx=p;
                        long pStart=idx*chunk,pEnd=(idx==partsCount-1)?(total-1):((idx+1)*chunk-1);
                        long expected=pEnd-pStart+1;
                        if(partDone[idx]>=expected){threads[p]=null;continue;}
                        threads[p]=new System.Threading.Thread(()=>{
                            try{
                                var r=MakeWebReq(cur);r.AddRange(pStart+partDone[idx],pEnd);
                                using(var pr=(HttpWebResponse)r.GetResponse()){
                                    if(pr.StatusCode!=HttpStatusCode.PartialContent)throw new IOException("Server refused partial range.");
                                    using(var input=pr.GetResponseStream())
                                    using(var output=new FileStream(temp,FileMode.Open,FileAccess.Write,FileShare.ReadWrite,524288,FileOptions.RandomAccess)){
                                        long got=partDone[idx];output.Position=pStart+got;
                                        byte[] buf=new byte[524288];
                                        while(got<expected){
                                            if(dlCancel||firstErr!=null)throw new IOException("Cancelled.");
                                            if(dlPaused)return;
                                            int n=input.Read(buf,0,(int)Math.Min(buf.Length,expected-got));
                                            if(n<=0)break;
                                            output.Write(buf,0,n);got+=n;partDone[idx]=got;
                                            System.Threading.Interlocked.Add(ref dlDone,n);
                                            int now=Environment.TickCount;
                                            if(persist&&idx==0&&unchecked(now-lastTick)>=250){lastTick=now;WriteTransferState();}
                                        }
                                        output.Flush(true);
                                        if(got!=expected&&!dlPaused)throw new IOException("Incomplete split segment.");
                                    }
                                }
                            }catch(Exception ex){System.Threading.Interlocked.CompareExchange(ref firstErr,ex,null);}
                        }){IsBackground=true};
                        threads[p].Start();
                    }
                    foreach(var t in threads)if(t!=null)t.Join();
                    if(dlPaused&&!dlCancel){keepPart=true;return;}
                    if(firstErr!=null)throw firstErr;
                }else{
                    if(resp==null)throw new IOException("Too many redirects.");
                    long total=resume?dlTotal:resp.ContentLength;
                    if(total>64L*1024*1024*1024){resp.Close();throw new IOException("File exceeds 64 GiB.");}
                    bool canSplit=!resume&&total>=4L*1024*1024&&string.Equals(resp.Headers["Accept-Ranges"],"bytes",StringComparison.OrdinalIgnoreCase);
                    if(canSplit){
                        resp.Close();resp=null;dlCanSplit=true;
                        int partsCount=total>=8L*1024*1024?8:4;
                        lock(dlLock){dlTotal=total;dlMode=partsCount+"-part split";dlSplits=partsCount;dlStarted=DateTime.UtcNow.Ticks;dlMsg="Downloading ("+partsCount+"-part split)…";}
                        if(persist)WriteTransferState();
                        long lastTick=Environment.TickCount;
                        using(var pre=new FileStream(temp,FileMode.CreateNew,FileAccess.Write,FileShare.ReadWrite,4096))pre.SetLength(total);
                        long chunk=total/partsCount;
                        for(int k=0;k<partsCount;k++){long ps=k*chunk,pe=(k==partsCount-1)?(total-1):((k+1)*chunk-1);partDone[k]=0;partTotal[k]=pe-ps+1;}
                        Exception firstErr=null;var threads=new System.Threading.Thread[partsCount];
                        for(int p=0;p<partsCount;p++){
                            int idx=p;long pStart=idx*chunk,pEnd=(idx==partsCount-1)?(total-1):((idx+1)*chunk-1),expected=pEnd-pStart+1;
                            threads[p]=new System.Threading.Thread(()=>{
                                try{
                                    var r=MakeWebReq(cur);r.AddRange(pStart,pEnd);
                                    using(var pr=(HttpWebResponse)r.GetResponse()){
                                        if(pr.StatusCode!=HttpStatusCode.PartialContent)throw new IOException("Server refused partial range.");
                                        using(var input=pr.GetResponseStream())
                                        using(var output=new FileStream(temp,FileMode.Open,FileAccess.Write,FileShare.ReadWrite,524288,FileOptions.RandomAccess)){
                                            output.Position=pStart;byte[] buf=new byte[524288];long got=0;
                                            while(got<expected){
                                                if(dlCancel||firstErr!=null)throw new IOException("Cancelled.");
                                                if(dlPaused)return;
                                                int n=input.Read(buf,0,(int)Math.Min(buf.Length,expected-got));
                                                if(n<=0)break;
                                                output.Write(buf,0,n);got+=n;partDone[idx]=got;
                                                System.Threading.Interlocked.Add(ref dlDone,n);
                                                int now=Environment.TickCount;
                                                if(persist&&idx==0&&unchecked(now-lastTick)>=250){lastTick=now;WriteTransferState();}
                                            }
                                            output.Flush(true);
                                            if(got!=expected&&!dlPaused)throw new IOException("Incomplete split segment.");
                                        }
                                    }
                                }catch(Exception ex){System.Threading.Interlocked.CompareExchange(ref firstErr,ex,null);}
                            }){IsBackground=true};
                            threads[p].Start();
                        }
                        foreach(var t in threads)t.Join();
                        if(dlPaused&&!dlCancel){keepPart=true;return;}
                        if(firstErr!=null)throw firstErr;
                    }else{
                        using(resp){
                            bool appending=resume&&resp.StatusCode==HttpStatusCode.PartialContent&&dlDone>0;
                            if(!appending){dlDone=0;}
                            dlCanSplit=false;
                            lock(dlLock){dlTotal=total;dlMode="1-stream";dlSplits=1;partDone[0]=dlDone;partTotal[0]=total;dlStarted=DateTime.UtcNow.Ticks;dlMsg="Downloading on PC…";}
                            if(persist)WriteTransferState();
                            long done=dlDone,lastTick=Environment.TickCount;
                            using(var input=resp.GetResponseStream())
                            using(var output=new FileStream(temp,appending?FileMode.Open:FileMode.Create,FileAccess.Write,FileShare.None,524288,FileOptions.SequentialScan)){
                                if(appending)output.Position=done;
                                byte[] buffer=new byte[524288];int n;
                                while((n=input.Read(buffer,0,buffer.Length))>0){
                                    if(dlCancel)throw new IOException("Cancelled.");
                                    if(dlPaused){keepPart=true;output.Flush(true);return;}
                                    done+=n;if(done>64L*1024*1024*1024)throw new IOException("File exceeds 64 GiB.");
                                    output.Write(buffer,0,n);partDone[0]=done;
                                    System.Threading.Interlocked.Exchange(ref dlDone,done);
                                    int now=Environment.TickCount;
                                    if(persist&&unchecked(now-lastTick)>=250){lastTick=now;WriteTransferState();}
                                }
                                output.Flush(true);
                            }
                            if(total>=0&&done!=total)throw new IOException("Incomplete download ("+done+"/"+total+").");
                        }
                    }
                }
                CheckDrive(DownloadDir);
                lock(indexGate){
                    string final=dest;
                    for(int i=1;File.Exists(final)||Directory.Exists(final);i++)
                        final=Path.Combine(DownloadDir,Path.GetFileNameWithoutExtension(dest)+" ("+i+")"+Path.GetExtension(dest));
                    File.Move(temp,final);
                }
                lock(dlLock){dlStatus="done";dlMsg="Downloaded ("+dlMode+"). Tap HDD downloads to open.";}
            }catch(Exception ex){
                if(!dlPaused&&!dlCancel){
                    keepPart=true;
                    lock(dlLock){dlPaused=true;dlStatus="paused";dlMsg="Connection lost ("+ex.Message+") — tap Resume when back";}
                }else if(dlPaused)keepPart=true;
                else lock(dlLock){dlStatus="error";dlMsg=ex.Message;}
            }finally{
                if(persist)WriteTransferState();
                if(!keepPart&&File.Exists(temp))try{File.Delete(temp);}catch{}
            }
        }){IsBackground=true}.Start();
    }
    static string SharedTextFile(){
        string dir=Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData),"DriveX");
        Directory.CreateDirectory(dir);
        return Path.Combine(dir,"shared_text.txt");
    }
    void GetClipboard(Stream stream){
        string txt="";
        try{
            var t=new System.Threading.Thread(()=>{
                try{if(System.Windows.Forms.Clipboard.ContainsText())txt=System.Windows.Forms.Clipboard.GetText();}catch{}
            });
            t.SetApartmentState(System.Threading.ApartmentState.STA);t.Start();t.Join(400);
        }catch{}
        if(string.IsNullOrEmpty(txt)){
            string f=SharedTextFile();
            if(File.Exists(f))try{txt=File.ReadAllText(f,Encoding.UTF8);}catch{}
        }
        byte[] data=Encoding.UTF8.GetBytes(txt??"");
        Headers(stream,"200 OK","text/plain; charset=utf-8",data.Length,"");
        stream.Write(data,0,data.Length);
    }
    void SetClipboard(Stream stream,Dictionary<string,string> headers,string token){
        if(!Valid(token)){Send(stream,"403 Forbidden","Session expired");return;}
        int len=int.Parse(headers["Content-Length"]);
        if(len<0||len>65536){Send(stream,"400 Bad Request","Too large");return;}
        byte[] buf=new byte[len];int off=0;
        while(off<len){int r=stream.Read(buf,off,len-off);if(r<=0)throw new IOException();off+=r;}
        string txt=Encoding.UTF8.GetString(buf);
        try{File.WriteAllText(SharedTextFile(),txt,Encoding.UTF8);}catch{}
        try{
            var t=new System.Threading.Thread(()=>{
                try{if(!string.IsNullOrEmpty(txt))System.Windows.Forms.Clipboard.SetText(txt);}catch{}
            });
            t.SetApartmentState(System.Threading.ApartmentState.STA);t.Start();t.Join(400);
        }catch{}
        string preview=txt.Replace("\r"," ").Replace("\n"," ");
        if(preview.Length>80)preview=preview.Substring(0,80)+"...";
        AddTransferLog("ok","Text Drop",len,preview);
        byte[] ok=Encoding.UTF8.GetBytes("Copied to PC clipboard");
        Headers(stream,"200 OK","text/plain; charset=utf-8",ok.Length,"");
        stream.Write(ok,0,ok.Length);
    }
    void ZipFolder(Stream stream,string id,string token){
        if(!Valid(token)||downloadsOnly){Send(stream,"403 Forbidden","Forbidden");return;}
        string dir;
        try{dir=Node(id);}catch{Send(stream,"404 Not Found","Not found");return;}
        if(!Directory.Exists(dir)){Send(stream,"404 Not Found","Not a folder");return;}
        string tempZip=Path.Combine(Path.GetTempPath(),"dxzip_"+Guid.NewGuid().ToString("N")+".zip");
        try{
            long totalBytes=0;int count=0;
            using(var fs=new FileStream(tempZip,FileMode.Create,FileAccess.ReadWrite,FileShare.None))
            using(var arc=new ZipArchive(fs,ZipArchiveMode.Create,false)){
                foreach(string file in Directory.EnumerateFiles(dir,"*",SearchOption.AllDirectories)){
                    try{
                        if(!Visible(file))continue;
                        var fi=new FileInfo(file);
                        if(totalBytes+fi.Length>512L*1024*1024||++count>2000)break;
                        totalBytes+=fi.Length;
                        string rel=file.Substring(dir.Length).TrimStart('\\','/').Replace('\\','/');
                        var entry=arc.CreateEntry(rel,CompressionLevel.Fastest);
                        using(var es=entry.Open())
                        using(var src=new FileStream(file,FileMode.Open,FileAccess.Read,FileShare.ReadWrite,131072,FileOptions.SequentialScan))
                            src.CopyTo(es,131072);
                    }catch{}
                }
            }
            string zipName=(Path.GetFileName(dir.TrimEnd('\\'))??"folder")+".zip";
            using(var zfs=new FileStream(tempZip,FileMode.Open,FileAccess.Read,FileShare.Read,262144,FileOptions.SequentialScan)){
                Headers(stream,"200 OK","application/zip",zfs.Length,"Content-Disposition: attachment; filename=\""+zipName.Replace("\"","")+"\"\r\n");
                zfs.CopyTo(stream,262144);
            }
        }finally{
            try{if(File.Exists(tempZip))File.Delete(tempZip);}catch{}
        }
    }
}

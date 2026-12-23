using System;
using System.IO;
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
        var body=new StringBuilder(browser?"<h1>HDD downloads</h1>":"");
        if(Directory.Exists(DownloadDir)){
            CheckDrive(DownloadDir);
            foreach(string file in Directory.EnumerateFiles(DownloadDir)){
                if(!Visible(file))continue;
                var id=Id(file);var name=Path.GetFileName(file);
                body.Append(browser?"<a href='/item/"+id+"'>"+Html(name)+"</a>":id+"\t"+name+"\n");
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
    void Browse(Stream stream,string target){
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
            using(var input=File.OpenRead(file)){
                Headers(stream,"200 OK","application/octet-stream",input.Length,"Content-Disposition: attachment; filename*=UTF-8''"+Uri.EscapeDataString(Path.GetFileName(file))+"\r\n");
                input.CopyTo(stream,65536);
            }
            return;
        }
        var html=new StringBuilder("<h1>"+Html(file==drive?"External HDD":Path.GetFileName(file))+"</h1>");
        if(file!=drive){
            string parent=Path.GetDirectoryName(file);
            html.Append("<a href='"+(parent==drive?"/":"/item/"+Id(parent))+"'>← Up</a>");
        }
        html.Append("<p>Read only · Tap a file to download</p>");
        foreach(var child in Directory.EnumerateFileSystemEntries(file)){
            try{
                if(!Visible(child))continue;
                bool folder=Directory.Exists(child);
                html.Append("<a href='/item/"+Id(child)+"'>"+(folder?"📁 ":"↓ ")+Html(Path.GetFileName(child))+"</a>");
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
        try{
            using(var output=new FileStream(temp,FileMode.CreateNew,FileAccess.Write,FileShare.None)){
                byte[] buffer=new byte[65536];
                while(length>0){
                    int n=stream.Read(buffer,0,(int)Math.Min(buffer.Length,length));
                    if(n==0||!Valid(token))throw new IOException();
                    output.Write(buffer,0,n);length-=n;
                }
                output.Flush(true);
            }
            if(!Valid(token))throw new IOException();
            CheckDrive(dir);
            string final=dest;
            for(int i=1;File.Exists(final)||Directory.Exists(final);i++)
                final=Path.Combine(dir,Path.GetFileNameWithoutExtension(dest)+" ("+i+")"+Path.GetExtension(dest));
            File.Move(temp,final);
        }finally{if(File.Exists(temp))File.Delete(temp);}
        Send(stream,"201 Created","Saved to DriveX Inbox");
    }
}


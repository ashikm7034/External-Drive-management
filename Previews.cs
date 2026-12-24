using System;
using System.IO;
using System.Drawing;
using System.Drawing.Imaging;
using System.Threading;
using System.Text;
using System.Net;

sealed partial class Session {
    string WebUpload(){
        if(!canUpload)return "<p>Read only</p>";
        string prefix=downloadsOnly?"Downloads/":"";
        return "<label>Upload to DriveX Inbox/"+prefix+"<input id='pick' data-dir='"+prefix+"' type='file' multiple></label>"+
            "<progress hidden></progress><button hidden id='cancel'>Cancel upload</button><p role='status'></p><script defer src='/send.js'></script>";
    }
    static void Script(Stream stream){
        const string js=@"
const pick=document.querySelector('#pick'), cancel=document.querySelector('#cancel'),
    bar=document.querySelector('progress'), info=document.querySelector('[role=status]');
pick.onchange=async()=>{
    const files=Array.from(pick.files);
    if(!files.length)return;
    pick.disabled=true;
    bar.hidden=cancel.hidden=false;
    let done=0;
    try{
        for(const file of files){
            bar.max=file.size||1;bar.value=0;
            info.textContent=(done+1)+' / '+files.length+'  '+file.name;
            await new Promise((resolve,reject)=>{
                const x=new XMLHttpRequest(),start=performance.now();
                x.open('POST','/upload');
                x.setRequestHeader('X-DriveX-Path',btoa(String.fromCharCode(...new TextEncoder().encode(pick.dataset.dir+file.name))));
                x.upload.onprogress=e=>{
                    bar.value=e.loaded;
                    const rate=e.loaded*1000/Math.max(1,performance.now()-start)/1048576;
                    info.textContent=(done+1)+' / '+files.length+'  '+file.name+'  '+rate.toFixed(1)+' MiB/s';
                };
                x.onload=()=>x.status===201?resolve():reject('Check access and free space.');
                x.onerror=()=>reject('Connection lost.');
                x.onabort=()=>reject('Cancelled.');
                cancel.onclick=()=>x.abort();
                x.send(file);
            });
            done++;
        }
        info.textContent=done+' saved. Refresh to see new files.';
    }catch(e){info.textContent=done+' confirmed. '+e;}
    finally{pick.value='';pick.disabled=false;bar.hidden=cancel.hidden=true;cancel.onclick=null;}
};";
        var data=Encoding.UTF8.GetBytes(js);
        Headers(stream,"200 OK","text/javascript",data.Length,"");stream.Write(data,0,data.Length);
    }
    readonly SemaphoreSlim decoding=new SemaphoreSlim(1);
    static bool Photo(string file){
        switch(Path.GetExtension(file).ToLowerInvariant()){
            case ".jpg":case ".jpeg":case ".png":case ".gif":case ".bmp":return true;
            default:return false;
        }
    }
    string FileLink(string file,string id,bool folder=false){
        string icon=folder?"📁 ":Photo(file)?"<img width=58 height=48 style='object-fit:contain;vertical-align:middle;margin-right:12px' loading=lazy alt='' src='/thumb/"+id+"'>":"↓ ";
        return "<a href='/item/"+id+"'>"+icon+Html(Path.GetFileName(file))+"</a>";
    }
    string Node(string id){
        string file;
        lock(indexGate){if(!nodes.TryGetValue(id,out file))throw new IOException();}
        if(downloadsOnly&&(Path.GetDirectoryName(file)!=DownloadDir||Directory.Exists(file)))throw new IOException();
        CheckDrive(file);
        for(string p=file;p!=drive;p=Path.GetDirectoryName(p))
            if(p==null||!Visible(p))throw new IOException();
        return file;
    }
    void Thumbnails(Stream stream,string id,string token){
        string file=Node(id);
        if(!Photo(file)||new FileInfo(file).Length>64L*1024*1024){Send(stream,"404 Not Found","No thumbnail");return;}
        decoding.Wait();
        try{
            if(!Valid(token))throw new IOException();
            using(var input=File.OpenRead(file))
            using(var img=Image.FromStream(input,false,false)){
                if((long)img.Width*img.Height>50000000)throw new IOException();
                double k=Math.Min(1.0,180.0/Math.Max(img.Width,img.Height));
                using(var small=new Bitmap(Math.Max(1,(int)(img.Width*k)),Math.Max(1,(int)(img.Height*k))))
                using(var memory=new MemoryStream()){
                    using(var graphics=Graphics.FromImage(small))graphics.DrawImage(img,0,0,small.Width,small.Height);
                    small.Save(memory,ImageFormat.Jpeg);
                    if(!Valid(token))throw new IOException();
                    Headers(stream,"200 OK","image/jpeg",memory.Length,"");memory.WriteTo(stream);
                }
            }
        }finally{decoding.Release();}
    }
    void MobileList(Stream stream,string id){
        string dir=id=="root"?drive:Node(id);
        CheckDrive(dir);
        var lines=new StringBuilder();
        foreach(var child in Directory.EnumerateFileSystemEntries(dir)){
            try{
                if(!Visible(child))continue;
                lines.Append(Directory.Exists(child)?"D":Photo(child)?"P":"F").Append('\t')
                    .Append(Id(child)).Append('\t').Append(Path.GetFileName(child)).Append('\n');
            }catch(UnauthorizedAccessException){}catch(IOException){}
        }
        var data=Encoding.UTF8.GetBytes(lines.ToString());
        Headers(stream,"200 OK","text/plain",data.Length,"");stream.Write(data,0,data.Length);
    }
}

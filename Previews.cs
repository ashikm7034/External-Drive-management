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
        return "<div id='dropZone' style='border:1px dashed #3b82f6;border-radius:12px;padding:12px;margin:10px 0'>"+
            "<label style='cursor:pointer;display:block'><b>Drop files here or tap to upload</b> to DriveX Inbox/"+prefix+
            " <input id='pick' data-dir='"+prefix+"' type='file' multiple></label>"+
            "<progress hidden style='width:100%;margin-top:8px'></progress><button hidden id='cancel'>Cancel upload</button> <button hidden id='retryFailed'>Retry failed</button><p role='status'></p></div>"+
            "<div style='display:flex;gap:8px;flex-wrap:wrap;margin:8px 0'>"+
            "<input id='clipBox' placeholder='Send link, OTP, or text to PC clipboard...' style='flex:1;min-width:180px;padding:8px;border-radius:8px;border:1px solid #334155;background:#0f172a;color:#f8fafc'>"+
            "<button type='button' id='clipSend'>Send text</button>"+
            "<button type='button' id='clipGet'>Get PC clipboard</button>"+
            "</div><script defer src='/send.js'></script>";
    }
    static void Script(Stream stream){
        const string js=@"
const pick=document.querySelector('#pick'), cancel=document.querySelector('#cancel'),
    retryBtn=document.querySelector('#retryFailed'),
    bar=document.querySelector('progress'), info=document.querySelector('[role=status]'),
    drop=document.querySelector('#dropZone'), clip=document.querySelector('#clipBox'),
    cSend=document.querySelector('#clipSend'), cGet=document.querySelector('#clipGet');
if(cSend)cSend.onclick=async()=>{
    if(!clip.value)return;
    const r=await fetch('/clipboard',{method:'POST',body:clip.value});
    info.textContent=await r.text();
};
if(cGet)cGet.onclick=async()=>{
    const r=await fetch('/clipboard');
    clip.value=await r.text();
    try{await navigator.clipboard.writeText(clip.value);info.textContent='Copied PC clipboard!';}catch{info.textContent='Loaded PC text.';}
};
async function uploadBatch(list){
    const files=Array.from(list);
    if(!files.length)return;
    pick.disabled=true;bar.hidden=cancel.hidden=false;
    if(retryBtn)retryBtn.hidden=true;
    const total=files.reduce((s,f)=>s+(f.size||0),0)||1;
    const loaded=new Array(files.length).fill(0);
    const active=[], failed=[];let done=0,idx=0,aborted=false;
    const t0=performance.now();
    cancel.onclick=()=>{aborted=true;active.forEach(x=>x.abort());};
    const update=()=>{
        const sum=loaded.reduce((a,b)=>a+b,0);
        bar.max=total;bar.value=sum;
        const rate=sum*1000/Math.max(1,performance.now()-t0)/1048576;
        info.textContent=done+' / '+files.length+' done  ·  '+rate.toFixed(1)+' MiB/s';
    };
    async function sendOne(file,i){
        const pathB64=btoa(String.fromCharCode(...new TextEncoder().encode(pick.dataset.dir+file.name)));
        if(file.size<=8*1048576){
            return new Promise((resolve,reject)=>{
                const x=new XMLHttpRequest();active.push(x);
                x.open('POST','/upload');
                x.setRequestHeader('X-DriveX-Path',pathB64);
                x.upload.onprogress=e=>{loaded[i]=e.loaded;update();};
                x.onload=()=>{loaded[i]=file.size||0;x.status===201?resolve():reject('Failed');};
                x.onerror=()=>reject('Connection lost.');
                x.onabort=()=>reject('Cancelled.');
                x.send(file);
            });
        }
        const id=Math.random().toString(36).slice(2)+Date.now().toString(36);
        const parts=4, chunk=Math.ceil(file.size/parts), partLoaded=new Array(parts).fill(0);
        await Promise.all(Array.from({length:parts},(_,p)=>{
            const start=p*chunk, end=Math.min(file.size,start+chunk);
            if(start>=end)return Promise.resolve();
            return new Promise((resolve,reject)=>{
                const x=new XMLHttpRequest();active.push(x);
                x.open('POST','/upload-part');
                x.setRequestHeader('X-DriveX-Path',pathB64);
                x.setRequestHeader('X-DriveX-Id',id);
                x.setRequestHeader('X-DriveX-Offset',String(start));
                x.setRequestHeader('X-DriveX-Total',String(file.size));
                x.upload.onprogress=e=>{partLoaded[p]=e.loaded;loaded[i]=partLoaded.reduce((a,b)=>a+b,0);update();};
                x.onload=()=>{partLoaded[p]=end-start;loaded[i]=partLoaded.reduce((a,b)=>a+b,0);x.status===200?resolve():reject('Part failed');};
                x.onerror=()=>reject('Connection lost.');
                x.onabort=()=>reject('Cancelled.');
                x.send(file.slice(start,end));
            });
        }));
        const fin=await fetch('/upload-finish',{method:'POST',headers:{'X-DriveX-Path':pathB64,'X-DriveX-Id':id}});
        if(fin.status!==201)throw 'Finish failed';
        loaded[i]=file.size;
    }
    async function worker(){
        while(idx<files.length&&!aborted){
            const i=idx++, file=files[i];
            try{
                await sendOne(file,i);
                done++;
            }catch(e){
                failed.push(file);
            }
            update();
        }
    }
    try{
        await Promise.all(Array.from({length:Math.min(6,files.length)},worker));
        if(failed.length){
            info.textContent=done+' saved, '+failed.length+' failed.';
            if(retryBtn){retryBtn.textContent='Retry failed ('+failed.length+')';retryBtn.hidden=false;retryBtn.onclick=()=>uploadBatch(failed);}
        }else{
            info.textContent=done+' saved fast! Refresh to see new files.';
        }
    }finally{pick.value='';pick.disabled=false;bar.hidden=cancel.hidden=true;cancel.onclick=null;}
}
pick.onchange=()=>uploadBatch(pick.files);
if(drop){
    drop.ondragover=e=>{e.preventDefault();drop.style.background='#1e293b';};
    drop.ondragleave=()=>{drop.style.background='';};
    drop.ondrop=e=>{e.preventDefault();drop.style.background='';if(e.dataTransfer&&e.dataTransfer.files)uploadBatch(e.dataTransfer.files);};
}";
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
        string zip=folder?" <a href='/zip/"+id+"' style='font-size:12px;opacity:.8;margin-left:8px'>[ZIP]</a>":"";
        return "<div style='display:flex;align-items:center'><a style='flex:1' href='/item/"+id+"'>"+icon+Html(Path.GetFileName(file))+"</a>"+zip+"</div>";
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

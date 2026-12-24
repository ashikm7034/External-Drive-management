package org.drivex.send;

import android.app.AlertDialog;
import android.content.Intent;
import android.net.Uri;
import android.widget.*;
import android.util.Base64;
import android.webkit.MimeTypeMap;
import java.util.*;
import java.io.*;
import java.net.*;
import javax.net.ssl.HttpsURLConnection;

final class Downloads {
    private final Main app;
    private EditText address;
    private TextView note;
    private ProgressBar bar;
    private Button pauseBtn;
    private volatile boolean cancel,pcPaused;
    private String pending, pendingType, pendingSession, lastLink, lastName;
    private static final long LIMIT=64L<<30;
    Downloads(Main app){this.app=app;}
    void show(LinearLayout box){
        app.label(box,"Download manager",16).setTypeface(null,android.graphics.Typeface.BOLD);
        app.label(box,"Direct HTTPS links  •  External HDD / DriveX Inbox / Downloads",12).setTextColor(Main.MUTED);
        address=new EditText(app);
        address.setSingleLine();address.setInputType(17);address.setHint("Paste a download link");
        address.setHintTextColor(0xffa8a29e);address.setTextColor(Main.INK);
        address.setBackground(app.boxBg(Main.BG,10,Main.BORDER));
        address.setPadding(app.dp(12),app.dp(10),app.dp(12),app.dp(10));address.setSaveEnabled(false);
        if(app.sharedText.trim().startsWith("https://"))address.setText(app.sharedText.trim());
        LinearLayout.LayoutParams alp=new LinearLayout.LayoutParams(-1,-2);alp.setMargins(0,app.dp(6),0,app.dp(6));
        box.addView(address,alp);
        app.primaryButton(box,"Download to HDD",v->start());
        note=app.label(box,"Keep this screen open during transfer.",12);note.setTextColor(Main.MUTED);
        bar=new ProgressBar(app,null,android.R.attr.progressBarStyleHorizontal);bar.setMax(100);box.addView(bar);
        pauseBtn=app.button(box,"Pause PC download",v->togglePause());
        app.button(box,"Stop transfer",v->{cancel=true;},0xfffee2e2,0xffb91c1c);
        app.button(box,"HDD downloads   /   Save & open",v->list());
    }
    boolean ready(){
        if(app.busy)return false;
        if(Main.cookie.isEmpty()){note.setText("Pair with DriveX first.");return false;}
        return true;
    }
    void start(){
        if(!ready())return;
        String link=address.getText().toString().trim();
        Uri u=Uri.parse(link);
        if(!"https".equalsIgnoreCase(u.getScheme())||u.getHost()==null||u.getUserInfo()!=null){
            note.setText("Paste a direct https:// file URL.");return;
        }
        String base=u.getLastPathSegment();
        if(base==null||base.isEmpty())base="Download.bin";
        EditText file=new EditText(app);file.setText(base.replaceAll("[\\\\/:*?\"<>|]","_"));file.setSingleLine();
        new AlertDialog.Builder(app).setTitle("Save to external HDD (PC)").setMessage("Source: "+u.getHost()+"\nFile name (downloaded directly by PC)").setView(file)
            .setPositiveButton("Download on PC",(d,w)->{
                String name=file.getText().toString().trim();
                if(!name.matches("[^\\\\/:*?\"<>|\\p{Cntrl}]{1,145}")||name.endsWith(".")||name.toLowerCase(Locale.ROOT).matches(".*\\.(dxv|part|lnk|url|scf|library-ms|search-ms|desktop|ini)")){
                    note.setText("Choose a valid file name.");return;
                }
                run(()->fetchOnPc(link,name));
            }).setNegativeButton("Cancel",null).show();
    }
    void run(Main.Work task){
        cancel=false;bar.setProgress(0);note.setText("Connecting…");
        app.work(()->{
            try{
                String result=task.run();
                app.runOnUiThread(()->{note.setText(result);bar.setProgress(100);});
                return result;
            }catch(Exception e){
                String why=cancel?"Cancelled":e instanceof FileNotFoundException?"File unavailable":e.getMessage();
                if(why==null||why.contains("://"))why="Check the link and PC connection.";
                final String message=why;
                app.runOnUiThread(()->{note.setText(message);bar.setProgress(0);});
                throw new IOException(message);
            }
        });
    }
    HttpsURLConnection source(URL url)throws Exception{
        for(int step=0;step<6;step++){
            if(!"https".equalsIgnoreCase(url.getProtocol())||url.getUserInfo()!=null)throw new IOException("Only public HTTPS links are supported.");
            for(InetAddress a:InetAddress.getAllByName(url.getHost())){
                if(a.isAnyLocalAddress()||a.isLoopbackAddress()||a.isLinkLocalAddress()||a.isSiteLocalAddress()||a.isMulticastAddress()
                    ||a instanceof Inet6Address&&(a.getAddress()[0]&254)==252)throw new IOException("Use a public download link.");
            }
            HttpsURLConnection c=(HttpsURLConnection)url.openConnection();
            c.setConnectTimeout(15000);c.setReadTimeout(30000);c.setInstanceFollowRedirects(false);
            c.setRequestProperty("Accept-Encoding","identity");c.setUseCaches(false);
            int code=c.getResponseCode();
            if(code==200){
                String type=c.getContentType();
                if(type!=null&&type.toLowerCase(Locale.ROOT).contains("text/html")){
                    c.disconnect();throw new IOException("This is a webpage. Paste a direct file link.");
                }
                return c;
            }
            String next=c.getHeaderField("Location");c.disconnect();
            if(code<300||code>=400||next==null)throw new IOException("Download source returned HTTP "+code);
            url=new URL(url,next);
        }
        throw new IOException("Too many redirects.");
    }
    long pump(InputStream in,OutputStream out,long total,long limit,String stage)throws Exception{
        long done=0,last=0;byte[] buf=new byte[262144];
        for(int n;(n=in.read(buf))!=-1;){
            if(cancel||app.isFinishing()||app.isDestroyed())throw new IOException("Transfer cancelled.");
            done+=n;if(done>limit)throw new IOException("Transfer exceeds the size limit.");
            out.write(buf,0,n);
            long now=android.os.SystemClock.elapsedRealtime();
            if(now-last>=300){
                last=now;final int percent=total>0?(int)(100*done/total):0;
                final String text=stage+"  "+(total>0?percent+"%   ":"")+String.format(Locale.ROOT,"%.1f MiB",done/1048576.0);
                app.runOnUiThread(()->{bar.setProgress(percent);note.setText(text);});
            }
        }
        if(total>=0&&done!=total)throw new IOException("Incomplete response.");
        return done;
    }
    void togglePause(){
        if(!ready()&&!pcPaused)return;
        if(pcPaused){
            pcPaused=false;
            app.runOnUiThread(()->pauseBtn.setText("Pause PC download"));
            run(()->resumeOnPc());
            return;
        }
        new Thread(()->{
            try{
                HttpsURLConnection c=app.connect("download-pause");
                c.setDoOutput(true);c.setRequestMethod("POST");c.setFixedLengthStreamingMode(0);
                c.getOutputStream().close();c.getResponseCode();c.disconnect();
                pcPaused=true;
                app.runOnUiThread(()->{pauseBtn.setText("Resume PC download");note.setText("PC download paused. Tap Resume to continue.");});
            }catch(Exception ignored){}
        }).start();
    }
    String resumeOnPc()throws Exception{
        HttpsURLConnection dest=app.connect("download-resume");
        dest.setDoOutput(true);dest.setRequestMethod("POST");dest.setFixedLengthStreamingMode(0);
        try{
            dest.getOutputStream().close();
            int code=dest.getResponseCode();
            if(code!=202&&code!=200)throw new IOException("Cannot resume (HTTP "+code+").");
        }finally{dest.disconnect();}
        return pollPcDownload();
    }
    String fetchOnPc(String link,String name)throws Exception{
        lastLink=link;lastName=name;pcPaused=false;
        app.runOnUiThread(()->{pauseBtn.setVisibility(android.view.View.VISIBLE);pauseBtn.setText("Pause PC download");});
        HttpsURLConnection dest=app.connect("download");
        dest.setDoOutput(true);dest.setRequestMethod("POST");
        dest.setFixedLengthStreamingMode(0);
        dest.setRequestProperty("X-DriveX-Url",Base64.encodeToString(link.getBytes("UTF-8"),Base64.NO_WRAP));
        dest.setRequestProperty("X-DriveX-Path",Base64.encodeToString(("Downloads/"+name).getBytes("UTF-8"),Base64.NO_WRAP));
        app.runOnUiThread(()->note.setText("Starting PC download…"));
        try{
            dest.getOutputStream().close();
            int code=dest.getResponseCode();
            if(code!=202&&code!=201)throw new IOException("PC download failed (HTTP "+code+").");
        }finally{dest.disconnect();}
        return pollPcDownload();
    }
    String pollPcDownload()throws Exception{
        while(true){
            if(cancel||app.isFinishing()||app.isDestroyed()){
                try{
                    HttpsURLConnection c=app.connect("download-cancel");
                    c.setDoOutput(true);c.setRequestMethod("POST");c.setFixedLengthStreamingMode(0);
                    c.getOutputStream().close();c.getResponseCode();c.disconnect();
                }catch(Exception ignored){}
                app.runOnUiThread(()->pauseBtn.setVisibility(android.view.View.GONE));
                throw new IOException("Cancelled");
            }
            Thread.sleep(400);
            String line=null;
            try{
                HttpsURLConnection st=app.connect("download-status");
                try{
                    if(st.getResponseCode()!=200)return "Sent to PC. Check PC Receiving tab for progress.";
                    try(BufferedReader br=new BufferedReader(new InputStreamReader(st.getInputStream(),"UTF-8"))){line=br.readLine();}
                }finally{st.disconnect();}
            }catch(Exception ignored){
                return "Sent to PC! PC continues downloading even if phone disconnects.";
            }
            if(line==null)continue;
            String[] p=line.split("\t",7);
            if(p.length<7)continue;
            String status=p[0];
            long done=Long.parseLong(p[1]),total=Long.parseLong(p[2]);
            String mode=p[4],mbs=p[5],msg=p[6];
            if("paused".equals(status)){
                pcPaused=true;
                final int pct=total>0?(int)(100L*done/total):0;
                app.runOnUiThread(()->{bar.setProgress(pct);pauseBtn.setText("Resume PC download");});
                return "PC paused at "+pct+"% — tap Resume PC download";
            }
            if("done".equals(status)){app.runOnUiThread(()->pauseBtn.setVisibility(android.view.View.GONE));return msg;}
            if("error".equals(status)){app.runOnUiThread(()->pauseBtn.setVisibility(android.view.View.GONE));throw new IOException(msg);}
            final int pct=total>0?(int)(100L*done/total):0;
            String totStr=total>0?String.format(Locale.ROOT," / %.1f MiB",total/1048576.0):"";
            final String text="PC ("+mode+"): "+(total>0?pct+"%   ":"")+String.format(Locale.ROOT,"%.1f",done/1048576.0)+totStr+"   "+mbs+" MiB/s";
            app.runOnUiThread(()->{bar.setProgress(pct);note.setText(text);});
        }
    }
    String fetch(String link,String name)throws Exception{
        HttpsURLConnection src=source(new URL(link));File tmp=null;
        try(InputStream remote=src.getInputStream()){
            long size=src.getContentLengthLong();
            if(size>LIMIT)throw new IOException("File exceeds 64 GiB.");
            if(size<0){
                tmp=File.createTempFile("dx-", ".tmp",app.getCacheDir());
                try(OutputStream local=new FileOutputStream(tmp)){
                    size=pump(remote,local,-1,512L<<20,"Buffering on phone");
                }
            }
            if(cancel)throw new IOException("Cancelled");
            HttpsURLConnection dest=app.connect("upload");
            try(InputStream in=tmp==null?remote:new FileInputStream(tmp)){
                dest.setDoOutput(true);dest.setRequestMethod("POST");dest.setFixedLengthStreamingMode(size);
                dest.setRequestProperty("X-DriveX-Path",Base64.encodeToString(("Downloads/"+name).getBytes("UTF-8"),Base64.NO_WRAP));
                try(OutputStream out=dest.getOutputStream()){pump(in,out,size,LIMIT,"Saving to HDD");}
                if(dest.getResponseCode()!=201)throw new IOException("Enable Downloads only or Android uploads on PC. Check pairing and disk space.");
                return "Saved. Tap HDD downloads to open.";
            }finally{dest.disconnect();}
        }finally{src.disconnect();if(tmp!=null)tmp.delete();}
    }
    void list(){
        if(ready())new DriveBrowser(app,this).open("downloads","HDD downloads");
    }
    void choose(String name,String id){
        pending="item/"+id;pendingSession=Main.cookie;
        pendingType=MimeTypeMap.getSingleton().getMimeTypeFromExtension(name.substring(name.lastIndexOf('.')+1).toLowerCase(Locale.ROOT));
        if(pendingType==null)pendingType="application/octet-stream";
        app.startActivityForResult(new Intent(Intent.ACTION_CREATE_DOCUMENT).addCategory(Intent.CATEGORY_OPENABLE).setType(pendingType).putExtra(Intent.EXTRA_TITLE,name),8);
    }
    void save(Uri uri){
        if(pending==null||!Main.cookie.equals(pendingSession)){note.setText("Select the file again.");return;}
        run(()->{
            HttpsURLConnection c=app.connect(pending);
            try{
                if(c.getResponseCode()!=200||c.getHeaderField("Content-Disposition")==null)throw new IOException("Pair again or refresh the list.");
                try(InputStream in=c.getInputStream();OutputStream out=app.getContentResolver().openOutputStream(uri,"wt")){
                    pump(in,out,c.getContentLengthLong(),LIMIT,"Saving phone copy");
                }
            }finally{c.disconnect();}
            app.runOnUiThread(()->{
                try{app.startActivity(new Intent(Intent.ACTION_VIEW).setDataAndType(uri,pendingType).addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION));}
                catch(android.content.ActivityNotFoundException ignored){Toast.makeText(app,"Saved. No viewer installed.",Toast.LENGTH_LONG).show();}
            });
            return "Phone copy saved";
        });
    }
}

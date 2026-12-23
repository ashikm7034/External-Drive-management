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
    private volatile boolean cancel;
    private String pending, pendingType, pendingSession;
    private static final long LIMIT=64L<<30;
    Downloads(Main app){this.app=app;}
    void show(LinearLayout box){
        app.label(box,"Download manager",23);
        app.label(box,"Direct HTTPS links  •  External HDD / DriveX Inbox / Downloads",14);
        address=new EditText(app);
        address.setSingleLine();address.setInputType(17);address.setHint("Paste a download link");address.setSaveEnabled(false);
        if(app.sharedText.trim().startsWith("https://"))address.setText(app.sharedText.trim());
        box.addView(address);
        app.button(box,"Download to HDD",v->start());
        note=app.label(box,"Keep this screen open during transfer.",14);
        bar=new ProgressBar(app,null,android.R.attr.progressBarStyleHorizontal);bar.setMax(100);box.addView(bar);
        app.button(box,"Stop transfer",v->{cancel=true;});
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
        new AlertDialog.Builder(app).setTitle("Save to external HDD").setMessage("Source: "+u.getHost()+"\nFile name").setView(file)
            .setPositiveButton("Download",(d,w)->{
                String name=file.getText().toString().trim();
                if(!name.matches("[^\\\\/:*?\"<>|\\p{Cntrl}]{1,145}")||name.endsWith(".")||name.toLowerCase(Locale.ROOT).matches(".*\\.(dxv|part|lnk|url|scf|library-ms|search-ms|desktop|ini)")){
                    note.setText("Choose a valid file name.");return;
                }
                run(()->fetch(link,name));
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
        long done=0,last=0;byte[] buf=new byte[65536];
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
        if(!ready())return;
        run(()->{
            HttpsURLConnection c=app.connect("downloads");
            ArrayList<String> names=new ArrayList<>(), ids=new ArrayList<>();
            try{
                if(!"text/plain".equals(c.getContentType()))throw new IOException("Enable Downloads only on PC and pair again.");
                try(BufferedReader br=new BufferedReader(new InputStreamReader(c.getInputStream(),"UTF-8"))){
                    for(String line;(line=br.readLine())!=null;){
                        int tab=line.indexOf('\t');if(tab<1)continue;
                        ids.add(line.substring(0,tab));names.add(line.substring(tab+1));
                    }
                }
            }finally{c.disconnect();}
            if(names.isEmpty())return "No HDD downloads yet.";
            app.runOnUiThread(()->{
                if(app.isFinishing()||app.isDestroyed())return;
                new AlertDialog.Builder(app).setTitle("Save a phone copy & open").setItems(names.toArray(new String[0]),(d,index)->{
                    String name=names.get(index);
                    pending="item/"+ids.get(index);pendingSession=Main.cookie;
                    pendingType=MimeTypeMap.getSingleton().getMimeTypeFromExtension(name.substring(name.lastIndexOf('.')+1).toLowerCase(Locale.ROOT));
                    if(pendingType==null)pendingType="application/octet-stream";
                    app.startActivityForResult(new Intent(Intent.ACTION_CREATE_DOCUMENT).addCategory(Intent.CATEGORY_OPENABLE).setType(pendingType).putExtra(Intent.EXTRA_TITLE,name),8);
                }).show();
            });
            return names.size()+" files available";
        });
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

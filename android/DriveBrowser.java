package org.drivex.send;

import android.app.AlertDialog;
import android.app.Dialog;
import android.content.Intent;
import android.graphics.*;
import android.graphics.drawable.ColorDrawable;
import android.graphics.drawable.GradientDrawable;
import android.media.MediaPlayer;
import android.net.Uri;
import android.util.Base64;
import android.util.LruCache;
import android.view.*;
import android.webkit.MimeTypeMap;
import android.widget.*;
import java.io.*;
import java.net.*;
import java.util.*;
import java.util.concurrent.*;
import javax.net.ssl.HttpsURLConnection;

final class DriveBrowser {
    private final Main app;
    private final Downloads downloads;
    private final ArrayList<String> stack=new ArrayList<>(),titles=new ArrayList<>();
    private final String session=Main.cookie;
    private final LruCache<String,Bitmap> cache=new LruCache<String,Bitmap>(4096){
        protected int sizeOf(String k,Bitmap b){return Math.max(1,b.getByteCount()/1024);}
    };

    // Clipboard & selection state across folder navigation
    private final ArrayList<String> clipIds=new ArrayList<>();
    private boolean clipMove=false;
    private static ServerSocket streamServer;

    private static final int BG=0xff191919, PANEL=0xff202020, CARD=0xff2c2c2c, LINE=0xff383838;
    private static final int FG=0xfff0f0f0, MUTED=0xffa0a0a0, BLUE=0xff75bbff, GOLD=0xfffbc945, RED=0xffff8a80;

    DriveBrowser(Main a, Downloads d){app=a;downloads=d;}

    private GradientDrawable bg(int color,int radiusDp,int stroke){
        GradientDrawable d=new GradientDrawable();
        d.setColor(color);d.setCornerRadius(app.dp(radiusDp));
        if(stroke!=0)d.setStroke(app.dp(1),stroke);
        return d;
    }

    private int folderTint(String name){
        String n=name.toLowerCase(Locale.ROOT);
        if(n.equals("images"))return BLUE;
        if(n.equals("videos"))return 0xffc69afc;
        if(n.equals("music"))return 0xffff8a9f;
        if(n.equals("documents"))return BLUE;
        if(n.equals("downloads"))return 0xff6adbbb;
        if(n.equals("games"))return GOLD;
        return GOLD;
    }

    private Bitmap drawIcon(String kind,String name){
        int w=app.dp(34),h=app.dp(30);
        Bitmap bmp=Bitmap.createBitmap(w,h,Bitmap.Config.ARGB_8888);
        Canvas c=new Canvas(bmp);
        Paint p=new Paint(Paint.ANTI_ALIAS_FLAG);
        if("D".equals(kind)){
            int tint=folderTint(name);
            p.setColor(tint==GOLD?0xffe2a22d:tint);
            c.drawRoundRect(w*0.06f,h*0.14f,w*0.48f,h*0.44f,app.dp(2),app.dp(2),p);
            p.setColor(tint==GOLD?0xffedaf35:tint);
            c.drawRoundRect(w*0.06f,h*0.26f,w*0.94f,h*0.86f,app.dp(3),app.dp(3),p);
            p.setColor(tint);
            c.drawRoundRect(w*0.06f,h*0.36f,w*0.94f,h*0.88f,app.dp(3),app.dp(3),p);
        }else{
            p.setStyle(Paint.Style.STROKE);p.setStrokeWidth(app.dp(2));
            p.setColor("P".equals(kind)?BLUE:MUTED);
            c.drawRoundRect(w*0.22f,h*0.10f,w*0.78f,h*0.90f,app.dp(3),app.dp(3),p);
            c.drawLine(w*0.36f,h*0.40f,w*0.64f,h*0.40f,p);
            c.drawLine(w*0.36f,h*0.58f,w*0.64f,h*0.58f,p);
        }
        return bmp;
    }

    private String mimeFor(String name){
        int dot=name.lastIndexOf('.');
        String ext=dot>=0?name.substring(dot+1).toLowerCase(Locale.ROOT):"";
        String m=MimeTypeMap.getSingleton().getMimeTypeFromExtension(ext);
        if(m!=null)return m;
        if(ext.equals("mkv"))return "video/x-matroska";
        if(ext.equals("flac"))return "audio/flac";
        return "*/*";
    }

    private boolean isExt(String name,String... exts){
        int dot=name.lastIndexOf('.');if(dot<0)return false;
        String e=name.substring(dot+1).toLowerCase(Locale.ROOT);
        for(String x:exts)if(x.equals(e))return true;
        return false;
    }

    private Dialog darkPlayerDialog(String title,View body,Runnable onExternal,Runnable onClose){
        final Dialog d=new Dialog(app,android.R.style.Theme_NoTitleBar);
        Window w=d.getWindow();
        if(w!=null){w.setBackgroundDrawable(new ColorDrawable(BG));w.setStatusBarColor(PANEL);w.setLayout(-1,-1);}
        LinearLayout root=new LinearLayout(app);root.setOrientation(LinearLayout.VERTICAL);root.setBackgroundColor(BG);root.setFitsSystemWindows(true);
        LinearLayout top=new LinearLayout(app);top.setOrientation(LinearLayout.HORIZONTAL);top.setGravity(Gravity.CENTER_VERTICAL);
        top.setBackgroundColor(PANEL);top.setPadding(app.dp(12),app.dp(10),app.dp(12),app.dp(10));
        TextView tv=new TextView(app);tv.setText(title);tv.setTextSize(14);tv.setTextColor(FG);tv.setSingleLine(true);
        tv.setEllipsize(android.text.TextUtils.TruncateAt.MIDDLE);
        top.addView(tv,new LinearLayout.LayoutParams(0,-2,1f));
        if(onExternal!=null){
            TextView ext=new TextView(app);ext.setText("External");ext.setTextSize(12);ext.setTextColor(BLUE);ext.setGravity(Gravity.CENTER);
            ext.setBackground(bg(CARD,8,0));ext.setPadding(app.dp(10),app.dp(8),app.dp(10),app.dp(8));
            ext.setOnClickListener(v->onExternal.run());
            LinearLayout.LayoutParams elp=new LinearLayout.LayoutParams(-2,-2);elp.setMargins(app.dp(8),0,0,0);
            top.addView(ext,elp);
        }
        TextView cls=new TextView(app);cls.setText("✕");cls.setTextSize(16);cls.setTextColor(MUTED);cls.setGravity(Gravity.CENTER);
        cls.setBackground(bg(CARD,8,0));cls.setOnClickListener(v->d.dismiss());
        LinearLayout.LayoutParams clp=new LinearLayout.LayoutParams(app.dp(38),app.dp(36));clp.setMargins(app.dp(8),0,0,0);
        top.addView(cls,clp);
        root.addView(top,new LinearLayout.LayoutParams(-1,-2));
        root.addView(body,new LinearLayout.LayoutParams(-1,0,1f));
        d.setContentView(root);
        d.setOnDismissListener(di->{if(onClose!=null)onClose.run();});
        d.show();
        return d;
    }

    // Built-in Stream Player & Viewer (handles Images, Video, Audio, Text without saving; falls back to Range proxy).
    private void streamFile(String id,String name){
        if(isExt(name,"jpg","jpeg","png","gif","bmp","webp")){
            FrameLayout box=new FrameLayout(app);box.setBackgroundColor(0xff0d0d0d);
            ImageView iv=new ImageView(app);iv.setScaleType(ImageView.ScaleType.FIT_CENTER);
            ProgressBar pb=new ProgressBar(app);
            box.addView(iv,new FrameLayout.LayoutParams(-1,-1));
            box.addView(pb,new FrameLayout.LayoutParams(-2,-2,Gravity.CENTER));
            final boolean[] closed={false};
            darkPlayerDialog(name,box,null,()->closed[0]=true);
            new Thread(()->{
                try{
                    HttpsURLConnection c=app.connect("item/"+id+"?inline=1");
                    try(InputStream in=c.getInputStream()){
                        ByteArrayOutputStream mem=new ByteArrayOutputStream();
                        byte[] buf=new byte[65536];int n;
                        while(!closed[0]&&(n=in.read(buf))!=-1)mem.write(buf,0,n);
                        byte[] raw=mem.toByteArray();
                        BitmapFactory.Options o=new BitmapFactory.Options();o.inJustDecodeBounds=true;
                        BitmapFactory.decodeByteArray(raw,0,raw.length,o);
                        int sample=1;while(o.outWidth/sample>2048||o.outHeight/sample>2048)sample*=2;
                        BitmapFactory.Options d=new BitmapFactory.Options();d.inSampleSize=sample;
                        Bitmap bmp=BitmapFactory.decodeByteArray(raw,0,raw.length,d);
                        app.runOnUiThread(()->{pb.setVisibility(View.GONE);if(bmp!=null)iv.setImageBitmap(bmp);});
                    }finally{c.disconnect();}
                }catch(Exception e){
                    app.runOnUiThread(()->{pb.setVisibility(View.GONE);Toast.makeText(app,"Cannot load image",Toast.LENGTH_SHORT).show();});
                }
            }).start();
            return;
        }
        if(isExt(name,"txt","log","md","csv","json","xml")){
            ScrollView sv=new ScrollView(app);sv.setBackgroundColor(BG);sv.setPadding(app.dp(14),app.dp(12),app.dp(14),app.dp(12));
            TextView tv=new TextView(app);tv.setText("Loading…");tv.setTextColor(FG);tv.setTextSize(13);tv.setTypeface(Typeface.MONOSPACE);
            sv.addView(tv);
            darkPlayerDialog(name,sv,null,null);
            new Thread(()->{
                try{
                    HttpsURLConnection c=app.connect("item/"+id+"?inline=1");
                    try(InputStream in=c.getInputStream()){
                        byte[] buf=new byte[262144];int total=0,n;ByteArrayOutputStream mem=new ByteArrayOutputStream();
                        while(total<524288&&(n=in.read(buf))!=-1){mem.write(buf,0,n);total+=n;}
                        String txt=mem.toString("UTF-8");
                        app.runOnUiThread(()->tv.setText(txt));
                    }finally{c.disconnect();}
                }catch(Exception e){app.runOnUiThread(()->tv.setText("Could not load file.")); }
            }).start();
            return;
        }
        // Start localhost HTTP Range proxy for Video / Audio / Other
        app.work(()->{
            if(streamServer!=null){try{streamServer.close();}catch(Exception ignored){}}
            streamServer=new ServerSocket(0,8,InetAddress.getByName("127.0.0.1"));
            final ServerSocket srv=streamServer;
            final int port=srv.getLocalPort();
            final String token=session;
            new Thread(()->{
                ExecutorService workers=Executors.newCachedThreadPool();
                try{
                    while(!srv.isClosed()&&token.equals(Main.cookie)){
                        Socket client=srv.accept();
                        workers.execute(()->pipeStream(client,id));
                    }
                }catch(Exception ignored){}
                finally{workers.shutdownNow();}
            }).start();
            final String mime=mimeFor(name);
            final Uri uri=Uri.parse("http://127.0.0.1:"+port+"/"+Uri.encode(name));
            final Runnable launchExt=()->{
                try{app.startActivity(new Intent(Intent.ACTION_VIEW).setDataAndType(uri,mime));}
                catch(Exception ex){Toast.makeText(app,"No external player for "+name,Toast.LENGTH_LONG).show();}
            };
            app.runOnUiThread(()->{
                if(isExt(name,"mp4","m4v","webm","mkv","mov","3gp")){
                    FrameLayout box=new FrameLayout(app);box.setBackgroundColor(0xff000000);
                    VideoView vv=new VideoView(app);
                    ProgressBar pb=new ProgressBar(app);
                    MediaController mc=new MediaController(app);mc.setAnchorView(vv);vv.setMediaController(mc);
                    vv.setVideoURI(uri);
                    vv.setOnPreparedListener(mp->{pb.setVisibility(View.GONE);vv.start();});
                    vv.setOnErrorListener((mp,w1,e1)->{pb.setVisibility(View.GONE);Toast.makeText(app,"Stream error ("+w1+"/"+e1+") — try External",Toast.LENGTH_LONG).show();return true;});
                    box.addView(vv,new FrameLayout.LayoutParams(-1,-1,Gravity.CENTER));
                    box.addView(pb,new FrameLayout.LayoutParams(-2,-2,Gravity.CENTER));
                    darkPlayerDialog(name,box,launchExt,()->{vv.stopPlayback();try{srv.close();}catch(Exception ignored){}});
                }else if(isExt(name,"mp3","m4a","wav","ogg","flac","aac")){
                    LinearLayout box=new LinearLayout(app);box.setOrientation(LinearLayout.VERTICAL);box.setGravity(Gravity.CENTER);
                    box.setPadding(app.dp(24),app.dp(24),app.dp(24),app.dp(24));
                    TextView icon=new TextView(app);icon.setText("♫");icon.setTextSize(56);icon.setTextColor(BLUE);icon.setGravity(Gravity.CENTER);
                    TextView statusTv=new TextView(app);statusTv.setText("Buffering…");statusTv.setTextColor(MUTED);statusTv.setGravity(Gravity.CENTER);
                    SeekBar bar=new SeekBar(app);
                    Button playBtn=new Button(app);playBtn.setText("Pause");playBtn.setAllCaps(false);
                    playBtn.setBackground(bg(BLUE,10,0));playBtn.setTextColor(0xff111111);
                    box.addView(icon);box.addView(statusTv);box.addView(bar,new LinearLayout.LayoutParams(-1,-2));
                    LinearLayout.LayoutParams blp=new LinearLayout.LayoutParams(app.dp(140),app.dp(46));blp.topMargin=app.dp(16);
                    box.addView(playBtn,blp);
                    MediaPlayer mp=new MediaPlayer();
                    final boolean[] closed={false};
                    try{
                        mp.setDataSource(app,uri);
                        mp.setOnPreparedListener(m->{
                            bar.setMax(Math.max(1,m.getDuration()));m.start();statusTv.setText("Playing");
                            new Thread(()->{
                                while(!closed[0]){
                                    try{
                                        if(m.isPlaying())app.runOnUiThread(()->bar.setProgress(m.getCurrentPosition()));
                                        Thread.sleep(400);
                                    }catch(Exception ignored){break;}
                                }
                            }).start();
                        });
                        mp.setOnCompletionListener(m->app.runOnUiThread(()->{playBtn.setText("Play");statusTv.setText("Finished");}));
                        playBtn.setOnClickListener(v->{if(mp.isPlaying()){mp.pause();playBtn.setText("Play");statusTv.setText("Paused");}else{mp.start();playBtn.setText("Pause");statusTv.setText("Playing");}});
                        bar.setOnSeekBarChangeListener(new SeekBar.OnSeekBarChangeListener(){
                            public void onProgressChanged(SeekBar s,int p,boolean fromUser){if(fromUser)mp.seekTo(p);}
                            public void onStartTrackingTouch(SeekBar s){}
                            public void onStopTrackingTouch(SeekBar s){}
                        });
                        mp.prepareAsync();
                    }catch(Exception ex){statusTv.setText("Cannot play audio");}
                    darkPlayerDialog(name,box,launchExt,()->{closed[0]=true;try{mp.release();}catch(Exception ignored){}try{srv.close();}catch(Exception ignored){}});
                }else{
                    launchExt.run();
                }
            });
            return "Streaming "+name;
        });
    }

    private void pipeStream(Socket client,String id){
        try(Socket s=client){
            s.setSoTimeout(30000);
            BufferedReader br=new BufferedReader(new InputStreamReader(s.getInputStream(),"ASCII"));
            String reqLine=br.readLine();
            if(reqLine==null)return;
            String range=null;
            for(String h;(h=br.readLine())!=null&&!h.isEmpty();){
                if(h.toLowerCase(Locale.ROOT).startsWith("range:"))range=h.substring(6).trim();
            }
            HttpsURLConnection c=app.connect("item/"+id+"?inline=1");
            if(range!=null)c.setRequestProperty("Range",range);
            try{
                int code=c.getResponseCode();
                OutputStream out=s.getOutputStream();
                StringBuilder hdr=new StringBuilder("HTTP/1.1 "+code+(code==206?" Partial Content":" OK")+"\r\nConnection: close\r\nAccept-Ranges: bytes\r\n");
                String ct=c.getContentType();if(ct!=null)hdr.append("Content-Type: ").append(ct).append("\r\n");
                long len=c.getContentLengthLong();if(len>=0)hdr.append("Content-Length: ").append(len).append("\r\n");
                String cr=c.getHeaderField("Content-Range");if(cr!=null)hdr.append("Content-Range: ").append(cr).append("\r\n");
                hdr.append("\r\n");
                out.write(hdr.toString().getBytes("ASCII"));
                if(!reqLine.startsWith("HEAD ")){
                    try(InputStream in=c.getInputStream()){
                        byte[] buf=new byte[65536];
                        for(int n;(n=in.read(buf))!=-1;)out.write(buf,0,n);
                    }
                }
                out.flush();
            }finally{c.disconnect();}
        }catch(Exception ignored){}
    }

    private void postAction(String endpoint,Map<String,String> headers,Runnable onDone){
        app.work(()->{
            HttpsURLConnection c=app.connect(endpoint);
            c.setDoOutput(true);c.setRequestMethod("POST");c.setFixedLengthStreamingMode(0);
            for(Map.Entry<String,String> e:headers.entrySet())c.setRequestProperty(e.getKey(),e.getValue());
            try{
                int code=c.getResponseCode();
                if(code<200||code>=300)throw new IOException("Action failed (HTTP "+code+"). Enable uploads/write access on PC.");
            }finally{c.disconnect();}
            app.runOnUiThread(onDone);
            return "Updated";
        });
    }

    void open(String key,String title){
        if(app.busy)return;
        if(session.isEmpty()||!session.equals(Main.cookie)){app.status.setText("Pair with your PC first.");return;}
        app.work(()->{
            HttpsURLConnection c=app.connect(key.equals("downloads")?key:"files/"+key);
            ArrayList<String[]> entries=new ArrayList<>();
            try{
                if(!"text/plain".equals(c.getContentType()))throw new IOException("Check pairing and sharing mode on the PC.");
                try(BufferedReader br=new BufferedReader(new InputStreamReader(c.getInputStream(),"UTF-8"))){
                    for(String line;(line=br.readLine())!=null;){
                        if(key.equals("downloads")){
                            line=(line.toLowerCase(Locale.ROOT).matches(".*\\.(jpe?g|png|gif|bmp)")?"P":"F")+"\t"+line;
                        }
                        String[] row=line.split("\t",3);if(row.length==3)entries.add(row);
                    }
                }
            }finally{c.disconnect();}
            Collections.sort(entries,(a,b)->a[0].equals("D")!=b[0].equals("D")?(a[0].equals("D")?-1:1):a[2].compareToIgnoreCase(b[2]));
            app.runOnUiThread(()->display(entries,title,key));
            return entries.size()+" items  •  "+title;
        });
    }

    void display(ArrayList<String[]> entries,String title,String key){
        if(app.isDestroyed()||app.isFinishing()||!session.equals(Main.cookie))return;
        ExecutorService pool=Executors.newFixedThreadPool(2);
        final HashSet<String> selected=new HashSet<>();
        final boolean[] selectMode={false};
        final boolean isDownloads="downloads".equals(key);

        final Dialog dialog=new Dialog(app,android.R.style.Theme_NoTitleBar);
        Window w=dialog.getWindow();
        if(w!=null){
            w.setBackgroundDrawable(new ColorDrawable(BG));
            w.setStatusBarColor(PANEL);
            w.setLayout(ViewGroup.LayoutParams.MATCH_PARENT,ViewGroup.LayoutParams.MATCH_PARENT);
        }

        LinearLayout root=new LinearLayout(app);
        root.setOrientation(LinearLayout.VERTICAL);root.setBackgroundColor(BG);root.setFitsSystemWindows(true);

        // Top toolbar matching PC header
        LinearLayout top=new LinearLayout(app);
        top.setOrientation(LinearLayout.HORIZONTAL);top.setGravity(Gravity.CENTER_VERTICAL);
        top.setBackgroundColor(PANEL);top.setPadding(app.dp(10),app.dp(10),app.dp(10),app.dp(10));

        if(!stack.isEmpty()){
            TextView up=new TextView(app);
            up.setText("←");up.setTextSize(20);up.setTextColor(FG);up.setGravity(Gravity.CENTER);
            up.setBackground(bg(CARD,8,0));
            up.setOnClickListener(v->{dialog.dismiss();open(stack.remove(stack.size()-1),titles.remove(titles.size()-1));});
            LinearLayout.LayoutParams ulp=new LinearLayout.LayoutParams(app.dp(38),app.dp(38));ulp.setMargins(0,0,app.dp(8),0);
            top.addView(up,ulp);
        }

        LinearLayout bar=new LinearLayout(app);
        bar.setOrientation(LinearLayout.HORIZONTAL);bar.setGravity(Gravity.CENTER_VERTICAL);
        bar.setBackground(bg(LINE,8,0));bar.setPadding(app.dp(10),app.dp(8),app.dp(10),app.dp(8));
        TextView crumb=new TextView(app);
        crumb.setText("This PC  ›  "+title);crumb.setTextSize(13);crumb.setTextColor(FG);crumb.setSingleLine(true);
        bar.addView(crumb,new LinearLayout.LayoutParams(0,-2,1f));
        top.addView(bar,new LinearLayout.LayoutParams(0,app.dp(38),1f));

        TextView newBtn=new TextView(app);
        newBtn.setText("+");newBtn.setTextSize(20);newBtn.setTextColor(BLUE);newBtn.setGravity(Gravity.CENTER);
        newBtn.setBackground(bg(CARD,8,0));
        if(isDownloads)newBtn.setVisibility(View.GONE);
        LinearLayout.LayoutParams nlp=new LinearLayout.LayoutParams(app.dp(38),app.dp(38));nlp.setMargins(app.dp(8),0,0,0);
        top.addView(newBtn,nlp);

        TextView selBtn=new TextView(app);
        selBtn.setText("☑");selBtn.setTextSize(16);selBtn.setTextColor(FG);selBtn.setGravity(Gravity.CENTER);
        selBtn.setBackground(bg(CARD,8,0));
        if(isDownloads)selBtn.setVisibility(View.GONE);
        LinearLayout.LayoutParams slp=new LinearLayout.LayoutParams(app.dp(38),app.dp(38));slp.setMargins(app.dp(8),0,0,0);
        top.addView(selBtn,slp);

        TextView close=new TextView(app);
        close.setText("✕");close.setTextSize(16);close.setTextColor(MUTED);close.setGravity(Gravity.CENTER);
        close.setBackground(bg(CARD,8,0));
        close.setOnClickListener(v->dialog.dismiss());
        LinearLayout.LayoutParams clp=new LinearLayout.LayoutParams(app.dp(38),app.dp(38));clp.setMargins(app.dp(8),0,0,0);
        top.addView(close,clp);
        root.addView(top,new LinearLayout.LayoutParams(-1,-2));

        View d1=new View(app);d1.setBackgroundColor(LINE);
        root.addView(d1,new LinearLayout.LayoutParams(-1,app.dp(1)));

        LinearLayout cols=new LinearLayout(app);
        cols.setOrientation(LinearLayout.HORIZONTAL);
        cols.setPadding(app.dp(62),app.dp(10),app.dp(16),app.dp(10));
        TextView colName=new TextView(app);colName.setText("Name ↑");colName.setTextSize(12);colName.setTextColor(MUTED);
        TextView colType=new TextView(app);colType.setText("Type");colType.setTextSize(12);colType.setTextColor(MUTED);
        cols.addView(colName,new LinearLayout.LayoutParams(0,-2,1f));cols.addView(colType);
        root.addView(cols,new LinearLayout.LayoutParams(-1,-2));

        View d2=new View(app);d2.setBackgroundColor(LINE);
        root.addView(d2,new LinearLayout.LayoutParams(-1,app.dp(1)));

        // Bottom Action Bar for Copy / Move / Paste / Rename / Delete
        LinearLayout actions=new LinearLayout(app);
        actions.setOrientation(LinearLayout.HORIZONTAL);actions.setBackgroundColor(PANEL);
        actions.setPadding(app.dp(8),app.dp(8),app.dp(8),app.dp(8));

        TextView foot=new TextView(app);
        foot.setBackgroundColor(PANEL);foot.setPadding(app.dp(16),app.dp(8),app.dp(16),app.dp(8));
        foot.setTextSize(12);foot.setTextColor(MUTED);

        final BaseAdapter[] adapterRef=new BaseAdapter[1];
        Runnable refreshActions=()->{
            actions.removeAllViews();
            if(selectMode[0]&&!selected.isEmpty()){
                actions.setVisibility(View.VISIBLE);
                String[] labels=selected.size()==1?new String[]{"Copy","Move","Rename","Delete"}:new String[]{"Copy","Move","Delete"};
                for(String lbl:labels){
                    TextView b=new TextView(app);b.setText(lbl);b.setTextSize(13);b.setGravity(Gravity.CENTER);
                    b.setTextColor(lbl.equals("Delete")?RED:BLUE);b.setBackground(bg(CARD,8,0));
                    b.setPadding(app.dp(6),app.dp(10),app.dp(6),app.dp(10));
                    LinearLayout.LayoutParams lp=new LinearLayout.LayoutParams(0,-2,1f);lp.setMargins(app.dp(4),0,app.dp(4),0);
                    actions.addView(b,lp);
                    b.setOnClickListener(v->{
                        if(lbl.equals("Copy")||lbl.equals("Move")){
                            clipIds.clear();clipIds.addAll(selected);clipMove=lbl.equals("Move");
                            selectMode[0]=false;selected.clear();
                            Toast.makeText(app,clipIds.size()+" ready to "+(clipMove?"move":"copy"),Toast.LENGTH_SHORT).show();
                            if(adapterRef[0]!=null)adapterRef[0].notifyDataSetChanged();
                        }else if(lbl.equals("Rename")){
                            String id=selected.iterator().next();
                            String cur="";for(String[] r:entries)if(r[1].equals(id)){cur=r[2];break;}
                            EditText ed=new EditText(app);ed.setText(cur);ed.setSingleLine();
                            new AlertDialog.Builder(app).setTitle("Rename").setView(ed)
                                .setPositiveButton("Rename",(d,wh)->{
                                    String nn=ed.getText().toString().trim();
                                    if(nn.isEmpty())return;
                                    Map<String,String> h=new HashMap<>();
                                    h.put("X-DriveX-Id",id);
                                    try{h.put("X-DriveX-Name",Base64.encodeToString(nn.getBytes("UTF-8"),Base64.NO_WRAP));}catch(Exception ignored){}
                                    dialog.dismiss();
                                    postAction("rename",h,()->open(key,title));
                                }).setNegativeButton("Cancel",null).show();
                        }else if(lbl.equals("Delete")){
                            new AlertDialog.Builder(app).setTitle("Delete "+selected.size()+" items?")
                                .setMessage("Files on the external HDD will be permanently deleted.")
                                .setPositiveButton("Delete",(d,wh)->{
                                    StringBuilder sb=new StringBuilder();
                                    for(String id:selected){if(sb.length()>0)sb.append(',');sb.append(id);}
                                    Map<String,String> h=new HashMap<>();h.put("X-DriveX-Ids",sb.toString());
                                    dialog.dismiss();
                                    postAction("delete",h,()->open(key,title));
                                }).setNegativeButton("Cancel",null).show();
                        }
                    });
                }
            }else if(!clipIds.isEmpty()&&!isDownloads){
                actions.setVisibility(View.VISIBLE);
                TextView paste=new TextView(app);
                paste.setText((clipMove?"Move ":"Paste ")+clipIds.size()+" items here");
                paste.setTextSize(13);paste.setTextColor(0xff111111);paste.setGravity(Gravity.CENTER);
                paste.setBackground(bg(BLUE,8,0));paste.setPadding(app.dp(10),app.dp(10),app.dp(10),app.dp(10));
                paste.setOnClickListener(v->{
                    StringBuilder sb=new StringBuilder();
                    for(String id:clipIds){if(sb.length()>0)sb.append(',');sb.append(id);}
                    Map<String,String> h=new HashMap<>();
                    h.put("X-DriveX-Ids",sb.toString());h.put("X-DriveX-Dest",key);h.put("X-DriveX-Move",clipMove?"1":"0");
                    clipIds.clear();dialog.dismiss();
                    postAction("copy",h,()->open(key,title));
                });
                TextView cancelClip=new TextView(app);cancelClip.setText("Clear");cancelClip.setTextSize(13);cancelClip.setTextColor(MUTED);
                cancelClip.setGravity(Gravity.CENTER);cancelClip.setBackground(bg(CARD,8,0));
                cancelClip.setPadding(app.dp(14),app.dp(10),app.dp(14),app.dp(10));
                cancelClip.setOnClickListener(v->{clipIds.clear();actions.setVisibility(View.GONE);});
                LinearLayout.LayoutParams plp=new LinearLayout.LayoutParams(0,-2,1f);plp.setMargins(0,0,app.dp(8),0);
                actions.addView(paste,plp);actions.addView(cancelClip);
            }else{
                actions.setVisibility(View.GONE);
            }
            selBtn.setBackground(bg(selectMode[0]?BLUE:CARD,8,0));
            selBtn.setTextColor(selectMode[0]?0xff111111:FG);
            foot.setText(entries.size()+" items"+(selected.isEmpty()?"":"  |  "+selected.size()+" selected")+"   |   DriveX Wi-Fi");
        };

        newBtn.setOnClickListener(v->{
            EditText ed=new EditText(app);ed.setHint("Folder name");ed.setSingleLine();
            new AlertDialog.Builder(app).setTitle("New folder").setView(ed)
                .setPositiveButton("Create",(d,wh)->{
                    String fn=ed.getText().toString().trim();
                    if(fn.isEmpty())return;
                    Map<String,String> h=new HashMap<>();
                    h.put("X-DriveX-Parent",key);
                    try{h.put("X-DriveX-Name",Base64.encodeToString(fn.getBytes("UTF-8"),Base64.NO_WRAP));}catch(Exception ignored){}
                    dialog.dismiss();
                    postAction("mkdir",h,()->open(key,title));
                }).setNegativeButton("Cancel",null).show();
        });

        selBtn.setOnClickListener(v->{
            selectMode[0]=!selectMode[0];
            if(!selectMode[0])selected.clear();
            refreshActions.run();
            if(adapterRef[0]!=null)adapterRef[0].notifyDataSetChanged();
        });

        if(entries.isEmpty()){
            TextView empty=new TextView(app);
            empty.setText("This folder is empty");empty.setTextSize(15);empty.setTextColor(MUTED);empty.setGravity(Gravity.CENTER);
            root.addView(empty,new LinearLayout.LayoutParams(-1,0,1f));
        }else{
            ListView list=new ListView(app);
            list.setBackgroundColor(BG);list.setDivider(new ColorDrawable(0xff232323));
            list.setDividerHeight(app.dp(1));list.setSelector(new ColorDrawable(0xff354654));
            BaseAdapter adapter=new BaseAdapter(){
                public int getCount(){return entries.size();}
                public Object getItem(int n){return entries.get(n);}
                public long getItemId(int n){return n;}
                public View getView(int pos,View recycled,ViewGroup parent){
                    LinearLayout row=(LinearLayout)recycled;
                    if(row==null){
                        row=new LinearLayout(app);
                        row.setOrientation(LinearLayout.HORIZONTAL);row.setGravity(Gravity.CENTER_VERTICAL);
                        row.setPadding(app.dp(14),app.dp(8),app.dp(16),app.dp(8));
                        ImageView icon=new ImageView(app);icon.setScaleType(ImageView.ScaleType.CENTER_CROP);
                        row.addView(icon,new LinearLayout.LayoutParams(app.dp(38),app.dp(34)));
                        TextView text=new TextView(app);text.setPadding(app.dp(12),0,app.dp(10),0);
                        text.setTextSize(14);text.setTextColor(FG);text.setSingleLine(true);
                        text.setEllipsize(android.text.TextUtils.TruncateAt.MIDDLE);
                        row.addView(text,new LinearLayout.LayoutParams(0,-2,1f));
                        TextView kind=new TextView(app);kind.setTextSize(12);kind.setTextColor(MUTED);
                        row.addView(kind);
                    }
                    String[] data=entries.get(pos);
                    String id=data[1];
                    boolean isSel=selected.contains(id);
                    row.setBackgroundColor(isSel?0xff354654:BG);
                    ImageView icon=(ImageView)row.getChildAt(0);
                    TextView nameView=(TextView)row.getChildAt(1);
                    TextView kindView=(TextView)row.getChildAt(2);
                    nameView.setText(data[2]);
                    kindView.setText(isSel?"✓":data[0].equals("D")?"Folder":data[0].equals("P")?"Photo":"File");
                    kindView.setTextColor(isSel?BLUE:MUTED);
                    icon.setTag(id);
                    icon.setImageBitmap(drawIcon(data[0],data[2]));
                    if(data[0].equals("P")){
                        Bitmap hit=cache.get(id);
                        if(hit!=null)icon.setImageBitmap(hit);
                        else if(!pool.isShutdown())pool.execute(()->{
                            if(Thread.currentThread().isInterrupted()||!session.equals(Main.cookie)||!id.equals(icon.getTag()))return;
                            try{
                                HttpsURLConnection c=app.connect("thumb/"+id);
                                try{
                                    if(!"image/jpeg".equals(c.getContentType()))return;
                                    try(InputStream in=c.getInputStream()){
                                        Bitmap b=BitmapFactory.decodeStream(in);
                                        if(b!=null){cache.put(id,b);icon.post(()->{if(id.equals(icon.getTag())&&session.equals(Main.cookie))icon.setImageBitmap(b);});}
                                    }
                                }finally{c.disconnect();}
                            }catch(IOException ignored){}catch(Exception ignored){}
                        });
                    }
                    return row;
                }
            };
            adapterRef[0]=adapter;
            list.setAdapter(adapter);
            list.setOnItemLongClickListener((parent,v,i,n)->{
                if(isDownloads)return false;
                selectMode[0]=true;
                String id=entries.get(i)[1];
                if(selected.contains(id))selected.remove(id);else selected.add(id);
                refreshActions.run();adapter.notifyDataSetChanged();
                return true;
            });
            list.setOnItemClickListener((parent,v,i,n)->{
                String[] data=entries.get(i);
                if(selectMode[0]){
                    if(selected.contains(data[1]))selected.remove(data[1]);else selected.add(data[1]);
                    refreshActions.run();adapter.notifyDataSetChanged();
                    return;
                }
                if(data[0].equals("D")){dialog.dismiss();stack.add(key);titles.add(title);open(data[1],data[2]);return;}
                new AlertDialog.Builder(app)
                    .setTitle(data[2])
                    .setMessage("Stream directly over Wi-Fi without saving, or save a copy to your phone?")
                    .setPositiveButton("Stream / View",(d,wh)->streamFile(data[1],data[2]))
                    .setNeutralButton("Save & open",(d,wh)->{dialog.dismiss();downloads.choose(data[2],data[1]);})
                    .setNegativeButton("Cancel",null)
                    .show();
            });
            root.addView(list,new LinearLayout.LayoutParams(-1,0,1f));
        }

        root.addView(actions,new LinearLayout.LayoutParams(-1,-2));
        View d3=new View(app);d3.setBackgroundColor(LINE);
        root.addView(d3,new LinearLayout.LayoutParams(-1,app.dp(1)));
        root.addView(foot,new LinearLayout.LayoutParams(-1,-2));
        refreshActions.run();

        dialog.setContentView(root);
        dialog.setOnDismissListener(d->pool.shutdownNow());
        dialog.show();
    }
}

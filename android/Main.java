package org.drivex.send;

import android.app.*;
import android.content.*;
import android.content.pm.PackageManager;
import android.database.Cursor;
import android.graphics.*;
import android.graphics.drawable.GradientDrawable;
import android.hardware.Camera;
import android.net.Uri;
import android.os.*;
import android.provider.*;
import android.util.Base64;
import android.view.*;
import android.widget.*;
import java.io.*;
import java.net.*;
import java.security.*;
import java.security.cert.X509Certificate;
import java.util.*;
import javax.net.ssl.*;
import com.google.zxing.*;
import com.google.zxing.common.HybridBinarizer;
import com.google.zxing.qrcode.QRCodeReader;

@SuppressWarnings("deprecation")
public class Main extends Activity {
    static volatile String url="",pin="",cookie="";
    static volatile boolean online=false;
    final ArrayList<Uri> items=new ArrayList<>();
    String sharedText="";
    Uri tree;
    TextView status,statusSub,source;
    RingView ring;
    EditText otp;
    Button send;
    CheckBox trust;
    Camera camera;
    boolean scanning,busy;
    final java.util.concurrent.atomic.AtomicInteger count=new java.util.concurrent.atomic.AtomicInteger();
    final java.util.concurrent.atomic.AtomicLong bytesSent=new java.util.concurrent.atomic.AtomicLong();
    long started;
    volatile boolean stopUpload;
    TextView uploadInfo;
    final Downloads downloads=new Downloads(this);

    static final int BG=0xfffbf7f4, CARD=0xffffffff, BORDER=0xffede6df;
    static final int INK=0xff18181b, MUTED=0xff78716c;
    static final int CORAL=0xfff46049, GOLD=0xffffe082, PLUM=0xff2e162b, GREEN=0xff16a34a, AMBER=0xffd97706;

    int dp(int n){return (int)(n*getResources().getDisplayMetrics().density);}
    GradientDrawable boxBg(int color,int radiusDp,int strokeColor){
        GradientDrawable d=new GradientDrawable();
        d.setColor(color);d.setCornerRadius(dp(radiusDp));
        if(strokeColor!=0)d.setStroke(dp(1),strokeColor);
        return d;
    }
    LinearLayout card(LinearLayout parent){
        LinearLayout c=new LinearLayout(this);
        c.setOrientation(LinearLayout.VERTICAL);
        c.setBackground(boxBg(CARD,18,BORDER));
        c.setPadding(dp(16),dp(14),dp(16),dp(16));
        LinearLayout.LayoutParams lp=new LinearLayout.LayoutParams(-1,-2);
        lp.setMargins(0,0,0,dp(12));
        parent.addView(c,lp);
        return c;
    }
    TextView label(LinearLayout box,String s,int size){
        TextView t=new TextView(this);t.setText(s);t.setTextSize(size);t.setTextColor(INK);
        t.setPadding(0,dp(4),0,dp(4));box.addView(t);return t;
    }
    Button button(LinearLayout box,String s,View.OnClickListener f){return button(box,s,f,0xfff5f0eb,INK);}
    Button primaryButton(LinearLayout box,String s,View.OnClickListener f){return button(box,s,f,CORAL,0xffffffff);}
    Button button(LinearLayout box,String s,View.OnClickListener f,int bg,int fg){
        Button b=new Button(this);b.setText(s);b.setAllCaps(false);b.setTextSize(14);
        b.setTypeface(null,Typeface.BOLD);b.setTextColor(fg);
        b.setBackground(boxBg(bg,12,bg==0xfff5f0eb?BORDER:0));
        b.setElevation(0);b.setStateListAnimator(null);
        b.setOnClickListener(f);
        LinearLayout.LayoutParams lp=new LinearLayout.LayoutParams(-1,dp(46));
        lp.setMargins(0,dp(6),0,dp(2));
        box.addView(b,lp);return b;
    }

    // Circular ring gauge inspired by the storage card in the reference UI
    final class RingView extends View {
        int color=0xffd6cec6;float sweep=90;
        RingView(Context c){super(c);}
        void setState(int col,float deg){color=col;sweep=deg;invalidate();}
        protected void onDraw(Canvas canvas){
            float pad=dp(5),w=getWidth(),h=getHeight(),stroke=dp(5);
            Paint p=new Paint(Paint.ANTI_ALIAS_FLAG);
            p.setStyle(Paint.Style.STROKE);p.setStrokeWidth(stroke);p.setStrokeCap(Paint.Cap.ROUND);
            p.setColor(0xffece5de);
            canvas.drawArc(pad,pad,w-pad,h-pad,0,360,false,p);
            p.setColor(color);
            canvas.drawArc(pad,pad,w-pad,h-pad,-90,sweep,false,p);
        }
    }

    // Vibrant 3D-style category tile (coral folder, gold upload, plum downloads)
    final class TileView extends View {
        final int bgCol,textCol,kind;
        final String title,sub;
        TileView(Context c,String title,String sub,int bgCol,int textCol,int kind){
            super(c);this.title=title;this.sub=sub;this.bgCol=bgCol;this.textCol=textCol;this.kind=kind;
            setClickable(true);
        }
        protected void onDraw(Canvas canvas){
            float w=getWidth(),h=getHeight(),r=dp(20);
            Paint p=new Paint(Paint.ANTI_ALIAS_FLAG);
            // Rounded card body
            p.setColor(bgCol);
            canvas.drawRoundRect(0,0,w,h,r,r,p);
            // Title + subtitle
            p.setColor(textCol);p.setTypeface(Typeface.create(Typeface.DEFAULT,Typeface.BOLD));p.setTextSize(dp(14));
            canvas.drawText(title,dp(12),dp(24),p);
            p.setTypeface(Typeface.DEFAULT);p.setTextSize(dp(11));p.setAlpha(200);
            canvas.drawText(sub,dp(12),dp(40),p);
            p.setAlpha(255);
            // Clip artwork inside rounded card
            Path clip=new Path();clip.addRoundRect(0,0,w,h,r,r,Path.Direction.CW);
            canvas.save();canvas.clipPath(clip);
            if(kind==0){
                // 3D yellow folder peeking from bottom right
                canvas.rotate(-6,w*0.65f,h*0.78f);
                p.setColor(0xfffbc02d);
                canvas.drawRoundRect(w*0.30f,h*0.56f,w*0.62f,h*0.72f,dp(5),dp(5),p);
                p.setColor(0xfffff8e1);
                canvas.drawRoundRect(w*0.32f,h*0.62f,w*0.92f,h*0.96f,dp(6),dp(6),p);
                p.setShader(new LinearGradient(0,h*0.64f,0,h*1.08f,0xffffca28,0xfff59e0b,Shader.TileMode.CLAMP));
                canvas.drawRoundRect(w*0.36f,h*0.66f,w*0.98f,h*1.08f,dp(8),dp(8),p);
                p.setShader(null);
            }else if(kind==1){
                // 3D coral upload card
                canvas.rotate(6,w*0.65f,h*0.78f);
                p.setShader(new LinearGradient(0,h*0.58f,0,h*1.05f,0xffff6b57,0xffe64a35,Shader.TileMode.CLAMP));
                canvas.drawRoundRect(w*0.34f,h*0.60f,w*0.96f,h*1.08f,dp(9),dp(9),p);
                p.setShader(null);
                p.setColor(0xffffffff);
                float cx=w*0.65f,cy=h*0.80f,a=dp(10);
                Path arrow=new Path();
                arrow.moveTo(cx,cy-a);arrow.lineTo(cx-a*0.75f,cy);arrow.lineTo(cx-a*0.28f,cy);
                arrow.lineTo(cx-a*0.28f,cy+a*0.85f);arrow.lineTo(cx+a*0.28f,cy+a*0.85f);
                arrow.lineTo(cx+a*0.28f,cy);arrow.lineTo(cx+a*0.75f,cy);arrow.close();
                canvas.drawPath(arrow,p);
            }else{
                // 3D blue photo/download card
                canvas.rotate(-7,w*0.62f,h*0.78f);
                p.setColor(0xfff1f5f9);
                canvas.drawRoundRect(w*0.28f,h*0.58f,w*0.96f,h*1.06f,dp(8),dp(8),p);
                p.setShader(new LinearGradient(w*0.32f,h*0.62f,w*0.92f,h,0xff3b82f6,0xff2563eb,Shader.TileMode.CLAMP));
                canvas.drawRoundRect(w*0.33f,h*0.63f,w*0.91f,h*0.98f,dp(6),dp(6),p);
                p.setShader(null);
                p.setColor(0xffffffff);
                Path mtn=new Path();
                mtn.moveTo(w*0.35f,h*0.96f);mtn.lineTo(w*0.54f,h*0.74f);mtn.lineTo(w*0.68f,h*0.88f);
                mtn.lineTo(w*0.78f,h*0.78f);mtn.lineTo(w*0.89f,h*0.96f);mtn.close();
                canvas.drawPath(mtn,p);
                p.setColor(0xffffb300);canvas.drawCircle(w*0.78f,h*0.70f,dp(4),p);
            }
            canvas.restore();
        }
    }

    void savePrefs(){
        getSharedPreferences("drivex_prefs",MODE_PRIVATE).edit()
            .putString("url",url).putString("pin",pin).putString("cookie",cookie).apply();
    }
    void loadPrefs(){
        if(!url.isEmpty())return;
        SharedPreferences p=getSharedPreferences("drivex_prefs",MODE_PRIVATE);
        url=p.getString("url","");pin=p.getString("pin","");cookie=p.getString("cookie","");
    }
    void updateStatusUI(String main,String sub,int col,float deg){
        if(status!=null){status.setText(main);status.setTextColor(INK);}
        if(statusSub!=null){statusSub.setText(sub);statusSub.setTextColor(col);}
        if(ring!=null)ring.setState(col,deg);
    }
    public void onCreate(Bundle b){
        super.onCreate(b);
        getWindow().addFlags(WindowManager.LayoutParams.FLAG_SECURE);
        getWindow().setStatusBarColor(BG);
        if(Build.VERSION.SDK_INT>=23)getWindow().getDecorView().setSystemUiVisibility(View.SYSTEM_UI_FLAG_LIGHT_STATUS_BAR);
        loadPrefs();
        Intent in=getIntent();String a=in.getAction();
        if(Intent.ACTION_SEND.equals(a)||Intent.ACTION_SEND_MULTIPLE.equals(a)){
            ClipData clip=in.getClipData();
            if(clip!=null)for(int i=0;i<clip.getItemCount();i++)add(clip.getItemAt(i).getUri());
            if(Intent.ACTION_SEND.equals(a))add(in.getParcelableExtra(Intent.EXTRA_STREAM));
            else{
                ArrayList<Uri> many=in.getParcelableArrayListExtra(Intent.EXTRA_STREAM);
                if(many!=null)for(Uri u:many)add(u);
            }
            if(items.isEmpty()&&in.getCharSequenceExtra(Intent.EXTRA_TEXT)!=null)sharedText=in.getCharSequenceExtra(Intent.EXTRA_TEXT).toString();
        }
        home();
        if(!url.isEmpty()&&!cookie.isEmpty())autoConnect();
    }
    void add(Uri u){if(u!=null&&"content".equals(u.getScheme())&&!items.contains(u))items.add(u);}
    void autoConnect(){
        if(busy||url.isEmpty()||cookie.isEmpty())return;
        new Thread(()->{
            try{
                HttpsURLConnection c=connect("ping",2500);
                try{
                    int code=c.getResponseCode();
                    if(code==200){
                        online=true;
                        runOnUiThread(()->updateStatusUI(url.replace("https://","").replace("/",""),"Auto-connected  •  Secure TLS",CORAL,270));
                    }else{
                        online=false;cookie="";savePrefs();
                        runOnUiThread(()->updateStatusUI("Session expired","Enter 6-digit code from PC",AMBER,120));
                    }
                }finally{c.disconnect();}
            }catch(Exception e){
                online=false;
                runOnUiThread(()->updateStatusUI("PC offline","Check Wi-Fi & PC Firewall",MUTED,45));
            }
        }).start();
    }
    void home(){
        scanning=false;
        ScrollView scroll=new ScrollView(this);scroll.setBackgroundColor(BG);
        LinearLayout box=new LinearLayout(this);
        box.setOrientation(LinearLayout.VERTICAL);box.setPadding(dp(18),dp(16),dp(18),dp(36));
        scroll.addView(box);scroll.setFitsSystemWindows(true);setContentView(scroll);

        // Header row ("Hello / DriveX" + circular QR button)
        LinearLayout hdr=new LinearLayout(this);hdr.setGravity(Gravity.CENTER_VERTICAL);
        LinearLayout titles=new LinearLayout(this);titles.setOrientation(LinearLayout.VERTICAL);
        TextView hello=new TextView(this);hello.setText("Hello,");hello.setTextSize(16);hello.setTextColor(MUTED);
        TextView name=new TextView(this);name.setText("DriveX");name.setTextSize(28);name.setTextColor(INK);name.setTypeface(null,Typeface.BOLD);
        titles.addView(hello);titles.addView(name);
        hdr.addView(titles,new LinearLayout.LayoutParams(0,-2,1f));
        Button qrBtn=new Button(this);qrBtn.setText("QR");qrBtn.setTextSize(12);qrBtn.setTypeface(null,Typeface.BOLD);
        qrBtn.setTextColor(INK);qrBtn.setBackground(boxBg(CARD,24,BORDER));qrBtn.setElevation(0);qrBtn.setStateListAnimator(null);
        qrBtn.setOnClickListener(v->scan());
        hdr.addView(qrBtn,new LinearLayout.LayoutParams(dp(48),dp(48)));
        LinearLayout.LayoutParams hlp=new LinearLayout.LayoutParams(-1,-2);hlp.setMargins(0,dp(4),0,dp(16));
        box.addView(hdr,hlp);

        // Colorful 3D-style category cards (Browse HDD / Upload Files / Downloads)
        LinearLayout tiles=new LinearLayout(this);tiles.setOrientation(LinearLayout.HORIZONTAL);
        TileView tBrowse=new TileView(this,"Files","Browse HDD",CORAL,0xffffffff,0);
        tBrowse.setOnClickListener(v->new DriveBrowser(this,downloads).open("root","External HDD"));
        TileView tUpload=new TileView(this,"Upload","To Inbox",GOLD,INK,1);
        tUpload.setOnClickListener(v->{if(!busy)startActivityForResult(new Intent(Intent.ACTION_OPEN_DOCUMENT).setType("*/*").addCategory(Intent.CATEGORY_OPENABLE).putExtra(Intent.EXTRA_ALLOW_MULTIPLE,true),2);});
        TileView tDown=new TileView(this,"Links","Downloads",PLUM,0xffffffff,2);
        tDown.setOnClickListener(v->downloads.list());
        LinearLayout.LayoutParams tl1=new LinearLayout.LayoutParams(0,dp(116),1f);tl1.setMargins(0,0,dp(8),0);
        LinearLayout.LayoutParams tl2=new LinearLayout.LayoutParams(0,dp(116),1f);tl2.setMargins(0,0,dp(8),0);
        LinearLayout.LayoutParams tl3=new LinearLayout.LayoutParams(0,dp(116),1f);
        tiles.addView(tBrowse,tl1);tiles.addView(tUpload,tl2);tiles.addView(tDown,tl3);
        LinearLayout.LayoutParams rlp=new LinearLayout.LayoutParams(-1,-2);rlp.setMargins(0,0,0,dp(14));
        box.addView(tiles,rlp);

        // Connection / Storage ring card (like "Available Storage" card in reference)
        LinearLayout statCard=new LinearLayout(this);
        statCard.setOrientation(LinearLayout.HORIZONTAL);statCard.setGravity(Gravity.CENTER_VERTICAL);
        statCard.setBackground(boxBg(CARD,18,BORDER));
        statCard.setPadding(dp(16),dp(14),dp(16),dp(14));
        LinearLayout statText=new LinearLayout(this);statText.setOrientation(LinearLayout.VERTICAL);
        String hostLabel=url.isEmpty()?"Not connected":url.replace("https://","").replace("/","");
        String subLabel=url.isEmpty()?"Tap Scan QR to pair your PC":cookie.isEmpty()?"Enter 6-digit code below":online?"Auto-connected  •  Secure TLS":"Saved PC  •  Tap Reconnect";
        int ringCol=online?CORAL:url.isEmpty()?0xffd6cec6:cookie.isEmpty()?AMBER:0xff3b82f6;
        float ringDeg=online?270:url.isEmpty()?60:cookie.isEmpty()?140:180;
        status=new TextView(this);status.setText(hostLabel);status.setTextSize(16);status.setTypeface(null,Typeface.BOLD);status.setTextColor(INK);
        statusSub=new TextView(this);statusSub.setText(subLabel);statusSub.setTextSize(12);statusSub.setTextColor(online?CORAL:MUTED);
        statText.addView(status);statText.addView(statusSub);
        statCard.addView(statText,new LinearLayout.LayoutParams(0,-2,1f));
        ring=new RingView(this);ring.setState(ringCol,ringDeg);
        statCard.addView(ring,new LinearLayout.LayoutParams(dp(50),dp(50)));
        LinearLayout.LayoutParams slp=new LinearLayout.LayoutParams(-1,-2);slp.setMargins(0,0,0,dp(14));
        box.addView(statCard,slp);

        // Pairing Card
        LinearLayout connCard=card(box);
        label(connCard,"PC Connection",16).setTypeface(null,Typeface.BOLD);
        primaryButton(connCard,"Scan PC QR code",v->scan());
        otp=new EditText(this);otp.setHint("Six-digit code");otp.setHintTextColor(0xffa8a29e);otp.setTextColor(INK);
        otp.setBackground(boxBg(BG,10,BORDER));otp.setPadding(dp(12),dp(10),dp(12),dp(10));
        otp.setInputType(18);otp.setSaveEnabled(false);
        LinearLayout.LayoutParams olp=new LinearLayout.LayoutParams(-1,-2);olp.setMargins(0,dp(8),0,dp(4));
        connCard.addView(otp,olp);
        trust=new CheckBox(this);trust.setText("Remember device for auto-connect");trust.setTextColor(INK);trust.setChecked(true);connCard.addView(trust);
        button(connCard,"Pair",v->pair());
        if(!url.isEmpty())button(connCard,"Reconnect saved PC",v->autoConnect());

        // Send / Upload Card
        LinearLayout sendCard=card(box);
        label(sendCard,"Send to DriveX Inbox",16).setTypeface(null,Typeface.BOLD);
        source=label(sendCard,tree!=null?"Selected folder including subfolders":sharedText.isEmpty()?items.size()+" selected files":"Shared text as a .txt file",13);
        source.setTextColor(MUTED);
        button(sendCard,"Choose files",v->{if(!busy)startActivityForResult(new Intent(Intent.ACTION_OPEN_DOCUMENT).setType("*/*").addCategory(Intent.CATEGORY_OPENABLE).putExtra(Intent.EXTRA_ALLOW_MULTIPLE,true),2);});
        button(sendCard,"Choose folder",v->{if(!busy)startActivityForResult(new Intent(Intent.ACTION_OPEN_DOCUMENT_TREE),3);});
        send=primaryButton(sendCard,"Upload to external HDD",v->{
            if(cookie.isEmpty()){updateStatusUI("Pair required","Scan QR & pair first",AMBER,120);return;}
            if(busy||items.isEmpty()&&tree==null&&sharedText.isEmpty())return;
            new AlertDialog.Builder(this).setTitle("Send to "+url+"?").setMessage(source.getText()+"\nKeep DriveX open until finished.").setPositiveButton("Send",(dialog,which)->upload()).setNegativeButton("Cancel",null).show();
        });
        uploadInfo=label(sendCard,"Uploads go to DriveX Inbox",12);uploadInfo.setTextColor(MUTED);
        button(sendCard,"Cancel upload",v->stopUpload=true,0xfffee2e2,0xffb91c1c);

        // Downloads Card
        LinearLayout dlCard=card(box);
        downloads.show(dlCard);

        button(box,"Forget PC",v->{if(!busy){online=false;cookie=pin=url="";savePrefs();home();}},0xfffee2e2,0xffb91c1c);
    }
    protected void onActivityResult(int request,int result,Intent in){
        super.onActivityResult(request,result,in);
        if(result!=RESULT_OK||in==null)return;
        if(request==8){if(in.getData()!=null)downloads.save(in.getData());return;}
        items.clear();sharedText="";tree=null;
        if(request==3)tree=in.getData();
        else{
            add(in.getData());ClipData clip=in.getClipData();
            if(clip!=null)for(int i=0;i<clip.getItemCount();i++)add(clip.getItemAt(i).getUri());
        }
        home();
    }
    void scan(){
        if(busy)return;
        if(checkSelfPermission("android.permission.CAMERA")!=PackageManager.PERMISSION_GRANTED){
            requestPermissions(new String[]{"android.permission.CAMERA"},4);return;
        }
        scanning=true;SurfaceView surface=new SurfaceView(this);setContentView(surface);
        surface.getHolder().addCallback(new SurfaceHolder.Callback(){
            public void surfaceChanged(SurfaceHolder h,int f,int w,int height){}
            public void surfaceDestroyed(SurfaceHolder h){release();}
            public void surfaceCreated(SurfaceHolder h){
                try{
                    camera=Camera.open();camera.setDisplayOrientation(90);
                    Camera.Parameters p=camera.getParameters();
                    if(p.getSupportedFocusModes().contains("continuous-picture"))p.setFocusMode("continuous-picture");
                    camera.setParameters(p);camera.setPreviewDisplay(h);camera.startPreview();camera.setOneShotPreviewCallback(Main.this::frame);
                }catch(Exception e){release();home();updateStatusUI("Camera unavailable","Check camera permission",AMBER,60);}
            }
        });
    }
    public void onRequestPermissionsResult(int r,String[] p,int[] g){
        if(r==4&&g.length>0&&g[0]==0)scan();
    }
    void release(){if(camera!=null){camera.setPreviewCallback(null);camera.release();camera=null;}}
    protected void onPause(){super.onPause();if(scanning){release();home();}}
    public void onBackPressed(){if(scanning){release();home();}else super.onBackPressed();}
    void frame(byte[] bytes,Camera c){
        try{
            Camera.Size s=c.getParameters().getPreviewSize();
            int size=Math.min(s.width,s.height);
            PlanarYUVLuminanceSource src=new PlanarYUVLuminanceSource(bytes,s.width,s.height,(s.width-size)/2,(s.height-size)/2,size,size,false);
            String text=new QRCodeReader().decode(new BinaryBitmap(new HybridBinarizer(src))).getText();
            if(text.matches("https://(?:10\\.|192\\.168\\.|172\\.(?:1[6-9]|2[0-9]|3[01])\\.)[0-9.]+:48173/#[A-F0-9]{64}")){
                url=text.split("#")[0];pin=text.split("#")[1];cookie="";online=false;savePrefs();release();home();return;
            }
        }catch(Exception ignored){}
        if(camera!=null)camera.setOneShotPreviewCallback(this::frame);
    }
    HttpsURLConnection connect(String path)throws Exception{return connect(path,10000);}
    HttpsURLConnection connect(String path,int timeoutMs)throws Exception{
        final String expected=pin;
        final URL target=new URL(url+path);
        final String expectedHost=target.getHost();
        SSLContext ctx=SSLContext.getInstance("TLS");
        ctx.init(null,new TrustManager[]{new X509TrustManager(){
            public X509Certificate[] getAcceptedIssuers(){return new X509Certificate[0];}
            public void checkClientTrusted(X509Certificate[] c,String a)throws java.security.cert.CertificateException{throw new java.security.cert.CertificateException();}
            public void checkServerTrusted(X509Certificate[] chain,String a)throws java.security.cert.CertificateException{
                try{
                    StringBuilder hash=new StringBuilder();
                    for(byte b:MessageDigest.getInstance("SHA-256").digest(chain[0].getEncoded()))hash.append(String.format(Locale.US,"%02X",b&255));
                    if(!expected.equals(hash.toString()))throw new GeneralSecurityException("Fingerprint mismatch");
                    chain[0].checkValidity();
                }catch(Exception e){throw new java.security.cert.CertificateException("Scan the current PC QR again",e);}
            }
        }},new SecureRandom());
        HttpsURLConnection conn=(HttpsURLConnection)target.openConnection();
        conn.setSSLSocketFactory(ctx.getSocketFactory());
        conn.setHostnameVerifier((hostname,session)->expectedHost.equals(hostname));
        conn.setInstanceFollowRedirects(false);conn.setUseCaches(false);
        conn.setConnectTimeout(timeoutMs);conn.setReadTimeout(30000);
        if(!cookie.isEmpty())conn.setRequestProperty("Cookie",cookie);
        return conn;
    }
    interface Work{String run() throws Exception;}
    void work(Work task){
        if(busy)return;busy=true;getWindow().addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);
        updateStatusUI("Working…","Please keep DriveX open",0xff3b82f6,180);
        new Thread(()->{
            String msg;
            try{msg=task.run();}catch(Exception e){
                String em=e.getMessage();
                msg="Stopped. "+(em==null||em.isEmpty()?e.getClass().getSimpleName():em);
            }
            final String result=msg;
            runOnUiThread(()->{
                busy=false;getWindow().clearFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);
                if(result.startsWith("Stopped.")){
                    uploadInfo.setText(result);
                    updateStatusUI("Connection issue",result.substring(9).trim(),AMBER,90);
                }else{
                    updateStatusUI(url.replace("https://","").replace("/",""),result,CORAL,270);
                }
            });
        }).start();
    }
    void pair(){
        final String code=otp.getText().toString();final boolean remember=trust.isChecked();
        if(url.isEmpty()||!code.matches("[0-9]{6}")){updateStatusUI("Pair","Scan QR, then enter 6 digits",AMBER,120);return;}
        otp.setText("");
        work(()->{
            cookie="";HttpsURLConnection page=connect("");String html;
            try(InputStream in=page.getInputStream()){ByteArrayOutputStream b=new ByteArrayOutputStream();copy(in,b);html=b.toString("UTF-8");}finally{page.disconnect();}
            java.util.regex.Matcher m=java.util.regex.Pattern.compile("name=key value='([A-F0-9]{32})'").matcher(html);
            if(!m.find())throw new IOException("Update DriveX on your PC.");
            HttpsURLConnection c=connect("pair");c.setDoOutput(true);c.setRequestMethod("POST");
            c.setRequestProperty("Content-Type","application/x-www-form-urlencoded");
            try(OutputStream out=c.getOutputStream()){out.write(("key="+m.group(1)+"&code="+code+(remember?"&trust=1":"")).getBytes("UTF-8"));}
            try{
                if(c.getResponseCode()!=303)throw new IOException("Invalid or expired code.");
                cookie=c.getHeaderField("Set-Cookie").split(";")[0];online=true;if(remember)savePrefs();
                return "Paired  •  Secure TLS";
            }finally{c.disconnect();}
        });
    }
    static void copy(InputStream in,OutputStream out)throws IOException{
        byte[] b=new byte[65536];int n;while((n=in.read(b))!=-1)out.write(b,0,n);
    }
    void sendFile(String name,long size,InputStream input)throws Exception{sendFile(name,size,input,"");}
    void sendFile(String name,long size,InputStream input,String batch)throws Exception{
        try(InputStream in=input){
            if(stopUpload)throw new IOException("Upload cancelled");
            if(size<0||in==null)throw new IOException("Choose a local file with a known size.");
            HttpsURLConnection c=connect("upload");
            try{
                c.setRequestMethod("POST");c.setDoOutput(true);c.setFixedLengthStreamingMode(size);
                c.setRequestProperty("X-DriveX-Path",Base64.encodeToString(name.getBytes("UTF-8"),Base64.NO_WRAP));
                if(batch!=null&&!batch.isEmpty())c.setRequestProperty("X-DriveX-Batch",batch);
                try(OutputStream out=c.getOutputStream()){
                    byte[] buf=new byte[262144];long last=0;
                    for(int n;(n=in.read(buf))!=-1;){
                        if(stopUpload||isDestroyed()||Thread.currentThread().isInterrupted())throw new IOException("Upload cancelled");
                        out.write(buf,0,n);
                        long done=bytesSent.addAndGet(n),now=SystemClock.elapsedRealtime();
                        if(now-last>400){
                            last=now;
                            String msg=String.format(Locale.ROOT,"%.1f MiB   •   %.1f MiB/s",done/1048576.,done/1048576.*1000/Math.max(1,now-started));
                            runOnUiThread(()->uploadInfo.setText(msg));
                        }
                    }
                }
                if(c.getResponseCode()!=201)throw new IOException("Check upload permission and session on PC.");
                count.incrementAndGet();
            }finally{c.disconnect();}
        }
    }
    void folder(String id,String prefix,int depth)throws Exception{
        if(depth>30)throw new IOException("Folder too deep.");
        Uri children=DocumentsContract.buildChildDocumentsUriUsingTree(tree,id);
        try(Cursor c=getContentResolver().query(children,new String[]{"document_id","_display_name","mime_type","_size"},null,null,null)){
            if(c==null)throw new IOException("Cannot read folder.");
            while(c.moveToNext()){
                String child=c.getString(0),name=prefix+"/"+c.getString(1);
                if(DocumentsContract.Document.MIME_TYPE_DIR.equals(c.getString(2)))folder(child,name,depth+1);
                else sendFile(name,c.isNull(3)?-1:c.getLong(3),getContentResolver().openInputStream(DocumentsContract.buildDocumentUriUsingTree(tree,child)));
            }
        }
    }
    void upload(){
        work(()->{
            count.set(0);bytesSent.set(0);started=SystemClock.elapsedRealtime();stopUpload=false;
            if(tree!=null){
                String id=DocumentsContract.getTreeDocumentId(tree);
                String base="Android folder";
                try(Cursor c=getContentResolver().query(DocumentsContract.buildDocumentUriUsingTree(tree,id),new String[]{"_display_name"},null,null,null)){
                    if(c!=null&&c.moveToFirst())base=c.getString(0);
                }
                folder(id,base,0);
            }else if(!sharedText.isEmpty()){
                byte[] b=sharedText.getBytes("UTF-8");sendFile("Shared text.txt",b.length,new ByteArrayInputStream(b));
            }else{
                java.util.concurrent.ExecutorService pool=java.util.concurrent.Executors.newFixedThreadPool(Math.min(2,items.size()));
                java.util.concurrent.atomic.AtomicInteger cursor=new java.util.concurrent.atomic.AtomicInteger();
                java.util.ArrayList<java.util.concurrent.Future<Integer>> jobs=new java.util.ArrayList<>();
                try{
                    for(int worker=0;worker<Math.min(2,items.size());worker++)jobs.add(pool.submit(()->{
                        int index;
                        while(!stopUpload&&(index=cursor.getAndIncrement())<items.size()){
                            Uri u=items.get(index);
                            try(Cursor c=getContentResolver().query(u,new String[]{"_display_name","_size"},null,null,null)){
                                if(c==null||!c.moveToFirst())throw new IOException("Unavailable file");
                                sendFile(c.getString(0),c.isNull(1)?-1:c.getLong(1),getContentResolver().openInputStream(u),(index+1)+"/"+items.size());
                            }
                        }
                        return 0;
                    }));
                    for(java.util.concurrent.Future<Integer> job:jobs)job.get();
                }finally{
                    pool.shutdownNow();pool.awaitTermination(35,java.util.concurrent.TimeUnit.SECONDS);
                }
            }
            String result=(stopUpload?"Cancelled. ":"")+count.get()+" files saved to DriveX Inbox";
            runOnUiThread(()->uploadInfo.setText(result));return result;
        });
    }
}

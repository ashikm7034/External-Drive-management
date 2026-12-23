package org.drivex.send;

import android.app.*;
import android.content.*;
import android.content.pm.PackageManager;
import android.database.Cursor;
import android.hardware.Camera;
import android.net.Uri;
import android.os.*;
import android.provider.*;
import android.view.*;
import android.widget.*;
import android.util.Base64;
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
    final ArrayList<Uri> items=new ArrayList<>();
    String sharedText="";
    Uri tree;
    TextView status,source;
    EditText otp;
    Button send;
    CheckBox trust;
    Camera camera;
    boolean scanning,busy;
    int count;
    final Downloads downloads=new Downloads(this);
    int dp(int n){return (int)(n*getResources().getDisplayMetrics().density);}
    TextView label(LinearLayout box,String s,int size){
        TextView t=new TextView(this);t.setText(s);t.setTextSize(size);t.setPadding(0,dp(12),0,dp(8));box.addView(t);return t;
    }
    Button button(LinearLayout box,String s,View.OnClickListener f){
        Button b=new Button(this);b.setText(s);b.setAllCaps(false);b.setOnClickListener(f);box.addView(b,-1,dp(54));return b;
    }
    public void onCreate(Bundle b){
        super.onCreate(b);getWindow().addFlags(WindowManager.LayoutParams.FLAG_SECURE);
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
    }
    void add(Uri u){if(u!=null&&"content".equals(u.getScheme())&&!items.contains(u))items.add(u);}
    void home(){
        scanning=false;
        ScrollView scroll=new ScrollView(this);LinearLayout box=new LinearLayout(this);
        box.setOrientation(LinearLayout.VERTICAL);box.setPadding(dp(22),dp(22),dp(22),dp(36));scroll.addView(box);scroll.setFitsSystemWindows(true);setContentView(scroll);
        label(box,"DriveX",32).setTextColor(0xff87d4ff);
        label(box,"Start Wi-Fi sharing on your PC. Choose Downloads only for links, or Full drive with uploads for files.",15);
        button(box,"Scan PC QR code",v->scan());
        status=label(box,url.isEmpty()?"Not connected":url+(cookie.isEmpty()?" • Enter code":" • Paired"),16);
        otp=new EditText(this);otp.setHint("Six-digit code");otp.setInputType(18);otp.setSaveEnabled(false);box.addView(otp);
        trust=new CheckBox(this);trust.setText("Trust for this session (up to 8 hours)");box.addView(trust);
        button(box,"Pair",v->pair());
        downloads.show(box);
        label(box,"Send to DriveX Inbox",21);
        source=label(box,tree!=null?"Selected folder including subfolders":sharedText.isEmpty()?items.size()+" selected files":"Shared text as a .txt file",15);
        button(box,"Choose files",v->{if(!busy)startActivityForResult(new Intent(Intent.ACTION_OPEN_DOCUMENT).setType("*/*").addCategory(Intent.CATEGORY_OPENABLE).putExtra(Intent.EXTRA_ALLOW_MULTIPLE,true),2);});
        button(box,"Choose folder",v->{if(!busy)startActivityForResult(new Intent(Intent.ACTION_OPEN_DOCUMENT_TREE),3);});
        send=button(box,"Send to HDD",v->{
            if(cookie.isEmpty()){status.setText("Pair with your PC first.");return;}
            if(busy||items.isEmpty()&&tree==null&&sharedText.isEmpty())return;
            new AlertDialog.Builder(this).setTitle("Send to "+url+"?").setMessage(source.getText()+"\nKeep DriveX open until finished.").setPositiveButton("Send",(dialog,which)->upload()).setNegativeButton("Cancel",null).show();
        });
        button(box,"Forget PC",v->{if(!busy){cookie=pin=url="";home();}});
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
                }catch(Exception e){release();home();status.setText("Camera unavailable.");}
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
                url=text.split("#")[0];pin=text.split("#")[1];cookie="";release();home();return;
            }
        }catch(Exception ignored){}
        if(camera!=null)camera.setOneShotPreviewCallback(this::frame);
    }
    HttpsURLConnection connect(String path)throws Exception{
        final String expected=pin;
        SSLContext ctx=SSLContext.getInstance("TLS");
        ctx.init(null,new TrustManager[]{new X509TrustManager(){
            public X509Certificate[] getAcceptedIssuers(){return new X509Certificate[0];}
            public void checkClientTrusted(X509Certificate[] c,String a)throws java.security.cert.CertificateException{throw new java.security.cert.CertificateException();}
            public void checkServerTrusted(X509Certificate[] chain,String a)throws java.security.cert.CertificateException{
                try{
                    StringBuilder hash=new StringBuilder();
                    for(byte b:MessageDigest.getInstance("SHA-256").digest(chain[0].getEncoded()))hash.append(String.format(Locale.US,"%02X",b&255));
                    if(!expected.equals(hash.toString()))throw new GeneralSecurityException();
                    chain[0].checkValidity();
                }catch(Exception e){throw new java.security.cert.CertificateException("Scan the current PC QR again",e);}
            }
        }},new SecureRandom());
        HttpsURLConnection conn=(HttpsURLConnection)new URL(url+path).openConnection();
        conn.setSSLSocketFactory(ctx.getSocketFactory());conn.setInstanceFollowRedirects(false);conn.setUseCaches(false);
        conn.setConnectTimeout(10000);conn.setReadTimeout(30000);
        if(!cookie.isEmpty())conn.setRequestProperty("Cookie",cookie);
        return conn;
    }
    interface Work{String run() throws Exception;}
    void work(Work task){
        if(busy)return;busy=true;getWindow().addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);status.setText("Working…");
        new Thread(()->{
            String msg;
            try{msg=task.run();}catch(Exception e){msg="Stopped. "+e.getMessage();}
            final String result=msg;runOnUiThread(()->{busy=false;getWindow().clearFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);status.setText(result);});
        }).start();
    }
    void pair(){
        final String code=otp.getText().toString();final boolean remember=trust.isChecked();
        if(url.isEmpty()||!code.matches("[0-9]{6}")){status.setText("Scan the QR, then enter six digits.");return;}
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
                if(c.getResponseCode()!=303)throw new IOException("Request a new code.");
                cookie=c.getHeaderField("Set-Cookie").split(";")[0];return "Paired with "+url;
            }finally{c.disconnect();}
        });
    }
    static void copy(InputStream in,OutputStream out)throws IOException{
        byte[] b=new byte[65536];int n;while((n=in.read(b))!=-1)out.write(b,0,n);
    }
    void sendFile(String name,long size,InputStream input)throws Exception{
        try(InputStream in=input){
            if(size<0||in==null)throw new IOException("Choose a local file with a known size.");
            HttpsURLConnection c=connect("upload");
            try{
                c.setRequestMethod("POST");c.setDoOutput(true);c.setFixedLengthStreamingMode(size);
                c.setRequestProperty("X-DriveX-Path",Base64.encodeToString(name.getBytes("UTF-8"),Base64.NO_WRAP));
                try(OutputStream out=c.getOutputStream()){copy(in,out);}
                if(c.getResponseCode()!=201)throw new IOException("Check upload permission and session on PC.");
                count++;runOnUiThread(()->status.setText(count+" files sent…"));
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
            count=0;
            if(tree!=null){
                String id=DocumentsContract.getTreeDocumentId(tree);
                String base="Android folder";
                try(Cursor c=getContentResolver().query(DocumentsContract.buildDocumentUriUsingTree(tree,id),new String[]{"_display_name"},null,null,null)){
                    if(c!=null&&c.moveToFirst())base=c.getString(0);
                }
                folder(id,base,0);
            }else if(!sharedText.isEmpty()){
                byte[] b=sharedText.getBytes("UTF-8");sendFile("Shared text.txt",b.length,new ByteArrayInputStream(b));
            }else for(Uri u:items){
                try(Cursor c=getContentResolver().query(u,new String[]{"_display_name","_size"},null,null,null)){
                    if(c==null||!c.moveToFirst())throw new IOException("Unavailable file");
                    sendFile(c.getString(0),c.isNull(1)?-1:c.getLong(1),getContentResolver().openInputStream(u));
                }
            }
            return count+" files saved to DriveX Inbox";
        });
    }
}


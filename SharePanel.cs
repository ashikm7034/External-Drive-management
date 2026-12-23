using System;
using System.IO;
using System.Net;
using System.Net.NetworkInformation;
using System.Windows.Forms;
using System.Drawing;

sealed partial class ShareWindow {
    readonly ComboBox mode=new ComboBox();
    readonly Label scope=new Label(),state=new Label(),placeholder=new Label(),devices=new Label(),access=new Label();
    readonly Button copyLink=new Button(),details=new Button();
    static readonly Color bg=Color.FromArgb(24,26,30),surface=Color.FromArgb(38,42,48),accent=Color.FromArgb(123,207,255),soft=Color.FromArgb(183,194,208);
    string folder;
    void Put(Control c,int x,int y,int w,int h,string text){
        c.SetBounds(x,y,w,h);c.Text=text;c.ForeColor=Color.White;c.BackColor=bg;
        var b=c as Button;
        if(b!=null){b.FlatStyle=FlatStyle.Flat;b.FlatAppearance.BorderSize=0;b.BackColor=surface;b.Cursor=Cursors.Hand;}
        var combo=c as ComboBox;
        if(combo!=null){combo.DropDownStyle=ComboBoxStyle.DropDownList;combo.FlatStyle=FlatStyle.Flat;combo.BackColor=surface;}
        Controls.Add(c);
    }
    void Caption(string title,int x,int y,int w){
        var label=new Label();Put(label,x,y,w,24,title);label.ForeColor=soft;
    }
    void UpdateScope(){
        bool selected=mode.SelectedIndex==1,all=mode.SelectedIndex==2;
        list.Visible=selected&&files.Count>0;
        scope.Visible=!list.Visible;
        scope.Text=selected?"No files here. Open the folder you want in DriveX, then reopen Wi-Fi sharing.":
          all?"Paired devices can browse personal files and games on this drive. Hidden, system, linked and .dxv files are excluded.":
          "Paired devices can read downloads and add files here.\n\n"+Path.Combine(Path.GetPathRoot(folder),"DriveX Inbox","Downloads");
        inbox.Visible=all;
        if(!all)inbox.Checked=false;
        access.Text=all?"Read access to the whole drive":selected?"Read access to checked files":"Other folders stay private";
    }
    ShareWindow(string directory){
        SuspendLayout();
        folder=Path.GetFullPath(directory);Usb.Require(folder);
        Text="DriveX    /    Wi-Fi sharing";Font=new Font("Segoe UI",10);BackColor=bg;
        ClientSize=new Size(874,554);FormBorderStyle=FormBorderStyle.FixedDialog;MaximizeBox=false;
        StartPosition=FormStartPosition.CenterScreen;
        var title=new Label();Put(title,28,16,470,44,"Wi-Fi sharing");title.Font=new Font("Segoe UI",19,FontStyle.Bold);
        Put(state,595,23,245,29,"●   Sharing off");state.TextAlign=ContentAlignment.MiddleRight;state.ForeColor=soft;
        Put(new Panel(),28,68,812,1,"");Controls[Controls.Count-1].BackColor=surface;
        Caption("PC address   ·   Use the same private Wi-Fi",28,86,433);
        Put(addresses,28,113,426,30,"");
        foreach(var card in NetworkInterface.GetAllNetworkInterfaces()){
            if(card.OperationalStatus!=OperationalStatus.Up)continue;
            foreach(var a in card.GetIPProperties().UnicastAddresses)
                if(Private(a.Address))addresses.Items.Add(a.Address);
        }
        if(addresses.Items.Count>0)addresses.SelectedIndex=0;
        Caption("Share from "+Path.GetPathRoot(folder),28,159,418);
        Put(mode,28,185,426,32,"");
        mode.Items.AddRange(new object[]{"Downloads only   ·   Android link downloads","Selected files   ·   Read only","Full external drive"});
        Put(scope,28,231,426,118,"");scope.ForeColor=soft;
        Put(list,28,227,426,132,"");list.CheckOnClick=true;list.HorizontalScrollbar=true;list.BackColor=surface;list.BorderStyle=BorderStyle.None;
        foreach(string file in Directory.EnumerateFiles(folder)){
            if((File.GetAttributes(file)&(FileAttributes.Hidden|FileAttributes.System|FileAttributes.ReparsePoint))!=0||
                Path.GetExtension(file).Equals(".dxv",StringComparison.OrdinalIgnoreCase))continue;
            list.Items.Add(Path.GetFileName(file));files.Add(file);
        }
        Put(inbox,28,316,424,32,"Allow Android uploads to DriveX Inbox");inbox.BringToFront();
        Put(access,28,367,430,27,"");access.ForeColor=accent;
        mode.SelectedIndexChanged+=delegate{UpdateScope();};mode.SelectedIndex=0;
        Put(start,28,401,426,46,"Start sharing");start.ForeColor=bg;start.BackColor=accent;
        Put(link,28,467,301,32,"");link.ReadOnly=true;link.BorderStyle=BorderStyle.None;link.ForeColor=accent;
        Put(copyLink,339,460,115,34,"Copy URL");
        Put(details,28,503,200,32,"Verify certificate");
        Put(new Panel(),476,91,1,439,"");Controls[Controls.Count-1].BackColor=surface;
        Put(qr,549,90,245,245,"");qr.SizeMode=PictureBoxSizeMode.Zoom;qr.BackColor=Color.White;
        Put(placeholder,508,93,330,235,"Connect your phone\n\n1    Choose what to share.\n\n2    Start sharing to display the QR.\n\n3    Scan in DriveX for Android and\n      enter the one-time code.");
        placeholder.Padding=new Padding(16,14,8,6);placeholder.BackColor=surface;
        Put(status,499,347,340,43,"");status.Font=new Font("Segoe UI",16,FontStyle.Bold);status.TextAlign=ContentAlignment.MiddleCenter;status.ForeColor=accent;
        Put(devices,493,395,355,45,"");devices.ForeColor=soft;devices.TextAlign=ContentAlignment.TopCenter;
        Put(reset,511,444,154,38,"New code");Put(forget,676,444,154,38,"Revoke all");
        Caption("Closing this window ends all sessions.",511,507,348);
        start.Click+=delegate{
            if(session!=null){Stop();return;}
            bool only=mode.SelectedIndex==0,all=mode.SelectedIndex==2;
            if(addresses.SelectedIndex<0){MessageBox.Show("Connect to a private network first.");return;}
            var chosen=new System.Collections.Generic.List<string>();
            if(!all&&!only){
                foreach(int i in list.CheckedIndices)chosen.Add(files[i]);
                if(chosen.Count==0){MessageBox.Show("Select files to share.");return;}
            }
            if(all&&MessageBox.Show("Allow paired devices to browse visible files on "+Path.GetPathRoot(folder)+" including photos and games?"+(inbox.Checked?" Android uploads are enabled.":""),"Confirm full drive access",MessageBoxButtons.YesNo,MessageBoxIcon.Warning,MessageBoxDefaultButton.Button2)!=DialogResult.Yes)return;
            try{
                var address=(IPAddress)addresses.SelectedItem;
                session=new Session(address,chosen.ToArray(),48173,all||only?Path.GetPathRoot(folder):null,only||inbox.Checked,only);
                qr.Image=PairImage.Make(session.Url+"#"+session.Fingerprint);
                link.Text=session.Url;
                access.Text=address+"    /    "+(only?"Downloads only":all?(inbox.Checked?"Full drive + uploads":"Full drive, read only"):chosen.Count+" selected files");
                state.Text="●   Sharing on";state.ForeColor=Color.LightGreen;
                start.Text="Stop sharing";start.BackColor=Color.FromArgb(255,171,153);
                mode.Enabled=addresses.Enabled=list.Enabled=inbox.Enabled=false;
                reset.Visible=forget.Visible=qr.Visible=link.Visible=copyLink.Visible=details.Visible=true;placeholder.Visible=false;
                timer.Start();UpdateStatus();
            }catch(Exception ex){Stop();MessageBox.Show(ex.Message,"Unable to start sharing");}
        };
        copyLink.Click+=delegate{try{Clipboard.SetText(link.Text);}catch{MessageBox.Show("Copy the URL manually.");}};
        details.Click+=delegate{MessageBox.Show("Before entering a browser code, compare this SHA-256 fingerprint with the browser certificate. If you cannot verify it, stop.\n\n"+session.Fingerprint,"Verify browser connection");};
        reset.Click+=delegate{session.NewCode();UpdateStatus();};
        forget.Click+=delegate{session.Revoke();UpdateStatus();};
        timer.Interval=1000;timer.Tick+=delegate{UpdateStatus();};
        FormClosing+=delegate{Stop();};Stop();ResumeLayout();
    }
    void UpdateStatus(){
        if(session==null)return;
        status.Text=session.Status;devices.Text=session.Count+" active sessions   ·   Code expires in 3 min";
    }
    void Stop(){
        timer.Stop();if(session!=null)session.Dispose();session=null;
        if(qr.Image!=null){qr.Image.Dispose();qr.Image=null;}
        link.Clear();status.Text="";devices.Text="Browser access uses the same QR.\nVerify the certificate first.";
        start.Text="Start sharing";start.BackColor=accent;state.Text="●   Sharing off";state.ForeColor=soft;
        placeholder.Visible=true;reset.Visible=forget.Visible=qr.Visible=link.Visible=copyLink.Visible=details.Visible=false;
        list.Enabled=addresses.Enabled=mode.Enabled=inbox.Enabled=true;UpdateScope();
    }
}

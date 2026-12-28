package org.carbonatite.chat;

import android.app.*;
import android.content.*;
import android.graphics.*;
import android.graphics.drawable.GradientDrawable;
import android.net.*;
import android.os.*;
import android.text.InputFilter;
import android.text.InputType;
import android.view.*;
import android.view.inputmethod.*;
import android.widget.*;
import java.net.*;
import java.util.Date;

public final class Chat extends Activity {
    static final int TEAL=0xff00695c, INK=0xff172928, DIM=0xff506965, PALE=0xffeef4f3;
    static final int FULL=-1, WRAP=-2;
    LinearLayout root,feed;
    ScrollView scroll;
    EditText peer,input;
    TextView status,pending,unopened;
    Media waiting;
    Button connect,copy,start;
    ImageButton send,add;
    Switch local;
    Session session;
    String key, copied;
    AlertDialog prompt;
    Viewer viewer;
    int generation,ttl,request;
    boolean chatting;

    int dp(int n) { return Math.round(n*getResources().getDisplayMetrics().density); }
    LinearLayout row(boolean vertical,int pad) {
        LinearLayout v=new LinearLayout(this);
        if(vertical) v.setOrientation(LinearLayout.VERTICAL);
        else v.setGravity(Gravity.CENTER_VERTICAL);
        v.setPadding(dp(pad),dp(pad),dp(pad),dp(pad));
        return v;
    }
    GradientDrawable pill(int color,int radius) {
        GradientDrawable shape=new GradientDrawable();
        shape.setColor(color);
        shape.setCornerRadius(dp(radius));
        return shape;
    }
    TextView label(String s,int size,int color) {
        TextView v=new TextView(this);
        v.setText(s); v.setTextSize(size); v.setTextColor(color);
        v.setPadding(0,dp(4),0,dp(4));
        return v;
    }
    Button button(String s,View.OnClickListener click) {
        Button b=new Button(this);
        b.setText(s); b.setAllCaps(false); b.setTextSize(16);
        b.setTextColor(Color.WHITE); b.setBackground(pill(TEAL,24));
        b.setOnClickListener(click);
        return b;
    }
    ImageButton icon(int id,String title,View.OnClickListener click) {
        ImageButton b=new ImageButton(this);
        b.setImageResource(id); b.setContentDescription(title);
        b.setBackground(pill(id==R.drawable.send?TEAL:Color.WHITE,24));
        b.setOnClickListener(click);
        return b;
    }
    EditText field(String hint,int limit) {
        EditText v=new EditText(this);
        v.setTextSize(16); v.setTextColor(INK); v.setHintTextColor(DIM);
        v.setHint(hint); v.setBackground(pill(PALE,24));
        v.setPadding(dp(16),dp(12),dp(16),dp(12));
        v.setSaveEnabled(false); v.setMaxLines(5); v.setFilters(new InputFilter[]{new InputFilter.LengthFilter(limit)});
        v.setImeOptions(EditorInfo.IME_FLAG_NO_PERSONALIZED_LEARNING|EditorInfo.IME_FLAG_NO_EXTRACT_UI);
        v.setInputType(InputType.TYPE_CLASS_TEXT|InputType.TYPE_TEXT_FLAG_MULTI_LINE|
                InputType.TYPE_TEXT_FLAG_NO_SUGGESTIONS);
        return v;
    }
    @Override public void onCreate(Bundle state) {
        super.onCreate(state);
        getWindow().addFlags(WindowManager.LayoutParams.FLAG_SECURE);

        if(Build.VERSION.SDK_INT>=33) setRecentsScreenshotEnabled(false);
        root=row(true,0);
        root.setBackgroundColor(Color.WHITE);
        root.setImportantForAutofill(View.IMPORTANT_FOR_AUTOFILL_NO_EXCLUDE_DESCENDANTS);
        root.setSaveFromParentEnabled(false);
        getWindow().setStatusBarColor(Color.WHITE);
        getWindow().setNavigationBarColor(Color.WHITE);
        getWindow().getDecorView().setSystemUiVisibility(View.SYSTEM_UI_FLAG_LIGHT_STATUS_BAR|
            View.SYSTEM_UI_FLAG_LIGHT_NAVIGATION_BAR);
        if(Build.VERSION.SDK_INT>=35) root.setOnApplyWindowInsetsListener((v,i)->{
            Insets in=i.getInsets(WindowInsets.Type.systemBars()|WindowInsets.Type.ime()|
                    WindowInsets.Type.displayCutout());
            v.setPadding(in.left,in.top,in.right,in.bottom);
            return i;
        });
        setContentView(root);
        home("");
    }
    void home(String reason) {
        reset();
        LinearLayout page=row(true,24);
        ScrollView pane=new ScrollView(this);
        root.addView(pane,FULL,FULL); pane.addView(page,FULL,WRAP);
        ImageView logo=new ImageView(this);
        logo.setImageResource(R.drawable.icon);
        page.addView(logo,dp(48),dp(48));
        TextView title=label("Carbonatite",30,INK);
        title.setTypeface(Typeface.DEFAULT_BOLD);
        page.addView(title);
        page.addView(label("New chat",20,TEAL));
        page.addView(label("Exchange keys through a trusted channel. Both people need to be online and tap Connect.",16,INK));
        local=new Switch(this);
        local.setText("Same Wi-Fi only"); local.setTextSize(16);
        page.addView(local,FULL,dp(56));
        TextView privacy=label("",14,DIM);
        local.setOnCheckedChangeListener((v,on)->privacy.setText(on?
            "Use this on both phones. Keys include your local IP address.":
            "Cloudflare discovers your public address. Your chat partner will see it."));
        local.setChecked(true); local.setChecked(false);
        page.addView(privacy);
        status=label(reason,15,TEAL);
        page.addView(status);
        start=button("Create my key",v->begin());
        page.addView(start);
        copy=button("Copy my key",v->{
            ClipData clip=ClipData.newPlainText("Carbonatite",key);
            PersistableBundle extras=new PersistableBundle();
            extras.putBoolean("android.content.extra.IS_SENSITIVE",true);
            clip.getDescription().setExtras(extras);
            getSystemService(ClipboardManager.class).setPrimaryClip(clip);
            copied=key;
            copy.setText("Copied · Tap to copy again");
        });
        page.addView(copy);
        page.addView(label("",6,INK));
        peer=field("Paste their CB1 key",128);
        page.addView(peer);
        page.addView(label("",6,INK));
        connect=button("Connect",v->{
            connect.setEnabled(false);
            status.setText("Waiting for the other person…");
            session.pair(peer.getText().toString());
        });
        page.addView(connect);
        copy.setVisibility(View.GONE); peer.setVisibility(View.GONE); connect.setVisibility(View.GONE);
        page.addView(label("Experimental Android build · No independent audit. Chats clear when disconnected.",13,DIM));
    }
    void begin() {
        Inet4Address address=null;
        if(local.isChecked()) {
            ConnectivityManager cm=getSystemService(ConnectivityManager.class);
            Network network=cm.getActiveNetwork();
            NetworkCapabilities caps=cm.getNetworkCapabilities(network);
            LinkProperties props=cm.getLinkProperties(network);
            if(caps!=null && caps.hasTransport(NetworkCapabilities.TRANSPORT_WIFI) && props!=null)
                for(LinkAddress link:props.getLinkAddresses())
                    if(link.getAddress() instanceof Inet4Address) address=(Inet4Address)link.getAddress();
            if(address==null) {status.setText("Join an IPv4 Wi-Fi network first.");return;}
        }
        launch(address);
    }
    void launch(Inet4Address address) {
        local.setEnabled(false); start.setVisibility(View.GONE);
        status.setText("Creating your key…");
        final int token=generation;
        session=new Session(address,new Session.Events() {
            void ui(Runnable action) { runOnUiThread(()->{if(token==generation) action.run();}); }
            public void address(String s) {ui(()->{
                clearKey(); key=s;
                copy.setVisibility(View.VISIBLE); connect.setVisibility(View.VISIBLE); peer.setVisibility(View.VISIBLE);
                copy.setText("Copy my key");
                status.setText("Share this key for this chat only.");
            });}
            public void connected() {ui(()->chat());}
            public void ended(String why) {ui(()->home(why));}
            public void text(String text) {ui(()->bubble(text,false));}
            public void delivered() {ui(()->{
                if(pending!=null) pending.setText(time()+"   Delivered");
                pending=null; busy(false);
            });}
            public void media(Media m) {ui(()->offer(m));}
            public void notice(String text) {ui(()->{
                if(chatting) toast(text);
                else {status.setText(text); connect.setEnabled(true);}
            });}
        });
        new Thread(session,"CB1").start();
    }
    void clearKey() {
        key=null;
        clearExpiredCopy();
    }
    // Android restricts clipboard reads while another app has focus.
    void clearExpiredCopy() {
        if(copied==null || copied.equals(key) || !hasWindowFocus()) return;
        ClipboardManager cm=getSystemService(ClipboardManager.class);
        ClipDescription d=cm.getPrimaryClipDescription();
        if(d!=null && "Carbonatite".contentEquals(String.valueOf(d.getLabel()))) {
            ClipData c=cm.getPrimaryClip();
            if(c!=null && c.getItemCount()==1 && copied.equals(c.getItemAt(0).getText()))
                cm.clearPrimaryClip();
        }
        copied=null;
    }
    @Override public void onWindowFocusChanged(boolean focus) {
        super.onWindowFocusChanged(focus);
        if(focus) clearExpiredCopy();
    }
    void showPrompt(AlertDialog.Builder builder) {
        prompt=builder.create();
        prompt.getWindow().addFlags(WindowManager.LayoutParams.FLAG_SECURE);
        prompt.setOnDismissListener(d->{if(prompt==d) prompt=null;});
        prompt.show();
    }
    void chat() {
        clearKey(); chatting=true;
        peer.setText("");
        root.removeAllViews();
        LinearLayout header=row(false,6);
        header.addView(icon(R.drawable.back,"End chat",v->onBackPressed()),dp(48),dp(48));
        LinearLayout title=row(true,0);
        TextView name=label("Private chat",19,INK);
        name.setTypeface(Typeface.DEFAULT_BOLD);
        title.addView(name);
        title.addView(label("●  Connected   ·   End-to-end encrypted",12,TEAL));
        header.addView(title);
        root.addView(header);
        scroll=new ScrollView(this); scroll.setBackgroundColor(0xfff5f8f7);
        feed=row(true,12); scroll.addView(feed,FULL,WRAP);
        TextView intro=label("Messages clear when either person leaves",13,DIM);
        intro.setGravity(Gravity.CENTER); feed.addView(intro);
        root.addView(scroll,new LinearLayout.LayoutParams(FULL,0,1));
        LinearLayout bar=row(false,8);
        add=icon(R.drawable.add,"Attach photo",v->choose());
        bar.addView(add,dp(48),dp(48));
        input=field("Message",4096);
        bar.addView(input,new LinearLayout.LayoutParams(0,WRAP,1));
        bar.addView(new Space(this),dp(8),1);
        send=icon(R.drawable.send,"Send",v->{
            String text=input.getText().toString();
            if(text.trim().isEmpty()) return;
            busy(true); bubble(text,true); session.sendText(text); input.setText("");
        });
        bar.addView(send,dp(48),dp(48));
        root.addView(bar);
        input.requestFocus();
    }
    void busy(boolean busy) {
        for(View v:new View[]{add,send}) {v.setEnabled(!busy); v.setAlpha(busy?0.45f:1f);}
    }
    String time() { return android.text.format.DateFormat.getTimeFormat(this).format(new Date()); }
    TextView bubble(String s,boolean mine) {
        LinearLayout box=row(true,12);
        box.setBackground(pill(mine?TEAL:Color.WHITE,18));
        TextView body=label(s,17,mine?Color.WHITE:INK);
        body.setMaxWidth((int)(getResources().getDisplayMetrics().widthPixels*.69));
        box.addView(body);
        TextView stamp=label(time()+(mine?"   Sending…":""),11,mine?0xffccebe3:DIM);
        stamp.setGravity(Gravity.END); box.addView(stamp,FULL,WRAP);
        if(mine) pending=stamp;
        LinearLayout.LayoutParams p=new LinearLayout.LayoutParams(WRAP,WRAP);
        p.topMargin=dp(8); p.gravity=mine?Gravity.END:Gravity.START;
        if(feed.getChildCount()>200) {
            View oldest=feed.getChildAt(1);
            if(unopened!=null && unopened.getParent()==oldest) {
                unopened.setOnClickListener(null);
                waiting.close(); waiting=null;
                unopened=null;
            }
            feed.removeViewAt(1);
        }
        feed.addView(box,p);
        ScrollView pane=scroll;
        pane.post(()->pane.fullScroll(View.FOCUS_DOWN));
        return body;
    }
    void offer(Media m) {
        closeViewer();
        if(unopened!=null) {unopened.setText("Expired"); unopened.setOnClickListener(null);}
        TextView item=bubble(m.name()+"  ·  "+m.policy()+"\nTap to open",false);
        unopened=item; waiting=m;
        item.setOnClickListener(v->{
            item.setOnClickListener(null); item.setText("Opened"); unopened=null; waiting=null;
            if(m.begin()) {viewer=new Viewer(this,m); viewer.show();}
        });
    }
    void choose() {
        showPrompt(new AlertDialog.Builder(this).setTitle("Send a photo").setItems(
            new String[]{"View once","10 seconds","30 seconds"},(dialog,i)->{
                ttl=new int[]{0,10,30}[i];
                request=generation;
                startActivityForResult(new Intent(Intent.ACTION_OPEN_DOCUMENT)
                    .addCategory(Intent.CATEGORY_OPENABLE).setType("image/*"),42);
            }));
    }
    @Override protected void onActivityResult(int code,int result,Intent data) {
        super.onActivityResult(code,result,data);
        if(code!=42 || result!=RESULT_OK || data==null || generation!=request || !chatting) return;
        busy(true);
        int token=generation, limit=ttl;
        Uri uri=data.getData();
        new Thread(()->{
            try {
                Media.Source photo=Photo.read(getContentResolver(),uri,limit);
                runOnUiThread(()->{
                    if(generation!=token) {photo.close();return;}
                    bubble("Photo  ·  "+(limit==0?"View once":limit+"s"),true);
                    session.sendMedia(photo);
                });
            } catch(Exception e) {
                runOnUiThread(()->{if(generation==token) {busy(false);toast("Couldn’t load this photo.");}});
            }
        },"Photo").start();
    }
    void toast(String s) {Toast.makeText(this,s,Toast.LENGTH_SHORT).show();}
    void closeViewer() {if(viewer!=null) {viewer.dismiss();viewer=null;}}
    void reset() {
        generation++;
        if(session!=null) session.close();
        session=null; chatting=false;
        if(prompt!=null) {prompt.dismiss();prompt=null;}
        if(input!=null) input.getText().clear();
        if(peer!=null) peer.getText().clear();
        if(feed!=null) feed.removeAllViews();
        if(waiting!=null) {waiting.close(); waiting=null;}
        closeViewer(); clearKey();
        root.removeAllViews();
        feed=null; scroll=null; input=null; pending=null; unopened=null; send=add=null;
    }
    @Override public void onBackPressed() {
        if(session==null) super.onBackPressed();
        else if(!chatting) home("");
        else {
            int token=generation;
            showPrompt(new AlertDialog.Builder(this).setMessage("End this chat and clear messages?")
                .setNegativeButton("Cancel",null).setPositiveButton("End chat",(d,i)->{
                    if(token==generation) home("");
                }));
        }
    }
    @Override protected void onPause() {closeViewer();super.onPause();}
    @Override protected void onDestroy() {reset();super.onDestroy();}
}

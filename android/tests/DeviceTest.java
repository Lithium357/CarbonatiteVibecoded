package org.carbonatite.chat;

import android.app.Instrumentation;
import android.content.*;
import android.content.pm.ApplicationInfo;
import android.view.inputmethod.EditorInfo;
import android.view.View;
import android.security.NetworkSecurityPolicy;
import android.os.Bundle;
import android.view.WindowManager;
import android.widget.*;
import java.net.*;
import java.util.concurrent.*;
import java.util.function.BooleanSupplier;

public final class DeviceTest extends Instrumentation implements Session.Events {
    final CompletableFuture<String> key=new CompletableFuture<>(), received=new CompletableFuture<>();
    Chat chat;
    Session peer;
    public void address(String s) {key.complete(s);}
    public void connected() {peer.sendText("From test peer");}
    public void text(String s) {received.complete(s);}
    public void ended(String s) {notice(s);}
    public void notice(String s) {received.completeExceptionally(new Exception(s));}
    public void delivered() {}
    public void media(Media m) {m.close();}
    @Override public void onCreate(Bundle args) {super.onCreate(args);start();}
    void until(BooleanSupplier condition) throws Exception {
        for(int i=0;i<300;i++) {
            boolean[] result={false};
            runOnMainSync(()->result[0]=condition.getAsBoolean());
            if(result[0]) return;
            Thread.sleep(100);
        }
        throw new Exception("UI timeout");
    }
    @Override public void onStart() {
        Bundle result=new Bundle();
        try {
            SecurityChecks.main(new String[0]);
            chat=(Chat)startActivitySync(new Intent(getTargetContext(),Chat.class).addFlags(Intent.FLAG_ACTIVITY_NEW_TASK));
            Inet4Address ip=(Inet4Address)InetAddress.getByName("127.0.0.1");
            peer=new Session(ip,this);
            new Thread(peer).start();
            runOnMainSync(()->chat.launch(ip));
            until(()->chat.key!=null);
            until(()->chat.hasWindowFocus());
            ClipboardManager clipboard=chat.getSystemService(ClipboardManager.class);
            until(()->{
                int flags=chat.getApplicationInfo().flags;
                return (flags&(ApplicationInfo.FLAG_ALLOW_BACKUP|ApplicationInfo.FLAG_DEBUGGABLE))==0
                    && !NetworkSecurityPolicy.getInstance().isCleartextTrafficPermitted()
                    && chat.root.getImportantForAutofill()==View.IMPORTANT_FOR_AUTOFILL_NO_EXCLUDE_DESCENDANTS
                    && !chat.peer.isSaveEnabled();
            });
            runOnMainSync(()->chat.copy.performClick());
            until(()->clipboard.hasPrimaryClip() && clipboard.getPrimaryClipDescription().getExtras()
                .getBoolean("android.content.extra.IS_SENSITIVE"));
            String remote=key.get(10,TimeUnit.SECONDS);
            runOnMainSync(()->{
                peer.pair(chat.key);
                chat.peer.setText(remote);
                chat.connect.performClick();
            });
            until(()->chat.chatting && chat.feed.getChildCount()==2);
            until(()->{
                LinearLayout box=(LinearLayout)chat.feed.getChildAt(1);
                return "From test peer".contentEquals(((TextView)box.getChildAt(0)).getText()) &&
                    (chat.getWindow().getAttributes().flags&WindowManager.LayoutParams.FLAG_SECURE)!=0;
            });
            until(()->!clipboard.hasPrimaryClip() && chat.key==null && chat.peer.length()==0
                && !chat.input.isSaveEnabled()
                && (chat.input.getImeOptions()&EditorInfo.IME_FLAG_NO_PERSONALIZED_LEARNING)!=0);
            runOnMainSync(()->chat.add.performClick());
            until(()->chat.prompt!=null &&
                (chat.prompt.getWindow().getAttributes().flags&WindowManager.LayoutParams.FLAG_SECURE)!=0);
            runOnMainSync(()->chat.prompt.dismiss());
            until(()->chat.hasWindowFocus());
            runOnMainSync(()->{chat.input.setText("From Android ✓");chat.send.performClick();});
            if(!"From Android ✓".equals(received.get(10,TimeUnit.SECONDS))) throw new Exception("Message mismatch");
            until(()->chat.pending==null && chat.send.isEnabled());
            byte[] root=Crypto.random(32);
            Media photo;
            try(Media.Source source=new Media.Source(Media.IMAGE,10,new byte[1024*768*3],Crypto.EMPTY)) {
                photo=Media.accept(root,0,source.encode(root,1));
            } finally { Crypto.wipe(root); }
            runOnMainSync(()->{chat.offer(photo);chat.unopened.performClick();});
            until(()->chat.viewer!=null && chat.viewer.isShowing() && chat.viewer.bitmap!=null &&
                (chat.viewer.getWindow().getAttributes().flags&WindowManager.LayoutParams.FLAG_SECURE)!=0);
            Viewer opened=chat.viewer;
            runOnMainSync(()->callActivityOnPause(chat));
            until(()->chat.viewer==null && opened.bitmap==null && !opened.isShowing());
            if(photo.begin() || photo.next(1)!=null) throw new Exception("Photo retained");
            runOnMainSync(()->callActivityOnResume(chat));
            until(()->chat.hasWindowFocus());
            EditText draft=chat.input;
            runOnMainSync(()->{
                draft.setText("Discard me");
                clipboard.setPrimaryClip(ClipData.newPlainText("Other","Unrelated"));
                chat.onBackPressed();
            });
            until(()->chat.prompt!=null && chat.prompt.isShowing());
            peer.close();
            until(()->!chat.chatting && chat.feed==null && chat.session==null);
            until(()->chat.hasWindowFocus() && chat.prompt==null && draft.length()==0
                && "Unrelated".contentEquals(clipboard.getPrimaryClip().getItemAt(0).getText()));
            runOnMainSync(clipboard::clearPrimaryClip);
            result.putString("result","CB1_DEVICE_PASS");
            finish(-1,result);
        } catch(Throwable e) {
            result.putString("error",android.util.Log.getStackTraceString(e));
            finish(0,result);
        } finally { if(peer!=null) peer.close(); }
    }
}

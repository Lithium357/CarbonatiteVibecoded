package org.carbonatite.chat;

import android.app.Instrumentation;
import android.content.Intent;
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
            chat=(Chat)startActivitySync(new Intent(getTargetContext(),Chat.class).addFlags(Intent.FLAG_ACTIVITY_NEW_TASK));
            Inet4Address ip=(Inet4Address)InetAddress.getByName("127.0.0.1");
            peer=new Session(ip,this);
            new Thread(peer).start();
            runOnMainSync(()->chat.launch(ip));
            until(()->chat.key!=null);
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
            runOnMainSync(()->{chat.input.setText("From Android ✓");chat.send.performClick();});
            if(!"From Android ✓".equals(received.get(10,TimeUnit.SECONDS))) throw new Exception("Message mismatch");
            until(()->chat.pending==null && chat.send.isEnabled());
            peer.close();
            until(()->!chat.chatting && chat.feed==null && chat.session==null);
            result.putString("result","CB1_DEVICE_PASS");
            finish(-1,result);
        } catch(Throwable e) {
            result.putString("error",android.util.Log.getStackTraceString(e));
            finish(0,result);
        } finally { if(peer!=null) peer.close(); }
    }
}

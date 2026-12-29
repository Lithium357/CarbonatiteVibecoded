package org.carbonatite.chat;

import java.io.*;
import java.util.*;
import java.net.*;
import java.util.concurrent.*;
import static org.carbonatite.chat.Crypto.*;

public final class Interop implements Session.Events {
    final CompletableFuture<String> key=new CompletableFuture<>();
    final CompletableFuture<Boolean> done=new CompletableFuture<>();
    final Session session;
    int delivered;
    boolean text,media,sent;
    Interop() throws Exception {
        session=new Session((Inet4Address)InetAddress.getByName("127.0.0.1"),this);
    }
    public void address(String code) { key.complete(code); }
    public void connected() { session.sendText(String.join("", Collections.nCopies(900,"hello ☕"))); }
    public void text(String value) { text="desktop ✓".equals(value); check(); }
    public void media(Media m) {
        try {
            byte[] block=new byte[Media.PCM];
            Arrays.fill(block,(byte)13);
            media=m.seconds==10 && m.begin() && Arrays.equals(m.next(0),block) && !m.begin()
                  && m.next(300)==null;
            check();
        } catch(Exception e) { done.completeExceptionally(e); }
    }
    public void delivered() {
        delivered++; check();
    }
    void check() {
        if(text && delivered==1 && !sent) {
            sent=true;
            byte[] audio=new byte[Media.PCM*3];
            Arrays.fill(audio,(byte)42);
            session.sendMedia(new Media.Source(Media.AUDIO,30,EMPTY,audio));
        }
        if(delivered==2 && text && media) done.complete(true);
    }
    public void notice(String message) {done.completeExceptionally(new Exception(message));}
    public void ended(String reason) {notice(reason);}
    // Inspect only this test's disposable loopback session after the owner thread exits.
    Object field(String name) throws Exception {
        java.lang.reflect.Field value=Session.class.getDeclaredField(name);
        value.setAccessible(true);
        return value.get(session);
    }
    void checkClosed() throws Exception {
        require(field("identity")==null && field("kem")==null);
        require(((DatagramSocket)field("socket")).isClosed());
        require(((Map<?,?>)field("pending")).isEmpty() && ((Map<?,?>)field("reorder")).isEmpty());
        for(String name:new String[]{"tx","rx","mediaTx","mediaRx"}) {
            byte[] value=(byte[])field(name);
            if(delivered>0 || value!=null) require(Arrays.equals(value,new byte[32]));
        }
    }
    public static void main(String[] args) throws Exception {
        byte[] request=hex("000100002112a442000102030405060708090a0b");
        byte[] reply=hex("010100142112a442000102030405060708090a0b802200014100000000200008000121135e12a443");
        require(Arrays.equals(Session.mapped(reply,request),hex("7f0000010001")));
        for(int i=0;i<reply.length;i++) require(Session.mapped(Arrays.copyOf(reply,i),request)==null);
        byte[] unsupported=reply.clone();
        unsupported[20]=0;
        SecurityChecks.reject(()->Session.mapped(unsupported,request));
        reply[8]^=1;
        require(Session.mapped(reply,request)==null);
        boolean[] roles=new boolean[2];
        for(int attempt=0; attempt<40 && !(roles[0]&&roles[1]);attempt++) {
            Interop test=new Interop();
            Process peer=new ProcessBuilder(args[0]).redirectError(ProcessBuilder.Redirect.INHERIT).start();
            Thread worker=new Thread(test.session);
            worker.start();
            try {
                String desktop=new BufferedReader(new InputStreamReader(peer.getInputStream())).readLine();
                String android=test.key.get(5,TimeUnit.SECONDS);
                byte[] a=Base64.getUrlDecoder().decode(android.substring(4));
                byte[] b=Base64.getUrlDecoder().decode(desktop.substring(4));
                int role=Arrays.compareUnsigned(a,b)<0?0:1;
                if(roles[role]) continue;
                peer.getOutputStream().write(utf(android+"\n"));
                peer.getOutputStream().flush();
                test.session.pair(desktop);
                test.done.get(18,TimeUnit.SECONDS);
                require(peer.waitFor(3,TimeUnit.SECONDS) && peer.exitValue()==0);
                roles[role]=true;
                System.out.println("Qt ↔ Android transport passed, role "+(role==0?"A":"B"));
            } finally {
                test.session.close();
                worker.join(2000);
                peer.destroyForcibly();
                require(!worker.isAlive());
                test.checkClosed();
            }
        }
        require(roles[0] && roles[1]);
    }
}

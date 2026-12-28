package org.carbonatite.chat;

import java.net.*;
import java.nio.ByteBuffer;
import java.nio.charset.StandardCharsets;
import java.security.GeneralSecurityException;
import java.security.MessageDigest;
import java.util.*;
import java.util.concurrent.ConcurrentLinkedQueue;
import org.bouncycastle.crypto.AsymmetricCipherKeyPair;
import org.bouncycastle.crypto.SecretWithEncapsulation;
import org.bouncycastle.pqc.crypto.mldsa.MLDSAPublicKeyParameters;
import org.bouncycastle.pqc.crypto.mlkem.*;
import static org.carbonatite.chat.Crypto.*;

// One thread owns the socket, key schedule and packet counters.
final class Session implements Runnable, AutoCloseable {
    interface Events {
        void address(String key);
        void connected();
        void text(String value);
        void media(Media value);
        void delivered();
        void notice(String value);
        void ended(String reason);
    }
    interface Task { void run() throws Exception; default void discard() {} }
    private enum State { DISCOVER, WAIT, HANDSHAKE, CONFIRM, CHAT }
    private static final int CHUNK=1024, WINDOW=32;
    private static final byte[] COOKIE=hex("2112a442");
    private final Events events;
    private final Inet4Address bind;
    private final Queue<Task> tasks=new ConcurrentLinkedQueue<>();
    private volatile boolean stopped;
    private State state=State.DISCOVER;
    private DatagramSocket socket;
    private InetSocketAddress target;
    private AsymmetricCipherKeyPair identity,kem;
    private byte[] mine,peer,pub,context,flight,tx,rx,mediaTx,mediaRx,stun;
    private final byte[][] pieces=new byte[12][];
    private boolean first;
    private int attempts;
    private long deadline,retry,ping,counter,lastPing,sentMedia,gotMedia;
    private final TreeMap<Long,Pending> pending=new TreeMap<>();
    private final TreeMap<Long,byte[]> reorder=new TreeMap<>();
    private long sendId=1,receiveId=1,lastProgress,rto=1000,smooth,deviation;
    private int window=4,growth,offset;
    private byte[] outgoing;
    private ByteBuffer incoming;
    private boolean file;
    private Media latest;
    private String failure="Connection failed. Start a new chat.";

    Session(Inet4Address local,Events listener) { bind=local; events=listener; }
    static long now() { return System.nanoTime()/1000000L; }
    private synchronized void enqueue(Task task) {
        if (stopped) task.discard(); else tasks.add(task);
    }
    void pair(String value) { enqueue(()->startPair(value.trim())); }
    void sendText(String text) { enqueue(()->queue(utf(text),false)); }
    void sendMedia(Media.Source src) {
        enqueue(new Task() {
            public void run() throws Exception {
                try { queue(src.encode(mediaTx,++sentMedia),true); }
                finally { discard(); }
            }
            public void discard() { src.close(); }
        });
    }
    @Override public synchronized void close() {
        stopped=true;
        Task t;
        while((t=tasks.poll())!=null) t.discard();
    }
    private void fail(String why) { failure=why; close(); }
    @Override public void run() {
        try {
            socket=new DatagramSocket(new InetSocketAddress(bind,0));
            socket.setReceiveBufferSize(256*1024);
            socket.setSoTimeout(12);
            identity=identity();
            pub=join(DSA,((MLDSAPublicKeyParameters)identity.getPublic()).getEncoded());
            if (bind==null) {
                failure="Cannot reach address discovery. Try Wi-Fi mode.";
                for (InetAddress ip:InetAddress.getAllByName("stun.cloudflare.com"))
                    if(ip instanceof Inet4Address) {target=new InetSocketAddress(ip,3478);break;}
                require(target!=null);
                stun=request();
            } else {
                publish(ByteBuffer.allocate(6).put(bind.getAddress()).putShort((short)socket.getLocalPort()).array());
            }
            byte[] buffer=new byte[1500];
            DatagramPacket d=new DatagramPacket(buffer,buffer.length);
            while(!stopped) {
                Task t=tasks.poll();
                if (t!=null) t.run();
                tick(now());
                if (stopped) break;
                d.setLength(buffer.length);
                try { socket.receive(d); } catch(SocketTimeoutException ignored) {continue;}
                if (target==null || !target.equals(d.getSocketAddress())) continue;
                byte[] b=Arrays.copyOf(buffer,d.getLength());
                if (state==State.DISCOVER || state==State.WAIT) {
                    byte[] ep=mapped(b,stun);
                    if(ep!=null && (mine==null || !Arrays.equals(ep,part(mine,0,6)))) publish(ep);
                } else if(state==State.HANDSHAKE) handshake(b);
                else if(b.length>=28 && b.length<=1100 && b[0]=='C' && b[1]=='B' && b[2]=='1')
                    process(b);
            }
        } catch (Exception e) {
            if(state==State.HANDSHAKE || state==State.CONFIRM)
                failure="Could not authenticate this peer. Check both keys.";
        } finally {
            close();
            if(state==State.CHAT) try {send(packet('X',EMPTY));} catch(Exception ignored) {}
            if(socket!=null) socket.close();
            if(latest!=null) latest.close();
            wipe(tx,rx,mediaTx,mediaRx,outgoing);
            if(incoming!=null) wipe(incoming.array());
            for(byte[] part:reorder.values()) wipe(part);
            reorder.clear(); pending.clear();
            identity=kem=null;
            events.ended(failure);
        }
    }
    private static byte[] request() { return join(hex("00010000"),COOKIE,random(12)); }
    static byte[] mapped(byte[] b,byte[] request) throws Exception {
        if(request==null || b.length<20 || !Arrays.equals(part(b,4,20),part(request,4,20))) return null;
        ByteBuffer buf=ByteBuffer.wrap(b);
        if(buf.getShort()!=0x101 || (buf.getShort()&65535)!=b.length-20) return null;
        byte[] result=null;
        boolean unsupported=false;
        for(int i=20;i<b.length;) {
            if(i+4>b.length) return null;
            int type=buf.getShort(i)&65535, size=buf.getShort(i+2)&65535;
            i+=4;
            int pad=(size+3)&~3;
            if(i+pad>b.length) return null;
            if(type<0x8000 && type!=32) unsupported=true;
            if(type==32 && size==8 && b[i+1]==1 && result==null) {
                result=new byte[6];
                for(int k=0;k<4;k++) result[k]=(byte)(b[i+4+k]^COOKIE[k]);
                for(int k=0;k<2;k++) result[k+4]=(byte)(b[i+2+k]^COOKIE[k]);
            }
            i+=pad;
        }
        require(!unsupported && result!=null);
        return result;
    }
    private void publish(byte[] address) throws Exception {
        mine=join(address,hash(pub)); state=State.WAIT; retry=now()+15000;
        events.address("CB1-"+Base64.getUrlEncoder().withoutPadding().encodeToString(mine));
    }
    private void startPair(String code) throws Exception {
        if(state!=State.WAIT) return;
        try {
            if(!code.matches("CB1-[A-Za-z0-9_-]{94}")) throw new IllegalArgumentException();
            byte[] address=Base64.getUrlDecoder().decode(code.substring(4));
            InetAddress ip=InetAddress.getByAddress(part(address,0,4));
            int port=ByteBuffer.wrap(address).getShort(4)&65535;
            if(address.length!=70 || Arrays.equals(part(address,6,70),part(mine,6,70)) ||
               ip.isMulticastAddress() || ip.isAnyLocalAddress() || (address[0]&255)>=224 ||
               ip.isLoopbackAddress()!=(bind!=null && bind.isLoopbackAddress()) || port==0)
                throw new IllegalArgumentException();
            peer=address;
            target=new InetSocketAddress(ip,port);
        } catch(IllegalArgumentException ex) {
            events.notice("Paste the other person’s complete CB1 key."); return;
        }
        int i=0;
        while(mine[i]==peer[i]) i++;
        first=(mine[i]&255)<(peer[i]&255);
        context=join(utf("CB1-"),first?mine:peer,first?peer:mine);
        state=State.HANDSHAKE; retry=0; deadline=now()+30000;
        if(first) {
            kem=kem();
            prepare(join(KEM,((MLKEMPublicKeyParameters)kem.getPublic()).getEncoded()));
        }
    }
    private void prepare(byte[] body) throws Exception {
        flight=join(ByteBuffer.allocate(2).putShort((short)pub.length).array(),pub,body,
                    sign(identity,join(context,body)));
        context=join(context,hash(flight)); retry=0;
    }
    private void handshake(byte[] b) throws Exception {
        if(b.length<4 || b.length>1027 || b[0]!='H') return;
        int idx=b[1]&255, count=b[2]&255;
        if(count>12 || idx>=count) return;
        pieces[idx]=part(b,3,b.length);
        for(int i=0;i<count;i++) if(pieces[i]==null) return;
        byte[] full=join(Arrays.copyOf(pieces,count));
        if(full.length<=4629) return;
        int n=ByteBuffer.wrap(full).getShort()&65535;
        require(n+4629<full.length);
        byte[] theirKey=part(full,2,n+2), body=part(full,n+2,full.length-4627);
        require(MessageDigest.isEqual(hash(theirKey),part(peer,6,70)));
        verify(theirKey,join(context,body),part(full,full.length-4627,full.length));
        context=join(context,hash(full));
        byte[] shared=null;
        try {
            if(first) {
                require(body.length==1568);
                shared=new MLKEMExtractor((MLKEMPrivateKeyParameters)kem.getPrivate()).extractSecret(body);
                flight=null;
            } else {
                SecretWithEncapsulation encapsulated=encapsulate(body);
                try { shared=encapsulated.getSecret(); prepare(encapsulated.getEncapsulation()); }
                finally { encapsulated.destroy(); }
            }
            String out=first?"A to B":"B to A",in=first?"B to A":"A to B";
            tx=derive(shared,context,"CB1 "+out); rx=derive(shared,context,"CB1 "+in);
            mediaTx=derive(shared,context,"CB1 media "+out);
            mediaRx=derive(shared,context,"CB1 media "+in);
        } finally { wipe(shared); identity=kem=null; }
        state=State.CONFIRM;
    }
    private void send(byte[] data) throws Exception {
        socket.send(new DatagramPacket(data,data.length,target));
    }
    private byte[] packet(char kind,byte[] payload) throws Exception {
        require(counter<(1L<<24));
        return seal(tx,join(utf("CB1"+kind),num(++counter)),payload);
    }
    private void tick(long t) throws Exception {
        if(state==State.DISCOVER) {
            if(t>=retry) {
                if(attempts>=7) {fail("Discovery timed out. Try Wi-Fi mode.");return;}
                send(stun); attempts++; retry=t+(attempts==7?8000:500L<<(attempts-1));
            }
            return;
        }
        if(state==State.WAIT) {
            if(bind==null && t>=retry) { stun=request();send(stun);retry=t+15000; }
            return;
        }
        if(t>=deadline) { fail("Peer unreachable. Exchange new keys and try again."); return; }
        if((state==State.HANDSHAKE || state==State.CONFIRM) && t>=retry) {
            retry=t+400;
            if(state==State.HANDSHAKE && !first) send(utf("P"));
            if(flight!=null) {
                int count=(flight.length+1023)/1024;
                for(int i=0;i<count;i++)
                    send(join(new byte[]{'H',(byte)i,(byte)count},
                         part(flight,i*CHUNK,Math.min(flight.length,(i+1)*CHUNK))));
            }
        }
        if(state==State.CONFIRM || state==State.CHAT) {
            if(t>=ping) { send(packet('R',EMPTY)); ping=t+(state==State.CHAT?3000:350); }
            if(outgoing!=null) {
                if(t-lastProgress>20000) fail("Delivery timed out.");
                else pump(t);
            }
        }
    }
    private static final class Pending {
        byte[] wire;
        long sent,retry;
        boolean repeated;
    }
    private void queue(byte[] bytes,boolean media) throws Exception {
        require(state==State.CHAT && outgoing==null && bytes.length>0 &&
                bytes.length<=(media?Media.MAX:16384));
        outgoing=ByteBuffer.allocate(5+bytes.length).putInt(bytes.length)
            .put((byte)(media?1:0)).put(bytes).array();
        wipe(bytes);
        offset=0;lastProgress=now();
    }
    private void pump(long t) throws Exception {
        if(!pending.isEmpty() && t>=pending.firstEntry().getValue().retry) {
            Pending p=pending.firstEntry().getValue();
            window=1; growth=0; rto=Math.min(60000,2*rto);
            p.repeated=true;p.retry=t+rto;send(p.wire);return;
        }
        while(offset<outgoing.length && pending.size()<window &&
                (pending.isEmpty() || sendId-pending.firstKey()<WINDOW)) {
            int size=Math.min(CHUNK,outgoing.length-offset);
            byte[] data=ByteBuffer.allocate(8+size).putLong(sendId).put(outgoing,offset,size).array();
            Pending p=new Pending();
            p.wire=packet('D',data); wipe(data);
            p.sent=t; p.retry=t+rto;
            pending.put(sendId++,p); offset+=size; send(p.wire);
        }
    }
    private void ack(long id) {
        Pending p=pending.remove(id);
        if(p==null) return;
        lastProgress=now();
        if(++growth>=window) {growth=0; window=Math.min(WINDOW,window+1);}
        if(!p.repeated) {
            long sample=Math.max(1,lastProgress-p.sent);
            deviation=smooth==0?sample/2:(3*deviation+Math.abs(smooth-sample))/4;
            smooth=smooth==0?sample:(7*smooth+sample)/8;
            rto=Math.max(1000,Math.min(60000,smooth+Math.max(15,4*deviation)));
        }
        if(pending.isEmpty() && offset>=outgoing.length) {
            wipe(outgoing);outgoing=null;events.delivered();
        }
    }
    private void process(byte[] b) throws Exception {
        byte[] data;
        try { data=open(rx,b,0,b.length); }
        catch(GeneralSecurityException badTag) {return;}
        try {
            if(b[3]=='X') {fail("The other person left.");return;}
            if(b[3]=='R') {
                long id=ByteBuffer.wrap(b).getLong(4);
                if(id<=lastPing) return;
                lastPing=id;deadline=now()+18000;
                if(state==State.CONFIRM) {
                    state=State.CHAT;flight=null;
                    failure="The connection was lost.";
                    send(packet('R',EMPTY));events.connected();
                }
                return;
            }
            if(state!=State.CHAT || data.length<8) return;
            long id=ByteBuffer.wrap(data).getLong();
            if(b[3]=='A') {ack(id);return;}
            if(b[3]!='D' || id<1 || id>=receiveId+WINDOW) return;
            send(packet('A',num(id)));
            if(id<receiveId || reorder.containsKey(id)) return;
            require(data.length>8 && data.length<=CHUNK+8);
            reorder.put(id,part(data,8,data.length));
            while(reorder.containsKey(receiveId)) {
                byte[] chunk=reorder.remove(receiveId++);
                try { consume(ByteBuffer.wrap(chunk)); } finally { wipe(chunk); }
            }
        } finally { wipe(data); }
    }
    private void consume(ByteBuffer src) throws Exception {
        if(incoming==null) {
            require(src.remaining()>=5);
            int length=src.getInt(), flag=src.get();
            file=flag==1;
            require((flag==0 || file) && length>0 && length<=(file?Media.MAX+13:16384));
            incoming=ByteBuffer.allocate(length);
        }
        require(incoming.remaining()>=src.remaining());
        incoming.put(src);
        if(incoming.hasRemaining()) return;
        byte[] msg=incoming.array(); incoming=null;
        if(file) {
            try {
                Media value=Media.accept(mediaRx,gotMedia,msg);
                gotMedia=value.id;
                if(latest!=null) latest.close();
                latest=value;events.media(value);
            } catch(GeneralSecurityException | IllegalArgumentException malformed) {
                events.notice("Unsupported or damaged media.");
            }
        } else {
            events.text(new String(msg,StandardCharsets.UTF_8));wipe(msg);
        }
    }
}

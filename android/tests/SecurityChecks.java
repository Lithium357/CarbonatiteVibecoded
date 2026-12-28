package org.carbonatite.chat;

import java.security.GeneralSecurityException;
import java.util.Arrays;
import static org.carbonatite.chat.Crypto.*;

// Same checks on the JVM and in a separate instrumentation package on ART.
public final class SecurityChecks {
    interface Check { void run() throws Exception; }
    static void reject(Check check) throws Exception {
        try { check.run(); }
        catch(GeneralSecurityException | IllegalArgumentException expected) {return;}
        throw new AssertionError("Expected rejection");
    }
    static void equal(byte[] a,byte[] b) {
        if(!Arrays.equals(a,b)) throw new AssertionError("Vector mismatch");
    }
    public static void main(String[] args) throws Exception {
        equal(hash(utf("abc")),hex("ddaf35a193617abacc417349ae20413112e6fa4e89a97ea20a9eeee64b55d39a"+
            "2192992a274fc1a836ba3c23a3feebbd454d4423643ce80e2a9ac94fa54ca49f"));
        byte[] zeros=new byte[32];
        equal(derive(zeros,utf("context"),"CB1 A to B"),
            hex("2bf513a672319e966b5fcbbb8f73312c1275b8b8af5787320e0082fbd2aef5ab"));
        byte[] wire=seal(zeros,new byte[12],new byte[16]);
        equal(wire,join(new byte[12],hex("cea7403d4d606b6e074ec5d3baf39d18d0d1c8a799996bf0265b98b5d48ab919")));
        equal(open(zeros,wire,0,wire.length),new byte[16]);
        for(int i=0;i<wire.length;i++) {
            wire[i]^=1;
            reject(()->open(zeros,wire,0,wire.length));
            wire[i]^=1;
        }
        byte[] root=random(32), pcm=new byte[Media.PCM*2];
        Arrays.fill(pcm,(byte)7);
        byte[] body;
        try(Media.Source source=new Media.Source(Media.AUDIO,10,EMPTY,pcm)) {
            body=source.encode(root,1);
        }
        equal(pcm,new byte[pcm.length]);
        reject(()->Media.accept(zeros,0,body));
        reject(()->Media.accept(root,1,body));
        reject(()->Media.accept(root,0,Arrays.copyOf(body,body.length-1)));
        for(int i:new int[]{0,23,24,25,26,27,31,32,48,60,139,140,152,body.length-1}) {
            body[i]^=1;
            reject(()->Media.accept(root,0,body));
            body[i]^=1;
        }
        try(Media m=Media.accept(root,0,body)) {
            require(m.begin() && !m.begin());
            byte[] frame=m.next(0);
            require(frame.length==Media.PCM && frame[0]==7);
            wipe(frame);
            require(m.next(200)==null && m.next(0)==null && !m.begin());
        }
        reject(()->new Media(Media.VIDEO,10,true,181,1));
        reject(()->new Media(Media.AUDIO,30,true,1801,1));
        reject(()->new Media(Media.IMAGE,0,false,2,1));
        Session closed=new Session(null,null);
        closed.close();
        Arrays.fill(pcm,(byte)5);
        closed.sendMedia(new Media.Source(Media.AUDIO,0,EMPTY,pcm));
        equal(pcm,new byte[pcm.length]);
        wipe(root);
        System.out.println("CB1_SECURITY_PASS");
    }
}

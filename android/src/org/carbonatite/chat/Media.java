package org.carbonatite.chat;

import java.nio.ByteBuffer;
import java.security.*;
import java.util.Arrays;
import static org.carbonatite.chat.Crypto.*;

// CB1-EPHEMERAL-01, shared with media.cpp. No received file is opened by a codec.
final class Media implements AutoCloseable {
    static final int IMAGE=1, VIDEO=2, AUDIO=3, MAX=32*1024*1024;
    static final int HEADER=48, BODY=140, PCM=4800;
    static final byte[] MAGIC=utf("CB1-EPHEMERAL-01");
    static final String LABEL="CB1 ephemeral media v1";
    final int kind, seconds, count, pixels, stride;
    final boolean sound;
    final long id;
    private byte[] key, wire;
    private int cursor;
    private boolean started;

    Media(int type, int ttl, boolean audio, int frames, long seq) {
        kind=type; seconds=ttl; sound=audio; count=frames; id=seq;
        pixels=type==IMAGE ? 1024*768*3 : type==VIDEO ? 320*180*3 : 0;
        stride=pixels+(sound ? PCM : 0);
        if (seq<=0 || (ttl!=0 && ttl!=10 && ttl!=30) || frames<1 ||
            !(type==IMAGE && !audio && frames==1 || type==VIDEO && frames<=180 ||
              type==AUDIO && audio && frames<=1800)) throw new IllegalArgumentException();
    }
    String name() { return kind==IMAGE ? "Photo" : kind==VIDEO ? "Video" : "Audio"; }
    String policy() { return seconds==0 ? "View once" : seconds+"s from opening"; }
    int duration() {
        int end=kind==IMAGE ? Integer.MAX_VALUE : count*100;
        return seconds==0 ? end : Math.min(end,seconds*1000);
    }
    private byte[] nonce(int i) { return ByteBuffer.allocate(12).putLong(id).putInt(i).array(); }
    private static byte[] manifest(byte[] data) throws GeneralSecurityException {
        MessageDigest md=MessageDigest.getInstance("SHA-512");
        md.update(data,BODY,data.length-BODY);
        return md.digest();
    }
    static final class Source implements AutoCloseable {
        final int type,ttl;
        final byte[] video,audio;
        Source(int kind,int seconds,byte[] pictures,byte[] samples) {
            type=kind; ttl=seconds; video=pictures; audio=samples;
        }
        @Override public void close() { wipe(video,audio); }
        byte[] encode(byte[] root,long seq) throws GeneralSecurityException {
            int count=type==IMAGE ? 1 : type==VIDEO ? video.length/(320*180*3) : audio.length/PCM;
            Media m=new Media(type,ttl,audio.length>0,count,seq);
            require(video.length==count*m.pixels && audio.length==count*(m.stride-m.pixels));
            byte[] header=ByteBuffer.allocate(HEADER).put(MAGIC).putLong(seq).put((byte)type)
                .put((byte)ttl).put((byte)(m.sound?1:0)).put((byte)0).putInt(count).put(random(16)).array();
            byte[] key=derive(root,header,LABEL), plain=new byte[m.stride];
            try {
                ByteBuffer buf=ByteBuffer.allocate(BODY+count*(m.stride+28));
                buf.put(header).position(BODY);
                for (int i=0;i<count;i++) {
                    System.arraycopy(video,i*m.pixels,plain,0,m.pixels);
                    if (m.sound) System.arraycopy(audio,i*PCM,plain,m.pixels,PCM);
                    buf.put(seal(key,m.nonce(i+1),plain));
                }
                buf.position(HEADER);
                buf.put(seal(key,m.nonce(0),manifest(buf.array())));
                return buf.array();
            } finally { wipe(key,plain); }
        }
    }
    static Media accept(byte[] root,long last,byte[] data) throws GeneralSecurityException {
        require(data.length>=BODY && data.length<=MAX && Arrays.equals(part(data,0,16),MAGIC));
        ByteBuffer buf=ByteBuffer.wrap(data);
        long id=buf.getLong(16);
        require(id>last && (data[26]==0 || data[26]==1) && data[27]==0);
        Media m=new Media(data[24],data[25],data[26]==1,buf.getInt(28),id);
        require(data.length==BODY+m.count*(m.stride+28));
        for(int i=0;i<=m.count;i++) {
            int pos=i==0 ? HEADER : BODY+(i-1)*(m.stride+28);
            require(buf.getLong(pos)==id && buf.getInt(pos+8)==i);
        }
        m.key=derive(root,part(data,0,HEADER),LABEL);
        try {
            require(MessageDigest.isEqual(open(m.key,data,HEADER,BODY-HEADER),manifest(data)));
            m.wire=data;
            return m;
        } finally { if (m.wire==null) m.close(); }
    }
    synchronized boolean begin() {
        if (started || key==null) return false;
        started=true;
        return true;
    }
    synchronized byte[] next(long elapsedMs) throws GeneralSecurityException {
        if (!started || key==null || elapsedMs<0 || elapsedMs>=duration() || cursor>=count) {
            close(); return null;
        }
        int n=stride+28;
        return open(key,wire,BODY+(cursor++)*n,n);
    }
    @Override public synchronized void close() { wipe(key); key=null; wire=null; }
}

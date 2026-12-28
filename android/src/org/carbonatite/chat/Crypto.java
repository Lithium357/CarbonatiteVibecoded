package org.carbonatite.chat;

import java.nio.ByteBuffer;
import java.nio.charset.StandardCharsets;
import java.security.*;
import java.util.Arrays;
import javax.crypto.*;
import javax.crypto.spec.*;
import org.bouncycastle.crypto.AsymmetricCipherKeyPair;
import org.bouncycastle.crypto.SecretWithEncapsulation;
import org.bouncycastle.crypto.params.ParametersWithRandom;
import org.bouncycastle.pqc.crypto.mldsa.*;
import org.bouncycastle.pqc.crypto.mlkem.*;

// No global JCA provider changes. Use the platform for AES/HMAC, BC for PQ operations.
final class Crypto {
    static final SecureRandom RNG = new SecureRandom();
    static final byte[] EMPTY = new byte[0];
    // Strict SubjectPublicKeyInfo headers for id-ml-dsa-87 and id-alg-ml-kem-1024.
    static final byte[] DSA = hex("30820a32300b060960864801650304031303820a2100");
    static final byte[] KEM = hex("30820632300b06096086480165030404030382062100");

    static byte[] hex(String s) {
        byte[] a = new byte[s.length()/2];
        for (int i=0; i<a.length; i++) a[i]=(byte)Integer.parseInt(s.substring(2*i,2*i+2),16);
        return a;
    }
    static byte[] utf(String s) { return s.getBytes(StandardCharsets.UTF_8); }
    static byte[] num(long n) { return ByteBuffer.allocate(8).putLong(n).array(); }
    static byte[] random(int n) { byte[] a=new byte[n]; RNG.nextBytes(a); return a; }
    static byte[] part(byte[] a,int start,int end) {
        if (end > a.length) throw new IllegalArgumentException();
        return Arrays.copyOfRange(a,start,end);
    }
    static byte[] join(byte[]... parts) {
        int n=0;
        for (byte[] a:parts) n+=a.length;
        ByteBuffer buf=ByteBuffer.allocate(n);
        for (byte[] a:parts) buf.put(a);
        return buf.array();
    }
    static void wipe(byte[]... arrays) {
        for (byte[] a:arrays) if (a!=null) Arrays.fill(a,(byte)0);
    }
    static void require(boolean condition) throws GeneralSecurityException {
        if (!condition) throw new GeneralSecurityException();
    }
    static byte[] hash(byte[] data) throws GeneralSecurityException {
        return MessageDigest.getInstance("SHA-512").digest(data);
    }
    static byte[] derive(byte[] secret,byte[] context,String label) throws GeneralSecurityException {
        Mac h=Mac.getInstance("HmacSHA512");
        h.init(new SecretKeySpec(hash(context),"HmacSHA512"));
        byte[] prk=h.doFinal(secret), block=null;
        try {
            h.init(new SecretKeySpec(prk,"HmacSHA512"));
            block=h.doFinal(join(utf(label),new byte[]{1}));
            return Arrays.copyOf(block,32);
        } finally { wipe(prk,block); }
    }
    static byte[] seal(byte[] key,byte[] iv,byte[] plain) throws GeneralSecurityException {
        require(iv.length==12);
        Cipher cipher=Cipher.getInstance("AES/GCM/NoPadding");
        cipher.init(Cipher.ENCRYPT_MODE,new SecretKeySpec(key,"AES"),new GCMParameterSpec(128,iv));
        return join(iv,cipher.doFinal(plain));
    }
    static byte[] open(byte[] key,byte[] wire,int off,int len) throws GeneralSecurityException {
        require(len>=28 && off>=0 && off<=wire.length-len);
        Cipher cipher=Cipher.getInstance("AES/GCM/NoPadding");
        cipher.init(Cipher.DECRYPT_MODE,new SecretKeySpec(key,"AES"),
                    new GCMParameterSpec(128,wire,off,12));
        return cipher.doFinal(wire,off+12,len-12);
    }
    static AsymmetricCipherKeyPair identity() {
        MLDSAKeyPairGenerator gen=new MLDSAKeyPairGenerator();
        gen.init(new MLDSAKeyGenerationParameters(RNG,MLDSAParameters.ml_dsa_87));
        return gen.generateKeyPair();
    }
    static AsymmetricCipherKeyPair kem() {
        MLKEMKeyPairGenerator gen=new MLKEMKeyPairGenerator();
        gen.init(new MLKEMKeyGenerationParameters(RNG,MLKEMParameters.ml_kem_1024));
        return gen.generateKeyPair();
    }
    static byte[] sign(AsymmetricCipherKeyPair pair,byte[] msg) throws Exception {
        MLDSASigner s=new MLDSASigner();
        s.init(true,new ParametersWithRandom(pair.getPrivate(),RNG));
        s.update(msg,0,msg.length);
        return s.generateSignature();
    }
    static void verify(byte[] pub,byte[] msg,byte[] signature) throws GeneralSecurityException {
        require(pub.length==DSA.length+2592 && Arrays.equals(part(pub,0,DSA.length),DSA));
        MLDSASigner s=new MLDSASigner();
        s.init(false,new MLDSAPublicKeyParameters(MLDSAParameters.ml_dsa_87,part(pub,DSA.length,pub.length)));
        s.update(msg,0,msg.length);
        require(s.verifySignature(signature));
    }
    static SecretWithEncapsulation encapsulate(byte[] pub) throws GeneralSecurityException {
        require(pub.length==KEM.length+1568 && Arrays.equals(part(pub,0,KEM.length),KEM));
        return new MLKEMGenerator(RNG).generateEncapsulated(
            new MLKEMPublicKeyParameters(MLKEMParameters.ml_kem_1024,part(pub,KEM.length,pub.length)));
    }
}

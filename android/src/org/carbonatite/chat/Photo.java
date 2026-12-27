package org.carbonatite.chat;

import android.content.ContentResolver;
import android.graphics.*;
import android.net.Uri;
import java.util.Arrays;

final class Photo {
    static Media.Source read(ContentResolver resolver,Uri uri,int ttl) throws Exception {
        if(!"content".equals(uri.getScheme())) throw new IllegalArgumentException();
        Bitmap image=ImageDecoder.decodeBitmap(ImageDecoder.createSource(resolver,uri),(decoder,info,source)->{
            int w=info.getSize().getWidth(),h=info.getSize().getHeight();
            if((long)w*h>64000000 || w>16384 || h>16384) throw new IllegalArgumentException();
            float scale=Math.min(1024f/w,768f/h);
            decoder.setAllocator(ImageDecoder.ALLOCATOR_SOFTWARE);
            decoder.setMutableRequired(true);
            decoder.setTargetSize(Math.max(1,Math.round(w*scale)),Math.max(1,Math.round(h*scale)));
        });
        int w=image.getWidth(),h=image.getHeight();
        int[] line=new int[w];
        byte[] rgb=new byte[1024*768*3];
        try {
            for(int y=0;y<h;y++) {
                image.getPixels(line,0,w,0,y,w,1);
                int pos=((y+(768-h)/2)*1024+(1024-w)/2)*3;
                for(int c:line) {
                    int a=Color.alpha(c);
                    rgb[pos++]=(byte)(Color.red(c)*a/255);
                    rgb[pos++]=(byte)(Color.green(c)*a/255);
                    rgb[pos++]=(byte)(Color.blue(c)*a/255);
                }
            }
            return new Media.Source(Media.IMAGE,ttl,rgb,Crypto.EMPTY);
        } finally {
            image.eraseColor(0); image.recycle(); Arrays.fill(line,0);
        }
    }
}

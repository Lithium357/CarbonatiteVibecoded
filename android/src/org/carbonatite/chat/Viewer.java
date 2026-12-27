package org.carbonatite.chat;

import android.app.*;
import android.graphics.*;
import android.media.*;
import android.os.*;
import android.view.*;
import android.widget.*;
import java.util.Arrays;

final class Viewer extends Dialog implements Runnable {
    final Media item;
    final Handler ui=new Handler(Looper.getMainLooper());
    final ImageView image;
    final TextView status;
    AudioTrack track;
    Bitmap bitmap;
    long opened;
    int index;

    Viewer(Chat chat,Media value) {
        super(chat,android.R.style.Theme_Material_NoActionBar_Fullscreen);
        item=value;
        getWindow().addFlags(WindowManager.LayoutParams.FLAG_SECURE|WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);
        LinearLayout page=chat.row(true,24);
        page.setBackgroundColor(Color.BLACK);
        status=chat.label(item.name(),18,Color.WHITE);
        page.addView(status);
        image=new ImageView(chat);
        page.addView(image,new LinearLayout.LayoutParams(-1,0,1));
        page.addView(chat.button("Close",v->dismiss()));
        setContentView(page);
    }
    @Override protected void onStart() {
        super.onStart();
        opened=SystemClock.elapsedRealtime();
        try {
            if(item.sound) {
                int mode=AudioFormat.CHANNEL_OUT_MONO, format=AudioFormat.ENCODING_PCM_16BIT;
                track=new AudioTrack(AudioManager.STREAM_MUSIC,24000,mode,format,
                    Math.max(Media.PCM*4,AudioTrack.getMinBufferSize(24000,mode,format)),AudioTrack.MODE_STREAM);
                track.play();
            }
            run();
        } catch(RuntimeException e) {ui.post(this::dismiss);}
    }
    @Override public void run() {
        long elapsed=SystemClock.elapsedRealtime()-opened;
        if(elapsed>=item.duration()) {dismiss();return;}
        if(item.seconds!=0) status.setText(item.name()+"  ·  "+((item.duration()-elapsed+999)/1000)+"s");
        if(index<item.count && elapsed>=100L*index) {
            byte[] bytes=null;
            try {
                bytes=item.next(elapsed);
                if(bytes==null || SystemClock.elapsedRealtime()-opened>=item.duration()) {
                    ui.post(this::dismiss);return;
                }
                if(item.pixels>0) render(bytes);
                if(track!=null && track.write(bytes,item.pixels,Media.PCM,AudioTrack.WRITE_NON_BLOCKING)!=Media.PCM)
                    throw new IllegalStateException();
                index++;
            } catch(Exception e) {ui.post(this::dismiss);return;}
            finally {Crypto.wipe(bytes);}
        }
        if(index<item.count || item.duration()!=Integer.MAX_VALUE)
            ui.postDelayed(this,Math.min(100,Math.max(1,Math.min(item.duration(),index<item.count?100L*index:Long.MAX_VALUE)
                -(SystemClock.elapsedRealtime()-opened))));
    }
    void render(byte[] rgb) {
        int w=item.kind==Media.IMAGE?1024:320,h=item.pixels/(w*3);
        if(bitmap==null) bitmap=Bitmap.createBitmap(w,h,Bitmap.Config.ARGB_8888);
        int[] row=new int[w];
        int pos=0;
        for(int y=0;y<h;y++) {
            for(int x=0;x<w;x++) row[x]=Color.rgb(rgb[pos++]&255,rgb[pos++]&255,rgb[pos++]&255);
            bitmap.setPixels(row,0,w,0,y,w,1);
        }
        Arrays.fill(row,0);
        image.setImageBitmap(bitmap);
    }
    @Override protected void onStop() {
        ui.removeCallbacksAndMessages(null);
        item.close();
        if(track!=null) {
            if(track.getPlayState()==AudioTrack.PLAYSTATE_PLAYING) {track.pause();track.flush();}
            track.release();track=null;
        }
        image.setImageDrawable(null);
        if(bitmap!=null) {bitmap.eraseColor(0);bitmap.recycle();bitmap=null;}
        super.onStop();
    }
}

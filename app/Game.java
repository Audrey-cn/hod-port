package dev.audrey.hod.native19;
import android.app.Activity;
import android.os.Bundle;
import android.view.*;
import android.content.res.AssetFileDescriptor;
import android.graphics.*;
import android.opengl.*;
import android.media.*;
import android.util.Log;
import java.io.*;
import java.util.concurrent.atomic.AtomicInteger;
import javax.microedition.khronos.egl.EGLConfig;
import javax.microedition.khronos.opengles.GL10;

public final class Game extends Activity implements GLSurfaceView.Renderer,Choreographer.FrameCallback {
    static {System.loadLibrary("hod19");}
    private native void open(android.content.res.AssetManager assets);
    private native int draw(int w,int h,long timestamp,int axes,boolean fresh,long stickState,long callback,int hz,boolean option);
    private native void submit(long stamp,int mask,int pressed);
    private native void close();
    private native void joinRoom(boolean host,String ip,String code,int players);
    private native void recoverRoom(boolean host,String ip,String code);
    private native void leaveRoom();
    public void reconnectRoom(boolean host,String ip,String code){
        if(!active||inRoom)return;
        inRoom=true;roomAddress=host?("重连恢复 · 房间码 "+code):"正在重连结算";
        clear();view.queueEvent(()->recoverRoom(host,ip,code));refreshRoom();
    }
    private GLSurfaceView view;
    private volatile int width,height;
    private volatile boolean active,waiting,resetTime;
    private volatile long frameNs,stickState,callbackNs;
    private boolean posted;
    private void requestFrame(){
        if(active&&!posted){posted=true;Choreographer.getInstance().postFrameCallback(this);}
    }
    private long deadline;
    private volatile int targetHz=60;
    private int mode60,mode90;
    private void selectRate(int rate){
        targetHz=rate;deadline=0;
        WindowManager.LayoutParams p=getWindow().getAttributes();
        p.preferredDisplayModeId=rate==90?mode90:mode60;
        p.preferredRefreshRate=rate;getWindow().setAttributes(p);
        Surface surface=view.getHolder().getSurface();
        if(android.os.Build.VERSION.SDK_INT>=30 && surface.isValid())surface.setFrameRate(rate,0);
    }
    private int pointer=-1,buttons,keymask,touch,stick,axis;
    private final AtomicInteger pending=new AtomicInteger();
    private volatile int input;
    private float sx,sy;
    private static final int JUMP=1,ATTACK=2,ZOOM=4,PAUSE=8,DASH=16,RESET=32,SKILL=2048,UNION=4096;
    private static final int LEFT=64,RIGHT=128,DOWN=256,UP=512,USE=1024;
    private static final String TAG="HoD19";
    // MediaPlayer delivers callbacks on its creation Looper. A synchronous
    // binder call during a loop must not stall input, vsync, or effects.
    private android.os.HandlerThread musicThread;
    private android.os.Handler soundtrack;
    private MediaPlayer music;
    private AudioAttributes musicAttr;
    private int musicIndex=-1;
    // Use the same chapter order and loop points as the local XACT import.
    private final int[] LOOP=new int[22];
    private final String[] tracks=new String[22];
    private void loadTracks(){
        for(int bank=0;bank<2;bank++){
            try(BufferedReader r=new BufferedReader(new InputStreamReader(
                    getAssets().open(bank==0?"music.json":"battle.json"),java.nio.charset.StandardCharsets.UTF_8))){
                StringBuilder src=new StringBuilder();String line;
                while((line=r.readLine())!=null)src.append(line);
                org.json.JSONArray cues=new org.json.JSONArray(src.toString());
                if(cues.length()!=11)throw new IOException("missing cues");
                for(int i=0;i<11;i++){
                    org.json.JSONObject row=cues.getJSONObject(i);
                    if(row.getInt("index")!=i)throw new IOException("invalid cue order");
                    tracks[bank*11+i]=row.getString("file");
                    LOOP[bank*11+i]=row.getInt("loop_ms");
                }
            }catch(IOException|org.json.JSONException e){throw new IllegalStateException(e);}
        }
    }
    public void selectTrack(int chapter){
        soundtrack.post(()->{
            if(musicIndex==chapter&&music!=null)return;
            if(music!=null)music.release();
            music=null;musicReady=playing=false;
            musicIndex=chapter;
            openMusic(musicAttr,chapter);
        });
    }
    private boolean playing;
    private void syncMusic(){
        if(!musicReady)return;
        boolean wanted=active&&!frozen;
        if(playing==wanted)return;
        if(wanted)music.start();else music.pause();
        playing=wanted;
    }
    private SoundPool pool;
    private android.os.HandlerThread audioThread;
    private android.os.Handler effects;
    private void playEffects(int bits){
        if(!active)return;
        long start=System.nanoTime();
        for(int i=0;i<sound.length;i++)
            if((bits&(1<<i))!=0&&sound[i]!=0)pool.play(sound[i],.75f,.75f,1,0,1f);
        long cost=System.nanoTime()-start;
        if(cost>8000000L)Log.i(TAG,"audio_us="+cost/1000);
    }
    private final int[] sound=new int[13];
    private boolean musicReady;
    private volatile boolean frozen,pausedMenu,bookMenu,hasNext;
    private void initSound(){
        AudioAttributes attr=new AudioAttributes.Builder().setUsage(AudioAttributes.USAGE_GAME)
            .setContentType(AudioAttributes.CONTENT_TYPE_MUSIC).build();
        audioThread=new android.os.HandlerThread("HoD-effects");
        audioThread.start();
        effects=new android.os.Handler(audioThread.getLooper());
        pool=new SoundPool.Builder().setAudioAttributes(attr).setMaxStreams(8).build();
        String[] names={"jump","attack","hit","hurt","candle","jump2","land","backstep","pause","resume","heart","revive","fusion"};
        for(int i=0;i<names.length;i++)try(AssetFileDescriptor fd=getAssets().openFd(names[i]+".wav")){
            sound[i]=pool.load(fd,1);
        }catch(IOException ignored){}
        loadTracks();
        musicThread=new android.os.HandlerThread("HoD-music");
        musicThread.start();soundtrack=new android.os.Handler(musicThread.getLooper());
        musicAttr=attr;
    }
    private void openMusic(AudioAttributes attr,int chapter){
        try(AssetFileDescriptor fd=getAssets().openFd(tracks[chapter])){
            music=new MediaPlayer();music.setAudioAttributes(attr);
            music.setDataSource(fd.getFileDescriptor(),fd.getStartOffset(),fd.getLength());
            music.setVolume(.40f,.40f);
            music.setOnPreparedListener(p->{if(p==music){musicReady=true;syncMusic();Log.i(TAG,"track="+chapter+" loop_ms="+LOOP[chapter]);}});
            music.setOnCompletionListener(p->{
                if(p!=music)return;
                long before=System.nanoTime();
                playing=false;p.seekTo(LOOP[chapter]);syncMusic();
                Log.i(TAG,"loop_us="+(System.nanoTime()-before)/1000);
            });
            music.setOnErrorListener((p,what,extra)->{
                if(p!=music)return true;
                musicReady=playing=false;
                Log.w(TAG,"music error "+what+" / "+extra);
                return true;
            });
            music.prepareAsync();
        }catch(IOException e){Log.w(TAG,"music unavailable "+chapter);}
    }
    private void audio(int bits){
        boolean wait=(bits&65536)!=0; pausedMenu=(bits&262144)!=0;bookMenu=(bits&524288)!=0;
        if(frozen!=wait){
            frozen=wait;
            runOnUiThread(()->{
                view.setKeepScreenOn(!frozen);
                if(!frozen)requestFrame();
                soundtrack.post(this::syncMusic);
            });
        }
        if((bits&8191)!=0)effects.post(()->playEffects(bits));
    }
    @Override public void onCreate(Bundle saved){
        super.onCreate(saved);

        WindowManager.LayoutParams p=getWindow().getAttributes();
        p.layoutInDisplayCutoutMode=WindowManager.LayoutParams.LAYOUT_IN_DISPLAY_CUTOUT_MODE_SHORT_EDGES;
        Display display=getWindowManager().getDefaultDisplay();
        Display.Mode current=display.getMode();
        for(Display.Mode mode:display.getSupportedModes()){
            if(mode.getPhysicalWidth()!=current.getPhysicalWidth()||mode.getPhysicalHeight()!=current.getPhysicalHeight())continue;
            if(Math.abs(mode.getRefreshRate()-60)<.6)mode60=mode.getModeId();
            if(Math.abs(mode.getRefreshRate()-90)<.6)mode90=mode.getModeId();
        }
        p.preferredDisplayModeId=mode60;p.preferredRefreshRate=60;getWindow().setAttributes(p);
        view=new GLSurfaceView(this);view.setKeepScreenOn(true);view.setEGLContextClientVersion(3);
        view.setEGLConfigChooser(8,8,8,0,0,0);view.setPreserveEGLContextOnPause(true);
        initSound();view.setRenderer(this);view.setRenderMode(GLSurfaceView.RENDERMODE_WHEN_DIRTY);setContentView(view);initRoomBanner();
    }
    @Override public void onWindowFocusChanged(boolean focus){
        super.onWindowFocusChanged(focus);
        if(focus)getWindow().getDecorView().setSystemUiVisibility(5894);
        else clear();
    }
    @Override public void onResume(){
        super.onResume();resetTime=true;frameNs=0;deadline=0;active=true;view.onResume();
        soundtrack.post(this::syncMusic);
        requestFrame();
    }
    @Override public void onPause(){
        active=false;posted=false;Choreographer.getInstance().removeFrameCallback(this);
        exitRoom();if(roomDialog!=null)roomDialog.dismiss();
        view.onPause();effects.removeCallbacksAndMessages(null);clear();soundtrack.post(this::syncMusic);super.onPause();
    }
    @Override public void onDestroy(){
        close();
        soundtrack.post(()->{
            musicReady=playing=false;
            if(music!=null){music.release();music=null;}
        });
        musicThread.quitSafely();
        effects.post(()->pool.release());audioThread.quitSafely();super.onDestroy();
    }
    @Override public void doFrame(long t){
        posted=false;
        if(!active || (frozen&&!resetTime&&!waiting&&pending.get()==0))return;
        if(deadline==0||t-deadline>50000000)deadline=t;
        if(t+1700000>=deadline){
            deadline+=1000000000L/targetHz;
            callbackNs=System.nanoTime();frameNs=t;
            if(!frozen||resetTime||pending.get()!=0||waiting)view.requestRender();
        }
        requestFrame();
    }
    @Override public void onSurfaceCreated(GL10 unused,EGLConfig cfg){open(getAssets());resetTime=true;}
    @Override public void onSurfaceChanged(GL10 gl,int w,int h){
        width=w;height=h;resetTime=true;
        if(android.os.Build.VERSION.SDK_INT>=30)view.getHolder().getSurface().setFrameRate(targetHz,0);
    }
    @Override public void onDrawFrame(GL10 gl){
        long time=frameNs;
        if(width==0||height==0||time<=0)return;
        boolean reset=resetTime;resetTime=false;
        pending.getAndSet(0);
        int bits=draw(width,height,time,input,reset,stickState,callbackNs,targetHz,mode90!=0);
        hasNext=(bits&1048576)!=0;waiting=(bits&131072)!=0; audio(bits);
        if(waiting&&frozen)view.post(this::requestFrame);
    }
    // Straight PNGs become premultiplied once here. Native rendering uses ONE,
    // ONE_MINUS_SRC_ALPHA for both the user-provided artwork and controls.
    public int[] upload(String name) throws IOException{
        Bitmap b;
        if(name.equals("controls"))b=controls();
        else if(name.equals("words"))b=words();
        else if(name.equals("partywords"))b=partyWords();
        else try(InputStream stream=getAssets().open(name+".png")){b=BitmapFactory.decodeStream(stream);}
        if(b==null)throw new IOException(name);
        int[] id=new int[3]; GLES30.glGenTextures(1,id,0);
        id[1]=b.getWidth();id[2]=b.getHeight();
        GLES30.glBindTexture(3553,id[0]);GLUtils.texImage2D(3553,0,b,0);b.recycle();
        if(GLES30.glGetError()!=0)throw new IOException("texture "+name);
        return id;
    }
    // A single GL thread commits exactly once per completed attempt. The
    // hardware validation run has its own namespace and cannot set a PB.
    private String variant="";
    public String settlementPath(){return new java.io.File(getFilesDir(),"hod-settlement.ledger").getAbsolutePath();}
    private void recoverySlot(String id){
        variant=id.equals("0")?"":id;
        networkSlot(true);
    }
    private void recoveryNotice(boolean ok){
        view.post(()->android.widget.Toast.makeText(this,ok?"本机结算已确认，奖励不会重复领取":"本机奖励尚未保存，请重试恢复",android.widget.Toast.LENGTH_LONG).show());
    }
    private String roomSuffix="";
    public void networkSlot(boolean on){roomSuffix=on?"_lan24":"";}
    private int selectedChapter;
    private void chooseSlot(int index,int hero,int weapon,int armor,int skill,boolean classic){
        selectedChapter=index;
        variant=classic?"":"_p22_"+index+"_"+hero+"_"+weapon+"_"+armor+"_"+skill;
    }
    private android.content.SharedPreferences slot(boolean test, boolean hard) {
        String name;
        if (test) {
            name = hard ? "qa21_hard" : "qa21";
        } else {
            name = hard ? "ch01_hard" : "ch01";
        }
        return getSharedPreferences(name+variant+roomSuffix, MODE_PRIVATE);
    }

    private int completed(boolean test, boolean hard){
        return historyMask(test,hard,roomSuffix);
    }
    private int networkHistory(boolean test,boolean hard){
        return historyMask(test,hard,"_lan24");
    }
    private int historyMask(boolean test,boolean hard,String suffix){
        java.util.Map<String,?> saved=getSharedPreferences(
            (test?"qa23_campaign":"campaign")+(hard?"_hard":"")+suffix,MODE_PRIVATE).getAll();
        int bits=0;
        for(int chapter=0;chapter<11;++chapter)
            if(Integer.valueOf(1).equals(saved.get("clear_"+chapter)))bits|=1<<chapter;
        return bits;
    }
    public int readBest(boolean test, boolean hard) {
        try {
            android.content.SharedPreferences sp = slot(test, hard);
            Object value = sp.getAll().get("best");
            if (value instanceof Integer) {
                int best = (Integer) value;
                if (best >= 0 && best <= 108000) {
                    return best;
                }
            }
        } catch (RuntimeException e) {
            Log.i(TAG, "readBest failed: " + e.getClass().getSimpleName());
        }
        return 0;
    }

    public String readPouch(boolean test, boolean hard) {
        try {
            android.content.SharedPreferences sp = slot(test, hard);
            if(!sp.contains("pouch"))return "P21/";
            Object value = sp.getAll().get("pouch");
            if (!(value instanceof String)) {
                return "";
            }
            String pouch = (String) value;
            if (pouch.length() > 8192) {
                return "";
            }
            if (!pouch.matches("(?:P21/[0-9,=]*)?")) {
                return "";
            }
            return pouch;
        } catch (RuntimeException e) {
            Log.i(TAG, "readPouch failed: " + e.getClass().getSimpleName());
            return "";
        }
    }

    private static boolean appliedKey(String history,String key){
        if(history==null||history.isEmpty()||key==null||key.isEmpty())return false;
        for(String item:history.split("\\|")){
            if(item.equals(key))return true;
            // RC2 stored session/digest/ticks/stage. Only a full four-field
            // key is eligible for migration, and only at a field boundary.
            if(item.matches("[0-9]+/[0-9]+/[0-9]+/[0-9]+")&&key.startsWith(item+"/"))return true;
        }
        return false;
    }
    private static String appendAppliedKey(String history,String key){
        // Keep IDs as long as the corresponding native journals are recoverable.
        return history.isEmpty()?key:history+"|"+key;
    }
    private static int appliedStage(String item){
        if(item==null||item.isEmpty())return -1;
        String[] parts=item.split("/");
        if(parts.length<4)return -1;
        for(int i=0;i<4;i++)if(!parts[i].matches("[0-9]+"))return -1;
        try{
            int stage=Integer.parseInt(parts[3]);
            return stage>=0&&stage<=10?stage:-1;
        }catch(NumberFormatException e){return -1;}
    }
    private boolean repairClearFlags(String applied,boolean test,boolean hard){
        if(applied==null||applied.isEmpty())return true;
        android.content.SharedPreferences record=getSharedPreferences(
            (test?"qa23_campaign":"campaign")+(hard?"_hard":"")+roomSuffix,MODE_PRIVATE);
        java.util.Map<String,?> all=record.getAll();
        android.content.SharedPreferences.Editor editor=null;
        for(String item:applied.split("\\|")){
            int stage=appliedStage(item);
            if(stage<0||Integer.valueOf(1).equals(all.get("clear_"+stage)))continue;
            if(editor==null)editor=record.edit();
            editor.putInt("clear_"+stage,1);
        }
        if(editor==null)return true;
        if(!editor.commit())return false;
        for(String item:applied.split("\\|")){
            int stage=appliedStage(item);
            if(stage>=0&&!Integer.valueOf(1).equals(record.getAll().get("clear_"+stage)))return false;
        }
        return true;
    }
    private int recordAt(int chapter,int ticks,int kills,int opened,int mask,boolean test,boolean hard,String key,String pouch){
        if(ticks<1||ticks>108000)throw new IllegalArgumentException("invalid ticks: "+ticks);
        if(kills<0)throw new IllegalArgumentException("invalid kills: "+kills);
        if(opened<0||opened>32)throw new IllegalArgumentException("invalid opened: "+opened);
        if(chapter<0||chapter>10)return -1;
        try{
            android.content.SharedPreferences sp=slot(test,hard);
            java.util.Map<String,?> prefs=sp.getAll();
            boolean knownKey=key!=null&&!key.isEmpty();
            String applied="";
            Object stored=prefs.get("settlement_keys");
            if(stored instanceof String)applied=(String)stored;
            Object legacy=prefs.get("settlement_key");
            if(applied.isEmpty()&&legacy instanceof String)applied=(String)legacy;
            if(knownKey&&!repairClearFlags(applied,test,hard))return -1;
            if(knownKey&&appliedKey(applied,key)){
                // Already applied in a previous attempt/game; never merge the
                // pouch again, only ensure the chapter clear flag is visible.
                android.content.SharedPreferences record=getSharedPreferences(
                    (test?"qa23_campaign":"campaign")+(hard?"_hard":"")+roomSuffix,MODE_PRIVATE);
                if(!Integer.valueOf(1).equals(record.getAll().get("clear_"+chapter))){
                    android.content.SharedPreferences.Editor history=record.edit();
                    history.putInt("clear_"+chapter,1);
                    if(!history.commit())return -1;
                    if(!Integer.valueOf(1).equals(record.getAll().get("clear_"+chapter)))return -1;
                }
                return Math.max(1,readBest(test,hard));
            }
            int oldBest=readBest(test,hard);
            int best=oldBest==0?ticks:Math.min(oldBest,ticks);
            android.content.SharedPreferences.Editor editor=sp.edit();
            editor.putInt("best",best);editor.putInt("last",ticks);
            editor.putInt("kills",kills);editor.putInt("chests",opened);editor.putInt("loot",mask);
            if(pouch!=null)editor.putString("pouch",pouch);
            if(knownKey){
                // Keep every applied completion key, not only the latest, so
                // consecutive games and old-ledger retries stay idempotent.
                editor.putString("settlement_keys",appendAppliedKey(applied,key));
                editor.putString("settlement_key",key);
            }
            if(!editor.commit())return -1;
            if(pouch!=null&&!pouch.equals(sp.getAll().get("pouch")))return -1;
            android.content.SharedPreferences record=getSharedPreferences(
                (test?"qa23_campaign":"campaign")+(hard?"_hard":"")+roomSuffix,MODE_PRIVATE);
            android.content.SharedPreferences.Editor history=record.edit();
            history.putInt("clear_"+chapter,1);
            if(!history.commit())return -1;
            if(!Integer.valueOf(1).equals(record.getAll().get("clear_"+chapter)))return -1;
            return best;
        }catch(RuntimeException e){
            Log.i(TAG,"recordAt failed: "+e.getClass().getSimpleName());
            return -1;
        }
    }
    public int recordClear(int ticks, int kills, int opened, int mask, boolean test, boolean hard, String pouch) {
        return recordAt(selectedChapter,ticks,kills,opened,mask,test,hard,null,pouch);
    }
    public int recordClearKey(int ticks, int kills, int opened, int mask, boolean test, boolean hard, String key, String pouch) {
        return recordAt(selectedChapter,ticks,kills,opened,mask,test,hard,key,pouch);
    }
    // R4 reconnect recovery: keyed completion marker makes crash retries
    // idempotent; chapter comes from the persisted journal, not selectedChapter.
    public int recordRecovered(int stage,int ticks,int kills,int opened,int mask,boolean test,boolean hard,String key,String pouch) {
        return recordAt(stage,ticks,kills,opened,mask,test,hard,key,pouch);
    }
    static int pageTap(float x, float y) {
        if (Float.isNaN(x) || Float.isNaN(y) || Float.isInfinite(x) || Float.isInfinite(y)) {
            return 0;
        }
        // 3项tab: x = 480 + i*320, 宽320; y 220..310
        if (y >= 220f && y < 310f) {
            if (x >= 480f && x < 800f) return 1 << 12;
            if (x >= 800f && x < 1120f) return 1 << 13;
            if (x >= 1120f && x < 1440f) return 1 << 14;
        }
        // 4行: x 480..1440, y = 332 + i*94, 高90
        if (x >= 480f && x < 1440f) {
            if (y >= 332f && y < 422f) return 1 << 15;
            if (y >= 426f && y < 516f) return 1 << 16;
            if (y >= 520f && y < 610f) return 1 << 17;
            if (y >= 614f && y < 704f) return 1 << 18;
        }
        // 底部按钮 y 804..892
        if (y >= 804f && y < 892f) {
            if (x >= 480f && x < 700f) return 1 << 19;
            if (x >= 720f && x < 940f) return 1 << 20;
            if (x >= 980f && x < 1200f) return 1;
            if (x >= 1220f && x < 1440f) return 1024;
        }
        return 0;
    }
    private Bitmap words(){
        String[] labels={"第 一 章   ·   通 关","本次用时","最快纪录","击破","宝箱","再战一次",
            "B   开启宝箱","B   操作机关","B   穿过镜面","按住 B 吸附，再按 A 弹射","B   开箱通关",
            "G E R G O T H","前往金色宝箱","挑战失败","时间耗尽","按 A 或 START 重新开始",
            "道具袋","关卡记录","最佳成绩","还没有收集道具","生命","魔力","数量","恢复生命","仅可收藏","使用","返回",
            "尚无通关纪录","已恢复","当前无法使用","上一页","下一页","普通布阵","困难布阵","编号","通关后保存道具",
            "B   查阅魔法书","重试时切换布阵","当局布阵","成绩未保存","道具记录只读",
            "章节与角色","更换后点重新开始","继续游戏","重新开始","装备试用","60 FPS","90 FPS","章节","角色","武器","防具","技能","攻击","消耗 MP","扩展篇",
            "第一章","第二章","第三章","第四章","第五章","第六章","第七章","第八章","第九章","第十章","第十一章",
            "苍真","阿鲁卡多","乔纳森","夏诺雅","夏洛特","斧兵","尤利乌斯","洋子","里希特","玛莉亚","西蒙","月风魔",
            "查看扩展章节与角色  ›","‹  返回基础章节与角色","局域网联机 · 2–6 人  ›","击败首领后按 B 开启金箱","点击装备切换  ·  Y 释放技能","恢复魔力",
            "第一章   ·   通关","第二章   ·   通关","第三章   ·   通关","第四章   ·   通关","第五章   ·   通关",
            "第六章   ·   通关","第七章   ·   通关","第八章   ·   通关","第九章   ·   通关","第十章   ·   通关","第十一章   ·   通关",
            "盖尔格斯","傀儡之王","魔王梅纳斯","布劳纳","死神","德古拉","阿斯塔特","雷基恩","贝鲁塞布","德古拉","龙骨鬼",
            "下一章","金箱奖励","未获得额外道具","返回菜单","骷髅形态  ·  X 投骨"};
        Bitmap b=Bitmap.createBitmap(512,labels.length*72,Bitmap.Config.ARGB_8888);
        Canvas c=new Canvas(b);Paint p=new Paint(Paint.ANTI_ALIAS_FLAG);
        p.setTextAlign(Paint.Align.CENTER);
        for(int i=0;i<labels.length;i++){
            p.setTextSize(i==0||(i>=85&&i<96)?51:i==11?28:33);
            p.setTypeface(Typeface.create("serif",i==0||i==11?Typeface.BOLD:Typeface.NORMAL));
            p.setColor((i==0||i==11||i==12||i==10)?0xffffd589:0xfffff4de);
            c.drawText(labels[i],256,i*72+36-(p.ascent()+p.descent())/2,p);
        }
        return b;
    }
    private Bitmap partyWords() throws IOException{
        String[] labels={"RT","生命之水","↑ + RT   发起合体","RT   响应合体","等待队友响应","B   使用生命之水","双方各需 60 MP",
                         "","","","","","","","",""};
        try(BufferedReader r=new BufferedReader(new InputStreamReader(getAssets().open("dual.txt"),java.nio.charset.StandardCharsets.UTF_8))){
            for(int i=7;i<labels.length;++i)if((labels[i]=r.readLine())==null)throw new IOException("missing UNON label");
        }
        Bitmap b=Bitmap.createBitmap(420,labels.length*64,Bitmap.Config.ARGB_8888);
        Canvas c=new Canvas(b);Paint p=new Paint(Paint.ANTI_ALIAS_FLAG);
        p.setTextAlign(Paint.Align.CENTER);p.setTypeface(Typeface.create("sans-serif-medium",Typeface.NORMAL));
        for(int i=0;i<labels.length;++i){
            p.setTextSize(i==0?44:34);p.setColor(i<2||i>=7?0xffffd589:0xfffcf9e8);
            c.drawText(labels[i],210,i*64+32-(p.ascent()+p.descent())/2,p);
        }
        return b;
    }
    // Accessed only on the GL thread. The full source-name table and bitmap
    // survive EGL surface recreation. Native texture IDs are context-local.
    private android.util.SparseArray<String> gearNames;
    private Bitmap gearLabels;
    private static final String[] SLOT_NAMES={"武器","防具","技能"};
    private void updateGear(int weapon,int armor,int skill) throws IOException {
        if(gearNames==null){
            android.util.SparseArray<String> names=new android.util.SparseArray<>(616);
            try(BufferedReader reader=new BufferedReader(new InputStreamReader(
                    getAssets().open("names.tsv"),java.nio.charset.StandardCharsets.UTF_8))){
                String row;
                while((row=reader.readLine())!=null){
                    int split=row.indexOf('\t');
                    if(split<1||split==row.length()-1)throw new IOException("invalid item row");
                    names.append(Integer.parseInt(row.substring(0,split)),row.substring(split+1));
                }
            }
            gearNames=names;
        }
        if(gearLabels==null)gearLabels=Bitmap.createBitmap(1200,90,Bitmap.Config.ARGB_8888);
        gearLabels.eraseColor(Color.TRANSPARENT);
        Canvas c=new Canvas(gearLabels);
        Paint p=new Paint(Paint.ANTI_ALIAS_FLAG);
        p.setTextAlign(Paint.Align.CENTER);
        p.setStrokeCap(Paint.Cap.ROUND);
        p.setStrokeWidth(4f);
        boolean prize=armor==-3&&skill==-3;
        int[] keys={weapon,armor,skill};
        for(int i=0;i<3;i++){
            int key=keys[i];
            float cx=200+i*400;
            if(prize){
                String name=gearNames.get(weapon);
                p.setTextSize(36f);p.setColor(0xffffdb8b);
                c.drawText(name!=null?name:"道具 "+weapon,cx,57,p);
                break;
            }
            p.setTextSize(22f);
            p.setColor(0xffe4bb78);
            c.drawText(SLOT_NAMES[i]+(key<0?"":"   ·   "+key),cx,32,p);
            if(key>=0){
                for(int dir=-1;dir<=1;dir+=2){
                    float tip=cx+dir*174;
                    c.drawLine(tip,45,tip-dir*10,34,p);
                    c.drawLine(tip,45,tip-dir*10,56,p);
                }
            }
            String value=key<0?"无":gearNames.get(key,"—");
            p.setTextSize(32f);
            float width=p.measureText(value);
            if(width>298f)p.setTextSize(32f*298f/width);
            p.setColor(key<0?0xffb8abb5:0xfffff4de);
            c.drawText(value,cx,56f-(p.ascent()+p.descent())*.5f,p);
        }
        // Renderer has already bound the 1200 x 90 RGBA8 storage.
        GLUtils.texSubImage2D(GLES30.GL_TEXTURE_2D,0,0,0,gearLabels);
    }
    private Bitmap controls(){
        Bitmap b=Bitmap.createBitmap(1024,512,Bitmap.Config.ARGB_8888);
        Canvas c=new Canvas(b);Paint p=new Paint(Paint.ANTI_ALIAS_FLAG);
        p.setTextAlign(Paint.Align.CENTER);p.setColor(0xffffffff);c.drawRect(0,0,4,4,p);
        String[] labels={"A","X","R3","B","START","Y","RT","↻"};
        for(int i=0;i<labels.length;i++){
            if(i>=4&&i!=5&&i!=6)continue;
            int x=(i%4)*192,y=(i/4)*192;
            p.setStyle(Paint.Style.FILL);p.setColor(0x42e4e4e4);c.drawCircle(x+96,y+96,86,p);
            p.setStyle(Paint.Style.STROKE);p.setStrokeWidth(5f);p.setColor(0x8ce5e4df);c.drawCircle(x+96,y+96,86,p);
            p.setStyle(Paint.Style.FILL);p.setTextSize(i==4?42f:54f);p.setColor(0xcfefefef);
            c.drawText(labels[i],x+96,y+96-(p.ascent()+p.descent())/2,p);
        }
        p.setTypeface(Typeface.create("serif",Typeface.BOLD));p.setColor(0xfffcf9e8);p.setTextSize(42);
        for(int i=0;i<11;i++)c.drawText(i<10?""+i:":",24+i*48,432,p);
        p.setTextSize(34);
        c.drawText("PAUSED",170,494,p); c.drawText("RETRY",440,494,p);
        p.setTypeface(Typeface.DEFAULT);p.setTextSize(52);
        for(int i=0;i<2;i++){
            int y=i==0?3:108,h=i==0?94:106;
            p.setStyle(Paint.Style.FILL);p.setColor(0x42e4e4e4);
            c.drawRoundRect(772,y,1018,y+h,h/2f,h/2f,p);
            p.setStyle(Paint.Style.STROKE);p.setColor(0x8ce5e4df);
            c.drawRoundRect(772,y,1018,y+h,h/2f,h/2f,p);
            p.setStyle(Paint.Style.FILL);p.setColor(0xcfefefef);
            c.drawText(i==0?"START":"RB",895,y+h/2f-(p.ascent()+p.descent())/2,p);
        }
        p.setColor(0xfff8e8c9);p.setTextSize(38);
        
        p.setColor(0x42e4e4e4);c.drawCircle(880,390,106,p);
        p.setStyle(Paint.Style.STROKE);p.setColor(0x9aeae8df);c.drawCircle(880,390,106,p);
        return b;
    }
    private void publish(){
        int v=keymask|touch|axis|stick;int press=v&~buttons;
        if(v!=buttons)submit(System.nanoTime(),v,press);
        buttons=v;input=v;
        if(press!=0){pending.getAndUpdate(x->x|press);requestFrame();}
    }
    private void clear(){pointer=-1;stickState=0;keymask=touch=stick=axis=0;publish();pending.set(0);submit(0,0,0);}
    static boolean near(float x,float y,float a,float b,float r){
        return (x-a)*(x-a)+(y-b)*(y-b)<=r*r;
    }
    // Dialog and banner belong to the Activity. The game and TCP worker are
    // owned by the GL thread, including cancellation during lifecycle changes.
    private boolean inRoom;
    private String roomAddress="";
    private android.widget.TextView roomBanner;
    private android.app.AlertDialog roomDialog;
    private final Runnable hideRoomBanner=()->roomBanner.setVisibility(View.GONE);
    private int dp(int n){return Math.round(n*getResources().getDisplayMetrics().density);}
    private void initRoomBanner(){
        roomBanner=new android.widget.TextView(this);
        roomBanner.setTextSize(15);roomBanner.setTextColor(0xffffe6ae);
        roomBanner.setPadding(dp(14),dp(6),dp(14),dp(6));
        roomBanner.setBackgroundColor(0xe00e1220);
        roomBanner.setGravity(Gravity.CENTER);roomBanner.setVisibility(View.GONE);
        android.widget.FrameLayout.LayoutParams layout=new android.widget.FrameLayout.LayoutParams(
            ViewGroup.LayoutParams.WRAP_CONTENT,ViewGroup.LayoutParams.WRAP_CONTENT,Gravity.TOP|Gravity.CENTER_HORIZONTAL);
        layout.topMargin=dp(5);addContentView(roomBanner,layout);
    }
    private static String wifiAddress(){
        try{
            java.util.Enumeration<java.net.NetworkInterface> all=java.net.NetworkInterface.getNetworkInterfaces();
            String fallback="";
            while(all!=null&&all.hasMoreElements()){
                java.net.NetworkInterface network=all.nextElement();
                String n=network.getName();
                if(!(n.startsWith("wlan")||n.startsWith("wifi")||n.startsWith("ap")||n.startsWith("swlan")))continue;
                java.util.Enumeration<java.net.InetAddress> addresses=network.getInetAddresses();
                while(addresses.hasMoreElements()){
                    java.net.InetAddress a=addresses.nextElement();
                    if(a instanceof java.net.Inet4Address&&(a.isSiteLocalAddress()||a.isLinkLocalAddress())){
                        if(n.equals("wlan0"))return a.getHostAddress();
                        if(fallback.isEmpty())fallback=a.getHostAddress();
                    }
                }
            }
            return fallback;
        }catch(java.net.SocketException|SecurityException ignored){return "";}
    }
    private void refreshRoom(){
        resetTime=true;deadline=0;requestFrame();
        if(active)view.requestRender();
    }
    private void exitRoom(){
        if(!inRoom)return;
        inRoom=false;roomAddress="";
        roomBanner.removeCallbacks(hideRoomBanner);hideRoomBanner.run();
        clear();view.queueEvent(this::leaveRoom);refreshRoom();
    }
    @Override public void onBackPressed(){
        if(inRoom)exitRoom();else super.onBackPressed();
    }
    // Called only on changes from lan24::State. A terminal failure can be
    // followed immediately by Idle, so display its explanation separately.
    public void roomStatus(int state,String reason,int members,int capacity){
        view.post(()->{
            if(!active||!inRoom)return;
            String text;
            switch(state){
                case 1:text="等待队友  "+members+"/"+capacity+"  ·  "+roomAddress+"  ·  返回退出";break;
                case 2:text="正在连接局域网  ·  返回退出";break;
                case 3:text="正在核对房间码和角色";break;
                case 4:text="正在载入房主选择的章节";break;
                case 5:text="等待队友载入";break;
                case 6:text=capacity+" 人联机  ·  ↑ + RT 合体  ·  B 复活  ·  暂停键退出";break;
                case 7:text="全员已确认通关";break;
                case 11:text=roomAddress+" · 返回退出";break;
                case 8:text="本次挑战结束";break;
                default:
                    if(state==9||state==10){
                        String message=reason==null||reason.isEmpty()?(state==9?"队友已离开房间":"联机失败"):reason;
                        android.widget.Toast.makeText(this,message,android.widget.Toast.LENGTH_LONG).show();
                    }
                    inRoom=false;roomAddress="";
                    roomBanner.removeCallbacks(hideRoomBanner);hideRoomBanner.run();
                    clear();refreshRoom();return;
            }
            roomBanner.removeCallbacks(hideRoomBanner);
            roomBanner.setText(text);roomBanner.setVisibility(View.VISIBLE);
            if(state>=6&&state!=11)roomBanner.postDelayed(hideRoomBanner,1800);
            if(state==6)roomAddress="";
            requestFrame();
        });
    }
    private void openRoom(){
        if(!active||inRoom||roomDialog!=null)return;
        clear();
        final String local=wifiAddress();
        final String address=local.isEmpty()?"请在 Wi-Fi 设置查看本机 IP":local;
        final String generated=String.format(java.util.Locale.ROOT,"%06d",new java.security.SecureRandom().nextInt(1000000));
        android.widget.LinearLayout panel=new android.widget.LinearLayout(this);
        panel.setOrientation(android.widget.LinearLayout.VERTICAL);panel.setPadding(dp(22),0,dp(22),dp(6));
        android.widget.RadioGroup mode=new android.widget.RadioGroup(this);
        mode.setOrientation(android.widget.RadioGroup.HORIZONTAL);
        android.widget.RadioButton host=new android.widget.RadioButton(this),join=new android.widget.RadioButton(this);
        host.setId(View.generateViewId());join.setId(View.generateViewId());
        host.setText("创建房间");join.setText("加入房间");host.setChecked(true);
        mode.addView(host);mode.addView(join);panel.addView(mode);
        android.widget.Spinner seats=new android.widget.Spinner(this);
        seats.setAdapter(new android.widget.ArrayAdapter<String>(this,android.R.layout.simple_spinner_dropdown_item,
            new String[]{"2 人房间","3 人房间","4 人房间","5 人房间","6 人房间"}));
        panel.addView(seats);
        android.widget.CheckBox recovery=new android.widget.CheckBox(this);
        recovery.setText("恢复未领取的结算");
        panel.addView(recovery);
        android.widget.TextView hint=new android.widget.TextView(this);
        hint.setTextSize(15);hint.setPadding(0,dp(5),0,dp(4));panel.addView(hint);
        android.widget.EditText ip=new android.widget.EditText(this);
        ip.setHint("房主的局域网 IPv4 地址");ip.setSingleLine();
        ip.setKeyListener(android.text.method.DigitsKeyListener.getInstance("0123456789."));
        ip.setFilters(new android.text.InputFilter[]{new android.text.InputFilter.LengthFilter(15)});
        ip.setImeOptions(android.view.inputmethod.EditorInfo.IME_ACTION_NEXT|android.view.inputmethod.EditorInfo.IME_FLAG_NO_EXTRACT_UI);
        panel.addView(ip);
        android.widget.EditText code=new android.widget.EditText(this);
        code.setSingleLine();code.setHint("六位房间码");code.setInputType(android.text.InputType.TYPE_CLASS_NUMBER);
        code.setFilters(new android.text.InputFilter[]{new android.text.InputFilter.LengthFilter(6)});
        code.setImeOptions(android.view.inputmethod.EditorInfo.IME_ACTION_DONE|android.view.inputmethod.EditorInfo.IME_FLAG_NO_EXTRACT_UI);
        code.setSelectAllOnFocus(true);panel.addView(code);
        android.widget.ScrollView scroll=new android.widget.ScrollView(this);scroll.addView(panel);
        android.app.AlertDialog dialog=new android.app.AlertDialog.Builder(this)
            .setTitle("局域网联机 · 2–6 人").setView(scroll)
            .setPositiveButton("创建",null).setNegativeButton("取消",null)
            .setNeutralButton("兼容入口 · 原版客户端",(d,w)->openOriginal()).create();
        roomDialog=dialog;
        dialog.setOnDismissListener(d->{roomDialog=null;});
        dialog.show();
        android.widget.Button start=dialog.getButton(android.app.AlertDialog.BUTTON_POSITIVE);
        Runnable choose=()->{
            boolean hosting=host.isChecked();
            hint.setText(hosting?"本机  "+address+"\n使用当前章节、难度和装备。请把 IP 和房间码告诉同一 Wi-Fi 的队友。"
                                :"使用当前装备加入。章节和难度由房主选择。");
            if(recovery.isChecked())hint.setText(hosting?"本机  "+address+"，把新房间码告诉上局队友，等待 60 秒。":"使用原房主的 IP 和新房间码，仅补领已确认的结算。");
            seats.setVisibility(hosting&&!recovery.isChecked()?View.VISIBLE:View.GONE);
            ip.setVisibility(hosting?View.GONE:View.VISIBLE);
            code.setText(hosting?generated:"");code.setError(null);ip.setError(null);
            start.setText(recovery.isChecked()?"恢复":hosting?"创建":"加入");
            if(!hosting)ip.requestFocus();
        };
        recovery.setOnCheckedChangeListener((button,checked)->choose.run());
        mode.setOnCheckedChangeListener((group,id)->choose.run());choose.run();
        start.setOnClickListener(v->{
            if(!active||inRoom)return;
            boolean hosting=host.isChecked();
            String target=hosting?"":ip.getText().toString().trim();
            String digits=code.getText().toString();
            if(!hosting&&!target.matches("[0-9]{1,3}(\\.[0-9]{1,3}){3}")){
                ip.setError("请输入房主的 IPv4 地址");ip.requestFocus();return;
            }
            if(!digits.matches("[0-9]{6}")){code.setError("请输入六位数字");code.requestFocus();return;}
            if(recovery.isChecked()){
                dialog.dismiss();reconnectRoom(hosting,target,digits);return;
            }
            int players=hosting?2+seats.getSelectedItemPosition():2;
            inRoom=true;roomAddress=hosting?address+"  ·  房间码 "+digits:"";
            dialog.dismiss();clear();
            view.queueEvent(()->joinRoom(hosting,target,digits,players));refreshRoom();
        });
    }
    private void openOriginal(){
        android.content.Intent original=getPackageManager().getLaunchIntentForPackage("net.dojutsu.harmony");
        if(original!=null)try{startActivity(original);return;}
        catch(android.content.ActivityNotFoundException|SecurityException ignored){}
        android.widget.Toast.makeText(this,"未找到可启动的原版客户端",android.widget.Toast.LENGTH_SHORT).show();
    }
    static int campaignTap(float x, float y) {
        if (!Float.isFinite(x) || !Float.isFinite(y)) return 0;
        if (x < 0f || y < 0f) return 0;
    
        if(y>=916&&y<970&&x>=350&&x<908)return -1;
        if(y>=475&&y<550&&x>=1170&&x<1580)return 1<<27;
        if (y >= 262f && y < 342f) {
            int i = (int) ((x - 330f) / 210f);
            if (x >= 330f && i >= 0 && i < 6) {
                float left = 330f + i * 210f;
                if (x >= left && x < left + 200f) return 1 << (12 + i);
            }
            return 0;
        }
    
        if (y >= 364f && y < 444f) {
            int i = (int) ((x - 330f) / 210f);
            if (x >= 330f && i >= 0 && i < 6) {
                float left = 330f + i * 210f;
                if (x >= left && x < left + 200f) return 1 << (18 + i);
            }
            return 0;
        }
    
        if (y >= 475f && y < 550f) {
            int i = (int) ((x - 330f) / 210f);
            if (x >= 330f && i >= 0 && i < 4) {
                float left = 330f + i * 210f;
                if (x >= left && x < left + 200f) {
                    if (i == 0) return 64;
                    if (i == 1) return 128;
                    if (i == 2) return -60;
                    return -90;
                }
            }
            return 0;
        }
    
        if (y >= 592f && y < 682f) {
            int i = (int) ((x - 330f) / 420f);
            if (x >= 330f && i >= 0 && i < 3) {
                float left = 330f + i * 420f;
                if (x >= left && x < left + 400f) return 1 << ((x-left < 400f/3f ? 28 : 24) + i);
            }
            return 0;
        }
    
        if (y >= 805f && y < 909f) {
            if (x >= 425f && x < 915f) return 8;
            if (x >= 1005f && x < 1495f) return 32;
            return 0;
        }
    
        return 0;
    }
    @Override public boolean onTouchEvent(MotionEvent ev){
        int act=ev.getActionMasked(),idx=ev.getActionIndex();
        if(act==MotionEvent.ACTION_CANCEL){clear();return true;}
        touch=stick=0;long pose=0;
        float scale=Math.min(view.getWidth()/2400f,view.getHeight()/1080f);
        float ox=(view.getWidth()-2400*scale)*.5f,oy=(view.getHeight()-1080*scale)*.5f;
        for(int i=0;i<ev.getPointerCount();i++){
            int id=ev.getPointerId(i);
            if(i==idx&&(act==MotionEvent.ACTION_UP||act==MotionEvent.ACTION_POINTER_UP)){
                if(id==pointer)pointer=-1;continue;
            }
            float x=(ev.getX(i)-ox)/scale,y=(ev.getY(i)-oy)/scale;
            if(frozen&&!bookMenu&&!pausedMenu){
                float k=Math.min(view.getWidth()/1920f,view.getHeight()/1080f);
                float px=(ev.getX(i)-view.getWidth()/2f)/k+960,py=(ev.getY(i)-view.getHeight()/2f)/k+540;
                if(py>=782&&py<882&&px>=645&&px<=1275){
                    touch|=px>=985&&hasNext?SKILL:RESET;
                    continue;
                }
            }
            if(bookMenu||pausedMenu){
                float k=Math.min(view.getWidth()/1920f,view.getHeight()/1080f);
                float px=(ev.getX(i)-view.getWidth()/2f)/k+960,py=(ev.getY(i)-view.getHeight()/2f)/k+540;
                if(bookMenu){
                    if(id==pointer)pointer=-1;
                    if(act==MotionEvent.ACTION_DOWN && i==idx)touch|=pageTap(px,py);
                    continue;
                }
                if(id==pointer)pointer=-1;
                if(act==MotionEvent.ACTION_DOWN&&i==idx){
                    int code=campaignTap(px,py);
                    if(code==-1){openRoom();return true;}
                    if(code<0){
                        if(mode90!=0){selectRate(-code);pending.set(2048);requestFrame();}
                        return true;
                    }
                    touch|=near(x,y,1330,85,120)?PAUSE:code;
                }
                continue;
            }
            if((act==MotionEvent.ACTION_DOWN||act==MotionEvent.ACTION_POINTER_DOWN)&&i==idx&&x<1100&&y>300&&pointer<0){
                pointer=id;sx=x;sy=y;
            }
            if(id==pointer){
                pose=((long)Math.max(0,sx)<<48)|((long)Math.max(0,sy)<<32)
                    |((long)(1024+Math.max(-512,Math.min(512,x-sx)))<<16)
                    |(long)(1024+Math.max(-512,Math.min(512,y-sy)));
                if(x-sx>36)stick|=RIGHT;if(x-sx< -36)stick|=LEFT;
                if(y-sy>50)stick|=DOWN;if(y-sy< -50)stick|=UP;
            }else if(near(x,y,2116,932,100))touch|=JUMP;
            else if(near(x,y,1980,799,98))touch|=ATTACK;
            else if(inRoom&&near(x,y,2230,385,72))touch|=UNION;
            else if(near(x,y,2252,540,90))touch|=SKILL;
            else if(near(x,y,2252,799,98))touch|=USE;
            else if(near(x,y,1967,540,91))touch|=ZOOM;
            else if(near(x,y,2228,237,130))touch|=DASH;
            else if(near(x,y,1330,85,120))touch|=PAUSE;
            else if(frozen&&!pausedMenu&&!hasNext&&near(x,y,1200,636,140))touch|=RESET;
        }
        stickState=pose;publish();return true;
    }
    @Override public boolean dispatchKeyEvent(KeyEvent e){
        int k;
        switch(e.getKeyCode()){
            case KeyEvent.KEYCODE_DPAD_LEFT:k=LEFT;break;
            case KeyEvent.KEYCODE_DPAD_RIGHT:k=RIGHT;break;
            case KeyEvent.KEYCODE_DPAD_UP:k=UP;break;
            case KeyEvent.KEYCODE_BUTTON_B:case KeyEvent.KEYCODE_B:k=USE;break;
            case KeyEvent.KEYCODE_DPAD_DOWN:k=DOWN;break;
            case KeyEvent.KEYCODE_BUTTON_A:case KeyEvent.KEYCODE_SPACE:k=JUMP;break;
            case KeyEvent.KEYCODE_BUTTON_X:case KeyEvent.KEYCODE_X:k=ATTACK;break;
            case KeyEvent.KEYCODE_BUTTON_R1:k=DASH;break;
            case KeyEvent.KEYCODE_BUTTON_R2:case KeyEvent.KEYCODE_R:
                if(!inRoom)return super.dispatchKeyEvent(e);
                k=UNION;break;
            case KeyEvent.KEYCODE_BUTTON_THUMBR:k=ZOOM;break;
            case KeyEvent.KEYCODE_BUTTON_Y:case KeyEvent.KEYCODE_Y:k=frozen&&!hasNext?RESET:SKILL;break;
            case KeyEvent.KEYCODE_BUTTON_START:case KeyEvent.KEYCODE_ENTER:k=PAUSE;break;
            default:return super.dispatchKeyEvent(e);
        }
        if(e.getAction()==KeyEvent.ACTION_DOWN)keymask|=k;else keymask&=~k;
        publish();return true;
    }
    @Override public boolean onGenericMotionEvent(MotionEvent e){
        if((e.getSource()&InputDevice.SOURCE_JOYSTICK)==InputDevice.SOURCE_JOYSTICK){
            float x=e.getAxisValue(MotionEvent.AXIS_X)+e.getAxisValue(MotionEvent.AXIS_HAT_X);
            float y=e.getAxisValue(MotionEvent.AXIS_Y)+e.getAxisValue(MotionEvent.AXIS_HAT_Y);
            axis=(x<-.25?LEFT:x>.25?RIGHT:0)|(y>.35?DOWN:y<-.35?UP:0);
            if(inRoom&&Math.max(e.getAxisValue(MotionEvent.AXIS_RTRIGGER),e.getAxisValue(MotionEvent.AXIS_GAS))>.5f)axis|=UNION;
            publish();return true;
        }
        return super.onGenericMotionEvent(e);
    }
}

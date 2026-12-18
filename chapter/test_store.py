"""Host integration of production slot methods and hit regions with a fake store."""
from pathlib import Path
from tempfile import TemporaryDirectory
import subprocess, re
source=(Path(__file__).resolve().parents[1]/'app/Game.java').read_text()
methods=source[source.index('    private String variant='):source.index('    private Bitmap words()')]
methods=methods[:methods.index('    public String settlementPath')] + methods[methods.index('    private void recoverySlot'):methods.index('    private void recoveryNotice')] + methods[methods.index('    private String roomSuffix'):]
mock='''
import java.util.*;
class android {
  static class content {
    static class SharedPreferences {
      Map<String,Object> data=new HashMap<>();
      boolean contains(String k){return data.containsKey(k);}
      Map<String,Object> getAll(){return data;}
      int commits;
      Editor edit(){return new Editor();}
      class Editor {
        Map<String,Object> pending=new HashMap<>();
        void putInt(String key,int value){pending.put(key,value);}
        void putString(String key,String value){pending.put(key,value);}
        boolean commit(){apply();return true;}
        void apply(){data.putAll(pending);++commits;}
      }
    }
  }
}
class Verify {
    static class Log {static void i(String a,String b){}}
    static final int MODE_PRIVATE=0;
    static final String TAG="";
    HashMap<String,android.content.SharedPreferences> db=new HashMap<>();
    android.content.SharedPreferences getSharedPreferences(String name,int mode){
        return db.computeIfAbsent(name,n->new android.content.SharedPreferences());
    }
'''
tests='''
    void test(){
        android.content.SharedPreferences old=slot(false,false);
        old.data.put("best",10099);
        assert readBest(false,false)==10099;
        assert readPouch(false,false).equals("P21/");
        for(boolean qa:new boolean[]{true,false})for(boolean hard:new boolean[]{true,false}){
            android.content.SharedPreferences s=slot(qa,hard);
            assert s.commits==0;
            assert readPouch(qa,hard).equals("P21/");
            assert recordClear(10100,5,1,42,qa,hard,"P21/851976=2")==((qa||hard)?10100:10099);
            assert readPouch(qa,hard).equals("P21/851976=2");
            assert recordClear(10086,7,2,83,qa,hard,"P21/851976=1")==10086;
            assert s.commits==2 && s.data.get("loot").equals(83);
            s.data.put("pouch",42);
            assert readPouch(qa,hard).equals("");
            recordClear(10100,5,1,42,qa,hard,null);
            assert s.data.get("pouch").equals(42);
            try{recordClear(0,0,0,0,qa,hard,null);throw new AssertionError();}catch(IllegalArgumentException expected){}
            assert s.commits==3;
        }
        assert db.size()==8;
        String full="FULL_CATALOG";
        assert full.length()>512&&full.length()<8192;
        for(int stage=0;stage<11;++stage)for(int hero=0;hero<12;++hero){
            chooseSlot(stage,hero,51,551,1551,false);
            for(boolean qa:new boolean[]{true,false})for(boolean hard:new boolean[]{true,false}){
                assert readBest(qa,hard)==0;
                assert readPouch(qa,hard).equals("P21/");
                assert recordClear(1080,4,26,0x3ffffff,qa,hard,full)==1080;
                assert readPouch(qa,hard).equals(full);
            }
        }
        assert db.size()==8+11*12*4;
        for(String key:new String[]{"qa23_campaign_hard","qa23_campaign","campaign_hard","campaign"})
            for(int chapter=0;chapter<11;++chapter)assert db.get(key).data.get("clear_"+chapter).equals(1);
        for(int k=0;k<3;k++){
            chooseSlot(10,11,k==0?52:51,k==1?552:551,k==2?1552:1551,false);
            assert readPouch(false,false).equals("P21/");
            assert readBest(false,false)==0;
        }
        assert db.size()==8+11*12*4+3;
        chooseSlot(0,0,51,551,1551,true);
        assert slot(false,false)==old && readBest(false,false)==10086;
        networkSlot(true);
        assert slot(false,false)!=old && readBest(false,false)==0 && completed(false,false)==0;
        assert recordClear(4200,3,1,1,false,false,"P21/851976=2")==4200;
        assert completed(false,false)==1 && completed(false,true)==0 && completed(true,false)==0;
        assert readPouch(false,false).equals("P21/851976=2");
        networkSlot(false);
        assert slot(false,false)==old && readBest(false,false)==10086 && completed(false,false)==2047;
        assert networkHistory(false,false)==1 && networkHistory(false,true)==0;
        System.out.println("Native LAN loot, chapter mask and best isolated PASS");
        old.data.put("pouch","P21/"+"1".repeat(8192));
        assert readPouch(false,false).equals("");
        assert pageTap(480,220)==4096&&pageTap(799.9f,220)==4096&&pageTap(800,220)==8192;
        assert pageTap(1440,250)==0&&pageTap(1250,422)==0;
        assert pageTap(Float.NaN,510)==0&&pageTap(1320,848)==1024&&pageTap(1020,875)==1;
        for(int i=0;i<4;i++)assert pageTap(650,340+i*94)==(1<<(15+i));
        System.out.println("legacy PB, full catalog, 535 distinct slots and 4 isolated chapter histories, invalid save protection, touch targets PASS");
    }
    public static void main(String[] args){new Verify().test();}
}
'''
catalog=(Path(__file__).resolve().parents[1]/'private/catalog.inc').read_text()
full='P21/'+','.join(str(int(s,16))+'=99' for s in re.findall(r'\{0x([a-f0-9]+),',catalog))
tests=tests.replace('FULL_CATALOG',full)
with TemporaryDirectory() as d:
    (Path(d)/'Verify.java').write_text(mock+methods+tests)
    subprocess.run(['javac','Verify.java'],cwd=d,check=True)
    subprocess.run(['java','-ea','Verify'],cwd=d,check=True)

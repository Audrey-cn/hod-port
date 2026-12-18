"""Run original Java stub plus independent LAN/solo persistence permutations."""
from pathlib import Path
import runpy,subprocess,tempfile
source=runpy.run_path(str(Path(__file__).resolve().parents[1]/'chapter/test_store.py'))
tests='''
    void trial(){
        for(int i=0;i<11;++i)for(boolean qa:new boolean[]{false,true})for(boolean hard:new boolean[]{false,true}){
            chooseSlot(i,0,51,551,1551,i==0);
            networkSlot(false);
            android.content.SharedPreferences solo=slot(qa,hard);
            assert readBest(qa,hard)==0&&completed(qa,hard)==0;
            networkSlot(true);
            assert slot(qa,hard)!=solo && readBest(qa,hard)==0;
            assert recordClear(2024,1,1,1,qa,hard,"P21/851976=2")==2024;
            assert completed(qa,hard)==(2<<i)-1;
            networkSlot(false);
            assert slot(qa,hard)==solo&&readBest(qa,hard)==0&&completed(qa,hard)==0;
            assert readPouch(qa,hard).equals("P21/");
            networkSlot(true);
            assert readBest(qa,hard)==2024&&readPouch(qa,hard).equals("P21/851976=2");
        }
        chooseSlot(7,2,51,551,1551,false);
        networkSlot(false);
        android.content.SharedPreferences solo=slot(false,false);
        recoverySlot("_p22_3_1_51_551_1551");
        android.content.SharedPreferences target=slot(false,false);
        assert recordRecovered(3,2691,0,1,1,false,false,"session-a","P21/196651=1")==2691;
        assert recordRecovered(3,2691,0,1,1,false,false,"session-a","P21/196651=2")==2691;
        assert target.commits==1&&readPouch(false,false).equals("P21/196651=1");
        chooseSlot(3,1,51,551,1551,false);
        assert slot(false,false)==target;
        target.data.remove("settlement_keys");
        target.data.put("settlement_key","11/22/2691/3");
        assert recordRecovered(3,2691,0,1,1,false,false,"11/22/2691/3/0/2/3/7/8","P21/196651=2")==2691;
        assert target.commits==1 : "RC2 reward delivered twice";
        android.content.SharedPreferences hist=getSharedPreferences("campaign_lan24",MODE_PRIVATE);
        hist.data.remove("clear_3");
        assert !hist.data.containsKey("clear_3");
        for(int n=0;n<66;n++){
            assert recordRecovered(3,2691,0,1,1,false,false,"session-"+n,"P21/196651="+(n+2))==2691;
        }
        assert recordRecovered(3,2691,0,1,1,false,false,"session-0","P21/196651=68")==2691;
        assert Integer.valueOf(1).equals(hist.data.get("clear_3"));
        assert target.commits==67&&readPouch(false,false).equals("P21/196651=67");
        System.out.println("PASS RC2 migration and 66 intervening sessions");
        networkSlot(false);
        assert readPouch(false,false).equals("P21/")&&solo.data.isEmpty();
        System.out.println("PASS reconnect original loadout, duplicate reward and solo isolation");
        System.out.println("PASS LAN/solo isolated history, PB and pouch for 44 stage/difficulty/QA combinations");
    }
    public static void main(String[] args){new Verify().trial();}
}
'''
with tempfile.TemporaryDirectory() as tmp:
    Path(tmp,'Verify.java').write_text(source['mock']+source['methods']+tests)
    subprocess.run(['javac','Verify.java'],cwd=tmp,check=True)
    subprocess.run(['java','-ea','Verify'],cwd=tmp,check=True)

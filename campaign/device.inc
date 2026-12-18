#include "../private/campaign.inc"
// Runs once in an isolated QA build, never as part of the hand build.
void checkRoutes(JNIEnv* j,jobject self){
    auto startTime=nowNs();
    auto cls=j->GetObjectClass(self);
    auto commit=j->GetMethodID(cls,"recordClear","(IIIIZZLjava/lang/String;)I");
    auto saved=j->GetMethodID(cls,"readPouch","(ZZ)Ljava/lang/String;");
    auto complete=j->GetMethodID(cls,"completed","(ZZ)I");
    try{
        for(int i=1;i<=10;++i){
            auto g=journey::standard(i);
            std::string key=world22::worlds[i].key;
            Play p(read(assets,key+"_set.dat"),read(assets,key+"_hit.hit2"),false,i,g.hero);
            check24::insist(p.gear.restore(g.hero,g.weapon,g.armor,g.skill),"invalid test gear");
            p.preview=p.gear;
            if(i==3){
                auto set=read(assets,key+"_set.dat"),hit=read(assets,key+"_hit.hit2");
                for(int group=0;group<3;++group)LOG("all26 %s",all26::replay(group,set,hit).c_str());
            }
            if(i==5){
                Coop group(p);
                auto six=replay25::play(group);
                LOG("party26 %s",six.c_str());
            }
            auto report=check24::run(p,check24::parse(routes24[i]));
            roomSlot(j,self,false,i,p.gear);
            auto str=p.pouch.encode();
            auto items=j->NewStringUTF(str.c_str());
            int best=j->CallIntMethod(self,commit,p.ticks,p.score,p.props.opened,jint(p.bag.mask()),JNI_TRUE,JNI_FALSE,items);
            j->DeleteLocalRef(items);
            auto after=(jstring)j->CallObjectMethod(self,saved,JNI_TRUE,JNI_FALSE);
            auto encoded=j->GetStringUTFChars(after,nullptr);
            bool same=encoded&&str==encoded;
            if(encoded)j->ReleaseStringUTFChars(after,encoded);
            j->DeleteLocalRef(after);
            auto history=j->CallIntMethod(self,complete,JNI_TRUE,JNI_FALSE);
            check24::insist(same&&best>0&&best<=p.ticks&&(history&(1<<i)),"QA storage");
            LOG("check26 %s",report.c_str());
        }
        LOG("check26 PASS replay=10 saved=10 elapsed_ms=%lld",(long long)((nowNs()-startTime)/1000000));
    }catch(const std::exception& e){LOG("check26 FAIL %s",e.what());}
    j->DeleteLocalRef(cls);
}

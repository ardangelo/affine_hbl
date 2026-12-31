// Enumerate the public selector in sheet order. The review packer compares
// the result with the indexed masters, independently of the map dictionary.
void illustrationsTests() {
    // Compare the common pellet bounds with nine independent room traces.
    // Cover the jamb seam, a grazing headshot, a counter and partner priority.
    namespace e=turns::elbow;
    for (int y:{-440,33,96}) for (int z:{4060,4524,4584}) for (int aim=-300;aim<=300;aim+=10) {
        const e::Contact from{1292,y,z};
        e::Contact bodies[4]={{},{1516,-768,4076},{2668,-1020,3244},{4844,-768,4780}};
        if (aim==40) bodies[0]=bodies[3];
        e::Fan fan;
        if (!fan.prepare(from,{from.x+4096,y+80,z+4*aim},4*Spread::radius)) continue;
        Spread scatter(317);
        for (int j=0;j<9;++j) {
            const auto offset=scatter.pellet(j,9);
            const e::Contact to{from.x+16384,y+(20+offset.y)*16,z+(aim+offset.x)*16};
            e::Contact a,b;
            const int full=e::trace(from,to,a,bodies,4);
            const int reduced=fan.trace(from,to,b,bodies);
            assert((full<0 && reduced<0) || (full==reduced && a.x==b.x && a.y==b.y && a.z==b.z));
        }
    }
    auto out=std::fopen("build/shop/decoded.bin","wb");
    assert(out);
    unsigned decoded=0;
    for (bool kane:{false,true}) {
        unsigned count=0;
        SpritePlan plan{};
        plan.fullBody=true;
        plan.playingKane=kane;
        auto decode=[&](unsigned base,runner64::Sight* ray=nullptr) {
            uint16_t point=0;
            const auto pose=runner64::select(base,plan,&point,ray);
            assert((pose>>16)==runner64::bodyBase[kane ? 2 : 0]+count*2);
            assert((pose&65535)==256);
            if (ray) {
                assert((point&32768) && (point&255)<64 && ((point>>8)&127)<64);
                assert(ray->turn>=-48 && ray->turn<=48);
            } else assert(!point);
            const runner64::Pose src(pose);
            uint8_t cell[4096];
            for (unsigned i=0;i<64;++i) {
                uint16_t tile[16];
                runner64::unpack(src.key(i),tile);
                for (unsigned p=0;p<64;++p)
                    cell[512*(i/8)+8*(i%8)+64*(p/8)+p%8]=(tile[p/4]>>(4*(p%4)))&15;
            }
            assert(std::fwrite(cell,4096,1,out)==1);
            ++count;
        };
        for (plan.weapon=Pistol;plan.weapon<=Subgun;++plan.weapon) {
            for (bool run:{false,true}) {
                plan.sprinting=run;
                for (auto grade:{SpritePlan::Level,SpritePlan::Uphill,SpritePlan::Downhill}) {
                    plan.incline=grade;
                    for (unsigned i=0;i<9;++i) {
                        constexpr int stair[]={0,1,5,6,3};
                        if (grade && i>=4+unsigned(run)) continue;
                        if (i==3 && !run && !grade) continue;
                        plan.runnerView=grade ? stair[i] : i;
                        for (plan.gait=0;plan.gait<(grade || run ? 4 : 5);++plan.gait)
                            for (plan.bodyKey=0;plan.bodyKey<(run ? 1 : 13);++plan.bodyKey)
                                decode(plan.bodyKey ? 13 : run ? 5 : plan.gait==4 ? 0 : 1);
                    }
                }
            }
            plan.raise=12;
            plan.bodyKey=0;
            for (bool close:{false,true}) for (plan.sightKey=0;plan.sightKey<6;++plan.sightKey) {
                for (int idx=0;idx<9;++idx) {
                    constexpr int dx[]={100,98,93,84,72,57,41,22,3};
                    constexpr int up[]={0,19,37,54,69,82,91,97,100};
                    runner64::Sight ray{dx[idx]*1024,-up[idx]*1024};
                    decode(close ? 14 : 13,&ray);
                }
            }
            plan.sightKey=plan.raise=0;
            for (plan.bodyKey=1;plan.bodyKey<=9;++plan.bodyKey) decode(16);
        }
        assert(count==4516);
        plan.bodyKey=0;
        for (plan.weapon=Pistol;plan.weapon<=Subgun;++plan.weapon) {
            for (plan.scene=1;plan.scene<=SpritePlan::sceneCount;++plan.scene)
                decode(0);
            plan.raise=12;
            for (unsigned level:{18,105,300}) for (unsigned stage=0;stage<3;++stage) {
                const unsigned first=level+(level==300 ? 9 : 1)*stage;
                plan.scene=first+1;
                for (int k=0;k<9;++k) {
                    constexpr int dx[]={100,98,93,84,72,57,41,22,3};
                    constexpr int up[]={0,19,37,54,69,82,91,97,100};
                    runner64::Sight target{dx[k]*1024,-up[k]*1024};
                    uint16_t point=0;
                    const auto pair=runner64::select(13,plan,&point,&target);
                    const auto index=plan.sceneIndex()+(level==300 || !k ? k : 44+stage*7+k);
                    assert((pair>>16)==runner64::bodyBase[kane ? 2 : 0]+2*(4516+index));
                    assert(point==(0x8000|runner64::sceneEmitter[index]));
                }
            }
            plan.raise=0;
        }
        assert(count==5832);
        decoded+=count;
    }
    std::fclose(out);
    std::printf("Decoded %u illustrations\n",decoded);
}

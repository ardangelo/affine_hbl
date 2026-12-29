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
    // The same stick bearing requests the same eye from either direction.
    // Pause in the middle of the shoulder swing and isolate breathing.
    for (unsigned mode:{0u,unsigned(HandCam)}) {
        restart();
        cameraMode=mode;
        status.enemies[0].untilShot=600;
        playFor(Aim,16,true);
        int eye[6]={world->camera.x.raw()};
        for (int i=1;i<=5;++i) {
            playFor(Aim|Left,1,true);
            eye[i]=world->camera.x.raw();
            assert(eye[i]<eye[i-1] && eye[i-1]-eye[i]<60);
        }
        assert(status.aimLeft && status.aimBlend==3);
        playFor(Aim,9,true);
        assert(status.aimBlend==-4 && world->camera.x.raw()==eye[5]);
        const auto anchor=world->spritePlan;
        const int x=status.aimX, y=status.aimY;
        bool drift=false;
        for (int i=0;i<36;++i) {
            playFor(Aim,1,true);
            drift|=status.aimX!=x || status.aimY!=y;
            assert(world->spritePlan.sightX==anchor.sightX && world->spritePlan.sightY==anchor.sightY);
            assert(world->camera.x.raw()==eye[5]);
        }
        assert(drift);
        for (int i=4;i>=0;--i) {
            playFor(Aim|Right,1,true);
            assert(world->camera.x.raw()==eye[i]);
        }
        assert(!status.aimLeft);
    }
    cameraMode=0;
    for (unsigned kit=Pistol;kit<=Subgun;++kit) {
        restart();
        status.enemies[0].untilShot=600;
        for (unsigned k=Pistol;k<kit;++k) status.cycleGun(*world);
        status.ammo=1;
        playFor(Reload,2);
        playFor(0,2);
        assert(!status.reload);
        playFor(Aim,12);
        playFor(Aim|Push|Right,2);
        const int yaw=status.yaw, pitch=status.pitch, x=player().x.raw();
        const int n=reloadTime(status.weapon);
        for (int i=0;i<n;++i) {
            playFor(Aim|Sprint|(i<4 ? Reload|Right : 0),1,true);
            assert(status.reload==n-i && status.ammo==1 && !status.runner.aiming && !status.laser);
            assert(status.runner.zoom==(i<8 ? 7-i : 0));
            assert(!world->spritePlan.sprinting && !world->heading.pending);
            if (i<4) assert(status.runner.motion==play::Walk && player().x.raw()==x+40*(i+1));
        }
        playFor(Aim,1,true);
        assert(!status.reload && status.ammo==weapons[kit].capacity && status.raise==1);
        assert(status.yaw==yaw && status.pitch==pitch);
        playFor(Aim,8,true);
        assert(status.runner.close && status.laser);
        playFor(0,8);
        status.ammo=1;
        status.cover.knockOut(*world,status);
        playFor(0,10);
        assert(status.cover.down && !status.cover.falling);
        const auto feet=player();
        for (int i=0;i<n;++i) {
            playFor(Sprint|Left|Push|(i ? 0 : Aim|Reload),1,true);
            assert(status.reload==n-i && status.cover.down && status.runner.motion==play::Stand);
            assert(player().x==feet.x && player().z==feet.z);
            assert(world->spritePlan.scene>=292 && world->spritePlan.scene<=300);
        }
        playFor(Left,1,true);
        assert(!status.reload && status.ammo==weapons[kit].capacity && player().x<feet.x);
        // Hold an automatic trigger long enough to detect a repeating shot.
        // Releasing the trigger before slowing must leave no queued shot.
        restart();
        for (unsigned k=Pistol;k<kit;++k) status.cycleGun(*world);
        for (int i=0;i<10;++i) {
            playFor(Left|Sprint|Action,1,true);
            assert(!status.shots && !status.recoil && !status.cooldown && !status.waiting);
            assert(status.ammo==weapons[kit].capacity && !status.cover.attached);
            assert(world->spritePlan.sprinting && !world->spritePlan.bodyKey);
        }
        playFor(Left,1,true);
        assert(!status.shots);
        // Walk clear of the rail. A lateral shot follows the torso.
        restart();
        for (unsigned k=Pistol;k<kit;++k) status.cycleGun(*world);
        playFor(Back,8);
        playFor(Left,6);
        playFor(Left|Action,1,true);
        assert(status.shots==1 && status.aim.x<player().x.raw());
        assert(__builtin_abs(status.aim.z-player().z.raw())*2<player().x.raw()-status.aim.x);
        playFor(Left|Sprint|Action,1,true);
        assert(status.shots==1 && status.recoil && world->spritePlan.sprinting && !world->spritePlan.bodyKey);
    }

    // A short tap stays full length. The first rail shot and the same
    // open shot use the shoulder, even after reversing the zoom.
    for (unsigned kit=Pistol;kit<=Subgun;++kit) for (bool rail:{false,true}) {
        restart();
        for (unsigned k=Pistol;k<kit;++k) status.cycleGun(*world);
        playFor(rail ? Action : 0,1,true);
        playFor(0,8,true);
        auto step=[&](unsigned keys,int zoom) {
            playFor(keys,1,true);
            assert(status.runner.zoom==zoom && status.runner.close==(zoom>=5));
            assert(bool(world->spritePlan.subjectLiftQ8)==status.runner.close);
            if (status.runner.close) assert(!world->spritePlan.scene);
        };
        for (int i=1;i<=4;++i) step(Aim,i);
        for (int i=3;i>=0;--i) step(0,i);
        for (int i=1;i<=5;++i) step(Aim,i);
        step(Aim|Action,6);
        assert(world->spritePlan.sightKey==1);
        step(Aim,7);
        step(Aim,8);
        for (int i=7;i>=4;--i) step(0,i);
        step(Aim,5);
        for (int i=4;i>=0;--i) step(0,i);
    }
    for (unsigned kit=Pistol;kit<=Subgun;++kit) {
        restart();
        for (unsigned k=Pistol;k<kit;++k) status.cycleGun(*world);
        auto& p=world->spritePlan;
        auto scene=[&](int cell) {
            assert(p.fullBody && p.weapon==kit && p.scene==cell+1);
        };
        playFor(Action,1,true);
        playFor(0,6,true);
        scene(108);
        playFor(Push,2,true);
        scene(87);
        for (unsigned dir:{Left,Right}) {
            playFor(dir,6,true);
            scene(140+p.gait);
            assert(p.reflected==(dir==Left));
            playFor(0,2,true);
            scene(129);
            playFor(Action,1,true);
            scene(103);
            playFor(0,1,true);
            scene(104);
            playFor(0,12,true);
        }
        unsigned keys=0, feet=0;
        for (int i=0;i<reloadTime(status.weapon);++i) {
            playFor((i%24<12 ? Left : Right)|(i ? 0 : Aim|Reload),1,true);
            scene(210+9*p.gait+p.bodyKey-1);
            keys|=1<<p.bodyKey;
            feet|=1<<p.gait;
        }
        assert(keys==1022 && feet==15);
        playFor(0,2,true);
        playFor(Action|Push,1,true);
        for (int i=0;i<20;++i) {
            if (i) playFor(0,1,true);
            constexpr int frames[]={327,327,246,246,246,247,247,247,247,248,
                                    248,248,248,249,249,249,249,249,328,328};
            scene(frames[i]);
            assert(p.vaultTic==i);
        }
        playFor(0,2,true);
        assert(!p.scene);
    }
    for (unsigned kit=Pistol;kit<=Subgun;++kit) for (unsigned dir:{Left,Right}) {
        restart();
        for (unsigned k=Pistol;k<kit;++k) status.cycleGun(*world);
        playFor(Aim,12,true);
        playFor(Aim|Action,1,true);
        assert(world->spritePlan.sightKey==1);
        playFor(0,12);
        unsigned seen=0,views=0,keys=0;
        const int duration=reloadTime(status.weapon);
        for (int t=0;t<duration;++t) {
            const unsigned input=t<14 ? dir : t<19 ? 0 : (dir==Left ? Right : Left);
            playFor(input|(t>=19 && t<29 ? Sprint : 0)|(t ? 0 : Aim|Reload),1,true);
            const auto& p=world->spritePlan;
            assert(status.reload==duration-t && p.actionBeat>=2);
            assert(p.fullBody && p.weapon==kit && p.bodyKey>=1 && p.bodyKey<=9);
            assert(p.gait==(status.runner.motion==play::Stand ? 4 :
                (world->heading.spin ? world->heading.gait : status.runner.stride)>>8));
            keys|=1u<<p.bodyKey;
            seen|=1u<<p.gait;
            views|=1u<<p.runnerView;
            assert(!p.sprinting && status.runner.motion!=play::Run);
        }
        assert(keys==1022 && seen==31 && __builtin_popcount(views)>=3);
        playFor(0,1,true);
        assert(!world->spritePlan.bodyKey && status.ammo==weapons[kit].capacity);
        playFor(Back,8,true);
        playFor(dir,9,true);
        playFor(dir|Action,1,true);
        assert(world->spritePlan.bodyKey==10 && !world->spritePlan.raise);
        playFor(dir,1,true);
        assert(world->spritePlan.bodyKey==11 && world->heading.body);
        playFor(dir,1,true);
        assert(world->spritePlan.bodyKey==12);
    }
    std::printf("Decoded %u illustrations and checked four weapon timelines\n",decoded);
}

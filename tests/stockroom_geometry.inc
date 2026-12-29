void startStockroom(int x,int z,bool back,bool sideways=false,
                    turns::elbow::Bank bank=turns::elbow::Stock) {
    restart();
    turns::elbow::bank=bank;
    for (int i=0;i<3;++i) {
        status.enemies[i].health=0;
        world->actor(i).active=false;
    }
    for (auto& r:status.reserve) {
        r.actor.active=false;
        r.guard.health=0;
    }
    auto& p=player();
    p.sector=world->heading.leg=2;
    world->heading.backward=back;
    world->heading.sideways=sideways;
    p.x=WorldX::fromRaw(x);
    p.z=MapCoord::fromRaw(z);
    status.runner.ground=turns::elbow::groundAt(x,z);
    p.y=MapCoord::fromRaw(status.runner.ground);
    status.controls(*world,0);
    assert(status.follow(*world,0,true));
}

void cameraEnvelope() {
    namespace e=turns::elbow;
    namespace k=e::kitchen;
    const auto saved=e::bank;
    // Measure the projected center before sprite rounding. A change of
    // lens or boom matters even when the eye barely moves sideways.
    auto center=[]() {
        const auto feet=e::position(2,player().x.raw(),player().z.raw());
        const auto p=displayed.relative(feet);
        assert(p.z>0 && (!displayed.climbing || p.z>=viewConfig.minimum));
        return 120*256+p.x*displayed.focal*256/p.z;
    };
    constexpr int landing=k::host.x0+k::end-movement.body.radius;
    constexpr int lane=k::host.z0+k::width/2;
    for (bool sprint:{false,true}) {
        const int moving=sprint ? 35 : 64;
        const int speed=sprint ? movement.sprint : movement.walk;
        constexpr int descent=(landing-k::host.x0)/movement.walk;
        int steady[descent]{};
        for (int mode:{0,int(HandCam)}) {
            startStockroom(landing,lane,true,true);
            int previous=0, low=0, high=0;
            bool released=false;
            for (int t=0;t<moving+36;++t) {
                const int keys=sprint ? Push|Sprint : Push;
                playFor(mode|(t<moving ? keys : 0),1);
                assert(displayed.sine==-4096 && player().z.raw()==lane);
                if (t<moving) assert(player().x.raw()==landing-(t+1)*speed);
                if (player().x.raw()>k::host.x0) {
                    // The constrained eye puts the runner on the right.
                    // Both gaits should face left toward the vanishing point.
                    if (world->heading.body==0) assert(runnerView(*world)==1);
                    // The wall must not erase the operator's lateral gait.
                    if (!mode) steady[t]=displayed.z;
                    else {
                        const int delta=displayed.z-steady[t];
                        if (!t || delta<low) low=delta;
                        if (!t || delta>high) high=delta;
                    }
                    continue;
                }
                const int x=center();
                if (sprint && t<moving && x<120*256 && x>116*256)
                    assert(runnerView(*world)==3);
                if (previous) assert(__builtin_abs(x-previous)<=8*256);
                previous=x;
                if (displayed.x>=k::corner.x) {
                    assert(displayed.z<=k::corner.z+k::width-e::panelInset);
                } else if (!released) {
                    released=true;
                    const auto eye=displayed;
                    paint();
                    assert(displayed.x==eye.x && displayed.z==eye.z && center()==x);
                }
            }
            assert(released && (!mode || high-low>=16));
            assert(runnerView(*world)==0); // Back on the usual shoulder.
            const auto feet=e::position(2,player().x.raw(),lane);
            assert(__builtin_abs(displayed.relative(feet).x+viewConfig.normal.shoulder)<=8);
        }
    }

    // Walk a line where the handheld sway alone repeatedly crosses
    // the shoulder threshold. A descent may switch quarters only once.
    startStockroom(landing,k::host.z0+272,true,true);
    int switches=0;
    unsigned previousView=0;
    for (int t=0;t<64;++t) {
        playFor(HandCam|Push,1);
        const unsigned view=runnerView(*world);
        if (t && previousView!=view) ++switches;
        previousView=view;
    }
    assert(switches<=1);

    // Stop on either side of the foot. When the eye finally clears the
    // same corner, raise the weapon and back up before the swing settles.
    startStockroom(landing,lane,true,true);
    auto retrace=[&](int keys,int ticks) {
        for (int t=0;t<ticks;++t) {
            const int last=keys==Back ? center() : 0;
            playFor(HandCam|keys,1);
            // Allow the deliberate lens change on aim release, but
            // never jump across the screen when re-entering the lane.
            if (keys==Back) assert(__builtin_abs(center()-last)<24*256);
            assert(objects.portal.view==PortalFrame::Runner && displayed.sine==-4096);
            auto clear=[](int x,int z) {
                if (x<=-e::panelInset) return;
                assert(x<=k::end-e::panelInset);
                assert(z>=e::panelInset && z<=k::width-e::panelInset);
            };
            clear(world->camera.x.raw()-k::host.x0,world->camera.z.raw()-k::host.z0);
            clear(displayed.x-k::corner.x,displayed.z-k::corner.z);
            if (keys&Aim) assert(status.runner.aiming && status.runner.zoom==t+1);
        }
    };
    retrace(Push,(landing-k::host.x0)/movement.walk-1);
    retrace(0,6);
    assert(player().x.raw()==k::host.x0+movement.walk);
    retrace(Push,2);
    retrace(0,6);
    assert(player().x.raw()==k::host.x0-movement.walk);
    retrace(Push,17);
    retrace(0,6);
    assert(displayed.x>k::corner.x);
    retrace(Push,6);
    assert(displayed.x<k::corner.x-e::panelInset);
    retrace(Aim,zoomTicks);
    retrace(Back,25);
    assert(player().x.raw()==k::host.x0+movement.walk && !status.runner.zoom);
    assert(displayed.climbing && displayed.x>k::corner.x);

    // Straight sprints across the market and street transitions from
    // Avenue (tics 402–403 and 739–740). Exclude the preceding turns.
    auto crossing=[&](e::Bank bank,int x,int z) {
        startStockroom(x,z-8*movement.sprint,false,false,bank);
        playFor(Push|Sprint|HandCam,6);
        int previous=center();
        for (int t=-1;t<=5;++t) {
            playFor(Push|Sprint|HandCam,1);
            assert(player().z.raw()==z+t*movement.sprint && displayed.cosine==4096);
            const int next=center();
            assert(__builtin_abs(next-previous)<=8*256);
            previous=next;
        }
    };
    crossing(e::Hall,933,14816);
    crossing(e::Street,1269,25568);
    e::bank=saved;
}

// Exercise the shared map bounds from both faces, including the tucked,
// exposed and reversed views at each corner.
void partitionTests() {
    namespace e=turns::elbow;
    constexpr int radius=movement.body.radius;
    for (const auto& b:e::partitions) for (bool back:{false,true}) {
        const int side=back ? -1 : 1;
        const int face=back ? b.z1 : b.z0;
        const int stop=face-side*radius;
        // The Kitchen front is full height only beyond the landing.
        const bool kitchen=!back && &b==e::partitions+e::kitchen::slot;
        const int left=kitchen ? b.x0+e::kitchen::end : b.x0;
        const int x=(left+b.x1)/2;
        startStockroom(x,stop-side*64,back);
        playFor(Push|Sprint,3);
        assert(player().z.raw()==stop && player().y.raw()==e::groundAt(stop));
        const auto from=e::contact(2,x,e::groundAt(stop)+768,stop);
        const auto to=e::contact(2,x,e::groundAt(stop)+768,(back ? b.z0 : b.z1)+side*radius);
        e::Contact hit;
        assert(e::blocked(from,to,hit) && hit.z==e::north+face-e::shutter.z);
        playFor(Aim,12);
        assert(status.laser && status.lock<0 && status.aim.z==hit.z);
        playFor(0,8);
        playFor(Reload|Back,1);
        playFor(0,2*orbitHalf-1);
        playFor(Aim,zoomTicks);
        const auto& eye=world->camera;
        assert(world->heading.backward!=back && player().z.raw()==stop);
        assert(!e::blocked(from,e::contact(2,eye.x.raw(),eye.y.raw(),eye.z.raw()),hit));
        assert(objects.portal.view==PortalFrame::Runner);

        for (int edge:{b.x0,b.x1}) {
            if (__builtin_abs(edge)==e::half) continue;
            const int open=edge==b.x0 ? -1 : 1;
            startStockroom(edge,stop-side*64,back);
            playFor(0,1);
            if (kitchen && edge==b.x0) {
                assert(!status.cover.near);
                playFor(Action,1);
                assert(status.cover.attached==Open);
                continue;
            }
            playFor(Action,1);
            playFor(0,8);
            assert(status.cover.inward()==open && !status.cover.crossing);
            assert(player().x.raw()==edge-open*256 && player().z.raw()==stop);
            playFor(Aim,12);
            assert(status.laser && side*(status.aim.z-(e::north+face-e::shutter.z))>128);
            playFor(Back,1);
            assert(status.cover.attached==Open);
        }
    }

    // Approach the center of every open face of the counter and cars.
    for (int slot=-1;slot<e::carCount;++slot) for (bool end:{false,true}) for (bool back:{false,true}) {
        const int i=slot<0 ? e::counterSlot : slot;
        const auto& b=slot<0 ? e::produce : e::streetBays[i];
        const int face=end ? (back ? b.x1 : b.x0) : (back ? b.z1 : b.z0);
        if (end && __builtin_abs(face)==e::half) continue;
        const int stop=face+(back ? radius : -radius);
        startStockroom(end ? stop : (b.x0+b.x1)/2,end ? (b.z0+b.z1)/2 : stop,
                       back,end,slot<0 ? e::Hall : e::Street);
        playFor(0,2);
        assert(status.cover.near && status.cover.nearbyPanel==i+1);
        playFor(Action,1);
        playFor(0,14);
        const auto& c=status.cover;
        assert(c.inward() && !c.crossing && c.panel==i+1);
        assert((end ? player().x.raw() : player().z.raw())==stop);
        assert(status.runner.crouch==movement.riseTicks);
        playFor(Aim,10);
        assert(status.laser && !status.runner.crouch);
        playFor(Back,1);
        assert(!c.attached);
    }
    restart();

    // Sweep a clear lane over each grade in both directions. Vertical
    // rays land at the tread or slope, uphill rays hit the actual riser.
    for (const auto& g:level::cameraPath::grades) {
        int x=0;
        while (x<e::half && (!e::inLane(2,x,g.z0,radius) || !e::inLane(2,x,g.z1,radius))) x+=128;
        assert(x<e::half);
        for (bool back:{false,true}) {
            startStockroom(x,back ? g.z1 : g.z0,back);
            for (int z=g.z0;z<g.z1;z+=movement.walk) {
                playFor(Push,1);
                const int at=player().z.raw();
                assert(at==(back ? g.z1-z+g.z0-movement.walk : z+movement.walk));
                assert(player().y.raw()==e::groundAt(at));
                const auto grade=back ? SpritePlan::Uphill : SpritePlan::Downhill;
                assert(world->spritePlan.incline==(at==g.z0 || at==g.z1 ? SpritePlan::Level : grade));
                auto top=e::contact(2,x,g.y0+256,at);
                auto bottom=e::contact(2,x,g.y1-256,at);
                e::Contact hit;
                assert(e::blocked(top,bottom,hit));
                assert(__builtin_abs(hit.y-e::groundAt(at))<=1);
            }
        }
        for (int i=0;i<g.steps;++i) {
            const int lip=g.z0+i*256+128, y=g.y0-i*64-32;
            assert(!spatial::clearSegment({x,y,lip-1,2},{x,y,lip+1,2}));
            assert(spatial::clearSegment({x,y+33,lip-1,2},{x,y+33,lip+1,2}));
            assert(spatial::clearSegment({x,y-31,lip+1,2},{x,y-31,lip+128,2}));
            const auto low=e::contact(2,x,y,lip+64);
            const auto high=e::contact(2,x,y,lip-64);
            e::Contact hit;
            assert(e::blocked(low,high,hit) && hit.z==e::north+lip-e::shutter.z);
        }
    }

    // A sprint clears the first lip without borrowing the rail's scripted
    // movement. The feet and muzzle return to the grade on a braked run.
    const auto& ramp=level::cameraPath::grades[0];
    startStockroom(4*256,ramp.z0,false);
    playFor(Push|Sprint|HandCam,5);
    assert(world->spritePlan.incline==SpritePlan::Level);
    assert(status.fallTicks && !status.runner.travel && player().state==play::stateNamed("tuck"));
    assert(player().z.raw()==ramp.z0+5*movement.sprint && player().y.raw()>status.runner.ground);
    assert(world->spritePlan.airborneLiftQ8==player().y.raw()-e::groundAt(player().z.raw()));
    playFor(Push|Sprint|HandCam,6);
    assert(!status.fallTicks && status.handicam.landing && player().state==play::stateNamed("plant"));
    assert(player().y.raw()==ramp.y1 && !world->spritePlan.airborneLiftQ8);
    for (int i=0;i<11;++i) {
        playFor(Back|Sprint,1);
        assert(!status.fallTicks && player().y.raw()==e::groundAt(player().z.raw()));
    }
    assert(player().z.raw()==ramp.z0 && player().y.raw()==ramp.y0);
    playFor(Push|Sprint,3);
    const int x=player().x.raw(), z=player().z.raw();
    playFor(Right,1);
    assert(status.fallTicks && player().x.raw()>x && player().z.raw()==z);
    playFor(Aim|Action,6);
    assert(!status.fallTicks && player().z.raw()==z && player().y.raw()==e::groundAt(z));
    assert(status.shots==1 && status.laser);
    startStockroom(4*256,ramp.z0,false);
    playFor(Push|Right|Sprint,2);
    assert(status.fallTicks && player().x.raw()>4*256);
    restart();
    assert(!status.fallTicks && !status.plantTicks && !world->spritePlan.airborneLiftQ8);

    // The Chief must cross every row and return through the same lanes.
    // The Mechanic holds the landing. Neither may enter a panel.
    startStockroom(0,stockContact,false);
    status.alerted=true;
    for (int i:{1,2}) {
        auto& a=world->actor(i);
        a.active=true;
        a.sector=2;
        a.x=WorldX::fromRaw(i==1 ? 352 : -352);
        a.z=MapCoord::fromRaw(e::shutter.z+radius);
        status.enemies[i].health=1;
    }
    for (int z:{stockContact,int(e::partitions[1].z0),e::shutter.z+radius}) {
        const bool kiosk=z==e::partitions[1].z0;
        player().x=WorldX::fromRaw(kiosk ? e::partitions[1].x1+radius : 0);
        player().z=MapCoord::fromRaw(z);
        player().y=MapCoord::fromRaw(e::groundAt(z));
        for (int t=0;t<1000;++t) {
            status.maneuver(*world);
            for (int i:{1,2}) {
                const auto& a=world->actor(i);
                assert(e::inLane(2,a.x.raw(),a.z.raw(),radius));
                assert(a.y.raw()==e::groundAt(a.z.raw()));
            }
        }
        const int post=e::partitions[0].z0-radius;
        assert(__builtin_abs(world->actor(2).z.raw()-z)<=8*256);
        if (z>post) assert(world->actor(1).z.raw()==post);
        else assert(__builtin_abs(world->actor(1).z.raw()-z)<=8*256);
        assert(__builtin_abs(world->actor(1).x.raw()-world->actor(2).x.raw())>=2*radius);
    }
}

void ambushTests() {
    namespace e=turns::elbow;
    constexpr int radius=movement.body.radius;
    auto place=[](int x,int z) {
        auto& p=player();
        p.sector=world->heading.leg=2;
        p.x=WorldX::fromRaw(x);
        p.z=MapCoord::fromRaw(z);
        status.runner.ground=e::groundAt(z);
        p.y=MapCoord::fromRaw(status.runner.ground);
        status.controls(*world,0);
        assert(status.follow(*world,0,true));
    };
    for (int i:{0,1}) {
        const auto& post=e::partitions[i ? 6 : 1];
        const auto& wall=e::partitions[i ? 2 : 0];
        const int z=post.z1+radius, lane=post.x1+2*256;
        restart();
        status.alerted=true;
        auto& a=world->actor(i);
        auto& g=status.enemies[i];
        auto& t=status.tactics[i];
        const auto original=a;
        g.health=1;
        g.untilShot=41;
        t.bursts=3;
        status.incoming[i].point.y=123;
        auto cross=[&](int at) {
            player().z=MapCoord::fromRaw(at);
            status.deploy(*world);
        };
        cross(wall.z1-radius);
        assert(a.active && a.z.raw()==z && g.health==2 && !t.bursts);
        assert(!status.defeated());
        cross(wall.z1-radius-1);
        assert(status.reserve[i].deployed);
        cross(wall.z0-6*256);
        assert(!status.reserve[i].deployed && a.x==original.x && a.z==original.z);
        assert(a.active && a.sector==original.sector && g.health==1 && g.untilShot==41);
        assert(t.bursts==3 && status.incoming[i].point.y==123);

        // Isolate this guard. Fire through the open aisle, then return
        // through both thresholds to check wounds and permanent removal.
        for (int j:{0,1,2}) {
            play::RemoveMobj(world->actor(j));
            status.enemies[j].health=0;
        }
        status.phase=Won;
        place(lane,z-7*256);
        playFor(0,16);
        assert(status.phase!=Won && status.defeated()==3);
        assert(a.x.raw()==lane && a.z.raw()==z && visible(i)>0);
        playFor(Aim,8);
        assert(status.lock==i);
        playFor(Aim|Action,1);
        assert(g.health==1);
        const int cooldown=g.untilShot;
        cross(wall.z0-6*256);
        assert(!g.health && !a.active && status.defeated()==3);
        cross(z-7*256);
        assert(g.health==1 && a.active && g.untilShot==cooldown);
        playFor(Aim,9); playFor(Aim|Action,1);
        assert(!a.active && !g.health && status.defeated()==4);
        cross(wall.z0-6*256);
        cross(z-7*256);
        assert(!a.active && !g.health && status.defeated()==4);
    }

    // A full-height wall suppresses a false threat from behind. The
    // defender resumes the windup as soon as the aisle is open.
    restart();
    status.alerted=true;
    place(0,60*256);
    status.deploy(*world);
    auto& a=world->actor(0);
    world->heading.backward=true;
    status.enemies[0].untilShot=27;
    status.counterattack(*world);
    assert(status.enemies[0].untilShot==27 && !status.turnHint);
    place(3*256,60*256);
    a.x=WorldX::fromInteger(3);
    status.counterattack(*world);
    assert(status.enemies[0].untilShot==26 && status.turnHint==AboutFace);
    for (int t=0;t<26;++t) status.counterattack(*world);
    assert(status.health==2 && status.tactics[0].bursts==1);
    // Reload behind the kiosk, re-emerge, then clear the runner's
    // lane laterally. Neither step can change depth or exceed the pace.
    const int z=a.z.raw();
    for (int t=0;t<28;++t) {
        status.maneuver(*world);
        status.counterattack(*world);
    }
    assert(a.x.raw()==-256 && a.z.raw()==z);
    for (int t=0;t<16;++t) status.maneuver(*world);
    assert(a.x.raw()==3*256);
    place(3*256,z-4*256);
    for (int t=0;t<12;++t) {
        const int x=a.x.raw();
        status.maneuver(*world);
        assert(a.z.raw()==z && __builtin_abs(a.x.raw()-x)<=64);
    }
    assert(__builtin_abs(a.x.raw()-player().x.raw())>=3*256);
}

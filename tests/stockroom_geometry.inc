// Exercise the shared map bounds from both faces, including the tucked,
// exposed and reversed views at each corner.
void partitionTests() {
    namespace e=turns::elbow;
    constexpr int radius=movement.body.radius;
    auto start=[](int x,int z,bool back) {
        restart();
        for (int i=0;i<3;++i) {
            status.enemies[i].health=0;
            world->actor(i).active=false;
        }
        auto& p=player();
        p.sector=world->heading.leg=2;
        world->heading.backward=back;
        p.x=WorldX::fromRaw(x);
        p.z=MapCoord::fromRaw(z);
        status.runner.ground=e::groundAt(z);
        p.y=MapCoord::fromRaw(status.runner.ground);
        status.controls(*world,0);
        assert(status.follow(*world,0,true));
    };
    for (const auto& b:e::partitions) for (bool back:{false,true}) {
        const int side=back ? -1 : 1;
        const int face=back ? b.z1 : b.z0;
        const int stop=face-side*radius;
        const int x=(b.x0+b.x1)/2;
        start(x,stop-side*64,back);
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
            start(edge,stop-side*64,back);
            playFor(0,1);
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

    // Sweep a clear lane over each grade in both directions. Vertical
    // rays land at the tread or slope, uphill rays hit the actual riser.
    for (const auto& g:level::cameraPath::grades) {
        int x=0;
        while (x<e::half && (!e::inLane(2,x,g.z0,radius) || !e::inLane(2,x,g.z1,radius))) x+=128;
        assert(x<e::half);
        for (bool back:{false,true}) {
            start(x,back ? g.z1 : g.z0,back);
            for (int z=g.z0;z<g.z1;z+=movement.walk) {
                playFor(Push,1);
                const int at=player().z.raw();
                assert(at==(back ? g.z1-z+g.z0-movement.walk : z+movement.walk));
                assert(player().y.raw()==e::groundAt(at));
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
    start(4*256,ramp.z0,false);
    playFor(Push|Sprint|HandCam,5);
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
    start(4*256,ramp.z0,false);
    playFor(Push|Right|Sprint,2);
    assert(status.fallTicks && player().x.raw()>4*256);
    restart();
    assert(!status.fallTicks && !status.plantTicks && !world->spritePlan.airborneLiftQ8);

    // The pursuers must cross every row and return through the same lanes
    // without an intermediate step inside a panel, even off camera.
    start(0,stockContact,false);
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
        for (int i:{1,2})
            assert(__builtin_abs(world->actor(i).z.raw()-z)<=8*256);
        assert(__builtin_abs(world->actor(1).x.raw()-world->actor(2).x.raw())>=2*radius);
    }
}

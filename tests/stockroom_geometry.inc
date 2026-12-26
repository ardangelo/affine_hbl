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
        assert(player().z.raw()==stop);
        const auto from=e::contact(2,x,e::floorY+768,stop);
        const auto to=e::contact(2,x,e::floorY+768,(back ? b.z0 : b.z1)+side*radius);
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
        for (int t=0;t<1000;++t) {
            status.maneuver(*world);
            for (int i:{1,2}) {
                const auto& a=world->actor(i);
                assert(e::inLane(2,a.x.raw(),a.z.raw(),radius));
            }
        }
        for (int i:{1,2})
            assert(__builtin_abs(world->actor(i).z.raw()-z)<=8*256);
        assert(__builtin_abs(world->actor(1).x.raw()-world->actor(2).x.raw())>=2*radius);
    }
}

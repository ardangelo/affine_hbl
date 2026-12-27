void wallStairs() {
    namespace e=turns::elbow;
    namespace k=e::kitchen;
    const auto saved=e::bank;
    constexpr auto b=k::host;
    constexpr int base=k::base, radius=movement.body.radius;
    constexpr int x=b.x0+k::run/2, z=b.z0+k::width/2;
    constexpr int landing=b.x0+k::end-radius;

    // Walk in from the aisle, up the incline and back down to level ground.
    constexpr int foot=b.x0-256;
    static_assert((landing-foot)%movement.walk==0);
    startStockroom(foot,z,false,true);
    const auto& runner=player();
    for (bool back:{false,true}) {
        const int step=back ? -movement.walk : movement.walk;
        const int finish=back ? foot : landing;
        for (int at=runner.x.raw();at!=finish;at+=step) {
            playFor(back ? Back : Push,1);
            const int u=at+step-b.x0;
            const int y=base+(u<0 ? 0 : u>=k::run ? k::rise : u/2);
            assert(runner.x.raw()==at+step && runner.z.raw()==z);
            const auto grade=back ? SpritePlan::Downhill : SpritePlan::Uphill;
            assert(world->spritePlan.incline==(u>0 && u<k::run ? grade : SpritePlan::Level));
            assert(runner.y.raw()==y && status.runner.ground==y && !status.runner.travel);
            if (u>=0) assert(shadedSamples()>0);
            e::Contact hit;
            const auto above=e::contact(2,runner.x.raw(),y+256,z);
            const auto below=e::contact(2,runner.x.raw(),y-256,z);
            assert(e::blocked(above,below,hit));
            assert(__builtin_abs(hit.y-y)<=1);
        }
        if (!back) {
            playFor(Push|Sprint,1);
            assert(runner.x.raw()==landing && runner.y.raw()==base+k::rise);
        }
    }

    // Use the physical travel axis even when the camera is reversed.
    for (bool downhill:{false,true}) {
        startStockroom(x,z,downhill,true);
        playFor(Push|Sprint,3,true);
        assert(world->spritePlan.incline==(downhill ? SpritePlan::Downhill : SpritePlan::Uphill));
        playFor(0,1,true);
        assert(world->spritePlan.incline==SpritePlan::Level);
        playFor(Left,1,true);
        assert(world->spritePlan.incline==SpritePlan::Level);
        playFor(Aim,2,true);
        assert(world->spritePlan.incline==SpritePlan::Level);
    }

    // A short boom must not turn into a cutaway behind the landing.
    // Check both the follow eye and the actual raster eye on every turn
    // sample, including the two tight corners and the aimed view.
    for (int lane:{b.z0+radius,z,b.z0+k::width-radius}) {
        startStockroom(landing,lane,false,true);
        auto checkEye=[&](unsigned keys) {
            playFor(keys,1,true);
            const auto& c=world->camera;
            auto inside=[](int u,int v) {
                assert(u<=k::end-e::panelInset);
                assert(v>=e::panelInset && v<=k::width-e::panelInset);
            };
            inside(c.x.raw()-k::host.x0,c.z.raw()-k::host.z0);
            assert(displayed.climbing && !(displayed.cutaway&(1u<<k::slot)));
            inside(displayed.x-k::corner.x,displayed.z-k::corner.z);
            // Keep at least two world units beside the shoulder so the
            // rail and wall read as surfaces, including at full zoom.
            if (displayed.sine==-4096)
                assert(k::corner.z+k::width-displayed.z>=2*256);
            assert(objects.portal.view==PortalFrame::Runner);
        };
        checkEye(Reload|Back);
        for (int i=1;i<2*orbitHalf;++i) checkEye(0);
        assert(displayed.sine==-4096);
        for (int i=0;i<zoomTicks;++i) checkEye(Aim);
        for (int i=0;i<zoomTicks;++i) checkEye(0);
        for (int j=0;j<4;++j) {
            checkEye(Reload|Right);
            for (int i=1;i<quarterTicks;++i) checkEye(0);
        }
        for (int i=0;i<8;++i) checkEye(Push);
    }

    // The long face is open to sight above the steps, but the runner
    // must enter from the foot and keep both shoulders inside.
    for (int side:{-1,1}) {
        const int edge=z+side*(k::width/2-radius);
        assert(e::inLane(2,x,edge,radius));
        assert(!e::inLane(2,x,edge+side,radius));
    }
    assert(e::inLane(2,x,b.z0-radius,radius));
    assert(!e::inLane(2,x,b.z0-radius+1,radius));
    for (bool along:{false,true}) {
        const int u=along ? b.x0-256 : x, v=along ? z : b.z0-256;
        const int wallX=along ? b.x0+k::end : x, wallZ=along ? z : b.z0+k::width;
        const auto from=e::contact(2,u,base+1024,v), mid=e::contact(2,x,base+1024,z);
        const auto beyond=e::contact(2,wallX+along,from.y,wallZ+!along);
        const auto stop=e::position(2,wallX,wallZ);
        e::Contact hit;
        assert(!e::screened(from,mid) && !e::blocked(from,mid,hit));
        assert(e::screened(from,beyond) && e::blocked(from,beyond,hit));
        assert(hit.x==stop.x && hit.z==stop.z);
        const auto low=e::contact(2,u,base+256,v), tread=e::contact(2,x,base+256,z);
        const auto contact=e::position(2,along ? b.x0+512 : x,along ? z : b.z0);
        assert(e::screened(low,tread) && e::blocked(low,tread,hit));
        assert(__builtin_abs(hit.x-contact.x)<=1 && hit.z==contact.z);
    }

    // A room override keeps the same Stock walls but omits accents.
    // Compare actual packed samples before actors reuse the wall page.
    auto ink=[](const ObjFrame& page,int i,int y) {
        const int word=turns::columnOffset(i)+turns::bandOffset(y,turns::lowerOffset(i));
        return reinterpret_cast<const uint8_t*>(page.words+word)[y&7];
    };
    // Looking down from the landing, each pair on the right sees a
    // nearer part of the backing wall. Repeated stripes would also
    // give guards the wrong depth at the edge of the opening.
    {
        e::View eye{k::corner.x+k::end-e::panelInset,k::corner.z+k::pitch,
                    0,-4096,base+k::rise+1152,81,29};
        eye.climbing=true;
        turns::beginBackdrop(objects);
        e::draw(eye,4*256,objects,frame,lights,depth);
        int changes=0;
        for (int i=86;i<118;i+=2) {
            const int stop=objects.portal.words[i*e::stride]&65535;
            const int next=objects.portal.words[(i+2)*e::stride]&65535;
            assert(next>0 && next<stop);
            for (int y=0;y<80;++y)
                changes+=ink(objects,i,y)!=ink(objects,i+2,y);
        }
        assert(changes>0);
    }
    constexpr int d=5*256;
    auto check=[&](int u,int v,int cosine,int sine,bool doubled) {
        const auto p=e::position(2,u,v);
        e::View eye{p.x,p.z,cosine,sine,base+4*256,112,32,doubled};
        auto draw=[&](int room) {
            eye.cutRoom=room;
            turns::beginBackdrop(objects);
            e::draw(eye,d+256,objects,frame,lights,depth);
        };
        eye.cutaway=1u<<k::slot;
        draw(3);
        const auto aisle=objects;
        for (bool cut:{true,false}) {
            eye.cutaway=cut ? 1u<<k::slot : 0;
            draw(3);
            const auto shell=objects;
            draw(0);
            int changed=0;
            for (int i=0;i<120;++i) {
                const auto ray=objects.portal.words[i*e::stride];
                const int stop=ray&65535;
                if (i==59 || i==60) {
                    assert(stop>d+256 && e::runner[i].bottom);
                    assert(!e::opening(objects,i,stop+1,0).bottom);
                }
                for (int y=0;y<80;++y) {
                    const auto sample=ink(objects,i,y);
                    if (sample==ink(shell,i,y)) continue;
                    assert(!cut);
                    // An outward ray can leave the recess through the
                    // other open edge. Any exposed floor must agree
                    // with the unobstructed aisle at the same depth.
                    if (!sample) {
                        assert(!ink(aisle,i,y));
                        assert(ray==aisle.portal.words[i*e::stride]);
                        continue;
                    }
                    if (i>=52 && i<68 && y>=20 && y<60) ++changed;
                }
            }
            if (!cut) assert(changed>32);
        }
    };
    for (bool doubled:{false,true}) {
        check(x,b.z0-d,4096,0,doubled);
        check(b.x0-4*256,b.z0-3*256,2896,2896,doubled);
        check(b.x0-d,z,0,4096,doubled);
    }
    e::bank=saved;
}

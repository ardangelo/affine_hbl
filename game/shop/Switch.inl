// The player slot always owns the camera and the movement controller.
// Transfer bodies only at a stable footing. A vault or a turn still owns
// both endpoints until its final tick, and a downed actor cannot take over.
GBA_OPTIMIZE("Os") bool Status::swapRoles(World& w) {
    auto& h=w.heading;
    auto& p=w.actor(playerSlot);
    auto& k=teammate;
    if (!k.actor.active || !k.health || k.down || k.nav.vault ||
        cover.down || cover.rising || cover.crossing || runner.travel ||
        fallTicks || h.orbit || h.elapsed || h.pending || shade) return false;

    const Mobj old=p;
    const int oldLeg=h.leg;
    const auto oldHeading=Angle{uint16_t((4*h.axis()+h.body)*4096)};
    const bool crouched=k.action==9;
    p=k.actor;
    // The companion uses the unfolded chart directly. The runner's
    // collision sector is determined by the physical aperture instead.
    const int z=p.z.raw();
    p.sector=z<gate.z ? 0 : z<bend::shutter.z ? 1 : 2;
    play::Player incoming;
    if (!incoming.bind(w,playerSlot,movement)) {
        p=old;
        return false;
    }

    const unsigned facing=k.actor.facing.raw();
    const int axis=((facing+8192)>>14)&3;
    h.leg=k.actor.sector;
    h.rotate(axis-h.axis());
    h.body=((facing+2048)>>12)-4*axis;
    h.body&=15;
    h.spin=0;
    h.gait=incoming.stride=k.gait&1023;
    controls(w,0);
    bearing=h.axis();
    for (int i=0;i<h.leg;++i) bearing+=level::cameraPath::paths[i].mirror ? -1 : 1;
    bearing&=3;

    k.actor=old;
    k.actor.sector=oldLeg;
    k.actor.facing=oldHeading;
    k.actor.type=level::mapThings[playerSlot].type;
    play::SetMobjState(level::runtime,k.actor,play::stateNamed("idle"));
    k.gait=runner.stride;
    k.nav={};
    k.post=k.target=-1;
    k.watch=k.hide=k.rest=k.aimTime=0;
    k.action=runner.crouch>=3 ? 9 : reload ? 7 : recoil ? 6 : runner.aiming ? 5 : 0;
    k.sight=aim;
    k.seekCover=health<3;
    k.engaged=true;
    k.danger=0;
    for (int i=0;i<3;++i) {
        // A committed shot follows the intended body across a handoff.
        if (enemies[i].health && enemies[i].untilShot<=12) {
            auto& t=tactics[i];
            t.aimKane=!t.aimKane;
            if (t.aimKane && (!k.danger || enemies[i].untilShot<k.danger))
                k.danger=enemies[i].untilShot;
        }
    }

    const int previousHealth=health, previousHurt=hurt, previousRecovery=recovery;
    health=k.health;
    hurt=k.hurt;
    recovery=k.recovery;
    k.health=previousHealth;
    k.hurt=previousHurt;
    k.recovery=previousRecovery;

    // The AI always carries its rifle. Stow the player's selected kit
    // and separately update the off-camera rifle's magazine.
    rounds[weapon]=ammo;
    partnerRounds[Rifle]=k.rounds;
    for (int i=0;i<WeaponCount;++i) {
        const auto before=rounds[i];
        rounds[i]=partnerRounds[i];
        partnerRounds[i]=before;
    }
    const auto previousWeapon=weapon;
    weapon=partnerWeapon;
    partnerWeapon=previousWeapon;
    const int previousReload=reload, previousRecoil=recoil, previousCooldown=cooldown;
    ammo=rounds[weapon];
    k.rounds=partnerRounds[Rifle];
    reload=weapon==Rifle ? k.reload : partnerReload;
    recoil=weapon==Rifle ? k.recoil : partnerRecoil;
    cooldown=weapon==Rifle ? recoil : partnerCooldown;
    k.reload=partnerWeapon==Rifle ? previousReload : 0;
    k.recoil=partnerWeapon==Rifle ? previousRecoil : 0;
    partnerReload=previousReload;
    partnerRecoil=previousRecoil;
    partnerCooldown=previousCooldown;

    playingKane=!playingKane;
    kick={};
    triggerHeld=waiting=halfTic=false;
    handoff=true;
    runner=incoming;
    cover={};
    cover.probe(w,*this);
    if (crouched && cover.near==Rail) cover.attached=Rail;
    else runner.crouch=0;
    hit=block=obstructed=turnHint=0;
    lock=-1;
    bHeld=chord=laser=aimLeft=false;
    aimBlend=4;
    raise=yaw=pitch=0;
    resumeSight=planted=false;
    beamRange=0;
    plantTicks=0;
    w.spritePlan.airborneLiftQ8=0;
    handicam={};
    w.recoverX=w.recoverZ={};
    follow(w,0,true);
    animate(w);
    updateRoute(*this,w);
    return true;
}

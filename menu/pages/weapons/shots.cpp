#include "weapons/shots.hpp"

#include "weapons/weapons.hpp"

using namespace ol;

PlayerShots playerShots;
bool sleepBullets;
bool oneShotKill;
bool rapidFire;

bool isAutomatic(Weapon weapon) {
    const WeaponInfo *const info = infoOf(weapon);
    return info && (info->kind == WeaponKind::SubmachineGun || info->kind == WeaponKind::AssaultRifle ||
                    info->kind == WeaponKind::MachineGun);
}

bool isForManyShots(Weapon weapon) {
    const WeaponInfo *const info = infoOf(weapon);
    return info && info->kind < WeaponKind::Launcher;
}

/* The bullet of the menu may bring the sign too, a frame later. So right after a shot the sign says nothing. */
ShotWatch::How ShotWatch::update(bool isReady, bool isAutomatic) {
    constexpr uint32_t ownFrames = 2;    /* in which the sign may be from the menu */
    constexpr uint32_t waitFrames = 3;   /* paced ones, for the sign after a pull */
    constexpr uint32_t repeatFrames = 4;
    constexpr uint32_t sameFrames = 8;   /* paced ones, in which the sign is still for the pull that counted already */
    const bool isPulled = isReady && playerShots.isTriggerPulled();
    const bool isNewPull = isPulled && !isPulled_;
    const uint32_t passed = pacedFrames() - since_;
    const bool isSign = isPlayerShooting();
    /* It may stay for more than a frame, and then it is one shot, or the next ones of an automatic gun. */
    const bool isNewSign = isSign && (!wasSign_ || (isAutomatic && passed >= repeatFrames)) && frameNumber() - last_ > ownFrames;
    wasSign_ = isSign;
    isPulled_ = isPulled;
    if (isNewSign) {
        if (!saysSign_) {
            saysSign_ = true;
            log(doTasksFollowScript() ? "silent aim: the game's sign for a shot can be seen, with a look after its script"
                                      : "silent aim: the game's sign for a shot can be seen");
        }
        const bool isKnownShot = hasCounted_ && passed <= sameFrames;
        trust_ = fullTrust;
        isWaiting_ = hasCounted_ = false;
        since_ = pacedFrames();
        last_ = frameNumber();
        return isKnownShot ? None : Sign;
    }
    if (isNewPull) {
        isWaiting_ = true;
        since_ = pacedFrames();
    }
    /* When some shots in a row had no sign, there is nothing to wait for any more. */
    if (isWaiting_ && (pacedFrames() - since_ >= waitFrames || (trust_ == 0 && tries_ == 0))) {
        isWaiting_ = false;
        if (trust_ > 0) {
            trust_--;
            tries_ = fullTries;
            return None;
        }
        tries_ = tries_ > 0 ? tries_ - 1 : 0;
        if (!saysTrigger_) {
            saysTrigger_ = true;
            log("silent aim: no sign for a shot so far, so the trigger counts");
        }
        return countTrigger();
    }
    if (!isWaiting_ && isPulled && isAutomatic && trust_ == 0 && passed >= repeatFrames) {
        return countTrigger();
    }
    return None;
}

ShotWatch::How ShotWatch::countTrigger() {
    hasCounted_ = true;
    since_ = pacedFrames();
    last_ = frameNumber();
    return Trigger;
}

void ShotWatch::expectOwn() {
    last_ = frameNumber();
}

void PlayerShots::begin() {
    if (hasBegun_ && frame_ == frameNumber()) {
        return;
    }
    hasBegun_ = true;
    frame_ = frameNumber();
    hasShot_ = hasRay_ = hasHit_ = false;
    how_ = ShotWatch::None;
    const Player player = Player::current();
    weapon_ = player.inventory().currentWeapon();
    isAiming_ = padInput().isHeld(buttons::l2) && player.isAlive() &&
                !(player.vehicle() && menu::natives::pedSeat.call<int32_t>(player) == seats::driver);
    isReady_ = isAiming_ && canShoot(weapon_) && !isMenuOpen();
}

bool PlayerShots::isAiming() {
    begin();
    return isAiming_;
}

bool PlayerShots::isReady() {
    begin();
    return isReady_;
}

Weapon PlayerShots::weapon() {
    begin();
    return weapon_;
}

/* Rapid fire adds shots between those of the gun, which bring all that a shot of the gun does. */
ShotWatch::How PlayerShots::now() {
    constexpr uint32_t framesBetween = 3; /* paced ones */
    begin();
    if (hasShot_) {
        return how_;
    }
    hasShot_ = true;
    how_ = watch_.update(isReady_, isAutomatic(weapon_));
    if (how_ == ShotWatch::None && rapidFire && isReady_ && isForManyShots(weapon_) && padInput().isHeld(buttons::r2) &&
        pacedFrames() - lastExtra_ >= framesBetween) {
        lastExtra_ = pacedFrames();
        watch_.expectOwn();
        how_ = ShotWatch::Extra;
    }
    return how_;
}

const RayEnd *PlayerShots::crosshair() {
    constexpr float reach = 300.0F; /* metres */
    begin();
    if (!hasRay_) {
        hasRay_ = true;
        isRayKnown_ = cameraRay(reach, ray_);
    }
    return isRayKnown_ ? &ray_ : nullptr;
}

void PlayerShots::shotAt(const ShotHit &hit) {
    begin();
    hit_ = hit;
    hasHit_ = true;
    if (how_ == ShotWatch::None) { /* not a shot of the gun */
        hasShot_ = true;
        how_ = ShotWatch::Extra;
        watch_.expectOwn();
    }
}

void PlayerShots::pullTrigger() {
    pretendButtons(buttons::r2);
    pulledUntil_ = frameNumber() + 1;
}

bool PlayerShots::isTriggerPulled() const {
    return padInput().isHeld(buttons::r2) || (pulledUntil_ != 0 && pulledUntil_ - frameNumber() <= 1);
}

bool PlayerShots::wasShotAt() {
    begin();
    return hasHit_;
}

bool PlayerShots::findHit(ShotHit &hit) {
    if (wasShotAt()) {
        hit = hit_;
        return true;
    }
    const RayEnd *const end = crosshair();
    if (!end || !end->hit) {
        return false;
    }
    hit = {.entity = end->entity, .place = end->position};
    return true;
}

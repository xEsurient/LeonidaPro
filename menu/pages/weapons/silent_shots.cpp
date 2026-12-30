#include "weapons/silent_shots.hpp"

#include "player/player.hpp"
#include "weapons/aim_targets.hpp"
#include "weapons/weapons.hpp"

using namespace ol;

namespace {

/* A gun that the list does not have, such as one of a later version, counts too. */
bool canShoot(Weapon weapon) {
    return weapon != Weapon::None && (isGun(weapon) || !infoOf(weapon));
}

bool isAutomatic(Weapon weapon) {
    const WeaponInfo *const info = infoOf(weapon);
    return info && (info->kind == WeaponKind::SubmachineGun || info->kind == WeaponKind::AssaultRifle ||
                    info->kind == WeaponKind::MachineGun);
}

void logShot(LogLines &lines, ShotWatch::How how, bool knocksDown, Weapon weapon, const Target *target, int32_t health) {
    if (!lines.take()) {
        return;
    }
    char text[200];
    TextWriter line(text);
    line.append("silent aim: shot by the ", how == ShotWatch::Sign ? "sign" : "trigger", ", ")
        .append(knocksDown ? "knock down" : "hit", ", weapon ", Hex{static_cast<uint32_t>(weapon)}, ": ");
    if (target) {
        line.append(target->aimsAtRide ? "vehicle " : "person ", static_cast<int32_t>(target->distance), " m away, health ")
            .append(health);
    } else {
        line.append("no target that can be seen near the crosshair");
    }
    log(text);
}

} // namespace

bool LogLines::take() {
    constexpr int32_t most = 40;
    constexpr uint32_t between = 30; /* a second */
    if (taken_ >= most || (taken_ > 0 && pacedFrames() - last_ < between)) {
        return false;
    }
    taken_++;
    last_ = pacedFrames();
    return true;
}

/* The bullet of the menu may bring the sign too, a frame later. So right after a shot the sign says nothing. */
ShotWatch::How ShotWatch::update(bool isReady, bool isAutomatic) {
    constexpr uint32_t ownFrames = 2;    /* in which the sign may be from the menu */
    constexpr uint32_t waitFrames = 3;   /* paced ones, for the sign after a pull */
    constexpr uint32_t repeatFrames = 4;
    const bool isPulled = isReady && padInput().isHeld(buttons::r2);
    const bool isNewPull = isPulled && !isPulled_;
    isPulled_ = isPulled;
    if (isNewPull) {
        isWaiting_ = true;
        since_ = pacedFrames();
    }
    if (isPlayerShooting() && frameNumber() - last_ > ownFrames) {
        if (!saysSign_) {
            saysSign_ = true;
            log("silent aim: the game's sign for a shot can be seen");
        }
        trust_ = fullTrust;
        isWaiting_ = false;
        last_ = frameNumber();
        return Sign;
    }
    const uint32_t waited = pacedFrames() - since_;
    if (isWaiting_ && waited >= waitFrames) {
        isWaiting_ = false;
        if (trust_ > 0) {
            trust_--;
            return None;
        }
        if (!saysTrigger_) {
            saysTrigger_ = true;
            log("silent aim: no sign for a shot after a pull of the trigger, so the trigger counts");
        }
        since_ = pacedFrames();
        last_ = frameNumber();
        return Trigger;
    }
    if (!isWaiting_ && isPulled && isAutomatic && trust_ == 0 && waited >= repeatFrames) {
        since_ = pacedFrames();
        last_ = frameNumber();
        return Trigger;
    }
    return None;
}

/* The bullet starts close to the target, so nothing is in the way. */
void SilentShots::shoot(bool knocksDown, float widest, bool isAiming) {
    constexpr int32_t damage = 50;
    constexpr float before = 1.0F; /* metres */
    constexpr float beyond = 0.5F;
    const Weapon weapon = Player::current().inventory().currentWeapon();
    const bool isArmed = canShoot(weapon);
    const ShotWatch::How how = watch_.update(isArmed && isAiming && !isMenuOpen(), isAutomatic(weapon));
    if (how == ShotWatch::None || !isArmed) {
        return;
    }
    static TargetList around;
    const Gaze gaze = Gaze::now();
    const Target *const target = around.findNow(gaze, widest);
    logShot(shotLines_, how, knocksDown, weapon, target, target ? target->person.health() : 0);
    if (!target) {
        return;
    }
    if (knocksDown && !target->aimsAtRide) {
        bracePlayer();
        topple_.start(target->person);
        remember(target->person, 0, true);
        return;
    }
    if (!target->aimsAtRide) {
        remember(target->person, damage, false);
    }
    const Vec3 way = (target->point - gaze.place()).normalized();
    fireBullet(target->point - (way * before), target->point + (way * beyond), weapon, damage);
}

void SilentShots::remember(const Person &person, int32_t damage, bool isKnock) {
    for (Hit &hit : hits_) {
        if (hit.person == person && hit.isKnock == isKnock) {
            hit.damage += damage;
            return;
        }
    }
    hits_.add({.person = person, .health = person.health(), .damage = damage, .since = pacedFrames(), .isKnock = isKnock});
}

void SilentShots::update() {
    constexpr uint32_t untilHurt = 8; /* paced frames */
    constexpr uint32_t untilDown = 45; /* more than all jets take */
    topple_.update();
    for (int32_t i = hits_.size() - 1; i >= 0; i--) {
        if (pacedFrames() - hits_[i].since >= (hits_[i].isKnock ? untilDown : untilHurt)) {
            const Hit hit = hits_[i];
            hits_.remove(i);
            hit.finish(endLines_);
        }
    }
}

/* When the bullet or the jets did nothing, it is done in another way. Whom the game protects stays unhurt. */
void SilentShots::Hit::finish(LogLines &lines) const {
    if (!person) {
        return;
    }
    const int32_t now = person.health();
    const char *end = "it worked";
    if (now > 0 && isKnock && (menu::natives::pedIsDown.call<uint32_t>(person) & 1U) == 0) {
        constexpr float force = 8.0F; /* metres per second */
        const Vec3 away = (person.position() - Player::current().position()).horizontal().normalized();
        end = "still stood";
        if (areKnown(needs<Entity::velocityNeeds>)) {
            end = "still stood, so pushed away";
            person.push(away + Vec3{.z = 0.5F}, force);
        }
    } else if (now >= health && now > 0 && !isKnock) {
        const bool canBeHurt = areKnown(needs<menu::natives::entityVulnerable, natives::entitySetHealth>) &&
                               menu::natives::entityVulnerable.call<bool>(person);
        end = canBeHurt ? "not hurt by the bullet, so the health was lowered" : "not hurt, as the game protects them";
        if (canBeHurt) {
            person.setHealth(now - damage);
        }
    }
    if (lines.take()) {
        char text[200];
        log(TextWriter(text)
                .append("silent aim: ", isKnock ? "knock down" : "hit", ", health ", health, " before and ", now, " after: ")
                .append(end)
                .text());
    }
}

void SilentShots::forget() {
    topple_.forget();
    hits_.clear();
    watch_ = {};
    shotLines_ = endLines_ = {};
}

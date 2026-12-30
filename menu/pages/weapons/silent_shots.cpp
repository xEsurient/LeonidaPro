#include "weapons/silent_shots.hpp"

#include "common/common.hpp"
#include "player/player.hpp"
#include "weapons/aim_targets.hpp"
#include "weapons/weapons.hpp"

using namespace ol;

namespace {

/* What one shot takes from a person, who has 100 to 200. Strong guns take more, as they do by themselves. */
int32_t damageOf(Weapon weapon) {
    constexpr int32_t most = 150;
    constexpr int32_t strong = 100;
    constexpr int32_t usual = 50;
    const WeaponInfo *const info = infoOf(weapon);
    if (info && info->kind == WeaponKind::SniperRifle) {
        return most;
    }
    return info && info->kind == WeaponKind::Shotgun ? strong : usual;
}

void logShot(LogLines &lines, ShotWatch::How how, bool knocksDown, Weapon weapon, const Target *target, int32_t health) {
    if (!lines.take()) {
        return;
    }
    char text[200];
    TextWriter line(text);
    line.append("silent aim: shot by the ", how == ShotWatch::Sign ? "sign" : (how == ShotWatch::Extra ? "menu" : "trigger"), ", ")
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

void SilentShots::shoot(bool knocksDown, float widest) {
    const ShotWatch::How how = playerShots.now();
    const Weapon weapon = playerShots.weapon();
    if (how == ShotWatch::None || !playerShots.isAiming() || !canShoot(weapon) || (knocksDown && how == ShotWatch::Extra)) {
        return;
    }
    static TargetList around;
    const Target *const target = around.findNow(Gaze::now(), widest);
    logShot(shotLines_, how, knocksDown, weapon, target, target ? target->person.health() : 0);
    if (!target) {
        return;
    }
    if (knocksDown && !target->aimsAtRide) {
        bracePlayer();
        topple_.start(target->person);
        remember(target->person, 0, true);
        playerShots.shotAt({.entity = target->person, .place = target->point});
        return;
    }
    hit(target->person, target->aimsAtRide ? target->ride : Vehicle(), target->point);
}

/* The bullet starts close to the target, so nothing is in the way. */
void SilentShots::hit(const Person &person, const Vehicle &ride, const Vec3 &point) {
    const int32_t damage = damageOf(playerShots.weapon());
    constexpr float before = 1.0F; /* metres */
    constexpr float beyond = 0.5F;
    playerShots.shotAt({.entity = ride ? Entity(ride) : Entity(person), .place = point});
    if (!ride && sleepBullets && !isPartOfMission(person)) {
        return; /* they only fall asleep: see bullets.cpp */
    }
    if (!ride) {
        remember(person, damage, false);
    }
    const Vec3 way = (point - cameraPosition()).normalized();
    fireBullet(point - (way * before), point + (way * beyond), playerShots.weapon(), damage);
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
    constexpr uint32_t untilHurt = 4; /* paced frames */
    constexpr uint32_t untilDown = 45; /* more than all jets take */
    topple_.update();
    for (int32_t i = hits_.size() - 1; i >= 0; i--) {
        const uint32_t passed = pacedFrames() - hits_[i].since;
        if (passed >= (hits_[i].isKnock ? untilDown : untilHurt) || (passed > 0 && hits_[i].isHurtEnough())) {
            const Hit hit = hits_[i];
            hits_.remove(i);
            hit.finish(endLines_);
        }
    }
}

bool SilentShots::Hit::isHurtEnough() const {
    return !isKnock && person && person.health() <= health - damage;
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
    } else if (now > health - damage && now > 0 && !isKnock) {
        const bool canBeHurt = areKnown(needs<menu::natives::entityVulnerable, natives::entitySetHealth>) &&
                               menu::natives::entityVulnerable.call<bool>(person);
        end = !canBeHurt      ? "not hurt, as the game protects them"
              : now >= health ? "not hurt by the bullet, so the health was lowered"
                              : "hurt only a little, so the health was lowered";
        if (canBeHurt && oneShotKill) {
            person.kill();
        } else if (canBeHurt) {
            person.setHealth(health - damage);
        }
    }
    if (lines.take()) {
        char text[200];
        log(TextWriter(text)
                .append("silent aim: ", isKnock ? "knock down" : "hit", ", health ", health, " before and ", now, " after: ")
                .append(end, ", after ", static_cast<int32_t>(pacedFrames() - since), " frames")
                .text());
    }
}

void SilentShots::forget() {
    topple_.forget();
    hits_.clear();
    shotLines_ = endLines_ = {};
}

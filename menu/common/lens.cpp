#include "common/lens.hpp"

using namespace ol;

namespace {

constexpr float nearest = 0.1F; /* metres in front of the camera */
constexpr float farSquare = 200.0F; /* metres; places near by are not exact enough far from the middle of the map */

float sizeOf(float number) {
    return __builtin_fabsf(number);
}

} // namespace

Vec3 crossOf(const Vec3 &a, const Vec3 &b) {
    return {.x = (a.y * b.z) - (a.z * b.y), .y = (a.z * b.x) - (a.x * b.z), .z = (a.x * b.y) - (a.y * b.x)};
}

bool Lens::update() {
    constexpr float steep = 0.99F;
    constexpr float leastPart = 0.2F; /* of the screen, between the places */
    constexpr float narrowest = 0.004F;
    camera_ = cameraPosition();
    camera_.w = 0.0F;
    forward_ = cameraForward();
    if (forward_.lengthSquared() < 0.5F) {
        return false;
    }
    const Vec3 side = sizeOf(forward_.z) < steep ? Vec3{.z = 1.0F} : Vec3{.y = 1.0F};
    right_ = crossOf(forward_, side).normalized();
    up_ = crossOf(right_, forward_);
    /* With a scope the picture shows less, so the places have to be closer together. */
    for (; slope_ > narrowest; slope_ *= 0.5F) {
        if (solve(slope_)) {
            isExact_ = isRight(slope_) || (moveToPicture() && isRight(slope_));
            if (heightOf(2.0F * slope_, 1.0F) < leastPart && slope_ < widest) {
                slope_ *= 2.0F; /* for the next frame */
            }
            return true;
        }
    }
    slope_ = widest;
    return false;
}

/* Four corners of a square far ahead: where they are on the screen says where everything else is (Heckbert, 1989). */
bool Lens::solve(float slope) {
    constexpr float ahead = farSquare;
    const Vec3 middle = camera_ + (forward_ * ahead);
    const Vec3 right = right_ * (ahead * slope);
    const Vec3 up = up_ * (ahead * slope);
    ScreenPoint p[4];
    if (!findPoint(middle - right - up, p[0]) || !findPoint(middle + right - up, p[1]) ||
        !findPoint(middle + right + up, p[2]) || !findPoint(middle - right + up, p[3])) {
        return false;
    }
    const ScreenPoint a = {.x = p[1].x - p[2].x, .y = p[1].y - p[2].y};
    const ScreenPoint b = {.x = p[3].x - p[2].x, .y = p[3].y - p[2].y};
    const ScreenPoint sum = {.x = p[0].x - p[1].x + p[2].x - p[3].x, .y = p[0].y - p[1].y + p[2].y - p[3].y};
    const float size = (a.x * b.y) - (b.x * a.y);
    if (sizeOf(size) < 1e-9F) {
        return false;
    }
    const float g = ((sum.x * b.y) - (b.x * sum.y)) / size;
    const float h = ((a.x * sum.y) - (sum.x * a.y)) / size;
    const Vec3 x = {.x = p[1].x - p[0].x + (g * p[1].x), .y = p[3].x - p[0].x + (h * p[3].x), .z = p[0].x};
    const Vec3 y = {.x = p[1].y - p[0].y + (g * p[1].y), .y = p[3].y - p[0].y + (h * p[3].y), .z = p[0].y};
    /* From the square, which goes from 0 to 1, to metres. */
    const auto toMetres = [slope](const Vec3 &row) {
        return Vec3{.x = row.x, .y = row.y, .z = slope * (row.x + row.y + (2.0F * row.z))} * (0.5F / slope);
    };
    across_ = toMetres(x);
    down_ = toMetres(y);
    divisor_ = toMetres({.x = g, .y = h, .z = 1.0F});
    middle_ = Vec3{.x = across_.z, .y = down_.z, .z = divisor_.z} * ahead;
    const float width = p[3].x - p[0].x;
    const float height = p[3].y - p[0].y;
    const float stretched = width * stageWidth / stageHeight; /* of a camera that is tilted to the side */
    scale_ = __builtin_sqrtf((stretched * stretched) + (height * height)) / (2.0F * slope);
    return true;
}

/* Metres to the places near by. With a scope they are further away, or a step of the camera would move them off the screen. */
float Lens::nearSquare() const {
    constexpr float usual = 8.0F;
    return clamp(usual * widest / slope_, usual, farSquare * 0.5F);
}

/* One of them. The two numbers are slopes. */
Vec3 Lens::nearPlace(float right, float up) const {
    const float ahead = nearSquare();
    return camera_ + (forward_ * ahead) + (right_ * (ahead * right)) + (up_ * (ahead * up));
}

/* The camera of the picture may already be somewhere else than the game says, as when it moves quickly. Two places near by
 * tell where: each gives two equations for the last three numbers of the projection, which were taken as 0 so far. */
bool Lens::moveToPicture() {
    constexpr float smallest = 1e-6F;
    const Vec3 slopes[] = {{.x = slope_ * 0.8F, .y = -slope_ * 0.6F}, {.x = -slope_ * 0.7F, .y = slope_ * 0.5F}};
    const float ahead = nearSquare();
    const float share = ahead / farSquare;
    /* In the middle of all: the sums of the least squares, for `shift` = (x, y, divisor). */
    float a = 0.0F;
    float b = 0.0F;
    float c = 0.0F;
    Vec3 sum;
    for (const Vec3 &slope : slopes) {
        ScreenPoint asked;
        if (!findPoint(nearPlace(slope.x, slope.y), asked)) {
            return false;
        }
        const Vec3 way = {.x = slope.x * ahead, .y = slope.y * ahead};
        const Vec3 found = {.x = across_.dot(way) + (middle_.x * share),
                            .y = down_.dot(way) + (middle_.y * share),
                            .z = divisor_.dot(way) + (middle_.z * share)};
        const float missX = (asked.x * found.z) - found.x; /* = shift.x - asked.x * shift.z */
        const float missY = (asked.y * found.z) - found.y;
        a += asked.x;
        b += asked.y;
        c += (asked.x * asked.x) + (asked.y * asked.y);
        sum += {.x = missX, .y = missY, .z = -(asked.x * missX) - (asked.y * missY)};
    }
    /* [2 0 -a; 0 2 -b; -a -b c] * shift = sum */
    const float size = c - ((a * a) + (b * b)) * 0.5F;
    if (sizeOf(size) < smallest) {
        return false;
    }
    const float divisor = (sum.z + ((a * sum.x) + (b * sum.y)) * 0.5F) / size;
    const Vec3 shift = Vec3{.x = (sum.x + (a * divisor)) * 0.5F, .y = (sum.y + (b * divisor)) * 0.5F, .z = divisor} *
                       (1.0F / (1.0F - share));
    /* What the far square says about "forward" had the shift in it. */
    const float metre = 1.0F / farSquare;
    across_.z = (middle_.x - shift.x) * metre;
    down_.z = (middle_.y - shift.y) * metre;
    divisor_.z = (middle_.z - shift.z) * metre;
    /* The camera is the place where all three are 0. */
    const Vec3 rest = crossOf(down_, divisor_);
    const float whole = across_.dot(rest);
    if (sizeOf(whole) < 1e-12F) {
        return false;
    }
    const Vec3 step = ((rest * shift.x) + (crossOf(divisor_, across_) * shift.y) + (crossOf(across_, down_) * shift.z)) *
                      (-1.0F / whole);
    constexpr float farthest = 20.0F; /* metres; more is another picture */
    if (!(step.lengthSquared() < farthest * farthest)) {
        return false;
    }
    camera_ += (right_ * step.x) + (up_ * step.y) + (forward_ * step.z);
    return true;
}

/* One place near by, which is off when the position of the camera is that of another frame. */
bool Lens::isRight(float slope) const {
    constexpr float most = 0.004F; /* of the screen */
    const Vec3 place = nearPlace(slope * 0.8F, -slope * 0.6F);
    ScreenPoint asked;
    ScreenPoint worked;
    return findPoint(place, asked) && work(place, worked) && sizeOf(asked.x - worked.x) < most &&
           sizeOf(asked.y - worked.y) < most;
}

bool Lens::work(const Vec3 &place, ScreenPoint &point) const {
    return workWay(place - camera_, point);
}

bool Lens::workWay(const Vec3 &way, ScreenPoint &point) const {
    const Vec3 parts = {.x = way.dot(right_), .y = way.dot(up_), .z = way.dot(forward_)};
    const float divisor = divisor_.dot(parts);
    if (parts.z < nearest || divisor < nearest * 0.5F) {
        return false;
    }
    point = {.x = across_.dot(parts) / divisor, .y = down_.dot(parts) / divisor};
    return true;
}

bool Lens::find(const Vec3 &place, ScreenPoint &point) const {
    return isExact_ ? work(place, point) : findPoint(place, point);
}

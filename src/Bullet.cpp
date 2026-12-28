#include "Bullet.h"

namespace tb {

void BulletPool::Clear() {
    for (auto& b : bullets_) {
        b = Bullet{};
    }
}

Bullet* BulletPool::Spawn(Vec2 pos, Direction dir, int ownerId, int team,
                          int damage, bool piercing, int bouncesLeft) {
    for (auto& b : bullets_) {
        if (!b.active) {
            b = Bullet{};
            b.active = true;
            b.pos = pos;
            b.dir = dir;
            b.ownerId = ownerId;
            b.team = team;
            b.speed = 360.0f;
            b.radius = 3.0f;
            b.damage = damage;
            b.piercing = piercing;
            b.bouncesLeft = bouncesLeft;
            return &b;
        }
    }
    return nullptr;
}

int BulletPool::ActiveCountForOwner(int ownerId) const {
    int n = 0;
    for (const auto& b : bullets_) {
        if (b.active && b.ownerId == ownerId) ++n;
    }
    return n;
}

int BulletPool::ActiveDirectCountForOwner(int ownerId) const {
    int n = 0;
    for (const auto& b : bullets_) {
        if (b.active && b.ownerId == ownerId && !b.reflected) ++n;
    }
    return n;
}

int BulletPool::ActiveCount() const {
    int n = 0;
    for (const auto& b : bullets_) {
        if (b.active) ++n;
    }
    return n;
}

} // namespace tb
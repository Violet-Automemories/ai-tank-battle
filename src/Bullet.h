#pragma once

#include "Types.h"
#include <array>

namespace tb {

struct Bullet {
    bool active = false;
    Vec2 pos;
    Direction dir = Direction::Up;
    int ownerId = -1;
    int team = -1;
    float speed = 360.0f;   // 像素/秒
    float radius = 3.0f;
    int damage = 25;
    bool piercing = false;  // 穿甲弹：50 伤害，贯穿砖墙/内层钢墙
    int bouncesLeft = 0;    // 还可以反弹的次数（仅内部钢墙反弹，边界钢墙不反弹）
    bool reflected = false; // 已经反弹过：可以误伤发射者
};

// 固定容量子弹对象池：避免运行中频繁 new/delete
class BulletPool {
public:
    static constexpr int CAPACITY = 64;

    BulletPool() = default;

    void Clear();

    // 从池中找一个空闲槽位发射子弹；池满时返回 nullptr
    Bullet* Spawn(Vec2 pos, Direction dir, int ownerId, int team,
                  int damage = 25, bool piercing = false, int bouncesLeft = 0);

    int ActiveCountForOwner(int ownerId) const;
    // 只统计尚未反弹的直射子弹：反弹后的炮弹不占用“同时存在子弹数”，避免卡死开火
    int ActiveDirectCountForOwner(int ownerId) const;
    int ActiveCount() const;

    std::array<Bullet, CAPACITY>& Items() { return bullets_; }
    const std::array<Bullet, CAPACITY>& Items() const { return bullets_; }

private:
    std::array<Bullet, CAPACITY> bullets_{};
};

} // namespace tb
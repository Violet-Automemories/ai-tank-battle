#pragma once

#include "Types.h"
#include <array>

namespace tb {

// 360° 飞行的子弹：dir 为单位方向向量，撞到钢墙（包括四周边界）按法线反射
struct Bullet {
    bool active = false;
    Vec2 pos;
    Vec2 dir{1.0f, 0.0f};   // 单位方向向量（360°）
    int ownerId = -1;
    int team = -1;
    float speed = 380.0f;   // 像素/秒
    float radius = 3.2f;
    int damage = NORMAL_BULLET_DAMAGE;   // 1 格血
    int bouncesLeft = BULLET_MAX_BOUNCES; // 还能反弹的次数
    bool reflected = false; // 已经反弹过：可以误伤发射者（也会被敌方圆环壁垒反射）
};

// 激光技能的可视化折线（伤害在发射瞬间已即时结算）
struct LaserBeam {
    bool active = false;
    Vec2 points[8];         // 起点 + 最多 5 个反射点 + 终点
    int pointCount = 0;
    int ownerId = -1;
    int team = -1;
    float life = 0.38f;
    float maxLife = 0.38f;
};

// 固定容量子弹对象池：避免运行中频繁 new/delete
class BulletPool {
public:
    static constexpr int CAPACITY = 64;

    BulletPool() = default;

    void Clear();

    // 从池中找一个空闲槽位发射子弹；池满时返回 nullptr
    Bullet* Spawn(Vec2 pos, Vec2 dir, int ownerId, int team,
                  int damage = NORMAL_BULLET_DAMAGE,
                  int bouncesLeft = BULLET_MAX_BOUNCES);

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
#pragma once

#include "Map.h"
#include "TankTypes.h"
#include "Types.h"

namespace tb {

struct Tank {
    int id = 0;
    Team team = Team::Blue;
    TankType type = TankType::Striker;

    // 网格逻辑坐标 + 像素坐标（像素坐标用于渲染与子弹碰撞）
    int cellX = 0;
    int cellY = 0;
    Vec2 pos;

    Direction dir = Direction::Up;

    // 格子间的平滑移动状态
    bool moving = false;
    int nextCellX = 0;
    int nextCellY = 0;
    float moveT = 0.0f;        // 0..1
    float speed = 120.0f;      // 像素/秒

    int hp = 100;
    int maxHp = 100;
    bool alive = true;

    float fireCooldown = 0.0f;
    float fireInterval = 0.42f;
    int maxActiveBullets = 2;

    // ---------- 主动技能状态 ----------
    float skillCooldown = 0.0f;      // 剩余冷却（秒），0 表示可用
    float skillCooldownMax = 12.0f;
    float skillActiveTimer = 0.0f;   // 持续型技能剩余时间（护盾 / 速射）
    bool piercingArmed = false;      // 重炮：下一发是否为穿甲弹

    // ---------- 视觉反馈 ----------
    float hitFlash = 0.0f;
    float dashFxTimer = 0.0f;
    Vec2 dashFrom;

    int shotsFired = 0;
    int hits = 0;

    void Reset(int newId, Team newTeam, int cx, int cy, Direction d,
               TankType newType = TankType::Striker);

    static Vec2 CellCenter(int cx, int cy);
    void SnapToCell();

    // 该坦克当前占据的格子（移动中也算上目标格，避免两车相撞）
    bool OccupiesCell(int cx, int cy) const;

    RectF Bounds() const;

    // 当前生效的射击参数（速射技能会临时改变）
    float CurrentFireInterval() const;
    int CurrentMaxActiveBullets() const;
    bool IsShielded() const { return type == TankType::Guardian && skillActiveTimer > 0.0f; }
    bool IsRapidFire() const { return type == TankType::Striker && skillActiveTimer > 0.0f; }

    // 更新冷却与移动。hasMove/moveDir 是本帧的控制意图。
    void Update(float dt, const Map& map, const Tank& other,
                bool hasMove, Direction moveDir);

    void TakeDamage(int damage);
};

} // namespace tb
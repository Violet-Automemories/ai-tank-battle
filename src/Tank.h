#pragma once

#include "Map.h"
#include "TankTypes.h"
#include "Types.h"

#include <vector>

namespace tb {

// 时间回溯用的位置采样点
struct RewindSample {
    float time = 0.0f;
    int cellX = 0;
    int cellY = 0;
};

struct Tank {
    int id = 0;
    Team team = Team::Blue;
    TankType type = TankType::Striker;

    // 网格逻辑坐标 + 像素坐标（像素坐标用于渲染与子弹碰撞）
    int cellX = 0;
    int cellY = 0;
    Vec2 pos;

    Direction dir = Direction::Up;   // 车身朝向（四向移动用）
    float aimAngle = -kPi * 0.5f;    // 炮塔角度（360°，0=右，pi/2=下），与移动方向独立

    // 格子间的平滑移动状态
    bool moving = false;
    int nextCellX = 0;
    int nextCellY = 0;
    float moveT = 0.0f;        // 0..1
    float speed = 120.0f;      // 像素/秒

    int hp = 4;                // 血量按“格”计（普通子弹 1，激光 2）
    int maxHp = 4;
    bool alive = true;

    float fireCooldown = 0.0f;
    float fireInterval = 0.42f;
    int maxActiveBullets = 2;

    // ---------- 主动技能状态 ----------
    float skillCooldown = 0.0f;      // 剩余冷却（秒），0 表示可用
    float skillCooldownMax = 12.0f;
    float skillActiveTimer = 0.0f;   // 持续型技能剩余时间（速射 / 壁垒）

    // ---------- 时间回溯历史 ----------
    std::vector<RewindSample> history;
    float historyClock = 0.0f;       // 本局存活计时（秒）
    float historySampleTimer = 0.0f;

    // ---------- 视觉反馈 ----------
    float hitFlash = 0.0f;
    float rewindFxTimer = 0.0f;
    Vec2 rewindFrom;

    int shotsFired = 0;
    int hits = 0;

    void Reset(int newId, Team newTeam, int cx, int cy, Direction d,
               TankType newType = TankType::Striker);

    static Vec2 CellCenter(int cx, int cy);
    void SnapToCell();

    // 该坦克当前占据的格子（移动中也算上目标格，避免两车相撞）
    bool OccupiesCell(int cx, int cy) const;

    RectF Bounds() const;

    Vec2 AimDir() const { return {std::cos(aimAngle), std::sin(aimAngle)}; }

    // 当前生效的射击参数（速射技能会临时改变）
    float CurrentFireInterval() const;
    int CurrentMaxActiveBullets() const;
    bool IsRapidFire() const { return type == TankType::Striker && skillActiveTimer > 0.0f; }
    bool HasBarrier() const { return type == TankType::Bulwark && skillActiveTimer > 0.0f; }

    // 更新冷却、记录回溯历史与移动。hasMove/moveDir 是本帧的移动意图。
    void Update(float dt, const Map& map, const Tank& other,
                bool hasMove, Direction moveDir);

    void TakeDamage(int damage);
};

} // namespace tb
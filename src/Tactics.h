#pragma once

#include "Types.h"

namespace tb {

class Game;

// 命中类型（用于 AI 判断瞄准目标）
enum class RayKind {
    Clear = 0,
    Brick,
    Steel,
    EnemyTank,
    EnemyBase,
    OwnBase
};

// 从 pointA 指向 pointB 的方位角（弧度，0=右，pi/2=下；值域 [-pi, pi]）
float BearingRadians(Vec2 from, Vec2 to);

// 方位角转成 0..360 度（0=右/东，90=下/南，180=左/西，270=上/北）
float BearingDegrees(Vec2 from, Vec2 to);

// 从 from 到 to 做线段采样，判断中间是否被砖墙/钢墙/基地挡住（360° 瞄准用）
struct LineOfSight {
    bool clear = false;
    const char* blocker = "none";   // "brick" / "steel" / "base" / "out_of_bounds"
    float distancePx = 0.0f;        // 被挡住的位置距离起点的像素
};

// targetIsBase=true 且 (targetCellX,targetCellY) 指向敌方基地格时，基地本身不算阻挡
LineOfSight CheckLineOfSight(const Game& game, int shooterId, Vec2 target,
                             bool targetIsBase = false,
                             int targetCellX = -1, int targetCellY = -1);

// 找当前是否有清晰的直线射击目标：优先敌方基地（一发获胜），其次敌方坦克
bool FindBestShotAngle(const Game& game, int selfId, float& outAngleRad, RayKind& outKind);

// 最短路径建议（Dijkstra：空地 1，砖墙 6，钢墙/基地不可通行）
struct PathAdvice {
    bool reachable = false;
    int steps = 0;             // 路径总代价（含破砖代价）
    bool nextIsBrick = false;  // 第一步是否要打砖墙
    Direction firstDir = Direction::Up;
};

// 计算从 selfId 到目标格的最短路径第一步。
// stopAdjacent=true 时以“停在目标相邻格”为终点（用于攻击敌方基地）。
PathAdvice ComputePathAdvice(const Game& game, int selfId, int targetX, int targetY,
                             bool stopAdjacent);

} // namespace tb
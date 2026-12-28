#pragma once

#include <cmath>
#include <string>

namespace tb {

// ---------- 地图与窗口常量 ----------
constexpr int COLS = 25;
constexpr int ROWS = 19;
constexpr int TILE = 32;                 // 每个格子 32 像素
constexpr int MAP_W = COLS * TILE;       // 800
constexpr int MAP_H = ROWS * TILE;       // 608

constexpr int SCREEN_W = 1152;
constexpr int SCREEN_H = 640;
constexpr int MAP_ORIGIN_X = 16;
constexpr int MAP_ORIGIN_Y = 16;
constexpr int HUD_X = 832;
constexpr int HUD_Y = 16;
constexpr int HUD_W = 304;
constexpr int HUD_H = 608;

// ---------- 战斗数值 ----------
constexpr int BULLET_MAX_BOUNCES = 5;   // 普通子弹最多反弹次数（含四周边界钢墙）
constexpr int LASER_MAX_BOUNCES = 5;    // 激光最多反弹次数
constexpr int NORMAL_BULLET_DAMAGE = 1; // 普通子弹伤害：1 格血
constexpr int LASER_DAMAGE = 2;         // 激光伤害：2 格血

// ---------- 数学 ----------
constexpr float kPi = 3.14159265358979323846f;
constexpr float kTwoPi = 6.28318530717958647692f;
constexpr float kDegToRad = kPi / 180.0f;
constexpr float kRadToDeg = 180.0f / kPi;

struct Vec2 {
    float x = 0.0f;
    float y = 0.0f;
};

inline Vec2 operator+(Vec2 a, Vec2 b) { return {a.x + b.x, a.y + b.y}; }
inline Vec2 operator-(Vec2 a, Vec2 b) { return {a.x - b.x, a.y - b.y}; }
inline Vec2 operator*(Vec2 a, float s) { return {a.x * s, a.y * s}; }

inline float Lerp(float a, float b, float t) { return a + (b - a) * t; }

inline Vec2 Lerp(Vec2 a, Vec2 b, float t) {
    return {Lerp(a.x, b.x, t), Lerp(a.y, b.y, t)};
}

inline float Length(Vec2 v) { return std::sqrt(v.x * v.x + v.y * v.y); }

inline Vec2 Normalize(Vec2 v) {
    float len = Length(v);
    if (len < 0.0001f) return {1.0f, 0.0f};
    return {v.x / len, v.y / len};
}

inline float NormalizeAngle(float angle) {
    return std::atan2(std::sin(angle), std::cos(angle));   // 归一化到 [-pi, pi]
}

inline float AngleDegrees(float radians) {
    float deg = radians * kRadToDeg;
    while (deg < 0.0f) deg += 360.0f;
    while (deg >= 360.0f) deg -= 360.0f;
    return deg;
}

struct RectF {
    float x = 0.0f;
    float y = 0.0f;
    float w = 0.0f;
    float h = 0.0f;
};

inline bool RectsOverlap(const RectF& a, const RectF& b) {
    return a.x < b.x + b.w && a.x + a.w > b.x &&
           a.y < b.y + b.h && a.y + a.h > b.y;
}

// ---------- 方向（车身四向移动用；炮塔瞄准用独立的 360° aimAngle） ----------
enum class Direction { Up = 0, Right = 1, Down = 2, Left = 3 };

inline int DirDx(Direction d) {
    switch (d) {
        case Direction::Right: return 1;
        case Direction::Left: return -1;
        default: return 0;
    }
}

inline int DirDy(Direction d) {
    switch (d) {
        case Direction::Down: return 1;
        case Direction::Up: return -1;
        default: return 0;
    }
}

inline float DirVecX(Direction d) { return static_cast<float>(DirDx(d)); }
inline float DirVecY(Direction d) { return static_cast<float>(DirDy(d)); }

inline float DirAngle(Direction d) {
    switch (d) {
        case Direction::Right: return 0.0f;
        case Direction::Down: return kPi * 0.5f;
        case Direction::Left: return kPi;
        default: return -kPi * 0.5f;   // Up
    }
}

inline Direction Opposite(Direction d) {
    switch (d) {
        case Direction::Up: return Direction::Down;
        case Direction::Down: return Direction::Up;
        case Direction::Left: return Direction::Right;
        default: return Direction::Left;
    }
}

inline const char* DirName(Direction d) {
    switch (d) {
        case Direction::Up: return "Up";
        case Direction::Right: return "Right";
        case Direction::Down: return "Down";
        default: return "Left";
    }
}

// ---------- 玩家输入 ----------
struct PlayerInput {
    bool hasMove = false;
    Direction moveDir = Direction::Up;

    // 炮塔瞄准：鼠标位置换算成角度（弧度，0=右，pi/2=下）
    bool hasAim = false;
    float aimAngle = -kPi * 0.5f;

    bool shoot = false;   // 左键 / 空格（移动中也能开火）
    bool skill = false;   // 主动技能（Q / 右键）
};

// ---------- AI 决策结果 ----------
// AI 输出"意图"（往哪走、炮塔瞄准角度、是否开火、是否放技能、原因），由 Game 校验并执行。
struct AiDecision {
    bool hasMove = false;
    Direction moveDir = Direction::Up;

    bool hasAim = false;
    float aimAngle = -kPi * 0.5f;   // 弧度，0=右，pi/2=下

    bool shoot = false;
    bool useSkill = false;
    std::string reason;
    std::string source;   // 决策来源，例如 "RuleAI-Red"

    bool SameAction(const AiDecision& o) const {
        if (hasMove != o.hasMove || (hasMove && moveDir != o.moveDir)) return false;
        if (hasAim != o.hasAim) return false;
        if (hasAim && std::fabs(NormalizeAngle(aimAngle - o.aimAngle)) > 0.03f) return false;
        return shoot == o.shoot && useSkill == o.useSkill && source == o.source;
    }
};

// ---------- 阵营 ----------
enum class Team { Blue = 0, Red = 1 };

inline const char* TeamName(Team t) {
    return t == Team::Blue ? "BLUE" : "RED";
}

} // namespace tb
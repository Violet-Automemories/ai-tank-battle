#pragma once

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

// ---------- 基础数学 ----------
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

// ---------- 方向 ----------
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
    bool shoot = false;
    bool skill = false;   // 主动技能（Q）
};

// ---------- AI 决策结果 ----------
// AI 只输出"意图"（往哪走、是否开火、是否放技能、原因），由 Game 负责校验和真正执行。
struct AiDecision {
    bool hasMove = false;
    Direction moveDir = Direction::Up;
    bool shoot = false;
    bool useSkill = false;
    std::string reason;
    std::string source;   // 决策来源，例如 "RuleAI-Red"

    bool SameAction(const AiDecision& o) const {
        return hasMove == o.hasMove && (!hasMove || moveDir == o.moveDir) &&
               shoot == o.shoot && useSkill == o.useSkill && source == o.source;
    }
};

// ---------- 阵营 ----------
enum class Team { Blue = 0, Red = 1 };

inline const char* TeamName(Team t) {
    return t == Team::Blue ? "BLUE" : "RED";
}

} // namespace tb
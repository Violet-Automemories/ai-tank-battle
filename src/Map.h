#pragma once

#include "Types.h"

namespace tb {

// 基地所在格子（蓝方在下、红方在上）
constexpr int BLUE_BASE_X = 12;
constexpr int BLUE_BASE_Y = 17;
constexpr int RED_BASE_X = 12;
constexpr int RED_BASE_Y = 1;

enum class Tile {
    Empty = 0,
    Brick,      // 砖墙：可被子弹摧毁
    Steel,      // 钢墙：不可摧毁
    BaseBlue,   // 蓝方基地
    BaseRed     // 红方基地
};

class Map {
public:
    Map();

    void Reset();

    bool InBounds(int x, int y) const;
    Tile Get(int x, int y) const;
    void Set(int x, int y, Tile t);

    // 坦克能否进入该格
    bool CanTankEnter(int x, int y) const;
    // 子弹是否会撞到该格
    bool BlocksBullet(int x, int y) const;
    // 该格是否为砖墙
    bool IsBrick(int x, int y) const;

    int BricksDestroyed() const { return bricksDestroyed_; }

private:
    void AddBrickRect(int x, int y, int w, int h);
    void AddSteelRect(int x, int y, int w, int h);
    // 中心对称（180°旋转）地添加，保证红蓝双方地图公平
    void AddBrickRectFair(int x, int y, int w, int h);
    void AddSteelRectFair(int x, int y, int w, int h);

    Tile grid_[ROWS][COLS];
    int bricksDestroyed_ = 0;
};

} // namespace tb
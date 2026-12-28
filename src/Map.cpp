#include "Map.h"

namespace tb {

Map::Map() {
    Reset();
}

void Map::Reset() {
    bricksDestroyed_ = 0;

    for (int y = 0; y < ROWS; ++y) {
        for (int x = 0; x < COLS; ++x) {
            grid_[y][x] = Tile::Empty;
        }
    }

    // 1. 外围钢墙边界
    for (int x = 0; x < COLS; ++x) {
        grid_[0][x] = Tile::Steel;
        grid_[ROWS - 1][x] = Tile::Steel;
    }
    for (int y = 0; y < ROWS; ++y) {
        grid_[y][0] = Tile::Steel;
        grid_[y][COLS - 1] = Tile::Steel;
    }

    // 2. 双方基地及砖墙保护壳
    grid_[RED_BASE_Y][RED_BASE_X] = Tile::BaseRed;
    AddBrickRect(RED_BASE_X - 1, RED_BASE_Y, 3, 1);
    AddBrickRect(RED_BASE_X - 1, RED_BASE_Y + 1, 3, 1);
    grid_[RED_BASE_Y][RED_BASE_X] = Tile::BaseRed; // 居中格保持基地

    grid_[BLUE_BASE_Y][BLUE_BASE_X] = Tile::BaseBlue;
    AddBrickRect(BLUE_BASE_X - 1, BLUE_BASE_Y, 3, 1);
    AddBrickRect(BLUE_BASE_X - 1, BLUE_BASE_Y - 1, 3, 1);
    grid_[BLUE_BASE_Y][BLUE_BASE_X] = Tile::BaseBlue;

    // 3. 中心对称的障碍物（180°旋转对称，双方距离和掩体完全一致）
    AddBrickRectFair(3, 4, 4, 2);    // 左上 / 右下 砖墙块
    AddBrickRectFair(8, 3, 2, 4);    // 中上偏左 / 中下偏右 竖墙
    AddBrickRectFair(9, 6, 3, 1);    // 中心附近横向砖墙
    AddSteelRectFair(4, 10, 2, 2);   // 左下 / 右上 钢块
    AddSteelRectFair(8, 8, 2, 1);    // 中心附近钢条
    AddSteelRectFair(12, 8, 1, 1);   // 中心钢柱（自身对称）
    AddBrickRectFair(15, 5, 2, 1);   // 右上偏中 小砖块

    // 4. 清理出生点周围区域，防止坦克被卡住
    const int spawns[2][2] = {{5, 16}, {19, 2}};
    for (int i = 0; i < 2; ++i) {
        int sx = spawns[i][0];
        int sy = spawns[i][1];
        for (int dy = -1; dy <= 1; ++dy) {
            for (int dx = -1; dx <= 1; ++dx) {
                int x = sx + dx;
                int y = sy + dy;
                if (InBounds(x, y) && grid_[y][x] != Tile::Steel &&
                    grid_[y][x] != Tile::BaseBlue && grid_[y][x] != Tile::BaseRed) {
                    grid_[y][x] = Tile::Empty;
                }
            }
        }
    }
}

void Map::AddBrickRect(int x, int y, int w, int h) {
    for (int dy = 0; dy < h; ++dy) {
        for (int dx = 0; dx < w; ++dx) {
            int cx = x + dx;
            int cy = y + dy;
            if (InBounds(cx, cy) && grid_[cy][cx] == Tile::Empty) {
                grid_[cy][cx] = Tile::Brick;
            }
        }
    }
}

void Map::AddSteelRect(int x, int y, int w, int h) {
    for (int dy = 0; dy < h; ++dy) {
        for (int dx = 0; dx < w; ++dx) {
            int cx = x + dx;
            int cy = y + dy;
            if (InBounds(cx, cy) && grid_[cy][cx] == Tile::Empty) {
                grid_[cy][cx] = Tile::Steel;
            }
        }
    }
}

void Map::AddBrickRectFair(int x, int y, int w, int h) {
    AddBrickRect(x, y, w, h);
    int rx = COLS - x - w;
    int ry = ROWS - y - h;
    AddBrickRect(rx, ry, w, h);
}

void Map::AddSteelRectFair(int x, int y, int w, int h) {
    AddSteelRect(x, y, w, h);
    int rx = COLS - x - w;
    int ry = ROWS - y - h;
    AddSteelRect(rx, ry, w, h);
}

bool Map::InBounds(int x, int y) const {
    return x >= 0 && x < COLS && y >= 0 && y < ROWS;
}

Tile Map::Get(int x, int y) const {
    if (!InBounds(x, y)) return Tile::Steel;
    return grid_[y][x];
}

void Map::Set(int x, int y, Tile t) {
    if (!InBounds(x, y)) return;
    if (grid_[y][x] == Tile::Brick && t == Tile::Empty) {
        ++bricksDestroyed_;
    }
    grid_[y][x] = t;
}

bool Map::CanTankEnter(int x, int y) const {
    if (!InBounds(x, y)) return false;
    Tile t = grid_[y][x];
    return t == Tile::Empty;
}

bool Map::BlocksBullet(int x, int y) const {
    if (!InBounds(x, y)) return true;
    return grid_[y][x] != Tile::Empty;
}

bool Map::IsBrick(int x, int y) const {
    return InBounds(x, y) && grid_[y][x] == Tile::Brick;
}

} // namespace tb
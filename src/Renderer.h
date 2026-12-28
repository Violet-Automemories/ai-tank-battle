#pragma once

#include "Game.h"

namespace tb {

// 负责所有 Raylib 绘制，不修改游戏状态。
class Renderer {
public:
    void Draw(const Game& game);

private:
    void DrawMap(const Game& game);
    void DrawTank(const Tank& tank);
    void DrawBullets(const Game& game);
    void DrawHud(const Game& game);
    void DrawOverlay(const Game& game);
};

} // namespace tb
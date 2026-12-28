#pragma once

#include "Game.h"
#include "TankTypes.h"

namespace tb {

struct MenuState {
    GameMode mode = GameMode::PlayerVsRule;
    TankType blueTank = TankType::Striker;
    TankType redTank = TankType::Striker;
};

// 开始界面：模式选择 + 蓝方/红方坦克选择 + 开始按钮
// 支持鼠标点击与回车/空格/数字键操作，不依赖快捷键。
class MenuController {
public:
    // 处理鼠标/键盘输入，返回 true 表示用户点击了开始或按了回车/空格
    bool Update(MenuState& state);

    // 绘制整个开始界面（内部负责 BeginDrawing/EndDrawing）
    void Draw(const MenuState& state) const;
};

} // namespace tb
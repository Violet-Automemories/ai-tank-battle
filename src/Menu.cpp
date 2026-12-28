#include "Menu.h"
#include "raylib.h"

#include <cmath>
#include <cstdio>
#include <string>

namespace tb {

namespace {

constexpr Color kBg      = {15, 18, 26, 255};
constexpr Color kPanel   = {26, 30, 42, 255};
constexpr Color kPanelHi = {36, 41, 57, 255};
constexpr Color kBorder  = {52, 62, 84, 255};
constexpr Color kText    = {232, 238, 248, 255};
constexpr Color kDim     = {140, 152, 172, 255};
constexpr Color kAccent  = {255, 204, 92, 255};
constexpr Color kBlue    = {70, 160, 255, 255};
constexpr Color kRed     = {255, 92, 92, 255};

struct ModeInfo {
    const char* title;
    const char* desc;
};

const ModeInfo kModes[5] = {
    {"PLAYER vs RULE AI",    "You drive the blue tank against a scripted bot"},
    {"RULE AI vs RULE AI",   "Watch two scripted bots fight each other"},
    {"PLAYER vs DEEPSEEK",   "You against a DeepSeek hybrid commander"},
    {"DEEPSEEK vs RULE AI",  "LLM commander vs scripted bot"},
    {"DEEPSEEK vs DEEPSEEK", "Two LLM commanders battle for the center"},
};

constexpr int kModeX = 44;
constexpr int kModeY = 166;
constexpr int kModeW = 530;
constexpr int kModeH = 66;
constexpr int kModeGap = 10;

constexpr int kTankX = 612;
constexpr int kTankY = 166;
constexpr int kTankW = 244;
constexpr int kTankH = 146;
constexpr int kTankGap = 12;

constexpr int kRivalY = 504;
constexpr int kRivalW = 118;
constexpr int kRivalH = 30;
constexpr int kRivalGap = 8;

constexpr int kStartX = 612;
constexpr int kStartY = 556;
constexpr int kStartW = 496;
constexpr int kStartH = 46;

RectF ModeRect(int i) {
    return {static_cast<float>(kModeX), static_cast<float>(kModeY + i * (kModeH + kModeGap)),
            static_cast<float>(kModeW), static_cast<float>(kModeH)};
}

RectF TankRect(int index) {
    const int col = index % 2;
    const int row = index / 2;
    return {static_cast<float>(kTankX + col * (kTankW + kTankGap)),
            static_cast<float>(kTankY + row * (kTankH + kTankGap)),
            static_cast<float>(kTankW), static_cast<float>(kTankH)};
}

RectF RivalRect(int index) {
    return {static_cast<float>(kTankX + index * (kRivalW + kRivalGap)),
            static_cast<float>(kRivalY), static_cast<float>(kRivalW), static_cast<float>(kRivalH)};
}

RectF StartRect() {
    return {static_cast<float>(kStartX), static_cast<float>(kStartY),
            static_cast<float>(kStartW), static_cast<float>(kStartH)};
}

bool Contains(const RectF& r, Vector2 p) {
    return p.x >= r.x && p.x <= r.x + r.w && p.y >= r.y && p.y <= r.y + r.h;
}

void DrawTextCentered(const char* text, float cx, int y, int fontSize, Color color) {
    int w = MeasureText(text, fontSize);
    DrawText(text, static_cast<int>(cx - w / 2.0f), y, fontSize, color);
}

Color MenuTypeColor(TankType type) {
    switch (type) {
        case TankType::Striker: return {242, 158, 64, 255};
        case TankType::Bulwark: return {86, 196, 150, 255};
        case TankType::Prism:   return {72, 196, 255, 255};
        case TankType::Chrono:  return {174, 116, 255, 255};
        default: return kText;
    }
}

void DrawTankIcon(float cx, float cy, TankType type) {
    Color color = MenuTypeColor(type);
    Vector2 center{cx, cy};
    switch (type) {
        case TankType::Striker: {
            DrawRectangle(static_cast<int>(cx - 10), static_cast<int>(cy - 9), 20, 18, color);
            DrawRectangleLines(static_cast<int>(cx - 10), static_cast<int>(cy - 9), 20, 18, {15, 18, 26, 255});
            DrawLineEx({cx - 4.5f, cy - 4}, {cx - 4.5f, cy - 17}, 2.4f, {235, 240, 250, 255});
            DrawLineEx({cx + 4.5f, cy - 4}, {cx + 4.5f, cy - 17}, 2.4f, {235, 240, 250, 255});
            DrawCircle(static_cast<int>(cx), static_cast<int>(cy), 4.0f, {240, 245, 252, 255});
            break;
        }
        case TankType::Bulwark: {
            DrawPoly(center, 6, 11.5f, 0.0f, color);
            DrawPolyLinesEx(center, 6, 11.5f, 0.0f, 1.5f, {15, 18, 26, 255});
            DrawLineEx({cx, cy}, {cx, cy - 16.0f}, 5.0f, {235, 240, 250, 255});
            DrawCircle(static_cast<int>(cx), static_cast<int>(cy), 4.0f, {240, 245, 252, 255});
            break;
        }
        case TankType::Prism: {
            DrawTriangle(Vector2{cx, cy - 14}, Vector2{cx - 11, cy + 9}, Vector2{cx + 11, cy + 9}, color);
            DrawLineEx({cx, cy}, {cx, cy - 19.0f}, 2.0f, {235, 240, 250, 255});
            DrawCircle(static_cast<int>(cx), static_cast<int>(cy + 1), 3.2f, {240, 245, 252, 255});
            break;
        }
        case TankType::Chrono: {
            DrawCircle(static_cast<int>(cx), static_cast<int>(cy), 9.5f, color);
            DrawCircleLines(static_cast<int>(cx), static_cast<int>(cy), 12.5f, {235, 238, 248, 255});
            DrawLineEx({cx, cy}, {cx, cy - 16.0f}, 2.4f, {235, 240, 250, 255});
            DrawCircle(static_cast<int>(cx), static_cast<int>(cy), 3.4f, {240, 245, 252, 255});
            break;
        }
        default:
            break;
    }
}

} // namespace

bool MenuController::Update(MenuState& state) {
    const Vector2 mouse = GetMousePosition();
    const bool clicked = IsMouseButtonPressed(MOUSE_LEFT_BUTTON);
    bool hovering = false;

    for (int i = 0; i < 5; ++i) {
        RectF r = ModeRect(i);
        if (Contains(r, mouse)) {
            hovering = true;
            if (clicked) state.mode = static_cast<GameMode>(i);
        }
    }

    for (int i = 0; i < TANK_TYPE_COUNT; ++i) {
        RectF r = TankRect(i);
        if (Contains(r, mouse)) {
            hovering = true;
            if (clicked) state.blueTank = static_cast<TankType>(i);
        }
        RectF rr = RivalRect(i);
        if (Contains(rr, mouse)) {
            hovering = true;
            if (clicked) state.redTank = static_cast<TankType>(i);
        }
    }

    bool start = false;
    if (Contains(StartRect(), mouse)) {
        hovering = true;
        if (clicked) start = true;
    }

    // 键盘辅助（不强制使用）：1-5 选模式，回车/空格开始
    if (IsKeyPressed(KEY_ONE)) state.mode = GameMode::PlayerVsRule;
    if (IsKeyPressed(KEY_TWO)) state.mode = GameMode::RuleVsRule;
    if (IsKeyPressed(KEY_THREE)) state.mode = GameMode::PlayerVsModel;
    if (IsKeyPressed(KEY_FOUR)) state.mode = GameMode::ModelVsRule;
    if (IsKeyPressed(KEY_FIVE)) state.mode = GameMode::ModelVsModel;
    if (IsKeyPressed(KEY_ENTER) || IsKeyPressed(KEY_KP_ENTER) || IsKeyPressed(KEY_SPACE)) {
        start = true;
    }

    SetMouseCursor(hovering ? MOUSE_CURSOR_POINTING_HAND : MOUSE_CURSOR_DEFAULT);
    return start;
}

void MenuController::Draw(const MenuState& state) const {
    BeginDrawing();
    ClearBackground(kBg);

    const Vector2 mouse = GetMousePosition();

    // 背景装饰：淡淡的网格
    for (int x = 0; x < SCREEN_W; x += 48) {
        DrawRectangle(x, 0, 1, SCREEN_H, {20, 24, 34, 255});
    }
    for (int y = 0; y < SCREEN_H; y += 48) {
        DrawRectangle(0, y, SCREEN_W, 1, {20, 24, 34, 255});
    }

    // 标题
    DrawText("AI TANK BATTLE", 42, 30, 46, kText);
    DrawText("C++17 / Raylib  |  DeepSeek Hybrid AI  |  360 AIM  |  PIP HP  |  5-BOUNCE RICOCHET",
             46, 88, 14, kDim);
    DrawRectangle(44, 114, 1064, 1, kBorder);

    // ---------- 左：模式 ----------
    DrawText("SELECT MODE", kModeX, 136, 14, kAccent);
    for (int i = 0; i < 5; ++i) {
        RectF r = ModeRect(i);
        const bool selected = (static_cast<int>(state.mode) == i);
        const bool hover = Contains(r, mouse);
        Color bg = selected ? Color{40, 46, 64, 255} : (hover ? kPanelHi : kPanel);
        Color border = selected ? kAccent : (hover ? Color{92, 104, 134, 255} : kBorder);
        DrawRectangle(static_cast<int>(r.x), static_cast<int>(r.y),
                      static_cast<int>(r.w), static_cast<int>(r.h), bg);
        DrawRectangleLinesEx({r.x, r.y, r.w, r.h}, selected ? 2.0f : 1.0f, border);

        std::string num = std::to_string(i + 1);
        DrawText(num.c_str(), static_cast<int>(r.x) + 16, static_cast<int>(r.y) + 18, 26,
                 selected ? kAccent : kDim);
        DrawText(kModes[i].title, static_cast<int>(r.x) + 56, static_cast<int>(r.y) + 12, 20,
                 selected ? kText : Color{205, 214, 230, 255});
        DrawText(kModes[i].desc, static_cast<int>(r.x) + 56, static_cast<int>(r.y) + 39, 10, kDim);
        if (selected) {
            const char* tag = "SELECTED";
            int tw = MeasureText(tag, 10);
            DrawText(tag, static_cast<int>(r.x + r.w) - tw - 14, static_cast<int>(r.y) + 12, 10, kAccent);
        }
    }

    // ---------- 右上：蓝方坦克 ----------
    DrawText("SELECT YOUR TANK (BLUE)", kTankX, 136, 14, kBlue);
    for (int i = 0; i < TANK_TYPE_COUNT; ++i) {
        RectF r = TankRect(i);
        const TankSpec& spec = GetTankSpecByIndex(i);
        const bool selected = (static_cast<int>(state.blueTank) == i);
        const bool hover = Contains(r, mouse);
        Color bg = selected ? Color{38, 46, 68, 255} : (hover ? kPanelHi : kPanel);
        Color border = selected ? kBlue : (hover ? Color{92, 104, 134, 255} : kBorder);
        DrawRectangle(static_cast<int>(r.x), static_cast<int>(r.y),
                      static_cast<int>(r.w), static_cast<int>(r.h), bg);
        DrawRectangleLinesEx({r.x, r.y, r.w, r.h}, selected ? 2.0f : 1.0f, border);

        DrawTankIcon(r.x + 36, r.y + 38, static_cast<TankType>(i));
        DrawText(spec.name, static_cast<int>(r.x) + 66, static_cast<int>(r.y) + 14, 20, kText);
        if (selected) {
            const char* tag = "SELECTED";
            int tw = MeasureText(tag, 10);
            DrawText(tag, static_cast<int>(r.x + r.w) - tw - 10, static_cast<int>(r.y) + 14, 10, kBlue);
        }

        char statBuf[96];
        std::snprintf(statBuf, sizeof(statBuf), "HP %d PIPS   SPD %d   ROF %.2f",
                      spec.maxHp, static_cast<int>(spec.speed), spec.fireInterval);
        DrawText(statBuf, static_cast<int>(r.x) + 14, static_cast<int>(r.y) + 58, 10, kDim);

        DrawText(spec.skillName, static_cast<int>(r.x) + 14, static_cast<int>(r.y) + 78, 14, kAccent);
        char cdBuf[48];
        std::snprintf(cdBuf, sizeof(cdBuf), "COOLDOWN %.0fs", spec.skillCooldown);
        DrawText(cdBuf, static_cast<int>(r.x) + 14, static_cast<int>(r.y) + 98, 10, kDim);

        // 技能描述：按宽度粗略截断成最多 2 行
        std::string desc = spec.skillDesc;
        DrawText(desc.c_str(), static_cast<int>(r.x) + 14, static_cast<int>(r.y) + 116, 10,
                 Color{190, 202, 222, 255});
    }

    // ---------- 右下：红方坦克 ----------
    DrawText("RIVAL TANK (RED)", kTankX, 480, 12, kRed);
    for (int i = 0; i < TANK_TYPE_COUNT; ++i) {
        RectF r = RivalRect(i);
        const TankSpec& spec = GetTankSpecByIndex(i);
        const bool selected = (static_cast<int>(state.redTank) == i);
        const bool hover = Contains(r, mouse);
        Color bg = selected ? Color{70, 34, 38, 255} : (hover ? kPanelHi : kPanel);
        Color border = selected ? kRed : (hover ? Color{112, 74, 84, 255} : kBorder);
        DrawRectangle(static_cast<int>(r.x), static_cast<int>(r.y),
                      static_cast<int>(r.w), static_cast<int>(r.h), bg);
        DrawRectangleLinesEx({r.x, r.y, r.w, r.h}, selected ? 2.0f : 1.0f, border);
        int tw = MeasureText(spec.name, 10);
        DrawText(spec.name, static_cast<int>(r.x + (r.w - tw) / 2.0f), static_cast<int>(r.y) + 9, 10,
                 selected ? kText : kDim);
    }

    // ---------- 开始按钮 ----------
    RectF sr = StartRect();
    const bool startHover = Contains(sr, mouse);
    DrawRectangle(static_cast<int>(sr.x), static_cast<int>(sr.y),
                  static_cast<int>(sr.w), static_cast<int>(sr.h),
                  startHover ? Color{255, 220, 120, 255} : kAccent);
    DrawRectangleLinesEx({sr.x, sr.y, sr.w, sr.h}, 2.0f, {120, 90, 30, 255});
    DrawTextCentered("START BATTLE", sr.x + sr.w / 2.0f, static_cast<int>(sr.y) + 13, 20,
                     {20, 22, 30, 255});

    DrawText("Click to select  |  ENTER / SPACE to start  |  In game: WASD move, MOUSE aim, LMB fire, Q/RMB skill",
             44, 616, 10, kDim);

    EndDrawing();
}

} // namespace tb
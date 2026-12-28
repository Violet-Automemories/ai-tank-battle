#include "Renderer.h"
#include "raylib.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

namespace tb {

namespace {

constexpr Color kBgColor      = {15, 18, 26, 255};
constexpr Color kMapBg        = {22, 26, 36, 255};
constexpr Color kGridLine     = {32, 38, 52, 255};
constexpr Color kPanelBg      = {26, 30, 42, 255};
constexpr Color kPanelBorder  = {52, 62, 84, 255};
constexpr Color kTextMain     = {232, 238, 248, 255};
constexpr Color kTextDim      = {140, 152, 172, 255};
constexpr Color kAccent       = {255, 204, 92, 255};
constexpr Color kBlueColor    = {70, 160, 255, 255};
constexpr Color kRedColor     = {255, 92, 92, 255};
constexpr Color kBlueDark     = {34, 84, 150, 255};
constexpr Color kRedDark      = {150, 46, 46, 255};
constexpr Color kBrickColor   = {172, 98, 60, 255};
constexpr Color kBrickDark    = {112, 60, 36, 255};
constexpr Color kSteelColor   = {112, 124, 144, 255};
constexpr Color kSteelLight   = {152, 164, 184, 255};
constexpr Color kDarkLine     = {40, 46, 60, 255};
constexpr Color kBulletColor  = {255, 224, 110, 255};

float Sx(float worldX) { return worldX + MAP_ORIGIN_X; }
float Sy(float worldY) { return worldY + MAP_ORIGIN_Y; }

Color TeamMainColor(Team t) { return t == Team::Blue ? kBlueColor : kRedColor; }
Color TeamDarkColor(Team t) { return t == Team::Blue ? kBlueDark : kRedDark; }

void DrawWrappedText(const std::string& text, int x, int y, int maxWidth,
                     int fontSize, int lineHeight, Color color, int maxLines) {
    std::vector<std::string> lines;
    std::string cur;

    size_t i = 0;
    while (i < text.size() && static_cast<int>(lines.size()) < maxLines) {
        size_t j = text.find(' ', i);
        std::string word = (j == std::string::npos) ? text.substr(i) : text.substr(i, j - i);
        i = (j == std::string::npos) ? text.size() : j + 1;
        if (word.empty()) continue;

        std::string candidate = cur.empty() ? word : (cur + " " + word);
        if (!cur.empty() && MeasureText(candidate.c_str(), fontSize) > maxWidth) {
            lines.push_back(cur);
            cur = word;
        } else {
            cur = candidate;
        }
    }
    if (!cur.empty() && static_cast<int>(lines.size()) < maxLines) {
        lines.push_back(cur);
    }

    for (size_t k = 0; k < lines.size(); ++k) {
        DrawText(lines[k].c_str(), x, y + static_cast<int>(k) * lineHeight, fontSize, color);
    }
}

void DrawHpBar(int x, int y, int w, int h, int hp, int maxHp, Color fill) {
    DrawRectangle(x, y, w, h, {34, 38, 50, 255});
    float ratio = (maxHp > 0) ? static_cast<float>(hp) / static_cast<float>(maxHp) : 0.0f;
    ratio = std::max(0.0f, std::min(1.0f, ratio));
    DrawRectangle(x, y, static_cast<int>(w * ratio), h, fill);
    DrawRectangleLines(x, y, w, h, {80, 90, 112, 255});

    std::string hpText = "HP " + std::to_string(hp) + " / " + std::to_string(maxHp);
    int tw = MeasureText(hpText.c_str(), 10);
    DrawText(hpText.c_str(), x + (w - tw) / 2, y + (h - 10) / 2, 10, WHITE);
}

} // namespace

void Renderer::Draw(const Game& game) {
    BeginDrawing();
    ClearBackground(kBgColor);

    DrawMap(game);
    DrawBullets(game);

    for (int i = 0; i < 2; ++i) {
        const Tank& t = game.GetTank(i);
        if (t.alive) DrawTank(t);
    }

    DrawHud(game);
    DrawOverlay(game);

    EndDrawing();
}

void Renderer::DrawMap(const Game& game) {
    const Map& map = game.GetMap();

    DrawRectangle(MAP_ORIGIN_X - 2, MAP_ORIGIN_Y - 2, MAP_W + 4, MAP_H + 4, kPanelBorder);
    DrawRectangle(MAP_ORIGIN_X, MAP_ORIGIN_Y, MAP_W, MAP_H, kMapBg);

    // 网格线（淡）
    for (int x = 0; x <= COLS; ++x) {
        int px = MAP_ORIGIN_X + x * TILE;
        DrawRectangle(px, MAP_ORIGIN_Y, 1, MAP_H, kGridLine);
    }
    for (int y = 0; y <= ROWS; ++y) {
        int py = MAP_ORIGIN_Y + y * TILE;
        DrawRectangle(MAP_ORIGIN_X, py, MAP_W, 1, kGridLine);
    }

    for (int y = 0; y < ROWS; ++y) {
        for (int x = 0; x < COLS; ++x) {
            Tile t = map.Get(x, y);
            int px = MAP_ORIGIN_X + x * TILE;
            int py = MAP_ORIGIN_Y + y * TILE;

            if (t == Tile::Brick) {
                DrawRectangle(px + 1, py + 1, TILE - 2, TILE - 2, kBrickColor);
                // 砖缝
                DrawRectangle(px + 1, py + TILE / 2 - 1, TILE - 2, 2, kBrickDark);
                DrawRectangle(px + TILE / 2 - 1, py + 1, 2, TILE / 2 - 1, kBrickDark);
                DrawRectangle(px + TILE / 4 - 1, py + TILE / 2 + 1, 2, TILE / 2 - 2, kBrickDark);
                DrawRectangle(px + 3 * TILE / 4 - 1, py + TILE / 2 + 1, 2, TILE / 2 - 2, kBrickDark);
                DrawRectangleLines(px + 1, py + 1, TILE - 2, TILE - 2, kBrickDark);
            } else if (t == Tile::Steel) {
                DrawRectangle(px + 1, py + 1, TILE - 2, TILE - 2, kSteelColor);
                DrawRectangle(px + 5, py + 5, TILE - 10, TILE - 10, kSteelLight);
                DrawRectangleLines(px + 1, py + 1, TILE - 2, TILE - 2, {62, 72, 88, 255});
                DrawRectangleLines(px + 5, py + 5, TILE - 10, TILE - 10, kSteelColor);
            } else if (t == Tile::BaseBlue || t == Tile::BaseRed) {
                Color c = (t == Tile::BaseBlue) ? kBlueColor : kRedColor;
                Color cd = (t == Tile::BaseBlue) ? kBlueDark : kRedDark;
                DrawRectangle(px + 2, py + 2, TILE - 4, TILE - 4, cd);
                DrawRectangleLines(px + 2, py + 2, TILE - 4, TILE - 4, c);
                // 旗帜图案
                DrawRectangle(px + 11, py + 7, 3, 18, WHITE);
                DrawTriangle(Vector2{static_cast<float>(px + 14), static_cast<float>(py + 8)},
                             Vector2{static_cast<float>(px + 14), static_cast<float>(py + 17)},
                             Vector2{static_cast<float>(px + 24), static_cast<float>(py + 12)}, c);
                DrawCircle(px + 8, py + 24, 2, WHITE);
                DrawCircle(px + 24, py + 8, 2, WHITE);
            }
        }
    }
}

void Renderer::DrawTank(const Tank& tank) {
    float cx = Sx(tank.pos.x);
    float cy = Sy(tank.pos.y);
    const float half = 13.0f;

    Color main = TeamMainColor(tank.team);
    Color dark = TeamDarkColor(tank.team);

    // 冲刺残影
    if (tank.dashFxTimer > 0.0f) {
        float alpha = std::min(1.0f, tank.dashFxTimer / 0.28f);
        Color trail = main;
        trail.a = static_cast<unsigned char>(120 * alpha);
        DrawLineEx({Sx(tank.dashFrom.x), Sy(tank.dashFrom.y)}, {cx, cy}, 10.0f, trail);
        DrawCircleV({Sx(tank.dashFrom.x), Sy(tank.dashFrom.y)}, 9.0f, trail);
    }

    // 速射状态的外圈光晕
    if (tank.IsRapidFire()) {
        DrawCircle(static_cast<int>(cx), static_cast<int>(cy), 19.0f, {255, 170, 60, 60});
        DrawCircleLines(static_cast<int>(cx), static_cast<int>(cy), 19.0f, kAccent);
    }

    // 履带
    DrawRectangle(static_cast<int>(cx - half), static_cast<int>(cy - half),
                  static_cast<int>(half * 2), static_cast<int>(half * 2), dark);

    // 车身（按方向稍稍内缩，形成朝向感）
    DrawRectangle(static_cast<int>(cx - half + 4), static_cast<int>(cy - half + 4),
                  static_cast<int>(half * 2 - 8), static_cast<int>(half * 2 - 8), main);
    DrawRectangleLines(static_cast<int>(cx - half), static_cast<int>(cy - half),
                       static_cast<int>(half * 2), static_cast<int>(half * 2), {20, 24, 34, 255});

    // 受击闪白
    if (tank.hitFlash > 0.0f) {
        DrawRectangle(static_cast<int>(cx - half + 4), static_cast<int>(cy - half + 4),
                      static_cast<int>(half * 2 - 8), static_cast<int>(half * 2 - 8),
                      {255, 255, 255, 150});
    }

    // 履带纹路
    for (int k = -10; k <= 10; k += 5) {
        DrawRectangle(static_cast<int>(cx - half), static_cast<int>(cy + k), 4, 2, {20, 24, 34, 255});
        DrawRectangle(static_cast<int>(cx + half - 4), static_cast<int>(cy + k), 4, 2, {20, 24, 34, 255});
    }

    // 炮管
    float dx = DirVecX(tank.dir);
    float dy = DirVecY(tank.dir);
    DrawLineEx({cx, cy}, {cx + dx * 18.0f, cy + dy * 18.0f}, 5.0f, {235, 240, 250, 255});
    DrawLineEx({cx, cy}, {cx + dx * 18.0f, cy + dy * 18.0f}, 2.0f, dark);

    // 炮塔
    DrawCircle(static_cast<int>(cx), static_cast<int>(cy), 6.0f, {240, 245, 252, 255});
    DrawCircle(static_cast<int>(cx), static_cast<int>(cy), 3.5f, main);

    // 护盾
    if (tank.IsShielded()) {
        DrawCircleLines(static_cast<int>(cx), static_cast<int>(cy), 21.0f, {120, 220, 255, 220});
        DrawCircleLines(static_cast<int>(cx), static_cast<int>(cy), 23.0f, {60, 160, 255, 110});
        DrawCircleLines(static_cast<int>(cx), static_cast<int>(cy), 17.0f, {180, 240, 255, 90});
    }

    // 穿甲弹已装填提示
    if (tank.piercingArmed) {
        DrawCircleLines(static_cast<int>(cx), static_cast<int>(cy), 15.0f, {255, 120, 255, 200});
    }

    // 血条
    int barW = 34;
    int barH = 4;
    int bx = static_cast<int>(cx - barW / 2.0f);
    int by = static_cast<int>(cy - half - 8);
    DrawRectangle(bx - 1, by - 1, barW + 2, barH + 2, {10, 12, 18, 255});
    float ratio = static_cast<float>(tank.hp) / static_cast<float>(tank.maxHp);
    DrawRectangle(bx, by, static_cast<int>(barW * std::max(0.0f, ratio)), barH, main);
}

void Renderer::DrawBullets(const Game& game) {
    for (const auto& b : game.GetBullets().Items()) {
        if (!b.active) continue;
        float cx = Sx(b.pos.x);
        float cy = Sy(b.pos.y);
        if (b.piercing) {
            DrawCircle(static_cast<int>(cx), static_cast<int>(cy), 8.0f, {255, 90, 255, 90});
            DrawCircle(static_cast<int>(cx), static_cast<int>(cy), b.radius, {255, 170, 255, 255});
            DrawCircle(static_cast<int>(cx), static_cast<int>(cy), 1.8f, WHITE);
        } else {
            DrawCircle(static_cast<int>(cx), static_cast<int>(cy), 5.0f, {255, 180, 60, 90});
            DrawCircle(static_cast<int>(cx), static_cast<int>(cy), b.radius, kBulletColor);
        }
    }
}

void Renderer::DrawHud(const Game& game) {
    const int x = HUD_X + 20;
    const int contentW = HUD_W - 40;

    DrawRectangle(HUD_X, HUD_Y, HUD_W, HUD_H, kPanelBg);
    DrawRectangleLines(HUD_X, HUD_Y, HUD_W, HUD_H, kPanelBorder);

    int y = HUD_Y + 12;
    DrawText("AI TANK BATTLE", x, y, 30, kTextMain);
    y += 36;
    DrawText("C++17 / Raylib  |  Rule AI + DeepSeek", x, y, 10, kTextDim);
    y += 18;
    DrawRectangle(x, y, contentW, 1, kPanelBorder);
    y += 10;

    // 模式
    DrawText("MODE", x, y, 10, kTextDim);
    y += 14;
    DrawText(Game::ModeName(game.GetMode()), x, y, 18, kAccent);
    y += 26;

    auto drawTeamBlock = [&](int tankId, const char* prefix, Color color) {
        const Tank& t = game.GetTank(tankId);
        const TankSpec& spec = GetTankSpec(t.type);
        std::string label = std::string(prefix) + " [" + spec.name + "]";
        DrawText(label.c_str(), x, y, 20, color);
        y += 22;
        DrawHpBar(x, y, contentW, 14, t.hp, t.maxHp, color);
        y += 18;

        // 主动技能状态行
        std::string status;
        Color skillColor = kAccent;
        if (t.skillActiveTimer > 0.0f) {
            char sbuf[32];
            std::snprintf(sbuf, sizeof(sbuf), "ACTIVE %.1fs", t.skillActiveTimer);
            status = sbuf;
            skillColor = {140, 230, 255, 255};
        } else if (t.piercingArmed) {
            status = "ARMED";
            skillColor = {255, 150, 255, 255};
        } else if (t.skillCooldown > 0.0f) {
            char sbuf[32];
            std::snprintf(sbuf, sizeof(sbuf), "CD %.1fs", t.skillCooldown);
            status = sbuf;
            skillColor = kTextDim;
        } else {
            status = "READY";
        }
        std::string skillLine = std::string(spec.skillName) + "  " + status;
        DrawText(skillLine.c_str(), x, y, 10, skillColor);
        y += 14;

        std::string stats = "HP " + std::to_string(t.hp) + "/" + std::to_string(t.maxHp) +
                            "  Shots " + std::to_string(t.shotsFired) +
                            "  Hits " + std::to_string(t.hits);
        DrawText(stats.c_str(), x, y, 10, kTextDim);
        y += 16;
    };

    drawTeamBlock(0, "BLUE", kBlueColor);
    drawTeamBlock(1, "RED", kRedColor);

    DrawRectangle(x, y, contentW, 1, kPanelBorder);
    y += 10;

    // AI 决策面板：如果蓝方是 AI 就看蓝方，否则看红方
    int aiId = game.HasAi(0) ? 0 : 1;
    const AiDecision& d = game.GetLastDecision(aiId);
    std::string decTitle = std::string("AI DECISION (") + TeamName(game.GetTank(aiId).team) + ")";
    DrawText(decTitle.c_str(), x, y, 10, kAccent);
    y += 16;

    std::string srcLine = "Source: " + (d.source.empty() ? std::string("none") : d.source);
    DrawText(srcLine.c_str(), x, y, 10, kTextDim);
    y += 14;

    std::string actLine = std::string("Move: ") + (d.hasMove ? DirName(d.moveDir) : "None") +
                          "   Shoot: " + (d.shoot ? "YES" : "no");
    DrawText(actLine.c_str(), x, y, 10, kTextMain);
    y += 16;

    DrawText("Reason:", x, y, 10, kTextDim);
    y += 14;
    std::string reason = d.reason.empty() ? "waiting for decision..." : d.reason;
    DrawWrappedText(reason, x, y, contentW, 16, 20, kTextMain, 4);
    y += 20 * 4 + 4;

    DrawRectangle(x, y, contentW, 1, kPanelBorder);
    y += 12;

    // 战斗统计
    DrawText("BATTLE STATS", x, y, 10, kAccent);
    y += 18;

    char buf[128];
    std::snprintf(buf, sizeof(buf), "Time: %.1f s", game.GetElapsed());
    DrawText(buf, x, y, 20, kTextMain);
    y += 24;

    std::snprintf(buf, sizeof(buf), "Bricks broken: %d", game.GetMap().BricksDestroyed());
    DrawText(buf, x, y, 20, kTextMain);
    y += 24;

    std::snprintf(buf, sizeof(buf), "Bullets in pool: %d/%d",
                  game.GetBullets().ActiveCount(), BulletPool::CAPACITY);
    DrawText(buf, x, y, 20, kTextMain);
    y += 24;

    std::snprintf(buf, sizeof(buf), "Decisions: %d / %d",
                  game.GetDecisionCount(0), game.GetDecisionCount(1));
    DrawText(buf, x, y, 20, kTextMain);
    y += 28;

    DrawRectangle(x, y, contentW, 1, kPanelBorder);
    y += 10;

    // 操作提示
    DrawText("WASD/Arrows: Move  SPACE: Fire  Q: Skill", x, y, 10, kTextDim);
    y += 14;
    DrawText("1: You vs Rule   2: Rule vs Rule", x, y, 10, kTextDim);
    y += 14;
    DrawText("3: You vs AI   4: AI vs Rule   5: AI vs AI", x, y, 10, kTextDim);
    y += 14;
    DrawText("R: Restart   P: Pause   ESC: Menu", x, y, 10, kTextDim);
}

void Renderer::DrawOverlay(const Game& game) {
    if (game.IsPaused() && game.GetResult() == GameResult::Running) {
        DrawRectangle(MAP_ORIGIN_X, MAP_ORIGIN_Y, MAP_W, MAP_H, {8, 10, 16, 160});
        int bw = 360;
        int bh = 140;
        int bx = MAP_ORIGIN_X + (MAP_W - bw) / 2;
        int by = MAP_ORIGIN_Y + (MAP_H - bh) / 2;
        DrawRectangle(bx, by, bw, bh, kPanelBg);
        DrawRectangleLines(bx, by, bw, bh, kAccent);
        const char* title = "PAUSED";
        DrawText(title, bx + (bw - MeasureText(title, 30)) / 2, by + 32, 30, kAccent);
        const char* sub = "Press P to resume";
        DrawText(sub, bx + (bw - MeasureText(sub, 20)) / 2, by + 82, 20, kTextDim);
        return;
    }

    if (game.GetResult() == GameResult::Running) return;

    DrawRectangle(MAP_ORIGIN_X, MAP_ORIGIN_Y, MAP_W, MAP_H, {8, 10, 16, 170});

    int bw = 520;
    int bh = 190;
    int bx = MAP_ORIGIN_X + (MAP_W - bw) / 2;
    int by = MAP_ORIGIN_Y + (MAP_H - bh) / 2;
    DrawRectangle(bx, by, bw, bh, kPanelBg);
    DrawRectangleLines(bx, by, bw, bh, kPanelBorder);

    std::string title;
    Color titleColor = kTextMain;
    if (game.GetResult() == GameResult::BlueWin) {
        title = "BLUE WINS!";
        titleColor = kBlueColor;
    } else if (game.GetResult() == GameResult::RedWin) {
        title = "RED WINS!";
        titleColor = kRedColor;
    } else {
        title = "DRAW";
        titleColor = kAccent;
    }

    DrawText(title.c_str(), bx + (bw - MeasureText(title.c_str(), 30)) / 2, by + 30, 30, titleColor);

    std::string reason = game.GetResultReason();
    DrawWrappedText(reason, bx + 30, by + 78, bw - 60, 20, 24, kTextMain, 2);

    const char* hint = "R: restart    1-5: switch mode    ESC: menu";
    DrawText(hint, bx + (bw - MeasureText(hint, 10)) / 2, by + 150, 10, kTextDim);
}

} // namespace tb
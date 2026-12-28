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
constexpr Color kBulletColor  = {255, 224, 110, 255};
constexpr Color kPipEmpty     = {40, 46, 62, 255};

float Sx(float worldX) { return worldX + MAP_ORIGIN_X; }
float Sy(float worldY) { return worldY + MAP_ORIGIN_Y; }

Color TeamMainColor(Team t) { return t == Team::Blue ? kBlueColor : kRedColor; }

// 四种坦克的专属配色（与队伍蓝/红区分：队伍色用于描边与标记）
Color TypeColor(TankType type) {
    switch (type) {
        case TankType::Striker: return {242, 158, 64, 255};    // 琥珀
        case TankType::Bulwark: return {86, 196, 150, 255};    // 翡翠绿
        case TankType::Prism:   return {72, 196, 255, 255};    // 青蓝
        case TankType::Chrono:  return {174, 116, 255, 255};   // 紫
        default: return kTextMain;
    }
}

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

// 格子血条：一共有 maxHp 格，亮的格子数 = 当前 hp
void DrawPips(int x, int y, int w, int h, int hp, int maxHp, Color fill, int gap) {
    if (maxHp <= 0) return;
    if (gap * (maxHp - 1) >= w) gap = 0;
    int pipW = (w - gap * (maxHp - 1)) / maxHp;
    if (pipW < 2) pipW = 2;
    int totalW = pipW * maxHp + gap * (maxHp - 1);
    int startX = x + (w - totalW) / 2;
    for (int i = 0; i < maxHp; ++i) {
        int px = startX + i * (pipW + gap);
        Color c = (i < hp) ? fill : kPipEmpty;
        DrawRectangle(px, y, pipW, h, c);
        DrawRectangleLines(px, y, pipW, h, (i < hp) ? Color{20, 24, 34, 255} : Color{80, 92, 116, 255});
    }
}

// 旋转某方向向量 angle（弧度）
Vec2 RotateVec(Vec2 v, float angle) {
    float c = std::cos(angle);
    float s = std::sin(angle);
    return {v.x * c - v.y * s, v.x * s + v.y * c};
}

void DrawTankShape(const Tank& tank, float cx, float cy) {
    const Color typeCol = TypeColor(tank.type);
    const Color teamCol = TeamMainColor(tank.team);
    const float aim = tank.aimAngle;
    const Vec2 d{std::cos(aim), std::sin(aim)};
    const Vec2 perp{-d.y, d.x};
    const Vector2 center{cx, cy};

    switch (tank.type) {
        case TankType::Striker: {
            // 突击者：紧凑矩形车身 + 双炮管
            DrawRectangle(static_cast<int>(cx - 11), static_cast<int>(cy - 11), 22, 22, {30, 34, 46, 255});
            DrawRectangle(static_cast<int>(cx - 9), static_cast<int>(cy - 9), 18, 18, typeCol);
            DrawRectangleLines(static_cast<int>(cx - 11), static_cast<int>(cy - 11), 22, 22, teamCol);
            // 双炮管（沿 360° 炮塔方向）
            for (int s = -1; s <= 1; s += 2) {
                Vector2 base{cx + perp.x * 4.2f * s, cy + perp.y * 4.2f * s};
                Vector2 tip{cx + d.x * 21.0f + perp.x * 4.2f * s,
                            cy + d.y * 21.0f + perp.y * 4.2f * s};
                DrawLineEx(base, tip, 4.0f, {22, 26, 36, 255});
                DrawLineEx(base, tip, 2.2f, {235, 240, 250, 255});
            }
            DrawCircleV(center, 5.5f, {240, 245, 252, 255});
            DrawCircleV(center, 3.4f, typeCol);
            break;
        }
        case TankType::Bulwark: {
            // 壁垒者：六边形重甲 + 粗短炮管
            float rot = AngleDegrees(aim) + 90.0f;
            DrawPoly(center, 6, 14.0f, rot, {26, 40, 38, 255});
            DrawPoly(center, 6, 12.0f, rot, typeCol);
            DrawPolyLinesEx(center, 6, 14.0f, rot, 2.2f, teamCol);
            DrawPolyLinesEx(center, 6, 8.5f, rot, 1.0f, {34, 78, 64, 255});
            Vector2 tip{cx + d.x * 18.0f, cy + d.y * 18.0f};
            DrawLineEx(center, tip, 8.0f, {22, 30, 34, 255});
            DrawLineEx(center, tip, 5.0f, {210, 236, 226, 255});
            DrawCircleV(center, 6.0f, {230, 245, 238, 255});
            DrawCircleV(center, 3.4f, typeCol);
            break;
        }
        case TankType::Prism: {
            // 光棱者：沿炮塔方向的三角形 + 长轨道炮
            Vec2 front = d * 15.0f;
            Vec2 backL = RotateVec(d, 2.45f) * 12.0f;   // ~140°
            Vec2 backR = RotateVec(d, -2.45f) * 12.0f;
            Vector2 vf{cx + front.x, cy + front.y};
            Vector2 vl{cx + backL.x, cy + backL.y};
            Vector2 vr{cx + backR.x, cy + backR.y};
            DrawTriangle(vf, vr, vl, typeCol);
            DrawLineEx(vf, vl, 2.0f, teamCol);
            DrawLineEx(vf, vr, 2.0f, teamCol);
            DrawLineEx(vl, vr, 2.0f, teamCol);
            Vector2 tip{cx + d.x * 25.0f, cy + d.y * 25.0f};
            DrawLineEx(center, tip, 3.4f, {18, 34, 54, 255});
            DrawLineEx(center, tip, 1.6f, {190, 240, 255, 255});
            DrawCircleV(center, 4.4f, {225, 248, 255, 255});
            DrawCircleV(center, 2.4f, typeCol);
            break;
        }
        case TankType::Chrono: {
            // 时隙者：圆形悬浮车身 + 外环 + 短炮管
            DrawCircleV(center, 12.5f, {30, 22, 48, 255});
            DrawCircleV(center, 10.5f, typeCol);
            DrawRing(center, 13.2f, 15.6f, 0.0f, 360.0f, 28, teamCol);
            // 悬浮环碎片（两段弧）
            float spin = static_cast<float>(GetTime()) * 140.0f;
            DrawRing(center, 16.5f, 18.0f, spin, spin + 90.0f, 16, {214, 186, 255, 220});
            DrawRing(center, 16.5f, 18.0f, spin + 180.0f, spin + 270.0f, 16, {214, 186, 255, 220});
            Vector2 tip{cx + d.x * 19.0f, cy + d.y * 19.0f};
            DrawLineEx(center, tip, 4.4f, {22, 16, 38, 255});
            DrawLineEx(center, tip, 2.4f, {235, 224, 255, 255});
            DrawCircleV(center, 5.0f, {240, 232, 255, 255});
            DrawCircleV(center, 2.8f, typeCol);
            break;
        }
        default:
            break;
    }
}

void DrawTankFull(const Tank& tank) {
    if (!tank.alive) return;

    const float cx = Sx(tank.pos.x);
    const float cy = Sy(tank.pos.y);
    const Color typeCol = TypeColor(tank.type);
    const Color teamCol = TeamMainColor(tank.team);
    const float half = 13.0f;

    // 时间回溯残影轨迹
    if (tank.rewindFxTimer > 0.0f) {
        float alpha = std::min(1.0f, tank.rewindFxTimer / 0.38f);
        Color trail = typeCol;
        trail.a = static_cast<unsigned char>(170 * alpha);
        DrawLineEx({Sx(tank.rewindFrom.x), Sy(tank.rewindFrom.y)}, {cx, cy}, 3.0f, trail);
        DrawCircleV({Sx(tank.rewindFrom.x), Sy(tank.rewindFrom.y)}, 8.0f, {174, 116, 255, static_cast<unsigned char>(90 * alpha)});
        DrawCircleLines(static_cast<int>(cx), static_cast<int>(cy), 17.0f + (1.0f - alpha) * 8.0f, trail);
    }

    // 超载速射光环
    if (tank.IsRapidFire()) {
        DrawCircleV({cx, cy}, 20.0f, {255, 170, 60, 55});
        DrawCircleLines(static_cast<int>(cx), static_cast<int>(cy), 20.0f, kAccent);
        DrawCircleLines(static_cast<int>(cx), static_cast<int>(cy), 23.0f, {255, 140, 50, 120});
    }

    // 镜面壁垒：多层圆环能量罩
    if (tank.HasBarrier()) {
        float pulse = 0.5f + 0.5f * std::sin(static_cast<float>(GetTime()) * 10.0f);
        DrawCircleV({cx, cy}, 21.0f, {86, 210, 190, 42});
        DrawRing({cx, cy}, 17.5f, 19.5f, 0.0f, 360.0f, 36, {86, 220, 200, 230});
        DrawRing({cx, cy}, 21.0f, 22.0f + pulse * 1.5f, 0.0f, 360.0f, 36, {160, 255, 240, 140});
        DrawCircleLines(static_cast<int>(cx), static_cast<int>(cy), 15.0f, {210, 255, 248, 110});
            }

    // 车身（按类型区分外形）
    DrawTankShape(tank, cx, cy);

    // 车身朝向标记：车身小三角（队伍色），说明网格移动方向
    {
        float hx = DirVecX(tank.dir);
        float hy = DirVecY(tank.dir);
        Vector2 tip{cx + hx * 12.5f, cy + hy * 12.5f};
        Vector2 left{cx + (-hy) * 3.0f + hx * 8.5f, cy + hx * 3.0f + hy * 8.5f};
        Vector2 right{cx - (-hy) * 3.0f + hx * 8.5f, cy - hx * 3.0f + hy * 8.5f};
        DrawTriangle(tip, right, left, teamCol);
    }

    // 受击闪白
    if (tank.hitFlash > 0.0f) {
        float a = std::min(1.0f, tank.hitFlash / 0.18f);
        DrawCircleV({cx, cy}, 12.0f, {255, 255, 255, static_cast<unsigned char>(170 * a)});
    }

    // 车顶格子血条（亮格数 = 剩余血量）
    int totalW = 40;
    int gap = 3;
    int pipW = std::max(3, (totalW - gap * (tank.maxHp - 1)) / std::max(1, tank.maxHp));
    int actualW = pipW * tank.maxHp + gap * (tank.maxHp - 1);
    int px = static_cast<int>(cx - actualW / 2.0f);
    int py = static_cast<int>(cy - half - 10);
    DrawRectangle(px - 2, py - 2, actualW + 4, 9, {10, 12, 18, 220});
    DrawPips(px, py, actualW, 5, tank.hp, tank.maxHp, teamCol, gap);
}

void DrawPlayerAim(const Game& game) {
    if (game.HasAi(0) || game.GetResult() != GameResult::Running) return;
    const Tank& self = game.GetTank(0);
    if (!self.alive) return;

    float cx = Sx(self.pos.x);
    float cy = Sy(self.pos.y);
    float dx = std::cos(self.aimAngle);
    float dy = std::sin(self.aimAngle);

    // 瞄准线（虚线，取前 96 像素）
    for (int i = 1; i <= 8; ++i) {
        float t0 = 30.0f + i * 10.0f;
        float t1 = t0 + 5.0f;
        DrawLineEx({cx + dx * t0, cy + dy * t0}, {cx + dx * t1, cy + dy * t1}, 1.4f,
                   {255, 255, 255, 130});
    }
    // 准星标记（沿瞄准方向 112px 处）
    Vector2 marker{cx + dx * 112.0f, cy + dy * 112.0f};
    DrawCircleLines(static_cast<int>(marker.x), static_cast<int>(marker.y), 6.0f, {255, 255, 255, 200});
    DrawLineEx({marker.x - 9, marker.y}, {marker.x - 3, marker.y}, 1.2f, {255, 255, 255, 190});
    DrawLineEx({marker.x + 3, marker.y}, {marker.x + 9, marker.y}, 1.2f, {255, 255, 255, 190});
    DrawLineEx({marker.x, marker.y - 9}, {marker.x, marker.y - 3}, 1.2f, {255, 255, 255, 190});
    DrawLineEx({marker.x, marker.y + 3}, {marker.x, marker.y + 9}, 1.2f, {255, 255, 255, 190});

    // 鼠标位置的准星（限制在地图区域内）
    Vector2 mouse = GetMousePosition();
    if (mouse.x >= MAP_ORIGIN_X && mouse.x < MAP_ORIGIN_X + MAP_W &&
        mouse.y >= MAP_ORIGIN_Y && mouse.y < MAP_ORIGIN_Y + MAP_H) {
        DrawCircleLines(static_cast<int>(mouse.x), static_cast<int>(mouse.y), 9.0f, {120, 230, 255, 230});
        DrawLineEx({mouse.x - 13, mouse.y}, {mouse.x - 4, mouse.y}, 1.4f, {120, 230, 255, 230});
        DrawLineEx({mouse.x + 4, mouse.y}, {mouse.x + 13, mouse.y}, 1.4f, {120, 230, 255, 230});
        DrawLineEx({mouse.x, mouse.y - 13}, {mouse.x, mouse.y - 4}, 1.4f, {120, 230, 255, 230});
        DrawLineEx({mouse.x, mouse.y + 4}, {mouse.x, mouse.y + 13}, 1.4f, {120, 230, 255, 230});
    }
}

} // namespace

void Renderer::Draw(const Game& game) {
    BeginDrawing();
    ClearBackground(kBgColor);

    DrawMap(game);
    DrawBullets(game);

    for (int i = 0; i < 2; ++i) {
        const Tank& t = game.GetTank(i);
        if (t.alive) DrawTankFull(t);
    }

    DrawPlayerAim(game);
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
    DrawTankFull(tank);
}

void Renderer::DrawBullets(const Game& game) {
    // 激光束（发光折线，随生命淡出）
    for (const auto& beam : game.GetLasers()) {
        if (!beam.active || beam.pointCount < 2) continue;
        float alpha = std::max(0.0f, std::min(1.0f, beam.life / std::max(0.01f, beam.maxLife)));
        Color glow = {72, 196, 255, static_cast<unsigned char>(110 * alpha)};
        Color core = {220, 248, 255, static_cast<unsigned char>(240 * alpha)};
        for (int k = 0; k + 1 < beam.pointCount; ++k) {
            Vector2 a{Sx(beam.points[k].x), Sy(beam.points[k].y)};
            Vector2 b{Sx(beam.points[k + 1].x), Sy(beam.points[k + 1].y)};
            DrawLineEx(a, b, 9.0f, glow);
            DrawLineEx(a, b, 4.5f, {72, 196, 255, static_cast<unsigned char>(180 * alpha)});
            DrawLineEx(a, b, 2.0f, core);
        }
    }

    for (const auto& b : game.GetBullets().Items()) {
        if (!b.active) continue;
        float cx = Sx(b.pos.x);
        float cy = Sy(b.pos.y);
        Color teamCol = (b.team == 0) ? kBlueColor : kRedColor;

        // 拖尾
        Vector2 tail{cx - b.dir.x * 16.0f, cy - b.dir.y * 16.0f};
        Color trail = teamCol;
        trail.a = 120;
        DrawLineEx(tail, {cx, cy}, 3.0f, trail);

        // 光晕 + 弹体
        if (b.reflected) {
            DrawCircleV({cx, cy}, 7.0f, {255, 255, 255, 70});
        }
        DrawCircleV({cx, cy}, 5.0f, {255, 180, 60, 90});
        DrawCircleV({cx, cy}, b.radius, b.reflected ? WHITE : kBulletColor);
        DrawCircleV({cx, cy}, 1.4f, teamCol);
    }
}

void Renderer::DrawHud(const Game& game) {
    const int x = HUD_X + 18;
    const int contentW = HUD_W - 36;

    DrawRectangle(HUD_X, HUD_Y, HUD_W, HUD_H, kPanelBg);
    DrawRectangleLines(HUD_X, HUD_Y, HUD_W, HUD_H, kPanelBorder);

    int y = HUD_Y + 10;
    DrawText("AI TANK BATTLE", x, y, 26, kTextMain);
    y += 30;
    DrawText("C++17 / Raylib  |  360 AIM | PIP HP", x, y, 10, kTextDim);
    y += 15;
    DrawRectangle(x, y, contentW, 1, kPanelBorder);
    y += 9;

    // 模式
    DrawText("MODE", x, y, 10, kTextDim);
    y += 12;
    DrawText(Game::ModeName(game.GetMode()), x, y, 16, kAccent);
    y += 21;

    auto drawTeamBlock = [&](int tankId, const char* prefix, Color teamColor) {
        const Tank& t = game.GetTank(tankId);
        const TankSpec& spec = GetTankSpec(t.type);
        std::string label = std::string(prefix) + " [" + spec.name + "]";
        DrawText(label.c_str(), x, y, 17, teamColor);
        y += 20;

        // 格子血条
        DrawPips(x, y, contentW, 11, t.hp, t.maxHp, teamColor, 4);
        y += 15;

        std::string stats = "HP " + std::to_string(t.hp) + "/" + std::to_string(t.maxHp) +
                            "  Shots " + std::to_string(t.shotsFired) +
                            "  Hits " + std::to_string(t.hits);
        DrawText(stats.c_str(), x, y, 10, kTextDim);
        y += 12;

        // 主动技能状态行
        std::string status;
        Color skillColor = kAccent;
        if (t.skillActiveTimer > 0.0f) {
            char sbuf[32];
            std::snprintf(sbuf, sizeof(sbuf), "ACTIVE %.1fs", t.skillActiveTimer);
            status = sbuf;
            skillColor = {140, 230, 255, 255};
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
    };

    drawTeamBlock(0, "BLUE", kBlueColor);
    drawTeamBlock(1, "RED", kRedColor);

    DrawRectangle(x, y, contentW, 1, kPanelBorder);
    y += 8;

    // AI 决策面板：如果蓝方是 AI 就看蓝方，否则看红方
    int aiId = game.HasAi(0) ? 0 : 1;
    const AiDecision& d = game.GetLastDecision(aiId);
    std::string decTitle = std::string("AI DECISION (") + TeamName(game.GetTank(aiId).team) + ")";
    DrawText(decTitle.c_str(), x, y, 10, kAccent);
    y += 14;

    std::string srcLine = "Source: " + (d.source.empty() ? std::string("none") : d.source);
    DrawText(srcLine.c_str(), x, y, 10, kTextDim);
    y += 13;

    char actBuf[128];
    std::snprintf(actBuf, sizeof(actBuf), "Move: %s  Aim: %d deg  Shoot: %s",
                  d.hasMove ? DirName(d.moveDir) : "None",
                  static_cast<int>(AngleDegrees(d.aimAngle)),
                  d.shoot ? "YES" : "no");
    DrawText(actBuf, x, y, 10, kTextMain);
    y += 14;

    DrawText("Reason:", x, y, 10, kTextDim);
    y += 12;
    std::string reason = d.reason.empty() ? "waiting for decision..." : d.reason;
    DrawWrappedText(reason, x, y, contentW, 11, 13, kTextMain, 3);
    y += 13 * 3 + 4;

    DrawRectangle(x, y, contentW, 1, kPanelBorder);
    y += 8;

    // 战斗统计
    DrawText("BATTLE STATS", x, y, 10, kAccent);
    y += 14;

    char buf[128];
    std::snprintf(buf, sizeof(buf), "Time: %.1f s", game.GetElapsed());
    DrawText(buf, x, y, 16, kTextMain);
    y += 19;

    std::snprintf(buf, sizeof(buf), "Bricks broken: %d", game.GetMap().BricksDestroyed());
    DrawText(buf, x, y, 16, kTextMain);
    y += 19;

    std::snprintf(buf, sizeof(buf), "Bullets in pool: %d/%d",
                  game.GetBullets().ActiveCount(), BulletPool::CAPACITY);
    DrawText(buf, x, y, 16, kTextMain);
    y += 19;

    std::snprintf(buf, sizeof(buf), "Decisions: %d / %d",
                  game.GetDecisionCount(0), game.GetDecisionCount(1));
    DrawText(buf, x, y, 16, kTextMain);
    y += 22;

    DrawRectangle(x, y, contentW, 1, kPanelBorder);
    y += 8;

    // 操作提示
    DrawText("WASD/Arrows: Move    MOUSE: Aim", x, y, 10, kTextDim);
    y += 13;
    DrawText("LMB/SPACE: Fire    Q/RMB: Skill", x, y, 10, kTextDim);
    y += 13;
    DrawText("R: Restart    P: Pause    ESC: Menu", x, y, 10, kTextDim);
    y += 13;
    DrawText("1-5: Mode (1 You-Rule, 3 You-DeepSeek)", x, y, 10, kTextDim);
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
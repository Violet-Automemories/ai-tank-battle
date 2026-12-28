#include "RuleAi.h"
#include "Game.h"
#include "Tactics.h"

#include <cmath>
#include <cstdlib>
#include <string>

namespace tb {

RuleAi::RuleAi(std::string name) : name_(std::move(name)) {}

void RuleAi::Reset() {}

AiDecision RuleAi::Decide(const Game& game, int selfId, float /*dt*/) {
    AiDecision out;
    out.source = name_;

    const Tank& self = game.GetTank(selfId);
    const Tank& enemy = game.GetTank(1 - selfId);

    if (!self.alive) {
        out.reason = "Tank destroyed";
        return out;
    }

    float shotAngle = 0.0f;
    RayKind shotKind = RayKind::Clear;
    const bool canShoot = FindBestShotAngle(game, selfId, shotAngle, shotKind);

    const int enemyDist = std::abs(enemy.cellX - self.cellX) +
                          std::abs(enemy.cellY - self.cellY);
    const bool lowHp = self.hp * 2 <= self.maxHp;

    // 四辆坦克各自固定技能的释放时机（冷却由 Game 最终校验）
    auto finish = [&](AiDecision d) -> AiDecision {
        if (self.skillCooldown > 0.0f) return d;
        switch (self.type) {
            case TankType::Striker:
                // 超载速射：交火或贴近时开启
                if (enemy.alive && (canShoot || enemyDist <= 6)) d.useSkill = true;
                break;
            case TankType::Bulwark:
                // 镜面壁垒：交火、贴近或残血时开启
                if (enemy.alive && (canShoot || enemyDist <= 6 || lowHp)) d.useSkill = true;
                break;
            case TankType::Prism:
                // 折射激光：有清晰射击线时直接放（2 格伤害，可反射 5 次）
                if (canShoot) d.useSkill = true;
                break;
            case TankType::Chrono:
                // 时间回溯：残血时回到 2 秒前的位置，躲避追击或重新拉开射击线
                if (enemy.alive && lowHp) d.useSkill = true;
                break;
            default:
                break;
        }
        return d;
    };

    // ---------- 1. 有清晰直线目标：360° 瞄准并开火（可移动中开火） ----------
    if (canShoot) {
        out.hasAim = true;
        out.aimAngle = shotAngle;
        out.shoot = true;
        out.hasMove = false;
        out.reason = (shotKind == RayKind::EnemyBase)
                         ? "360 aim & fire enemy base"
                         : "360 aim & fire enemy tank";
        return finish(out);
    }

    // ---------- 2. 选择寻路目标：敌方坦克 vs 敌方基地，取更近者 ----------
    int enemyBaseX = 0;
    int enemyBaseY = 0;
    game.GetBaseCell(enemy.team, enemyBaseX, enemyBaseY);
    const bool baseAlive = game.IsBaseAlive(enemy.team);

    PathAdvice tankAdvice;
    PathAdvice baseAdvice;

    if (enemy.alive) {
        tankAdvice = ComputePathAdvice(game, selfId, enemy.cellX, enemy.cellY, false);
    }
    if (baseAlive) {
        baseAdvice = ComputePathAdvice(game, selfId, enemyBaseX, enemyBaseY, true);
    }

    bool useBase = false;
    if (baseAlive && baseAdvice.reachable) {
        if (!enemy.alive || !tankAdvice.reachable) {
            useBase = true;
        } else if (baseAdvice.steps < tankAdvice.steps) {
            useBase = true;
        }
    }

    const PathAdvice& adv = useBase ? baseAdvice : tankAdvice;
    if (adv.reachable) {
        out.hasMove = true;
        out.moveDir = adv.firstDir;

        if (adv.nextIsBrick) {
            // 下一格是砖墙：炮塔直接瞄准那格中心破墙（移动中也可开火）
            int bx = self.cellX + DirDx(adv.firstDir);
            int by = self.cellY + DirDy(adv.firstDir);
            Vec2 brickCenter = Tank::CellCenter(bx, by);
            out.hasAim = true;
            out.aimAngle = BearingRadians(self.pos, brickCenter);
            out.shoot = true;
            out.reason = "360 aim brick ahead & break";
        } else {
            out.hasAim = true;
            out.aimAngle = DirAngle(adv.firstDir);
            out.shoot = false;
            out.reason = std::string("Path step: ") + DirName(adv.firstDir) +
                         (useBase ? " (to enemy base)" : " (to enemy tank)");
        }
        return finish(out);
    }

    // ---------- 3. 无路可走：朝最近目标方向持续开火（顺便打穿砖墙） ----------
    out.hasMove = false;
    out.shoot = true;
    if (enemy.alive) {
        out.hasAim = true;
        out.aimAngle = BearingRadians(self.pos, enemy.pos);
        out.reason = "No path: aim & fire at enemy tank";
    } else if (baseAlive) {
        Vec2 basePos = Tank::CellCenter(enemyBaseX, enemyBaseY);
        out.hasAim = true;
        out.aimAngle = BearingRadians(self.pos, basePos);
        out.reason = "No path: aim & fire at enemy base";
    } else {
        out.shoot = false;
        out.reason = "No targets left";
    }
    return finish(out);
}

} // namespace tb
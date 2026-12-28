#pragma once

namespace tb {

// 四种坦克：每种坦克固定对应一个独特主动技能（不是从技能池里任选）
enum class TankType {
    Striker = 0,   // 突击者：双管机炮，技能“超载速射”
    Bulwark,       // 壁垒者：重甲，技能“镜面壁垒”（反弹敌方子弹）
    Prism,         // 光棱者：激光，技能“折射激光”（2格伤害，钢墙反射最多5次）
    Chrono,        // 时隙者：高机动，技能“时间回溯”（回到2秒前位置）
    Count
};

constexpr int TANK_TYPE_COUNT = static_cast<int>(TankType::Count);

struct TankSpec {
    TankType type;
    const char* name;
    const char* skillName;
    const char* skillDesc;
    int maxHp;              // 血量按“格”计：普通子弹 1 格，激光 2 格
    float speed;            // 像素/秒
    float fireInterval;     // 开火间隔（秒）
    int maxActiveBullets;   // 同时存在的直射子弹上限
    float skillCooldown;    // 技能冷却（秒）
    float skillDuration;    // 持续型技能时长（0 表示瞬发技能）
};

const TankSpec& GetTankSpec(TankType type);
const TankSpec& GetTankSpecByIndex(int index);
const char* TankTypeName(TankType type);

} // namespace tb
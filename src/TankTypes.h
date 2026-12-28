#pragma once

namespace tb {

// 可选坦克类型：不同血量、速度、射速，对应不同主动技能
enum class TankType {
    Striker = 0,   // 突击型：高机动，技能“速射”
    Guardian,      // 守卫型：高血量，技能“能量护盾”
    Scout,         // 游击型：高速度，技能“冲刺”
    Artillery,     // 重炮型：高伤害，技能“穿甲弹”
    Count
};

constexpr int TANK_TYPE_COUNT = static_cast<int>(TankType::Count);

struct TankSpec {
    TankType type;
    const char* name;
    const char* skillName;
    const char* skillDesc;
    int maxHp;
    float speed;            // 像素/秒
    float fireInterval;     // 开火间隔（秒）
    int maxActiveBullets;   // 同时存在的子弹上限
    float skillCooldown;    // 技能冷却（秒）
    float skillDuration;    // 持续型技能的作用时长（0 表示瞬时/下次射击）
};

const TankSpec& GetTankSpec(TankType type);
const TankSpec& GetTankSpecByIndex(int index);
const char* TankTypeName(TankType type);

} // namespace tb
#include "TankTypes.h"

namespace tb {

namespace {

const TankSpec kSpecs[TANK_TYPE_COUNT] = {
    // 突击型：均衡，速射爆发
    {TankType::Striker,   "STRIKER",   "RAPID FIRE",     "2.5s rapid fire",            100, 120.0f, 0.42f, 2, 12.0f, 2.5f},
    // 守卫型：血厚移速慢，护盾无敌
    {TankType::Guardian,  "GUARDIAN",  "ENERGY SHIELD",  "3.0s invulnerable",          150,  95.0f, 0.50f, 2, 16.0f, 3.0f},
    // 游击型：脆皮高速，冲刺 3 格
    {TankType::Scout,     "SCOUT",     "DASH",           "Dash up to 3 cells forward",  85, 150.0f, 0.38f, 2,  8.0f, 0.0f},
    // 重炮型：慢速单发，穿甲弹 50 伤害并贯穿墙体
    {TankType::Artillery, "ARTILLERY", "PIERCING SHELL", "Next shot 50 dmg, pierces",   95, 100.0f, 0.58f, 1, 15.0f, 0.0f},
};

} // namespace

const TankSpec& GetTankSpec(TankType type) {
    int idx = static_cast<int>(type);
    if (idx < 0 || idx >= TANK_TYPE_COUNT) idx = 0;
    return kSpecs[idx];
}

const TankSpec& GetTankSpecByIndex(int index) {
    if (index < 0 || index >= TANK_TYPE_COUNT) index = 0;
    return kSpecs[index];
}

const char* TankTypeName(TankType type) {
    return GetTankSpec(type).name;
}

} // namespace tb
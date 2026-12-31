#include "heroes.hpp"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <vector>

namespace heroes {
namespace {

const Info kHeroes[] = {
    { 0x0000, "D.Va (Mech)" },
    { 0x0002, "Reaper" },
    { 0x0003, "Tracer" },
    { 0x0004, "Mercy" },
    { 0x0005, "Hanzo" },
    { 0x0006, "Torbjorn" },
    { 0x0007, "Reinhardt" },
    { 0x0008, "Pharah" },
    { 0x0009, "Winston" },
    { 0x000A, "Widowmaker" },
    { 0x0015, "Bastion" },
    { 0x0016, "Symmetra" },
    { 0x0020, "Zenyatta" },
    { 0x0029, "Genji" },
    { 0x0040, "Roadhog" },
    { 0x0042, "Cassidy" },
    { 0x0047, "Juno" },
    { 0x0065, "Junkrat" },
    { 0x0068, "Zarya" },
    { 0x006E, "Soldier: 76" },
    { 0x0079, "Lucio" },
    { 0x007A, "D.Va" },
    { 0x00DD, "Mei" },
    { 0x012E, "Sombra" },
    { 0x012F, "Doomfist" },
    { 0x013B, "Ana" },
    { 0x013E, "Orisa" },
    { 0x0195, "Brigitte" },
    { 0x01A2, "Moira" },
    { 0x01CA, "Wrecking Ball" },
    { 0x01EC, "Sojourn" },
    { 0x0200, "Ashe" },
    { 0x0206, "Echo" },
    { 0x0221, "Baptiste" },
    { 0x0231, "Kiriko" },
    { 0x0236, "Junker Queen" },
    { 0x023B, "Sigma" },
    { 0x028D, "Ramattra" },
    { 0x0291, "Lifeweaver" },
    { 0x030A, "Mauga" },
    { 0x031C, "Illari" },
    { 0x032A, "Freja" },
    { 0x032B, "Venture" },
    { 0x0362, "Hazard" },
    { 0x0365, "Juno (alt)" },
    { 0x03C3, "Wuyang" },
    { 0x0472, "Vendetta" },
    { 0x04C4, "Domina" },
    { 0x04D2, "Sierra" },
    { 0x04D8, "Emre" },
    { 0x04DD, "Anran" },
    { 0x04E3, "Mizuki" },
    { 0x052C, "Shion" },
    { 0x0542, "D.Mon" },
    { 0x0570, "Doctrine" },
    // بوتات التدريب / الرينج
    { 0x016C, "Training Bot (A)" },
    { 0x0337, "Tank Bot" },
    { 0x0339, "Training Bot (B)" },
    { 0x033C, "Training Bot" },
    { 0x0349, "Training Bot (C)" },
    { 0x035A, "Sniper Bot" },
    { 0x0363, "Training Bot (D)" },
    { 0x04E7, "Friendly Bot" },
    { 0x0516, "Jetpack Cat" },
};

const int kCount = static_cast<int>(sizeof(kHeroes) / sizeof(kHeroes[0]));

bool ieq(const std::string& a, const char* b) {
    size_t i = 0;
    for (; i < a.size() && b[i]; ++i) {
        if (std::tolower(static_cast<unsigned char>(a[i])) != std::tolower(static_cast<unsigned char>(b[i]))) return false;
    }
    return i == a.size() && b[i] == '\0';
}

} // namespace

const Info* all(int& count) {
    count = kCount;
    return kHeroes;
}

std::string nameOf(uint32_t id) {
    for (int i = 0; i < kCount; ++i) {
        if (kHeroes[i].id == id) return kHeroes[i].name;
    }
    char buf[32];
    std::snprintf(buf, sizeof(buf), "Hero 0x%04X", id);
    return buf;
}

uint32_t idOf(const std::string& name) {
    for (int i = 0; i < kCount; ++i) {
        if (ieq(name, kHeroes[i].name)) return kHeroes[i].id;
    }
    return 0;
}

} // namespace heroes

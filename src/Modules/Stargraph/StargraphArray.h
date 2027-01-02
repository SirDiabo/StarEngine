#pragma once
#include "Stargraph.h"
#include "Core/StringArrayText.h"
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

namespace StarArray {

inline std::string DefaultElementText(PinType type) {
    switch (type) {
        case PinType::Boolean: return "false";
        case PinType::Integer: return "0";
        case PinType::Float:   return "0.00";
        case PinType::Vec3:    return "0.00,0.00,0.00";
        case PinType::Rotator: return "0.00,0.00,0.00";
        default:               return "";
    }
}

inline bool ElementsEqual(PinType type, const std::string& a, const std::string& b) {
    switch (type) {
        case PinType::Float:
            return std::fabs(std::atof(a.c_str()) - std::atof(b.c_str())) < 0.0001;
        case PinType::Integer:
            return std::atoi(a.c_str()) == std::atoi(b.c_str());
        case PinType::Boolean: {
            bool av = (a == "true" || a == "1");
            bool bv = (b == "true" || b == "1");
            return av == bv;
        }
        case PinType::Vec3:
        case PinType::Rotator: {
            float ax = 0, ay = 0, az = 0, bx = 0, by = 0, bz = 0;
            std::sscanf(a.c_str(), "%f,%f,%f", &ax, &ay, &az);
            std::sscanf(b.c_str(), "%f,%f,%f", &bx, &by, &bz);
            return std::fabs(ax - bx) < 0.0001f && std::fabs(ay - by) < 0.0001f && std::fabs(az - bz) < 0.0001f;
        }
        default:
            return a == b;
    }
}

inline int IndexOf(PinType type, const std::vector<std::string>& items, const std::string& item) {
    for (size_t i = 0; i < items.size(); i++) {
        if (ElementsEqual(type, items[i], item)) return (int)i;
    }
    return -1;
}

}

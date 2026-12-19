#include "../src/arabic_shaper.h"
#include <cassert>
#include <string>
int main() {
    const std::string arabic = "\xD8\xA8\xD8\xA7\xD8\xA8"; // باب
    auto cps = hashwa_arabic::shape(hashwa_arabic::decode(arabic));
    assert(cps.size() == 3);
    assert(cps[0] == 0xFE91 && cps[1] == 0xFE8E && cps[2] == 0xFE8F);
    const std::string lam_alef = "\xD9\x84\xD8\xA7"; // لا
    auto la = hashwa_arabic::shape(hashwa_arabic::decode(lam_alef));
    assert(la.size() == 1 && la[0] == 0xFEFB);
    const std::string mixed = "تحميل GTA V 45.2 GB\nCUSA12345";
    const std::string reordered = ShapeArabicText(mixed);
    assert(reordered.find("GTA V") != std::string::npos);
    assert(reordered.find("45.2 GB") != std::string::npos);
    assert(reordered.find('\n') != std::string::npos);
    assert(hashwa_arabic::encode(hashwa_arabic::decode(arabic)) == arabic);
    return 0;
}
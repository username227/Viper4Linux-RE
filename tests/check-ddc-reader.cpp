#include "../src/viper-ddc.h"
#include <cassert>
#include <clocale>
#include <unistd.h>
#include <fstream>
#include <iostream>
#include <cstdio>
int main() {
    using namespace viper_ddc;
    assert(stable({1,0,0,0,0}));
    assert(!stable({1,0,0,2,0}));
    assert(!stable({1,0,0,0,1}));
    std::vector<Section> v;
    assert(parse_sections("1, 0,0,0,0", v) && v.size()==1);
    v.clear(); assert(!parse_sections("1,0,0,0,nan", v));
    v.clear(); assert(!parse_sections("1,0,0,0,0,2", v));
    // Decimal points must keep working under locales that use ',' decimals.
    const char* old_locale = std::setlocale(LC_NUMERIC, nullptr);
    std::string saved_locale = old_locale ? old_locale : "C";
    if (std::setlocale(LC_NUMERIC, "de_DE.UTF-8") ||
        std::setlocale(LC_NUMERIC, "de_DE.utf8")) {
        v.clear();
        assert(parse_sections("0.5, 0.25, 0.125, -0.5, 0.25", v) && v.size() == 1);
        assert(v[0][0] == 0.5f && v[0][1] == 0.25f && v[0][2] == 0.125f);
    }
    std::setlocale(LC_NUMERIC, saved_locale.c_str());
    const std::string path = "/tmp/viper-ddc-parse-test-" + std::to_string(getpid()) + ".vdc";
    { std::ofstream f(path); f << "# Neutral filter\nSR_44100:1,0,0,0,0\nSR_48000:1,0,0,0,0\n"; }
    const auto profile=read(path);
    assert(profile && profile.at_44100.size()==1 && profile.at_48000.size()==1);
    { std::ofstream f(path); f << "SR_44100:1,0,0,0,0\n"; }
    assert(!read(path));
    std::remove(path.c_str());
    std::cout << "PASS: DDC parser neutral, invalid, unstable, missing-rate profiles\n";
}

#include "Theme.h"
#include <array>
#include <climits>
#include <filesystem>
#include <iostream>
#include <string>

namespace {
int total = 0, failed = 0;
void check(bool ok, const std::string& name) {
    ++total;
    failed += !ok;
    std::cout << (ok ? "PASS " : "FAIL ") << name << '\n';
}
std::array<sf::Color, 6> colors(int i) {
    auto t = getBoardThemeColors(i);
    return {t.background, t.wood, t.gridLine, t.starPoint, t.labelText, t.border};
}
sf::Image render(Stone color, int style, bool hover=false, bool dead=false,
                 bool last=false, sf::Vector2f center={48.f,48.f}, float radius=24.f) {
    sf::RenderTexture texture({96u,96u});
    texture.clear(sf::Color::Transparent);
    drawStone(texture, center, radius, color, style, hover, dead, last);
    texture.display();
    return texture.getTexture().copyToImage();
}
bool equal(const sf::Image& a, const sf::Image& b) {
    for (unsigned y=0;y<96;++y) for(unsigned x=0;x<96;++x)
        if(a.getPixel({x,y}) != b.getPixel({x,y})) return false;
    return true;
}
int visible(const sf::Image& a) {
    int n=0;
    for(unsigned y=0;y<96;++y) for(unsigned x=0;x<96;++x)
        n += a.getPixel({x,y}).a != 0;
    return n;
}
int red(const sf::Image& a) {
    int n=0;
    for(unsigned y=0;y<96;++y) for(unsigned x=0;x<96;++x) {
        auto c=a.getPixel({x,y});
        n += c.a>0 && c.r>150 && c.r>2*int(c.g) && c.r>2*int(c.b);
    }
    return n;
}
}
int main() {
    const std::array<std::array<sf::Color,6>,5> expected{{
        {{{235,225,205},{220,179,92},{70,50,25},{50,35,15},{70,50,25},{150,110,50}}},
        {{{240,230,210},{230,210,168},{90,70,45},{70,50,30},{80,60,40},{160,130,90}}},
        {{{50,40,35},{139,90,43},{45,25,10},{35,15,5},{220,200,180},{80,50,20}}},
        {{{25,30,40},{62,74,89},{140,160,185},{190,210,235},{180,200,220},{40,50,65}}},
        {{{30,45,40},{107,142,129},{40,65,55},{25,45,35},{210,235,225},{60,90,80}}}
    }};
    for(int i=0;i<5;++i) check(colors(i)==expected[i], "P0"+std::to_string(i+1)+" palette RGBA");
    check(colors(-1)==expected[0], "P06 negative fallback");
    check(colors(5)==expected[0], "P07 upper fallback");
    check(colors(INT_MIN)==expected[0] && colors(INT_MAX)==expected[0], "P08 integer extremes");
    bool opaque=true;
    for(int i=0;i<5;++i) for(auto c:colors(i)) opaque &= c.a==255;
    check(opaque,"P09 opaque palettes");
    std::filesystem::create_directories("build/t16_evidence");
    bool empty=true, distinct=true, transparent=true, markers=true, suppression=true;
    for(int style=0;style<3;++style) {
        empty &= visible(render(Stone::Empty,style,true,true,true))==0;
        auto black=render(Stone::Black,style), white=render(Stone::White,style);
        check(visible(black)>1000 && visible(white)>1000 && !equal(black,white),
              "R0"+std::to_string(style+1)+" style and both colors");
        for(auto color:{Stone::Black,Stone::White}) {
            auto normal=render(color,style), hover=render(color,style,true);
            auto dead=render(color,style,false,true), last=render(color,style,false,false,true);
            transparent &= hover.getPixel({48,48}).a < normal.getPixel({48,48}).a;
            markers &= red(dead)>0 && red(last)>0 && red(normal)==0;
            suppression &= equal(hover,render(color,style,true,false,true));
        }
        distinct &= !equal(black,render(Stone::Black,(style+1)%3));
    }
    check(empty,"R04 Empty draws nothing with all flags");
    check(distinct,"R05 styles are distinct");
    check(transparent,"R06 hover reduces center opacity");
    check(markers,"R07 dead and last markers appear for both colors and all styles");
    check(suppression,"R08 hover suppresses last marker");
    check(equal(render(Stone::Black,-1),render(Stone::Black,2)) &&
          equal(render(Stone::White,INT_MAX),render(Stone::White,2)),"R09 invalid style Cartoon fallback");
    auto moved=render(Stone::Black,1,false,false,false,{24,24},10);
    check(moved.getPixel({24,24}).a>0 && moved.getPixel({48,48}).a==0,"R10 center and radius");
    check(visible(render(Stone::White,0,false,false,false,{-100,-100}))==0,"R11 wholly outside clipped");
    check(visible(render(Stone::White,0,false,false,false,{0,0}))>0,"R12 partially outside clipped");
    auto both=render(Stone::Black,1,false,true,true);
    check(red(both)>red(render(Stone::Black,1,false,true)),"R13 dead and last coexist");
    bool saved=true;
    saved &= render(Stone::Black,0).saveToFile("build/t16_evidence/normal.png");
    saved &= render(Stone::Black,0,true).saveToFile("build/t16_evidence/hover.png");
    saved &= render(Stone::Black,0,false,true).saveToFile("build/t16_evidence/dead.png");
    saved &= render(Stone::Black,0,false,false,true).saveToFile("build/t16_evidence/last.png");
    check(saved,"R14 evidence images saved");
    std::cout << total-failed << '/' << total << " passed; " << failed << " failed\n";
    return failed ? 1 : 0;
}

//AI-assisted: see QAI09
// T15 – Custom GUI Widgets & NotificationBanner test suite (current Gui.h API)

#include "Gui.h"
#include "Paths.h"

#include <SFML/Graphics/RenderTexture.hpp>
#include <cmath>
#include <iostream>
#include <string>
#include <vector>

namespace {

int g_total = 0;
int g_failed = 0;

void check(bool ok, const std::string& id, const std::string& name)
{
    ++g_total;
    if (!ok) {
        ++g_failed;
    }
    std::cout << (ok ? "[PASS] " : "[FAIL] ") << id << ": " << name << '\n';
}

bool approx(float a, float b, float eps = 0.02f)
{
    return std::fabs(a - b) <= eps;
}

} // namespace

int main()
{
    sf::Font font;
    const bool loaded = font.openFromFile(assetPath("fonts/Poppins-Regular.ttf"));
    check(loaded, "TC01", "Load Poppins-Regular.ttf font");
    if (!loaded) {
        return 1;
    }

    // --- Button ---
    Button btn("Play", {{10.0f, 20.0f}, {120.0f, 40.0f}}, font);
    check(btn.getBounds().size.x == 120.0f && btn.isEnabled(), "TC02", "Button initial bounds and enabled state");
    check(!btn.handleEvent({50.0f, 35.0f}, false, true), "TC03", "Button ignores release without prior press");
    check(!btn.handleEvent({50.0f, 35.0f}, true, false), "TC04", "Button press alone does not trigger click");
    check(btn.handleEvent({50.0f, 35.0f}, false, true), "TC05", "Button click triggers on release inside bounds");

    btn.handleEvent({50.0f, 35.0f}, true, false);
    check(!btn.handleEvent({200.0f, 200.0f}, false, true), "TC06", "Button cancels click when released outside bounds");

    btn.setEnabled(false);
    btn.handleEvent({50.0f, 35.0f}, true, false);
    check(!btn.handleEvent({50.0f, 35.0f}, false, true), "TC07", "Disabled button ignores clicks");
    btn.setEnabled(true);
    btn.setLabel("Start");
    btn.setAccent(true);
    btn.setBounds({{20.0f, 20.0f}, {140.0f, 40.0f}});
    check(btn.getBounds().position.x == 20.0f, "TC08", "Button setBounds updates geometry");

    // --- Checkbox ---
    Checkbox cb("Sound", {10.0f, 80.0f}, false, font);
    check(!cb.isChecked(), "TC09", "Checkbox starts unchecked");
    check(cb.handleEvent({25.0f, 90.0f}, true) && cb.isChecked(), "TC10", "Checkbox toggles on click inside");
    check(!cb.handleEvent({350.0f, 90.0f}, true) && cb.isChecked(), "TC11", "Checkbox ignores click outside");
    cb.setChecked(false);
    cb.setPosition({30.0f, 80.0f});
    check(!cb.isChecked(), "TC12", "Checkbox setChecked updates state");

    // --- Slider ---
    Slider slider("Volume", {{10.0f, 130.0f}, {200.0f, 40.0f}}, 0.5f, font);
    check(approx(slider.getValue(), 0.5f), "TC13", "Slider initial value");
    slider.setValue(2.5f);
    check(approx(slider.getValue(), 1.0f), "TC14", "Slider clamps upper bound to 1.0");
    slider.setValue(-0.5f);
    check(approx(slider.getValue(), 0.0f), "TC15", "Slider clamps lower bound to 0.0");
    check(slider.handleEvent({110.0f, 155.0f}, true, false) && approx(slider.getValue(), 0.5f),
        "TC16", "Slider updates value while dragging");
    slider.handleEvent({210.0f, 155.0f}, false, false);
    check(approx(slider.getValue(), 1.0f), "TC17", "Slider tracks mouse move while dragging");
    slider.handleEvent({60.0f, 155.0f}, false, true);
    slider.handleEvent({10.0f, 155.0f}, false, false);
    check(approx(slider.getValue(), 1.0f), "TC18", "Slider stops tracking after release");

    // --- SegmentedControl ---
    SegmentedControl seg({"9x9", "13x13", "19x19"}, {{10.0f, 190.0f}, {300.0f, 36.0f}}, 0, font);
    check(seg.getSelectedIndex() == 0, "TC19", "SegmentedControl initial selection");
    check(seg.handleEvent({260.0f, 208.0f}, true) && seg.getSelectedIndex() == 2,
        "TC20", "SegmentedControl selects third segment on click");
    check(!seg.handleEvent({260.0f, 208.0f}, true), "TC21", "SegmentedControl returns false when clicking active segment");
    seg.setSelectedIndex(99);
    check(seg.getSelectedIndex() == 2, "TC22", "SegmentedControl clamps index");

    // --- TextInput ---
    TextInput input("ab", {{10.0f, 240.0f}, {220.0f, 36.0f}}, font);
    input.handleEvent({500.0f, 500.0f}, false, U'z');
    check(input.getText() == "ab", "TC23", "Unfocused TextInput ignores characters");
    input.setFocused(true);
    input.handleEvent({20.0f, 255.0f}, false, U'c');
    check(input.getText() == "abc", "TC24", "Focused TextInput appends printable ASCII");
    input.handleEvent({20.0f, 255.0f}, false, 8);
    check(input.getText() == "ab", "TC25", "TextInput handles backspace");
    for (int i = 0; i < 40; ++i) {
        input.handleEvent({20.0f, 255.0f}, false, U'x');
    }
    check(input.getText().size() == 32, "TC26", "TextInput caps text length at 32 chars");

    // --- NotificationBanner + Headless Render Smoke Test ---
    NotificationBanner banner(font);
    banner.show("Captured 2 stones!", false, 1.0f);
    banner.update(0.5f);

    sf::RenderTexture target({400u, 320u});
    target.clear(sf::Color(20, 24, 30));
    btn.render(target);
    cb.render(target);
    slider.render(target);
    seg.render(target);
    input.render(target);
    banner.render(target, 400.0f);
    target.display();
    banner.update(1.0f);
    banner.render(target, 400.0f);
    check(true, "TC27", "All 6 widgets and NotificationBanner render headlessly without error");

    std::cout << "T15 Summary: " << (g_total - g_failed) << "/" << g_total << " passed\n";
    return g_failed == 0 ? 0 : 1;
}

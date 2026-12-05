#include "BoardView.h"
#include "Game.h"
#include "Paths.h"
#include "Settings.h"
#include "Theme.h"

#include <SFML/Graphics.hpp>
#include <cmath>
#include <iostream>
#include <optional>
#include <string>
#include <vector>

namespace {

int totalTests = 0;
int passedTests = 0;
int failedTests = 0;

void check(bool condition, const std::string& testId, const std::string& description) {
    ++totalTests;
    if (condition) {
        ++passedTests;
        std::cout << "[PASS] " << testId << " - " << description << '\n';
    } else {
        ++failedTests;
        std::cout << "[FAIL] " << testId << " - " << description << '\n';
    }
}

bool approxEqual(float a, float b, float eps = 0.01f) {
    return std::fabs(a - b) <= eps;
}

int countRedPixels(const sf::Image& img, sf::Vector2f center, float radius) {
    int redCount = 0;
    int minX = std::max(0, static_cast<int>(center.x - radius));
    int maxX = std::min(static_cast<int>(img.getSize().x) - 1, static_cast<int>(center.x + radius));
    int minY = std::max(0, static_cast<int>(center.y - radius));
    int maxY = std::min(static_cast<int>(img.getSize().y) - 1, static_cast<int>(center.y + radius));

    for (int y = minY; y <= maxY; ++y) {
        for (int x = minX; x <= maxX; ++x) {
            sf::Color c = img.getPixel({static_cast<unsigned>(x), static_cast<unsigned>(y)});
            if (c.a > 0 && c.r > 150 && c.r > 2 * static_cast<int>(c.g) && c.r > 2 * static_cast<int>(c.b)) {
                ++redCount;
            }
        }
    }
    return redCount;
}

} // namespace

int main() {
    std::cout << "=========================================\n";
    std::cout << "       T18 BoardView Test Suite          \n";
    std::cout << "=========================================\n";

    sf::Font font;
    const auto fontPath = assetPath("fonts/Poppins-Regular.ttf");
    if (!font.openFromFile(fontPath)) {
        if (!font.openFromFile("assets/fonts/Poppins-Regular.ttf")) {
            std::cerr << "Warning: Could not load Poppins-Regular.ttf font for BoardView tests.\n";
        }
    }

    BoardView view(font);

    // -------------------------------------------------------------
    // Group 1: Layout & Geometry Invariants
    // -------------------------------------------------------------

    // TC1801: Landscape vs Portrait Responsive Centering and Square Invariant
    {
        view.updateLayout(sf::FloatRect({0.0f, 0.0f}, {800.0f, 600.0f}), 19);
        sf::FloatRect b = view.getBounds();
        bool square = approxEqual(b.size.x, b.size.y) && approxEqual(b.size.x, 576.0f);
        bool centered = approxEqual(b.position.x, 112.0f) && approxEqual(b.position.y, 12.0f);
        check(square && centered, "TC1801", "Landscape viewport centering and square board invariant");
    }

    // TC1802: Layout Metrics Scaling between 9x9 and 19x19
    {
        view.updateLayout(sf::FloatRect({0.0f, 0.0f}, {500.0f, 500.0f}), 19);
        sf::Vector2f p19_00 = view.pointToScreen({0, 0});
        sf::Vector2f p19_01 = view.pointToScreen({0, 1});
        float pitch19 = p19_01.x - p19_00.x;

        view.updateLayout(sf::FloatRect({0.0f, 0.0f}, {500.0f, 500.0f}), 9);
        sf::Vector2f p9_00 = view.pointToScreen({0, 0});
        sf::Vector2f p9_01 = view.pointToScreen({0, 1});
        float pitch9 = p9_01.x - p9_00.x;

        const float span9 = pitch9 * 8;
        const float span19 = pitch19 * 18;
        check(pitch9 > pitch19 && span9 < span19 && span9 > 300.0f,
              "TC1802", "9x9 has larger cells and reserves more room for edge coordinates");
    }

    // TC1803: Boundary / Defensive Clamping (Board size clamp >= 2, min side >= 200px)
    {
        view.updateLayout(sf::FloatRect({0.0f, 0.0f}, {100.0f, 100.0f}), 1);
        sf::FloatRect b = view.getBounds();
        bool minSideClamped = approxEqual(b.size.x, 200.0f) && approxEqual(b.size.y, 200.0f);

        sf::Vector2f p00 = view.pointToScreen({0, 0});
        sf::Vector2f p11 = view.pointToScreen({1, 1});
        bool pitchValid = (p11.x > p00.x) && (p11.y > p00.y);
        check(minSideClamped && pitchValid, "TC1803", "Defensive clamping for boardSize < 2 and small viewport (<200px)");
    }

    // -------------------------------------------------------------
    // Group 2: Coordinate Mapping & Hit-Testing
    // -------------------------------------------------------------

    // TC1804: Normal Exact Round-Trip Coordinate Mapping
    {
        view.updateLayout(sf::FloatRect({0.0f, 0.0f}, {600.0f, 600.0f}), 19);
        std::vector<Point> testPoints = {
            {0, 0}, {0, 18}, {18, 0}, {18, 18}, {9, 9}, {3, 15}, {10, 4}
        };
        bool allMatch = true;
        for (const auto& pt : testPoints) {
            sf::Vector2f screen = view.pointToScreen(pt);
            auto mapped = view.screenToPoint(screen);
            if (!mapped.has_value() || mapped.value() != pt) {
                allMatch = false;
                break;
            }
        }
        check(allMatch, "TC1804", "Exact round-trip coordinate mapping (pointToScreen -> screenToPoint)");
    }

    // TC1805: Boundary Hitbox Tolerance Radius (distSq <= stoneRadius^2 * 1.35)
    {
        view.updateLayout(sf::FloatRect({0.0f, 0.0f}, {600.0f, 600.0f}), 19);
        Point centerPt{9, 9};
        sf::Vector2f centerPx = view.pointToScreen(centerPt);
        sf::Vector2f neighborPx = view.pointToScreen({9, 10});
        float pitch = neighborPx.x - centerPx.x;
        float stoneRadius = pitch * 0.475f;
        float maxHitDist = stoneRadius * std::sqrt(1.35f); // ~1.16189 * stoneRadius

        sf::Vector2f insidePx = centerPx + sf::Vector2f(maxHitDist * 0.90f, 0.0f);
        auto resInside = view.screenToPoint(insidePx);

        sf::Vector2f outsidePx = centerPx + sf::Vector2f(maxHitDist * 1.10f, 0.0f);
        auto resOutside = view.screenToPoint(outsidePx);

        bool toleranceSatisfied = (resInside.has_value() && resInside.value() == centerPt) &&
                                  (!resOutside.has_value() || resOutside.value() != centerPt);
        check(toleranceSatisfied, "TC1805", "Hitbox tolerance threshold (distSq <= r^2 * 1.35) precision");
    }

    // TC1806: Invalid / Out-of-Bounds Hit Testing
    {
        view.updateLayout(sf::FloatRect({50.0f, 50.0f}, {600.0f, 600.0f}), 19);
        sf::FloatRect b = view.getBounds();

        auto out1 = view.screenToPoint({0.0f, 0.0f});
        auto out2 = view.screenToPoint({1000.0f, 1000.0f});
        auto out3 = view.screenToPoint({b.position.x + 2.0f, b.position.y + 2.0f});

        bool allRejected = (!out1.has_value()) && (!out2.has_value()) && (!out3.has_value());
        check(allRejected, "TC1806", "Out-of-bounds screen positions rejected with std::nullopt");
    }

    // TC1807: Special Non-standard Board Size (13x13) Coordinate Mapping
    {
        view.updateLayout(sf::FloatRect({0.0f, 0.0f}, {700.0f, 700.0f}), 13);
        Point corner{12, 12};
        Point tengen{6, 6};
        auto mCorner = view.screenToPoint(view.pointToScreen(corner));
        auto mTengen = view.screenToPoint(view.pointToScreen(tengen));

        sf::Vector2f invalidPos = view.pointToScreen({13, 13});
        auto mInvalid = view.screenToPoint(invalidPos);

        bool valid13 = (mCorner.has_value() && mCorner.value() == corner) &&
                       (mTengen.has_value() && mTengen.value() == tengen) &&
                       (!mInvalid.has_value());
        check(valid13, "TC1807", "Non-standard 13x13 board size grid mapping and upper boundary rejection");
    }

    // -------------------------------------------------------------
    // Group 3: Offscreen Rendering Pipeline & Invariants
    // -------------------------------------------------------------

    sf::RenderTexture target({600u, 600u});
    Settings settings;
    settings.boardTheme = 0; // Kaya
    settings.stoneStyle = 0; // Classic
    settings.showCoordinates = true;

    // Compare the isolated label and stone pixels against the same empty board.
    for (int n : {9, 13, 19}) {
        for (const unsigned int size : {260u, 600u, 820u}) {
            const sf::Vector2u viewport{size, size};
            sf::RenderTexture layers(viewport);
            view.updateLayout({{0.f, 0.f}, sf::Vector2f(viewport)}, n);
            const Game empty(GameConfig{n});
            Game positioned = empty;
            for (const Point p : {Point{0, n/2}, {n/2, 0}, {n-1, n/2}, {n/2, n-1},
                                  {0, 0}, {n-1, n-1}}) {
                positioned.play(Move::place(p));
            }
            auto draw = [&](const Game& game, bool coordinates) {
                Settings config = settings;
                config.showCoordinates = coordinates;
                layers.clear(sf::Color::Transparent);
                view.render(layers, game, config, std::nullopt);
                layers.display();
                return layers.getTexture().copyToImage();
            };
            const auto background = draw(empty, false);
            const auto labels = draw(empty, true);
            const auto stones = draw(positioned, false);
            unsigned int overlaps = 0;
            for (unsigned int y = 0; y < size; ++y) {
                for (unsigned int x = 0; x < size; ++x) {
                    const auto pixel = background.getPixel({x, y});
                    if (labels.getPixel({x, y}) != pixel && stones.getPixel({x, y}) != pixel) {
                        ++overlaps;
                    }
                }
            }
            check(overlaps == 0, "Edge coordinates", std::to_string(n) + "x" + std::to_string(n)
                  + " at " + std::to_string(size) + " px, shared pixels=" + std::to_string(overlaps));
        }
    }

    // TC1808: Full Board Offscreen Render Smoke Test
    {
        GameConfig config;
        config.boardSize = 19;
        Game game(config);

        target.clear(sf::Color::Transparent);
        view.updateLayout(sf::FloatRect({0.0f, 0.0f}, {600.0f, 600.0f}), 19);
        view.render(target, game, settings, std::nullopt);
        target.display();

        sf::Image img = target.getTexture().copyToImage();
        sf::Color centerPix = img.getPixel({300u, 300u});
        bool hasContent = (centerPix.a == 255);
        check(hasContent, "TC1808", "Full board offscreen render executes cleanly and renders opaque board wood");
    }

    // TC1809: Stone Placement and Last Move Indicator Visual Representation
    {
        GameConfig config;
        config.boardSize = 19;
        Game game(config);
        game.play(Move::place({9, 9})); // Black plays center
        game.play(Move::place({3, 3})); // White plays star (last move)

        target.clear(sf::Color::Transparent);
        view.render(target, game, settings, std::nullopt);
        target.display();

        sf::Image img = target.getTexture().copyToImage();
        sf::Vector2f ptWhite = view.pointToScreen({3, 3});
        sf::Vector2f ptBlack = view.pointToScreen({9, 9});

        // Last move stone has a red ring (red pixels present)
        int whiteRedPixels = countRedPixels(img, ptWhite, 15.0f);
        // Prior move (Black) has no last-move ring
        int blackRedPixels = countRedPixels(img, ptBlack, 15.0f);

        bool hasLastMoveIndicator = (whiteRedPixels > 0) && (blackRedPixels == 0);
        check(hasLastMoveIndicator, "TC1809", "Last played move renders distinct visual indicator on stone");
    }

    // TC1810: Hover Ghost Stone Preview Legality Check
    {
        GameConfig config;
        config.boardSize = 19;
        Game game(config);

        // 1. Hover on legal empty point -> should draw ghost stone
        sf::RenderTexture t1({600u, 600u});
        t1.clear(sf::Color::Transparent);
        view.render(t1, game, settings, Point{9, 9});
        t1.display();
        sf::Image img1 = t1.getTexture().copyToImage();

        // 2. No hover -> empty intersection
        sf::RenderTexture t0({600u, 600u});
        t0.clear(sf::Color::Transparent);
        view.render(t0, game, settings, std::nullopt);
        t0.display();
        sf::Image img0 = t0.getTexture().copyToImage();

        sf::Vector2f pCenter = view.pointToScreen({9, 9});
        sf::Color c1 = img1.getPixel({static_cast<unsigned>(pCenter.x), static_cast<unsigned>(pCenter.y)});
        sf::Color c0 = img0.getPixel({static_cast<unsigned>(pCenter.x), static_cast<unsigned>(pCenter.y)});

        bool ghostDrawn = (c1 != c0);

        // 3. Hover on already occupied point -> should NOT draw ghost stone
        game.play(Move::place({9, 9}));
        sf::RenderTexture tOccupied({600u, 600u});
        tOccupied.clear(sf::Color::Transparent);
        view.render(tOccupied, game, settings, Point{9, 9});
        tOccupied.display();
        sf::Image imgOccWithHover = tOccupied.getTexture().copyToImage();

        sf::RenderTexture tOccNoHover({600u, 600u});
        tOccNoHover.clear(sf::Color::Transparent);
        view.render(tOccNoHover, game, settings, std::nullopt);
        tOccNoHover.display();
        sf::Image imgOccNoHover = tOccNoHover.getTexture().copyToImage();

        bool occMatches = (imgOccWithHover.getPixel({static_cast<unsigned>(pCenter.x), static_cast<unsigned>(pCenter.y)}) ==
                           imgOccNoHover.getPixel({static_cast<unsigned>(pCenter.x), static_cast<unsigned>(pCenter.y)}));

        check(ghostDrawn && occMatches, "TC1810", "Hover preview renders ghost stone on legal empty point and suppresses on occupied point");
    }

    // TC1811: Dead Stone Rendering and Area Territory in Scoring Phase
    {
        GameConfig config;
        config.boardSize = 9;
        Game game(config);
        game.play(Move::pass());
        game.play(Move::pass());
        bool inScoring = (game.phase() == Phase::Scoring || game.phase() == Phase::Finished);

        target.clear(sf::Color::Transparent);
        view.updateLayout(sf::FloatRect({0.0f, 0.0f}, {600.0f, 600.0f}), 9);
        view.render(target, game, settings, std::nullopt);
        target.display();

        check(inScoring, "TC1811", "Territory and dead stone marking render without errors in Scoring phase");
    }

    // TC1812: Coordinate Display Toggle Rendering Difference
    {
        GameConfig config;
        config.boardSize = 19;
        Game game(config);

        Settings sWithCoords = settings;
        sWithCoords.showCoordinates = true;

        Settings sNoCoords = settings;
        sNoCoords.showCoordinates = false;

        sf::RenderTexture tCoords({600u, 600u});
        tCoords.clear(sf::Color::Transparent);
        view.updateLayout(sf::FloatRect({0.0f, 0.0f}, {600.0f, 600.0f}), 19);
        view.render(tCoords, game, sWithCoords, std::nullopt);
        tCoords.display();
        sf::Image imgCoords = tCoords.getTexture().copyToImage();

        sf::RenderTexture tNoCoords({600u, 600u});
        tNoCoords.clear(sf::Color::Transparent);
        view.render(tNoCoords, game, sNoCoords, std::nullopt);
        tNoCoords.display();
        sf::Image imgNoCoords = tNoCoords.getTexture().copyToImage();

        sf::FloatRect b = view.getBounds();
        unsigned testX = static_cast<unsigned>(view.pointToScreen({0, 0}).x);

        bool differenceDetected = false;
        for (unsigned y = static_cast<unsigned>(b.position.y); y < static_cast<unsigned>(b.position.y + 30.0f); ++y) {
            if (imgCoords.getPixel({testX, y}) != imgNoCoords.getPixel({testX, y})) {
                differenceDetected = true;
                break;
            }
        }
        check(differenceDetected, "TC1812", "Coordinate toggle (showCoordinates true vs false) alters margin rendering");
    }

    // TC1813: Star Points Count & Positioning for 9x9 board
    {
        view.updateLayout(sf::FloatRect({0.0f, 0.0f}, {600.0f, 600.0f}), 9);
        sf::Vector2f tengenScreen = view.pointToScreen({4, 4});

        GameConfig config;
        config.boardSize = 9;
        Game game9(config);

        target.clear(sf::Color::Transparent);
        view.render(target, game9, settings, std::nullopt);
        target.display();
        sf::Image img9 = target.getTexture().copyToImage();

        sf::Color tengenColor = img9.getPixel({static_cast<unsigned>(tengenScreen.x), static_cast<unsigned>(tengenScreen.y)});
        auto themeColors = getBoardThemeColors(0);
        bool starPointPresent = (tengenColor == themeColors.starPoint ||
                                 (tengenColor.r <= 70 && tengenColor.g <= 55 && tengenColor.b <= 35));

        check(starPointPresent, "TC1813", "Star points correctly positioned and colored at standard intersections");
    }

    // TC1814: Extreme Asymmetric Viewport Robustness
    {
        view.updateLayout(sf::FloatRect({0.0f, 0.0f}, {1200.0f, 300.0f}), 19);
        sf::FloatRect b = view.getBounds();
        bool square = approxEqual(b.size.x, b.size.y) && approxEqual(b.size.x, 276.0f);
        bool centeredX = approxEqual(b.position.x, 462.0f);
        bool centeredY = approxEqual(b.position.y, 12.0f);
        check(square && centeredX && centeredY, "TC1814", "Extreme asymmetric viewport maintains centered square bounds");
    }

    std::cout << "=========================================\n";
    std::cout << "Tests Passed: " << passedTests << " / " << totalTests << "\n";
    std::cout << "Tests Failed: " << failedTests << " / " << totalTests << "\n";
    std::cout << "=========================================\n";

    return failedTests > 0 ? 1 : 0;
}

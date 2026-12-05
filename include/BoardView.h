// The bridge that connect Go Core to the representative
// Responsive Layout
// Mapping Coordination = pixel -> coordinate = screenToPoint
// pointToScreen
// rendering

#pragma once

#include "Board.h" // Point struct + Board class
#include "Game.h" // Game class + Phase enum + Move struct + ScoreBreakdown
#include "Settings.h" // User settings
#include "Theme.h" // BoardTheme + drawStone()

#include <SFML/Graphics.hpp>
#include <optional>
#include <vector>

class BoardView {
public:
    BoardView(const sf::Font& font); // constructor

    void updateLayout(sf::FloatRect availableArea, int boardSize); // input allocated rectangle display area + gridline => Calculate the mathematical size when windows change (responsive) or different board size
    std::optional<Point> screenToPoint(const sf::Vector2f& screenPos) const; // Screen -> Board = input pointer coordinate (x, y) -> determine whether it is valid
    sf::Vector2f pointToScreen(Point point) const; // Board -> Screen
    sf::FloatRect getBounds() const { return bounds_; } // Return a rectangle surround the board boundaries => Helper function for sceenToPoint -> determine validation

    void render(sf::RenderTarget& target, const Game& game, const Settings& settings, const std::optional<Point>& hoverPoint); // drawing board

private:
    void renderGrid(sf::RenderTarget& target, int size, const BoardThemeColors& colors, bool showCoords); // drawing horizontal + vertical line
    void renderStarPoints(sf::RenderTarget& target, int size, const BoardThemeColors& colors); // Star Points
    void renderCoordinates(sf::RenderTarget& target, int size, const BoardThemeColors& colors); // drawing print letter digit coordinate on board A B C D E ... and 1 2 3 4 ...
    void renderAreaTerritory(sf::RenderTarget& target, const Game& game); // drawing small square -> marking territory being controlled by Black/White after finishing the game.

    const sf::Font& font_;
    sf::FloatRect bounds_; // defining root position + w, h 
    float margin_ = 40.0f; // margin = padding
    float cellPitch_ = 32.0f; // Cell length/height
    float stoneRadius_ = 14.0f; // Stone Radius
    int boardSize_ = 19; // Default board size
};

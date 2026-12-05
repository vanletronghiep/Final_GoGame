#pragma once

#include "Settings.h"
#include "Types.h"


#include <SFML/Graphics.hpp>
#include <string>

struct BoardThemeColors 
{
    sf::Color background;
    sf::Color wood;
    sf::Color gridLine;
    sf::Color starPoint;
    sf::Color labelText;
    sf::Color border;
};

BoardThemeColors getBoardThemeColors(int themeIndex);

void drawStone(sf::RenderTarget& target, sf::Vector2f center, float radius, Stone color,
    int styleIndex, bool isHover = false, bool isDead = false, bool isLastMove = false);
//sf::RenderTarget& - Object received drawing
//sf::Vector2f center - Center coordinate
//float radius
//color - takes from type.h - black/white/empty
//styleIndex - Classic/Modern/Cartoon
//isHover - false/true - if true -> draw an half opacity stone to see the move at the pointer
//isDead - scoring phase -> deadstones - if true => blur + X
//isLastMove - if true -> create a red circle for player to easily recognize their lastest move
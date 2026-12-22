#include "GameScene.h"
#include "EarthNode.h"
#include "Satellite.h"
#include "AlienFleet.h"
#include <vector>
#include <sstream>
#include <random>
#include <cmath>

USING_NS_CC;

// Redraws the starfield so it covers the visible area at the given zoom. Stars thin out as the view zooms out.
// The layout uses a fixed seed, so it stays the same at every zoom level.
static void buildStarfield(DrawNode* layers[3], float scale, Vec2 worldPos, Vec2 origin, Size size)
{
    const int tile = Ship::STAR_TILE_SIZE;
    const int layerStars[3] = { 120, 80, 40 };
    const float layerRadius[3] = { 0.4f, 0.7f, 1.1f };
    float frac = scale >= 0.5f ? 1.0f : (scale / 0.5f) * (scale / 0.5f);
    float ax = (origin.x - worldPos.x) / scale;
    float ay = (origin.y - worldPos.y) / scale;
    float bx = (origin.x + size.width - worldPos.x) / scale;
    float by = (origin.y + size.height - worldPos.y) / scale;
    int kx0 = (int)floor(ax / tile) - 2, kx1 = (int)ceil(bx / tile) + 2;
    int ky0 = (int)floor(ay / tile) - 2, ky1 = (int)ceil(by / tile) + 2;
    for (int layer = 0; layer < 3; ++layer) {
        layers[layer]->clear();
    }
    // Too many tiles to draw: the view is zoomed out so far that the stars are sub-pixel. Leave the layers empty.
    if ((kx1 - kx0 + 1) * (ky1 - ky0 + 1) > 600) {
        return;
    }
    std::mt19937 rng(1234);
    for (int layer = 0; layer < 3; ++layer) {
        int keep = (int)ceil(layerStars[layer] * frac);
        for (int i = 0; i < layerStars[layer]; ++i) {
            float x = (float)(rng() % tile);
            float y = (float)(rng() % tile);
            float radius = layerRadius[layer] * (0.5f + (rng() % 100) / 100.0f);
            float brightness = 0.5f + (rng() % 50) / 100.0f;
            if (i >= keep) {
                continue;
            }
            for (int kx = kx0; kx <= kx1; ++kx) {
                for (int ky = ky0; ky <= ky1; ++ky) {
                    layers[layer]->drawDot(Vec2(x + kx * tile, y + ky * tile), radius, Color4F(1.0f, 1.0f, 1.0f, brightness));
                }
            }
        }
    }
}

Scene* GameScene::createScene()
{
    // 'scene' is an autorelease object
    auto scene = Scene::create();
    
    // 'layer' is an autorelease object
    auto layer = GameScene::create();

    // add layer as a child to scene
    scene->addChild(layer);

    // return the scene
    return scene;
}

// on "init" you need to initialize your instance
bool GameScene::init()
{
    ///////////////////////////////
    // 1. super init first
    if ( !Layer::init() )
    {
        return false;
    }
    
    Size visibleSize = Director::getInstance()->getVisibleSize();
    Vec2 origin = Director::getInstance()->getVisibleOrigin();

    /////////////////////////////
    // 2. add a menu item with "X" image, which is clicked to quit the program
    //    you may modify it.

    // add a "close" icon to exit the progress. it's an autorelease object
    auto closeItem = MenuItemImage::create(
                                           "CloseNormal.png",
                                           "CloseSelected.png",
                                           CC_CALLBACK_1(GameScene::menuCloseCallback, this));
    
    closeItem->setPosition(Vec2(origin.x + visibleSize.width - closeItem->getContentSize().width/2 ,
                                origin.y + closeItem->getContentSize().height/2));

    // create menu, it's an autorelease object
    auto menu = Menu::create(closeItem, NULL);
    menu->setPosition(Vec2::ZERO);
    this->addChild(menu, 1);
    
    auto label = Label::createWithTTF("Blockspace", "fonts/Marker Felt.ttf", 24);
    
    // position the label on the center of the screen
    label->setPosition(Vec2(origin.x + visibleSize.width/2,
                            origin.y + visibleSize.height - label->getContentSize().height));

    label->setColor(cocos2d::Color3B(190, 230, 240));
    // add the label as a child to this layer
    this->addChild(label, 1);

    // Captain's console: a slim glass bar with pointed ends along the bottom centre, holding three inline readouts.
    const float hudW = 312.0f, hudH = 24.0f, cut = 9.0f;
    const float cx = origin.x + visibleSize.width / 2, baseY = origin.y + 6.0f;
    const float hudTop = baseY + hudH, hudMid = baseY + hudH / 2;
    const float hl = cx - hudW / 2, hr = cx + hudW / 2;
    auto console = DrawNode::create();
    // The bar's outline, grown by e pixels on every side for the glow.
    auto barShape = [&](float e, Vec2 *v) {
        v[0] = Vec2(hl + cut, baseY - e); v[1] = Vec2(hr - cut, baseY - e); v[2] = Vec2(hr + e, hudMid);
        v[3] = Vec2(hr - cut, hudTop + e); v[4] = Vec2(hl + cut, hudTop + e); v[5] = Vec2(hl - e, hudMid);
    };
    Vec2 bar[6];
    for (int g = 3; g >= 1; --g) {
        barShape(g * 1.5f, bar);
        console->drawSolidPoly(bar, 6, Color4F(0.2f, 0.8f, 1.0f, 0.05f));
    }
    barShape(0.0f, bar);
    console->drawPolygon(bar, 6, Color4F(0.02f, 0.05f, 0.08f, 0.8f), 1.0f, Color4F(0.3f, 0.9f, 1.0f, 0.8f));
    // Faint scanlines inside the glass, clipped to the pointed ends.
    for (float y = baseY + 3.0f; y < hudTop - 2.0f; y += 3.0f) {
        const float inset = cut * fabsf(y - hudMid) / (hudH / 2) + 2.0f;
        console->drawLine(Vec2(hl + inset, y), Vec2(hr - inset, y), Color4F(0.3f, 0.9f, 1.0f, 0.05f));
    }
    // A bright sheen along the top edge and bright points at each end.
    console->drawLine(Vec2(hl + cut + 4.0f, hudTop - 2.0f), Vec2(hr - cut - 4.0f, hudTop - 2.0f), Color4F(0.6f, 0.95f, 1.0f, 0.3f));
    console->drawDot(Vec2(hl, hudMid), 1.5f, Color4F(0.5f, 1.0f, 1.0f, 1.0f));
    console->drawDot(Vec2(hr, hudMid), 1.5f, Color4F(0.5f, 1.0f, 1.0f, 1.0f));
    this->addChild(console, 1);

    // Three readouts in a row: a small amber tag at the left of each field, with the value right-aligned.
    const float fieldW = (hudW - 2 * cut) / 3;
    const char *names[3] = { "X", "Y", "SPD" };
    Label *readouts[3];
    for (int i = 0; i < 3; ++i) {
        const float fx = hl + cut + i * fieldW;
        if (i > 0) {
            console->drawLine(Vec2(fx, baseY + 5.0f), Vec2(fx, hudTop - 5.0f), Color4F(0.3f, 0.9f, 1.0f, 0.35f));
        }
        auto name = Label::createWithTTF(names[i], "fonts/ShareTechMono-Regular.ttf", 8);
        name->setAnchorPoint(Vec2(0.0f, 0.5f));
        name->setColor(cocos2d::Color3B(240, 170, 80));
        name->setPosition(fx + 6.0f, hudMid);
        this->addChild(name, 2);
        readouts[i] = Label::createWithTTF("0", "fonts/ShareTechMono-Regular.ttf", 13);
        readouts[i]->setAnchorPoint(Vec2(1.0f, 0.5f));
        readouts[i]->setColor(cocos2d::Color3B(140, 245, 255));
        readouts[i]->setPosition(fx + fieldW - 6.0f, hudMid);
        this->addChild(readouts[i], 2);
    }
    this->lblCoords = readouts[0];

    // World node holds the stars, planet and ship. Zoom scales only this node.
    auto world = Node::create();
    this->addChild(world, 0);

    // Three star layers at different depths. Each scrolls at a different fraction of the ship's movement.
    auto farStars = DrawNode::create();
    auto midStars = DrawNode::create();
    auto nearStars = DrawNode::create();
    DrawNode* layers[3] = { farStars, midStars, nearStars };
    const int layerStars[3] = { 120, 80, 40 };
    const float layerRadius[3] = { 0.4f, 0.7f, 1.1f };
    const int tile = Ship::STAR_TILE_SIZE;
    for (int layer = 0; layer < 3; ++layer) {
        for (int i = 0; i < layerStars[layer]; ++i) {
            float x = (float)(rand() % tile);
            float y = (float)(rand() % tile);
            float radius = layerRadius[layer] * (0.5f + (rand() % 100) / 100.0f);
            float brightness = 0.5f + (rand() % 50) / 100.0f;
            for (int tx = 0; tx < 3; ++tx) {
                for (int ty = 0; ty < 3; ++ty) {
                    layers[layer]->drawDot(Vec2(x + tx * tile, y + ty * tile), radius, Color4F(1.0f, 1.0f, 1.0f, brightness));
                }
            }
        }
        world->addChild(layers[layer], layer - 4);
    }

    // Earth scaled to a 100-mile ship (1 px = 6,706 m): radius 950 px, drawn in world coordinates.
    auto planet = EarthNode::create();
    planet->drawSolidCircle(Vec2::ZERO, Ship::PLANET_RADIUS + 20, 0, 180, Color4F(0.5f, 0.8f, 1.0f, 0.25f));
    planet->drawSolidCircle(Vec2::ZERO, Ship::PLANET_RADIUS, 0, 360, Color4F(0.1f, 0.35f, 0.7f, 1.0f));
    // Real country outlines, projected onto the visible hemisphere by /tmp/make_earth.py.
    // Coordinates are in units of the planet radius.
    std::string mapData = FileUtils::getInstance()->getStringFromFile("earth_map.txt");
    std::istringstream mapStream(mapData);
    std::string kind;
    const float R = (float)Ship::PLANET_RADIUS;
    std::vector<V2F_C4B_T2F> corners;
    while (mapStream >> kind) {
        if (kind == "T") {
            float c[9], x[3], y[3];
            for (float &v : c) {
                mapStream >> v;
            }
            for (int i = 0; i < 3; i++) {
                mapStream >> x[i] >> y[i];
            }
            for (int i = 0; i < 3; i++) {
                corners.push_back(V2F_C4B_T2F{Vec2(x[i] * R, y[i] * R), Color4B(Color4F(c[i * 3], c[i * 3 + 1], c[i * 3 + 2], 1.0f)), Tex2F(0.0f, 0.0f)});
            }
        }
        
    }
    
    
    
    
    planet->addColouredTriangles(corners);
    world->addChild(planet, -1);
    // About 11,000 active satellites, split across orbit types (see SatellitePopulation.cpp).
    Satellite::populate(planet, 11000);

    auto ship = new Ship(this->lblCoords, farStars, midStars, nearStars, planet);
    ship->setReadouts(readouts[0], readouts[1], readouts[2]);

    // position the sprite on the center of the screen
    ship->setPosition(Vec2(visibleSize.width/2 + origin.x, visibleSize.height/2 + origin.y));

    // add the sprite as a child to this layer
    world->addChild(ship, 0);

    // Alien saucers ride on Earth's node, so they follow the planet's motion and share its coordinates.
    AlienFleet* fleet = AlienFleet::create(planet, ship, visibleSize.height);
    planet->addChild(fleet, 2);

    // Lock tab: the fleet draws it on top of the console bar, and only while a target is locked.
    {
        auto lockTab = DrawNode::create();
        lockTab->setPosition(cx, hudTop + 9.0f);
        this->addChild(lockTab, 1);
        auto lockLabel = Label::createWithTTF("", "fonts/ShareTechMono-Regular.ttf", 10);
        lockLabel->setPosition(cx + 5.0f, hudTop + 9.0f);
        lockLabel->setColor(Color3B(255, 130, 115));
        lockLabel->setVisible(false);
        this->addChild(lockLabel, 2);
        fleet->setLockDisplay(lockTab, lockLabel);
    }

    // Shield status: sits above the console's right end, opposite the lock tab.
    {
        auto shieldLabel = Label::createWithTTF("", "fonts/ShareTechMono-Regular.ttf", 10);
        shieldLabel->setAnchorPoint(Vec2(1.0f, 0.5f));
        shieldLabel->setPosition(hr - 6.0f, hudTop + 9.0f);
        this->addChild(shieldLabel, 2);
        fleet->setShieldLabel(shieldLabel);
    }

    // Ability bar: Q, W, E, R and F slots above the console centre.
    {
        auto abilityBar = DrawNode::create();
        abilityBar->setPosition(cx, hudTop + 36.0f);
        this->addChild(abilityBar, 2);
        const char *keys[5] = {"Q", "W", "E", "R", "F"};
        Label *cds[5] = {nullptr, nullptr, nullptr, nullptr, nullptr};
        for (int i = 0; i < 5; i++) {
            const float sx = -68.0f + 34.0f * i;
            auto key = Label::createWithTTF(keys[i], "fonts/ShareTechMono-Regular.ttf", 9);
            key->setAnchorPoint(Vec2(0.0f, 1.0f));
            key->setPosition(sx - 10.0f, 11.0f);
            key->setColor(Color3B(150, 240, 255));
            abilityBar->addChild(key, 3);
            cds[i] = Label::createWithTTF("", "fonts/ShareTechMono-Regular.ttf", 12);
            cds[i]->setPosition(cx + sx, hudTop + 36.0f);
            cds[i]->setVisible(false);
            this->addChild(cds[i], 3);
        }
        fleet->setAbilityBar(abilityBar, cds);
    }

    // Missile magazine: five icons just above the EMP label.
    {
        auto missileIcons = DrawNode::create();
        missileIcons->setPosition(hr - 6.0f, hudTop + 33.0f);
        this->addChild(missileIcons, 2);
        fleet->setMissileIcons(missileIcons);
    }

    // Score readout to the left of the console, and the kill callout near the top of the screen.
    {
        auto scoreLabel = Label::createWithTTF("SCORE 0", "fonts/ShareTechMono-Regular.ttf", 10);
        scoreLabel->setAnchorPoint(Vec2(0.0f, 0.5f));
        scoreLabel->setPosition(hl + 6.0f, hudTop + 9.0f);
        this->addChild(scoreLabel, 2);
        auto callout = Label::createWithTTF("", "fonts/ShareTechMono-Regular.ttf", 22);
        callout->setPosition(cx, origin.y + visibleSize.height * 0.78f);
        callout->setColor(Color3B(255, 215, 110));
        callout->enableGlow(Color4B(255, 150, 40, 255));
        callout->setVisible(false);
        this->addChild(callout, 2);
        fleet->setScoreLabels(scoreLabel, callout);
    }

    {
        DrawNode* ls[3] = { farStars, midStars, nearStars };
        buildStarfield(ls, 1.0f, Vec2::ZERO, origin, visibleSize);
    }

    // The zoom the player last chose. Automatic zoom returns to it when no tracked raider needs more room.
    auto userZoom = std::make_shared<float>(world->getScale());
    // Minus zooms out, plus zooms in. Scaling is about the screen centre, so the ship stays in place.
    Vec2 screenCentre(origin.x + visibleSize.width / 2, origin.y + visibleSize.height / 2);
    auto zoomListener = EventListenerKeyboard::create();
    zoomListener->onKeyPressed = [world, ship, screenCentre, origin, visibleSize, farStars, midStars, nearStars, fleet, userZoom](EventKeyboard::KeyCode key, Event*) {
        if (key == EventKeyboard::KeyCode::KEY_ESCAPE) {
            Director::getInstance()->end();
            return;
        }
        // F5 restarts at any time. R restarts from the game over screen. Both unpause and start a fresh game.
        if (key == EventKeyboard::KeyCode::KEY_F5 || (key == EventKeyboard::KeyCode::KEY_R && fleet->isGameOver())) {
            Director::getInstance()->resume();
            Director::getInstance()->replaceScene(GameScene::createScene());
            return;
        }
        fleet->onKey(key);
        float s = world->getScale();
        if (key == EventKeyboard::KeyCode::KEY_MINUS || key == EventKeyboard::KeyCode::KEY_KP_MINUS) {
            s /= 1.25f;
        } else if (key == EventKeyboard::KeyCode::KEY_EQUAL || key == EventKeyboard::KeyCode::KEY_KP_PLUS) {
            s *= 1.25f;
        } else {
            return;
        }
        s = s > 4.0f ? 4.0f : s;
        if (s < 0.0001f) {
            s = 0.0001f;
        }
        world->setScale(s);
        *userZoom = s;
        // The ship shrinks with zoom when zoomed out, but stops at half its default on-screen size.
        ship->setScale(s < 1.0f ? (s < 0.5f ? 0.5f / s : 1.0f) : 1.0f);
        world->setPosition(screenCentre * (1.0f - s));
        DrawNode* ls[3] = { farStars, midStars, nearStars };
        buildStarfield(ls, s, world->getPosition(), origin, visibleSize);
    };
    // Auto zoom: while a tracked raider is off screen, zoom out gradually until the nearest one fits. It never zooms back in.
    this->schedule([world, ship, screenCentre, origin, visibleSize, farStars, midStars, nearStars, fleet, userZoom](float dt) {
        const float need = fleet->zoomToSee();
        const float home = *userZoom;
        // A raider that the chosen zoom cannot show pulls the view out to fit it. Otherwise the view eases back to the chosen zoom.
        float s = world->getScale();
        if (need > 0.0f && need < home) {
            const float target = need * 0.85f;
            if (s <= target) {
                return;
            }
            s = fmaxf(target, s * expf(-0.8f * dt));
        } else {
            if (s >= home) {
                return;
            }
            s = fminf(home, s * expf(0.8f * dt));
        }
        world->setScale(s);
        ship->setScale(s < 1.0f ? (s < 0.5f ? 0.5f / s : 1.0f) : 1.0f);
        world->setPosition(screenCentre * (1.0f - s));
        DrawNode* ls[3] = { farStars, midStars, nearStars };
        buildStarfield(ls, s, world->getPosition(), origin, visibleSize);
    }, "autoZoom");
    _eventDispatcher->addEventListenerWithSceneGraphPriority(zoomListener, this);
    
    return true;
}


void GameScene::menuCloseCallback(Ref* pSender)
{
    Director::getInstance()->end();

#if (CC_TARGET_PLATFORM == CC_PLATFORM_IOS)
    exit(0);
#endif
}

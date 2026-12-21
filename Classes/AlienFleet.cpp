#include "AlienFleet.h"
#include "Ship.h"
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstdio>

namespace {
const float kTrackScreens = 2.0f;          // sensor range for tracking raiders, in screens
const float kMissileLaunchSpeed = 900.0f;  // muzzle speed relative to the ship, px/s
const float kMissileCoastScreens = 0.3f;   // distance flown before the thrusters light
const float kMissileThrust = 700.0f;       // homing acceleration, px/s^2
const float kMissileMaxSpeed = 1600.0f;    // speed cap, px/s
const float kMissileLife = 5.0f;          // seconds before it burns out
const float kMissileHitRadius = 9.0f;      // px
const float kBlastLife = 1.6f;
const float kAlienBurnTime = 3.0f;        // seconds a raider burns before it falls
const float kShipBurnTime = 8.0f;
const float kPickupChance = 0.25f;  // chance a standard raider drops something
const float kPickupLife = 15.0f;    // seconds a pickup stays in space
const float kPickupReach = 0.04f;   // collected within this many screen heights
const float kNearMissRaider = 0.05f; // raider within this many screen heights counts as a near miss
const float kNearMissBolt = 14.0f;   // bolt passing this close, px, counts as a near miss
const int kNearMissPoints = 50;
const float kEmpRadius = 1.0f;      // EMP reach in screen heights
const float kEmpStun = 3.0f;        // seconds a raider stays stunned
const int kMissileMagazine = 5;     // missiles per magazine
const float kMissileReload = 6.0f;  // seconds to refill an empty magazine
const float kEmpRecharge = 30.0f;   // seconds before the EMP can fire again
const int kShieldHits = 2;           // hits the shield takes before it deactivates
const float kShieldDownTime = 60.0f; // seconds the shield stays down         // seconds the player's ship burns             // seconds
}
#include "base/CCDirector.h"
#include "2d/CCLabel.h"
#include "Ship.h"
#include "platform/CCFileUtils.h"
#include "audio/include/AudioEngine.h"
#include <new>
#include <sstream>
#include <cmath>

USING_NS_CC;

namespace {
// Bolts that miss their target stop after this many screen heights of flight (2.0 * _screenH).
constexpr float kMissileBoostTime = 0.25f; // seconds of high launch speed before the missile drops to cruise speed
constexpr float kMissileCruiseSpeed = 50.0f; // speed a missile settles to after the boost
constexpr float kMissileDecelSpeed = 200.0f; // speed a missile is at when the boost ends
constexpr float kMissileDecelTime = 4.0f; // seconds to slow from the boost-end speed down to the cruise speed

// Missile speed profile: 900 px/s down to 200 px/s over the boost, then gradually down to 50 px/s.
static float missileSpeedAt(float age)
{
    if (age < kMissileBoostTime) {
        return kMissileDecelSpeed + (kMissileLaunchSpeed - kMissileDecelSpeed) * (1.0f - age / kMissileBoostTime);
    }
    const float t = std::min(1.0f, (age - kMissileBoostTime) / kMissileDecelTime);
    return kMissileDecelSpeed + (kMissileCruiseSpeed - kMissileDecelSpeed) * t;
}
constexpr float kLaunchSkipSeconds = 1.0f; // silent lead-in of the launch woosh, skipped so it sounds at once
constexpr float kBoltMaxScreens = 1.0f;       // ship-aimed bolts that miss
constexpr float kLandBoltMaxScreens = 2.0f;   // land-aimed bolts, twice the ship-bolt range
constexpr size_t kMaxAliens = 20;             // no new raiders spawn once this many are alive
constexpr int kMothershipHits = 5;            // missile hits that destroy the mothership
constexpr int kRaider = 0, kScout = 1, kBomber = 2; // raider kinds
constexpr float kShieldFlashTime = 0.45f;     // seconds the shield ripple lasts
constexpr float kLanceSpeed = 1400.0f;  // px/s
constexpr float kLanceHitR = 7.0f;       // px
constexpr int kChainHops = 3;
constexpr float kChainReach = 0.3f;      // screen heights per hop
constexpr float kChainDelay = 0.08f;     // s between chain arcs
constexpr float kQCooldown = 2.0f;
constexpr float kQMarkWindow = 4.0f;
constexpr float kECooldown = 12.0f;
constexpr float kVaultReach = 12.0f;  // px, raiders this close to the dash path are stunned
constexpr float kVaultStun = 1.5f;
constexpr float kHoleCooldown = 18.0f;  // s
constexpr float kHoleThrow = 240.0f;    // px ahead of the nose where the hole opens
constexpr float kHoleSeedTime = 0.2f;   // s the seed takes to get there
constexpr float kHoleGrow = 0.35f;      // s for the horizon to open
constexpr float kHoleLife = 3.0f;       // s of pull once open
constexpr float kHoleCollapse = 0.3f;   // s from collapse start to the flare
constexpr float kHolePull = 0.4f;       // pull reach in screen heights
constexpr float kHoleCore = 14.0f;      // px, event horizon radius
constexpr float kHoleStun = 1.5f;       // s, flare stun on raiders in reach
constexpr float kPlanetRadius = 950.0f;  // px, Earth
constexpr float kAbFlash = 0.35f;   // s, ready flash length
constexpr float kAbDenied = 0.2f;   // s, denied shake length
constexpr float kMothershipRadius = 18.0f;    // px, missile hit reach for the mothership
constexpr float kMothershipStandoff = 0.8f;   // screens the mothership holds from the ship, inside bolt range
}

AlienFleet* AlienFleet::create(Node* planet, Node* ship, float screenHeight)
{
    auto ret = new (std::nothrow) AlienFleet();
    if (ret && ret->initFleet(planet, ship, screenHeight)) {
        ret->autorelease();
        return ret;
    }
    CC_SAFE_DELETE(ret);
    return nullptr;
}

bool AlienFleet::initFleet(Node* planet, Node* ship, float screenHeight)
{
    if (!Node::init()) {
        return false;
    }
    _planet = planet;
    _ship = ship;
    _screenH = screenHeight;
    _rng.seed(4321);
    // Load the sounds now so the first press plays at once instead of decoding the file.
    AudioEngine::preload("sfx/freesound/missile_launch_woosh.mp3");
    AudioEngine::preload("sfx/kenney/alien_pew.ogg");
    AudioEngine::preload("sfx/kenney/missile_explosion.ogg");
    AudioEngine::preload("sfx/generated/emp_pulse.ogg");
    for (const char *f : {"shield_hit", "shield_down", "shield_up", "lock_beep", "lock_beep_high", "mothership_alarm", "victory_fanfare"}) {
        AudioEngine::preload(std::string("sfx/generated/") + f + ".ogg");
    }
    // The night side is a dark overlay on Earth, redrawn when the Sun's direction changes.
    _night = DrawNode::create();
    _planet->addChild(_night, 1);

    _scorch = DrawNode::create();
    addChild(_scorch, 0);
    _fx = DrawNode::create();
    addChild(_fx, 1);

    // Land triangles come from the same outline file the planet is drawn from.
    std::string mapData = FileUtils::getInstance()->getStringFromFile("earth_map.txt");
    std::istringstream mapStream(mapData);
    std::string kind;
    const float R = (float)Ship::PLANET_RADIUS;
    while (mapStream >> kind) {
        if (kind == "T") {
            float c[9], x[3], y[3];
            for (float &v : c) {
                mapStream >> v;
            }
            for (int i = 0; i < 3; i++) {
                mapStream >> x[i] >> y[i];
            }
            // Zero-area triangles (all vertices equal or collinear) would make the point-in-triangle test report land everywhere.
            const float area2 = (x[1] - x[0]) * R * (y[2] - y[0]) * R - (y[1] - y[0]) * R * (x[2] - x[0]) * R;
            if (fabsf(area2) < 1e-3f) {
                continue;
            }
            // Each country is drawn in one colour, so the colour identifies the country.
            const int key = (int)lroundf(c[0] * 1000.0f) * 1000000 + (int)lroundf(c[1] * 1000.0f) * 1000 + (int)lroundf(c[2] * 1000.0f);
            size_t country = 0;
            while (country < _countryKeys.size() && _countryKeys[country] != key) {
                country++;
            }
            if (country == _countryKeys.size()) {
                _countryKeys.push_back(key);
            }
            _landCountry.push_back((int)country);
            for (int i = 0; i < 3; i++) {
                _land.push_back(Vec2(x[i] * R, y[i] * R));
            }
        }
    }

    // Raiders appear at the player's start point, nine screens out, and dive toward it.
    _countryHit.assign(_countryKeys.size(), false);
    _spawnBase = shipLocal();
    // The mothership arrives nine screens out and carries every raider.
    Alien m;
    m.pos = shipLocal() + Vec2(0.0f, 9.0f * _screenH);
    m.vel = Vec2::ZERO;
    m.fireTimer = 0.0f;
    m.phase = 0.0f;
    m.combat = false;
    m.id = _nextId++;
    m.mothership = true;
    m.hits = 0;
    _aliens.push_back(m);
    _mothershipId = m.id;
    scheduleUpdate();
    return true;
}

// Ship position relative to Earth's centre. Both nodes sit in the world node, so the difference is the planet-local offset.
Vec2 AlienFleet::shipLocal() const
{
    return _ship->getPosition() - _planet->getPosition();
}

// Sound volume for an event at p: full near the ship, a fifth at one screen, and silent beyond about three screens.
float AlienFleet::volumeAt(const Vec2 &p, float base) const
{
    const float d = p.distance(shipLocal()) / (0.5f * _screenH);
    const float v = base / (1.0f + d * d);
    return v < 0.02f ? 0.0f : v;
}

// Picks a random land point on the attacker's side of Earth that has no scorch mark nearby.
bool AlienFleet::pickLandTarget(const Vec2& from, Vec2& out, float maxDist)
{
    const unsigned triCount = (unsigned)_land.size() / 3;
    if (triCount == 0) {
        return false;
    }
    const Vec2 facing = from.getNormalized();
    std::uniform_real_distribution<float> unit(0.0f, 1.0f);
    for (int attempt = 0; attempt < 200; attempt++) {
        const size_t t = (size_t)(_rng() % triCount) * 3;
        // Prefer countries not yet hit: a country that already has a scorch is kept only one time in ten.
        if (_countryHit[(size_t)_landCountry[t / 3]] && unit(_rng) > 0.1f) {
            continue;
        }
        float u = unit(_rng), v = unit(_rng);
        if (u + v > 1.0f) {
            u = 1.0f - u;
            v = 1.0f - v;
        }
        const Vec2 a = _land[t], b = _land[t + 1], c = _land[t + 2];
        const Vec2 p = a + (b - a) * u + (c - a) * v;
        // Only the face toward the attacker can be reached by a straight shot.
        if (p.distance(from) > maxDist) {
            continue;
        }
        if (from.length() > 1.0f && p.getNormalized().dot(facing) < 0.25f) {
            continue;
        }
        bool scorched = false;
        for (const Vec2 &s : _scorches) {
            if (p.distance(s) < 30.0f) {
                scorched = true;
                break;
            }
        }
        // Targets of land-aimed bolts still in flight count as scorched, so two aliens never pick the same spot.
        for (const Bolt &b : _bolts) {
            if (!b.aimedAtShip && p.distance(b.target) < 30.0f) {
                scorched = true;
                break;
            }
        }
        if (scorched) {
            continue;
        }
        out = p;
        return true;
    }
    return false;
}

// Fires a laser bolt in a straight line at 520 px/s. It ignores Earth until it hits the ship, reaches its target or reaches max range.
// Ship-aimed bolts use aimedAtShip=true. Land-aimed bolts fly to 'to', which is stored as their target.
void AlienFleet::fireAt(const Vec2& from, const Vec2& to, bool aimedAtShip)
{
    Bolt b;
    b.pos = from;
    b.vel = (to - from).getNormalized() * 520.0f;
    b.target = to;
    b.travelled = 0.0f;
    b.aimedAtShip = aimedAtShip;
    b.intercept = false;
    _bolts.push_back(b);
    // Bolts get quieter with distance from the ship and are silent when far away.
    const float vol = volumeAt(from, 0.5f);
    if (vol > 0.0f) {
        AudioEngine::play2d("sfx/kenney/alien_pew.ogg", false, vol);
    }
}

// A charred spot: a dark core with a faint orange rim. It stays on Earth permanently.
void AlienFleet::addScorch(const Vec2& p)
{
    _scorches.push_back(p);
    // Stacked rings: the outer edge is almost transparent and the glow strengthens toward the core.
    _scorch->drawSolidCircle(p, 8.0f, 0.0f, 16, Color4F(1.0f, 0.2f, 0.05f, 0.04f));
    _scorch->drawSolidCircle(p, 7.5f, 0.0f, 16, Color4F(1.0f, 0.2f, 0.05f, 0.08f));
    _scorch->drawSolidCircle(p, 7.0f, 0.0f, 16, Color4F(1.0f, 0.2f, 0.05f, 0.12f));
    _scorch->drawSolidCircle(p, 6.5f, 0.0f, 16, Color4F(1.0f, 0.2f, 0.05f, 0.16f));
    _scorch->drawSolidCircle(p, 6.0f, 0.0f, 16, Color4F(1.0f, 0.2f, 0.05f, 0.2f));
    _scorch->drawSolidCircle(p, 5.5f, 0.0f, 16, Color4F(0.06f, 0.05f, 0.04f, 0.9f));
    _scorch->drawSolidCircle(p, 3.0f, 0.0f, 16, Color4F(0.12f, 0.08f, 0.05f, 0.9f));
}

// True when a point lies inside one of the land triangles.
static bool overLand(const std::vector<Vec2> &land, const Vec2 &p)
{
    auto cross = [](const Vec2 &o, const Vec2 &u, const Vec2 &v) {
        return (u.x - o.x) * (v.y - o.y) - (u.y - o.y) * (v.x - o.x);
    };
    for (size_t t = 0; t + 2 < land.size(); t += 3) {
        const Vec2 &a = land[t], &b = land[t + 1], &c = land[t + 2];
        const float d1 = cross(a, b, p), d2 = cross(b, c, p), d3 = cross(c, a, p);
        const bool hasNeg = d1 < 0.0f || d2 < 0.0f || d3 < 0.0f;
        const bool hasPos = d1 > 0.0f || d2 > 0.0f || d3 > 0.0f;
        if (!(hasNeg && hasPos)) {
            return true;
        }
    }
    return false;
}

// Records the country under a land scorch. Each country counts once.
void AlienFleet::markCountryAt(const Vec2 &p)
{
    auto cross = [](const Vec2 &o, const Vec2 &u, const Vec2 &v) {
        return (u.x - o.x) * (v.y - o.y) - (u.y - o.y) * (v.x - o.x);
    };
    for (size_t t = 0; t + 2 < _land.size(); t += 3) {
        const Vec2 &a = _land[t], &b = _land[t + 1], &c = _land[t + 2];
        const float d1 = cross(a, b, p), d2 = cross(b, c, p), d3 = cross(c, a, p);
        const bool hasNeg = d1 < 0.0f || d2 < 0.0f || d3 < 0.0f;
        const bool hasPos = d1 > 0.0f || d2 > 0.0f || d3 > 0.0f;
        if (!(hasNeg && hasPos)) {
            const size_t country = (size_t)_landCountry[t / 3];
            if (!_countryHit[country]) {
                _countryHit[country] = true;
                _countriesHit++;
            }
            return;
        }
    }
}

// Every country scorched: the planet begins to break apart. Debris and fireballs live in the world, not under the planet, so they survive its hiding.
void AlienFleet::startDoom()
{
    _doomStarted = true;
    _doomT = 0.0f;
    _doomFx = DrawNode::create();
    _planet->getParent()->addChild(_doomFx, 5);
}

// The only place marks are made. Bolts ending in space leave nothing, land is scorched, and open ocean throws up steam.
void AlienFleet::impactAt(const Vec2 &p)
{
    if (p.length() > (float)Ship::PLANET_RADIUS) {
        return;
    }
    if (overLand(_land, p)) {
        addScorch(p);
        markCountryAt(p);
        // Doom starts once one country or fewer is still untouched.
        if (!_doomStarted && !_countryKeys.empty() && _countriesHit + 1 >= _countryKeys.size()) {
            startDoom();
        }
    } else {
        _steam.push_back({p, 2.0f});
    }
}

// Earth's break-up in four stages: it caves in, flashes white, shatters into debris with fireballs, then shows game over.
void AlienFleet::updateDoom(float delta)
{
    const float R = (float)Ship::PLANET_RADIUS;
    std::uniform_real_distribution<float> unit(0.0f, 1.0f);
    _doomT += delta;
    _doomFx->setPosition(_planet->getPosition());
    _doomFx->clear();

    if (_doomT < 1.5f) {
        // Crumble: the planet caves in on itself.
        _planet->setScale(1.0f - 0.12f * _doomT / 1.5f);
    } else if (_doomT < 2.1f) {
        // Flash: a blinding white light blooms from the centre.
        _planet->setVisible(false);
        const float k = (_doomT - 1.5f) / 0.6f;
        _doomFx->drawSolidCircle(Vec2::ZERO, R * (0.9f + 0.8f * k), 0.0f, 48, Color4F(1.0f, 1.0f, 0.95f, 1.0f - 0.3f * k));
    } else {
        _planet->setVisible(false);
        if (!_doomBroke) {
            _doomBroke = true;
            for (int i = 0; i < 60; i++) {
                Chunk c;
                const float ang = unit(_rng) * 6.2832f;
                const float dist = R * 0.7f * unit(_rng);
                c.pos = Vec2(cosf(ang), sinf(ang)) * dist;
                c.vel = Vec2(cosf(ang), sinf(ang)) * (150.0f + 400.0f * unit(_rng));
                c.rot = 0.0f;
                c.spin = (unit(_rng) - 0.5f) * 6.0f;
                const float size = R * (0.08f + 0.12f * unit(_rng));
                for (int k = 0; k < 7; k++) {
                    const float a2 = k * 6.2832f / 7.0f;
                    const float r = size * (0.6f + 0.4f * unit(_rng));
                    c.shape.push_back(Vec2(cosf(a2), sinf(a2)) * r);
                }
                _chunks.push_back(c);
            }
            for (int i = 0; i < 40; i++) {
                Fireball f;
                const float ang = unit(_rng) * 6.2832f;
                f.pos = Vec2(cosf(ang), sinf(ang)) * (R * 0.8f * unit(_rng));
                f.age = -2.0f * unit(_rng);
                f.life = 1.8f + unit(_rng);
                f.maxR = R * (0.1f + 0.15f * unit(_rng));
                _fireballs.push_back(f);
            }
        }
        // Debris drifts outward and tumbles.
        for (Chunk &c : _chunks) {
            c.pos += c.vel * delta;
            c.rot += c.spin * delta;
            std::vector<Vec2> pts;
            for (const Vec2 &v : c.shape) {
                pts.push_back(v.rotateByAngle(Vec2::ZERO, c.rot) + c.pos);
            }
            _doomFx->drawSolidPoly(pts.data(), (unsigned)pts.size(), Color4F(0.45f, 0.35f, 0.25f, 1.0f));
        }
        // Fireballs swell, shift from yellow to red, and fade.
        for (Fireball &f : _fireballs) {
            f.age += delta;
            if (f.age > 0.0f && f.age < f.life) {
                const float k = f.age / f.life;
                const float r = f.maxR * (0.3f + 0.7f * k);
                _doomFx->drawSolidCircle(f.pos, r, 0.0f, 24, Color4F(1.0f, 0.9f - 0.7f * k, 0.3f - 0.25f * k, 1.0f - k));
            }
        }
    }

    if (_doomT >= 8.0f && !_gameOver) {
        _gameOver = true;
        Director::getInstance()->pause();
        auto label = Label::createWithSystemFont("GAME OVER", "Arial", 64);
        label->setPosition(Director::getInstance()->getVisibleOrigin() + Director::getInstance()->getVisibleSize() * 0.5f);
        Director::getInstance()->getRunningScene()->addChild(label, 1000);
    }
}

// The ship takes one hit: the shield absorbs it, or if it is already down the ship explodes and the game ends.
void AlienFleet::shipHit(const Vec2 &from)
{
    if (_phaseLeft > 0.0f) {
        return;
    }
    if (_gameOver || _shipDead) {
        return;
    }
    if (_shieldDown > 0.0f) {
        // No shield: the ship catches fire. A hit while already burning is fatal.
        if (_shipBurn > 0.0f) {
            shipDestroyed();
        } else {
            _shipBurn = kShipBurnTime;
        }
        return;
    }
    // The shield ripples on the side the hit came from.
    const Vec2 dir = from - shipLocal();
    _shieldFlashDir = dir.lengthSquared() > 0.0f ? dir.getNormalized() : Vec2(0.0f, 1.0f);
    _shieldFlash = kShieldFlashTime;
    if (++_shieldHits >= kShieldHits) {
        _shieldDown = kShieldDownTime;
        _shieldHits = 0;
        AudioEngine::play2d("sfx/generated/shield_down.ogg", false, 0.7f);
    } else {
        AudioEngine::play2d("sfx/generated/shield_hit.ogg", false, 0.6f);
    }
}

// The ship explodes. The blast plays out first, and the game-over screen follows in update().
void AlienFleet::shipDestroyed()
{
    if (_shipDead) {
        return;
    }
    _shipDead = true;
    _deathT = 0.0f;
    _shipBurn = 0.0f;
    explodeAt(shipLocal(), 1.0f);
    _ship->setVisible(false);
    static_cast<Ship *>(_ship)->disable();
}

void AlienFleet::update(float delta)
{
    if (_gameOver) {
        return;
    }
    // Spacebar boost sound: the ship raises a flag on launch and the fleet plays the clip.
    Ship *launchShip = static_cast<Ship *>(_ship);
    if (launchShip->launchSoundPending && !_shipDead) {
        launchShip->launchSoundPending = false;
        AudioEngine::play2d("sfx/generated/boost_burn.ogg", false, 0.5f);
    }
    if (_shipDead) {
        _deathT += delta;
        if (_deathT >= kBlastLife) {
            // The explosion has played out, so the game ends now.
            _gameOver = true;
            if (_abBar) {
                _abBar->setVisible(false);
            }
            for (Label *l : _abLabels) {
                if (l) {
                    l->setVisible(false);
                }
            }
            Director::getInstance()->pause();
            auto label = Label::createWithSystemFont("GAME OVER", "Arial", 64);
            label->setPosition(Director::getInstance()->getVisibleOrigin() + Director::getInstance()->getVisibleSize() * 0.5f);
            Director::getInstance()->getRunningScene()->addChild(label, 1000);
            return;
        }
    }
    if (_missileReload > 0.0f) {
        _missileReload = std::max(0.0f, _missileReload - delta);
        if (_missileReload <= 0.0f) {
            _missileAmmo = kMissileMagazine;
        }
    }
    tickAbilities(delta);
    if (_shieldDown > 0.0f) {
        _shieldDown = std::max(0.0f, _shieldDown - delta);
        if (_shieldDown <= 0.0f) {
            _shipBurn = 0.0f; // the shield came back in time, so the fire goes out
            if (!_shipDead) {
                AudioEngine::play2d("sfx/generated/shield_up.ogg", false, 0.6f);
            }
        }
    }
    _shieldFlash = std::max(0.0f, _shieldFlash - delta);
    drawNightSide();
    if (_doomStarted) {
        if (_hudFx) {
            _hudFx->clear();
        }
        updateDoom(delta);
        return;
    }
    const Vec2 ship = shipLocal();

    // Victory: the mothership and every raider are gone. The celebration runs alongside play for 5 s.
    if (_victory) {
        updateVictory(delta);
    } else if (!_victoryShown && _mothershipId == 0 && _aliens.empty() && !_shipDead) {
        startVictory();
    }

    // While the mothership lives, it launches a raider every 5 s toward the ship. Once destroyed, nothing spawns.
    if (_mothershipId != 0) {
        if (!_rageShown && mothershipRaging()) {
            _rageShown = true;
            _callout = "MOTHERSHIP RAGE";
            _calloutAt = _clock;
        }
        _spawnTimer -= delta;
        const int mi = indexOfAlien(_mothershipId);
        if (_spawnTimer <= 0.0f && mi >= 0 && _aliens.size() < kMaxAliens) {
            _spawnTimer += mothershipRaging() ? 2.5f : 5.0f;
            // Half are standard raiders, three in ten are scouts and one in five is a bomber.
            std::uniform_real_distribution<float> roll(0.0f, 1.0f);
            const float r = roll(_rng);
            Alien a;
            a.kind = r < 0.5f ? kRaider : (r < 0.8f ? kScout : kBomber);
            const float launch = a.kind == kScout ? 250.0f : (a.kind == kBomber ? 80.0f : 150.0f);
            a.pos = _aliens[mi].pos;
            a.vel = (ship - a.pos).getNormalized() * launch;
            a.fireTimer = 1.5f;
            a.phase = 0.0f;
            a.combat = false;
            a.id = _nextId++;
            _aliens.push_back(a);
        }
    }

    for (Alien &a : _aliens) {
        updateAlien(a, delta, ship);
    }
    checkNearMisses(ship);

    // Flying into the mothership destroys the ship outright, whether or not the shield is up.
    const int carrier = indexOfAlien(_mothershipId);
    if (_mothershipId != 0 && carrier >= 0 && !_shipDead && _aliens[carrier].pos.distance(ship) < 22.0f) {
        shipDestroyed();
    }
    // The alarm sounds when the mothership first comes within one screen, and re-arms once it is beyond two.
    if (_mothershipId != 0 && carrier >= 0 && !_shipDead) {
        const float dm = _aliens[carrier].pos.distance(ship);
        if (_alarmArmed && dm < _screenH) {
            _alarmArmed = false;
            AudioEngine::play2d("sfx/generated/mothership_alarm.ogg", false, 0.6f);
        } else if (dm > 2.0f * _screenH) {
            _alarmArmed = true;
        }
    }

    // Bolts fly straight over Earth. Only the player's hull, a land-aimed target, or max range ends them.
    for (size_t i = 0; i < _bolts.size();) {
        Bolt &b = _bolts[i];
        const Vec2 prev = b.pos;
        b.travelled += b.vel.length() * delta;
        b.pos += b.vel * delta;
        const float maxRange = (b.aimedAtShip ? kBoltMaxScreens : kLandBoltMaxScreens) * _screenH;
        bool gone = false;
        if (b.intercept) {
            // Point defence: the first missile it reaches is destroyed. The bolt never reaches the ship or the land.
            for (size_t j = 0; j < _missiles.size(); j++) {
                if (_missiles[j].pos.distance(b.pos) < 9.0f) {
                    explodeAt(_missiles[j].pos, 0.4f);
                    _missiles[j] = _missiles.back();
                    _missiles.pop_back();
                    gone = true;
                    break;
                }
            }
            if (!gone && b.travelled >= maxRange) {
                gone = true;
            }
        } else if (b.pos.distance(ship) < 6.0f && _phaseLeft <= 0.0f) {
            gone = true; // hit the player's ship, no mark
            shipHit(b.pos - b.vel);
        } else if (!b.aimedAtShip && (b.pos.distance(b.target) < 4.0f || (b.target - prev).dot(b.target - b.pos) <= 0.0f)) {
            impactAt(b.target);
            gone = true;
        } else if (b.travelled >= maxRange) {
            impactAt(b.pos);
            gone = true;
        }
        if (gone) {
            _bolts[i] = _bolts.back();
            _bolts.pop_back();
        } else {
            ++i;
        }
    }
    for (size_t i = 0; i < _steam.size();) {
        _steam[i].life -= delta;
        if (_steam[i].life <= 0.0f) {
            _steam[i] = _steam.back();
            _steam.pop_back();
        } else {
            ++i;
        }
    }
    _clock += delta;
    updateMissiles(delta);
    updateLance(delta);
    updateMark(delta);
    updateDash(delta);
    updateBlackHole(delta);
    updateBurning(delta);
    updatePickups(delta);
    updateTargeting();
    drawFleet();

    // Steam is white, spreads as it ages and fades to nothing over 2 s. Drawn after drawFleet, which clears _fx.
    for (const Puff &s : _steam) {
        const float age = 2.0f - s.life;
        _fx->drawSolidCircle(s.pos, 2.0f + 3.0f * age, 0.0f, 16, Color4F(1.0f, 1.0f, 1.0f, 0.8f * s.life / 2.0f));
    }
    drawEffects();
    drawArrows();
    updateLockLabel();
    updateShieldLabel();
    updateScoreHud();
    updateAbilityBar();
}

// Earth's night side: dark layers over the half facing away from the Sun, softening toward the day-night line.
void AlienFleet::drawNightSide()
{
    const Vec2 toSun = static_cast<Ship *>(_ship)->sunPosition() - _planet->getPosition();
    const float ang = atan2f(toSun.y, toSun.x);
    // Earth's orbit turns the Sun's direction slowly, so the shading is redrawn only after a visible change.
    if (fabsf(ang - _nightAngle) < 0.002f) {
        return;
    }
    _nightAngle = ang;
    _night->clear();
    const float R = (float)Ship::PLANET_RADIUS;
    const float anti = ang + (float)M_PI;
    // The darkness rises along a smoothstep from just inside the day side (x0) to well into the night (x1).
    // x is the distance along the anti-Sun direction as a fraction of Earth's radius.
    // Thin bands that don't overlap, each about 10 px wide, keep each step in darkness below what the eye can see.
    const float x0 = -0.15f, x1 = 0.35f, maxA = 0.64f;
    const int bands = 50;
    std::vector<Vec2> pts;
    // Points on Earth's rim from angle 'from' to 'to', measured from the anti-Sun direction, about 7.6 px apart.
    auto arc = [&](float from, float to) {
        const int n = std::max(1, (int)ceilf(fabsf(to - from) / 0.008f));
        for (int i = 0; i <= n; i++) {
            const float t = from + (to - from) * i / n;
            pts.push_back(Vec2(cosf(anti + t), sinf(anti + t)) * R);
        }
    };
    for (int k = 0; k <= bands; k++) {
        // Band k spans x from d0 to d1. The last band is the deep-night cap out to the far rim.
        const float d0 = x0 + (x1 - x0) * k / bands;
        const float d1 = k < bands ? x0 + (x1 - x0) * (k + 1) / bands : 1.0f;
        float alpha = maxA;
        if (k < bands) {
            const float s = (k + 0.5f) / bands;
            alpha = maxA * s * s * (3.0f - 2.0f * s);
        }
        const float t0 = acosf(d0), t1 = acosf(d1);
        pts.clear();
        arc(t0, t1);
        if (t1 < 1.0e-4f) {
            pts.pop_back(); // the cap's two arcs meet at the far rim
        }
        arc(-t1, -t0);
        _night->drawSolidPoly(pts.data(), (unsigned int)pts.size(), Color4F(0.0f, 0.02f, 0.06f, alpha));
    }
}

// Screen-edge arrows for off-screen tracked raiders. Drawn unscaled over the world.
void AlienFleet::drawArrows()
{
    if (!_hudFx) {
        _hudFx = DrawNode::create();
        Director::getInstance()->getRunningScene()->addChild(_hudFx, 900);
    }
    _hudFx->clear();
    if (_shipDead) {
        return;
    }
    const Vec2 origin = Director::getInstance()->getVisibleOrigin();
    const Size vs = Director::getInstance()->getVisibleSize();
    const Vec2 centre = origin + Vec2(vs.width, vs.height) * 0.5f;
    const float margin = 18.0f;
    if (_shieldDown > 0.0f && !_gameOver) {
        // Panic station: a slow red wash creeps in from the screen edges while the shield is down.
        const float pulse = 0.5f + 0.5f * sinf(_clock * 2.5f);
        for (int b = 0; b < 3; b++) {
            const float w = 90.0f - 30.0f * b;
            const float a = (0.02f + 0.025f * pulse) * (1.0f + 0.5f * b);
            const Color4F red(0.9f, 0.05f, 0.05f, a);
            _hudFx->drawSolidRect(origin, Vec2(origin.x + vs.width, origin.y + w), red);
            _hudFx->drawSolidRect(Vec2(origin.x, origin.y + vs.height - w), origin + vs, red);
            _hudFx->drawSolidRect(origin, Vec2(origin.x + w, origin.y + vs.height), red);
            _hudFx->drawSolidRect(Vec2(origin.x + vs.width - w, origin.y), origin + vs, red);
        }
    }
    for (const Alien &a : _aliens) {
        const bool tracked = std::find(_tracked.begin(), _tracked.end(), a.id) != _tracked.end();
        if (!tracked || a.mothership) {
            continue; // the mothership gets no arrow
        }
        const Vec2 p = convertToWorldSpace(a.pos);
        if (p.x >= origin.x && p.x <= origin.x + vs.width && p.y >= origin.y && p.y <= origin.y + vs.height) {
            continue;
        }
        // The arrow sits where the line from the screen centre to the target crosses the edge, pulled in by the margin.
        const Vec2 d = p - centre;
        const float hx = vs.width * 0.5f - margin, hy = vs.height * 0.5f - margin;
        const float t = std::min(fabsf(d.x) > 0.0f ? hx / fabsf(d.x) : 1e9f, fabsf(d.y) > 0.0f ? hy / fabsf(d.y) : 1e9f);
        const Vec2 tip = centre + d * t;
        const Vec2 f = d.getNormalized();
        const Vec2 s(-f.y, f.x);
        const float size = 7.0f;
        // The locked target is red, other tracked raiders amber.
        const Color4F col = a.id == _lockId ? Color4F(1.0f, 0.2f, 0.2f, 1.0f) : Color4F(1.0f, 0.75f, 0.2f, 0.9f);
        Vec2 tri[3] = {tip, tip - f * size * 1.6f + s * size, tip - f * size * 1.6f - s * size};
        _hudFx->drawSolidPoly(tri, 3, col);
    }
}

// True once the mothership has taken two hits, leaving three or fewer.
bool AlienFleet::mothershipRaging() const
{
    for (const Alien &a : _aliens) {
        if (a.mothership) {
            return a.hits >= 2;
        }
    }
    return false;
}

// Kill chains: each kill within 4 s of the last extends the chain. The multiplier is the chain length, up to x5.
void AlienFleet::registerKill(bool mothership)
{
    if (_clock - _lastKillAt > 4.0f) {
        _chain = 0;
    }
    _lastKillAt = _clock;
    _chain++;
    const int mult = std::min(5, _chain);
    _score += (long)(mothership ? 500 : 100) * mult;
    const char *call = nullptr;
    if (mothership) {
        call = "MOTHERSHIP DOWN";
    } else if (_chain == 2) {
        call = "DOUBLE KILL";
    } else if (_chain == 3) {
        call = "TRIPLE KILL";
    } else if (_chain == 4) {
        call = "QUAD KILL";
    } else if (_chain >= 5) {
        call = "RAMPAGE";
    }
    if (call) {
        _callout = call;
        _calloutAt = _clock;
    }
}

// A near miss is a raider that gets close without the ship being hit, or a bolt that passes just
// clear and is flying away. Each raider or bolt scores only once.
void AlienFleet::awardNearMiss()
{
    _score += kNearMissPoints;
    reduceCooldowns(1.0f);
    _callout = "NEAR MISS  +50";
    _calloutAt = _clock;
}

void AlienFleet::checkNearMisses(const Vec2 &ship)
{
    if (_shipDead) {
        return;
    }
    const float raiderReach = kNearMissRaider * _screenH;
    for (Alien &a : _aliens) {
        if (!a.mothership && !a.grazed && a.pos.distance(ship) < raiderReach) {
            a.grazed = true;
            awardNearMiss();
        }
    }
    for (Bolt &b : _bolts) {
        const float d = b.pos.distance(ship);
        if (_phaseLeft > 0.0f) {
            // Phasing: a bolt that passes close sparks violet, but scores nothing.
            if (!b.grazed && d < 8.0f) {
                b.grazed = true;
                _rings.push_back({ship, 2.0f, 12.0f, _clock, 0.2f, Color4F(0.75f, 0.5f, 1.0f, 1.0f)});
            }
            continue;
        }
        if (!b.grazed && d >= 6.0f && d < kNearMissBolt && (b.pos - ship).dot(b.vel) > 0.0f) {
            b.grazed = true;
            awardNearMiss();
        }
    }
}

// Score readout with the live multiplier, and the kill callout that fades out after 1.5 s.
void AlienFleet::updateScoreHud()
{
    const bool chaining = _chain >= 2 && _clock - _lastKillAt <= 4.0f;
    if (_scoreLabel) {
        char buf[64];
        if (chaining) {
            snprintf(buf, sizeof(buf), "SCORE %ld   X%d", _score, std::min(5, _chain));
        } else {
            snprintf(buf, sizeof(buf), "SCORE %ld", _score);
        }
        _scoreLabel->setString(buf);
        _scoreLabel->setColor(chaining ? Color3B(255, 200, 90) : Color3B(140, 245, 255));
        _scoreLabel->setVisible(!_shipDead);
    }
    if (_calloutLabel) {
        const float age = _clock - _calloutAt;
        if (age > 1.5f || _shipDead) {
            _calloutLabel->setVisible(false);
        } else {
            _calloutLabel->setString(_callout);
            _calloutLabel->setVisible(true);
            _calloutLabel->setOpacity(static_cast<GLubyte>(255.0f * (1.0f - age / 1.5f)));
            // The text starts 30% larger and settles in over a quarter second.
            _calloutLabel->setScale(1.0f + 0.3f * std::max(0.0f, 1.0f - age / 0.25f));
        }
    }
}

// A standard raider may drop a pickup where it died. Missiles, shield repair and EMP are equally likely.
void AlienFleet::dropAt(const Vec2 &p)
{
    std::uniform_real_distribution<float> roll(0.0f, 1.0f);
    if (roll(_rng) >= kPickupChance) {
        return;
    }
    Pickup k;
    k.pos = p;
    k.kind = (int)(roll(_rng) * 3.0f) % 3;
    k.life = kPickupLife;
    _pickups.push_back(k);
}

// Pickups drift in place, vanish when their time runs out, and apply their effect when the ship reaches them.
void AlienFleet::updatePickups(float delta)
{
    const Vec2 ship = shipLocal();
    const float reach = kPickupReach * _screenH;
    for (size_t i = 0; i < _pickups.size();) {
        _pickups[i].life -= delta;
        if (_pickups[i].life <= 0.0f) {
            _pickups.erase(_pickups.begin() + i);
            continue;
        }
        if (!_shipDead && _pickups[i].pos.distance(ship) < reach) {
            switch (_pickups[i].kind) {
            case 0:
                _missileAmmo = kMissileMagazine;
                _missileReload = 0.0f;
                break;
            case 1:
                // Bring the shield straight back up. Any fire goes out with it.
                _shieldDown = 0.0f;
                _shipBurn = 0.0f;
                _shieldHits = 0;
                break;
            default:
                _ab[1].cd = 0.0f;
                _ab[1].flash = kAbFlash;
                break;
            }
            AudioEngine::play2d("sfx/generated/lock_beep_high.ogg", false, 0.6f);
            _pickups.erase(_pickups.begin() + i);
            continue;
        }
        ++i;
    }
}

// Each pickup is a colour-coded ring with a dot at its centre. The ring pulses, and it fades over its last 3 s.
void AlienFleet::drawPickups()
{
    for (const Pickup &k : _pickups) {
        Color4F col(1.0f, 0.86f, 0.55f, 1.0f);  // missiles: amber
        if (k.kind == 1) {
            col = Color4F(0.5f, 0.95f, 1.0f, 1.0f);  // shield: cyan
        } else if (k.kind == 2) {
            col = Color4F(0.75f, 0.85f, 1.0f, 1.0f);  // EMP: blue-white
        }
        const float fade = std::min(1.0f, k.life / 3.0f);
        const float pulse = 0.5f + 0.5f * sinf(_clock * 6.0f + k.pos.x * 0.01f);
        _fx->drawCircle(k.pos, 9.0f + 2.0f * pulse, 0.0f, 24, false, Color4F(col.r, col.g, col.b, 0.9f * fade));
        _fx->drawSolidCircle(k.pos, 3.5f, 0.0f, 16, Color4F(col.r, col.g, col.b, 0.9f * fade));
    }
}

// EMP pulse: raiders within one screen are stunned for 3 s and enemy bolts inside it fizzle out.
// The mothership is shielded against it. Recharges over 30 s.
static void drawRing(DrawNode *d, const Vec2 &c, float r, const Color4F &col)
{
    const int n = 40;
    for (int i = 0; i < n; i++) {
        const float a0 = 6.2832f * i / n;
        const float a1 = 6.2832f * (i + 1) / n;
        d->drawSegment(c + Vec2(cosf(a0), sinf(a0)) * r, c + Vec2(cosf(a1), sinf(a1)) * r, 1.5f, col);
    }
}

// Ion Harpoon (Q): fires a fast lance along the nose. A raider it strikes is marked for 4 s.
void AlienFleet::onQ()
{
    if (_markId != 0 && _markLeft > 0.0f && indexOfAlien(_markId) >= 0) {
        overload();
        return;
    }
    if (_lance.live || !abilityReady(0)) {
        return;
    }
    const Ship *s = static_cast<const Ship *>(_ship);
    const Vec2 nose = s->noseDirection();
    _lance.pos = shipLocal() + nose * 12.0f;
    _lance.prev = _lance.pos;
    _lance.vel = nose * kLanceSpeed + s->relativeVel();
    _lance.flown = 0.0f;
    _lance.live = true;
    _lance.trail.clear();
    AudioEngine::play2d("sfx/generated/ability_lance.ogg", false, 0.6f);
    _rings.push_back({_lance.pos, 4.0f, 14.0f, _clock, 0.15f, Color4F(0.3f, 0.85f, 1.0f, 1.0f)});
}

// Overload: the marked raider takes a lightning hit that chains to up to kChainHops nearby raiders.
void AlienFleet::overload()
{
    const int tid = _markId;
    const int ti = indexOfAlien(tid);
    _markId = 0;
    _markLeft = 0.0f;
    if (ti < 0) {
        startCooldown(0, kQCooldown);
        return;
    }
    const Vec2 t = _aliens[ti].pos;
    std::vector<int> chain;
    std::vector<Vec2> chainPos;
    Vec2 last = t;
    for (int hop = 0; hop < kChainHops; hop++) {
        int pick = -1;
        float best = 1.0e9f;
        for (const Alien &a : _aliens) {
            if (a.mothership || a.id == tid || std::find(chain.begin(), chain.end(), a.id) != chain.end()) {
                continue;
            }
            const float d = a.pos.distance(last);
            if (d < kChainReach * _screenH && d < best) {
                best = d;
                pick = a.id;
            }
        }
        if (pick < 0) {
            break;
        }
        const Vec2 p = _aliens[indexOfAlien(pick)].pos;
        chain.push_back(pick);
        chainPos.push_back(p);
        last = p;
    }
    const float now = _clock;
    _arcs.push_back({shipLocal(), t, now, 0.25f, true});
    Vec2 from = t;
    for (size_t k = 0; k < chainPos.size(); k++) {
        _arcs.push_back({from, chainPos[k], now + (k + 1) * kChainDelay, 0.2f, false});
        from = chainPos[k];
    }
    for (int id : chain) {
        const int idx = indexOfAlien(id);
        if (idx >= 0) {
            _aliens[idx].burn = kAlienBurnTime;
            _aliens[idx].stun = 1.5f;
            _score += 25;
        }
    }
    const int ta = indexOfAlien(tid);
    if (ta >= 0 && !_aliens[ta].mothership) {
        _rings.push_back({t, 6.0f, 30.0f, now, 0.3f, Color4F(1.0f, 0.9f, 0.5f, 1.0f)});
    }
    hitAlien((size_t)ta, t);
    static char overBuf[16];
    snprintf(overBuf, sizeof(overBuf), "OVERLOAD x%d", (int)chain.size());
    _callout = chain.empty() ? "OVERLOAD" : overBuf;
    _calloutAt = now;
    AudioEngine::play2d("sfx/generated/overload_zap.ogg", false, 0.8f);
    startCooldown(0, kQCooldown);
}

// Moves the lance, tests it against raiders along its path, and removes finished arcs and rings.
void AlienFleet::updateLance(float delta)
{
    const float now = _clock;
    for (size_t i = 0; i < _arcs.size();) {
        if (now - _arcs[i].start >= _arcs[i].life) {
            _arcs[i] = _arcs.back();
            _arcs.pop_back();
        } else {
            ++i;
        }
    }
    for (size_t i = 0; i < _rings.size();) {
        if (now - _rings[i].born >= _rings[i].life) {
            _rings[i] = _rings.back();
            _rings.pop_back();
        } else {
            ++i;
        }
    }
    if (!_lance.live) {
        return;
    }
    _lance.prev = _lance.pos;
    _lance.trail.push_back(_lance.prev);
    if (_lance.trail.size() > 6) {
        _lance.trail.erase(_lance.trail.begin());
    }
    const Vec2 step = _lance.vel * delta;
    _lance.pos += step;
    _lance.flown += step.length();
    // Swept test: the closest point on this frame's path to each raider, so the lance can't tunnel through.
    const Vec2 seg = _lance.pos - _lance.prev;
    const float l2 = seg.lengthSquared();
    int best = -1;
    float bestT = 2.0f;
    for (size_t i = 0; i < _aliens.size(); i++) {
        const Alien &a = _aliens[i];
        const float t = l2 > 0.0f ? std::max(0.0f, std::min(1.0f, (a.pos - _lance.prev).dot(seg) / l2)) : 0.0f;
        const Vec2 c = _lance.prev + seg * t;
        const float reach = a.mothership ? kMothershipRadius : kLanceHitR;
        if (c.distance(a.pos) < reach && t < bestT) {
            best = (int)i;
            bestT = t;
        }
    }
    if (best >= 0) {
        _markId = _aliens[best].id;
        _markLeft = kQMarkWindow;
        _aliens[best].vel *= 0.4f;
        AudioEngine::play2d("sfx/generated/ion_mark.ogg", false, volumeAt(_lance.pos, 0.7f));
        _rings.push_back({_lance.pos, 0.0f, 16.0f, now, 0.2f, Color4F(0.3f, 0.85f, 1.0f, 1.0f)});
        _lance.live = false;
        return;
    }
    // The lance passes through Earth and only ends once it has flown a screen.
    if (_lance.flown > _screenH) {
        _lance.live = false;
        startCooldown(0, kQCooldown);
    }
}

// Point defence: the closest player missile within one screen of the alien is shot down by one bolt that leads it.
// Returns false when no missile is in reach, so the caller can aim at the ship instead.
bool AlienFleet::pointDefend(const Alien &a)
{
    int pdTarget = -1;
    float best = _screenH;
    for (size_t j = 0; j < _missiles.size(); j++) {
        const float d = _missiles[j].pos.distance(a.pos);
        if (d < best) {
            best = d;
            pdTarget = (int)j;
        }
    }
    if (pdTarget < 0) {
        return false;
    }
    const Missile &mt = _missiles[pdTarget];
    const Vec2 aim = mt.pos + mt.vel * (best / 520.0f);
    fireAt(a.pos, aim, true);
    _bolts.back().intercept = true;
    return true;
}

// One repair step: the fire goes out first, then the shield comes back to one hit left, then to full.
void AlienFleet::repairOneStep()
{
    if (_shipDead) {
        return;
    }
    if (_shipBurn > 0.0f) {
        _shipBurn = 0.0f;
    } else if (_shieldDown > 0.0f) {
        _shieldDown = 0.0f;
        _shieldHits = kShieldHits - 1;
    } else if (_shieldHits > 0) {
        _shieldHits = 0;
    }
}

// The mark runs out after kQMarkWindow. Unused, it leaves Q ready after 2 s and drains the raider into the ship.
void AlienFleet::updateMark(float delta)
{
    if (_markId == 0) {
        return;
    }
    _markLeft -= delta;
    // The mark breaks at once if the ship drifts too far from the raider. Only a timeout with the raider in range drains it.
    const int idx = indexOfAlien(_markId);
    const bool inRange = idx >= 0 && _aliens[idx].pos.distance(shipLocal()) <= 2.0f * _screenH;
    if (_markLeft <= 0.0f || !inRange) {
        if (_markLeft <= 0.0f && inRange) {
            _drains.push_back({_markId, _clock, 0.8f});
            repairOneStep();
        }
        _markId = 0;
        _markLeft = 0.0f;
        startCooldown(0, kQCooldown);
    }
}

// Warp Vault (E): a 180 px dash along the nose. Bolts pass through for 0.35 s. Raiders next to the path are stunned on landing.
void AlienFleet::onF()
{
    if (_shipDead || _gameOver || _doomStarted || !abilityReady(4)) {
        return;
    }
    Ship *s = static_cast<Ship *>(_ship);
    s->startDash();
    startCooldown(4, kECooldown);
    _phaseLeft = 0.35f;
    _dashPath.clear();
    _dashPath.push_back(shipLocal());
    _ghostTimer = 0.0f;
    _streakLeft = 0.15f;
    AudioEngine::play2d("sfx/generated/warp_vault.ogg", false, 0.7f);
    _rings.push_back({shipLocal(), 4.0f, 20.0f, _clock, 0.25f, Color4F(0.75f, 0.5f, 1.0f, 1.0f)});
}

// Tracks the dash: the path, the ghosts, the phase timer, and the stun when the dash lands.
void AlienFleet::updateDash(float delta)
{
    _phaseLeft = std::max(0.0f, _phaseLeft - delta);
    _streakLeft = std::max(0.0f, _streakLeft - delta);
    for (size_t i = 0; i < _ghosts.size();) {
        if (_clock - _ghosts[i].born >= 0.3f) {
            _ghosts[i] = _ghosts.back();
            _ghosts.pop_back();
        } else {
            ++i;
        }
    }
    Ship *s = static_cast<Ship *>(_ship);
    const bool dashNow = s->dashing();
    if (dashNow) {
        _streakLeft = 0.15f;
        _dashPath.push_back(shipLocal());
        _ghostTimer -= delta;
        if (_ghostTimer <= 0.0f) {
            _ghostTimer = 0.025f;
            _ghosts.push_back({shipLocal(), s->noseDirection(), _clock});
        }
    }
    if (_dashWas && !dashNow) {
        const Vec2 end = shipLocal();
        _dashPath.push_back(end);
        for (Alien &a : _aliens) {
            if (a.mothership) {
                continue;
            }
            bool hit = false;
            for (size_t k = 1; k < _dashPath.size() && !hit; k++) {
                const Vec2 p0 = _dashPath[k - 1];
                const Vec2 seg = _dashPath[k] - p0;
                const float l2 = seg.lengthSquared();
                const float t = l2 > 0.0f ? std::max(0.0f, std::min(1.0f, (a.pos - p0).dot(seg) / l2)) : 0.0f;
                hit = (p0 + seg * t).distance(a.pos) < kVaultReach;
            }
            if (hit) {
                a.stun = kVaultStun;
                if (a.id == _markId) {
                    _markLeft = kQMarkWindow;
                    _callout = "VAULT STRIKE";
                    _calloutAt = _clock;
                }
            }
        }
        _rings.push_back({end, 4.0f, 24.0f, _clock, 0.3f, Color4F(0.75f, 0.5f, 1.0f, 1.0f)});
    }
    _dashWas = dashNow;
}

// Stable 0..1 hash, so the hole's particles keep their paths from frame to frame.
static float holeHash(int k)
{
    unsigned int x = (unsigned int)k * 2654435761u + 0x9e3779b9u;
    x ^= x >> 13;
    x *= 0x5bd1e995u;
    x ^= x >> 15;
    return (float)(x & 0xffffu) / 65535.0f;
}

// Singularity: throws a seed ahead of the nose. It opens into a black hole where it lands.
void AlienFleet::onE()
{
    if (_shipDead || _gameOver || _doomStarted || !abilityReady(2)) {
        return;
    }
    const Vec2 nose = static_cast<const Ship *>(_ship)->noseDirection();
    startCooldown(2, kHoleCooldown);
    _hole = Hole();
    _hole.live = true;
    _hole.from = shipLocal() + nose * 12.0f;
    _hole.pos = _hole.from + nose * kHoleThrow;
    AudioEngine::play2d("sfx/generated/singularity_open.ogg", false, 0.8f);
}

float AlienFleet::holeSize() const
{
    if (!_hole.live || _hole.age < kHoleSeedTime) {
        return 0.0f;
    }
    const float h = _hole.age - kHoleSeedTime;
    if (h < kHoleGrow) {
        const float k = 1.0f - h / kHoleGrow;
        return 1.0f - k * k * k;
    }
    if (h < kHoleLife) {
        return 1.0f + 0.06f * sinf((h - kHoleGrow) * 9.0f);
    }
    const float k = std::min(1.0f, (h - kHoleLife) / kHoleCollapse);
    return (1.0f - k) * (1.0f - k);
}

// Pulls raiders into a clockwise spiral and swallows them at the horizon. Alien bolts bend in and vanish.
// The mothership is too massive to move. After kHoleLife the hole collapses, then flares.
void AlienFleet::updateBlackHole(float delta)
{
    if (!_hole.live) {
        return;
    }
    _hole.age += delta;
    const Vec2 c = _hole.pos;
    const float core = kHoleCore * std::max(0.2f, holeSize());
    for (size_t i = 0; i < _hole.bits.size();) {
        HoleBit &b = _hole.bits[i];
        b.life -= delta;
        b.in += 260.0f * delta;
        b.r -= b.in * delta;
        b.a -= b.w * delta * std::min(6.0f, 40.0f / std::max(b.r, 4.0f));
        if (b.life <= 0.0f || b.r <= core * 0.7f) {
            _hole.bits[i] = _hole.bits.back();
            _hole.bits.pop_back();
        } else {
            ++i;
        }
    }
    if (_hole.age < kHoleSeedTime) {
        return;
    }
    const float h = _hole.age - kHoleSeedTime;
    if (!_hole.opened) {
        _hole.opened = true;
        _rings.push_back({c, 2.0f, 46.0f, _clock, 0.35f, Color4F(1.0f, 0.75f, 1.0f, 1.0f)});
        _rings.push_back({c, 70.0f, 4.0f, _clock, 0.4f, Color4F(0.6f, 0.35f, 1.0f, 1.0f)});
        AudioEngine::play2d("sfx/generated/singularity_hum.ogg", false, 0.6f);
    }
    if (!_hole.collapsing && h >= kHoleLife) {
        _hole.collapsing = true;
        AudioEngine::play2d("sfx/generated/singularity_collapse.ogg", false, 0.9f);
    }
    if (h >= kHoleLife + kHoleCollapse) {
        collapseHole();
        return;
    }
    const float reach = kHolePull * _screenH;
    const float strength = h < kHoleGrow ? h / kHoleGrow : (h < kHoleLife ? 1.0f : 1.6f);
    const float eatR = kHoleCore + 4.0f;
    for (size_t i = 0; i < _aliens.size();) {
        Alien &a = _aliens[i];
        const Vec2 d = c - a.pos;
        const float dist = d.length();
        if (a.mothership || dist >= reach) {
            ++i;
            continue;
        }
        if (dist < eatR) {
            consumeAlien(i);
            continue;
        }
        // Drag grows steeply towards the core, with a swirl. The raider's own speed bleeds away and it can't fire deep in.
        const Vec2 n = d / dist;
        const Vec2 t(-n.y, n.x);
        const float k = 1.0f - dist / reach;
        const float in = (70.0f + 430.0f * k * k) * strength;
        if (in * delta >= dist) {
            a.pos = c;
        } else {
            a.pos += (n * in + t * (in * 0.55f)) * delta;
        }
        a.vel *= std::max(0.0f, 1.0f - 3.0f * k * delta);
        if (k > 0.4f) {
            a.fireTimer = std::max(a.fireTimer, 0.3f);
        }
        ++i;
    }
    for (size_t i = 0; i < _bolts.size();) {
        Bolt &b = _bolts[i];
        const Vec2 d = c - b.pos;
        const float dist = d.length();
        if (dist < eatR) {
            _hole.bits.push_back({std::max(dist, core + 2.0f), atan2f(-d.y, -d.x), 3.0f, 60.0f, 0.6f, Color4F(1.0f, 0.5f, 0.3f, 1.0f)});
            _bolts[i] = _bolts.back();
            _bolts.pop_back();
            continue;
        }
        if (dist < reach) {
            // Bent at constant speed. A bent land bolt no longer has a land target.
            const float speed = b.vel.length();
            b.vel += d / dist * (1600.0f * (1.0f - dist / reach) * strength * delta);
            b.vel = b.vel.getNormalized() * speed;
            if (!b.intercept) {
                b.aimedAtShip = true;
            }
        }
        ++i;
    }
}

// A raider crosses the horizon: it shreds into debris that spirals in, and counts as a kill.
void AlienFleet::consumeAlien(size_t idx)
{
    const Vec2 c = _hole.pos;
    const Vec2 rel = _aliens[idx].pos - c;
    const float r0 = std::max(kHoleCore + 2.0f, rel.length());
    const float a0 = atan2f(rel.y, rel.x);
    std::uniform_real_distribution<float> jit(-0.5f, 0.5f);
    for (int k = 0; k < 22; k++) {
        const float f = k / 22.0f;
        const Color4F col = k % 3 == 0 ? Color4F(1.0f, 0.95f, 0.85f, 1.0f)
                          : (k % 3 == 1 ? Color4F(1.0f, 0.55f, 0.2f, 1.0f) : Color4F(0.7f, 0.5f, 1.0f, 1.0f));
        _hole.bits.push_back({r0 + 10.0f * jit(_rng) + 14.0f * f, a0 + 0.8f * jit(_rng), 4.0f + 3.0f * f,
                              20.0f + 40.0f * f, 1.2f, col});
    }
    _rings.push_back({c, kHoleCore * 3.5f, kHoleCore, _clock, 0.3f, Color4F(1.0f, 0.7f, 0.4f, 1.0f)});
    _hole.eaten++;
    registerKill(false);
    if (_hole.eaten >= 3) {
        static char eatBuf[24];
        snprintf(eatBuf, sizeof(eatBuf), "SINGULARITY x%d", _hole.eaten);
        _callout = eatBuf;
        _calloutAt = _clock;
    }
    AudioEngine::play2d("sfx/generated/singularity_consume.ogg", false, 0.85f);
    _aliens.erase(_aliens.begin() + idx);
}

// The hole collapses and flares. Raiders in the inner half catch fire, the rest of the reach is stunned and
// shoved out, bolts in reach are wiped, and a mothership in the inner half takes one hit.
void AlienFleet::collapseHole()
{
    const Vec2 c = _hole.pos;
    const float reach = kHolePull * _screenH;
    int caught = 0;
    for (Alien &a : _aliens) {
        if (a.mothership) {
            continue;
        }
        const float dist = a.pos.distance(c);
        if (dist >= reach) {
            continue;
        }
        if (dist < reach * 0.5f) {
            if (a.burn <= 0.0f) {
                a.burn = a.kind == kScout ? 0.01f : kAlienBurnTime;
            }
            caught++;
        } else {
            a.stun = std::max(a.stun, kHoleStun);
        }
        if (dist > 0.001f) {
            a.vel += (a.pos - c) / dist * (160.0f * (1.0f - dist / reach));
        }
    }
    for (size_t i = 0; i < _bolts.size();) {
        if (_bolts[i].pos.distance(c) < reach) {
            _bolts[i] = _bolts.back();
            _bolts.pop_back();
        } else {
            ++i;
        }
    }
    const int mi = _mothershipId != 0 ? indexOfAlien(_mothershipId) : -1;
    if (mi >= 0 && _aliens[mi].pos.distance(c) < reach * 0.5f) {
        if (_aliens[mi].hits + 1 >= kMothershipHits) {
            hitAlien((size_t)mi, _aliens[mi].pos);
        } else {
            _aliens[mi].hits++;
            _rings.push_back({_aliens[mi].pos, 6.0f, 40.0f, _clock, 0.4f, Color4F(1.0f, 0.6f, 0.3f, 1.0f)});
        }
    }
    _rings.push_back({c, 2.0f, reach * 0.5f, _clock, 0.35f, Color4F(1.0f, 1.0f, 1.0f, 1.0f)});
    _rings.push_back({c, 2.0f, reach * 0.3f, _clock, 0.25f, Color4F(1.0f, 0.7f, 0.35f, 1.0f)});
    _rings.push_back({c, 0.0f, reach * 0.75f, _clock, 0.5f, Color4F(1.0f, 0.45f, 0.8f, 1.0f)});
    _rings.push_back({c, 4.0f, reach, _clock, 0.7f, Color4F(0.6f, 0.35f, 1.0f, 1.0f)});
    std::uniform_real_distribution<float> angle(0.0f, 6.2832f);
    std::uniform_real_distribution<float> speed(150.0f, 650.0f);
    std::uniform_real_distribution<float> life(0.4f, 1.1f);
    for (int i = 0; i < 70; i++) {
        const float a = angle(_rng);
        _sparks.push_back({c, Vec2(cosf(a), sinf(a)) * speed(_rng), life(_rng)});
    }
    if (caught >= 2) {
        static char flareBuf[24];
        snprintf(flareBuf, sizeof(flareBuf), "COLLAPSE x%d", caught);
        _callout = flareBuf;
        _calloutAt = _clock;
    }
    _holeFlashAt = _clock;
    _holeFlashPos = c;
    _hole.live = false;
    _hole.bits.clear();
}

// Cooldown helpers. A slot that is not ready refuses the key and shakes.
bool AlienFleet::abilityReady(int i)
{
    if (_ab[i].cd <= 0.0f) {
        return true;
    }
    _ab[i].denied = kAbDenied;
    AudioEngine::play2d("sfx/generated/ability_denied.ogg", false, 0.4f);
    return false;
}

void AlienFleet::startCooldown(int i, float s)
{
    _ab[i].cd = s;
    _ab[i].cdMax = s;
}

// Takes s seconds off every cooldown except the missile reload. A cooldown that runs out chimes and flashes like a normal ready.
void AlienFleet::reduceCooldowns(float s)
{
    for (int i = 0; i < 5; i++) {
        if (i == 3) {
            continue;
        }
        Ability &ab = _ab[i];
        if (ab.cd > 0.0f) {
            ab.cd -= s;
            if (ab.cd <= 0.0f) {
                ab.cd = 0.0f;
                ab.flash = kAbFlash;
                AudioEngine::play2d("sfx/generated/ability_ready.ogg", false, 0.35f);
            }
        }
    }
}

// Counts cooldowns and flashes down. A slot that becomes ready plays its chime and flashes.
void AlienFleet::tickAbilities(float delta)
{
    for (int i = 0; i < 5; i++) {
        Ability &ab = _ab[i];
        if (i != 3 && ab.cd > 0.0f) {
            ab.cd -= delta;
            if (ab.cd <= 0.0f) {
                ab.cd = 0.0f;
                ab.flash = kAbFlash;
                AudioEngine::play2d("sfx/generated/ability_ready.ogg", false, 0.35f);
            }
        }
        ab.flash = std::max(0.0f, ab.flash - delta);
        ab.denied = std::max(0.0f, ab.denied - delta);
    }
}

// Ability bar: three slots above the console. Each shows its glyph, a clockwise cooldown sweep, a border
// that flashes when ready, and a countdown label. Denied presses shake the slot.
void AlienFleet::updateAbilityBar()
{
    if (!_abBar) {
        return;
    }
    _abBar->clear();
    const bool show = !_shipDead && !_gameOver;
    _abBar->setVisible(show);
    static const Color4F kCols[5] = {Color4F(0.35f, 0.85f, 1.0f, 1.0f), Color4F(0.7f, 0.8f, 1.0f, 1.0f),
                                     Color4F(1.0f, 0.55f, 0.3f, 1.0f), Color4F(1.0f, 0.86f, 0.55f, 1.0f),
                                     Color4F(0.75f, 0.5f, 1.0f, 1.0f)};
    const float h = 13.0f;
    _ab[3].cd = _missileReload;
    _ab[3].cdMax = kMissileReload;
    for (int i = 0; i < 5; i++) {
        const Ability &ab = _ab[i];
        const bool ready = ab.cd <= 0.0f;
        const bool recast = i == 0 && _markId != 0 && _markLeft > 0.0f;
        const Color4F gold(1.0f, 0.8f, 0.25f, 1.0f);
        if (_abLabels[i]) {
            if (recast && show) {
                char mb[16];
                snprintf(mb, sizeof(mb), "%.1f", _markLeft);
                _abLabels[i]->setString(mb);
                _abLabels[i]->setColor(Color3B(255, 204, 64));
                _abLabels[i]->setVisible(true);
            } else if (i == 3 && show && ready) {
                char ammoBuf[8];
                snprintf(ammoBuf, sizeof(ammoBuf), "%d", _missileAmmo);
                _abLabels[i]->setString(ammoBuf);
                _abLabels[i]->setColor(Color3B(255, 255, 255));
                _abLabels[i]->setVisible(true);
            } else if (ready || !show) {
                _abLabels[i]->setVisible(false);
            } else {
                char buf[16];
                if (ab.cd >= 1.0f) {
                    snprintf(buf, sizeof(buf), "%d", (int)ceilf(ab.cd));
                } else {
                    snprintf(buf, sizeof(buf), "%.1f", ab.cd);
                }
                _abLabels[i]->setString(buf);
                _abLabels[i]->setVisible(true);
            }
        }
        if (!show) {
            continue;
        }
        const float sx = -68.0f + 34.0f * i;
        const float shake = ab.denied > 0.0f ? 2.0f * sinf(3.14159265f * ab.denied / kAbDenied) : 0.0f;
        const Vec2 c(sx + shake, 0.0f);
        const Color4F col = kCols[i];
        _abBar->drawSolidRect(c - Vec2(h, h), c + Vec2(h, h), Color4F(0.03f, 0.08f, 0.12f, 0.85f));
        const Color4F glyph(col.r, col.g, col.b, ready ? 1.0f : 0.35f);
        if (i == 0 && recast) {
            // Overload is armed: a gold lightning zigzag replaces the harpoon.
            const Vec2 z[4] = {Vec2(0.0f, 7.0f), Vec2(-3.0f, 1.0f), Vec2(2.0f, 1.0f), Vec2(-1.0f, -7.0f)};
            for (int k = 0; k < 3; k++) {
                _abBar->drawLine(c + z[k], c + z[k + 1], gold);
            }
        } else if (i == 0) {
            // Ion Harpoon: a shaft with an arrowhead and a barb.
            _abBar->drawLine(c + Vec2(-7.0f, -7.0f), c + Vec2(6.0f, 6.0f), glyph);
            _abBar->drawTriangle(c + Vec2(6.0f, 6.0f), c + Vec2(2.0f, 6.0f), c + Vec2(6.0f, 2.0f), glyph);
            _abBar->drawLine(c + Vec2(2.0f, 2.0f), c + Vec2(-1.0f, 5.0f), glyph);
        } else if (i == 1) {
            // Nova: a dot with two rings.
            _abBar->drawSolidRect(c - Vec2(1.0f, 1.0f), c + Vec2(1.0f, 1.0f), glyph);
            drawRing(_abBar, c, 4.0f, glyph);
            drawRing(_abBar, c, 8.0f, glyph);
        } else if (i == 2) {
            // Singularity: a dark core inside a hot ring, with two spiral arms.
            _abBar->drawSolidCircle(c, 6.0f, 0.0f, 20, Color4F(glyph.r, glyph.g * 0.6f, glyph.b * 0.5f, glyph.a * 0.35f));
            _abBar->drawSolidCircle(c, 3.5f, 0.0f, 16, Color4F(0.0f, 0.0f, 0.0f, 1.0f));
            drawRing(_abBar, c, 4.0f, glyph);
            for (int arm = 0; arm < 2; arm++) {
                Vec2 prev = c + Vec2(cosf(arm * 3.14159f), sinf(arm * 3.14159f)) * 4.5f;
                for (int s = 1; s <= 6; s++) {
                    const float a = arm * 3.14159f + s * 0.4f;
                    const Vec2 p = c + Vec2(cosf(a), sinf(a)) * (4.5f + s * 0.75f);
                    _abBar->drawLine(prev, p, Color4F(glyph.r, glyph.g, glyph.b, glyph.a * (1.0f - s / 8.0f)));
                    prev = p;
                }
            }
        } else if (i == 4) {
            // Warp Vault: two forward chevrons.
            for (float x : {-4.0f, 2.0f}) {
                _abBar->drawLine(c + Vec2(x - 2.0f, -4.0f), c + Vec2(x + 2.0f, 0.0f), glyph);
                _abBar->drawLine(c + Vec2(x + 2.0f, 0.0f), c + Vec2(x - 2.0f, 4.0f), glyph);
            }
        }
        if (i == 3) {
            // Missiles: a small rocket with a nose cone.
            _abBar->drawSolidRect(c + Vec2(-2.0f, -6.0f), c + Vec2(2.0f, 4.0f), glyph);
            _abBar->drawTriangle(c + Vec2(-2.0f, 4.0f), c + Vec2(2.0f, 4.0f), c + Vec2(0.0f, 8.0f), glyph);
            // Magazine: one segment per round along the top inside edge. Spent rounds stay dark.
            for (int m = 0; m < kMissileMagazine; m++) {
                const float x0 = -9.5f + 4.0f * m;
                const bool loaded = m < _missileAmmo && _missileReload <= 0.0f;
                const Color4F seg = loaded ? Color4F(1.0f, 0.86f, 0.55f, 1.0f) : Color4F(0.25f, 0.25f, 0.28f, 0.6f);
                _abBar->drawSolidRect(c + Vec2(x0, 9.5f), c + Vec2(x0 + 3.0f, 11.5f), seg);
            }
        }
        // Cooldown sweep: a dark wedge from 12 o'clock, clockwise, covering the time left.
        if (!ready && ab.cdMax > 0.0f) {
            const float f = std::min(1.0f, ab.cd / ab.cdMax);
            const float span = 360.0f * f;
            auto edge = [&](float deg) {
                const float r = deg * 3.14159265f / 180.0f;
                const Vec2 d(cosf(r), sinf(r));
                const float m = std::max(fabsf(d.x), fabsf(d.y));
                return c + d * (h / m);
            };
            const Color4F dark(0.0f, 0.0f, 0.0f, 0.6f);
            Vec2 prev = edge(90.0f);
            for (float t = 6.0f; ; t += 6.0f) {
                const float tt = std::min(t, span);
                const Vec2 cur = edge(90.0f - tt);
                _abBar->drawTriangle(c, prev, cur, dark);
                prev = cur;
                if (tt >= span) {
                    break;
                }
            }
        }
        // Border: flashes white and grows outwards when ready, turns red when denied.
        Color4F border(col.r, col.g, col.b, ready ? 0.9f : 0.5f);
        if (ab.denied > 0.0f) {
            border = Color4F(1.0f, 0.25f, 0.2f, 1.0f);
        }
        if (ab.flash > 0.0f) {
            const float k = ab.flash / kAbFlash;
            border = Color4F(col.r + (1.0f - col.r) * k, col.g + (1.0f - col.g) * k, col.b + (1.0f - col.b) * k, 1.0f);
            const float g = h + 6.0f * (1.0f - k);
            _abBar->drawRect(c - Vec2(g, g), c + Vec2(g, g), Color4F(col.r, col.g, col.b, 0.8f * k));
        }
        if (recast) {
            // Gold border, 2 px, and a perimeter bar for the mark time left. It starts at the top centre and runs clockwise.
            border = gold;
            _abBar->drawRect(c - Vec2(h - 1.0f, h - 1.0f), c + Vec2(h - 1.0f, h - 1.0f), gold);
            auto perim = [h](float d) {
                if (d <= h) {
                    return Vec2(d, h);
                }
                d -= h;
                if (d <= 2.0f * h) {
                    return Vec2(h, h - d);
                }
                d -= 2.0f * h;
                if (d <= 2.0f * h) {
                    return Vec2(h - d, -h);
                }
                d -= 2.0f * h;
                if (d <= 2.0f * h) {
                    return Vec2(-h, -h + d);
                }
                d -= 2.0f * h;
                return Vec2(-h + d, h);
            };
            const bool blinkOff = _markLeft <= 1.0f && fmodf(_clock * 8.0f, 1.0f) < 0.5f;
            const float len = 8.0f * h * std::min(1.0f, _markLeft / kQMarkWindow);
            if (!blinkOff && len > 0.0f) {
                Vec2 prev = perim(0.0f);
                for (float d = 2.0f; ; d += 2.0f) {
                    const float dd = std::min(d, len);
                    const Vec2 p = perim(dd);
                    _abBar->drawLine(c + prev, c + p, gold);
                    prev = p;
                    if (dd >= len) {
                        break;
                    }
                }
            }
        }
        _abBar->drawRect(c - Vec2(h, h), c + Vec2(h, h), border);
    }
}

void AlienFleet::triggerEmp()
{
    if (_shipDead || !abilityReady(1)) {
        return;
    }
    // Burning: the pulse is a foam burst that puts the fire out and leaves enemies alone.
    const bool extinguish = _shipBurn > 0.0f;
    startCooldown(1, kEmpRecharge);
    _shipBurn = 0.0f;
    _empOrigin = shipLocal();
    if (extinguish) {
        _rings.push_back({_empOrigin, 4.0f, 60.0f, _clock, 0.5f, Color4F(0.6f, 0.95f, 1.0f, 1.0f)});
        _rings.push_back({_empOrigin, 4.0f, 36.0f, _clock, 0.35f, Color4F(1.0f, 1.0f, 1.0f, 1.0f)});
        _callout = "FIRE OUT";
        _calloutAt = _clock;
        const float bradius = kEmpRadius * _screenH;
        for (size_t i = 0; i < _bolts.size();) {
            if (_bolts[i].pos.distance(_empOrigin) < bradius) {
                _bolts[i] = _bolts.back();
                _bolts.pop_back();
            } else {
                ++i;
            }
        }
        AudioEngine::play2d("sfx/generated/ability_ready.ogg", false, 0.6f);
        return;
    }
    _empAt = _clock;
    const float radius = kEmpRadius * _screenH;
    int stunned = 0;
    bool frozen = false;
    for (Alien &a : _aliens) {
        if (!a.mothership && a.pos.distance(_empOrigin) < radius) {
            stunned++;
            if (_markId != 0 && a.id == _markId) {
                a.stun = 6.0f;
                _markLeft = kQMarkWindow;
                frozen = true;
            } else {
                a.stun = kEmpStun;
            }
        }
    }
    if (frozen) {
        _callout = "FROZEN";
        _calloutAt = _clock;
    } else if (stunned >= 3) {
        static char novaBuf[16];
        snprintf(novaBuf, sizeof(novaBuf), "NOVA x%d", stunned);
        _callout = novaBuf;
        _calloutAt = _clock;
    }
    for (size_t i = 0; i < _bolts.size();) {
        if (_bolts[i].pos.distance(_empOrigin) < radius) {
            _bolts[i] = _bolts.back();
            _bolts.pop_back();
        } else {
            ++i;
        }
    }
    AudioEngine::play2d("sfx/generated/emp_pulse.ogg", false, 0.7f);
    AudioEngine::play2d("sfx/generated/nova_shimmer.ogg", false, 0.5f);
}

// One small missile icon centred on cx, pointing up the console.
static void drawMissileIcon(DrawNode *d, float cx, const Color4F &col)
{
    d->drawSolidRect(Vec2(cx - 1.5f, -4.0f), Vec2(cx + 1.5f, 4.0f), col);
    d->drawTriangle(Vec2(cx - 1.5f, 4.0f), Vec2(cx + 1.5f, 4.0f), Vec2(cx, 8.0f), col);
}

// Missile magazine on the console: one icon per round. Fired rounds vanish. During the reload the
// full row shows dimmed, and the icons light up again when the magazine is full.
void AlienFleet::updateMissileLabel()
{
    if (!_missileIcons) {
        return;
    }
    if (_shipDead) {
        _missileIcons->setVisible(false);
        return;
    }
    _missileIcons->setVisible(true);
    _missileIcons->clear();
    const bool reloading = _missileReload > 0.0f;
    for (int i = 0; i < kMissileMagazine; i++) {
        // The row ends at the right edge of the console, so the last icon sits at x = 0.
        const float cx = -(kMissileMagazine - 1 - i) * 9.0f;
        if (reloading) {
            drawMissileIcon(_missileIcons, cx, Color4F(0.45f, 0.5f, 0.55f, 0.5f));
        } else if (i < _missileAmmo) {
            drawMissileIcon(_missileIcons, cx, Color4F(1.0f, 0.86f, 0.55f, 1.0f));
        }
    }
}

// The pulse ring expanding from the ship, and electric arcs crackling around stunned raiders.
// Jagged electric line from a to b. The seed picks the kinks, so the same seed always looks the same.
static void drawJagged(DrawNode *d, const Vec2 &a, const Vec2 &b, float amp, float width, const Color4F &col, float seed)
{
    const int n = 12;
    const Vec2 dir = b - a;
    const float len = dir.length();
    const Vec2 perp = len > 0.0f ? Vec2(-dir.y, dir.x) / len : Vec2(0.0f, 1.0f);
    Vec2 prev = a;
    for (int i = 1; i <= n; i++) {
        Vec2 p = a + dir * (float(i) / n);
        if (i < n) {
            float j = sinf(seed * 12.9898f + i * 78.233f) * 43758.5453f;
            j -= floorf(j);
            p += perp * ((j * 2.0f - 1.0f) * amp);
        }
        d->drawSegment(prev, p, width, col);
        prev = p;
    }
}

// Nova Pulse (W): a flash, a three-ring wavefront with a wash, lightning spokes and an echo ring.
// Stunned raiders also get a jagged crackle and three orbiting dots.
void AlienFleet::drawEmp()
{
    const float R = kEmpRadius * _screenH;
    const float k = _clock - _empAt;
    if (k >= 0.0f && k < 0.08f) {
        _fx->drawDot(_empOrigin, 30.0f, Color4F(1.0f, 1.0f, 1.0f, 1.0f - k / 0.08f));
    }
    if (k >= 0.0f && k < 0.5f) {
        const float t = k / 0.5f;
        const float r = R * (1.0f - powf(1.0f - t, 3.0f));
        const float a = 1.0f - t;
        _fx->drawDot(_empOrigin, r, Color4F(0.5f, 0.65f, 1.0f, 0.08f * a));
        _fx->drawCircle(_empOrigin, r, 0.0f, 64, false, Color4F(0.7f, 0.8f, 1.0f, 0.9f * a));
        _fx->drawCircle(_empOrigin, r - 6.0f, 0.0f, 64, false, Color4F(0.7f, 0.8f, 1.0f, 0.5f * a));
        _fx->drawCircle(_empOrigin, r - 14.0f, 0.0f, 64, false, Color4F(0.7f, 0.8f, 1.0f, 0.25f * a));
    }
    if (k >= 0.0f && k < 0.3f) {
        // Eight spokes, rotated by a fixed offset chosen when the pulse fired.
        const float off = fmodf(_empAt * 2.3f, 0.785f);
        for (int i = 0; i < 8; i++) {
            const float ang = off + i * 0.785f;
            const Vec2 dir(cosf(ang), sinf(ang));
            drawJagged(_fx, _empOrigin, _empOrigin + dir * R, 0.012f * R, 1.0f,
                       Color4F(0.75f, 0.9f, 1.0f, 1.0f - k / 0.3f), (float)i + _empAt);
        }
    }
    if (k >= 0.25f && k < 0.8f) {
        const float t = (k - 0.25f) / 0.55f;
        const float r = R * (1.0f - powf(1.0f - t, 3.0f));
        _fx->drawCircle(_empOrigin, r, 0.0f, 96, false, Color4F(0.7f, 0.85f, 1.0f, 0.35f * (1.0f - t)));
    }
    for (const Alien &al : _aliens) {
        if (al.stun <= 0.0f) {
            continue;
        }
        // Electric crackle, reshuffled 20 times a second, and three dots orbiting at 9 px. Both fade in the last 0.3 s.
        const float fade = std::min(1.0f, al.stun / 0.3f);
        for (int c = 0; c < 2; c++) {
            const float seed = al.id * 1.7f + c * 2.1f + floorf(_clock * 20.0f) * 0.9f;
            const float a0 = fmodf(seed * 3.3f, 6.2832f);
            const Vec2 p0 = al.pos + Vec2(cosf(a0), sinf(a0)) * 8.0f;
            const Vec2 p1 = p0 + Vec2(cosf(a0 + 1.2f), sinf(a0 + 1.2f)) * 6.0f;
            drawJagged(_fx, p0, p1, 1.5f, 0.5f, Color4F(0.55f, 0.85f, 1.0f, 0.8f * fade), seed);
        }
        for (int o = 0; o < 3; o++) {
            const float a = _clock * 6.2832f + o * 2.0944f;
            _fx->drawDot(al.pos + Vec2(cosf(a), sinf(a)) * 9.0f, 1.5f, Color4F(0.7f, 0.9f, 1.0f, 0.9f * fade));
        }
    }
}

// Ability visuals: the harpoon lance, the gold mark reticle, Overload arcs and the expanding rings.
// Black hole: sinking ripples at the edge of the pull, a violet halo, matter streaming in, a Keplerian accretion
// disk brighter on its approaching side, swallowed debris, tidal streaks on caught raiders, the black horizon and a photon ring.
void AlienFleet::drawBlackHole()
{
    const float now = _clock;
    const float reach = kHolePull * _screenH;
    const float fk = (now - _holeFlashAt) / 0.3f;
    if (fk >= 0.0f && fk < 1.0f) {
        _fx->drawSolidCircle(_holeFlashPos, reach * (0.2f + 0.5f * fk), 0.0f, 48, Color4F(0.6f, 0.35f, 1.0f, 0.25f * (1.0f - fk)));
        _fx->drawSolidCircle(_holeFlashPos, reach * (0.05f + 0.2f * fk), 0.0f, 32, Color4F(1.0f, 0.95f, 0.9f, 0.85f * (1.0f - fk)));
    }
    if (!_hole.live) {
        return;
    }
    const Vec2 c = _hole.pos;
    if (_hole.age < kHoleSeedTime) {
        // The seed in flight: a dark bead in a pink rim, with a violet streak behind it.
        const float k = _hole.age / kHoleSeedTime;
        const Vec2 path = _hole.pos - _hole.from;
        const Vec2 p = _hole.from + path * k;
        _fx->drawSegment(_hole.from + path * std::max(0.0f, k - 0.4f), p, 2.5f, Color4F(0.55f, 0.3f, 1.0f, 0.35f));
        _fx->drawSegment(_hole.from + path * std::max(0.0f, k - 0.2f), p, 1.0f, Color4F(1.0f, 0.8f, 1.0f, 0.8f));
        _fx->drawSolidCircle(p, 4.0f, 0.0f, 12, Color4F(0.02f, 0.0f, 0.06f, 1.0f));
        _fx->drawCircle(p, 5.0f, 0.0f, 16, false, Color4F(1.0f, 0.7f, 1.0f, 0.9f));
        return;
    }
    const float h = _hole.age - kHoleSeedTime;
    const float g = holeSize();
    const float core = kHoleCore * g;
    const float fade = _hole.collapsing ? g : std::min(1.0f, h / kHoleGrow);
    for (int k = 0; k < 4; k++) {
        const float f = fmodf(h * 0.55f + k * 0.25f, 1.0f);
        const float alpha = 0.16f * sinf(3.14159f * f) * fade;
        _fx->drawCircle(c, reach * (1.0f - f) + core, 0.0f, 72, false, Color4F(0.55f, 0.35f, 1.0f, alpha));
    }
    for (int l = 0; l < 5; l++) {
        _fx->drawSolidCircle(c, core * (5.0f - 0.7f * l), 0.0f, 40, Color4F(0.4f, 0.15f, 0.7f, 0.05f * fade));
    }
    // Infalling streams, clockwise like the pull: pale violet far out, hot orange near the horizon.
    for (int k = 0; k < 56; k++) {
        const float seed = holeHash(k);
        const float f = fmodf(h * (0.35f + 0.25f * holeHash(k + 101)) + seed, 1.0f);
        auto at = [&](float ff) {
            const float r = core + (reach - core) * (1.0f - ff) * (1.0f - ff);
            const float a = seed * 6.2832f - 7.0f * ff * ff;
            return c + Vec2(cosf(a), sinf(a)) * r;
        };
        const Color4F col(0.7f + 0.3f * f, 0.55f + 0.2f * f, 1.0f - 0.6f * f, 0.75f * sinf(3.14159f * f) * fade);
        _fx->drawSegment(at(std::max(0.0f, f - 0.04f)), at(f), 0.6f + 0.8f * f, col);
    }
    // Accretion disk: inner streaks orbit fastest. Doppler beaming lifts one side.
    for (int k = 0; k < 96; k++) {
        const float u = holeHash(k + 300);
        const float rr = 1.25f + 2.3f * u * u;
        const float r = core * rr;
        const float w = 7.0f * powf(1.25f / rr, 1.5f);
        const float a = holeHash(k + 500) * 6.2832f - w * h;
        const float len = 0.25f + 0.35f * holeHash(k + 700);
        const float beam = 0.55f + 0.45f * cosf(a - 0.8f);
        Color4F col = u < 0.3f ? Color4F(1.0f, 0.93f, 0.75f, 1.0f)
                    : (u < 0.65f ? Color4F(1.0f, 0.58f, 0.18f, 1.0f) : Color4F(0.9f, 0.25f, 0.45f, 1.0f));
        col.a = 0.85f * beam * fade;
        const Vec2 p0 = c + Vec2(cosf(a + len), sinf(a + len)) * r;
        const Vec2 p1 = c + Vec2(cosf(a + len * 0.5f), sinf(a + len * 0.5f)) * r;
        const Vec2 p2 = c + Vec2(cosf(a), sinf(a)) * r;
        _fx->drawSegment(p0, p1, 0.7f, col);
        _fx->drawSegment(p1, p2, 0.7f, col);
    }
    for (const HoleBit &b : _hole.bits) {
        const Vec2 p = c + Vec2(cosf(b.a), sinf(b.a)) * b.r;
        const Vec2 q = c + Vec2(cosf(b.a + 0.18f), sinf(b.a + 0.18f)) * (b.r + 5.0f);
        _fx->drawSegment(q, p, 1.0f, Color4F(b.col.r, b.col.g, b.col.b, std::min(1.0f, b.life * 2.0f)));
    }
    for (const Alien &a : _aliens) {
        if (a.mothership) {
            continue;
        }
        const Vec2 d = c - a.pos;
        const float dist = d.length();
        if (dist < reach * 0.6f && dist > core) {
            const float k = 1.0f - dist / (reach * 0.6f);
            _fx->drawSegment(a.pos, a.pos + d * (0.35f * k), 0.5f + 1.5f * k, Color4F(0.8f, 0.6f, 1.0f, 0.5f * k * fade));
        }
    }
    _fx->drawSolidCircle(c, core, 0.0f, 40, Color4F(0.0f, 0.0f, 0.0f, 1.0f));
    const float flick = 0.85f + 0.15f * sinf(now * 37.0f);
    _fx->drawCircle(c, core * 1.08f, 0.0f, 48, false, Color4F(1.0f, 0.88f, 0.65f, flick * fade));
    _fx->drawCircle(c, core * 1.18f, 0.0f, 48, false, Color4F(1.0f, 0.6f, 0.3f, 0.45f * fade));
    _fx->drawCircle(c, core * 1.7f, 0.0f, 48, false, Color4F(0.85f, 0.8f, 1.0f, 0.18f * fade));
}

void AlienFleet::drawAbilityFx()
{
    drawBlackHole();
    const float now = _clock;
    // Energy draining from a raider whose mark ran out: purple beads stream from it into the ship.
    for (size_t i = 0; i < _drains.size();) {
        const Drain d = _drains[i];
        const float age = now - d.t0;
        if (age >= d.dur) {
            _drains[i] = _drains.back();
            _drains.pop_back();
            continue;
        }
        const int ai = indexOfAlien(d.id);
        if (ai >= 0) {
            const Vec2 from = _aliens[ai].pos;
            const Vec2 to = shipLocal();
            const float fade = 1.0f - age / d.dur;
            _fx->drawSegment(from, to, 1.0f, Color4F(0.6f, 0.4f, 1.0f, 0.35f * fade));
            for (int k = 0; k < 5; k++) {
                const float f = fmodf(age * 2.0f + k / 5.0f, 1.0f);
                _fx->drawSolidCircle(from + (to - from) * f, 2.5f, 0.0f, 8, Color4F(0.85f, 0.65f, 1.0f, fade));
            }
        }
        i++;
    }
    if (_lance.live) {
        const Vec2 dir = _lance.vel.getNormalized();
        _fx->drawSegment(_lance.pos - dir * 22.0f, _lance.pos, 3.0f, Color4F(0.3f, 0.85f, 1.0f, 0.45f));
        _fx->drawSegment(_lance.pos - dir * 14.0f, _lance.pos, 1.0f, Color4F(1.0f, 1.0f, 1.0f, 1.0f));
        const size_t n = _lance.trail.size();
        for (size_t i = 1; i < n; i++) {
            const float a = 0.5f * (float)i / (float)n;
            _fx->drawSegment(_lance.trail[i - 1], _lance.trail[i], 1.0f, Color4F(0.5f, 0.9f, 1.0f, a));
        }
        if (n > 0) {
            _fx->drawSegment(_lance.trail[n - 1], _lance.pos, 1.0f, Color4F(0.5f, 0.9f, 1.0f, 0.5f));
        }
    }
    const int mi = _markId != 0 ? indexOfAlien(_markId) : -1;
    if (mi >= 0) {
        const Vec2 c = _aliens[mi].pos;
        const float hz = _markLeft <= 1.0f ? 10.0f : 4.0f;
        const float alpha = 0.8f + 0.2f * sinf(now * 6.2832f * hz);
        const Color4F gold(1.0f, 0.8f, 0.25f, alpha);
        for (int i = 0; i < 3; i++) {
            const float a = now * 3.14159265f + i * 2.0944f;
            const Vec2 apex = c + Vec2(cosf(a), sinf(a)) * 14.0f;
            const Vec2 l = c + Vec2(cosf(a - 0.35f), sinf(a - 0.35f)) * 9.0f;
            const Vec2 r = c + Vec2(cosf(a + 0.35f), sinf(a + 0.35f)) * 9.0f;
            _fx->drawSegment(l, apex, 0.6f, gold);
            _fx->drawSegment(r, apex, 0.6f, gold);
        }
        // Time left on the mark, as an arc that shrinks clockwise.
        const float frac = std::min(1.0f, _markLeft / kQMarkWindow);
        const int steps = 24;
        Vec2 prev = c + Vec2(0.0f, 17.0f);
        for (int s = 1; s <= steps * frac; s++) {
            const float a = 1.5708f - 6.2832f * frac * (float)s / (float)(steps * frac + 1e-3f);
            const Vec2 p = c + Vec2(cosf(a), sinf(a)) * 17.0f;
            _fx->drawSegment(prev, p, 0.5f, Color4F(1.0f, 0.8f, 0.25f, 0.5f));
            prev = p;
        }
    }
    for (size_t i = 0; i < _arcs.size(); i++) {
        const Arc &ar = _arcs[i];
        const float age = now - ar.start;
        if (age < 0.0f || age >= ar.life) {
            continue;
        }
        const float alpha = 1.0f - std::max(0.0f, (age - (ar.life - 0.1f)) / 0.1f);
        const float amp = ar.main ? 5.0f : 3.0f;
        const float seed = (float)((int)(now / 0.03f) + (int)i * 17);
        drawJagged(_fx, ar.a, ar.b, amp, ar.main ? 3.0f : 2.0f, Color4F(0.5f, 0.8f, 1.0f, 0.5f * alpha), seed);
        drawJagged(_fx, ar.a, ar.b, amp, 1.0f, Color4F(1.0f, 1.0f, 1.0f, alpha), seed);
        if (age < 0.05f) {
            _fx->drawDot(ar.b, 5.0f, Color4F(1.0f, 1.0f, 1.0f, 1.0f));
        }
    }
    // Warp Vault: ghosts, violet streak along the dash path, and the phase shimmer.
    for (const Ghost &g : _ghosts) {
        const float age = now - g.born;
        if (age < 0.0f || age >= 0.3f) {
            continue;
        }
        const Vec2 side(-g.dir.y, g.dir.x);
        const Vec2 nose = g.pos + g.dir * 8.0f;
        const Vec2 l = g.pos - g.dir * 4.0f - side * 3.0f;
        const Vec2 r = g.pos - g.dir * 4.0f + side * 3.0f;
        const Color4F gc(0.75f, 0.5f, 1.0f, 0.7f * (1.0f - age / 0.3f));
        _fx->drawSegment(nose, l, 0.6f, gc);
        _fx->drawSegment(nose, r, 0.6f, gc);
        _fx->drawSegment(l, r, 0.6f, gc);
    }
    if (_streakLeft > 0.0f && _dashPath.size() > 1) {
        const float a = 0.6f * std::min(1.0f, _streakLeft / 0.15f);
        for (size_t k = 1; k < _dashPath.size(); k++) {
            _fx->drawSegment(_dashPath[k - 1], _dashPath[k], 2.0f, Color4F(0.75f, 0.5f, 1.0f, a));
        }
    }
    if (_phaseLeft > 0.0f) {
        const float pr = 10.0f + 1.5f * sinf(now * 60.0f);
        _fx->drawCircle(shipLocal(), pr, 0.0f, 32, false, Color4F(0.75f, 0.5f, 1.0f, 0.5f));
    }
    for (const Ring &rg : _rings) {
        const float k = (now - rg.born) / rg.life;
        if (k < 0.0f || k >= 1.0f) {
            continue;
        }
        const float r = rg.r0 + (rg.r1 - rg.r0) * k;
        _fx->drawCircle(rg.pos, r, 0.0f, 48, false, Color4F(rg.col.r, rg.col.g, rg.col.b, rg.col.a * (1.0f - k)));
    }
}

// Shield status on the console: the seconds left while it is down. It blinks in the final 10 s.
void AlienFleet::updateShieldLabel()
{
    if (!_shieldLabel) {
        return;
    }
    if (_shipDead) {
        _shieldLabel->setVisible(false);
        return;
    }
    _shieldLabel->setVisible(true);
    if (_shieldDown > 0.0f) {
        char buf[48];
        snprintf(buf, sizeof(buf), "SHIELD DOWN  %d S", (int)ceilf(_shieldDown));
        _shieldLabel->setString(buf);
        _shieldLabel->setColor(Color3B(255, 170, 60));
        const bool blink = _shieldDown < 10.0f && fmodf(_clock, 0.5f) < 0.25f;
        _shieldLabel->setOpacity(blink ? 110 : 255);
    } else {
        _shieldLabel->setString("SHIELD UP");
        _shieldLabel->setColor(Color3B(120, 220, 255));
        _shieldLabel->setOpacity(255);
    }
}

// The lock tab on top of the console: the locked target's type and its distance in kilometres.
void AlienFleet::updateLockLabel()
{
    if (!_lockLabel || !_lockTab) {
        return;
    }
    _lockTab->clear();
    const int idx = _lockId != 0 ? indexOfAlien(_lockId) : -1;
    if (idx < 0 || _shipDead) {
        // Nothing locked, so the tab disappears.
        _lockLabel->setVisible(false);
        _lockShownId = 0;
        return;
    }
    const Alien &a = _aliens[idx];
    if (a.id != _lockShownId) {
        _lockShownId = a.id;
        _lockSince = _clock;
    }
    const char *type = a.mothership ? "MOTHERSHIP" : (a.kind == kScout ? "SCOUT" : (a.kind == kBomber ? "BOMBER" : "RAIDER"));
    const int km = (int)lroundf(a.pos.distance(shipLocal()) * 6.706f); // 1 px is 6,706 m
    char buf[64];
    snprintf(buf, sizeof(buf), "%s  %d KM", type, km);
    _lockLabel->setString(buf);
    _lockLabel->setVisible(true);

    // The tab sizes itself to the text. A fresh lock snaps open from the centre with a bright edge.
    const float age = _clock - _lockSince;
    const float open = std::min(1.0f, age / 0.18f);
    const float fresh = std::max(0.0f, 1.0f - age / 0.4f);
    const float hw = (_lockLabel->getContentSize().width * 0.5f + 16.0f) * (0.3f + 0.7f * open);
    _lockLabel->setOpacity(static_cast<uint8_t>(255.0f * open));
    const float pulse = 0.65f + 0.25f * sinf(_clock * 6.0f);
    const Color4F edge(1.0f, 0.3f + 0.6f * fresh, 0.25f + 0.6f * fresh, std::min(1.0f, pulse + fresh));
    // A trapezoid sitting on the console bar, wider at its base.
    Vec2 tab[4] = {Vec2(-hw - 6.0f, -8.0f), Vec2(hw + 6.0f, -8.0f), Vec2(hw, 8.0f), Vec2(-hw, 8.0f)};
    _lockTab->drawPolygon(tab, 4, Color4F(0.14f, 0.02f, 0.03f, 0.82f), 1.0f, edge);
    // A faint scan line sweeps across the tab.
    const float sx = -hw + fmodf(age * 60.0f, 2.0f * hw);
    _lockTab->drawSegment(Vec2(sx, -6.0f), Vec2(sx, 6.0f), 0.5f, Color4F(1.0f, 0.4f, 0.3f, 0.25f));
    if (open < 1.0f) {
        return;
    }
    // A spinning diamond reticle at the left end of the tab.
    const Vec2 rc(-hw + 8.0f, 0.0f);
    const float spin = _clock * 3.0f;
    Vec2 rp[4];
    for (int i = 0; i < 4; i++) {
        rp[i] = rc + Vec2(cosf(spin + i * 1.5708f), sinf(spin + i * 1.5708f)) * 3.5f;
    }
    for (int i = 0; i < 4; i++) {
        _lockTab->drawSegment(rp[i], rp[(i + 1) % 4], 0.6f, edge);
    }
    _lockTab->drawDot(rc, 1.0f, Color4F(1.0f, 0.5f, 0.4f, 1.0f));
}

void AlienFleet::updateAlien(Alien &a, float delta, const Vec2 &ship)
{
    const float R = (float)Ship::PLANET_RADIUS;
    const float dShip = a.pos.distance(ship);
    // Stunned by the EMP: no steering and no firing, just a drift that slows toward a stop.
    if (a.stun > 0.0f) {
        a.stun = std::max(0.0f, a.stun - delta);
        a.vel *= expf(-2.0f * delta);
        a.pos += a.vel * delta;
        return;
    }
    if (a.mothership) {
        // The carrier closes to its standoff distance from the ship, then holds there and drifts slowly.
        const float standoff = kMothershipStandoff * _screenH;
        const Vec2 toShip = (ship - a.pos).getNormalized();
        const Vec2 tangent(-toShip.y, toShip.x);
        const float closing = fminf(fmaxf((dShip - standoff) * 0.1f, -60.0f), 60.0f);
        a.vel = toShip * closing + tangent * 15.0f;
        a.pos += a.vel * delta;
        // Two cannons fire a volley every 0.4 to 0.6 s. A missile within one screen takes priority over the ship.
        a.fireTimer -= delta;
        if (a.fireTimer <= 0.0f) {
            std::uniform_real_distribution<float> jitter(0.0f, 1.0f);
            if (!pointDefend(a) && dShip < _screenH) {
                const Vec2 dir = (ship - a.pos).getNormalized();
                const Vec2 perp(-dir.y, dir.x);
                fireAt(a.pos + perp * 8.0f, ship, true);
                fireAt(a.pos - perp * 8.0f, ship, true);
            }
            // Raging cannons fire twice as fast.
            a.fireTimer = mothershipRaging() ? 0.2f + 0.15f * jitter(_rng) : 0.4f + 0.2f * jitter(_rng);
        }
        return;
    }
    // Scouts hunt the ship from three screens away. Bombers never attack it and only bomb land.
    const float huntRange = a.kind == kScout ? 3.0f * _screenH : _screenH;
    a.combat = a.kind != kBomber && dShip < huntRange;
    std::uniform_real_distribution<float> jitter(0.0f, 1.0f);
    Vec2 vel;
    if (a.combat) {
        // Close to a standoff distance, then circle the ship while firing at it. Scouts close in tighter and fly faster.
        const bool scout = a.kind == kScout;
        const float standoff = (scout ? 0.4f : 0.6f) * _screenH;
        const float maxSpeed = scout ? 320.0f : 200.0f;
        const Vec2 toShip = (ship - a.pos).getNormalized();
        const Vec2 tangent(-toShip.y, toShip.x);
        vel = toShip * ((dShip - standoff) * 0.8f) + tangent * (scout ? 160.0f : 90.0f);
        if (vel.length() > maxSpeed) {
            vel = vel.getNormalized() * maxSpeed;
        }
        a.fireTimer -= delta;
        // Bolts reach one screen, so a scout holds fire until it is that close. Scouts fire less often than standard raiders.
        if (a.fireTimer <= 0.0f) {
            // Missiles in reach take priority over the ship. Otherwise fire at the ship once it is in range.
            if (!pointDefend(a) && dShip < _screenH) {
                fireAt(a.pos, ship, true);
                _bolts.back().fromScout = scout;
            }
            a.fireTimer = scout ? 1.2f + 0.6f * jitter(_rng) : 0.8f + 0.6f * jitter(_rng);
        }
    } else {
        // Patrol: circle Earth at 1.3 radii and bombard unscorched land from there.
        if (a.orbitRadius <= 0.0f) {
            a.orbitRadius = 1.3f * R;
        }
        const Vec2 n = a.pos.getNormalized();
        const Vec2 tangent(-n.y, n.x);
        vel = tangent * (a.kind == kBomber ? 20.0f : 40.0f) - n * ((a.pos.length() - a.orbitRadius) * 0.5f);
        // Bombers are slow.
        if (a.kind == kBomber && vel.length() > 80.0f) {
            vel = vel.getNormalized() * 80.0f;
        }
        a.fireTimer -= delta;
        if (a.fireTimer <= 0.0f && pointDefend(a)) {
            // A missile in reach is shot down before the alien bombs land.
            a.fireTimer = 0.4f + 0.2f * jitter(_rng);
        } else if (a.fireTimer <= 0.0f) {
            Vec2 target;
            if (pickLandTarget(a.pos, target, kLandBoltMaxScreens * _screenH)) {
                // Unscorched land is in range: fire, and climb back toward the cruising orbit of 1.3 radii.
                fireAt(a.pos, target, false);
                const float higher = a.orbitRadius + 0.05f * _screenH;
                a.orbitRadius = higher < 1.3f * R ? higher : 1.3f * R;
                a.fireTimer = (a.kind == kBomber ? 1.2f : 2.5f) + 2.0f * jitter(_rng); // bombers bomb about twice as often
            } else {
                // No unscorched land in range: sink the orbit gradually toward Earth's centre, and check again soon.
                const float lower = a.orbitRadius - 0.05f * _screenH;
                a.orbitRadius = lower > 0.0f ? lower : 0.0f;
                a.fireTimer = 0.5f;
            }
        }
    }
    a.vel = vel;
    a.pos += vel * delta;
}

// Saucers are drawn about 11 px wide, the same as the player's hull at default zoom.
int AlienFleet::indexOfAlien(int id) const
{
    for (size_t i = 0; i < _aliens.size(); i++) {
        if (_aliens[i].id == id) {
            return (int)i;
        }
    }
    return -1;
}

// Every raider inside the sensor range is tracked, nearest first. A lock that leaves range is dropped.
void AlienFleet::updateTargeting()
{
    const Vec2 ship = shipLocal();
    const float range = kTrackScreens * _screenH;
    std::vector<std::pair<float, int>> inRange;
    for (const Alien &a : _aliens) {
        const float d = a.pos.distance(ship);
        if (d <= range) {
            inRange.push_back({d, a.id});
        }
    }
    std::sort(inRange.begin(), inRange.end());
    _tracked.clear();
    for (const auto &p : inRange) {
        _tracked.push_back(p.second);
    }
    if (_lockId != 0 && std::find(_tracked.begin(), _tracked.end(), _lockId) == _tracked.end()) {
        _lockId = 0;
    }
}

// The tracked raider closest to dead ahead of the ship, found by the angle between the nose and the bearing to it.
int AlienFleet::frontmostTracked() const
{
    const Vec2 ship = shipLocal();
    const Vec2 nose = static_cast<const Ship *>(_ship)->noseDirection();
    int best = -1;
    float bestCos = -2.0f;
    for (int id : _tracked) {
        const int idx = indexOfAlien(id);
        if (idx < 0) {
            continue;
        }
        const float c = (_aliens[idx].pos - ship).getNormalized().dot(nose);
        if (c > bestCos) {
            bestCos = c;
            best = id;
        }
    }
    return best;
}

// Locking stamps the raider with the game time, so cycling can pick the one locked longest ago.
void AlienFleet::setLock(int id)
{
    _lockId = id;
    const int idx = indexOfAlien(id);
    if (idx >= 0) {
        _aliens[idx].lastLocked = _clock;
        // Lock-on beep, pitched higher for the mothership.
        AudioEngine::play2d(_aliens[idx].mothership ? "sfx/generated/lock_beep_high.ogg" : "sfx/generated/lock_beep.ogg", false, 0.4f);
    }
}

// Moves to the tracked raider that was locked longest ago. Never-locked raiders go first, nearest first among ties.
void AlienFleet::cycleRaiderLock()
{
    int best = -1;
    float oldest = 1.0e18f;
    for (int id : _tracked) {
        const int idx = indexOfAlien(id);
        if (idx < 0) {
            continue;
        }
        if (_aliens[idx].lastLocked < oldest) {
            oldest = _aliens[idx].lastLocked;
            best = id;
        }
    }
    if (best < 0) {
        _lockId = 0;
    } else {
        setLock(best);
    }
}

void AlienFleet::onKey(EventKeyboard::KeyCode key)
{
    if (_doomStarted || _gameOver) {
        return;
    }
    if (key == EventKeyboard::KeyCode::KEY_TAB) {
        if (_tracked.empty()) {
            _lockId = 0;
            return;
        }
        // First press locks the raider nearest dead ahead. Presses while locked cycle through the rest.
        if (_lockId != 0 && indexOfAlien(_lockId) >= 0) {
            cycleRaiderLock();
        } else {
            const int front = frontmostTracked();
            if (front < 0) {
                _lockId = 0;
            } else {
                setLock(front);
            }
        }
    } else if (key == EventKeyboard::KeyCode::KEY_R) {
        fireMissile();
    } else if (key == EventKeyboard::KeyCode::KEY_W) {
        triggerEmp();
    } else if (key == EventKeyboard::KeyCode::KEY_Q) {
        onQ();
    } else if (key == EventKeyboard::KeyCode::KEY_E) {
        onE();
    } else if (key == EventKeyboard::KeyCode::KEY_F) {
        onF();
    }
}

// The missile leaves the nose at muzzle speed on top of the ship's own velocity. Its target is fixed at launch.
void AlienFleet::fireMissile()
{
    // An empty magazine can't fire until the reload finishes.
    if (_shipDead) {
        return;
    }
    if (_missileAmmo <= 0 || _missileReload > 0.0f) {
        _ab[3].denied = kAbDenied;
        AudioEngine::play2d("sfx/generated/ability_denied.ogg", false, 0.4f);
        return;
    }
    _missileAmmo--;
    if (_missileAmmo == 0) {
        _missileReload = kMissileReload;
    }
    const Ship *s = static_cast<const Ship *>(_ship);
    const Vec2 nose = s->noseDirection();
    Missile m;
    m.pos = shipLocal() + nose * 12.0f;
    m.vel = s->relativeVel() + nose * kMissileLaunchSpeed;
    // With a lock the missile keeps that raider for life. Without one it heat-seeks the nearest raider.
    m.seeker = (_lockId == 0 || indexOfAlien(_lockId) < 0);
    m.targetId = m.seeker ? 0 : _lockId;
    m.flown = 0.0f;
    m.age = 0.0f;
    _missiles.push_back(m);
    const int sid = AudioEngine::play2d("sfx/freesound/missile_launch_woosh.mp3", false, 0.8f);
    if (sid >= 0) {
        AudioEngine::setCurrentTime(sid, kLaunchSkipSeconds);
    }
}

// One lethal hit at the given point. The mothership survives until its last hit. Others explode, drop and score.
bool AlienFleet::hitAlien(size_t idx, const Vec2 &at)
{
    if (idx >= _aliens.size()) {
        return false;
    }
    if (_aliens[idx].mothership) {
        explodeAt(at, 1.0f * _blastScale);
        if (++_aliens[idx].hits < kMothershipHits) {
            return false;
        }
        explodeAt(_aliens[idx].pos, 2.0f);
        registerKill(true);
        _mothershipId = 0;
        _aliens.erase(_aliens.begin() + idx);
        return true;
    }
    explodeAt(at, 1.0f * _blastScale);
    dropAt(_aliens[idx].pos);
    registerKill(false);
    _aliens.erase(_aliens.begin() + idx);
    return true;
}

void AlienFleet::explodeAt(const Vec2 &p, float size)
{
    // Every explosion makes the rumble, louder for bigger blasts.
    const float boom = volumeAt(p, std::min(1.0f, 0.5f + 0.5f * size));
    if (boom > 0.0f) {
        AudioEngine::play2d("sfx/kenney/missile_explosion.ogg", false, boom);
    }
    _blasts.push_back({p, 0.0f, 75.0f * size, true});
    std::uniform_real_distribution<float> angle(0.0f, 6.2832f);
    std::uniform_real_distribution<float> speed(60.0f, 380.0f * size + 60.0f);
    std::uniform_real_distribution<float> life(0.5f, 1.4f);
    for (int i = 0; i < 48; i++) {
        const float a = angle(_rng);
        const Vec2 v = Vec2(cosf(a), sinf(a)) * speed(_rng);
        _sparks.push_back({p, v, life(_rng)});
    }
}

void AlienFleet::updateMissiles(float delta)
{
    const float coast = kMissileCoastScreens * _screenH;
    for (size_t i = 0; i < _missiles.size();) {
        Missile &m = _missiles[i];
        m.age += delta;
        m.flown += m.vel.length() * delta;
        // The boost phase bleeds speed from the launch value down to 50 px/s, so the missile slows before its thrusters take over.
        if (m.vel.lengthSquared() > 0.0f) {
            const float target = missileSpeedAt(m.age);
            m.vel = m.vel.getNormalized() * target;
        }
        // Coasts out of the ship first, then the thrusters light and steer toward the fixed target with a lead.
        int idx = -1;
        if (m.seeker) {
            // Heat seeking: whichever raider is nearest to the missile right now.
            float best = 1e30f;
            for (size_t j = 0; j < _aliens.size(); j++) {
                const float d = _aliens[j].pos.distance(m.pos);
                if (d < best) {
                    best = d;
                    idx = (int)j;
                }
            }
        } else {
            idx = indexOfAlien(m.targetId);
        }
        // The thrusters stay off during the boost, so the missile is at cruise speed when they light.
        // The thrusters burn only until the slowdown ends; after that the missile heads straight.
        if (m.flown >= coast && m.age >= kMissileBoostTime && m.age < kMissileBoostTime + kMissileDecelTime && idx >= 0) {
            const Alien &t = _aliens[idx];
            const float d = t.pos.distance(m.pos);
            const Vec2 aim = t.pos + t.vel * std::min(d / kMissileMaxSpeed, 3.0f);
            m.vel += (aim - m.pos).getNormalized() * (kMissileThrust * delta);
        }
        // Speed is capped at the launch speed during the boost, then held at the cruise speed.
        const float cap = m.age < kMissileBoostTime ? kMissileMaxSpeed : missileSpeedAt(m.age);
        const float sp = m.vel.length();
        if (sp > cap) {
            m.vel *= cap / sp;
        }
        m.pos += m.vel * delta;

        // A missile caught in another blast's shock ring detonates too.
        bool shocked = false;
        for (const Blast &b : _blasts) {
            // Only things inside the fireball when it appears are affected, not ones that drive in later.
            if (!b.fresh) {
                continue;
            }
            const float reach = b.maxR * 0.9f;
            if (m.pos.distance(b.pos) <= reach) {
                shocked = true;
                break;
            }
        }

        // The blast grows with the kill multiplier: x0.4 size at x1, full size at x5.
        const int chainLevel = std::min(5, std::max(1, (int)_chain));
        const float blastScale = 0.4f + 0.15f * (float)(chainLevel - 1);

        // Collisions: any raider, the planet's surface, or burn-out.
        int hit = -1;
        for (size_t j = 0; j < _aliens.size(); j++) {
            const float reach = _aliens[j].mothership ? kMothershipRadius : kMissileHitRadius;
            if (_aliens[j].pos.distance(m.pos) < reach) {
                hit = (int)j;
                break;
            }
        }
        bool gone = false;
        if (hit >= 0) {
            _blastScale = blastScale;
            hitAlien((size_t)hit, m.pos);
            _blastScale = 1.0f;
            gone = true;
        } else if (shocked) {
            explodeAt(m.pos, 0.8f * blastScale);
            gone = true;
        } else if (m.age > kMissileLife) {
            // Burn-out: steam over sea, a scorch over land, nothing in space.
            explodeAt(m.pos, 0.6f * blastScale);
            impactAt(m.pos);
            gone = true;
        }
        if (gone) {
            _missiles[i] = _missiles.back();
            _missiles.pop_back();
        } else {
            ++i;
        }
    }

    // The fireball sets fire to anything it reaches: raiders and the player's ship.
    const Vec2 shipPos = shipLocal();
    for (const Blast &b : _blasts) {
        if (!b.fresh) {
            continue;
        }
        const float reach = b.maxR * 0.9f;
        for (Alien &a : _aliens) {
            if (!a.mothership && a.burn <= 0.0f && a.pos.distance(b.pos) <= reach) {
                // Scouts are fragile: a fireball destroys them at once instead of setting them alight.
                a.burn = a.kind == kScout ? 0.01f : kAlienBurnTime;
            }
        }
        if (shipPos.distance(b.pos) <= reach) {
            shipHit(b.pos);
        }
    }
    for (size_t i = 0; i < _blasts.size();) {
        _blasts[i].age += delta;
        _blasts[i].fresh = false;
        if (_blasts[i].age >= kBlastLife) {
            _blasts[i] = _blasts.back();
            _blasts.pop_back();
        } else {
            ++i;
        }
    }
    for (size_t i = 0; i < _sparks.size();) {
        Spark &s = _sparks[i];
        s.life -= delta;
        s.pos += s.vel * delta;
        s.vel *= std::max(0.0f, 1.0f - 1.2f * delta);
        if (s.life <= 0.0f) {
            _sparks[i] = _sparks.back();
            _sparks.pop_back();
        } else {
            ++i;
        }
    }
}

// Victory: the screen fills with fireworks and falling confetti, and the words Earth Saved appear over them.
void AlienFleet::startVictory()
{
    _victory = true;
    _victoryShown = true;
    AudioEngine::play2d("sfx/generated/victory_fanfare.ogg", false, 0.8f);
    _victoryT = 0.0f;
    _nextBurst = 0.0f;
    _celebFx = DrawNode::create();
    Director::getInstance()->getRunningScene()->addChild(_celebFx, 998);
    const Vec2 mid = Director::getInstance()->getVisibleOrigin() + Director::getInstance()->getVisibleSize() * 0.5f;
    // Gold title with a warm glow, and a cyan subtitle in the same mono face as the console.
    _celebTitle = Label::createWithTTF("EARTH SAVED", "fonts/ShareTechMono-Regular.ttf", 64);
    _celebTitle->setPosition(mid + Vec2(0.0f, 18.0f));
    _celebTitle->setColor(Color3B(255, 220, 120));
    _celebTitle->enableGlow(Color4B(255, 170, 40, 255));
    _celebTitle->setOpacity(0);
    _celebFx->addChild(_celebTitle, 1);
    _celebSub = Label::createWithTTF("MISSION COMPLETE", "fonts/ShareTechMono-Regular.ttf", 16);
    _celebSub->setPosition(mid + Vec2(0.0f, -32.0f));
    _celebSub->setColor(Color3B(120, 230, 255));
    _celebSub->setOpacity(0);
    _celebFx->addChild(_celebSub, 1);
}

void AlienFleet::updateVictory(float delta)
{
    _victoryT += delta;
    if (_victoryT >= 5.0f) {
        // The message and its effects clear after five seconds. Play carries on.
        _victory = false;
        _celebFx->removeFromParent();
        _celebFx = nullptr;
        _fireworks.clear();
        _confetti.clear();
        return;
    }
    const Vec2 origin = Director::getInstance()->getVisibleOrigin();
    const Size vs = Director::getInstance()->getVisibleSize();
    std::uniform_real_distribution<float> unit(0.0f, 1.0f);
    _celebFx->clear();

    // The title fades in and settles from a larger size, holds, then fades out over the last second.
    // The subtitle follows half a second later.
    const float out = std::min(1.0f, std::max(0.0f, (5.0f - _victoryT) / 1.0f));
    const float titleIn = std::min(1.0f, _victoryT / 0.6f);
    const float subIn = std::min(1.0f, std::max(0.0f, (_victoryT - 0.5f) / 0.5f));
    const float settle = std::min(1.0f, _victoryT / 0.5f);
    _celebTitle->setOpacity(static_cast<GLubyte>(255.0f * titleIn * out));
    _celebTitle->setScale(1.25f - 0.25f * settle);
    _celebSub->setOpacity(static_cast<GLubyte>(255.0f * subIn * out));

    // A firework bursts every 0.6 to 1.2 s in the upper part of the screen.
    _nextBurst -= delta;
    if (_nextBurst <= 0.0f) {
        _nextBurst = 0.6f + 0.6f * unit(_rng);
        Firework f;
        f.pos = origin + Vec2(vs.width * (0.1f + 0.8f * unit(_rng)), vs.height * (0.5f + 0.4f * unit(_rng)));
        f.age = 0.0f;
        f.life = 1.2f + 0.6f * unit(_rng);
        f.maxR = 80.0f + 80.0f * unit(_rng);
        f.col = Color4F(0.5f + 0.5f * unit(_rng), 0.5f + 0.5f * unit(_rng), 0.5f + 0.5f * unit(_rng), 1.0f);
        for (int i = 0; i < 24; i++) {
            const float a = 6.2832f * i / 24.0f;
            f.dirs.push_back(Vec2(cosf(a), sinf(a)));
        }
        _fireworks.push_back(f);
    }
    // Each burst is a ring of rays that flies outward and fades.
    for (size_t i = 0; i < _fireworks.size();) {
        Firework &f = _fireworks[i];
        f.age += delta;
        if (f.age >= f.life) {
            _fireworks[i] = _fireworks.back();
            _fireworks.pop_back();
            continue;
        }
        const float k = f.age / f.life;
        for (const Vec2 &d : f.dirs) {
            _celebFx->drawSegment(f.pos + d * (f.maxR * std::max(0.0f, k - 0.2f)), f.pos + d * (f.maxR * k), 2.0f, Color4F(f.col.r, f.col.g, f.col.b, 1.0f - k));
        }
        ++i;
    }

    // Confetti falls from the top while the message is up, swaying as it drops.
    if (_victoryT < 5.0f) {
        for (int i = 0; i < 2; i++) {
            Confetti c;
            c.pos = Vec2(origin.x + vs.width * unit(_rng), origin.y + vs.height + 10.0f);
            c.vel = Vec2(0.0f, -(120.0f + 120.0f * unit(_rng)));
            c.rot = unit(_rng) * 6.2832f;
            c.spin = (unit(_rng) - 0.5f) * 8.0f;
            c.col = Color4F(0.5f + 0.5f * unit(_rng), 0.5f + 0.5f * unit(_rng), 0.5f + 0.5f * unit(_rng), 1.0f);
            _confetti.push_back(c);
        }
    }
    const Vec2 corners[4] = {Vec2(-4.0f, -2.5f), Vec2(4.0f, -2.5f), Vec2(4.0f, 2.5f), Vec2(-4.0f, 2.5f)};
    for (size_t i = 0; i < _confetti.size();) {
        Confetti &c = _confetti[i];
        c.pos.y += c.vel.y * delta;
        c.pos.x += sinf(_victoryT * 4.0f + c.spin) * 30.0f * delta;
        c.rot += c.spin * delta;
        if (c.pos.y < origin.y - 10.0f) {
            _confetti[i] = _confetti.back();
            _confetti.pop_back();
            continue;
        }
        Vec2 pts[4];
        for (int k = 0; k < 4; k++) {
            pts[k] = c.pos + corners[k].rotateByAngle(Vec2::ZERO, c.rot);
        }
        _celebFx->drawSolidPoly(pts, 4, c.col);
        ++i;
    }
}


// Flames: six flickering tongues around a burning body. Each one flickers at its own rate and the ring slowly turns.
static void drawFlames(DrawNode *d, const Vec2 &c, float clock, float size)
{
    for (int i = 0; i < 6; i++) {
        const float a = 6.2832f * i / 6.0f + clock * 3.0f;
        const Vec2 dir(cosf(a), sinf(a));
        const float len = size * (0.6f + 0.4f * sinf(clock * 17.0f + i * 2.3f));
        d->drawSegment(c + dir * size * 0.4f, c + dir * (size * 0.4f + len), 1.5f, Color4F(1.0f, 0.5f, 0.1f, 0.85f));
    }
}

// A burning raider counts down its burn and then explodes. The player's ship burns on its own timer.
void AlienFleet::updateBurning(float delta)
{
    if (_shipBurn > 0.0f) {
        _shipBurn = std::max(0.0f, _shipBurn - delta);
        // Burned out with no shield: the ship explodes.
        if (_shipBurn <= 0.0f && _shieldDown > 0.0f) {
            shipDestroyed();
        }
    }
    for (size_t i = 0; i < _aliens.size();) {
        Alien &a = _aliens[i];
        if (a.burn > 0.0f) {
            a.burn -= delta;
            if (a.burn <= 0.0f) {
                explodeAt(a.pos, 0.5f);
                dropAt(a.pos);
                registerKill(false);
                _aliens.erase(_aliens.begin() + i);
                continue;
            }
        }
        ++i;
    }
}

// Zoom at which the nearest tracked raider reaches the screen edge, or 0 when nothing is tracked.
float AlienFleet::zoomToSee() const
{
    const Vec2 ship = shipLocal();
    float bestDist = -1.0f;
    Vec2 best;
    for (const Alien &a : _aliens) {
        if (std::find(_tracked.begin(), _tracked.end(), a.id) == _tracked.end()) {
            continue;
        }
        const Vec2 d = a.pos - ship;
        const float dist = d.length();
        if (bestDist < 0.0f || dist < bestDist) {
            bestDist = dist;
            best = d;
        }
    }
    if (bestDist < 0.0f) {
        return 0.0f;
    }
    // The ship sits at the screen centre, so a raider fits when its offset times the zoom is within half the screen.
    const Size vs = Director::getInstance()->getVisibleSize();
    const float sx = fabsf(best.x) > 0.0f ? vs.width * 0.5f / fabsf(best.x) : 1e9f;
    const float sy = fabsf(best.y) > 0.0f ? vs.height * 0.5f / fabsf(best.y) : 1e9f;
    return fminf(sx, sy);
}

// Tracking brackets on every raider in range (amber), with the locked one in red. Missiles, blasts and sparks are drawn here too.
void AlienFleet::drawEffects()
{
    drawEmp();
    drawAbilityFx();
    drawPickups();
    // Amber brackets show only on a raider a live missile is homing into, or one a lance fired now would strike.
    const Vec2 nose = static_cast<const Ship *>(_ship)->noseDirection();
    const Vec2 lanceFrom = shipLocal() + nose * 12.0f;
    auto lanceWouldHit = [&](const Alien &a) {
        const Vec2 rel = a.pos - lanceFrom;
        const float along = rel.dot(nose);
        return along > 0.0f && along <= _screenH && (rel - nose * along).length() < kLanceHitR;
    };
    auto missileHoming = [&](int id) {
        for (const Missile &m : _missiles) {
            if (m.targetId == id) {
                return true;
            }
        }
        return false;
    };
    for (int id : _tracked) {
        const int idx = indexOfAlien(id);
        if (idx < 0) {
            continue;
        }
        const Vec2 c = _aliens[idx].pos;
        const bool locked = (id == _lockId);
        if (!locked && !missileHoming(id) && !lanceWouldHit(_aliens[idx])) {
            continue;
        }
        const Color4F col = locked ? Color4F(1.0f, 0.2f, 0.2f, 1.0f) : Color4F(1.0f, 0.75f, 0.2f, 0.9f);
        const float h = 12.0f, L = 5.0f;
        const float xs[4] = {-1.0f, 1.0f, 1.0f, -1.0f};
        const float ys[4] = {-1.0f, -1.0f, 1.0f, 1.0f};
        for (int k = 0; k < 4; k++) {
            const Vec2 corner = c + Vec2(xs[k] * h, ys[k] * h);
            _fx->drawSegment(corner, corner - Vec2(xs[k] * L, 0.0f), 1.0f, col);
            _fx->drawSegment(corner, corner - Vec2(0.0f, ys[k] * L), 1.0f, col);
        }
    }

    // Burning raiders and the burning ship trail flames until their burn ends.
    for (const Alien &a : _aliens) {
        if (a.burn > 0.0f) {
            drawFlames(_fx, a.pos, _clock, 6.0f);
        }
    }
    if (_shipBurn > 0.0f) {
        drawFlames(_fx, shipLocal(), _clock, 10.0f);
    }
    // Shield bubble, shown only while the shield is up.
    if (_shieldDown <= 0.0f && !_gameOver) {
        const Vec2 c = shipLocal();
        const int seg = 48;
        for (int k = 0; k < seg; k++) {
            const float a0 = 6.2831853f * k / seg, a1 = 6.2831853f * (k + 1) / seg;
            _fx->drawSegment(Vec2(c.x + 14.0f * cosf(a0), c.y + 14.0f * sinf(a0)), Vec2(c.x + 14.0f * cosf(a1), c.y + 14.0f * sinf(a1)), 0.4f, Color4F(0.5f, 0.85f, 1.0f, 0.15f * powf(0.5f, (float)_shieldHits)));
        }
    }

    // Shield ripple: a bright arc on the side that was hit, spreading around the ring as it fades.
    if (_shieldFlash > 0.0f && !_shipDead) {
        const Vec2 c = shipLocal();
        const float k = 1.0f - _shieldFlash / kShieldFlashTime; // 0 at impact, 1 when gone
        const float centreAng = atan2f(_shieldFlashDir.y, _shieldFlashDir.x);
        const float spread = 0.5f + 1.2f * k; // half-width of the arc in radians
        const float r = 14.0f + 3.0f * k;
        const int seg = 16;
        for (int i = 0; i < seg; i++) {
            const float u0 = -1.0f + 2.0f * i / seg, u1 = -1.0f + 2.0f * (i + 1) / seg;
            // Brightest at the impact point, fading toward the ends of the arc.
            const float alpha = (1.0f - k) * (1.0f - fabsf(u0 + u1) * 0.5f) * 0.9f;
            const float a0 = centreAng + u0 * spread, a1 = centreAng + u1 * spread;
            _fx->drawSegment(c + Vec2(cosf(a0), sinf(a0)) * r, c + Vec2(cosf(a1), sinf(a1)) * r, 1.0f + (1.0f - k), Color4F(0.6f, 0.9f, 1.0f, alpha));
        }
    }

    for (const Missile &m : _missiles) {
        const Vec2 dir = m.vel.getNormalized();
        const bool lit = m.age >= kMissileBoostTime;
        const float tail = lit ? 7.0f : 3.0f;
        const Color4F flame = lit ? Color4F(1.0f, 0.6f, 0.2f, 0.9f) : Color4F(0.8f, 0.8f, 0.8f, 0.6f);
        // Once the slowdown ends the thrusters are cut, so there is no flame at all.
        if (m.age < kMissileBoostTime + kMissileDecelTime) {
            _fx->drawSegment(m.pos - dir * tail, m.pos, 1.0f, flame);
        }
        _fx->drawDot(m.pos, 2.0f, Color4F(1.0f, 1.0f, 0.9f, 1.0f));
    }

    for (const Blast &b : _blasts) {
        const float t = b.age / kBlastLife;
        // Flash: a white core that dies within a quarter of a second.
        if (b.age < 0.25f) {
            _fx->drawSolidCircle(b.pos, b.maxR * 0.5f, 0.0f, 24, Color4F(1.0f, 1.0f, 0.95f, 1.0f - b.age / 0.25f));
        }
        // Fireball: yellow-white cooling to dark red as it grows and fades.
        const float fr = b.maxR * (0.3f + 0.6f * std::min(1.0f, b.age / 0.4f));
        _fx->drawSolidCircle(b.pos, fr, 0.0f, 24, Color4F(1.0f, 0.55f - 0.4f * t, 0.1f, 0.85f * (1.0f - t)));
        // Two shock waves, the second following the first by 0.12 s, racing well past the fireball.
        for (int w = 0; w < 2; w++) {
            const float a = b.age - 0.12f * w;
            if (a <= 0.0f) {
                continue;
            }
            const float r = b.maxR * 3.0f * std::min(1.0f, a / 0.9f);
            const float alpha = std::max(0.0f, 1.0f - a / kBlastLife);
            const Color4F ring = (w == 0) ? Color4F(0.85f, 0.95f, 1.0f, alpha) : Color4F(1.0f, 0.7f, 0.4f, 0.8f * alpha);
            drawRing(_fx, b.pos, r, ring);
        }
    }

    for (const Spark &s : _sparks) {
        const float fade = std::min(1.0f, s.life);
        _fx->drawSegment(s.pos - s.vel * 0.05f, s.pos, 1.2f, Color4F(1.0f, 0.8f * fade, 0.3f * fade, fade));
    }
}

void AlienFleet::drawFleet()
{
    _fx->clear();
    const int n = 16;
    for (const Alien &a : _aliens) {
        const Vec2 c = a.pos;
        if (a.mothership) {
            // A long dark carrier with a glowing bridge, and a row of five pips that go dark with each hit.
            const int hullCount = 24;
            Vec2 hullPts[hullCount];
            for (int i = 0; i < hullCount; i++) {
                const float ang = (float)i / hullCount * 2.0f * (float)M_PI;
                hullPts[i] = c + Vec2(cosf(ang) * 22.0f, sinf(ang) * 6.0f);
            }
            _fx->drawSolidPoly(hullPts, hullCount, Color4F(0.3f, 0.32f, 0.36f, 1.0f));
            const int bridgeCount = 12;
            Vec2 bridge[bridgeCount];
            for (int i = 0; i < bridgeCount; i++) {
                const float ang = (float)i / bridgeCount * 2.0f * (float)M_PI;
                bridge[i] = c + Vec2(cosf(ang) * 6.0f, 2.0f + sinf(ang) * 3.0f);
            }
            _fx->drawSolidPoly(bridge, bridgeCount, Color4F(0.5f, 0.95f, 0.6f, 0.85f));
            for (int k = 0; k < kMothershipHits; k++) {
                const bool intact = k < kMothershipHits - a.hits;
                const Color4F pip = intact ? Color4F(0.4f, 1.0f, 0.4f, 1.0f) : Color4F(0.5f, 0.1f, 0.1f, 1.0f);
                _fx->drawDot(c + Vec2(-8.0f + 4.0f * k, -4.0f), 1.2f, pip);
            }
            continue;
        }
        if (a.kind == kScout) {
            // Scout: a slim orange arrowhead pointing along its flight path.
            const Vec2 f = a.vel.lengthSquared() > 0.0f ? a.vel.getNormalized() : Vec2(0.0f, 1.0f);
            const Vec2 s(-f.y, f.x);
            Vec2 dart[4] = {c + f * 5.0f, c - f * 3.0f + s * 3.5f, c - f * 1.5f, c - f * 3.0f - s * 3.5f};
            _fx->drawSolidPoly(dart, 4, a.combat ? Color4F(1.0f, 0.45f, 0.15f, 1.0f) : Color4F(0.8f, 0.55f, 0.35f, 1.0f));
            _fx->drawDot(c - f * 2.0f, 1.0f, Color4F(1.0f, 0.9f, 0.4f, 1.0f));
            continue;
        }
        if (a.kind == kBomber) {
            // Bomber: a wide, flat olive saucer with a row of bomb-bay lights underneath.
            Vec2 wide[n], cab[n];
            for (int i = 0; i < n; i++) {
                const float ang = (float)i / n * 2.0f * (float)M_PI;
                wide[i] = c + Vec2(cosf(ang) * 8.0f, sinf(ang) * 2.8f);
                cab[i] = c + Vec2(cosf(ang) * 3.0f, 1.4f + sinf(ang) * 1.8f);
            }
            _fx->drawSolidPoly(wide, n, Color4F(0.45f, 0.5f, 0.3f, 1.0f));
            _fx->drawSolidPoly(cab, n, Color4F(0.9f, 0.6f, 0.3f, 0.85f));
            for (int k = -2; k <= 2; k++) {
                _fx->drawDot(c + Vec2(k * 3.0f, -1.6f), 0.7f, Color4F(1.0f, 0.3f, 0.2f, 1.0f));
            }
            continue;
        }
        const Color4F hull = a.combat ? Color4F(0.75f, 0.3f, 0.3f, 1.0f) : Color4F(0.55f, 0.6f, 0.65f, 1.0f);
        Vec2 disc[n], dome[n];
        for (int i = 0; i < n; i++) {
            const float ang = (float)i / n * 2.0f * (float)M_PI;
            disc[i] = c + Vec2(cosf(ang) * 5.5f, sinf(ang) * 2.2f);
            dome[i] = c + Vec2(cosf(ang) * 2.6f, 1.0f + sinf(ang) * 1.6f);
        }
        _fx->drawSolidPoly(disc, n, hull);
        _fx->drawSolidPoly(dome, n, Color4F(0.5f, 0.95f, 0.6f, 0.85f));
        for (int k = -1; k <= 1; k++) {
            _fx->drawDot(c + Vec2(k * 3.5f, -1.2f), 0.7f, Color4F(1.0f, 0.9f, 0.3f, 1.0f));
        }
    }
    // Laser bolts are short red-orange streaks trailing behind their direction of travel.
    for (const Bolt &b : _bolts) {
        const float tail = b.fromScout ? 3.0f : 10.0f; // scout shots have a short trail
        _fx->drawSegment(b.pos - b.vel.getNormalized() * tail, b.pos, 0.8f, Color4F(1.0f, 0.3f, 0.2f, 1.0f));
    }
}

#pragma once

#include <random>
#include <vector>
#include "2d/CCNode.h"
#include "2d/CCDrawNode.h"
#include "cocos2d.h"

// Flying-saucer raiders. They hunt the player when close, and otherwise bombard random unscorched land on Earth.
// All positions are in planet-local pixels (Earth centre at 0,0), so the fleet follows Earth's motion.
class AlienFleet : public cocos2d::Node
{
public:
    static AlienFleet* create(cocos2d::Node* planet, cocos2d::Node* ship, float screenHeight);
    bool initFleet(cocos2d::Node* planet, cocos2d::Node* ship, float screenHeight);
    void update(float delta) override;
    // Keys: Tab locks and cycles, Q harpoon, W nova, E singularity, R missile, F warp vault.
    void onKey(cocos2d::EventKeyboard::KeyCode key);
    bool isGameOver() const { return _gameOver; }
    float zoomToSee() const; // zoom at which the nearest tracked raider reaches the screen edge, or 0 if none
    // Lock tab above the console and its text. Both are hidden when nothing is locked.
    void setLockDisplay(cocos2d::DrawNode* tab, cocos2d::Label* label) { _lockTab = tab; _lockLabel = label; }
    // Shield status label above the console's right end.
    void setShieldLabel(cocos2d::Label* label) { _shieldLabel = label; }
    void setAbilityBar(cocos2d::DrawNode* node, cocos2d::Label* const labels[5]) { _abBar = node; for (int i = 0; i < 5; i++) { _abLabels[i] = labels[i]; } }
    void setMissileIcons(cocos2d::DrawNode* node) { _missileIcons = node; }
    void setScoreLabels(cocos2d::Label* score, cocos2d::Label* callout) { _scoreLabel = score; _calloutLabel = callout; }

private:
    struct Alien {
        cocos2d::Vec2 pos;
        cocos2d::Vec2 vel;
        float fireTimer;
        float phase;
        bool combat;
        float orbitRadius = 0.0f; // patrol distance from Earth's centre in px; 0 means not yet set
        int id = 0;               // unique per raider, so missiles can keep a fixed lock
        float burn = 0.0f;        // seconds left on fire; 0 when not burning
        float lastLocked = -1.0e9f; // game time of the last lock, so R can cycle the longest-ago target first
        bool mothership = false;    // the carrier: it launches raiders and takes several missile hits
        int hits = 0;               // missile hits the mothership has taken
        int kind = 0;               // 0 standard raider, 1 scout, 2 bomber
        float stun = 0.0f;          // seconds left stunned by the EMP; 0 when active
        bool grazed = false;        // a near miss has already been scored for this raider
    };
    struct Bolt {
        cocos2d::Vec2 pos;
        cocos2d::Vec2 vel;
        cocos2d::Vec2 target;   // chosen land point for land-aimed bolts
        float travelled;        // pixels flown so far
        bool aimedAtShip;
        bool intercept;         // point-defence bolt: destroys the first missile it reaches
        bool grazed = false;    // a near miss has already been scored for this bolt
        bool fromScout = false; // fired by a scout, drawn with a shorter trail
    };
    struct Puff {
        cocos2d::Vec2 pos;
        float life;
    };
    struct Chunk {
        cocos2d::Vec2 pos;
        cocos2d::Vec2 vel;
        float rot;
        float spin;
        std::vector<cocos2d::Vec2> shape; // jagged outline in local px
    };
    struct Fireball {
        cocos2d::Vec2 pos;
        float age;   // seconds since it started; negative while waiting
        float life;
        float maxR;
    };

    struct Missile {
        cocos2d::Vec2 pos;
        cocos2d::Vec2 vel;
        int targetId;   // the raider locked when the missile was fired; it never changes
        float flown;    // distance covered so far, px
        float age;      // seconds since launch
        bool seeker;    // true when fired without a lock: it heat-seeks the nearest raider
    };
    struct Spark {
        cocos2d::Vec2 pos;
        cocos2d::Vec2 vel;
        float life;
    };
    struct Blast {
        cocos2d::Vec2 pos;
        float age;
        float maxR;
        bool fresh; // true only on the frame it appears; only things present then are affected
    };
    struct Confetti {
        cocos2d::Vec2 pos;
        cocos2d::Vec2 vel;
        float rot;
        float spin;
        cocos2d::Color4F col;
    };
    struct Firework {
        cocos2d::Vec2 pos;
        float age;
        float life;
        float maxR;
        cocos2d::Color4F col;
        std::vector<cocos2d::Vec2> dirs;
    };

    struct Lance {
        cocos2d::Vec2 pos, prev, vel;
        float flown = 0.0f;
        bool live = false;
        std::vector<cocos2d::Vec2> trail; // recent positions, for the fading streak
    };
    Lance _lance;
    int _markId = 0;          // the marked raider id; 0 when none
    float _markLeft = 0.0f;   // seconds left on the mark
    struct Arc { cocos2d::Vec2 a, b; float start, life; bool main; };
    std::vector<Arc> _arcs;
    struct Ring { cocos2d::Vec2 pos; float r0, r1, born, life; cocos2d::Color4F col; };
    std::vector<Ring> _rings;
    void onQ();
    void onF();   // Warp Vault
    void updateDash(float delta);
    // Singularity (E): a thrown seed opens a black hole that drags raiders and bolts in, then collapses in a flare.
    struct HoleBit { float r, a, w, in, life; cocos2d::Color4F col; }; // debris spiralling in, polar about the hole
    struct Hole {
        bool live = false;
        bool opened = false;      // the seed has arrived and the horizon is open
        bool collapsing = false;  // the final collapse has started
        cocos2d::Vec2 from, pos;  // planet-local throw start and hole centre
        float age = 0.0f;         // seconds since the throw
        int eaten = 0;            // raiders swallowed by this hole
        std::vector<HoleBit> bits;
    };
    Hole _hole;
    float _holeFlashAt = -100.0f;   // game time of the last collapse flare
    cocos2d::Vec2 _holeFlashPos;    // where it went off, planet-local
    void onE();
    void updateBlackHole(float delta);
    void consumeAlien(size_t idx);
    void collapseHole();
    void drawBlackHole();
    float holeSize() const;   // horizon scale, 0 to 1, from growth and collapse
    bool _dashWas = false;
    float _phaseLeft = 0.0f;   // bolt immunity, seconds
    float _ghostTimer = 0.0f;
    float _streakLeft = 0.0f;
    std::vector<cocos2d::Vec2> _dashPath; // ship positions during the dash, planet-local
    struct Ghost { cocos2d::Vec2 pos, dir; float born; };
    std::vector<Ghost> _ghosts;
    void overload();
    void updateLance(float delta);
    void updateMark(float delta);
    void drawAbilityFx();

    cocos2d::Vec2 shipLocal() const;
    void shipHit(const cocos2d::Vec2& from);
    float volumeAt(const cocos2d::Vec2& p, float base) const;
    void drawNightSide();
    void drawArrows();
    void updateLockLabel();
    void shipDestroyed();
    int indexOfAlien(int id) const;
    void updateTargeting();
    void fireMissile();
    void updateMissiles(float delta);
    void explodeAt(const cocos2d::Vec2& p, float size);
    void drawEffects();
    void updateBurning(float delta);
    bool pickLandTarget(const cocos2d::Vec2& from, cocos2d::Vec2& out, float maxDist);
    void fireAt(const cocos2d::Vec2& from, const cocos2d::Vec2& to, bool aimedAtShip);
    void addScorch(const cocos2d::Vec2& p);
    void impactAt(const cocos2d::Vec2& p);
    bool hitAlien(size_t idx, const cocos2d::Vec2& at); // one lethal hit; returns true when the raider was erased
    void updateAlien(Alien& a, float delta, const cocos2d::Vec2& ship);
    void drawFleet();
    void markCountryAt(const cocos2d::Vec2& p);
    void startDoom();
    void updateDoom(float delta);
    void setLock(int id);
    void cycleRaiderLock();
    int frontmostTracked() const;
    void startVictory();
    void updateVictory(float delta);

    cocos2d::Node* _planet = nullptr;
    cocos2d::Node* _ship = nullptr;
    cocos2d::DrawNode* _fx = nullptr;
    cocos2d::DrawNode* _scorch = nullptr;
    float _screenH = 800.0f;
    std::vector<Alien> _aliens;
    std::vector<Bolt> _bolts;
    std::vector<cocos2d::Vec2> _scorches;
    std::vector<Puff> _steam;
    std::vector<int> _countryKeys;   // one colour key per country
    std::vector<int> _landCountry;   // country index for each land triangle
    std::vector<bool> _countryHit;   // true once a country has a scorch
    size_t _countriesHit = 0;
    bool _doomStarted = false;
    bool _doomBroke = false;
    bool _gameOver = false;
    float _doomT = 0.0f;
    cocos2d::DrawNode* _doomFx = nullptr;
    std::vector<Missile> _missiles;
    std::vector<Spark> _sparks;
    std::vector<Blast> _blasts;
    std::vector<int> _tracked;   // ids of raiders in sensor range, nearest first
    int _lockId = 0;             // raider currently locked, 0 for none
    int _nextId = 1;
    bool _mothershipAttacked = false; // set by the first missile hit on the mothership
    int _mothershipId = 0;       // id of the living mothership, 0 once it is destroyed
    float _shipBurn = 0.0f;      // seconds the player's ship stays on fire
    int _shieldHits = 0;         // hits taken since the shield last came up
    float _shieldDown = 0.0f;    // seconds until the shield returns, 0 while it is up
    bool _shipDead = false;      // the ship has exploded and the game is ending
    float _deathT = 0.0f;        // seconds since the ship exploded
    float _clock = 0.0f;         // game time in seconds, used to order locks
    bool _victory = false;       // the celebration is on screen
    bool _victoryShown = false;  // the celebration has played once, so it never repeats
    float _victoryT = 0.0f;      // seconds since victory
    float _nextBurst = 0.0f;     // seconds until the next firework
    cocos2d::DrawNode* _celebFx = nullptr;
    cocos2d::Label* _celebTitle = nullptr; // "Earth Saved" title
    cocos2d::Label* _celebSub = nullptr;   // subtitle under the title
    std::vector<Confetti> _confetti;
    std::vector<Firework> _fireworks;
    cocos2d::DrawNode* _night = nullptr;   // Earth's night-side shading
    float _nightAngle = 1.0e9f;            // Sun bearing the shading was last drawn for
    cocos2d::DrawNode* _hudFx = nullptr;   // off-screen arrows, drawn unscaled over the world
    cocos2d::Label* _lockLabel = nullptr;  // lock tab text
    cocos2d::DrawNode* _lockTab = nullptr; // lock tab shape, redrawn each frame
    cocos2d::Label* _shieldLabel = nullptr; // shield status text on the console
    void updateShieldLabel();
    // Kill chains: consecutive kills within 4 s raise a score multiplier of up to x5.
    int _chain = 0;                    // kills in the current chain
    float _lastKillAt = -100.0f;       // game time of the last kill
    long _score = 0;
    const char *_callout = "";         // text of the latest kill callout
    float _calloutAt = -100.0f;        // game time the callout appeared
    cocos2d::Label *_scoreLabel = nullptr;
    cocos2d::Label *_calloutLabel = nullptr;
    void registerKill(bool mothership);
    void checkNearMisses(const cocos2d::Vec2 &ship);
    void awardNearMiss();
    bool mothershipRaging() const;     // true once the mothership has three or fewer hits left
    bool _rageShown = false;           // the RAGE callout has played for this mothership
    // EMP pulse (Q): stuns raiders near the ship and wipes out enemy bolts, then recharges.
    int _missileAmmo = 5;             // missiles left in the magazine
    float _missileReload = 0.0f;      // seconds until the magazine is full again; 0 when not reloading
    cocos2d::DrawNode *_missileIcons = nullptr;
    // Power-up drops: a standard raider may leave one behind, collected by flying into it.
    struct Pickup {
        cocos2d::Vec2 pos;  // planet-local
        int kind;           // 0 missiles, 1 shield repair, 2 EMP reset
        float life;         // seconds left before it vanishes
    };
    std::vector<Pickup> _pickups;
    void dropAt(const cocos2d::Vec2 &p);
    void updatePickups(float delta);
    void drawPickups();
    struct Ability {
        float cd = 0.0f;     // seconds until ready; 0 when ready
        float cdMax = 1.0f;  // the cooldown last started, for the sweep
        float flash = 0.0f;  // seconds left on the ready flash
        float denied = 0.0f; // seconds left on the denied shake
    };
    Ability _ab[5];          // 0 = Q, 1 = W (EMP), 2 = E (singularity), 3 = R (missiles), 4 = F (warp vault)
    float _empAt = -100.0f;            // game time of the last pulse
    cocos2d::Vec2 _empOrigin;          // where the last pulse went off, planet-local
    cocos2d::DrawNode *_abBar = nullptr;
    cocos2d::Label *_abLabels[5] = {nullptr, nullptr, nullptr, nullptr, nullptr};
    void triggerEmp();
    bool abilityReady(int i);
    void startCooldown(int i, float s);
    void reduceCooldowns(float s);
    void tickAbilities(float delta);
    void updateAbilityBar();
    void updateMissileLabel();
    void drawEmp();
    void updateScoreHud();
    int _lockShownId = 0;                  // target the tab is showing, to detect a fresh lock
    float _lockSince = 0.0f;               // game time when the tab's current lock was made
    float _shieldFlash = 0.0f;             // seconds left on the shield ripple
    cocos2d::Vec2 _shieldFlashDir;         // direction from the ship to the last hit
    struct Drain { int id; float t0; float dur; }; // energy draining from a raider whose mark ran out unused
    std::vector<Drain> _drains;
    void repairOneStep();
    bool pointDefend(const Alien &a);
    float _blastScale = 1.0f;              // size scale for the blast a missile hit makes, set from the kill multiplier
    bool _alarmArmed = true;               // the mothership alarm can sound again
    std::vector<Chunk> _chunks;
    std::vector<Fireball> _fireballs;
    float _spawnTimer = 5.0f;              // seconds until the next raider appears
    cocos2d::Vec2 _spawnBase;              // planet-local start point where raiders appear
    std::vector<cocos2d::Vec2> _land; // three vertices per land triangle, in planet-local pixels
    std::mt19937 _rng;
};

#pragma once
#include "cocos2d.h"
#include <vector>

class Ship :
	public cocos2d::Sprite
{
private:
	cocos2d::Label *lblCoords;
	cocos2d::Node *starLayers[3];
	cocos2d::Node *planet;
	cocos2d::Label *lblX = nullptr, *lblY = nullptr, *lblSpeed = nullptr;
	cocos2d::Texture2D *texShip = nullptr, *texShipFwd = nullptr;
	bool thrustShown = false;
	float boostTime = 0.0f;
	// Shock rings are stored in world coordinates when they are created and drawn on the planet.
	float shockX[6] = {};
	float shockY[6] = {};
	float shockBorn[6] = {-100.0f, -100.0f, -100.0f, -100.0f, -100.0f, -100.0f};
	int shockSpawned = 0;
	int shockNext = 0;
	float shockClock = 0.0f;
	cocos2d::DrawNode *shockFx = nullptr;
	// Engine exhaust: puffs left behind the nose while thrusting, in world coordinates.
	struct TrailPoint { float x, y, born; };
	std::vector<TrailPoint> trail;
	float trailEmitIn = 0.0f;
	cocos2d::DrawNode *trailFx = nullptr;
	cocos2d::DrawNode *sunFx = nullptr;
	// Earth's position and velocity in simulation coordinates. Earth orbits the fixed Sun.
	float earthX = 0.0f;
	float earthY = -1000.0f;
	float earthVX = 0.0f;
	float earthVY = 4.4413f;
	bool rotatingLeft;
	bool rotatingRight;
	bool propellingForward;
	bool retroBraking = false;
	bool retroFiring = false;
	cocos2d::DrawNode *retroFlame = nullptr;
	cocos2d::DrawNode *launchFx = nullptr; // launch jet, drawn over the hull
	// Seconds since the last spacebar launch, or negative when no launch jet is firing.
	float launchClock = -1.0f;
	// Double-tap strafe: game time of each side key's last press, whether each is held, and the steam timer.
	float tapTime = 0.0f;
	float lastPressTime[2] = {-10.0f, -10.0f};
	bool leftHeld = false, rightHeld = false;
	bool strafeHold[2] = {false, false}; // set by a double-tap strafe while the key stays down; blocks turning
	float strafeClock = 0.0f;
	int strafeSide = 0; // -1 left, +1 right
	bool disabled = false; // set when the ship is destroyed; it no longer moves
	float speed;
	float velX;
	float velY;
	float worldX;
	float worldY;
	float dashLeft = 0.0f;       // seconds of Warp Vault dash left
	cocos2d::Vec2 dashDir;       // unit nose direction at the press
public:
	static const int STAR_TILE_SIZE = 1024;
	static const int PLANET_RADIUS = 950;
	static const int PLANET_CENTER_X = 0;
	static const int PLANET_CENTER_Y = -1000;
	Ship(cocos2d::Label *lblCoords, cocos2d::Node *farStars, cocos2d::Node *midStars, cocos2d::Node *nearStars, cocos2d::Node *planet);
	void setReadouts(cocos2d::Label *x, cocos2d::Label *y, cocos2d::Label *s) { lblX = x; lblY = y; lblSpeed = s; }
	// The Sun's position in world-node coordinates. Before it is drawn, a point far to the left stands in for it.
	cocos2d::Vec2 sunPosition() const { return sunFx ? sunFx->getPosition() : cocos2d::Vec2(-1.0e9f, 0.0f); }
	~Ship();
	void onKeyPressed(cocos2d::EventKeyboard::KeyCode keyCode, cocos2d::Event * event);
	void onKeyReleased(cocos2d::EventKeyboard::KeyCode keyCode, cocos2d::Event * event);
	void stepForward(float delta);
	void brakeRetro(float delta);
	void updateRetroFlame();
	void updateTrail(float delta);
	void strafe(int side);
	void disable() { disabled = true; }
	void startDash() { dashDir = noseDirection(); dashLeft = 0.12f; }
	bool dashing() const { return dashLeft > 0.0f; }
	bool launchSoundPending = false; // set by a spacebar launch; the fleet plays the sound and clears it
	void update(float delta) override;
	// Ship state for the fleet, relative to Earth's centre: position (px), velocity (px/s), and the unit nose direction.
	cocos2d::Vec2 relativePos() const { return cocos2d::Vec2(worldX - earthX, worldY - earthY); }
	cocos2d::Vec2 relativeVel() const { return cocos2d::Vec2(velX - earthVX, velY - earthVY); }
	cocos2d::Vec2 noseDirection() const { const float r = getRotation() * (float)M_PI / 180.0f; return cocos2d::Vec2(sinf(r), cosf(r)); }
};

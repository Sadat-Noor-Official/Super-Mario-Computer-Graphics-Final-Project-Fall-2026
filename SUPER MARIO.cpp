/*
    RUN AND JUMP  |  Computer Graphics project, C++ and FreeGLUT

    Hold Left or Right to run. Press Space for a fixed-height single jump.
    You can steer in the air. Press R to return to the starting point.

    Collect spinning coins and hit mystery boxes from below. Each box gives
    +2 points. Play without a score target. Walk to the right edge for
    a different evening challenge. Once there, you cannot return to daytime
    without restarting with R. Touch the finish flag at the far right to pass.
    Clouds drift across the sky. Both suns rotate about their fixed centres;
    the evening sun stays low on the horizon.

    Reading order for the animation
    1. main() at the bottom connects the functions to FreeGLUT.
    2. Parts 1 to 3 store the position, read the keys and calculate motion.
    3. Parts 4 and 5 draw the character in its current pose.
    4. Part 6 draws the original scenery. Part 7 puts everything on screen.

    The level uses the original 1600 by 800 coordinates. X increases to
    the right and Y increases upward. One tick means one call to update().
*/

#include <GL/freeglut.h> // OpenGL drawing, GLU projection and FreeGLUT events
#include <cmath>      // sin() for running, sin() and cos() for the sun
#include <cstdlib>    // std::abs() for coin collision
#include <cstdio>     // snprintf() for the score text

// ===================== 1. Position and level data =====================

const int WIDTH = 1600;
const int HEIGHT = 800;
const int GROUND = 80;          // Y of the line between soil and grass
const int PLAYER_HEIGHT = 148; // Highest point of the hood, above the feet
const int HEAD_REACH = 24;      // Half-width used for underside hit detection
const int FOOT_REACH = 18;      // Half-width used for landing checks
const int RUN_SPEED = 8;        // Horizontal units per tick
const int JUMP_SPEED = 20;      // Fixed jump: maximum rise is 190 units
const int GRAVITY = 1;          // Downward change in speed each tick
const int TICK_MS = 16;         // Ask FreeGLUT for an update about every 16 ms

// The position is the midpoint between the soles of the two boots.
int playerX = 370;
int playerY = GROUND;
int speedY = 0;                 // Positive means rising, negative means falling
int facing = 1;                 // 1 faces right and -1 faces left
bool onSurface = true;          // True on the ground, a platform or a block
bool leftHeld = false;
bool rightHeld = false;
bool jumpHeld = false;          // Require a fresh Space press for every jump
bool running = false;
float stepAngle = 0;            // Angle in radians for the repeating run cycle

// Each row describes one wooden platform in the original picture.
// The player lands on the top. The narrow post is only decoration.
struct Platform
{
    int left, right, top;
    int postLeft, postRight;
};

const Platform dayPlatforms[] =
{
    // left, right, top, postLeft, postRight
    { 105,  195, 355,  142,  157},
    { 340,  420, 400,  372,  387},
    { 635,  715, 535,  667,  682},
    { 890,  980, 395,  927,  942},
    {1220, 1300, 550, 1252, 1267}
};

// A new staircase-like layout for the evening scene, using the same physics.
const Platform eveningPlatforms[] =
{
    { 165,  260, 330,  205,  220},
    { 400,  480, 455,  433,  448},
    { 650,  735, 325,  685,  700},
    { 800,  885, 480,  835,  850},
    {1010, 1095, 625, 1045, 1060}
};

// Both kinds of square block have the same size and landing rule.
struct Block
{
    int left, bottom;
    bool isBrick;               // false draws a yellow exclamation block
    bool used;                  // Mystery reward can be earned only once
    int bonusTicks;             // Remaining frames of the crystal effect
};

const int BLOCK_SIZE = 60;
Block dayBlocks[] =
{
    { 290, 165, true,  false, 0},         // First step from the ground
    { 780, 170, true,  false, 0},         // Second step from the ground
    { 200, 570, false, false, 0},         // Optional bonus to the right of left platform
    {1120, 350, true,  false, 0},         // Step towards upper-right platform
    {1045, 605, false, false, 0}          // Optional bonus left of right stepping brick
};

Block eveningBlocks[] =
{
    {  75, 155, true,  false, 0},         // First step in evening
    { 300, 220, true,  false, 0},         // Bridge to left high platform
    { 540, 140, true,  false, 0},         // Low central stepping brick
    { 275, 540, false, false, 0},         // Optional bonus right of first platform
    { 730, 665, false, false, 0}          // Optional bonus left of middle platform
};

// ---- Coins and score ----
struct Coin
{
    int x, y;                   // Centre of the coin
    bool taken;
};

const int COIN_RADIUS = 15;

// Coins at several elevations reward multi-stage platform jumps.
Coin dayCoins[] =
{
    { 150, 425, false}, { 320, 305, false}, { 940, 515, false},
    {1165, 550, false},
    {  90, 640, false}, { 280, 695, false}, { 480, 690, false},
    { 665, 715, false}, { 755, 760, false}, { 970, 690, false},
    {1100, 710, false}, {1290, 750, false}
};

Coin eveningCoins[] =
{
    {  90, 340, false}, {145, 270, false}, {215, 405, false},
    { 350, 540, false}, {445, 585, false}, {560, 300, false},
    { 690, 430, false}, {835, 570, false}, {760, 749, false},
    {1030, 720, false}
};

const int BOX_BONUS = 2;
const int BONUS_TICKS = 60;     // Approximately one second at 60 FPS
const int CLOUD_WIDTH = 177;

struct Cloud
{
    float x, y, speed;
};

Cloud clouds[] =
{
    {332, 565, 0.40f},
    {682, 515, 0.26f},
    {932, 645, 0.52f}
};
float sunAngle = 0.0f;          // Degrees; used by glRotatef()
// Sunset is fixed low, partly hidden behind the right foreground hill.
const float EVENING_SUN_X = 1408.0f;
const float EVENING_SUN_Y = 345.0f;

int score = 0;
bool levelPassed = false;

// The goal is a distinct finish pennant on the ground at the end of evening.
const int FLAG_X = 1532;
const int FLAG_TOP = 315;
const int FLAG_LEFT = FLAG_X - 74;
const int FLAG_BOTTOM = FLAG_TOP - 64;

float coinAngle = 0;            // Drives the spinning effect

// Array views let the original range-based drawing and collision loops
// use differently sized levels, while each scene retains its own rewards.
template <typename T>
struct LevelItems
{
    T* items;
    int count;
    T* begin() const { return items; }
    T* end() const { return items + count; }
};

template <typename T, int N>
LevelItems<T> makeItems(T (&items)[N])
{
    return LevelItems<T>{items, N};
}

struct SceneData
{
    LevelItems<const Platform> platforms;
    LevelItems<Block> blocks;
    LevelItems<Coin> coins;
};

SceneData scenes[] =
{
    {makeItems(dayPlatforms), makeItems(dayBlocks), makeItems(dayCoins)},
    {makeItems(eveningPlatforms), makeItems(eveningBlocks), makeItems(eveningCoins)}
};

const int SCENE_COUNT = sizeof(scenes) / sizeof(scenes[0]);
int currentScene = 0;            // 0 = daytime, 1 = evening
LevelItems<const Platform> platforms = scenes[0].platforms;
LevelItems<Block> blocks = scenes[0].blocks;
LevelItems<Coin> coins = scenes[0].coins;

void selectScene(int next)
{
    currentScene = next;
    platforms = scenes[next].platforms;
    blocks = scenes[next].blocks;
    coins = scenes[next].coins;
}

void restoreItems(SceneData& scene)
{
    for (Coin& c : scene.coins) c.taken = false;
    for (Block& b : scene.blocks)
    {
        b.used = false;
        b.bonusTicks = 0;
    }
}

void changeScene(int next)
{
    // Day to evening is a one-way transition. Only R restarts in daytime.
    if (currentScene != 0 || next != 1) return;
    for (Block& b : blocks) b.bonusTicks = 0;
    selectScene(next);

    playerX = 64;
    playerY = GROUND;
    speedY = 0;
    onSurface = true;
    facing = 1;
    running = false;
    stepAngle = 0;
}

// ======================== 2. Keyboard input ==========================

// FreeGLUT sends arrow keys separately from ordinary characters.
// A key press starts movement and a key release stops it.
void arrowDown(int key, int, int)
{
    if (key == GLUT_KEY_LEFT)  leftHeld = true;
    if (key == GLUT_KEY_RIGHT) rightHeld = true;
}

void arrowUp(int key, int, int)
{
    if (key == GLUT_KEY_LEFT)  leftHeld = false;
    if (key == GLUT_KEY_RIGHT) rightHeld = false;
}

// The last two parameters of each key callback are unused mouse coordinates.
void keyDown(unsigned char key, int, int)
{
    // Jump only when the feet are supported. This prevents a second jump in air.
    if (key == ' ' && !jumpHeld)
    {
        jumpHeld = true;
        if (onSurface && !levelPassed)
        {
            speedY = JUMP_SPEED;
            onSurface = false;
        }
    }

    // Reset the player and the animation for another demonstration.
    if (key == 'r' || key == 'R')
    {
        playerX = 370;
        playerY = GROUND;
        speedY = 0;
        facing = 1;
        onSurface = true;
        leftHeld = rightHeld = jumpHeld = running = false;
        stepAngle = 0;

        // Restart in daytime and restore both layouts.
        for (SceneData& scene : scenes) restoreItems(scene);
        selectScene(0);
        sunAngle = 0.0f;
        score = 0;
        levelPassed = false;
    }
}

// Releasing Space only re-arms the input, not the vertical speed.
void keyUp(unsigned char key, int, int)
{
    if (key == ' ')
        jumpHeld = false;
}

// ==================== 3. Movement and landing =======================

// One-way landing rule. A player can jump up through a platform.
// On the way down, the feet must overlap it and cross its top edge.
void checkLanding(int oldY, int left, int right, int top)
{
    bool overTop = playerX + FOOT_REACH > left && playerX - FOOT_REACH < right;
    bool crossedTop = oldY >= top && playerY <= top;

    if (speedY <= 0 && overTop && crossedTop)
    {
        playerY = top;          // Put both feet exactly on the surface
        speedY = 0;             // Stop falling
        onSurface = true;
    }
}

// Detect the head crossing a mystery box's underside while rising.
void checkMysteryHit(int oldY)
{
    if (speedY <= 0) return;

    Block* hit = nullptr;
    for (Block& b : blocks)
    {
        if (b.isBrick || b.used) continue; // Collected boxes no longer block jumps
        bool overlaps = playerX + HEAD_REACH > b.left &&
                        playerX - HEAD_REACH < b.left + BLOCK_SIZE;
        bool crosses = oldY + PLAYER_HEIGHT <= b.bottom &&
                       playerY + PLAYER_HEIGHT >= b.bottom;

        // If two candidates overlap, use the first (lowest) surface hit.
        if (overlaps && crosses && (!hit || b.bottom < hit->bottom))
            hit = &b;
    }
    if (!hit) return;

    // The box stops the upward jump without teleporting the player above it.
    playerY = hit->bottom - PLAYER_HEIGHT;
    speedY = 0;
    if (!hit->used)
    {
        hit->used = true;
        hit->bonusTicks = BONUS_TICKS;
        score += BOX_BONUS;
    }
}

// Animate background and rewards independently of the player's state.
void updateScenery()
{
    // Rotate the sun in both scenes without changing its centre position.
    sunAngle = std::fmod(sunAngle + 0.45f, 360.0f);

    for (Cloud& c : clouds)
    {
        c.x += c.speed;
        // Re-enter from the left only after the cloud leaves the right edge.
        if (c.x >= WIDTH)
            c.x -= WIDTH + CLOUD_WIDTH;
    }

    for (Block& b : blocks)
        if (b.bonusTicks > 0) --b.bonusTicks;
}

// Check contact with the real flagpole or cloth, not an arbitrary score.
void checkFinishFlag()
{
    if (currentScene != 1 || levelPassed) return;

    bool touchesPole = playerX + 27 >= FLAG_X - 5 &&
                       playerX - 27 <= FLAG_X + 5 &&
                       playerY <= FLAG_TOP + 5 &&
                       playerY + PLAYER_HEIGHT >= GROUND;

    bool touchesCloth = playerX + 27 >= FLAG_LEFT &&
                        playerX - 27 <= FLAG_X &&
                        playerY <= FLAG_TOP &&
                        playerY + PLAYER_HEIGHT >= FLAG_BOTTOM;

    if (touchesPole || touchesCloth)
    {
        levelPassed = true;
        running = false;
        speedY = 0;
        leftHeld = rightHeld = false;
    }
}

// The timer calls this function once per tick. Drawing happens in display().
void update(int)
{
    // No score target; only touching the flag completes the run.
    coinAngle = std::fmod(coinAngle + 0.10f, 6.2831853f);
    updateScenery();
    if (levelPassed)
    {
        glutPostRedisplay();
        glutTimerFunc(TICK_MS, update, 0);
        return;
    }

    // A. Move horizontally. Holding both directions cancels the movement.
    int oldX = playerX;
    if (leftHeld)  playerX -= RUN_SPEED;
    if (rightHeld) playerX += RUN_SPEED;

    // Crossing the right edge of daytime enters evening (one-way).
    if (currentScene == 0 && playerX >= WIDTH - 64 && rightHeld && !leftHeld)
    {
        changeScene(1);
        glutPostRedisplay();
        glutTimerFunc(TICK_MS, update, 0);
        return;
    }
    // Leave room at the outer edges for the hands during a jump.
    if (playerX < 64)         playerX = 64;
    if (playerX > WIDTH - 64) playerX = WIDTH - 64;

    if (playerX > oldX) facing = 1;
    if (playerX < oldX) facing = -1;

    // B. Gravity reduces speed first. Then speed changes the height.
    // The first tick of a jump from the ground gives 80 + 19 = 99.
    int oldY = playerY;
    speedY -= GRAVITY;
    playerY += speedY;

    // Mystery boxes respond only to upward head impact from underneath.
    checkMysteryHit(oldY);

    // Stop at the upper edge.
    if (playerY > HEIGHT - PLAYER_HEIGHT)
    {
        playerY = HEIGHT - PLAYER_HEIGHT;
        speedY = 0;
    }

    // C. Test support again every tick so walking off an edge starts a fall.
    // We use the same coordinates here and in drawLevel().
    // Read "const Platform& p" as one platform from the list, left unchanged.
    onSurface = false;
    checkLanding(oldY, 0, WIDTH, GROUND);

    for (const Platform& p : platforms)
        checkLanding(oldY, p.left, p.right, p.top);

    for (const Block& b : blocks)
        if (b.isBrick || !b.used)
            checkLanding(oldY, b.left, b.left + BLOCK_SIZE, b.bottom + BLOCK_SIZE);

    // D. Animate only when the player actually moves along a surface.
    running = onSurface && playerX != oldX;
    if (running)
        stepAngle += 0.30f;
    else
        stepAngle = 0;

    // F. Collect any coin that touches the player's body (feet to hood).
    for (Coin& c : coins)
    {
        if (!c.taken &&
            std::abs(c.x - playerX) < COIN_RADIUS + 27 &&
            c.y + COIN_RADIUS > playerY &&
            c.y - COIN_RADIUS < playerY + 125)
        {
            c.taken = true;
            score++;
        }
    }
    // Check completion after scoring any coin collected in this frame.
    checkFinishFlag();

    // E. Ask for a new picture. A GLUT timer runs once, so schedule it again.
    glutPostRedisplay();
    glutTimerFunc(TICK_MS, update, 0);
}

// ===================== 4. Two drawing helpers ========================

// Supply opposite corners. Four vertices in order make one filled rectangle.
// glColor3f() sets the red, green and blue intensities before each shape.
void drawBox(float left, float bottom, float right, float top)
{
    glBegin(GL_QUADS);
        glVertex2f(left,  bottom);
        glVertex2f(right, bottom);
        glVertex2f(right, top);
        glVertex2f(left,  top);
    glEnd();
}

// GL_LINE_LOOP joins the last vertex back to the first one.
void drawBorder(float left, float bottom, float right, float top)
{
    glBegin(GL_LINE_LOOP);
        glVertex2f(left,  bottom);
        glVertex2f(right, bottom);
        glVertex2f(right, top);
        glVertex2f(left,  top);
    glEnd();
}

// ===================== 5. Player animation ===========================

// Move the local origin to the hip. A rotation about the Z axis swings
// the leg in the XY plane. The boot follows because it uses the same matrix.
void drawLeg(float hipX, float angle, float bootX)
{
    glPushMatrix();
    glTranslatef(hipX, 35, 0);
    glRotatef(angle, 0, 0, 1);              // OpenGL takes degrees here

    // Shade the far leg. bootX shifts the toe relative to the ankle.
    if (running && hipX < 0)
        glColor3f(0.0, 0.28, 0.52);
    else
        glColor3f(0.0, 0.40, 0.70);
    drawBox(-7.5, -23, 7.5, 2);

    glColor3f(0.30, 0.15, 0.05);           // Boot
    drawBox(bootX - 10, -35, bootX + 10, -23);
    glPopMatrix();                          // Restore the player's coordinates
}

// The sleeve and hand turn around the same shoulder.
void drawArm(float shoulderX, float angle)
{
    glPushMatrix();
    glTranslatef(shoulderX, 70, 0);
    glRotatef(angle, 0, 0, 1);

    glColor3f(0.90, 0.15, 0.13);           // Red sleeve
    drawBox(-5, -15, 5, 5);
    glColor3f(1.00, 0.85, 0.70);           // Hand
    drawBox(-5, -25, 5, -15);
    glPopMatrix();
}

// All of these coordinates are measured from the player's feet at (0, 0).
// For example, the original head started at (350, 155). Subtracting
// the starting point (370, 80) gives the local corner (-20, 75).
void drawBody()
{
    glColor3f(0.00, 0.40, 0.70);           // Blue tunic
    drawBox(-27, 35, 27, 75);
    glColor3f(0.35, 0.18, 0.05);           // Belt
    drawBox(-27, 42, 27, 48);
    glColor3f(1.00, 0.80, 0.10);           // Gold buckle
    drawBox(-4, 40, 4, 50);

    glColor3f(1.00, 0.85, 0.70);           // Face
    drawBox(-20, 75, 20, 115);
    glColor3f(0.90, 0.15, 0.13);           // Hood band and pointed tip
    drawBox(-24, 110, 24, 125);
    glBegin(GL_TRIANGLES);
        glVertex2f(-24, 125);
        glVertex2f(24, 125);
        glVertex2f(-35, 148);
    glEnd();

    // Look in the direction of travel. The whole face is mirrored on a left turn.
    glPushMatrix();
    if (running || !onSurface)
        glTranslatef(7, 0, 0);
    glColor3f(0, 0, 0);                    // Eyes
    drawBox(-10, 92, -5, 100);
    drawBox(5, 92, 10, 100);
    glColor3f(0.40, 0.15, 0.05);           // Mouth
    glBegin(GL_LINES);
        glVertex2f(-5, 86);
        glVertex2f(5, 86);
    glEnd();
    glPopMatrix();
}

// Translation places the player in the world. A negative X scale mirrors
// the whole pose around its own vertical axis when the player faces left.
void drawPlayer()
{
    glPushMatrix();                         // Save the scenery's matrix
    glTranslatef(playerX, playerY, 0);
    glScalef(facing, 1, 1);

    if (!onSurface)
    {
        // Jump pose. Spread the legs and raise the forward hand.
        drawLeg(-10, -45, 3);
        drawLeg(10, 35, 3);
        drawBody();
        drawArm(-30, -55);
        drawArm(30, 135);
    }
    else if (running)
    {
        // sin() moves between -1 and 1. Opposite signs give opposite swings.
        // Draw the far arm behind the tunic and the near arm in front.
        float swing = std::sin(stepAngle);
        // The hips dip a few units as the feet spread apart.
        glTranslatef(0, 2 - 4 * swing * swing, 0);
        drawLeg(-1, -42 * swing, 3);
        drawLeg(1, 42 * swing, 3);

        // Lean the upper body forward. Swing the near arm against the near leg.
        glRotatef(-6, 0, 0, 1);
        drawArm(12, 70 * swing);
        drawBody();
        drawArm(-12, -70 * swing);
    }
    else
    {
        // Standing pose. Zero rotation leaves the limbs pointing down.
        drawLeg(-12.5, 0, -2.5);
        drawLeg(12.5, 0, 2.5);
        drawBody();
        drawArm(-32, 0);
        drawArm(32, 0);
    }

    glPopMatrix();                          // Keep the world still
}

// ================== 6. Original scenery and platforms =================

// Grade the original scenery colours at dusk. Coordinates never change.
void sceneryColor(float red, float green, float blue)
{
    if (currentScene == 1)
        glColor3f(red * 0.58f + 0.09f,
                  green * 0.51f + 0.07f,
                  blue * 0.72f + 0.13f);
    else
        glColor3f(red, green, blue);
}

void drawSky()
{
    if (currentScene == 0)
    {
        glColor3f(0.4f, 0.7f, 1.0f);
        drawBox(0, 0, WIDTH, HEIGHT);
        return;
    }
    // Warm horizon, pink-violet middle and deep twilight above.
    glBegin(GL_QUADS);
        glColor3f(0.98f, 0.63f, 0.39f);
        glVertex2f(0, 0); glVertex2f(WIDTH, 0);
        glColor3f(0.92f, 0.46f, 0.46f);
        glVertex2f(WIDTH, 330); glVertex2f(0, 330);

        glColor3f(0.92f, 0.46f, 0.46f);
        glVertex2f(0, 330); glVertex2f(WIDTH, 330);
        glColor3f(0.52f, 0.28f, 0.55f);
        glVertex2f(WIDTH, 555); glVertex2f(0, 555);

        glColor3f(0.52f, 0.28f, 0.55f);
        glVertex2f(0, 555); glVertex2f(WIDTH, 555);
        glColor3f(0.12f, 0.15f, 0.34f);
        glVertex2f(WIDTH, HEIGHT); glVertex2f(0, HEIGHT);
    glEnd();
}

// Reuse the same two rectangles for each cloud.
void drawCloud(float x, float y)
{
    if (currentScene == 1)
        glColor3f(1.0f, 0.73f, 0.68f);
    else
        glColor3f(1, 1, 1);
    drawBox(x, y, x + 177, y + 40);
    drawBox(x + 33, y + 40, x + 143, y + 71);
}

// The daytime sun rotates at (1485, 720). At dusk it stays near the horizon.
 // Points at radius r are
// x = cx + r*cos(angle), y = cy + r*sin(angle). Here angles are in radians.
void drawSun()
{
    const float PI = 3.14159265f;
    // Rotate the rays around the centre of the sun, not the world origin.
    glPushMatrix();
    if (currentScene == 0)
    {
        glTranslatef(1485, 720, 0);
        glRotatef(sunAngle, 0, 0, 1);
    }
    else
    {
        glTranslatef(EVENING_SUN_X, EVENING_SUN_Y, 0);
        glRotatef(sunAngle, 0, 0, 1);
    }
    const int cx = 0;
    const int cy = 0;

    // A triangle fan joins the centre to adjacent points on the circle.
    if (currentScene == 1) glColor3f(1.0f, 0.73f, 0.30f);
    else glColor3f(1, 1, 0);
    glBegin(GL_TRIANGLE_FAN);
        glVertex2f(cx, cy);
        for (int i = 0; i <= 360; i++)
        {
            float angle = i * PI / 180;
            glVertex2f(cx + 40 * std::cos(angle), cy + 40 * std::sin(angle));
        }
    glEnd();

    // Twelve equally spaced triangles make the orange rays.
    if (currentScene == 1) glColor3f(1.0f, 0.37f, 0.16f);
    else glColor3f(1, 0.5, 0);
    glBegin(GL_TRIANGLES);
        for (int i = 0; i < 12; i++)
        {
            float angle = i * 2 * PI / 12;
            glVertex2f(cx + 40 * std::cos(angle - 0.15), cy + 40 * std::sin(angle - 0.15));
            glVertex2f(cx + 65 * std::cos(angle),        cy + 65 * std::sin(angle));
            glVertex2f(cx + 40 * std::cos(angle + 0.15), cy + 40 * std::sin(angle + 0.15));
        }
    glEnd();
    glPopMatrix();
}

// Keep the original five hill outlines. Each fan starts with a base point.
// Draw the distant hills first so the nearer ones cover them.
void drawHills()
{
    // Middle hill
    sceneryColor(0.45, 0.82, 0.60);
    glBegin(GL_TRIANGLE_FAN);
        glVertex2f(370, 250);
        glVertex2f(80, 250);
        glVertex2f(105, 300);
        glVertex2f(135, 350);
        glVertex2f(175, 390);
        glVertex2f(215, 425);
        glVertex2f(260, 455);
        glVertex2f(305, 475);
        glVertex2f(350, 485);
        glVertex2f(395, 480);
        glVertex2f(440, 465);
        glVertex2f(480, 440);
        glVertex2f(520, 405);
        glVertex2f(555, 360);
        glVertex2f(590, 300);
        glVertex2f(620, 250);
    glEnd();

    // Third hill - right background
    sceneryColor(0.40, 0.78, 0.56);
    glBegin(GL_TRIANGLE_FAN);
        glVertex2f(1030, 250);
        glVertex2f(750, 250);
        glVertex2f(790, 300);
        glVertex2f(830, 350);
        glVertex2f(875, 395);
        glVertex2f(920, 430);
        glVertex2f(965, 455);
        glVertex2f(1010, 470);
        glVertex2f(1055, 475);
        glVertex2f(1100, 465);
        glVertex2f(1145, 440);
        glVertex2f(1185, 405);
        glVertex2f(1220, 360);
        glVertex2f(1250, 300);
        glVertex2f(1280, 250);
    glEnd();

    // First hill
    sceneryColor(0.51, 0.90, 0.69);
    glBegin(GL_TRIANGLE_FAN);
        glVertex2f(200, 250);
        glVertex2f(0, 250);
        glVertex2f(10, 290);
        glVertex2f(30, 330);
        glVertex2f(60, 360);
        glVertex2f(90, 385);
        glVertex2f(120, 400);
        glVertex2f(150, 410);
        glVertex2f(180, 415);
        glVertex2f(210, 410);
        glVertex2f(240, 400);
        glVertex2f(270, 380);
        glVertex2f(300, 350);
        glVertex2f(330, 310);
        glVertex2f(350, 250);
    glEnd();

    // Second hill
    sceneryColor(0.45, 0.85, 0.62);
    glBegin(GL_TRIANGLE_FAN);
        glVertex2f(700, 250);
        glVertex2f(300, 250);
        glVertex2f(340, 300);
        glVertex2f(380, 350);
        glVertex2f(420, 390);
        glVertex2f(460, 420);
        glVertex2f(500, 440);
        glVertex2f(540, 450);
        glVertex2f(580, 440);
        glVertex2f(620, 410);
        glVertex2f(660, 370);
        glVertex2f(700, 320);
        glVertex2f(750, 250);
    glEnd();

    // Fourth hill - right foreground
    sceneryColor(0.51, 0.90, 0.69);
    glBegin(GL_TRIANGLE_FAN);
        glVertex2f(1250, 250);
        glVertex2f(950, 250);
        glVertex2f(985, 290);
        glVertex2f(1025, 330);
        glVertex2f(1065, 365);
        glVertex2f(1110, 390);
        glVertex2f(1155, 410);
        glVertex2f(1200, 420);
        glVertex2f(1245, 425);
        glVertex2f(1290, 415);
        glVertex2f(1335, 395);
        glVertex2f(1375, 365);
        glVertex2f(1410, 325);
        glVertex2f(1440, 280);
        glVertex2f(1470, 250);
    glEnd();
}

// The bottom of the grass is also the player's ground level.
void drawGround()
{
    sceneryColor(0.55, 0.27, 0.07);           // Soil and its dark top edge
    drawBox(0, 0, WIDTH, GROUND);
    sceneryColor(0.40, 0.18, 0.04);
    drawBox(0, 72, WIDTH, GROUND);

    // Shift the lower row by half a tile to make a brick pattern.
    glLineWidth(2);
    glBegin(GL_LINES);
        glVertex2f(0, 40);
        glVertex2f(WIDTH, 40);
        for (int x = 0; x < WIDTH; x += 80)
        {
            glVertex2f(x, 40);
            glVertex2f(x, 72);
            glVertex2f(x + 40, 0);
            glVertex2f(x + 40, 40);
        }
        glVertex2f(WIDTH, 40);
        glVertex2f(WIDTH, 72);
    glEnd();
    glLineWidth(1);

    // Strips of different greens give the field depth.
    sceneryColor(0.40, 0.85, 0.35);
    drawBox(0, GROUND, WIDTH, 300);
    sceneryColor(0.45, 0.90, 0.40);
    drawBox(0, 220, WIDTH, 280);
    sceneryColor(0.35, 0.80, 0.30);
    drawBox(0, 150, WIDTH, 220);
}

// The three bushes use their original outlines.
void drawBushes()
{
    sceneryColor(0.10, 0.40, 0.15);

    // Bush 1
    glBegin(GL_TRIANGLE_FAN);
        glVertex2f(100, 85);
        glVertex2f(50, 85);
        glVertex2f(55, 115);
        glVertex2f(75, 130);
        glVertex2f(100, 115);
        glVertex2f(125, 135);
        glVertex2f(150, 115);
        glVertex2f(170, 85);
    glEnd();

    // Bush 2
    glBegin(GL_TRIANGLE_FAN);
        glVertex2f(350, 85);
        glVertex2f(290, 85);
        glVertex2f(300, 115);
        glVertex2f(325, 135);
        glVertex2f(350, 115);
        glVertex2f(380, 140);
        glVertex2f(410, 110);
        glVertex2f(430, 85);
    glEnd();

    // Bush 3
    glBegin(GL_TRIANGLE_FAN);
        glVertex2f(700, 85);
        glVertex2f(640, 85);
        glVertex2f(650, 115);
        glVertex2f(680, 130);
        glVertex2f(710, 115);
        glVertex2f(740, 135);
        glVertex2f(770, 110);
        glVertex2f(790, 85);
    glEnd();
}

// Move this small tree to either side of the scene by changing x.
void drawSmallTree(int x, int eyeX)
{
    glPushMatrix();
    glTranslatef(x, 0, 0);

    sceneryColor(0.45, 0.20, 0.07);           // Trunk
    drawBox(-15, 80, 15, 180);
    sceneryColor(0.35, 0.75, 0.15);           // Convex outline of the leaves
    glBegin(GL_POLYGON);
        glVertex2f(-35, 175);
        glVertex2f(-35, 205);
        glVertex2f(-20, 225);
        glVertex2f(-5, 235);
        glVertex2f(15, 230);
        glVertex2f(35, 215);
        glVertex2f(45, 190);
        glVertex2f(35, 170);
        glVertex2f(10, 155);
        glVertex2f(-15, 160);
    glEnd();

    sceneryColor(0.05, 0.20, 0.05);           // Eyes
    drawBox(-10, 195, -5, 205);
    drawBox(eyeX, 195, eyeX + 5, 205);
    glPopMatrix();
}

// The taller middle tree has a different outline.
void drawTallTree()
{
    sceneryColor(0.45, 0.20, 0.07);           // Trunk
    drawBox(570, 80, 615, 230);
    sceneryColor(0.30, 0.72, 0.10);           // Leaves
    glBegin(GL_POLYGON);
        glVertex2f(550, 215);
        glVertex2f(550, 245);
        glVertex2f(565, 275);
        glVertex2f(590, 295);
        glVertex2f(615, 285);
        glVertex2f(635, 260);
        glVertex2f(640, 230);
        glVertex2f(625, 205);
        glVertex2f(600, 195);
        glVertex2f(575, 200);
    glEnd();

    sceneryColor(0.05, 0.20, 0.05);           // Eyes
    drawBox(575, 245, 582, 258);
    drawBox(605, 245, 612, 258);
}

// Draw the posts first, then the horizontal bars in front.
void drawFences()
{
    sceneryColor(0.35, 0.15, 0.05);
    for (int x = 780; x <= 910; x += 65)
        drawBox(x, 80, x + 35, 180);
    for (int x = 1320; x <= 1420; x += 50)
        drawBox(x, 80, x + 25, 145);

    sceneryColor(0.55, 0.27, 0.08);
    drawBox(765, 125, 960, 145);
    drawBox(765, 95, 960, 115);
    drawBox(1310, 115, 1455, 130);
    drawBox(1310, 90, 1455, 105);

    sceneryColor(0.20, 0.08, 0.02);
    drawBorder(765, 125, 960, 145);
    drawBorder(765, 95, 960, 115);
}

// Draw a block relative to its lower left corner. Changing its position
// in the blocks array moves the drawing and its landing surface together.
void drawBlock(const Block& b)
{
    // The reward still animates separately, but the collected box is gone.
    if (!b.isBrick && b.used) return;
    glPushMatrix();
    glTranslatef(b.left, b.bottom, 0);

    if (b.isBrick)
    {
        glColor3f(0.80, 0.45, 0.22);
        drawBox(0, 0, BLOCK_SIZE, BLOCK_SIZE);

        // Lines between the four staggered rows of bricks.
        glColor3f(0.40, 0.18, 0.06);
        glLineWidth(2);
        glBegin(GL_LINES);
            for (int y = 15; y < BLOCK_SIZE; y += 15)
            {
                glVertex2f(0, y);
                glVertex2f(BLOCK_SIZE, y);
            }
            for (int y = 0; y < BLOCK_SIZE; y += 30)
            {
                glVertex2f(15, y);       glVertex2f(15, y + 15);
                glVertex2f(45, y);       glVertex2f(45, y + 15);
                glVertex2f(30, y + 15);  glVertex2f(30, y + 30);
            }
        glEnd();
        glLineWidth(1);
    }
    else
    {
        glColor3f(1.0, 0.78, 0.10);        // Yellow square
        drawBox(0, 0, BLOCK_SIZE, BLOCK_SIZE);
        glColor3f(1.0, 0.97, 0.88);        // Exclamation mark
        drawBox(24, 22, 36, 54);
        drawBox(24, 6, 36, 16);
    }
    glPopMatrix();
}

// A range-based loop reads one row at a time from the arrays in Part 1.
void drawLevel()
{
    for (const Platform& p : platforms)
    {
        sceneryColor(0.75, 0.35, 0.25);        // Post
        drawBox(p.postLeft, 290, p.postRight, p.top - 30);
        sceneryColor(0.95, 0.65, 0.45);        // Wooden top
        drawBox(p.left, p.top - 30, p.right, p.top);
        sceneryColor(0.55, 0.25, 0.15);        // Border
        drawBorder(p.left, p.top - 30, p.right, p.top);
    }

    for (const Block& b : blocks)
        drawBlock(b);
}

// ================= 6b. Coins, score panel and victory =================

// A coin turns by squeezing its width with |cos(angle)|, like a spinning disc.
void drawCoins()
{
    for (const Coin& c : coins)
    {
        if (c.taken) continue;

        float w = std::fabs(std::cos(coinAngle));
        glPushMatrix();
        glTranslatef(c.x, c.y, 0);
        glScalef(w, 1, 1);

        glColor3f(0.85, 0.60, 0.05);            // Dark gold rim
        glBegin(GL_TRIANGLE_FAN);
            glVertex2f(0, 0);
            for (int i = 0; i <= 360; i += 10)
                glVertex2f(COIN_RADIUS * std::cos(i * 3.14159265f / 180),
                           COIN_RADIUS * std::sin(i * 3.14159265f / 180));
        glEnd();

        glColor3f(1.0, 0.85, 0.15);             // Bright gold face
        glBegin(GL_TRIANGLE_FAN);
            glVertex2f(0, 0);
            for (int i = 0; i <= 360; i += 10)
                glVertex2f(10 * std::cos(i * 3.14159265f / 180),
                           10 * std::sin(i * 3.14159265f / 180));
        glEnd();
        glPopMatrix();
    }
}

void drawText(float x, float y, void* font, const char* text)
{
    glRasterPos2f(x, y);
    glutBitmapString(font, (const unsigned char*)text);
}

// The original reward animation: a cyan crystal rises, spins and shrinks.
// A floating +2 confirms the score change even after the box is used.
void drawMysteryRewards()
{
    for (const Block& b : blocks)
    {
        if (b.bonusTicks <= 0) continue;

        float t = float(BONUS_TICKS - b.bonusTicks) / BONUS_TICKS;
        float x = b.left + BLOCK_SIZE / 2.0f;
        float y = b.bottom + BLOCK_SIZE + 16 + 80 * t;
        float scale = 1.0f - 0.65f * t;

        glPushMatrix();
        glTranslatef(x, y, 0);
        glScalef(scale, scale, 1);
        glRotatef(180 * t, 0, 1, 0);
        glBegin(GL_TRIANGLES);
            glColor3f(0.1f, 0.9f, 1.0f);
            glVertex2f(0, 19); glVertex2f(-14, 0); glVertex2f(0, -19);
            glColor3f(0.0f, 0.54f, 0.83f);
            glVertex2f(0, 19); glVertex2f(0, -19); glVertex2f(14, 0);
            glColor3f(0.76f, 1.0f, 1.0f);
            glVertex2f(0, 19); glVertex2f(-5, 0); glVertex2f(0, -19);
        glEnd();
        glPopMatrix();

        glColor3f(0.03f, 0.21f, 0.38f);
        drawText(x + 20, y + 5, GLUT_BITMAP_HELVETICA_18, "+2");
    }
}

// An original teal-and-gold finish pennant, drawn only in the evening.
void drawFinishFlag()
{
    if (currentScene != 1) return;

    glColor3f(0.18f, 0.21f, 0.28f);
    drawBox(FLAG_X - 16, GROUND, FLAG_X + 16, GROUND + 10);
    glColor3f(0.91f, 0.78f, 0.48f);
    drawBox(FLAG_X - 5, GROUND + 10, FLAG_X + 5, FLAG_TOP + 5);
    glColor3f(1.0f, 0.88f, 0.42f);
    drawBox(FLAG_X - 8, FLAG_TOP, FLAG_X + 8, FLAG_TOP + 12);

    // A rectangular cloth with a bright diamond emblem.
    if (levelPassed) glColor3f(0.17f, 0.73f, 0.50f);
    else glColor3f(0.09f, 0.60f, 0.65f);
    drawBox(FLAG_LEFT, FLAG_BOTTOM, FLAG_X - 5, FLAG_TOP);
    glColor3f(0.96f, 0.80f, 0.34f);
    drawBorder(FLAG_LEFT, FLAG_BOTTOM, FLAG_X - 5, FLAG_TOP);
    float cx = (FLAG_LEFT + FLAG_X - 5) * 0.5f;
    float cy = (FLAG_BOTTOM + FLAG_TOP) * 0.5f;
    glBegin(GL_QUADS);
        glVertex2f(cx, cy + 19);
        glVertex2f(cx - 16, cy);
        glVertex2f(cx, cy - 19);
        glVertex2f(cx + 16, cy);
    glEnd();
}

// Score panel and current-scene indicator. Completion depends on the flag.
void drawHUD()
{
    glColor3f(0.07, 0.12, 0.18);
    drawBox(20, 730, 250, 780);
    glColor3f(1.0, 0.85, 0.15);
    drawBorder(20, 730, 250, 780);

    char buf[32];
    snprintf(buf, sizeof(buf), "SCORE: %d", score);
    glColor3f(1, 1, 1);
    drawText(40, 749, GLUT_BITMAP_HELVETICA_18, buf);

    // A common wider status panel gives BOTH scene labels clear padding.
    const float sceneLeft = 260.0f;
    const float sceneRight = 600.0f;
    glColor3f(0.07, 0.12, 0.18);
    drawBox(sceneLeft, 730, sceneRight, 780);
    glColor3f(1.0f, 0.85f, 0.15f);
    drawBorder(sceneLeft, 730, sceneRight, 780);
    glColor3f(1, 1, 1);
    drawText(sceneLeft + 15, 749, GLUT_BITMAP_HELVETICA_18,
             currentScene == 0 ? "DAY  |  Right: Evening" : "EVENING  |  Finish flag");

    if (levelPassed)
    {
        // A high-contrast level completion panel, with the final score.
        glColor3f(0.045f, 0.075f, 0.14f);
        drawBox(510, 285, 1090, 510);
        glColor3f(0.98f, 0.80f, 0.32f);
        glLineWidth(3);
        drawBorder(510, 285, 1090, 510);
        glLineWidth(1);

        drawText(682, 455, GLUT_BITMAP_TIMES_ROMAN_24, "LEVEL PASSED!");
        char finalScore[40];
        snprintf(finalScore, sizeof(finalScore), "FINAL SCORE: %d", score);
        glColor3f(1, 1, 1);
        drawText(695, 393, GLUT_BITMAP_HELVETICA_18, finalScore);
        glColor3f(0.75f, 0.86f, 0.94f);
        drawText(680, 332, GLUT_BITMAP_HELVETICA_18, "Press R to play again");
    }
}

// =================== 7. Window and main loop =========================

// Orthographic projection keeps the same size for all objects.
// The model-view matrix is used for moving and rotating the shapes.
void init()
{
    glClearColor(0.07, 0.12, 0.18, 1);      // Border when the window is resized
    glMatrixMode(GL_PROJECTION);
    glLoadIdentity();
    gluOrtho2D(0, WIDTH, 0, HEIGHT);
    glMatrixMode(GL_MODELVIEW);
    glLoadIdentity();
}

// Fit the original 2:1 scene inside any window without stretching the sun.
void reshape(int w, int h)
{
    int viewW = w;
    int viewH = w / 2;
    if (viewH > h)
    {
        viewH = h;
        viewW = h * 2;
    }
    glViewport((w - viewW) / 2, (h - viewH) / 2, viewW, viewH);
}

// Draw from back to front. Later shapes cover earlier ones.
void display()
{
    glClear(GL_COLOR_BUFFER_BIT);
    glLoadIdentity();                        // Start with no previous movement

    drawSky();
    drawSun();
    for (const Cloud& c : clouds)
        drawCloud(c.x, c.y);
    drawHills();
    drawGround();
    drawBushes();
    drawSmallTree(150, 15);
    drawTallTree();
    drawSmallTree(1205, 10);
    drawFences();
    drawLevel();
    drawFinishFlag();
    drawPlayer();                            // Foreground
    drawCoins();                             // Spinning coins
    drawMysteryRewards();                    // One-time crystal effects
    drawHUD();                               // Score and completion panel

    // Double buffering shows the finished frame in one swap.
    glutSwapBuffers();
}

int main(int argc, char** argv)
{
    // Create a window that fits a typical laptop screen.
    glutInit(&argc, argv);
    glutInitDisplayMode(GLUT_DOUBLE | GLUT_RGB);
    glutInitWindowSize(1200, 600);
    glutCreateWindow("SUPER MARIO  |  Left / Right to run    Space to jump    R to reset");
    init();

    // Tell FreeGLUT which functions should handle each event.
    glutDisplayFunc(display);
    glutReshapeFunc(reshape);
    glutIgnoreKeyRepeat(1);                  // One jump per press, even if held
    glutSpecialFunc(arrowDown);
    glutSpecialUpFunc(arrowUp);
    glutKeyboardFunc(keyDown);
    glutKeyboardUpFunc(keyUp);
    glutTimerFunc(TICK_MS, update, 0);       // Start the first update

    glutMainLoop();                          // Wait for events and call the handlers
    return 0;
}
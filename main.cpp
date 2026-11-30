// ===================================================================
//  SEA AQUARIUM  -  C++ / OpenGL (fixed pipeline) / FreeGLUT        (v4)
//  v4 : REAL-WORLD SCALE FIX - visitors are scaled up (PS) so they match the
//       tunnel, sharks, divers and reef; the small reef fish are scaled down
//       (FISH_K); furniture, rails, queue posts and the camera eye height were
//       resized to suit.  Tweak PS / FISH_K below if you want a different feel.
//
//  Features : BIG glass walk-through tunnel with realistic ENTRANCE and EXIT
//             halls (arch portals, tiled floor, ticket desk, queue posts,
//             open glass doors, outdoor view), tunnel studs that turn into
//             real lamps at night, coral reef, ~400 schooling fish (boids),
//             3 sharks, 3 rays, 4 turtles, 4 SCUBA DIVERS, 2 human-like
//             MERMAIDS (glitter trails), octopuses, crabs, treasure chest,
//             seahorses, sea snakes, sea fans, anemones + clownfish, starfish,
//             urchins, kelp, 16 jellyfish (3 kinds), bubbles, marine snow,
//             caustics, light rays, DAY / NIGHT.
//             ~45 visitors (men, women, boys, girls) - walking families,
//             people watching / pointing, photographers with flash, queue, staff.
//
//  BACKGROUND SOUND
//    Put  settings.mp3  in the same folder as the program (or the working folder).
//    It is played in a loop.  If it is missing, "ambience.wav" is tried, and
//    finally a synthesised underwater loop is used.   M = sound on / off.
//    Windows : link with winmm (MSVC automatic, MinGW: -lwinmm)
//    macOS   : uses afplay        Linux : mpg123 / ffplay / paplay / aplay / play
//
//  No external assets are required - every texture / model is generated in code.
// ===================================================================
#ifdef __APPLE__
  #include <GLUT/glut.h>
#else
  #include <GL/freeglut.h>
#endif
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>
#include <algorithm>
#ifdef _WIN32
  #include <windows.h>
  #include <mmsystem.h>      // link with winmm (MSVC: automatic, MinGW: -lwinmm)
  #ifdef _MSC_VER
    #pragma comment(lib, "winmm.lib")
  #endif
#else
  #include <unistd.h>
  #include <signal.h>
  #include <sys/types.h>
  #include <sys/wait.h>
#endif

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif
static const float PI_F = 3.14159265f;

// ------------------------------------------------------------------ math
struct V3 {
    float x, y, z;
    V3() : x(0), y(0), z(0) {}
    V3(float a, float b, float c) : x(a), y(b), z(c) {}
    V3 operator+(const V3& o) const { return V3(x + o.x, y + o.y, z + o.z); }
    V3 operator-(const V3& o) const { return V3(x - o.x, y - o.y, z - o.z); }
    V3 operator*(float s) const { return V3(x * s, y * s, z * s); }
    V3& operator+=(const V3& o) { x += o.x; y += o.y; z += o.z; return *this; }
    V3& operator-=(const V3& o) { x -= o.x; y -= o.y; z -= o.z; return *this; }
    float len() const { return sqrtf(x * x + y * y + z * z); }
};

static float frand(float a, float b) { return a + (b - a) * (rand() / (float)RAND_MAX); }
static float clampf(float v, float a, float b) { return v < a ? a : (v > b ? b : v); }
static float lerpf(float a, float b, float t) { return a + (b - a) * t; }
static float smooth01(float t) { t = clampf(t, 0.f, 1.f); return t * t * (3.f - 2.f * t); }
static float smoothstepf(float a, float b, float x) { return smooth01((x - a) / (b - a)); }
static void tint(const float* c, float k) { glColor3f(clampf(c[0] * k, 0, 1), clampf(c[1] * k, 0, 1), clampf(c[2] * k, 0, 1)); }

// ------------------------------------------------------------- constants
static const float TANK_X = 45.f, TANK_Z = 35.f, WATER_H = 30.f;
static const float TUNNEL_R = 7.5f, TUNNEL_Y = 0.2f;           // bigger tunnel
static const float LOBBY_L = 18.f, LOBBY_W = 12.f, LOBBY_H = 14.f; // entrance / exit halls
static const float TUNNEL_CLEAR = TUNNEL_R + 2.5f;              // keep fish this far from the glass

// ---- REAL-WORLD SCALE BALANCE ----
static const float PS     = 2.2f;   // visitors are drawn PS times larger so they match the tunnel / sea life
static const float FISH_K = 0.6f;   // the small reef fish are drawn this much smaller

// ---------------------------------------------------------------- globals
static int   winW = 1280, winH = 720;
static float simT = 0.f;
static float dayMix = 1.f, dayTarget = 1.f, day = 1.f;   // day: 0 = night, 1 = day
static float lobbyMix = 1.f;                              // 1 when the camera is inside an entrance / exit hall
static bool  autoCycle = false, showHud = true;
static float cycPhase = 1.57f;

static const float EYE_H = 3.7f;                            // eye height of a visitor (1.6 m * PS + floor)
static V3    cam(0.f, EYE_H, TANK_Z + LOBBY_L - 3.f);       // start inside the entrance hall
static float camYaw = 0.f, camPitch = 0.f;
static bool  keys[256] = {false};
static bool  spKeys[256] = {false};
static bool  fastMove = false, dragging = false, inLobbyZone = true;
static int   lastMX = 0, lastMY = 0;

static GLUquadric* quad;
static GLuint floorList, walkList, staticList, tunnelList, studList, bellList, sandTex, causticTex;
static GLuint fanList[3];
static int   lastMs = 0, frames = 0;
static float fpsAcc = 0.f, fps = 0.f;

// terrain height (flat around the tunnel, rolling dunes elsewhere)
static float floorH(float x, float z) {
    float d = smoothstepf(TUNNEL_R + 1.5f, TUNNEL_R + 9.f, fabsf(x));
    float h = 1.6f * sinf(x * 0.13f + 1.f) * cosf(z * 0.11f)
            + 0.7f * sinf(x * 0.35f + z * 0.27f)
            + 0.4f * cosf(z * 0.5f + x * 0.1f);
    return (h * 0.5f + 0.9f) * d;
}

// ============================================================ TEXTURES
static float lat[4][32][32];
static float vnoise(float u, float v, int oct) {
    int n = 4 << oct;
    float x = u * n, y = v * n;
    int xi = (int)floorf(x), yi = (int)floorf(y);
    float fx = x - xi, fy = y - yi;
    xi %= n; yi %= n;
    int x1 = (xi + 1) % n, y1 = (yi + 1) % n;
    float sx = fx * fx * (3 - 2 * fx), sy = fy * fy * (3 - 2 * fy);
    float a = lat[oct][xi][yi], b = lat[oct][x1][yi], c = lat[oct][xi][y1], d = lat[oct][x1][y1];
    return lerpf(lerpf(a, b, sx), lerpf(c, d, sx), sy);
}

static void makeSandTexture() {
    for (int o = 0; o < 4; o++)
        for (int i = 0; i < 32; i++)
            for (int j = 0; j < 32; j++) lat[o][i][j] = rand() / (float)RAND_MAX;
    const int N = 128;
    static unsigned char img[N * N * 3];
    for (int y = 0; y < N; y++)
        for (int x = 0; x < N; x++) {
            float u = x / (float)N, v = y / (float)N;
            float n = 0.45f * vnoise(u, v, 0) + 0.28f * vnoise(u, v, 1) + 0.17f * vnoise(u, v, 2) + 0.10f * vnoise(u, v, 3);
            float ripple = 0.06f * sinf(2.f * PI_F * (u * 6.f + 1.5f * n));
            float grain = (rand() % 100) / 100.f * 0.12f;
            float k = 0.62f + 0.7f * n + ripple + grain;
            img[(y * N + x) * 3 + 0] = (unsigned char)clampf(0.88f * k * 255.f, 0, 255);
            img[(y * N + x) * 3 + 1] = (unsigned char)clampf(0.79f * k * 255.f, 0, 255);
            img[(y * N + x) * 3 + 2] = (unsigned char)clampf(0.60f * k * 255.f, 0, 255);
        }
    glGenTextures(1, &sandTex);
    glBindTexture(GL_TEXTURE_2D, sandTex);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    gluBuild2DMipmaps(GL_TEXTURE_2D, GL_RGB, N, N, GL_RGB, GL_UNSIGNED_BYTE, img);
}

// seamless caustic network (light patterns on the sea floor)
static void makeCausticTexture() {
    const int N = 256;
    static unsigned char img[N * N * 3];
    for (int y = 0; y < N; y++)
        for (int x = 0; x < N; x++) {
            float u = x / (float)N * 2.f * PI_F, v = y / (float)N * 2.f * PI_F;
            float f1 = sinf(2 * u + 1.5f * sinf(3 * v)) + sinf(2 * v + 1.5f * sinf(2 * u));
            float f2 = sinf(3 * u + 2 * v + 1.2f * sinf(2 * u - 3 * v));
            float c1 = powf(clampf(1.f - fabsf(f1) * 0.5f, 0, 1), 7.f);
            float c2 = powf(clampf(1.f - fabsf(f2), 0, 1), 7.f);
            float c = clampf(c1 + 0.7f * c2, 0, 1);
            unsigned char g = (unsigned char)(c * 255.f);
            img[(y * N + x) * 3 + 0] = g;
            img[(y * N + x) * 3 + 1] = g;
            img[(y * N + x) * 3 + 2] = g;
        }
    glGenTextures(1, &causticTex);
    glBindTexture(GL_TEXTURE_2D, causticTex);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    gluBuild2DMipmaps(GL_TEXTURE_2D, GL_RGB, N, N, GL_RGB, GL_UNSIGNED_BYTE, img);
}

// ======================================================= STATIC SCENERY
static void setSpec(float s, float shin) {
    float sp[4] = {s, s, s, 1};
    glMaterialfv(GL_FRONT_AND_BACK, GL_SPECULAR, sp);
    glMaterialf(GL_FRONT_AND_BACK, GL_SHININESS, shin);
}

static void buildFloor() {
    floorList = glGenLists(1);
    glNewList(floorList, GL_COMPILE);
    const float st = 1.5f;
    for (float x = -TANK_X; x < TANK_X - 0.01f; x += st) {
        glBegin(GL_QUAD_STRIP);
        for (float z = -TANK_Z; z <= TANK_Z + 0.01f; z += st)
            for (int k = 0; k < 2; k++) {
                float xx = x + k * st;
                float dx = floorH(xx + 0.2f, z) - floorH(xx - 0.2f, z);
                float dz = floorH(xx, z + 0.2f) - floorH(xx, z - 0.2f);
                glNormal3f(-dx / 0.4f, 1.f, -dz / 0.4f);
                glTexCoord2f(xx, z);
                glVertex3f(xx, floorH(xx, z), z);
            }
        glEnd();
    }
    glEndList();

    walkList = glGenLists(1);
    glNewList(walkList, GL_COMPILE);
    glNormal3f(0, 1, 0);
    glBegin(GL_QUADS);
    glTexCoord2f(-TUNNEL_R, -TANK_Z); glVertex3f(-TUNNEL_R, TUNNEL_Y, -TANK_Z);
    glTexCoord2f(-TUNNEL_R,  TANK_Z); glVertex3f(-TUNNEL_R, TUNNEL_Y,  TANK_Z);
    glTexCoord2f( TUNNEL_R,  TANK_Z); glVertex3f( TUNNEL_R, TUNNEL_Y,  TANK_Z);
    glTexCoord2f( TUNNEL_R, -TANK_Z); glVertex3f( TUNNEL_R, TUNNEL_Y, -TANK_Z);
    glEnd();
    glEndList();
}

// ------------------------------------------------------------------ CORALS
static const float PAL[10][3] = {
    {1.00f, 0.50f, 0.18f}, {1.00f, 0.38f, 0.58f}, {0.95f, 0.85f, 0.30f},
    {0.62f, 0.30f, 0.82f}, {0.90f, 0.55f, 0.45f}, {0.30f, 0.75f, 0.70f},
    {0.85f, 0.35f, 0.30f}, {0.55f, 0.66f, 0.35f}, {0.35f, 0.55f, 0.88f},
    {0.92f, 0.90f, 0.76f}};

static void branchCoral(float len, float rad, int depth, int maxd, const float* c) {
    float t = 1.f - depth / (float)maxd;
    tint(c, 0.62f + 0.55f * t);
    gluCylinder(quad, rad, rad * 0.7f, len, 7, 1);
    glTranslatef(0, 0, len);
    if (depth == 0) { tint(c, 1.35f); glutSolidSphere(rad * 0.95f, 6, 6); return; }
    int n = 2 + rand() % 2;
    for (int i = 0; i < n; i++) {
        glPushMatrix();
        glRotatef(frand(0, 360), 0, 0, 1);
        glRotatef(frand(20, 42), 0, 1, 0);
        branchCoral(len * 0.76f, rad * 0.72f, depth - 1, maxd, c);
        glPopMatrix();
    }
}
static void coralBranching(float s, const float* c) {
    glPushMatrix();
    glScalef(s, s, s);
    glRotatef(-90, 1, 0, 0);
    branchCoral(1.5f, 0.28f, 4, 4, c);
    glPopMatrix();
}

static void branchStag(float len, float rad, int depth, int maxd, const float* c) {
    float t = 1.f - depth / (float)maxd;
    tint(c, 0.70f + 0.50f * t);
    gluCylinder(quad, rad, rad * 0.8f, len, 6, 1);
    glTranslatef(0, 0, len);
    if (depth == 0) { tint(c, 1.5f); glutSolidSphere(rad * 0.9f, 5, 5); return; }
    glPushMatrix();
    glRotatef(frand(0, 360), 0, 0, 1); glRotatef(frand(6, 14), 0, 1, 0);
    branchStag(len * 0.88f, rad * 0.84f, depth - 1, maxd, c);
    glPopMatrix();
    if (rand() % 100 < 75) {
        glPushMatrix();
        glRotatef(frand(0, 360), 0, 0, 1); glRotatef(frand(32, 55), 0, 1, 0);
        branchStag(len * 0.62f, rad * 0.7f, depth - 1, maxd, c);
        glPopMatrix();
    }
}
static void coralStaghorn(float s, const float* c) {
    for (int i = 0; i < 3; i++) {
        glPushMatrix();
        glTranslatef(frand(-0.5f, 0.5f) * s, 0, frand(-0.5f, 0.5f) * s);
        glRotatef(-90, 1, 0, 0);
        glRotatef(frand(-12, 12), 0, 1, 0);
        branchStag(0.9f * s, 0.2f * s, 5, 5, c);
        glPopMatrix();
    }
}

static void coralBrain(float s, const float* c) {
    tint(c, 1.f);
    glPushMatrix(); glScalef(s, s * 0.7f, s); glutSolidSphere(1.0, 16, 10); glPopMatrix();
    glColor3f(c[0] * 0.8f, c[1] * 0.8f, c[2] * 0.85f);
    for (int i = 0; i < 40; i++) {
        float th = frand(0, 2 * PI_F), ph = frand(0.1f, 1.5f);
        glPushMatrix();
        glTranslatef(s * sinf(ph) * cosf(th), s * 0.7f * cosf(ph), s * sinf(ph) * sinf(th));
        glutSolidSphere(s * 0.17f, 6, 5);
        glPopMatrix();
    }
}
static void coralTable(float s, const float* c) {
    glColor3f(0.55f, 0.45f, 0.35f);
    glPushMatrix(); glRotatef(-90, 1, 0, 0); gluCylinder(quad, 0.25f * s, 0.18f * s, 1.4f * s, 8, 1); glPopMatrix();
    glColor3fv(c);
    glPushMatrix(); glTranslatef(0, 1.4f * s, 0); glScalef(s * 1.8f, s * 0.18f, s * 1.8f); glutSolidSphere(1.0, 14, 8); glPopMatrix();
}
static void coralPlate(float s, const float* c) {
    glColor3f(0.5f, 0.42f, 0.35f);
    glPushMatrix(); glRotatef(-90, 1, 0, 0); gluCylinder(quad, 0.2f * s, 0.14f * s, 1.5f * s, 8, 1); glPopMatrix();
    for (int i = 0; i < 3; i++) {
        float r = (1.5f - 0.35f * i) * s;
        tint(c, 0.8f + 0.15f * i);
        glPushMatrix();
        glTranslatef(0, (0.5f + 0.4f * i) * s, 0);
        glRotatef(frand(-8, 8), 1, 0, 0); glRotatef(frand(-8, 8), 0, 0, 1);
        glScalef(r, 0.07f * s, r);
        glutSolidSphere(1.0, 16, 6);
        glPopMatrix();
    }
}
static void coralTube(float s, const float* c) {
    int n = 4 + rand() % 3;
    for (int i = 0; i < n; i++) {
        float h = frand(1.0f, 3.0f) * s, r = frand(0.22f, 0.40f) * s;
        glPushMatrix();
        glTranslatef(frand(-0.7f, 0.7f) * s, 0, frand(-0.7f, 0.7f) * s);
        glRotatef(-90, 1, 0, 0);
        glColor3fv(c);
        gluCylinder(quad, r, r * 0.85f, h, 10, 1);
        glTranslatef(0, 0, h);
        glColor3f(c[0] * 0.3f, c[1] * 0.3f, c[2] * 0.3f);
        gluDisk(quad, 0, r * 0.85f, 10, 1);
        glPopMatrix();
    }
}
static void coralBarrel(float s, const float* c) {
    glPushMatrix();
    glRotatef(-90, 1, 0, 0);
    tint(c, 0.85f);
    gluCylinder(quad, 0.55f * s, 0.45f * s, 1.3f * s, 14, 1);
    glTranslatef(0, 0, 1.3f * s);
    glColor3f(0.12f, 0.06f, 0.08f);
    gluDisk(quad, 0, 0.4f * s, 14, 1);
    tint(c, 1.1f);
    glutSolidTorus(0.07f * s, 0.45f * s, 8, 14);
    glPopMatrix();
}
static void coralWhip(float s, const float* c) {
    for (int i = 0; i < 4; i++) {
        glPushMatrix();
        glTranslatef(frand(-0.6f, 0.6f) * s, 0, frand(-0.6f, 0.6f) * s);
        glRotatef(-90, 1, 0, 0);
        float curv = frand(-7.f, 7.f);
        for (int sg = 0; sg < 10; sg++) {
            tint(c, 0.7f + 0.05f * sg);
            gluCylinder(quad, 0.05f * s, 0.045f * s, 0.28f * s, 5, 1);
            glTranslatef(0, 0, 0.28f * s);
            glRotatef(curv, 0, 1, 0); glRotatef(4.f, 1, 0, 0);
        }
        tint(c, 1.4f); glutSolidSphere(0.06f * s, 5, 5);
        glPopMatrix();
    }
}

static void starfish(float s, const float* c) {
    glColor3fv(c);
    glNormal3f(0, 1, 0);
    glBegin(GL_TRIANGLE_FAN);
    glVertex3f(0, 0.22f * s, 0);
    for (int i = 0; i <= 10; i++) {
        float a = i * PI_F / 5.f, r = (i % 2 == 0) ? 1.0f : 0.38f;
        glVertex3f(cosf(a) * r * s, 0.03f * s, sinf(a) * r * s);
    }
    glEnd();
    glColor3f(c[0] * 1.2f, c[1] * 1.2f, c[2] * 1.2f);
    for (int i = 0; i < 5; i++) {
        float a = i * 2.f * PI_F / 5.f;
        glPushMatrix(); glTranslatef(cosf(a) * 0.45f * s, 0.12f * s, sinf(a) * 0.45f * s); glutSolidSphere(0.06f * s, 5, 4); glPopMatrix();
    }
}
static void urchin(float s) {
    glColor3f(0.12f, 0.05f, 0.18f);
    glutSolidSphere(0.32f * s, 10, 8);
    glDisable(GL_LIGHTING);
    glLineWidth(1.5f);
    glColor3f(0.28f, 0.12f, 0.38f);
    glBegin(GL_LINES);
    for (int i = 0; i < 70; i++) {
        float th = frand(0, 2 * PI_F), ph = frand(0.0f, 1.9f);
        float x = sinf(ph) * cosf(th), y = cosf(ph), z = sinf(ph) * sinf(th);
        glVertex3f(x * 0.3f * s, y * 0.3f * s, z * 0.3f * s);
        glVertex3f(x * 0.95f * s, y * 0.95f * s, z * 0.95f * s);
    }
    glEnd();
    glLineWidth(1.f);
    glEnable(GL_LIGHTING);
}

// open treasure chest full of gold
static void treasureChest(float s) {
    glColor3f(0.40f, 0.24f, 0.10f);
    glPushMatrix(); glTranslatef(0, 0.35f * s, 0); glScalef(1.4f * s, 0.7f * s, 0.9f * s); glutSolidCube(1.0); glPopMatrix();
    glColor3f(0.78f, 0.62f, 0.15f);
    for (int sx = -1; sx <= 1; sx += 2) {
        glPushMatrix(); glTranslatef(sx * 0.45f * s, 0.36f * s, 0); glScalef(0.12f * s, 0.74f * s, 0.94f * s); glutSolidCube(1.0); glPopMatrix();
    }
    glPushMatrix();                                              // open lid, hinged at the back
    glTranslatef(0, 0.70f * s, -0.45f * s); glRotatef(-110, 1, 0, 0);
    glColor3f(0.40f, 0.24f, 0.10f);
    glPushMatrix(); glTranslatef(0, 0, 0.45f * s); glScalef(1.4f * s, 0.10f * s, 0.9f * s); glutSolidCube(1.0); glPopMatrix();
    glColor3f(0.78f, 0.62f, 0.15f);
    for (int sx = -1; sx <= 1; sx += 2) {
        glPushMatrix(); glTranslatef(sx * 0.45f * s, 0, 0.45f * s); glScalef(0.12f * s, 0.13f * s, 0.94f * s); glutSolidCube(1.0); glPopMatrix();
    }
    glPopMatrix();
    for (int i = 0; i < 26; i++) {                               // gold coins and gems
        if (i % 7 == 0) glColor3f(0.9f, 0.15f, 0.25f); else if (i % 7 == 3) glColor3f(0.2f, 0.8f, 0.9f); else glColor3f(1.0f, 0.80f, 0.10f);
        glPushMatrix();
        glTranslatef(frand(-0.55f, 0.55f) * s, 0.68f * s + frand(0.f, 0.14f) * s, frand(-0.32f, 0.32f) * s);
        glutSolidSphere(0.11f * s, 7, 6);
        glPopMatrix();
    }
    for (int i = 0; i < 9; i++) {                                // spilled coins on the sand
        glColor3f(1.0f, 0.78f, 0.10f);
        glPushMatrix();
        glTranslatef(frand(-0.9f, 0.9f) * s, 0.04f * s, frand(0.5f, 1.3f) * s);
        glScalef(1.f, 0.25f, 1.f); glutSolidSphere(0.1f * s, 6, 5);
        glPopMatrix();
    }
}

static void buildStatic() {
    srand(12345);
    staticList = glGenLists(1);
    glNewList(staticList, GL_COMPILE);
    setSpec(0.08f, 12.f);
    const float XEX = TUNNEL_R + 3.f;

    // rocks scattered about
    for (int i = 0; i < 50; i++) {
        float x, z;
        do { x = frand(-TANK_X + 3, TANK_X - 3); } while (fabsf(x) < XEX);
        z = frand(-TANK_Z + 3, TANK_Z - 3);
        float s = frand(0.6f, 2.4f), g = frand(0.28f, 0.42f);
        glColor3f(g, g * 0.97f, g * 0.9f);
        glPushMatrix();
        glTranslatef(x, floorH(x, z) + s * 0.3f, z);
        glRotatef(frand(0, 360), 0, 1, 0);
        glScalef(s * frand(0.9f, 1.6f), s * 0.7f, s);
        glutSolidDodecahedron();
        glPopMatrix();
    }

    // reef clusters
    for (int c = 0; c < 20; c++) {
        float cx, cz;
        do { cx = frand(-TANK_X + 5, TANK_X - 5); } while (fabsf(cx) < TUNNEL_R + 6.f);
        cz = frand(-TANK_Z + 5, TANK_Z - 5);
        glColor3f(0.33f, 0.31f, 0.30f);
        glPushMatrix(); glTranslatef(cx, floorH(cx, cz) + 0.4f, cz); glScalef(2.6f, 1.4f, 2.2f); glutSolidDodecahedron(); glPopMatrix();
        for (int j = 0; j < 10; j++) {
            float x = cx + frand(-6.f, 6.f), z = cz + frand(-6.f, 6.f);
            if (fabsf(x) < TUNNEL_R + 3.f || fabsf(x) > TANK_X - 2 || fabsf(z) > TANK_Z - 2) continue;
            const float* col = PAL[rand() % 10];
            glPushMatrix();
            glTranslatef(x, floorH(x, z) - 0.1f, z);
            glRotatef(frand(0, 360), 0, 1, 0);
            int t = rand() % 10;
            float s = frand(0.9f, 1.9f);
            switch (t) {
                case 0: coralBranching(s, col); break;
                case 1: coralBranching(s * 1.15f, col); break;
                case 2: coralBrain(s * 1.2f, col); break;
                case 3: coralPlate(s, col); break;
                case 4: coralTube(s, col); break;
                case 5: coralBarrel(s, col); break;
                case 6: coralWhip(s, col); break;
                case 7: coralStaghorn(s, col); break;
                case 8: coralStaghorn(s * 1.2f, col); break;
                default: coralTable(s, col); break;
            }
            glPopMatrix();
        }
    }

    // starfish and sea urchins on the sand
    static const float SF[3][3] = {{0.95f, 0.45f, 0.15f}, {0.85f, 0.15f, 0.20f}, {0.95f, 0.75f, 0.35f}};
    for (int i = 0; i < 20; i++) {
        float x, z;
        do { x = frand(-TANK_X + 3, TANK_X - 3); } while (fabsf(x) < XEX);
        z = frand(-TANK_Z + 3, TANK_Z - 3);
        glPushMatrix(); glTranslatef(x, floorH(x, z) + 0.03f, z); glRotatef(frand(0, 360), 0, 1, 0);
        starfish(frand(0.5f, 1.0f), SF[rand() % 3]);
        glPopMatrix();
    }
    for (int i = 0; i < 20; i++) {
        float x, z;
        do { x = frand(-TANK_X + 3, TANK_X - 3); } while (fabsf(x) < XEX);
        z = frand(-TANK_Z + 3, TANK_Z - 3);
        glPushMatrix(); glTranslatef(x, floorH(x, z) + 0.25f, z);
        urchin(frand(0.7f, 1.3f));
        glPopMatrix();
    }
    // treasure chests
    glPushMatrix(); glTranslatef(-19.f, floorH(-19.f, -12.f) - 0.05f, -12.f); glRotatef(35, 0, 1, 0); treasureChest(1.6f); glPopMatrix();
    glPushMatrix(); glTranslatef(24.f, floorH(24.f, 15.f) - 0.05f, 15.f); glRotatef(-120, 0, 1, 0); treasureChest(1.2f); glPopMatrix();
    glEndList();
}

// ------------------------------------------------------------------ SEA FANS (gorgonians)
struct FSeg { float x0, y0, x1, y1; int d; };
static const int FAN_D = 6;
static void fanRec(std::vector<FSeg>& v, float x, float y, float ang, float len, int depth, int d) {
    float x1 = x + cosf(ang) * len, y1 = y + sinf(ang) * len;
    FSeg s = {x, y, x1, y1, d};
    v.push_back(s);
    if (depth == 0) return;
    int n = (depth > 2 && rand() % 3 == 0) ? 3 : 2;
    for (int i = 0; i < n; i++) {
        float off = (n == 2) ? (i == 0 ? -1.f : 1.f) * frand(0.22f, 0.45f) : (i - 1) * frand(0.30f, 0.50f);
        fanRec(v, x1, y1, ang + off + frand(-0.08f, 0.08f), len * frand(0.68f, 0.80f), depth - 1, d + 1);
    }
}
static void buildFans() {
    static const float FC[3][3] = {{0.80f, 0.14f, 0.32f}, {0.60f, 0.25f, 0.78f}, {0.95f, 0.76f, 0.22f}};
    for (int v = 0; v < 3; v++) {
        srand(777 + v * 31);
        std::vector<FSeg> segs;
        fanRec(segs, 0.f, 0.f, PI_F / 2.f, 0.9f, FAN_D, 0);
        const float* c = FC[v];
        fanList[v] = glGenLists(1);
        glNewList(fanList[v], GL_COMPILE);
        glNormal3f(0, 1, 0);
        for (int dd = 0; dd <= FAN_D; dd++) {
            glLineWidth(4.0f - 0.55f * dd);
            float k = 0.65f + 0.07f * dd;
            glColor4f(clampf(c[0] * k, 0, 1), clampf(c[1] * k, 0, 1), clampf(c[2] * k, 0, 1), 1.f);
            glBegin(GL_LINES);
            for (size_t i = 0; i < segs.size(); i++)
                if (segs[i].d == dd) { glVertex3f(segs[i].x0, segs[i].y0, 0); glVertex3f(segs[i].x1, segs[i].y1, 0); }
            glEnd();
        }
        std::vector<V3> tips;
        for (size_t i = 0; i < segs.size(); i++) if (segs[i].d == FAN_D) tips.push_back(V3(segs[i].x1, segs[i].y1, 0));
        glLineWidth(1.0f);
        glColor4f(clampf(c[0] * 1.1f, 0, 1), clampf(c[1] * 1.1f, 0, 1), clampf(c[2] * 1.1f, 0, 1), 0.55f);
        glBegin(GL_LINES);
        for (size_t i = 0; i < tips.size(); i++)
            for (size_t j = i + 1; j < tips.size(); j++) {
                float dx = tips[i].x - tips[j].x, dy = tips[i].y - tips[j].y;
                if (dx * dx + dy * dy < 0.12f * 0.12f * 6.f) { glVertex3f(tips[i].x, tips[i].y, 0); glVertex3f(tips[j].x, tips[j].y, 0); }
            }
        glEnd();
        glLineWidth(1.f);
        glEndList();
    }
}

struct Fan { float x, z, s, yaw, ph; int v; };
static std::vector<Fan> fans;
struct Anem { float x, z, s, ph; int col; };
static std::vector<Anem> anems;
struct Horse { V3 a; float ph; int col; };
static std::vector<Horse> horses;
struct Crab { float x, z, ang, rng, ph, sc; int col; };
static std::vector<Crab> crabs;

static void initReef() {
    int tries = 0;
    while (fans.size() < 34 && tries++ < 500) {
        Fan f;
        f.x = frand(-TANK_X + 4, TANK_X - 4); f.z = frand(-TANK_Z + 4, TANK_Z - 4);
        if (fabsf(f.x) < TUNNEL_R + 4.f) continue;
        f.s = frand(0.9f, 1.7f); f.yaw = frand(0, 360); f.ph = frand(0, 6.28f); f.v = rand() % 3;
        fans.push_back(f);
    }
    tries = 0;
    while (anems.size() < 14 && tries++ < 500) {
        Anem a;
        a.x = frand(-TANK_X + 5, TANK_X - 5); a.z = frand(-TANK_Z + 5, TANK_Z - 5);
        if (fabsf(a.x) < TUNNEL_R + 5.f) continue;
        a.s = frand(0.9f, 1.5f); a.ph = frand(0, 6.28f); a.col = rand() % 3;
        anems.push_back(a);
    }
    tries = 0;
    while (crabs.size() < 16 && tries++ < 500) {
        Crab c;
        c.x = frand(-TANK_X + 5, TANK_X - 5); c.z = frand(-TANK_Z + 5, TANK_Z - 5);
        if (fabsf(c.x) < TUNNEL_R + 4.f) continue;
        c.ang = frand(0, PI_F); c.rng = frand(2.f, 5.f); c.ph = frand(0, 6.28f); c.sc = frand(0.5f, 1.0f); c.col = rand() % 3;
        crabs.push_back(c);
    }
}
static void initHorses() {
    int tries = 0;
    while (horses.size() < 12 && tries++ < 500) {
        Horse h;
        float x = frand(-TANK_X + 8, TANK_X - 8), z = frand(-TANK_Z + 8, TANK_Z - 8);
        if (fabsf(x) < TUNNEL_R + 7.f) continue;
        h.a = V3(x, floorH(x, z) + frand(2.5f, 6.5f), z);
        h.ph = frand(0, 6.28f); h.col = rand() % 4;
        horses.push_back(h);
    }
}

// ---------------------------------------------------------------- TUNNEL
// The glass frame is static; the studs are a separate list so that at night
// they can be drawn as glowing lamps.
static std::vector<V3> studPos;
static void buildTunnel() {
    tunnelList = glGenLists(1);
    glNewList(tunnelList, GL_COMPILE);
    setSpec(0.6f, 60.f);
    glColor3f(0.55f, 0.60f, 0.67f);
    for (int d = 0; d <= 180; d += 30) {                          // long steel beams
        float a = d * PI_F / 180.f;
        glPushMatrix();
        glTranslatef(TUNNEL_R * cosf(a), TUNNEL_Y + TUNNEL_R * sinf(a), -TANK_Z);
        gluCylinder(quad, 0.11, 0.11, 2 * TANK_Z, 6, 1);
        glPopMatrix();
    }
    for (float z = -TANK_Z + 1.f; z <= TANK_Z - 0.9f; z += 4.f)    // ring ribs
        for (int i = 0; i < 60; i++) {
            float a0 = PI_F * i / 60.f, a1 = PI_F * (i + 1) / 60.f;
            float x0 = TUNNEL_R * cosf(a0), y0 = TUNNEL_Y + TUNNEL_R * sinf(a0), x1 = TUNNEL_R * cosf(a1), y1 = TUNNEL_Y + TUNNEL_R * sinf(a1);
            glPushMatrix();
            glTranslatef(x0, y0, z);
            glRotatef(atan2f(y1 - y0, x1 - x0) * 180.f / PI_F, 0, 0, 1);
            glRotatef(90, 0, 1, 0);
            gluCylinder(quad, 0.07, 0.07, sqrtf((x1 - x0) * (x1 - x0) + (y1 - y0) * (y1 - y0)), 5, 1);
            glPopMatrix();
        }
    setSpec(0.2f, 20.f);
    glColor3f(0.10f, 0.15f, 0.22f);
    for (int s = -1; s <= 1; s += 2) {                              // glass-side barrier, waist height for the visitors
        glPushMatrix(); glTranslatef(s * (TUNNEL_R + 0.1f), 0.95f, 0); glScalef(0.6f, 1.9f, 2 * TANK_Z); glutSolidCube(1.0); glPopMatrix();
    }
    glColor3f(0.75f, 0.76f, 0.80f);                                // handrails
    for (int s = -1; s <= 1; s += 2) {
        glPushMatrix(); glTranslatef(s * (TUNNEL_R - 0.5f), 2.1f, -TANK_Z); gluCylinder(quad, 0.05, 0.05, 2 * TANK_Z, 6, 1); glPopMatrix();
    }
    glEndList();

    // studs (one per rib node) - become lamps at night
    studPos.clear();
    for (float z = -TANK_Z + 1.f; z <= TANK_Z - 0.9f; z += 4.f)
        for (int i = 2; i <= 58; i += 2) {
            float a = PI_F * i / 60.f;
            studPos.push_back(V3(TUNNEL_R * cosf(a), TUNNEL_Y + TUNNEL_R * sinf(a), z));
        }
    studList = glGenLists(1);
    glNewList(studList, GL_COMPILE);
    for (size_t i = 0; i < studPos.size(); i++) {
        glPushMatrix(); glTranslatef(studPos[i].x, studPos[i].y, studPos[i].z); glutSolidSphere(0.17, 6, 5); glPopMatrix();
    }
    glEndList();
}

static void buildJellyBell() {
    bellList = glGenLists(1);
    glNewList(bellList, GL_COMPILE);
    const int NL = 8, NS = 20;
    for (int i = 0; i < NL; i++) {
        float a0 = (PI_F / 2) * i / NL, a1 = (PI_F / 2) * (i + 1) / NL;
        glBegin(GL_QUAD_STRIP);
        for (int j = 0; j <= NS; j++) {
            float b = 2 * PI_F * j / NS;
            glVertex3f(cosf(a0) * cosf(b), sinf(a0), cosf(a0) * sinf(b));
            glVertex3f(cosf(a1) * cosf(b), sinf(a1), cosf(a1) * sinf(b));
        }
        glEnd();
    }
    glEndList();
}

// ============================================================== SEAWEED
struct Kelp { float x, z, h, w, ph, g, ca, sa, curl; int type; };
static std::vector<Kelp> kelp;

static void initKelp() {
    auto clump = [](int n, float hmin, float hmax, float w, int type) {
        float cx; do { cx = frand(-TANK_X + 3, TANK_X - 3); } while (fabsf(cx) < TUNNEL_R + 4.f);
        float cz = frand(-TANK_Z + 3, TANK_Z - 3);
        for (int i = 0; i < n; i++) {
            Kelp k;
            k.x = cx + frand(-1.4f, 1.4f); k.z = cz + frand(-1.4f, 1.4f);
            k.h = frand(hmin, hmax); k.w = w * frand(0.8f, 1.2f); k.ph = frand(0, 6.28f); k.g = frand(0, 1);
            float a = frand(0, PI_F); k.ca = cosf(a); k.sa = sinf(a);
            k.curl = frand(-1.f, 1.f); k.type = type;
            kelp.push_back(k);
        }
    };
    for (int i = 0; i < 30; i++) clump(9, 2.0f, 5.0f, 0.12f, 0);
    for (int i = 0; i < 12; i++) clump(5, 12.f, 24.f, 0.55f, 1);
}

static void kelpPos(const Kelp& k, float u, float& px, float& py, float& pz) {
    float base = floorH(k.x, k.z) - 0.1f;
    float amp = (k.type == 1 ? 0.12f : 0.16f) * k.h * u * u;
    float sway = sinf(simT * 1.1f + k.ph + u * 2.5f) * amp + k.curl * u * u * k.h * 0.06f;
    float sw2 = cosf(simT * 0.9f + k.ph * 1.3f + u * 2.f) * amp * 0.5f;
    px = k.x + sway; pz = k.z + sw2; py = base + u * k.h;
}

static void drawKelp() {
    glDisable(GL_TEXTURE_2D);
    setSpec(0.0f, 1.f);
    for (size_t i = 0; i < kelp.size(); i++) {
        const Kelp& k = kelp[i];
        const int N = (k.type == 1) ? 20 : 8;
        float nx = -k.sa, nz = k.ca;
        glBegin(GL_QUAD_STRIP);
        for (int s = 0; s <= N; s++) {
            float u = s / (float)N, px, py, pz;
            kelpPos(k, u, px, py, pz);
            float wd, rip = 0.f;
            if (k.type == 1) {
                float prof = (0.4f + 0.6f * sinf(PI_F * clampf(u * 0.8f + 0.1f, 0.f, 1.f))) * (1.f - 0.55f * u * u * u);
                wd = k.w * prof * (1.f + 0.15f * sinf(u * 26.f + k.ph));
                rip = 0.30f * k.w * sinf(u * 18.f + k.ph + simT * 1.4f) * u;
                glColor3f(0.26f + 0.22f * u + 0.10f * k.g, 0.28f + 0.22f * u + 0.14f * k.g, 0.06f + 0.05f * k.g);
            } else {
                wd = k.w * (1.f - 0.85f * u);
                glColor3f(0.10f + 0.12f * k.g + 0.12f * u, 0.34f + 0.30f * k.g + 0.20f * u, 0.07f + 0.08f * k.g);
            }
            glNormal3f(nx, 0, nz);
            glVertex3f(px - wd * k.ca + nx * rip, py, pz - wd * k.sa + nz * rip);
            glVertex3f(px + wd * k.ca - nx * rip, py, pz + wd * k.sa - nz * rip);
        }
        glEnd();
        if (k.type == 1) {
            glColor3f(0.55f, 0.50f, 0.16f);
            for (int b = 1; b <= 3; b++) {
                float u = 0.2f + 0.2f * b, px, py, pz;
                kelpPos(k, u, px, py, pz);
                glPushMatrix(); glTranslatef(px, py, pz); glutSolidSphere(0.16f + 0.03f * k.g, 8, 6); glPopMatrix();
            }
        }
    }
}

static void drawFans() {
    glEnable(GL_BLEND); glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    setSpec(0.0f, 1.f);
    static const float BC[3][3] = {{0.35f, 0.08f, 0.12f}, {0.25f, 0.12f, 0.32f}, {0.45f, 0.35f, 0.10f}};
    for (size_t i = 0; i < fans.size(); i++) {
        const Fan& f = fans[i];
        glPushMatrix();
        glTranslatef(f.x, floorH(f.x, f.z) - 0.05f, f.z);
        glRotatef(f.yaw, 0, 1, 0);
        glColor3fv(BC[f.v]);
        glPushMatrix(); glScalef(1.f, 0.6f, 1.f); glutSolidSphere(0.2f * f.s, 7, 6); glPopMatrix();
        glRotatef(sinf(simT * 0.9f + f.ph) * 6.f, 1, 0, 0);
        glRotatef(sinf(simT * 0.6f + f.ph * 2.f) * 3.f, 0, 0, 1);
        glScalef(f.s, f.s, f.s);
        glCallList(fanList[f.v]);
        glPopMatrix();
    }
    glLineWidth(1.f);
    glDisable(GL_BLEND);
}

static void drawAnemones() {
    static const float TB[3][3] = {{0.55f, 0.20f, 0.45f}, {0.20f, 0.55f, 0.35f}, {0.80f, 0.40f, 0.15f}};
    static const float TT[3][3] = {{1.00f, 0.60f, 0.90f}, {0.85f, 0.40f, 0.90f}, {1.00f, 0.85f, 0.40f}};
    static const float ringR[3] = {0.12f, 0.32f, 0.50f};
    static const int   ringN[3] = {8, 14, 20};
    setSpec(0.1f, 10.f);
    for (size_t i = 0; i < anems.size(); i++) {
        const Anem& a = anems[i];
        float y0 = floorH(a.x, a.z);
        glPushMatrix(); glTranslatef(a.x, y0 - 0.05f, a.z); glRotatef(-90, 1, 0, 0);
        glColor3f(0.78f, 0.55f, 0.58f);
        gluCylinder(quad, 0.30f * a.s, 0.38f * a.s, 0.55f * a.s, 12, 1);
        glTranslatef(0, 0, 0.55f * a.s);
        glColor3f(0.45f, 0.18f, 0.30f);
        gluDisk(quad, 0, 0.55f * a.s, 14, 1);
        glPopMatrix();
    }
    glDisable(GL_LIGHTING);
    glLineWidth(2.5f);
    float b = lerpf(0.45f, 1.f, day);
    for (size_t i = 0; i < anems.size(); i++) {
        const Anem& a = anems[i];
        float y0 = floorH(a.x, a.z), by = y0 + 0.55f * a.s, L = 0.9f * a.s;
        for (int ring = 0; ring < 3; ring++)
            for (int j = 0; j < ringN[ring]; j++) {
                float ang = (j + 0.5f * ring) * 2.f * PI_F / ringN[ring];
                float bx = a.x + cosf(ang) * ringR[ring] * a.s, bz = a.z + sinf(ang) * ringR[ring] * a.s;
                glBegin(GL_LINE_STRIP);
                for (int q = 0; q <= 4; q++) {
                    float u = q / 4.f;
                    float sw  = sinf(simT * 1.7f + a.ph + j * 0.8f + ring + u * 2.5f) * 0.18f * L * u;
                    float sw2 = cosf(simT * 1.3f + a.ph + j * 0.5f + u * 2.f) * 0.18f * L * u;
                    float out = 0.55f * L * u * u;
                    glColor3f(lerpf(TB[a.col][0], TT[a.col][0], u) * b, lerpf(TB[a.col][1], TT[a.col][1], u) * b, lerpf(TB[a.col][2], TT[a.col][2], u) * b);
                    glVertex3f(bx + cosf(ang) * out + sw, by + L * u * (1.f - 0.25f * u), bz + sinf(ang) * out + sw2);
                }
                glEnd();
            }
    }
    glLineWidth(1.f);
    glEnable(GL_LIGHTING);
}

// ------------------------------------------------------------------ CRABS
static void drawCrabs() {
    static const float CC[3][3] = {{0.85f, 0.25f, 0.15f}, {0.90f, 0.50f, 0.20f}, {0.55f, 0.32f, 0.22f}};
    setSpec(0.2f, 20.f);
    for (size_t i = 0; i < crabs.size(); i++) {
        const Crab& c = crabs[i];
        float t = simT * 0.45f + c.ph;
        float off = sinf(t) * c.rng, dxx = cosf(c.ang), dzz = sinf(c.ang);
        float x = c.x + dxx * off, z = c.z + dzz * off, y = floorH(x, z) + 0.26f * c.sc;
        float step = simT * 9.f + c.ph;
        bool moving = fabsf(cosf(t)) > 0.15f;
        glPushMatrix();
        glTranslatef(x, y, z);
        glRotatef(-c.ang * 180.f / PI_F, 0, 1, 0);
        glScalef(c.sc, c.sc, c.sc);
        const float* col = CC[c.col];
        glColor3fv(col);
        glPushMatrix(); glScalef(0.5f, 0.22f, 0.38f); glutSolidSphere(1.0, 12, 8); glPopMatrix();
        for (int sd = -1; sd <= 1; sd += 2) {
            glColor3f(1, 1, 1);                                           // eye stalks
            glPushMatrix(); glTranslatef(sd * 0.15f, 0.26f, 0.30f); glutSolidSphere(0.06f, 6, 5); glPopMatrix();
            glColor3f(0, 0, 0);
            glPushMatrix(); glTranslatef(sd * 0.15f, 0.27f, 0.35f); glutSolidSphere(0.03f, 5, 4); glPopMatrix();
            glColor3fv(col);                                              // arm + claw
            float open = 18.f + 14.f * sinf(simT * 2.f + c.ph + sd);
            glPushMatrix(); glTranslatef(sd * 0.45f, 0.04f, 0.30f); glutSolidSphere(0.10f, 7, 6);
            glTranslatef(sd * 0.05f, 0.02f, 0.22f);
            glPushMatrix(); glRotatef(sd * open, 0, 1, 0); glScalef(0.09f, 0.07f, 0.20f); glutSolidSphere(1.0, 8, 6); glPopMatrix();
            glPushMatrix(); glRotatef(-sd * open, 0, 1, 0); glScalef(0.07f, 0.06f, 0.18f); glutSolidSphere(1.0, 8, 6); glPopMatrix();
            glPopMatrix();
        }
        glDisable(GL_LIGHTING); glLineWidth(2.f); glColor3f(col[0] * 0.8f, col[1] * 0.8f, col[2] * 0.8f);
        glBegin(GL_LINES);
        for (int sd = -1; sd <= 1; sd += 2)
            for (int l = 0; l < 3; l++) {
                float z0 = 0.18f - 0.16f * l, sw = moving ? sinf(step + l * 2.1f + (sd > 0 ? 0.f : PI_F)) * 0.07f : 0.f;
                glVertex3f(sd * 0.40f, 0.02f, z0);
                glVertex3f(sd * 0.62f, 0.14f, z0 + sw);
                glVertex3f(sd * 0.62f, 0.14f, z0 + sw);
                glVertex3f(sd * 0.82f, -0.20f, z0 + sw * 1.4f);
            }
        glEnd();
        glLineWidth(1.f); glEnable(GL_LIGHTING);
        glPopMatrix();
    }
}

// ============================================================== FISH
struct Species { float size, bodyH, bodyW, speed; float c1[3], c2[3]; bool stripes; float sc[3]; };
static Species SP[12] = {
    {0.9f, 0.75f, 0.22f, 3.2f, {0.10f, 0.30f, 0.95f}, {1.00f, 0.85f, 0.10f}, false, {0, 0, 0}},     // 0 blue tang
    {0.8f, 0.75f, 0.22f, 3.0f, {1.00f, 0.85f, 0.05f}, {1.00f, 0.90f, 0.20f}, false, {0, 0, 0}},     // 1 yellow tang
    {0.55f, 0.62f, 0.20f, 2.6f, {0.85f, 0.85f, 0.35f}, {0.90f, 0.90f, 0.40f}, true, {0.05f, 0.05f, 0.06f}}, // 2 sergeant major
    {0.35f, 0.42f, 0.16f, 3.6f, {1.00f, 0.42f, 0.12f}, {1.00f, 0.55f, 0.20f}, false, {0, 0, 0}},    // 3 anthias
    {1.7f, 0.50f, 0.24f, 2.0f, {1.00f, 0.55f, 0.15f}, {0.10f, 0.75f, 0.55f}, false, {0, 0, 0}},     // 4 parrotfish
    {0.40f, 0.62f, 0.22f, 2.8f, {1.00f, 0.45f, 0.05f}, {1.00f, 0.35f, 0.05f}, true, {0.97f, 0.97f, 0.97f}}, // 5 clownfish
    {0.95f, 1.05f, 0.14f, 2.0f, {0.95f, 0.85f, 0.35f}, {0.20f, 0.40f, 0.90f}, false, {0, 0, 0}},   // 6 angelfish
    {0.28f, 0.40f, 0.14f, 4.2f, {0.75f, 0.82f, 0.90f}, {0.60f, 0.70f, 0.80f}, false, {0, 0, 0}},   // 7 silver sardine
    {2.2f, 0.52f, 0.30f, 1.4f, {0.55f, 0.38f, 0.22f}, {0.45f, 0.30f, 0.18f}, false, {0, 0, 0}},    // 8 grouper
    {0.60f, 0.95f, 0.15f, 2.4f, {1.00f, 0.92f, 0.20f}, {0.10f, 0.10f, 0.12f}, true, {0.05f, 0.05f, 0.06f}}, // 9 butterflyfish
    {0.30f, 0.50f, 0.18f, 3.4f, {0.05f, 0.85f, 1.00f}, {0.20f, 0.45f, 1.00f}, false, {0, 0, 0}},   // 10 electric damsel
    {0.85f, 0.85f, 0.55f, 1.3f, {0.88f, 0.78f, 0.48f}, {0.60f, 0.50f, 0.30f}, false, {0, 0, 0}}    // 11 pufferfish
};

struct Fish { V3 p, v; int sp, grp; float phase, spdMul; };
static std::vector<Fish> fish;

struct Pose { V3 p; float yaw, pitch; };
static Pose pathPose(float t, float cx, float cy, float cz, float a, float b, float w, float ba, float bf) {
    float ang = t * w;
    Pose o;
    o.p = V3(cx + a * cosf(ang), cy + ba * sinf(t * bf), cz + b * sinf(ang));
    V3 v(-a * sinf(ang) * w, ba * bf * cosf(t * bf), b * cosf(ang) * w);
    o.yaw = atan2f(-v.z, v.x) * 180.f / PI_F;
    o.pitch = atan2f(v.y, sqrtf(v.x * v.x + v.z * v.z)) * 180.f / PI_F;
    return o;
}
// local -> world for a pose that is drawn with glRotatef(yaw,Y) then glRotatef(pitch,Z)
static V3 poseXform(const Pose& s, float lx, float ly, float lz, float sc) {
    float ph = s.pitch * PI_F / 180.f, th = s.yaw * PI_F / 180.f;
    float x = lx * sc, y = ly * sc, z = lz * sc;
    float x1 = x * cosf(ph) - y * sinf(ph), y1 = x * sinf(ph) + y * cosf(ph);
    return V3(s.p.x + x1 * cosf(th) + z * sinf(th), s.p.y + y1, s.p.z - x1 * sinf(th) + z * cosf(th));
}

// All big animals swim above the (bigger) glass tunnel, whose crown is at y ~ 7.7.
static const int NSHARK = 3, NRAY = 3, NTURTLE = 4, NMERMAID = 2, NDIVER = 4, NOCTO = 2;
static Pose sharkPoseK(int k, float t) {
    if (k == 0) return pathPose(t, 4, 12, -2, 30, 22, -0.16f, 1.2f, 0.4f);          // great white
    if (k == 1) return pathPose(t + 7.f, -8, 10.8f, 6, 26, 18, 0.22f, 0.8f, 0.7f);  // reef shark
    return pathPose(t + 13.f, 10, 17.f, -6, 32, 18, 0.09f, 1.5f, 0.35f);            // hammerhead
}
static Pose rayPoseK(int k, float t) {
    if (k == 0) return pathPose(t, 0, 18, 0, 28, 20, 0.12f, 1.5f, 0.5f);
    if (k == 1) return pathPose(t + 4.f, 10, 20, 6, 22, 16, -0.15f, 1.0f, 0.6f);
    return pathPose(t + 9.f, -6, 22.5f, -4, 25, 14, 0.10f, 1.2f, 0.4f);
}
static Pose turtlePoseK(int k, float t) {
    if (k == 0) return pathPose(t, -10, 10.5f, 6, 22, 14, 0.10f, 1.0f, 0.6f);
    if (k == 1) return pathPose(t + 5.f, 14, 11.5f, -8, 16, 12, -0.12f, 0.8f, 0.5f);
    if (k == 2) return pathPose(t + 9.f, -18, 13.f, -4, 20, 16, -0.09f, 1.0f, 0.55f);
    return pathPose(t + 14.f, 20, 10.f, 12, 14, 10, 0.13f, 0.7f, 0.5f);
}
static Pose mermaidPoseK(int k, float t) {
    if (k == 0) return pathPose(t + 20.f, 2, 12.5f, 4, 20, 13, 0.13f, 2.5f, 0.45f);
    return pathPose(t + 9.f, -6, 16.f, -3, 26, 15, -0.11f, 2.0f, 0.5f);
}
static Pose diverPoseK(int k, float t) {
    if (k == 0) return pathPose(t, 10, 12.5f, -4, 22, 16, -0.07f, 2.0f, 0.3f);
    if (k == 1) return pathPose(t + 9.f, -12, 12.f, 6, 24, 14, 0.06f, 2.0f, 0.35f);
    if (k == 2) return pathPose(t + 18.f, 0, 15.f, -8, 28, 12, -0.05f, 1.5f, 0.3f);
    return pathPose(t + 30.f, 18, 12.f, 10, 18, 12, 0.08f, 1.8f, 0.4f);
}
static Pose octoPoseK(int k, float t) {
    if (k == 0) return pathPose(t, -26, 9.f, 0, 9, 16, 0.15f, 2.5f, 0.35f);
    return pathPose(t + 8.f, 26, 11.f, -6, 10, 14, -0.12f, 2.0f, 0.3f);
}
static Pose snakePoseK(int k, float t) {
    if (k == 0) return pathPose(t + 10.f, 6, 12.5f, -2, 18, 12, 0.10f, 2.2f, 0.4f);
    if (k == 1) return pathPose(t + 3.f, -24, 0, 2, 12, 20, -0.15f, 0.f, 0.f);    // crawls on the sand
    return pathPose(t + 25.f, -12, 12.5f, -8, 16, 14, -0.12f, 2.0f, 0.5f);
}

static void addSchool(int sp, int count, int grp) {
    float cx = frand(-30, 30), cz = frand(-24, 24), cy = frand(11, 24);
    if (fabsf(cx) < TUNNEL_R + 6.f) cx += (cx < 0 ? -1.f : 1.f) * (TUNNEL_R + 8.f);
    for (int i = 0; i < count; i++) {
        Fish f;
        f.p = V3(cx + frand(-4, 4), cy + frand(-3, 3), cz + frand(-4, 4));
        f.v = V3(frand(-1, 1), frand(-0.2f, 0.2f), frand(-1, 1)) * SP[sp].speed;
        f.sp = sp; f.grp = grp; f.phase = frand(0, 6.28f); f.spdMul = frand(0.85f, 1.15f);
        fish.push_back(f);
    }
}
static void initFish() {
    addSchool(0, 14, 0); addSchool(0, 10, 1); addSchool(0, 12, 17);
    addSchool(1, 16, 2); addSchool(1, 12, 18);
    addSchool(2, 18, 3); addSchool(2, 14, 19);
    addSchool(3, 30, 4); addSchool(3, 26, 5); addSchool(3, 26, 20);
    addSchool(4, 5, 6);  addSchool(4, 4, 23);
    addSchool(5, 8, 7);  addSchool(5, 7, 12);              // clownfish (hover around anemones)
    addSchool(6, 8, 8);  addSchool(6, 6, 21);              // angelfish
    addSchool(7, 40, 9); addSchool(7, 32, 10); addSchool(7, 36, 22);   // silver sardine bait balls
    addSchool(8, 3, 11); addSchool(8, 2, 24);              // groupers
    addSchool(9, 14, 13); addSchool(9, 12, 25);            // butterflyfish
    addSchool(10, 28, 14); addSchool(10, 22, 15);          // electric damsels
    addSchool(11, 4, 16);                                  // pufferfish
}

static void updateFish(float dt) {
    V3 sharks[NSHARK];
    for (int k = 0; k < NSHARK; k++) sharks[k] = sharkPoseK(k, simT).p;
    float spd = lerpf(0.45f, 1.f, day);   // fish slow down at night
    const float tyTop = TUNNEL_Y + TUNNEL_R + 2.5f;
    for (size_t i = 0; i < fish.size(); i++) {
        Fish& f = fish[i];
        const Species& d = SP[f.sp];
        V3 coh, ali, sep; int n = 0;
        for (size_t j = 0; j < fish.size(); j++) {
            if (j == i || fish[j].grp != f.grp) continue;
            V3 dl = fish[j].p - f.p;
            float d2 = dl.x * dl.x + dl.y * dl.y + dl.z * dl.z;
            if (d2 < 81.f) {
                coh += fish[j].p; ali += fish[j].v; n++;
                if (d2 < d.size * d.size * 5.f + 0.2f) sep -= dl * (1.f / (d2 + 0.05f));
            }
        }
        V3 acc;
        if (n) {
            coh = coh * (1.f / n) - f.p; ali = ali * (1.f / n) - f.v;
            acc += coh * 0.35f; acc += ali * 0.8f;
        }
        acc += sep * 1.6f;
        float m = 7.f, minY = floorH(f.p.x, f.p.z) + 2.0f, maxY = WATER_H - 3.f;
        if (f.p.x > TANK_X - m) acc.x -= (f.p.x - (TANK_X - m)) * 0.9f;
        if (f.p.x < -TANK_X + m) acc.x += ((-TANK_X + m) - f.p.x) * 0.9f;
        if (f.p.z > TANK_Z - m) acc.z -= (f.p.z - (TANK_Z - m)) * 0.9f;
        if (f.p.z < -TANK_Z + m) acc.z += ((-TANK_Z + m) - f.p.z) * 0.9f;
        if (f.p.y > maxY) acc.y -= (f.p.y - maxY) * 1.5f;
        if (f.p.y < minY) acc.y += (minY - f.p.y) * 1.5f;
        // stay off the glass tunnel
        if (fabsf(f.p.x) < TUNNEL_CLEAR && f.p.y < tyTop) {
            acc.y += (tyTop - f.p.y) * 1.5f;
            acc.x += (f.p.x < 0 ? -1.f : 1.f) * (TUNNEL_CLEAR - fabsf(f.p.x)) * 0.5f;
        }
        for (int k = 0; k < NSHARK; k++) {
            V3 ds = f.p - sharks[k]; float dist = ds.len() + 0.01f;
            if (dist < 12.f) acc += ds * ((12.f - dist) / dist * 1.2f);
        }
        if (f.sp == 5 && !anems.empty()) {
            const Anem& a = anems[f.grp % anems.size()];
            V3 tgt(a.x, floorH(a.x, a.z) + 2.4f, a.z);
            acc += (tgt - f.p) * 1.0f;
        }
        acc += V3(sinf(simT * 0.7f + f.phase * 3.f), sinf(simT * 0.5f + f.phase) * 0.3f, cosf(simT * 0.6f + f.phase * 2.f)) * 0.8f;

        f.v += acc * dt;
        float sp = f.v.len();
        float maxS = d.speed * spd * f.spdMul, minS = maxS * 0.5f;
        if (sp > maxS) f.v = f.v * (maxS / sp);
        else if (sp < minS && sp > 0.0001f) f.v = f.v * (minS / sp);
        f.p += f.v * dt;
        f.phase += dt * (4.f + sp * 1.6f);
    }
}

static void drawFish(const Fish& f) {
    const Species& d = SP[f.sp];
    float yawd = atan2f(-f.v.z, f.v.x) * 180.f / PI_F;
    float pit = atan2f(f.v.y, sqrtf(f.v.x * f.v.x + f.v.z * f.v.z)) * 180.f / PI_F;
    float bh = d.bodyH, bw = d.bodyW;
    const float fs = d.size * FISH_K;                    // real-world size (reef fish are small next to people)
    glPushMatrix();
    glTranslatef(f.p.x, f.p.y, f.p.z);
    glRotatef(yawd, 0, 1, 0);
    glRotatef(pit, 0, 0, 1);
    glScalef(fs, fs, fs);

    glColor3fv(d.c1);
    glPushMatrix(); glScalef(1.0f, bh, bw); glutSolidSphere(1.0, 12, 8); glPopMatrix();

    if (f.sp == 11) {                                   // puffer spikes / spots
        glColor3fv(d.c2);
        for (int k = 0; k < 6; k++) { glPushMatrix(); glTranslatef(-0.5f + k * 0.2f, bh * 0.8f, ((k % 2) ? 1 : -1) * bw * 0.5f); glutSolidSphere(0.06, 5, 4); glPopMatrix(); }
    }
    if (d.stripes) {
        glColor3fv(d.sc);
        for (int k = -1; k <= 1; k++) {
            float x0 = k * 0.42f, r = sqrtf(1.f - x0 * x0);
            glPushMatrix(); glTranslatef(x0, 0, 0);
            glScalef(0.07f, bh * r + 0.02f, bw * r + 0.02f);
            glutSolidSphere(1.0, 8, 8); glPopMatrix();
        }
    }
    for (int s = -1; s <= 1; s += 2) {
        glColor3f(1, 1, 1);
        glPushMatrix(); glTranslatef(0.62f, bh * 0.25f, s * 0.75f * bw); glutSolidSphere(0.09, 6, 6); glPopMatrix();
        glColor3f(0, 0, 0);
        glPushMatrix(); glTranslatef(0.64f, bh * 0.25f, s * (0.75f * bw + 0.06f)); glutSolidSphere(0.05, 5, 5); glPopMatrix();
    }
    glColor3fv(d.c2);
    glNormal3f(0, 0, 1);
    glBegin(GL_TRIANGLES);
    glVertex3f(0.45f, bh * 0.85f, 0); glVertex3f(-0.45f, bh * 0.85f, 0); glVertex3f(-0.3f, bh * 1.4f, 0);
    glVertex3f(0.3f, -bh * 0.85f, 0); glVertex3f(-0.3f, -bh * 0.85f, 0); glVertex3f(-0.2f, -bh * 1.2f, 0);
    glEnd();
    glPushMatrix();
    glTranslatef(-0.95f, 0, 0);
    glRotatef(sinf(f.phase) * 22.f, 0, 1, 0);
    glBegin(GL_TRIANGLES);
    glVertex3f(0, 0.05f, 0); glVertex3f(-0.7f, bh * 1.1f, 0); glVertex3f(-0.55f, 0, 0);
    glVertex3f(0, -0.05f, 0); glVertex3f(-0.55f, 0, 0); glVertex3f(-0.7f, -bh * 1.1f, 0);
    glEnd();
    glPopMatrix();
    glPopMatrix();
}

// ======================================================= BIG CREATURES
static void drawRay(const Pose& s, float tsh, float sc) {
    float T = simT + tsh;
    float flap = sinf(T * 1.8f);
    glPushMatrix();
    glTranslatef(s.p.x, s.p.y, s.p.z);
    glRotatef(s.yaw, 0, 1, 0); glRotatef(s.pitch, 0, 0, 1);
    glScalef(1.6f * sc, 1.6f * sc, 1.6f * sc);
    glColor3f(0.72f, 0.76f, 0.82f);
    static const float ox[5] = {2.0f, 0.9f, -0.2f, -1.0f, -1.8f};
    static const float oz[5] = {0.0f, 1.6f, 3.3f, 1.8f, 0.0f};
    glNormal3f(0, 1, 0);
    for (int side = -1; side <= 1; side += 2) {
        glBegin(GL_TRIANGLE_FAN);
        glVertex3f(0, 0.2f, 0);
        for (int k = 0; k < 5; k++)
            glVertex3f(ox[k], flap * 0.5f * (oz[k] * oz[k]) / 10.9f, side * oz[k]);
        glEnd();
    }
    glPushMatrix(); glScalef(1.2f, 0.28f, 0.6f); glutSolidSphere(1.0, 14, 10); glPopMatrix();
    glBegin(GL_TRIANGLES);
    glVertex3f(-1.7f, 0.05f, 0.1f); glVertex3f(-1.7f, 0.05f, -0.1f); glVertex3f(-6.5f, flap * 0.3f + sinf(T * 2) * 0.2f, 0);
    glEnd();
    glColor3f(0.05f, 0.05f, 0.05f);
    for (int sd = -1; sd <= 1; sd += 2) { glPushMatrix(); glTranslatef(1.2f, 0.22f, sd * 0.35f); glutSolidSphere(0.06, 6, 6); glPopMatrix(); }
    glPopMatrix();
}

static void drawShark(const Pose& s, float sc, int kind, float ph) {
    float wag = sinf(simT * 2.5f + ph) * 10.f;
    float top[3], bel[3], tip[3];
    if (kind == 1)      { top[0] = 0.45f; top[1] = 0.42f; top[2] = 0.38f; bel[0] = 0.92f; bel[1] = 0.92f; bel[2] = 0.90f; }
    else if (kind == 2) { top[0] = 0.52f; top[1] = 0.50f; top[2] = 0.46f; bel[0] = 0.88f; bel[1] = 0.88f; bel[2] = 0.84f; }
    else                { top[0] = 0.48f; top[1] = 0.53f; top[2] = 0.58f; bel[0] = 0.90f; bel[1] = 0.92f; bel[2] = 0.95f; }
    for (int i = 0; i < 3; i++) tip[i] = (kind == 1) ? 0.97f : top[i];
    float hl = (kind == 2) ? 2.3f : 2.6f, hx = (kind == 2) ? 1.0f : 1.2f;

    glPushMatrix();
    glTranslatef(s.p.x, s.p.y, s.p.z);
    glRotatef(s.yaw, 0, 1, 0); glRotatef(s.pitch, 0, 0, 1);
    glScalef(sc, sc, sc);
    glColor3fv(bel);
    glPushMatrix(); glTranslatef(hx, -0.14f, 0); glScalef(hl - 0.02f, 0.85f, 0.8f); glutSolidSphere(1.0, 20, 14); glPopMatrix();
    glColor3fv(top);
    glPushMatrix(); glTranslatef(hx, 0, 0); glScalef(hl, 0.85f, 0.8f); glutSolidSphere(1.0, 20, 14); glPopMatrix();
    glNormal3f(0, 0, 1);
    glBegin(GL_TRIANGLES);
    glVertex3f(1.8f, 0.75f, 0); glVertex3f(0.2f, 0.8f, 0); glColor3fv(tip); glVertex3f(0.5f, 2.0f, 0); glColor3fv(top);
    for (int sd = -1; sd <= 1; sd += 2) {
        glVertex3f(1.8f, -0.4f, sd * 0.6f); glVertex3f(0.6f, -0.4f, sd * 0.6f); glColor3fv(tip); glVertex3f(0.2f, -1.0f, sd * 2.2f); glColor3fv(top);
    }
    glEnd();
    glColor3f(0, 0, 0);
    if (kind == 2) {
        glColor3fv(top);
        glPushMatrix(); glTranslatef(3.45f, -0.02f, 0); glScalef(0.42f, 0.13f, 1.1f); glutSolidSphere(1.0, 14, 10); glPopMatrix();
        glColor3f(0, 0, 0);
        for (int sd = -1; sd <= 1; sd += 2) { glPushMatrix(); glTranslatef(3.62f, 0.05f, sd * 1.02f); glutSolidSphere(0.1, 6, 6); glPopMatrix(); }
    } else {
        for (int sd = -1; sd <= 1; sd += 2) { glPushMatrix(); glTranslatef(3.0f, 0.25f, sd * 0.57f); glutSolidSphere(0.1, 6, 6); glPopMatrix(); }
    }
    glColor3fv(top);
    glPushMatrix();
    glTranslatef(-0.5f, 0, 0); glRotatef(wag * 0.4f, 0, 1, 0);
    glPushMatrix(); glTranslatef(-1.2f, 0, 0); glScalef(2.0f, 0.65f, 0.58f); glutSolidSphere(1.0, 16, 12); glPopMatrix();
    glTranslatef(-2.6f, 0, 0); glRotatef(wag, 0, 1, 0);
    glPushMatrix(); glTranslatef(-0.8f, 0, 0); glScalef(1.6f, 0.35f, 0.3f); glutSolidSphere(1.0, 14, 10); glPopMatrix();
    glNormal3f(0, 0, 1);
    glBegin(GL_TRIANGLES);
    glVertex3f(-1.2f, 0.05f, 0); glColor3fv(tip); glVertex3f(-2.6f, 1.6f, 0); glColor3fv(top); glVertex3f(-2.0f, 0.0f, 0);
    glVertex3f(-1.2f, -0.05f, 0); glVertex3f(-2.0f, 0.0f, 0); glVertex3f(-2.5f, -0.9f, 0);
    glEnd();
    glPopMatrix();
    glPopMatrix();
}

static void drawTurtle(const Pose& s, float sc, float tsh) {
    float flap = sinf((simT + tsh) * 1.5f) * 25.f;
    glPushMatrix();
    glTranslatef(s.p.x, s.p.y, s.p.z);
    glRotatef(s.yaw, 0, 1, 0); glRotatef(s.pitch * 0.5f, 0, 0, 1);
    glScalef(1.5f * sc, 1.5f * sc, 1.5f * sc);
    glColor3f(0.42f, 0.30f, 0.14f);
    glPushMatrix(); glScalef(1.3f, 0.55f, 1.0f); glutSolidSphere(1.0, 18, 12); glPopMatrix();
    glColor3f(0.85f, 0.80f, 0.55f);
    glPushMatrix(); glTranslatef(0, -0.15f, 0); glScalef(1.22f, 0.4f, 0.92f); glutSolidSphere(1.0, 14, 10); glPopMatrix();
    glColor3f(0.58f, 0.42f, 0.18f);
    for (int ix = -1; ix <= 1; ix++)
        for (int iz = -1; iz <= 1; iz++) {
            float x = ix * 0.55f, z = iz * 0.4f;
            float y = 0.55f * sqrtf(fmaxf(0.f, 1.f - (x / 1.3f) * (x / 1.3f) - z * z));
            glPushMatrix(); glTranslatef(x, y * 0.93f, z); glScalef(0.38f, 0.14f, 0.34f); glutSolidSphere(1.0, 8, 6); glPopMatrix();
        }
    glColor3f(0.55f, 0.55f, 0.30f);
    glPushMatrix(); glTranslatef(1.6f, 0.12f, 0); glScalef(0.5f, 0.32f, 0.32f); glutSolidSphere(1.0, 12, 10); glPopMatrix();
    glColor3f(0, 0, 0);
    for (int sd = -1; sd <= 1; sd += 2) { glPushMatrix(); glTranslatef(1.85f, 0.25f, sd * 0.2f); glutSolidSphere(0.05, 5, 5); glPopMatrix(); }
    glColor3f(0.50f, 0.50f, 0.28f);
    for (int sd = -1; sd <= 1; sd += 2) {
        glPushMatrix(); glTranslatef(0.8f, -0.05f, sd * 0.85f); glRotatef(-sd * flap, 1, 0, 0);
        glTranslatef(0, 0, sd * 0.9f); glScalef(0.35f, 0.07f, 0.9f); glutSolidSphere(1.0, 10, 8); glPopMatrix();
        glPushMatrix(); glTranslatef(-1.0f, -0.05f, sd * 0.55f); glRotatef(-sd * flap * 0.6f, 1, 0, 0);
        glTranslatef(0, 0, sd * 0.35f); glScalef(0.28f, 0.06f, 0.4f); glutSolidSphere(1.0, 8, 6); glPopMatrix();
    }
    glPopMatrix();
}

// ------------------------------------------------------------- OCTOPUS
static void drawOctopus(int k) {
    Pose s = octoPoseK(k, simT);
    static const float OC[2][3] = {{0.85f, 0.28f, 0.20f}, {0.55f, 0.25f, 0.70f}};
    const float* c = OC[k];
    float pulse = sinf(simT * 2.4f + k);
    glPushMatrix();
    glTranslatef(s.p.x, s.p.y, s.p.z);
    glRotatef(s.yaw, 0, 1, 0); glRotatef(s.pitch, 0, 0, 1);
    glScalef(1.5f, 1.5f, 1.5f);
    tint(c, 1.0f);
    glPushMatrix(); glTranslatef(0.45f, 0.1f, 0); glScalef(0.95f * (1 - 0.06f * pulse), 0.62f, 0.62f * (1 + 0.08f * pulse)); glutSolidSphere(1.0, 16, 12); glPopMatrix();
    tint(c, 0.8f);
    glPushMatrix(); glTranslatef(-0.15f, 0.05f, 0); glScalef(0.55f, 0.45f, 0.5f); glutSolidSphere(1.0, 12, 10); glPopMatrix();
    for (int sd = -1; sd <= 1; sd += 2) {
        glColor3f(0.95f, 0.85f, 0.4f);
        glPushMatrix(); glTranslatef(0.05f, 0.18f, sd * 0.36f); glutSolidSphere(0.12f, 8, 6); glPopMatrix();
        glColor3f(0, 0, 0);
        glPushMatrix(); glTranslatef(0.12f, 0.19f, sd * 0.41f); glScalef(0.5f, 0.9f, 0.3f); glutSolidSphere(0.07f, 6, 5); glPopMatrix();
    }
    for (int a = 0; a < 8; a++) {                                  // eight wavy arms
        float ang = a * 2.f * PI_F / 8.f;
        for (int j = 0; j < 11; j++) {
            float u = j / 10.f;
            float rad = 0.12f + 0.38f * u + 0.10f * pulse * u;
            float wv = 0.16f * sinf(simT * 3.f - j * 0.7f + a * 1.3f) * u * 2.f;
            float x = -0.35f - j * 0.28f;
            float y = -0.05f + rad * cosf(ang) + wv, z = rad * sinf(ang) + 0.6f * wv * cosf(a + simT);
            tint(c, (j % 3 == 0) ? 1.15f : 0.95f);
            glPushMatrix(); glTranslatef(x, y, z); glutSolidSphere(0.17f * (1.f - 0.82f * u) + 0.02f, 7, 6); glPopMatrix();
        }
    }
    glPopMatrix();
}

// ------------------------------------------------------------- SEA SNAKES
static void drawSeaSnake(const Pose& s, bool onFloor, float sc, float ph, const float* bandA, const float* bandB) {
    const int N = 34;
    const float seg = 0.2f * sc, lam = 2.8f * sc;
    float th = s.yaw * PI_F / 180.f, pit = s.pitch * PI_F / 180.f;
    float ct = cosf(th), st = sinf(th);
    float hy = onFloor ? floorH(s.p.x, s.p.z) + 0.22f * sc : s.p.y;
    for (int i = 0; i < N; i++) {
        float t = i / (float)(N - 1);
        float sd = i * seg;
        float lx = -sd;
        float lz = (0.10f + 0.40f * t) * sc * sinf(2.f * PI_F * sd / lam - 4.0f * simT + ph);
        float wx = s.p.x + ct * lx + st * lz;
        float wz = s.p.z - st * lx + ct * lz;
        float wy = onFloor ? floorH(wx, wz) + 0.22f * sc : hy - sd * sinf(pit) + 0.08f * sc * sinf(sd * 2.f - simT * 3.f + ph);
        float r = sc * (0.04f + 0.14f * sinf(PI_F * powf(t, 0.55f)) * (1.f - 0.3f * t));
        if (i < 3) r = 0.11f * sc;
        if (((i / 2) % 2) == 0) glColor3fv(bandA); else glColor3fv(bandB);
        if (i < 3) glColor3f(0.08f, 0.08f, 0.10f);
        glPushMatrix(); glTranslatef(wx, wy, wz); glutSolidSphere(r, 8, 6); glPopMatrix();
        if (i == 0) {
            for (int sdd = -1; sdd <= 1; sdd += 2) {
                glColor3f(0.95f, 0.95f, 0.8f);
                glPushMatrix();
                glTranslatef(wx + ct * 0.05f * sc + st * sdd * 0.085f * sc, wy + 0.05f * sc, wz - st * 0.05f * sc + ct * sdd * 0.085f * sc);
                glutSolidSphere(0.03f * sc, 5, 4);
                glPopMatrix();
            }
        }
    }
}

// ------------------------------------------------------------- SEAHORSES
static void drawSeahorses() {
    static const float HC[4][3] = {{1.0f, 0.72f, 0.12f}, {1.0f, 0.48f, 0.58f}, {0.95f, 0.34f, 0.14f}, {0.65f, 0.40f, 0.85f}};
    static const float SH[12][3] = {
        {0.02f, 1.02f, 0.17f}, {-0.04f, 0.82f, 0.15f}, {-0.07f, 0.58f, 0.21f}, {0.0f, 0.30f, 0.23f},
        {-0.05f, 0.04f, 0.15f}, {-0.12f, -0.18f, 0.12f}, {-0.26f, -0.36f, 0.10f}, {-0.43f, -0.43f, 0.082f},
        {-0.56f, -0.33f, 0.066f}, {-0.57f, -0.18f, 0.054f}, {-0.47f, -0.09f, 0.044f}, {-0.37f, -0.14f, 0.036f}};
    float t = simT;
    for (size_t hi = 0; hi < horses.size(); hi++) {
        const Horse& h = horses[hi];
        float ph = h.ph;
        float px = h.a.x + sinf(t * 0.30f + ph) * 1.6f, py = h.a.y + sinf(t * 0.7f + ph) * 0.45f, pz = h.a.z + cosf(t * 0.25f + ph) * 1.6f;
        float vx = cosf(t * 0.30f + ph) * 0.30f * 1.6f, vz = -sinf(t * 0.25f + ph) * 0.25f * 1.6f;
        float yaw = atan2f(-vz, vx) * 180.f / PI_F;
        const float* c = HC[h.col];
        glPushMatrix();
        glTranslatef(px, py, pz);
        glRotatef(yaw, 0, 1, 0);
        glRotatef(6.f * sinf(t * 0.9f + ph), 0, 0, 1);
        glScalef(1.7f, 1.7f, 1.7f);
        float X[12], Y[12], R[12];
        for (int i = 0; i < 12; i++) {
            X[i] = SH[i][0]; Y[i] = SH[i][1]; R[i] = SH[i][2];
            if (i >= 5) { float w = (i - 4) * 0.025f * sinf(t * 2.2f + ph + i * 0.6f); X[i] += w; Y[i] += w * 0.5f; }
        }
        for (int i = 0; i < 11; i++)
            for (int k = 0; k < 3; k++) {
                float u = k / 3.f;
                bool band = ((i * 3 + k) % 4) < 2;
                tint(c, band ? 1.f : 0.72f);
                glPushMatrix();
                glTranslatef(lerpf(X[i], X[i + 1], u), lerpf(Y[i], Y[i + 1], u), 0);
                glutSolidSphere(lerpf(R[i], R[i + 1], u), 10, 8);
                glPopMatrix();
            }
        tint(c, 0.8f);
        glPushMatrix(); glTranslatef(X[11], Y[11], 0); glutSolidSphere(R[11], 6, 5); glPopMatrix();
        tint(c, 1.15f);
        glPushMatrix(); glTranslatef(0.12f, 0.42f, 0); glutSolidSphere(0.17f, 10, 8); glPopMatrix();
        tint(c, 1.0f);
        glPushMatrix(); glTranslatef(0.12f, 1.02f, 0); glRotatef(90, 0, 1, 0); gluCylinder(quad, 0.07f, 0.045f, 0.30f, 8, 1); glPopMatrix();
        glPushMatrix(); glTranslatef(0.42f, 1.02f, 0); glutSolidSphere(0.05f, 6, 5); glPopMatrix();
        tint(c, 0.7f);
        glPushMatrix(); glTranslatef(-0.03f, 1.15f, 0); glRotatef(-90, 1, 0, 0); gluCylinder(quad, 0.05f, 0.0f, 0.15f, 6, 1); glPopMatrix();
        for (int sd = -1; sd <= 1; sd += 2) {
            glColor3f(1, 1, 1);
            glPushMatrix(); glTranslatef(0.09f, 1.08f, sd * 0.12f); glutSolidSphere(0.045f, 6, 5); glPopMatrix();
            glColor3f(0, 0, 0);
            glPushMatrix(); glTranslatef(0.12f, 1.08f, sd * 0.145f); glutSolidSphere(0.025f, 5, 4); glPopMatrix();
        }
        float fl = 0.04f * sinf(t * 20.f + ph);
        tint(c, 1.25f);
        glNormal3f(0, 0, 1);
        glBegin(GL_TRIANGLES);
        glVertex3f(-0.14f, 0.80f, 0); glVertex3f(-0.14f, 0.40f, 0); glVertex3f(-0.34f + fl, 0.60f, 0);
        glEnd();
        glPopMatrix();
    }
}

// ----------------------------------------------------------- SCUBA DIVERS
static void drawDiver(int k) {
    Pose s = diverPoseK(k, simT);
    float kick = simT * 3.0f + k * 1.7f;
    static const float ACC[4][3] = {{0.95f, 0.75f, 0.05f}, {0.10f, 0.85f, 0.95f}, {1.00f, 0.35f, 0.12f}, {0.55f, 0.95f, 0.20f}};
    static const float SUIT[4][3] = {{0.08f, 0.09f, 0.12f}, {0.10f, 0.12f, 0.30f}, {0.12f, 0.12f, 0.12f}, {0.06f, 0.20f, 0.16f}};
    const float* suit = SUIT[k]; const float* accent = ACC[k];
    const float skin[3] = {0.92f, 0.72f, 0.58f};
    glPushMatrix();
    glTranslatef(s.p.x, s.p.y, s.p.z);
    glRotatef(s.yaw, 0, 1, 0); glRotatef(s.pitch, 0, 0, 1);
    glScalef(1.5f, 1.5f, 1.5f);

    glColor3fv(suit);
    glPushMatrix(); glTranslatef(-0.5f, 0, 0); glRotatef(90, 0, 1, 0); gluCylinder(quad, 0.21f, 0.23f, 1.0f, 12, 1); glPopMatrix();
    glPushMatrix(); glTranslatef(0.5f, 0, 0); glScalef(0.6f, 1.0f, 1.2f); glutSolidSphere(0.24f, 12, 10); glPopMatrix();
    glPushMatrix(); glTranslatef(-0.5f, 0, 0); glutSolidSphere(0.21f, 12, 10); glPopMatrix();
    glColor3fv(accent);
    glPushMatrix(); glTranslatef(0.15f, 0, 0); glRotatef(90, 0, 1, 0); gluCylinder(quad, 0.235f, 0.235f, 0.08f, 12, 1); glPopMatrix();
    glColor3f(0.85f, 0.25f, 0.10f);
    glPushMatrix(); glTranslatef(0.0f, 0.2f, 0); glScalef(0.7f, 0.15f, 0.3f); glutSolidSphere(1.0, 12, 8); glPopMatrix();

    for (int sd = -1; sd <= 1; sd += 2) {
        glColor3f(0.80f, 0.82f, 0.85f);
        glPushMatrix(); glTranslatef(-0.40f, 0.34f, sd * 0.13f); glRotatef(90, 0, 1, 0); gluCylinder(quad, 0.10f, 0.10f, 0.85f, 12, 1); glPopMatrix();
        glPushMatrix(); glTranslatef(-0.40f, 0.34f, sd * 0.13f); glutSolidSphere(0.10f, 10, 8); glPopMatrix();
        glPushMatrix(); glTranslatef(0.45f, 0.34f, sd * 0.13f); glutSolidSphere(0.10f, 10, 8); glPopMatrix();
        glColor3fv(accent);
        glPushMatrix(); glTranslatef(0.0f, 0.34f, sd * 0.13f); glRotatef(90, 0, 1, 0); gluCylinder(quad, 0.105f, 0.105f, 0.07f, 12, 1); glPopMatrix();
    }
    glColor3f(0.9f, 0.7f, 0.1f);
    glPushMatrix(); glTranslatef(0.5f, 0.42f, 0); glutSolidSphere(0.05f, 6, 6); glPopMatrix();

    glColor3fv(suit);
    glPushMatrix(); glTranslatef(0.90f, 0.0f, 0); glutSolidSphere(0.185f, 12, 10); glPopMatrix();
    glColor3fv(skin);
    glPushMatrix(); glTranslatef(0.98f, -0.02f, 0); glutSolidSphere(0.12f, 10, 8); glPopMatrix();
    glColor3f(0.05f, 0.05f, 0.07f);
    glPushMatrix(); glTranslatef(1.04f, 0.02f, 0); glScalef(0.07f, 0.10f, 0.15f); glutSolidSphere(1.0, 10, 8); glPopMatrix();
    glColor3f(0.50f, 0.85f, 1.0f);
    glPushMatrix(); glTranslatef(1.08f, 0.02f, 0); glScalef(0.035f, 0.075f, 0.12f); glutSolidSphere(1.0, 10, 8); glPopMatrix();
    glColor3fv(accent);
    glPushMatrix(); glTranslatef(1.05f, -0.12f, 0); glutSolidSphere(0.04f, 6, 6); glPopMatrix();
    glDisable(GL_LIGHTING); glLineWidth(2.f); glColor3f(0.05f, 0.05f, 0.05f);
    glBegin(GL_LINE_STRIP);
    glVertex3f(1.05f, -0.12f, 0); glVertex3f(0.85f, -0.22f, 0.18f); glVertex3f(0.6f, 0.1f, 0.2f); glVertex3f(0.5f, 0.42f, 0);
    glEnd();
    glLineWidth(1.f);
    glColor3f(1.0f, 0.97f, 0.80f);                                      // head torch (glows at night)
    glPushMatrix(); glTranslatef(0.98f, 0.20f, 0); glutSolidSphere(0.045f, 6, 5); glPopMatrix();
    if (day < 0.8f) {
        glEnable(GL_BLEND); glBlendFunc(GL_SRC_ALPHA, GL_ONE); glDepthMask(GL_FALSE);
        glBegin(GL_TRIANGLE_FAN);
        glColor4f(1.f, 0.95f, 0.7f, 0.35f * (1.f - day)); glVertex3f(1.0f, 0.2f, 0);
        glColor4f(1.f, 0.95f, 0.7f, 0.f);
        for (int i = 0; i <= 12; i++) { float a = i * 2.f * PI_F / 12.f; glVertex3f(4.5f, 0.2f + 1.3f * cosf(a), 1.3f * sinf(a)); }
        glEnd();
        glDepthMask(GL_TRUE); glDisable(GL_BLEND);
    }
    glEnable(GL_LIGHTING);

    for (int sd = -1; sd <= 1; sd += 2) {
        glPushMatrix();
        glTranslatef(0.5f, -0.02f, sd * 0.30f);
        glRotatef(90.f - sd * 20.f, 0, 1, 0);
        glRotatef(25.f + 12.f * sinf(kick * 0.5f + sd), 1, 0, 0);
        glColor3fv(suit); gluCylinder(quad, 0.07f, 0.06f, 0.5f, 10, 1);
        glTranslatef(0, 0, 0.5f);
        glColor3fv(skin); glutSolidSphere(0.065f, 8, 6);
        glPopMatrix();
    }
    for (int sd = -1; sd <= 1; sd += 2) {
        glPushMatrix();
        glTranslatef(-0.55f, -0.02f, sd * 0.11f);
        glRotatef(18.f * sinf(kick + (sd > 0 ? 0.f : PI_F)), 0, 0, 1);
        glRotatef(-90, 0, 1, 0);
        glColor3fv(suit); gluCylinder(quad, 0.10f, 0.075f, 0.5f, 10, 1);
        glTranslatef(0, 0, 0.5f);
        glutSolidSphere(0.075f, 8, 6);
        glRotatef(10.f + 14.f * sinf(kick + (sd > 0 ? 0.8f : PI_F + 0.8f)), 1, 0, 0);
        gluCylinder(quad, 0.075f, 0.055f, 0.5f, 10, 1);
        glTranslatef(0, 0, 0.5f);
        glColor3fv(accent);
        glPushMatrix(); glTranslatef(0, 0, 0.26f); glScalef(0.17f, 0.025f, 0.30f); glutSolidSphere(1.0, 10, 8); glPopMatrix();
        glPopMatrix();
    }
    glPopMatrix();
}

// --------------------------------------------------------------- MERMAIDS
// Human upper body (face with nose / lips / brows / ears, bust shells, pearl
// necklace, hands) and a long undulating fish tail.  k selects the look.
static void drawMermaid(int k) {
    Pose s = mermaidPoseK(k, simT);
    static const float SK[2][3] = {{0.96f, 0.78f, 0.66f}, {0.80f, 0.58f, 0.44f}};
    static const float SHL[2][3] = {{0.95f, 0.45f, 0.75f}, {0.35f, 0.80f, 0.95f}};
    static const float T1[2][3] = {{0.10f, 0.78f, 0.68f}, {0.55f, 0.25f, 0.85f}};
    static const float T2[2][3] = {{0.30f, 0.50f, 0.92f}, {0.95f, 0.40f, 0.65f}};
    static const float HR[2][3] = {{0.85f, 0.22f, 0.12f}, {0.93f, 0.78f, 0.32f}};
    static const float EY[2][3] = {{0.05f, 0.25f, 0.35f}, {0.20f, 0.30f, 0.10f}};
    const float* skin = SK[k]; const float* shell = SHL[k]; const float* t1 = T1[k]; const float* t2 = T2[k]; const float* hair = HR[k];
    glPushMatrix();
    glTranslatef(s.p.x, s.p.y, s.p.z);
    glRotatef(s.yaw, 0, 1, 0); glRotatef(s.pitch + 8.f, 0, 0, 1);
    glRotatef(10.f * sinf(simT * 0.7f + k), 1, 0, 0);
    glScalef(1.5f, 1.5f, 1.5f);
    setSpec(0.25f, 25.f);

    glColor3fv(skin);                                                   // waist, hips, ribcage, shoulders
    glPushMatrix(); glTranslatef(0.25f, 0, 0); glRotatef(90, 0, 1, 0); gluCylinder(quad, 0.17f, 0.22f, 0.85f, 14, 1); glPopMatrix();
    glPushMatrix(); glTranslatef(0.22f, 0, 0); glScalef(1.0f, 0.95f, 1.05f); glutSolidSphere(0.19f, 12, 10); glPopMatrix();
    glPushMatrix(); glTranslatef(1.08f, 0, 0); glScalef(0.65f, 0.95f, 1.35f); glutSolidSphere(0.22f, 14, 10); glPopMatrix();
    glPushMatrix(); glTranslatef(1.15f, 0, 0); glRotatef(90, 0, 1, 0); gluCylinder(quad, 0.075f, 0.07f, 0.30f, 10, 1); glPopMatrix();   // neck
    glPushMatrix(); glTranslatef(1.46f, 0, 0); glScalef(1.05f, 1.0f, 0.92f); glutSolidSphere(0.19f, 16, 14); glPopMatrix();                // head
    glPushMatrix(); glTranslatef(1.40f, -0.10f, 0); glScalef(0.9f, 0.8f, 0.8f); glutSolidSphere(0.15f, 12, 10); glPopMatrix();            // jaw / chin
    glPushMatrix(); glTranslatef(1.64f, -0.01f, 0); glScalef(1.0f, 1.3f, 0.8f); glutSolidSphere(0.032f, 7, 6); glPopMatrix();            // nose
    for (int sd = -1; sd <= 1; sd += 2) {
        glPushMatrix(); glTranslatef(1.44f, 0.0f, sd * 0.185f); glScalef(0.6f, 1.0f, 0.5f); glutSolidSphere(0.045f, 6, 5); glPopMatrix(); // ears
        glColor3f(skin[0], skin[1] * 0.85f, skin[2] * 0.85f);
        glPushMatrix(); glTranslatef(1.58f, -0.06f, sd * 0.11f); glScalef(0.6f, 0.8f, 0.8f); glutSolidSphere(0.05f, 6, 5); glPopMatrix(); // cheeks
        glColor3fv(skin);
    }
    glColor3f(0.78f, 0.22f, 0.30f);                                     // lips
    glPushMatrix(); glTranslatef(1.62f, -0.075f, 0); glScalef(0.45f, 0.35f, 1.4f); glutSolidSphere(0.04f, 8, 6); glPopMatrix();
    for (int sd = -1; sd <= 1; sd += 2) {                               // eyes, brows
        glColor3f(1, 1, 1);
        glPushMatrix(); glTranslatef(1.60f, 0.045f, sd * 0.085f); glScalef(0.6f, 0.8f, 1.0f); glutSolidSphere(0.04f, 8, 6); glPopMatrix();
        glColor3fv(EY[k]);
        glPushMatrix(); glTranslatef(1.627f, 0.045f, sd * 0.085f); glutSolidSphere(0.022f, 6, 5); glPopMatrix();
        glColor3f(0.05f, 0.03f, 0.02f);
        glPushMatrix(); glTranslatef(1.635f, 0.045f, sd * 0.085f); glutSolidSphere(0.011f, 5, 4); glPopMatrix();
        glColor3f(hair[0] * 0.6f, hair[1] * 0.6f, hair[2] * 0.6f);
        glPushMatrix(); glTranslatef(1.60f, 0.105f, sd * 0.09f); glScalef(0.3f, 0.2f, 1.6f); glutSolidSphere(0.04f, 6, 5); glPopMatrix();
    }
    glColor3fv(hair);                                                   // scalp, fringe, bun-style crown
    glPushMatrix(); glTranslatef(1.40f, 0.045f, 0); glScalef(1.0f, 1.0f, 0.98f); glutSolidSphere(0.205f, 14, 12); glPopMatrix();
    glPushMatrix(); glTranslatef(1.56f, 0.15f, 0); glScalef(0.7f, 0.45f, 1.7f); glutSolidSphere(0.10f, 8, 6); glPopMatrix();
    glColor3fv(shell);                                                  // bust shells + hair ornament
    for (int sd = -1; sd <= 1; sd += 2) {
        glPushMatrix(); glTranslatef(1.12f, -0.13f, sd * 0.105f); glScalef(1.0f, 0.85f, 1.0f); glutSolidSphere(0.095f, 10, 8); glPopMatrix();
        glColor3f(shell[0] * 1.15f, shell[1] * 1.15f, shell[2] * 1.15f);
        glPushMatrix(); glTranslatef(1.12f, -0.2f, sd * 0.105f); glScalef(0.3f, 0.2f, 0.3f); glutSolidSphere(0.09f, 6, 5); glPopMatrix();
        glColor3fv(shell);
    }
    glPushMatrix(); glTranslatef(1.52f, 0.20f, 0.12f); glScalef(0.8f, 0.5f, 1.0f); glutSolidSphere(0.06f, 8, 6); glPopMatrix();
    glColor3f(0.97f, 0.95f, 0.92f);                                     // pearl necklace
    for (int i = 0; i < 10; i++) {
        float a = i * 2.f * PI_F / 10.f;
        glPushMatrix(); glTranslatef(1.22f, 0.085f * cosf(a), 0.085f * sinf(a)); glutSolidSphere(0.018f, 5, 4); glPopMatrix();
    }
    glColor3fv(skin);                                                   // navel
    glPushMatrix(); glTranslatef(0.48f, -0.17f, 0); glScalef(0.4f, 0.4f, 0.4f); glutSolidSphere(0.04f, 5, 4); glPopMatrix();

    for (int sd = -1; sd <= 1; sd += 2) {                               // arms with hands + fingers
        glPushMatrix();
        glTranslatef(1.05f, 0.02f, sd * 0.27f);
        glRotatef(-90.f + sd * 28.f, 0, 1, 0);
        glRotatef(18.f * sinf(simT * 2.2f + (sd > 0 ? 0.f : 1.5f) + k), 1, 0, 0);
        glColor3fv(skin); gluCylinder(quad, 0.055f, 0.045f, 0.32f, 8, 1);
        glTranslatef(0, 0, 0.32f); glutSolidSphere(0.05f, 8, 6);
        glRotatef(sd > 0 ? 50.f + 35.f * sinf(simT * 4.f + k) : 25.f, 1, 0, 0);
        gluCylinder(quad, 0.045f, 0.035f, 0.30f, 8, 1);
        glTranslatef(0, 0, 0.30f); glutSolidSphere(0.045f, 8, 6);
        glPushMatrix(); glTranslatef(0, 0, 0.06f); glScalef(0.9f, 0.35f, 1.0f); glutSolidSphere(0.055f, 8, 6); glPopMatrix();
        for (int f = 0; f < 4; f++) {
            glPushMatrix(); glTranslatef((f - 1.5f) * 0.026f, 0, 0.09f);
            glRotatef(sinf(simT * 3.f + f) * 8.f, 1, 0, 0);
            gluCylinder(quad, 0.011f, 0.008f, 0.08f, 5, 1); glPopMatrix();
        }
        glPopMatrix();
    }

    float ex = 0, ey = 0, px = 0, py = 0;                               // tail
    const int NT = 14;
    for (int i = 0; i < NT; i++) {
        float sd = i * 0.18f;
        float x = 0.25f - sd;
        float amp = 0.03f + 0.30f * powf(sd / 2.3f, 1.6f);
        float y = amp * sinf(sd * 2.6f - simT * 3.2f);
        float r = 0.22f * (1.f - 0.78f * powf(sd / 2.4f, 0.9f)) + 0.02f;
        if (i % 2) glColor3fv(t1); else glColor3fv(t2);
        glPushMatrix(); glTranslatef(x, y, 0); glScalef(1.15f, 1.0f, 0.9f); glutSolidSphere(r, 12, 10); glPopMatrix();
        glColor3f(1.0f, 1.0f, 1.0f);                                    // glittering scale highlight
        glPushMatrix(); glTranslatef(x, y + r * 0.8f, 0); glutSolidSphere(r * 0.18f, 4, 3); glPopMatrix();
        if (i == NT - 2) { px = x; py = y; }
        ex = x; ey = y;
    }
    float phi = atan2f(-(ey - py), -(ex - px)) * 180.f / PI_F;
    glPushMatrix();
    glTranslatef(ex, ey, 0);
    glRotatef(phi, 0, 0, 1);
    glRotatef(8.f * sinf(simT * 3.2f), 1, 0, 0);
    glNormal3f(0, 1, 0);
    for (int sd = -1; sd <= 1; sd += 2) {
        glBegin(GL_TRIANGLE_FAN);
        glColor3fv(t1); glVertex3f(0, 0, 0);
        glColor3f(0.90f, 0.30f, 0.70f); glVertex3f(-0.30f, 0, sd * 0.45f);
        glColor3f(0.95f, 0.45f, 0.85f); glVertex3f(-0.85f, 0, sd * 0.95f);
        glColor3fv(t2); glVertex3f(-0.60f, 0, sd * 0.35f);
        glColor3fv(t2); glVertex3f(-0.55f, 0, 0);
        glEnd();
    }
    glPopMatrix();

    glDisable(GL_LIGHTING);                                             // long flowing hair
    float b = lerpf(0.55f, 1.f, day);
    glLineWidth(3.f);
    for (int ring = 0; ring < 3; ring++)
        for (int i = 0; i < 14; i++) {
            float a = i * 2.f * PI_F / 14.f, rr = 0.19f - 0.05f * ring;
            float y0 = 0.06f + rr * cosf(a), z0 = rr * sinf(a);
            float vr = 0.88f + 0.12f * sinf(i * 1.7f + ring);
            glColor3f(hair[0] * vr * b, hair[1] * vr * b, hair[2] * vr * b);
            glBegin(GL_LINE_STRIP);
            for (int j = 0; j < 14; j++) {
                float y = y0 * (1.f + 0.08f * j) + 0.05f * sinf(simT * 2.5f - j * 0.6f + i) * j * 0.3f - 0.012f * j * j * 0.25f;
                float z = z0 * (1.f + 0.12f * j) + 0.05f * cosf(simT * 2.1f - j * 0.5f + i * 1.3f) * j * 0.3f;
                glVertex3f(1.32f - j * 0.19f, y, z);
            }
            glEnd();
        }
    glLineWidth(1.f);
    glEnable(GL_LIGHTING);
    glPopMatrix();
}

// ======================================================== PARTICLES
struct Bubble { V3 p; float r, spd, ph; int vent; };
static std::vector<Bubble> bubbles;
struct DBub { V3 p; float r, spd, ph; };
static std::vector<DBub> dbubs;
static float dbTimer = 0.f;
static V3 vents[5] = {V3(-20, 0, -10), V3(18, 0, 12), V3(-30, 0, 18), V3(28, 0, -15), V3(12, 0, -28)};
static std::vector<V3> snow;

static void respawnBubble(Bubble& b, bool anyHeight) {
    V3 v = vents[b.vent];
    b.r = frand(0.05f, 0.18f);
    b.spd = 1.5f + b.r * 10.f;
    b.p = V3(v.x + frand(-0.4f, 0.4f), anyHeight ? frand(floorH(v.x, v.z), WATER_H) : floorH(v.x, v.z), v.z + frand(-0.4f, 0.4f));
    b.ph = frand(0, 6.28f);
}
static void initParticles() {
    for (int i = 0; i < 250; i++) { Bubble b; b.vent = i % 5; respawnBubble(b, true); bubbles.push_back(b); }
    for (int i = 0; i < 650; i++) snow.push_back(V3(frand(-TANK_X, TANK_X), frand(0, WATER_H), frand(-TANK_Z, TANK_Z)));
}

// ============================================================= LIGHTING
static void fogColorNow(float* c) {
    c[0] = lerpf(0.0f, 0.03f, day); c[1] = lerpf(0.025f, 0.40f, day); c[2] = lerpf(0.08f, 0.66f, day); c[3] = 1.f;
}
static void setupFog() {
    float c[4]; fogColorNow(c);
    glFogi(GL_FOG_MODE, GL_EXP2);
    glFogfv(GL_FOG_COLOR, c);
    float dens = lerpf(0.028f, 0.017f, day);
    glFogf(GL_FOG_DENSITY, lerpf(dens, 0.004f, lobbyMix));      // clear air inside the entrance / exit halls
    glEnable(GL_FOG);
}
static void setupLights() {
    float s = day;
    float amb[4] = {lerpf(0.03f, 0.22f, s), lerpf(0.06f, 0.38f, s), lerpf(0.12f, 0.50f, s), 1};
    glLightModelfv(GL_LIGHT_MODEL_AMBIENT, amb);
    float dif[4] = {lerpf(0.18f, 1.0f, s), lerpf(0.24f, 0.97f, s), lerpf(0.42f, 0.85f, s), 1};
    float spc[4] = {dif[0] * 0.5f, dif[1] * 0.5f, dif[2] * 0.5f, 1};
    float zero[4] = {0, 0, 0, 1};
    float pos0[4] = {lerpf(-0.4f, 0.3f, s), 1.f, lerpf(-0.2f, 0.35f, s), 0.f};
    glLightfv(GL_LIGHT0, GL_AMBIENT, zero);
    glLightfv(GL_LIGHT0, GL_DIFFUSE, dif);
    glLightfv(GL_LIGHT0, GL_SPECULAR, spc);
    glLightfv(GL_LIGHT0, GL_POSITION, pos0);
    float led[4] = {0.12f * (1 - s) * 2.f, 0.28f * (1 - s) * 2.f, 0.95f * (1 - s) * 1.6f, 1};
    float pos1[4] = {0.f, WATER_H - 2.f, 0.f, 1.f};
    glLightfv(GL_LIGHT1, GL_AMBIENT, zero);
    glLightfv(GL_LIGHT1, GL_DIFFUSE, led);
    glLightfv(GL_LIGHT1, GL_SPECULAR, led);
    glLightfv(GL_LIGHT1, GL_POSITION, pos1);
    glLightf(GL_LIGHT1, GL_CONSTANT_ATTENUATION, 1.f);
    glLightf(GL_LIGHT1, GL_LINEAR_ATTENUATION, 0.02f);
    // warm tunnel lamp that follows the visitor along the tunnel at night
    float n = 1.f - s;
    float tl[4] = {1.0f * n * 1.6f, 0.82f * n * 1.6f, 0.50f * n * 1.6f, 1};
    float pos2[4] = {0.f, TUNNEL_Y + TUNNEL_R - 0.8f, clampf(cam.z, -TANK_Z + 2.f, TANK_Z - 2.f), 1.f};
    glLightfv(GL_LIGHT2, GL_AMBIENT, zero);
    glLightfv(GL_LIGHT2, GL_DIFFUSE, tl);
    glLightfv(GL_LIGHT2, GL_SPECULAR, tl);
    glLightfv(GL_LIGHT2, GL_POSITION, pos2);
    glLightf(GL_LIGHT2, GL_CONSTANT_ATTENUATION, 1.f);
    glLightf(GL_LIGHT2, GL_LINEAR_ATTENUATION, 0.10f);
    glLightf(GL_LIGHT2, GL_QUADRATIC_ATTENUATION, 0.012f);
}

// ===================================================== BUILDING HELPERS
static float lobbyK = 1.f;                         // brightness of the (artificially lit) halls

// flat-shaded, unlit box
static void boxC(float x0, float y0, float z0, float x1, float y1, float z1, float r, float g, float b) {
    float k = lobbyK;
    glBegin(GL_QUADS);
    glColor3f(r * k, g * k, b * k);
    glVertex3f(x0, y1, z0); glVertex3f(x1, y1, z0); glVertex3f(x1, y1, z1); glVertex3f(x0, y1, z1);
    glColor3f(r * k * 0.86f, g * k * 0.86f, b * k * 0.86f);
    glVertex3f(x0, y0, z1); glVertex3f(x1, y0, z1); glVertex3f(x1, y1, z1); glVertex3f(x0, y1, z1);
    glVertex3f(x0, y0, z0); glVertex3f(x1, y0, z0); glVertex3f(x1, y1, z0); glVertex3f(x0, y1, z0);
    glColor3f(r * k * 0.74f, g * k * 0.74f, b * k * 0.74f);
    glVertex3f(x0, y0, z0); glVertex3f(x0, y0, z1); glVertex3f(x0, y1, z1); glVertex3f(x0, y1, z0);
    glVertex3f(x1, y0, z0); glVertex3f(x1, y0, z1); glVertex3f(x1, y1, z1); glVertex3f(x1, y1, z0);
    glColor3f(r * k * 0.55f, g * k * 0.55f, b * k * 0.55f);
    glVertex3f(x0, y0, z0); glVertex3f(x1, y0, z0); glVertex3f(x1, y0, z1); glVertex3f(x0, y0, z1);
    glEnd();
}

// a wall in the plane z = zz with a semicircular opening (the tunnel mouth), colour gradient bottom -> top
static void archWall(float zz, const float* c0, const float* c1, float xl, float xr, float yb, float yt) {
    auto col = [&](float y) {
        float t = clampf((y - yb) / (yt - yb), 0.f, 1.f);
        glColor3f(lerpf(c0[0], c1[0], t), lerpf(c0[1], c1[1], t), lerpf(c0[2], c1[2], t));
    };
    glBegin(GL_QUADS);
    float xs[2][2] = {{xl, -TUNNEL_R}, {TUNNEL_R, xr}};
    for (int s = 0; s < 2; s++) {
        col(yb); glVertex3f(xs[s][0], yb, zz); glVertex3f(xs[s][1], yb, zz);
        col(yt); glVertex3f(xs[s][1], yt, zz); glVertex3f(xs[s][0], yt, zz);
    }
    const int N = 40;
    for (int i = 0; i < N; i++) {
        float xa = -TUNNEL_R + 2.f * TUNNEL_R * i / N, xb = -TUNNEL_R + 2.f * TUNNEL_R * (i + 1) / N;
        float ya = TUNNEL_Y + sqrtf(fmaxf(0.f, TUNNEL_R * TUNNEL_R - xa * xa));
        float yb2 = TUNNEL_Y + sqrtf(fmaxf(0.f, TUNNEL_R * TUNNEL_R - xb * xb));
        col(ya); glVertex3f(xa, ya, zz);
        col(yb2); glVertex3f(xb, yb2, zz);
        col(yt); glVertex3f(xb, yt, zz); glVertex3f(xa, yt, zz);
    }
    glEnd();
}

// thick concrete arch portal around the tunnel mouth (front face at z1)
static void archRing(float z0, float z1, float k) {
    const int N = 40;
    const float R0 = TUNNEL_R, R1 = TUNNEL_R + 1.0f;
    glBegin(GL_QUAD_STRIP);
    glColor3f(0.64f * k, 0.64f * k, 0.66f * k);
    for (int i = 0; i <= N; i++) {
        float a = PI_F * i / N;
        glVertex3f(R1 * cosf(a), TUNNEL_Y + R1 * sinf(a), z1);
        glVertex3f(R0 * cosf(a), TUNNEL_Y + R0 * sinf(a), z1);
    }
    glEnd();
    glBegin(GL_QUAD_STRIP);
    glColor3f(0.42f * k, 0.42f * k, 0.45f * k);
    for (int i = 0; i <= N; i++) {
        float a = PI_F * i / N;
        glVertex3f(R0 * cosf(a), TUNNEL_Y + R0 * sinf(a), z0);
        glVertex3f(R0 * cosf(a), TUNNEL_Y + R0 * sinf(a), z1);
    }
    glEnd();
    glBegin(GL_QUAD_STRIP);
    glColor3f(0.54f * k, 0.54f * k, 0.57f * k);
    for (int i = 0; i <= N; i++) {
        float a = PI_F * i / N;
        glVertex3f(R1 * cosf(a), TUNNEL_Y + R1 * sinf(a), z0);
        glVertex3f(R1 * cosf(a), TUNNEL_Y + R1 * sinf(a), z1);
    }
    glEnd();
}

static void strokeText(const char* s, float cx, float cy, float cz, float sc, float angY, float r, float g, float b) {
    glPushMatrix();
    glTranslatef(cx, cy, cz);
    glRotatef(angY, 0, 1, 0);
    glScalef(sc, sc, sc);
    float w = (float)glutStrokeLength(GLUT_STROKE_ROMAN, (const unsigned char*)s);
    glTranslatef(-w * 0.5f, 0, 0);
    glColor3f(r, g, b); glLineWidth(3.f);
    for (; *s; s++) glutStrokeCharacter(GLUT_STROKE_ROMAN, *s);
    glLineWidth(1.f);
    glPopMatrix();
}

static void flatTree(float x, float z, float h, float k) {
    glColor3f(0.35f * k, 0.22f * k, 0.12f * k);
    glPushMatrix(); glTranslatef(x, TUNNEL_Y, z); glRotatef(-90, 1, 0, 0); gluCylinder(quad, 0.35f, 0.25f, h, 8, 1); glPopMatrix();
    glColor3f(0.12f * k, 0.50f * k, 0.18f * k);
    for (int i = 0; i < 4; i++) { glPushMatrix(); glTranslatef(x + sinf(i * 2.1f) * 0.9f, TUNNEL_Y + h + 0.6f * i * 0.5f, z + cosf(i * 2.1f) * 0.9f); glutSolidSphere(1.7f - 0.2f * i, 10, 8); glPopMatrix(); }
}

// Entrance (side = +1) and exit (side = -1) hall.  Built in a local frame whose z axis
// points from the tank wall outward to the glass doors.
static void drawLobby(int side) {
    const float W = LOBBY_W, L = LOBBY_L, H = LOBBY_H, y0 = TUNNEL_Y;
    const bool ent = side > 0;
    lobbyK = lerpf(0.80f, 1.0f, day);
    const float k = lobbyK;
    glPushMatrix();
    if (!ent) glRotatef(180, 0, 1, 0);
    glTranslatef(0, 0, TANK_Z);
    glDisable(GL_LIGHTING); glDisable(GL_TEXTURE_2D);

    // tiled floor with a carpet runner
    glBegin(GL_QUADS);
    for (int ix = 0; ix < 16; ix++)
        for (int iz = 0; iz < 12; iz++) {
            float x = -W + ix * 1.5f, z = iz * 1.5f, r, g, b;
            if (ix >= 6 && ix <= 9) { if (ent) { r = 0.55f; g = 0.10f; b = 0.14f; } else { r = 0.12f; g = 0.22f; b = 0.50f; } }
            else if ((ix + iz) & 1) { r = 0.86f; g = 0.84f; b = 0.78f; } else { r = 0.66f; g = 0.69f; b = 0.72f; }
            glColor3f(r * k, g * k, b * k);
            glVertex3f(x, y0 + 0.01f, z); glVertex3f(x + 1.5f, y0 + 0.01f, z);
            glVertex3f(x + 1.5f, y0 + 0.01f, z + 1.5f); glVertex3f(x, y0 + 0.01f, z + 1.5f);
        }
    glEnd();
    glBegin(GL_TRIANGLES);                                          // direction arrows on the carpet
    glColor3f(1.0f * k, 0.88f * k, 0.45f * k);
    for (int i = 0; i < 3; i++) {
        float z = 4.5f + i * 4.f, d = ent ? -1.f : 1.f;
        glVertex3f(0, y0 + 0.02f, z + d * 0.9f); glVertex3f(-0.8f, y0 + 0.02f, z - d * 0.6f); glVertex3f(0.8f, y0 + 0.02f, z - d * 0.6f);
    }
    glEnd();

    // ceiling and light panels
    glBegin(GL_QUADS);
    glColor3f(0.66f * k, 0.68f * k, 0.70f * k);
    glVertex3f(-W, H, 0); glVertex3f(W, H, 0); glVertex3f(W, H, L); glVertex3f(-W, H, L);
    glEnd();
    lobbyK = 1.15f;
    for (int i = 0; i < 4; i++) { float z = 2.f + i * 4.5f; boxC(-7.f, H - 0.12f, z, 7.f, H, z + 0.9f, 1.0f, 0.96f, 0.84f); }
    lobbyK = k;

    // side walls, skirting, pilasters, posters
    static const float PC[3][3] = {{0.10f, 0.50f, 0.75f}, {0.90f, 0.45f, 0.15f}, {0.20f, 0.65f, 0.45f}};
    for (int sd = -1; sd <= 1; sd += 2) {
        float xi = sd * W, xo = sd * (W + 0.6f);
        boxC(fminf(xi, xo), y0, 0, fmaxf(xi, xo), H, L + 0.6f, 0.82f, 0.87f, 0.91f);
        boxC(sd < 0 ? xi : xi - 0.15f, y0, 0, sd < 0 ? xi + 0.15f : xi, y0 + 1.5f, L, 0.18f, 0.30f, 0.45f);
        for (float pz = 3.f; pz < L - 1.f; pz += 4.5f)
            boxC(sd < 0 ? xi : xi - 0.45f, y0, pz, sd < 0 ? xi + 0.45f : xi, H, pz + 0.5f, 0.93f, 0.93f, 0.90f);
        for (int i = 0; i < 3; i++) {
            float z = 3.5f + i * 4.5f;
            boxC(sd < 0 ? xi + 0.45f : xi - 0.55f, y0 + 4.5f, z, sd < 0 ? xi + 0.55f : xi - 0.45f, y0 + 8.f, z + 3.2f, 0.95f, 0.95f, 0.95f);
            boxC(sd < 0 ? xi + 0.55f : xi - 0.6f, y0 + 4.8f, z + 0.3f, sd < 0 ? xi + 0.6f : xi - 0.55f, y0 + 7.7f, z + 2.9f, PC[(i + (ent ? 0 : 1)) % 3][0], PC[(i + (ent ? 0 : 1)) % 3][1], PC[(i + (ent ? 0 : 1)) % 3][2]);
        }
        // benches (seat ~ knee height of the scaled visitors)
        boxC(sd < 0 ? xi + 0.3f : xi - 1.5f, y0 + 1.1f, 14.f, sd < 0 ? xi + 1.5f : xi - 0.3f, y0 + 1.3f, 17.f, 0.60f, 0.40f, 0.25f);
        boxC(sd < 0 ? xi + 0.3f : xi - 0.45f, y0 + 1.3f, 14.f, sd < 0 ? xi + 0.45f : xi - 0.3f, y0 + 2.6f, 17.f, 0.55f, 0.36f, 0.22f);
        boxC(sd < 0 ? xi + 0.4f : xi - 1.4f, y0, 14.2f, sd < 0 ? xi + 1.4f : xi - 0.4f, y0 + 1.1f, 14.4f, 0.3f, 0.3f, 0.32f);
        boxC(sd < 0 ? xi + 0.4f : xi - 1.4f, y0, 16.6f, sd < 0 ? xi + 1.4f : xi - 0.4f, y0 + 1.1f, 16.8f, 0.3f, 0.3f, 0.32f);
        // potted plants
        for (int pz = 0; pz < 2; pz++) {
            float px = sd * (W - 1.6f), pzz = pz ? L - 2.f : 2.5f;
            glColor3f(0.55f * k, 0.30f * k, 0.18f * k);
            glPushMatrix(); glTranslatef(px, y0, pzz); glRotatef(-90, 1, 0, 0); gluCylinder(quad, 0.5f, 0.6f, 0.9f, 10, 1); glPopMatrix();
            glColor3f(0.13f * k, 0.50f * k, 0.20f * k);
            for (int q = 0; q < 3; q++) { glPushMatrix(); glTranslatef(px + 0.25f * sinf(q * 2.f), y0 + 1.5f + 0.5f * q, pzz + 0.25f * cosf(q * 2.f)); glutSolidSphere(0.75f - 0.12f * q, 9, 7); glPopMatrix(); }
        }
    }
    // ticket / souvenir desk and its sign (left wall) - counter at waist height of the visitors
    boxC(-11.1f, y0, 7.5f, -7.6f, y0 + 2.4f, 12.f, 0.55f, 0.35f, 0.20f);
    boxC(-11.3f, y0 + 2.4f, 7.3f, -7.4f, y0 + 2.6f, 12.2f, 0.95f, 0.95f, 0.95f);
    boxC(-9.8f, y0 + 2.6f, 9.2f, -9.0f, y0 + 3.5f, 9.35f, 0.05f, 0.05f, 0.08f);
    lobbyK = 1.1f;
    boxC(-12.f, y0 + 4.6f, 7.5f, -11.8f, y0 + 5.9f, 12.f, 0.10f, 0.30f, 0.60f);
    lobbyK = k;
    strokeText(ent ? "TICKETS" : "SOUVENIRS", -11.75f, y0 + 4.95f, 9.75f, 0.0065f, 90.f, 1, 1, 1);

    // front wall (tank side) with arch opening, concrete portal and sign board
    float wc[3] = {0.84f * k, 0.87f * k, 0.90f * k};
    archWall(0.f, wc, wc, -W - 0.6f, W + 0.6f, y0, H);
    archRing(0.f, 1.0f, k);
    lobbyK = 1.1f;
    boxC(-5.5f, y0 + 9.4f, 0.f, 5.5f, y0 + 11.4f, 0.4f, 0.06f, 0.18f, 0.36f);
    lobbyK = k;
    strokeText(ent ? "SEA AQUARIUM TUNNEL" : "THANK YOU - COME AGAIN", 0, y0 + 10.05f, 0.45f, ent ? 0.0062f : 0.0052f, 0.f, 1, 1, 1);

    // back wall with the open glass doors
    for (int pass = 0; pass < 3; pass++) {
        if (pass == 0) boxC(-W - 0.6f, y0, L, -4.2f, H, L + 0.6f, 0.82f, 0.87f, 0.91f);
        if (pass == 1) boxC(4.2f, y0, L, W + 0.6f, H, L + 0.6f, 0.82f, 0.87f, 0.91f);
        if (pass == 2) boxC(-4.2f, y0 + 7.6f, L, 4.2f, H, L + 0.6f, 0.82f, 0.87f, 0.91f);
    }
    boxC(-4.45f, y0, L - 0.15f, -4.2f, y0 + 7.75f, L + 0.2f, 0.75f, 0.77f, 0.80f);
    boxC(4.2f, y0, L - 0.15f, 4.45f, y0 + 7.75f, L + 0.2f, 0.75f, 0.77f, 0.80f);
    boxC(-4.45f, y0 + 7.55f, L - 0.15f, 4.45f, y0 + 7.75f, L + 0.2f, 0.75f, 0.77f, 0.80f);
    lobbyK = 1.1f;
    boxC(-5.5f, y0 + 8.1f, L - 0.5f, 5.5f, y0 + 10.4f, L - 0.1f, ent ? 0.08f : 0.08f, ent ? 0.40f : 0.58f, ent ? 0.72f : 0.20f);
    lobbyK = k;
    strokeText(ent ? "ENTRANCE" : "EXIT", 0, y0 + 8.7f, L - 0.52f, 0.0125f, 180.f, 1, 1, 1);
    glEnable(GL_BLEND); glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);          // parked sliding glass leaves
    glBegin(GL_QUADS);
    glColor4f(0.6f, 0.85f, 1.f, 0.25f);
    for (int sd = -1; sd <= 1; sd += 2) {
        glVertex3f(sd * 4.2f, y0, L - 0.05f); glVertex3f(sd * 3.0f, y0, L - 0.05f); glVertex3f(sd * 3.0f, y0 + 7.5f, L - 0.05f); glVertex3f(sd * 4.2f, y0 + 7.5f, L - 0.05f);
    }
    glEnd();
    glDisable(GL_BLEND);

    // the outside world seen through the doors
    float ko = lerpf(0.30f, 1.f, day);
    float hz[3] = {lerpf(0.10f, 0.78f, day), lerpf(0.14f, 0.90f, day), lerpf(0.30f, 1.00f, day)};
    float tp[3] = {lerpf(0.01f, 0.25f, day), lerpf(0.02f, 0.50f, day), lerpf(0.08f, 0.95f, day)};
    glBegin(GL_QUADS);
    glColor3f(hz[0], hz[1], hz[2]); glVertex3f(-150, y0, L + 70); glVertex3f(150, y0, L + 70);
    glColor3f(tp[0], tp[1], tp[2]); glVertex3f(150, y0 + 100, L + 70); glVertex3f(-150, y0 + 100, L + 70);
    glColor3f(0.50f * ko, 0.52f * ko, 0.54f * ko);                                   // plaza
    glVertex3f(-4.5f, y0 - 0.05f, L); glVertex3f(4.5f, y0 - 0.05f, L); glVertex3f(4.5f, y0 - 0.05f, L + 70); glVertex3f(-4.5f, y0 - 0.05f, L + 70);
    glColor3f(0.20f * ko, 0.52f * ko, 0.22f * ko);                                   // lawns
    glVertex3f(-150, y0 - 0.06f, L); glVertex3f(-4.5f, y0 - 0.06f, L); glVertex3f(-4.5f, y0 - 0.06f, L + 70); glVertex3f(-150, y0 - 0.06f, L + 70);
    glVertex3f(4.5f, y0 - 0.06f, L); glVertex3f(150, y0 - 0.06f, L); glVertex3f(150, y0 - 0.06f, L + 70); glVertex3f(4.5f, y0 - 0.06f, L + 70);
    glEnd();
    flatTree(-9.f, L + 11.f, 5.f, ko); flatTree(9.5f, L + 14.f, 6.f, ko); flatTree(-16.f, L + 22.f, 7.f, ko); flatTree(15.f, L + 26.f, 6.f, ko);
    for (int i = 0; i < 3; i++) {                                                       // street lamps (glow at night)
        float lz = L + 6.f + i * 9.f;
        for (int sd = -1; sd <= 1; sd += 2) {
            glColor3f(0.25f, 0.25f, 0.28f);
            glPushMatrix(); glTranslatef(sd * 5.5f, y0, lz); glRotatef(-90, 1, 0, 0); gluCylinder(quad, 0.1f, 0.08f, 5.f, 6, 1); glPopMatrix();
            glColor3f(1.f, 0.92f, 0.65f);
            glPushMatrix(); glTranslatef(sd * 5.5f, y0 + 5.1f, lz); glutSolidSphere(0.25f, 8, 6); glPopMatrix();
        }
    }

    // queue posts and ropes (entrance only) - waist-high for the scaled visitors
    if (ent) {
        for (int sd = -1; sd <= 1; sd += 2)
            for (int i = 0; i < 4; i++) {
                float x = sd * 2.7f, z = 4.f + i * 2.4f;
                glColor3f(0.80f * k, 0.65f * k, 0.18f * k);
                glPushMatrix(); glTranslatef(x, y0, z); glRotatef(-90, 1, 0, 0); gluCylinder(quad, 0.06f, 0.06f, 2.0f, 8, 1); gluDisk(quad, 0, 0.32f, 12, 1); glPopMatrix();
                glPushMatrix(); glTranslatef(x, y0 + 2.05f, z); glutSolidSphere(0.12f, 8, 6); glPopMatrix();
                if (i < 3) {
                    glLineWidth(3.f); glColor3f(0.75f * k, 0.08f * k, 0.12f * k);
                    glBegin(GL_LINES); glVertex3f(x, y0 + 1.8f, z); glVertex3f(x, y0 + 1.8f, z + 2.4f); glEnd();
                    glLineWidth(1.f);
                }
            }
    }
    glPopMatrix();
    glEnable(GL_LIGHTING);
}

// ============================================================== DRAWING
static void drawWalls() {
    glDisable(GL_LIGHTING); glDisable(GL_TEXTURE_2D);
    float f[4]; fogColorNow(f);
    float dk[3] = {f[0] * 0.5f, f[1] * 0.5f, f[2] * 0.55f};
    glBegin(GL_QUADS);
    for (int w = 0; w < 2; w++) {
        float x = w == 0 ? -TANK_X : TANK_X;
        glColor3fv(dk); glVertex3f(x, 0, -TANK_Z); glVertex3f(x, 0, TANK_Z);
        glColor3f(f[0], f[1], f[2]); glVertex3f(x, WATER_H, TANK_Z); glVertex3f(x, WATER_H, -TANK_Z);
    }
    glEnd();
    archWall(-TANK_Z, dk, f, -TANK_X, TANK_X, 0.f, WATER_H);      // end walls have a hole for the tunnel
    archWall(TANK_Z, dk, f, -TANK_X, TANK_X, 0.f, WATER_H);
    float k = lerpf(0.45f, 0.95f, day);
    archRing(-TANK_Z, -TANK_Z + 1.0f, k);                        // concrete portals seen from the water side
    archRing(TANK_Z, TANK_Z - 1.0f, k);
    glEnable(GL_LIGHTING);
}

static void drawSeaFloor() {
    glEnable(GL_TEXTURE_2D);
    glBindTexture(GL_TEXTURE_2D, sandTex);
    glMatrixMode(GL_TEXTURE); glLoadIdentity(); glScalef(0.2f, 0.2f, 1.f); glMatrixMode(GL_MODELVIEW);
    setSpec(0.05f, 8.f);
    glColor3f(1, 1, 1);
    glCallList(floorList);
    glDisable(GL_TEXTURE_2D);
    glMatrixMode(GL_TEXTURE); glLoadIdentity(); glMatrixMode(GL_MODELVIEW);
    glColor3f(0.24f, 0.29f, 0.34f);
    setSpec(0.3f, 30.f);
    glCallList(walkList);
}

// Tunnel studs: grey metal by day, real warm lamps at night (glow halos + light pools on the walkway)
static void drawTunnelLights() {
    float n = 1.f - day;
    glDisable(GL_LIGHTING); glDisable(GL_TEXTURE_2D);
    glColor3f(lerpf(0.55f, 1.0f, n), lerpf(0.60f, 0.92f, n), lerpf(0.67f, 0.62f, n));
    glCallList(studList);
    if (n > 0.02f) {
        glEnable(GL_BLEND); glBlendFunc(GL_SRC_ALPHA, GL_ONE);
        glDepthMask(GL_FALSE);
        glEnable(GL_POINT_SMOOTH); glPointSize(13.f);
        glColor4f(1.0f, 0.85f, 0.50f, 0.30f * n);
        glBegin(GL_POINTS);
        for (size_t i = 0; i < studPos.size(); i++) glVertex3f(studPos[i].x, studPos[i].y, studPos[i].z);
        glEnd();
        glPointSize(5.f);
        glColor4f(1.0f, 1.0f, 0.85f, 0.9f * n);
        glBegin(GL_POINTS);
        for (size_t i = 0; i < studPos.size(); i++) glVertex3f(studPos[i].x, studPos[i].y, studPos[i].z);
        glEnd();
        for (float z = -TANK_Z + 1.f; z <= TANK_Z - 0.9f; z += 4.f) {          // pools of light on the walkway
            glBegin(GL_TRIANGLE_FAN);
            glColor4f(1.0f, 0.85f, 0.55f, 0.33f * n); glVertex3f(0, TUNNEL_Y + 0.04f, z);
            glColor4f(1.0f, 0.85f, 0.55f, 0.f);
            for (int i = 0; i <= 20; i++) { float a = i * 2.f * PI_F / 20.f; glVertex3f(6.6f * cosf(a), TUNNEL_Y + 0.04f, z + 4.2f * sinf(a)); }
            glEnd();
        }
        glDepthMask(GL_TRUE); glDisable(GL_BLEND);
    }
    glEnable(GL_LIGHTING);
}

static void drawCaustics() {
    float k = lerpf(0.10f, 0.80f, day);
    float black[4] = {0, 0, 0, 1};
    glDisable(GL_LIGHTING);
    glEnable(GL_TEXTURE_2D); glBindTexture(GL_TEXTURE_2D, causticTex);
    glEnable(GL_BLEND); glBlendFunc(GL_ONE, GL_ONE);
    glDepthMask(GL_FALSE); glDepthFunc(GL_LEQUAL);
    glFogfv(GL_FOG_COLOR, black);
    glColor3f(k * 0.55f, k * 0.85f, k * 1.0f);
    for (int layer = 0; layer < 2; layer++) {
        glMatrixMode(GL_TEXTURE); glLoadIdentity();
        if (layer == 0) { glTranslatef(simT * 0.012f, simT * 0.008f, 0); glScalef(0.22f, 0.22f, 1); }
        else { glRotatef(30, 0, 0, 1); glTranslatef(-simT * 0.010f, simT * 0.014f, 0); glScalef(0.16f, 0.16f, 1); }
        glMatrixMode(GL_MODELVIEW);
        glPushMatrix(); glTranslatef(0, 0.03f, 0); glCallList(floorList); glPopMatrix();
        glPushMatrix(); glTranslatef(0, 0.02f, 0); glCallList(walkList); glPopMatrix();
    }
    glMatrixMode(GL_TEXTURE); glLoadIdentity(); glMatrixMode(GL_MODELVIEW);
    glDisable(GL_TEXTURE_2D); glDisable(GL_BLEND);
    glDepthMask(GL_TRUE); glDepthFunc(GL_LESS);
    setupFog();
    glEnable(GL_LIGHTING);
}

static void drawSurface() {
    glDisable(GL_LIGHTING); glDisable(GL_TEXTURE_2D);
    glEnable(GL_BLEND); glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    const float st = 5.f;
    for (float x = -TANK_X; x < TANK_X - 0.01f; x += st) {
        glBegin(GL_QUAD_STRIP);
        for (float z = -TANK_Z; z <= TANK_Z + 0.01f; z += st)
            for (int k = 0; k < 2; k++) {
                float xx = x + k * st;
                float w = sinf(xx * 0.35f + simT * 1.2f) * sinf(z * 0.3f + simT * 0.9f);
                float b = 0.75f + 0.25f * w;
                glColor4f(lerpf(0.03f, 0.55f, day) * b, lerpf(0.08f, 0.88f, day) * b, lerpf(0.20f, 1.0f, day) * b, 0.75f);
                glVertex3f(xx, WATER_H + 0.25f * w, z);
            }
        glEnd();
    }
    glDisable(GL_BLEND);
    glEnable(GL_LIGHTING);
}

static void drawRays() {
    float inten = lerpf(0.07f, 0.30f, day);
    glDisable(GL_LIGHTING); glDisable(GL_FOG); glDisable(GL_TEXTURE_2D);
    glEnable(GL_BLEND); glBlendFunc(GL_SRC_ALPHA, GL_ONE);
    glDepthMask(GL_FALSE);
    float cr = lerpf(0.4f, 0.7f, day), cg = lerpf(0.55f, 0.95f, day), cb = 1.0f;
    for (int i = 0; i < 14; i++) {
        float bx = -38.f + i * 5.8f + sinf(simT * 0.2f + i) * 1.5f;
        float bz = fmodf(i * 23.7f, 60.f) - 30.f;
        float tw = 1.8f + (i % 3) * 0.6f, bw = tw * 2.4f;
        float dxs = -7.f + sinf(simT * 0.15f + i) * 1.5f, dzs = 2.5f;
        float a = inten * (0.6f + 0.4f * sinf(simT * 0.5f + i * 1.7f));
        for (int pl = 0; pl < 2; pl++) {
            float wx = pl == 0 ? 1.f : 0.f, wz = pl == 0 ? 0.f : 1.f;
            glBegin(GL_TRIANGLE_STRIP);
            glColor4f(cr, cg, cb, 0.f);     glVertex3f(bx - wx * tw, WATER_H, bz - wz * tw);
            glColor4f(cr, cg, cb, 0.f);     glVertex3f(bx + dxs - wx * bw, 0.f, bz + dzs - wz * bw);
            glColor4f(cr, cg, cb, a);       glVertex3f(bx, WATER_H, bz);
            glColor4f(cr, cg, cb, a * 0.2f);glVertex3f(bx + dxs, 0.f, bz + dzs);
            glColor4f(cr, cg, cb, 0.f);     glVertex3f(bx + wx * tw, WATER_H, bz + wz * tw);
            glColor4f(cr, cg, cb, 0.f);     glVertex3f(bx + dxs + wx * bw, 0.f, bz + dzs + wz * bw);
            glEnd();
        }
    }
    glDepthMask(GL_TRUE); glDisable(GL_BLEND);
    setupFog(); glEnable(GL_LIGHTING);
}

static void drawBubbles() {
    glDisable(GL_LIGHTING);
    glEnable(GL_BLEND); glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glDepthMask(GL_FALSE);
    glColor4f(0.8f, 0.95f, 1.0f, 0.35f);
    for (size_t i = 0; i < bubbles.size(); i++) {
        const Bubble& b = bubbles[i];
        glPushMatrix(); glTranslatef(b.p.x, b.p.y, b.p.z); glutSolidSphere(b.r, 7, 6); glPopMatrix();
    }
    glColor4f(0.9f, 1.0f, 1.0f, 0.45f);
    for (size_t i = 0; i < dbubs.size(); i++) {
        const DBub& b = dbubs[i];
        glPushMatrix(); glTranslatef(b.p.x, b.p.y, b.p.z); glutSolidSphere(b.r, 7, 6); glPopMatrix();
    }
    glEnable(GL_POINT_SMOOTH); glPointSize(2.0f);
    glColor4f(0.8f, 0.9f, 1.0f, lerpf(0.25f, 0.5f, day));
    glBegin(GL_POINTS);
    for (size_t i = 0; i < snow.size(); i++) glVertex3f(snow[i].x, snow[i].y, snow[i].z);
    glEnd();
    glDepthMask(GL_TRUE); glDisable(GL_BLEND);
    glEnable(GL_LIGHTING);
}

// sparkling glitter trail that follows a mermaid's path
static void drawGlitter(int mk) {
    glDisable(GL_LIGHTING);
    glEnable(GL_BLEND); glBlendFunc(GL_SRC_ALPHA, GL_ONE);
    glDepthMask(GL_FALSE);
    glEnable(GL_POINT_SMOOTH); glPointSize(4.0f);
    glBegin(GL_POINTS);
    for (int k = 0; k < 48; k++) {
        float age = fmodf(simT * 1.2f + k * 0.29f, 3.5f);
        Pose q = mermaidPoseK(mk, simT - age);
        float a = 1.f - age / 3.5f; a *= a;
        float tw = 0.5f + 0.5f * sinf(simT * 9.f + k * 3.1f);
        if (k % 2) { if (mk) glColor4f(1.0f, 0.95f, 0.55f, a * tw); else glColor4f(1.0f, 0.80f, 0.95f, a * tw); }
        else       { if (mk) glColor4f(0.85f, 0.75f, 1.0f, a * tw);  else glColor4f(0.80f, 1.0f, 1.0f, a * tw); }
        glVertex3f(q.p.x + sinf(k * 12.9f) * 1.2f, q.p.y + sinf(k * 7.7f) * 0.8f + age * 0.4f, q.p.z + cosf(k * 5.1f) * 1.2f);
    }
    glEnd();
    glDepthMask(GL_TRUE); glDisable(GL_BLEND);
    glEnable(GL_LIGHTING);
}

// jellyfish: 0 = purple sea nettle, 1 = pale moon jelly, 2 = orange lion's-mane
static void drawJellies() {
    static const float JC[3][3] = {{0.85f, 0.45f, 1.0f}, {0.80f, 0.92f, 1.0f}, {1.0f, 0.55f, 0.28f}};
    glDisable(GL_LIGHTING);
    glEnable(GL_BLEND);
    glDepthMask(GL_FALSE);
    const float night = 1.f - day;
    for (int j = 0; j < 16; j++) {
        int type = j % 3;
        const float* c = JC[type];
        float ph = j * 1.9f, R = (type == 1 ? 1.5f : (type == 2 ? 1.0f : 1.2f)) + (j % 4) * 0.28f;
        float pulse = sinf(simT * (type == 1 ? 1.4f : 2.0f) + ph);
        V3 p(-40.f + fmodf(j * 13.7f, 80.f) + sinf(simT * 0.1f + ph) * 6.f,
             6.f + (j % 6) * 3.6f + sinf(simT * 0.25f + ph) * 3.f + pulse * 0.4f,
             -26.f + fmodf(j * 17.3f, 52.f) + cosf(simT * 0.08f + ph) * 5.f);
        if (fabsf(p.x) < TUNNEL_CLEAR + 1.f) p.y = fmaxf(p.y, TUNNEL_Y + TUNNEL_R + 3.5f + (j % 3));
        float a = lerpf(0.75f, 0.40f, day);
        glPushMatrix();
        glTranslatef(p.x, p.y, p.z);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        glPushMatrix(); glScalef(R * (1 + 0.12f * pulse), R * (type == 1 ? 0.55f : 0.8f) * (1 - 0.18f * pulse), R * (1 + 0.12f * pulse));
        glColor4f(c[0], c[1], c[2], a); glCallList(bellList); glPopMatrix();
        if (type == 1) {                                         // four horseshoe gonads of a moon jelly
            glLineWidth(2.f); glColor4f(1.0f, 0.75f, 0.85f, 0.9f);
            for (int q = 0; q < 4; q++) {
                float qa = q * PI_F / 2.f + PI_F / 4.f;
                glBegin(GL_LINE_LOOP);
                for (int i = 0; i < 12; i++) { float aa = i * 2.f * PI_F / 12.f; glVertex3f(R * (0.38f * cosf(qa) + 0.17f * cosf(aa)), R * 0.5f * (1 - 0.18f * pulse), R * (0.38f * sinf(qa) + 0.17f * sinf(aa))); }
                glEnd();
            }
        }
        glColor4f(c[0], c[1] * 1.1f, c[2], a * 0.85f);
        glLineWidth(type == 2 ? 1.2f : 1.6f);
        int nT = type == 0 ? 8 : (type == 1 ? 16 : 14);
        float tl = type == 0 ? 5.f : (type == 1 ? 1.8f : 7.f);
        for (int t = 0; t < nT; t++) {
            float ang = t * 2 * PI_F / nT;
            glBegin(GL_LINE_STRIP);
            for (int s = 0; s <= 10; s++) {
                float u = s / 10.f;
                float sw = sinf(simT * 1.5f + ph + u * 4.f + t) * 0.25f * u * R;
                glVertex3f(0.7f * R * cosf(ang) + sw, -u * tl * R, 0.7f * R * sinf(ang) + sw * 0.5f);
            }
            glEnd();
        }
        if (type == 1) {                                         // frilly oral arms
            glLineWidth(4.f); glColor4f(1.0f, 0.85f, 0.95f, a * 0.8f);
            for (int t = 0; t < 4; t++) {
                float ang = t * PI_F / 2.f;
                glBegin(GL_LINE_STRIP);
                for (int s = 0; s <= 8; s++) { float u = s / 8.f; glVertex3f(0.25f * R * cosf(ang) + sinf(simT + u * 5.f + t) * 0.15f * u * R, -u * 2.6f * R, 0.25f * R * sinf(ang)); }
                glEnd();
            }
        }
        if (night > 0.02f) {                                     // bioluminescent glow
            glBlendFunc(GL_SRC_ALPHA, GL_ONE);
            glColor4f(c[0], c[1], c[2], 0.16f * night);
            glutSolidSphere(R * 1.7f, 14, 10);
            glPushMatrix(); glScalef(R * 1.05f, R * 0.85f, R * 1.05f); glColor4f(c[0], c[1], c[2], 0.35f * night); glCallList(bellList); glPopMatrix();
        }
        glPopMatrix();
    }
    glLineWidth(1.f);
    glDepthMask(GL_TRUE); glDisable(GL_BLEND);
    glEnable(GL_LIGHTING);
}

static void drawGlass() {
    glDisable(GL_LIGHTING); glDisable(GL_TEXTURE_2D);
    glEnable(GL_BLEND); glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glDepthMask(GL_FALSE);
    glColor4f(0.6f, 0.85f, 1.0f, 0.07f);
    glBegin(GL_QUAD_STRIP);
    for (int i = 0; i <= 48; i++) {
        float a = PI_F * i / 48.f;
        glVertex3f(TUNNEL_R * cosf(a), TUNNEL_Y + TUNNEL_R * sinf(a), -TANK_Z);
        glVertex3f(TUNNEL_R * cosf(a), TUNNEL_Y + TUNNEL_R * sinf(a), TANK_Z);
    }
    glEnd();
    glDepthMask(GL_TRUE); glDisable(GL_BLEND);
    glEnable(GL_LIGHTING);
}

static void drawText(float x, float y, const char* s) {
    glRasterPos2f(x, y);
    for (; *s; s++) glutBitmapCharacter(GLUT_BITMAP_HELVETICA_12, *s);
}
static bool soundOn = true;      // defined here so the HUD can show it (used by the sound code below)
static void drawHUD() {
    if (!showHud) return;
    glDisable(GL_LIGHTING); glDisable(GL_FOG); glDisable(GL_DEPTH_TEST); glDisable(GL_TEXTURE_2D);
    glMatrixMode(GL_PROJECTION); glPushMatrix(); glLoadIdentity(); gluOrtho2D(0, winW, 0, winH);
    glMatrixMode(GL_MODELVIEW); glPushMatrix(); glLoadIdentity();
    glColor3f(1, 1, 1);
    char buf[128];
    snprintf(buf, sizeof(buf), "SEA AQUARIUM   |   %s MODE   |   %.0f FPS   |   SOUND %s", day > 0.5f ? "DAY" : "NIGHT", fps, soundOn ? "ON" : "OFF");
    drawText(12, winH - 20, buf);
    drawText(12, 56, "W/A/S/D move   E/Q up/down   Mouse drag or arrows = look   SHIFT = fast");
    drawText(12, 38, "N = day/night   C = auto cycle   T = ENTRANCE hall   M = sound   H = hide HUD   ESC = quit");
    glMatrixMode(GL_PROJECTION); glPopMatrix(); glMatrixMode(GL_MODELVIEW); glPopMatrix();
    glEnable(GL_DEPTH_TEST); glEnable(GL_LIGHTING); glEnable(GL_FOG);
}

// ================================================================== PEOPLE
// Visitors: men ~1.7-1.9 m, women ~1.55-1.75 m, boys / girls ~1.0-1.45 m (their own units),
// drawn PS times larger so they are in proportion to the tunnel, divers and sea life.
// Behaviours: walkers (alone, couples, families) who sometimes stop at the glass to watch,
// standers (watching, pointing, thinking), photographers (phone / DSLR with flash),
// queue in the entrance hall and staff.
struct Person {
    int kind = 0;        // 0 man, 1 woman, 2 boy, 3 girl
    int behavior = 0;    // 0 walker, 1 stander, 2 photographer, 3 staff
    int pose = 0, style = 0, acc = 0, cam = 0, group = 0, member = 0, state = 0, side = 1, cycle = 0;
    float h = 1.75f, hs = 1.f, x = 0, z = 0, hd = 90.f, ph = 0, speed = 1.1f, lane = 0, tmr = 0;
    float stopZ = 0, stopT = 10, glassX = 5, pitch = 0, amt = 0, photoAmt = 0, lookPh = 0, flashPer = 6.f;
    bool stopYes = false, stopDone = true, stopPhoto = false;
    float shirt[3], pants[3], skin[3], hair[3], extra[3], shoe[3];
};
static std::vector<Person> people;

static const float SKINP[5][3] = {{0.96f, 0.80f, 0.68f}, {0.88f, 0.68f, 0.52f}, {0.76f, 0.55f, 0.40f}, {0.55f, 0.38f, 0.27f}, {0.38f, 0.26f, 0.19f}};
static const float HAIRP[6][3] = {{0.05f, 0.04f, 0.04f}, {0.22f, 0.13f, 0.07f}, {0.40f, 0.26f, 0.13f}, {0.85f, 0.70f, 0.35f}, {0.65f, 0.65f, 0.65f}, {0.60f, 0.20f, 0.10f}};
static const float CLOTH[10][3] = {{0.85f, 0.15f, 0.15f}, {0.15f, 0.35f, 0.80f}, {0.95f, 0.80f, 0.15f}, {0.15f, 0.60f, 0.35f}, {0.95f, 0.95f, 0.95f},
                                   {0.10f, 0.10f, 0.12f}, {0.90f, 0.45f, 0.15f}, {0.60f, 0.25f, 0.70f}, {0.30f, 0.75f, 0.80f}, {0.80f, 0.40f, 0.55f}};
static const float PANTP[6][3] = {{0.12f, 0.15f, 0.30f}, {0.20f, 0.20f, 0.22f}, {0.45f, 0.38f, 0.28f}, {0.25f, 0.35f, 0.55f}, {0.10f, 0.10f, 0.10f}, {0.55f, 0.50f, 0.42f}};
static const float SHOEP[3][3] = {{0.08f, 0.08f, 0.08f}, {0.90f, 0.90f, 0.90f}, {0.50f, 0.30f, 0.15f}};
static void cp3(float* d, const float* s) { d[0] = s[0]; d[1] = s[1]; d[2] = s[2]; }

static Person makePerson(int kind) {
    Person p; p.kind = kind;
    if (kind == 0) p.h = frand(1.68f, 1.88f); else if (kind == 1) p.h = frand(1.55f, 1.74f);
    else if (kind == 2) p.h = frand(1.05f, 1.45f); else p.h = frand(1.00f, 1.40f);
    p.hs = kind >= 2 ? 1.28f : 1.0f;
    cp3(p.skin, SKINP[rand() % 5]); cp3(p.hair, HAIRP[rand() % 6]); cp3(p.shirt, CLOTH[rand() % 10]);
    cp3(p.pants, PANTP[rand() % 6]); cp3(p.extra, CLOTH[rand() % 10]); cp3(p.shoe, SHOEP[rand() % 3]);
    if (kind == 0) { p.style = rand() % 3; p.acc = rand() % 3; }
    else if (kind == 1) { p.style = rand() % 2; p.acc = (rand() % 2) ? 3 : 0; }
    else if (kind == 2) { p.style = (rand() % 2) ? 2 : 0; p.acc = rand() % 3; }
    else { p.style = rand() % 2; p.acc = (rand() % 2) ? 1 : 0; }
    p.ph = frand(0, 6.28f); p.lookPh = frand(0, 6.28f); p.flashPer = frand(5.f, 10.f);
    return p;
}

static float hrand(int a, int b) { float v = sinf(a * 12.9898f + b * 78.233f) * 43758.5453f; return v - floorf(v); }
static float angDiff(float a, float b) { return fmodf(b - a + 540.f, 360.f) - 180.f; }
static void turnTo(float& hd, float target, float rate, float dt) {
    float d = angDiff(hd, target), s = rate * dt;
    if (fabsf(d) <= s) hd = target; else hd += d > 0 ? s : -s;
}

// a walking group decides (deterministically per cycle) whether and where it stops to watch the fish
static void planStop(Person& p) {
    int g = p.group, c = p.cycle;
    p.stopYes = hrand(g, c * 7 + 1) < 0.7f;
    p.stopZ = lerpf(-26.f, 26.f, hrand(g, c * 7 + 2)) + p.member * 2.0f;
    p.stopT = lerpf(8.f, 26.f, hrand(g, c * 7 + 3));
    p.side = hrand(g, c * 7 + 4) > 0.5f ? 1 : -1;
    p.stopPhoto = hrand(g, c * 7 + 5) > 0.45f;
    p.pose = (int)(hrand(g, c * 7 + 6) * 3.f) % 3;
    p.glassX = p.side * (TUNNEL_R - 1.7f - (p.member % 3) * 1.0f);
    if (p.stopPhoto) p.cam = (p.kind < 2 && hrand(g, c * 7 + 8) > 0.5f) ? 2 : 1;
    p.stopDone = !p.stopYes;
}

static const float PEOPLE_ZEND = TANK_Z + LOBBY_L + 6.f;

static void addFixed(Person p, float x, float z, float hd, int behavior, int pose, float pitch = 0.f) {
    p.x = x; p.z = z; p.hd = hd; p.behavior = behavior; p.pose = pose; p.pitch = pitch; p.stopDone = true;
    if (behavior == 2) p.cam = (p.kind < 2) ? ((rand() % 2) ? 2 : 1) : 1;
    people.push_back(p);
}

static void initPeople() {
    srand(4242);
    static const int KINDS[10] = {0, 0, 0, 1, 1, 1, 2, 2, 3, 3};
    // watchers standing in the tunnel, facing the fish through the glass
    std::vector<V3> used;
    for (int i = 0; i < 18; i++) {
        int side = (i % 2) ? 1 : -1, j = i / 2;
        Person p = makePerson(KINDS[rand() % 10]);
        bool kid = p.kind >= 2;
        float x = side * (kid ? TUNNEL_R - 0.95f : TUNNEL_R - 1.35f - frand(0.f, 1.8f));
        float z = -29.f + j * 6.5f + (side > 0 ? 0.f : 3.f) + frand(-1.f, 1.f);
        addFixed(p, x, z, (side > 0 ? 0.f : 180.f) + frand(-20.f, 20.f), 1, kid ? ((rand() % 10) < 6 ? 1 : 2) : rand() % 3);
        used.push_back(V3(x, 0, z));
    }
    // photographers
    for (int i = 0; i < 8; i++) {
        int side = (i % 2) ? 1 : -1, j = i / 2;
        Person p = makePerson(KINDS[rand() % 6 + (rand() % 2) * 4 % 10]);
        float x = side * (TUNNEL_R - 1.15f), z = -24.f + j * 14.f + (side > 0 ? 0.f : 6.f) + frand(-2.f, 2.f);
        for (int tries = 0; tries < 8; tries++) {
            bool bad = false;
            for (size_t u = 0; u < used.size(); u++) if (fabsf(used[u].x - x) < 2.2f && fabsf(used[u].z - z) < 2.0f) bad = true;
            if (!bad) break;
            z += 2.2f;
        }
        used.push_back(V3(x, 0, z));
        addFixed(p, x, z, (side > 0 ? 0.f : 180.f) + frand(-12.f, 12.f), 2, 0, 5.f);
    }
    // people near the middle looking up at the sharks and rays
    for (int i = 0; i < 3; i++) {
        Person p = makePerson(KINDS[rand() % 10]);
        addFixed(p, (i % 2 ? 1 : -1) * frand(3.6f, 4.6f), frand(-25.f, 25.f), frand(0.f, 360.f), 1, rand() % 3, 32.f);
    }
    // entrance queue
    for (int i = 0; i < 4; i++) addFixed(makePerson(KINDS[rand() % 10]), frand(-0.5f, 0.5f), TANK_Z + 5.0f + i * 2.3f, 90.f, 1, 0);
    // staff / greeters (navy uniform)
    for (int i = 0; i < 4; i++) {
        Person p = makePerson(i % 2 ? 1 : 0);
        p.shirt[0] = 0.08f; p.shirt[1] = 0.20f; p.shirt[2] = 0.45f; p.pants[0] = 0.08f; p.pants[1] = 0.10f; p.pants[2] = 0.18f; p.style = 1; p.acc = 0;
        if (p.kind == 1) p.style = 1;
        if (i == 0) addFixed(p, -6.6f, TANK_Z + 9.75f, 0.f, 3, 0);                       // greeter by the ticket desk
        else if (i == 1) addFixed(p, 6.6f, -(TANK_Z + 9.75f), 180.f, 3, 0);               // souvenir desk staff
        else if (i == 2) addFixed(p, 5.2f, TANK_Z + LOBBY_L - 2.f, 90.f, 3, 0);          // door staff, entrance
        else addFixed(p, -5.2f, -(TANK_Z + LOBBY_L - 2.f), 270.f, 3, 0);                  // door staff, exit
    }
    // chatting pairs in the halls (spaced for the larger bodies)
    addFixed(makePerson(0), -9.0f, TANK_Z + 15.f, 0.f, 1, 2);   addFixed(makePerson(1), -6.8f, TANK_Z + 15.f, 180.f, 1, 0);
    addFixed(makePerson(1), 3.0f, -(TANK_Z + 9.f), 0.f, 1, 0);   addFixed(makePerson(0), 5.2f, -(TANK_Z + 9.f), 180.f, 1, 2);
    addFixed(makePerson(2), 7.0f, -(TANK_Z + 11.f), 150.f, 1, 1);

    // walkers: families, couples, singles
    struct GS { int n; int k[3]; };
    static const GS gs[10] = {{3, {0, 1, 3}}, {3, {1, 2, 3}}, {2, {0, 2, 0}}, {2, {0, 1, 0}}, {2, {0, 1, 0}}, {2, {1, 1, 0}},
                              {1, {0, 0, 0}}, {1, {1, 0, 0}}, {1, {0, 0, 0}}, {1, {1, 0, 0}}};
    for (int g = 0; g < 10; g++) {
        bool hasKid = false;
        for (int m = 0; m < gs[g].n; m++) if (gs[g].k[m] >= 2) hasKid = true;
        float spd = (hasKid ? frand(0.85f, 1.05f) : frand(0.95f, 1.3f)) * PS;   // walking speed scales with body size
        float z0 = frand(-PEOPLE_ZEND + 4.f, PEOPLE_ZEND - 4.f), l0 = frand(-2.2f, 2.2f);
        for (int m = 0; m < gs[g].n; m++) {
            Person p = makePerson(gs[g].k[m]);
            p.behavior = 0; p.group = g; p.member = m; p.speed = spd;
            p.lane = clampf(l0 + (m == 0 ? 0.f : (m % 2 ? 2.0f : -2.0f)), -5.0f, 5.0f);
            p.x = p.lane; p.z = z0 + m * 2.0f; p.hd = 90.f; p.cycle = 0;
            planStop(p);
            if (p.z <= p.stopZ) p.stopDone = true;
            people.push_back(p);
        }
    }
}

static void respawnPerson(Person& p) {
    p.z = PEOPLE_ZEND + p.member * 2.0f; p.x = p.lane; p.hd = 90.f; p.state = 0; p.cycle++;
    planStop(p);
}

static void updatePeople(float dt) {
    for (size_t i = 0; i < people.size(); i++) {
        Person& p = people[i];
        bool moving = false; float mv = 0.f;
        if (p.behavior == 0) {
            float face = p.side > 0 ? 0.f : 180.f;
            switch (p.state) {
            case 0: {
                turnTo(p.hd, 90.f, 240.f, dt);
                float w = smoothstepf(48.5f, 46.5f, p.z) * (1.f - smoothstepf(38.5f, 36.5f, p.z));   // squeeze between queue posts
                float tx = lerpf(p.lane, clampf(p.lane, -2.2f, 2.2f), w);
                p.x += clampf(tx - p.x, -1.5f * dt, 1.5f * dt);
                if (fabsf(angDiff(p.hd, 90.f)) < 40.f) { mv = p.speed; p.z -= mv * dt; moving = true; }
                if (!p.stopDone && p.stopYes && p.z <= p.stopZ) p.state = 1;
                if (p.z < -PEOPLE_ZEND) respawnPerson(p);
            } break;
            case 1:
                turnTo(p.hd, face, 260.f, dt);
                if (fabsf(angDiff(p.hd, face)) < 25.f) {
                    p.x += clampf(p.glassX - p.x, -PS * dt, PS * dt); mv = PS; moving = true;
                    if (fabsf(p.glassX - p.x) < 0.02f) { p.state = 2; p.tmr = p.stopT; }
                }
                break;
            case 2:
                turnTo(p.hd, face, 200.f, dt);
                p.tmr -= dt; if (p.tmr <= 0.f) p.state = 3;
                break;
            default: {
                float back = p.side > 0 ? 180.f : 0.f;
                turnTo(p.hd, back, 260.f, dt);
                if (fabsf(angDiff(p.hd, back)) < 25.f) {
                    p.x += clampf(p.lane - p.x, -PS * dt, PS * dt); mv = PS; moving = true;
                    if (fabsf(p.lane - p.x) < 0.02f) { p.state = 0; p.stopDone = true; }
                }
            } break;
            }
        }
        p.amt += ((moving ? 1.f : 0.f) - p.amt) * clampf(dt * 6.f, 0.f, 1.f);
        if (moving) p.ph += (mv / (1.4f * (p.h / 1.75f) * PS)) * 2.f * PI_F * dt;   // stride length scales with PS
        bool photo = p.behavior == 2 || (p.behavior == 0 && p.state == 2 && p.stopPhoto);
        p.photoAmt += ((photo ? 1.f : 0.f) - p.photoAmt) * clampf(dt * 3.f, 0.f, 1.f);
    }
}

static void limb(float r0, float r1, float len) { glPushMatrix(); glRotatef(90, 1, 0, 0); gluCylinder(quad, r0, r1, len, 8, 1); glPopMatrix(); }
static void ball(float r) { glutSolidSphere(r, 8, 6); }
static void col3(const float* c, float k = 1.f) { glColor3f(c[0] * k, c[1] * k, c[2] * k); }

static void drawPerson(const Person& p) {
    const float t = simT;
    const bool child = p.kind >= 2, female = (p.kind == 1 || p.kind == 3);
    const bool dress = female && p.style == 0, shorts = p.style == 2, longSl = (p.kind == 0 && p.style == 1);
    const float hs = p.hs, s = p.h / (1.55f + 0.215f * hs);
    const float amt = p.amt, pa = p.photoAmt;
    const float shW = female ? 0.175f : 0.20f, hipW = 0.09f;
    float bob = amt * 0.022f * fabsf(sinf(p.ph));
    bool watching = (p.behavior == 1 || p.state == 2);
    if (watching && child && p.pose == 1) bob += 0.03f * (0.5f + 0.5f * sinf(t * 5.f + p.lookPh));   // excited kid hops
    float floorY = (fabsf(p.z) > TANK_Z + LOBBY_L) ? TUNNEL_Y - 0.03f : TUNNEL_Y + 0.01f;

    glPushMatrix();
    glTranslatef(p.x, floorY + bob * s * PS, p.z);
    glRotatef(p.hd, 0, 1, 0);
    glRotatef(1.5f * sinf(t * 0.6f + p.lookPh) * (1.f - amt), 1, 0, 0);
    glScalef(s * PS, s * PS, s * PS);                    // real-world proportion with the tunnel and sea life

    // legs
    for (int sd = -1; sd <= 1; sd += 2) {
        float a = p.ph + (sd > 0 ? 0.f : PI_F);
        float sw = 30.f * amt * sinf(a), kn = 4.f + 40.f * amt * fmaxf(0.f, cosf(a));
        glPushMatrix();
        glTranslatef(0, 0.90f, sd * hipW);
        glRotatef(sw, 0, 0, 1);
        col3(dress ? p.shirt : p.pants);
        limb(0.085f, 0.062f, 0.45f);
        glTranslatef(0, -0.45f, 0);
        glRotatef(-kn, 0, 0, 1);
        col3((dress || shorts) ? p.skin : p.pants);
        limb(0.058f, 0.042f, 0.41f);
        glTranslatef(0, -0.41f, 0);
        glRotatef(kn - sw, 0, 0, 1);
        col3(p.shoe);
        glPushMatrix(); glTranslatef(0.05f, -0.005f, 0); glScalef(0.13f, 0.045f, 0.055f); ball(1.f); glPopMatrix();
        glPopMatrix();
    }
    // pelvis, skirt, torso
    col3(dress ? p.shirt : p.pants);
    glPushMatrix(); glTranslatef(0, 0.93f, 0); glScalef(female ? 0.14f : 0.13f, 0.11f, female ? 0.19f : 0.17f); ball(1.f); glPopMatrix();
    if (dress) { glPushMatrix(); glTranslatef(0, 1.0f, 0); limb(0.15f, 0.23f, 0.46f); glPopMatrix(); }
    col3(p.shirt);
    glPushMatrix();
    glTranslatef(0, 0.95f, 0); glRotatef(-90, 1, 0, 0); glScalef(0.75f, 1.f, 1.f);
    gluCylinder(quad, female ? 0.12f : 0.13f, female ? 0.145f : 0.165f, 0.50f, 10, 1);
    glPopMatrix();
    for (int sd = -1; sd <= 1; sd += 2) { glPushMatrix(); glTranslatef(0, 1.43f, sd * shW); ball(0.058f); glPopMatrix(); }
    col3(p.skin);
    glPushMatrix(); glTranslatef(0, 1.44f, 0); glRotatef(-90, 1, 0, 0); gluCylinder(quad, 0.045f, 0.040f, 0.12f, 8, 1); glPopMatrix();

    // arms
    for (int sd = -1; sd <= 1; sd += 2) {
        float legA = p.ph + (sd > 0 ? 0.f : PI_F);
        float swW = -26.f * amt * sinf(legA), elW = 10.f + 14.f * amt;
        float swP = 3.f + 2.f * sinf(t * 0.7f + p.lookPh + sd), elP = 8.f;
        int pp = watching ? p.pose : 0;
        if (pp == 1 && sd > 0) { swP = 80.f + 5.f * sinf(t * 1.3f + p.lookPh); elP = 6.f; }
        if (pp == 2 && sd > 0) { swP = 42.f; elP = 118.f; }
        if (pp == 2 && sd < 0) { swP = 20.f; elP = 45.f; }
        float sw = lerpf(swP, swW, amt), el = lerpf(elP, elW, amt);
        sw = lerpf(sw, 74.f, pa); el = lerpf(el, 86.f, pa);
        glPushMatrix();
        glTranslatef(0, 1.42f, sd * shW);
        glRotatef(sd * 18.f * pa, 0, 1, 0);
        glRotatef(sw, 0, 0, 1);
        col3(p.shirt); limb(0.047f, 0.038f, 0.29f);
        glTranslatef(0, -0.29f, 0);
        ball(0.040f);
        glRotatef(el, 0, 0, 1);
        col3(longSl ? p.shirt : p.skin); limb(0.038f, 0.031f, 0.27f);
        glTranslatef(0, -0.27f, 0);
        col3(p.skin); ball(0.040f);
        glPopMatrix();
    }

    // head
    float headY = 1.55f + 0.10f * hs;
    float yawL, pitL = p.pitch;
    if (watching) { yawL = 28.f * sinf(t * 0.35f + p.lookPh); pitL += 8.f + 10.f * sinf(t * 0.27f + p.lookPh * 1.7f); }
    else if (p.behavior == 2 || pa > 0.5f) { yawL = 4.f * sinf(t * 0.9f + p.lookPh); pitL += 6.f; }
    else yawL = 10.f * sinf(t * 0.5f + p.lookPh);
    glPushMatrix();
    glTranslatef(0, headY, 0);
    glRotatef(yawL, 0, 1, 0); glRotatef(pitL, 0, 0, 1);
    glScalef(hs, hs, hs);
    col3(p.skin);
    glPushMatrix(); glScalef(0.95f, 1.1f, 0.9f); glutSolidSphere(0.105f, 10, 8); glPopMatrix();
    col3(p.skin, 0.93f);
    glPushMatrix(); glTranslatef(0.103f, -0.005f, 0); ball(0.019f); glPopMatrix();
    for (int sd = -1; sd <= 1; sd += 2) {
        glColor3f(0.04f, 0.03f, 0.03f);
        glPushMatrix(); glTranslatef(0.093f, 0.022f, sd * 0.042f); ball(0.0125f); glPopMatrix();
    }
    glColor3f(0.65f, 0.22f, 0.25f);
    glPushMatrix(); glTranslatef(0.097f, -0.042f, 0); glScalef(0.3f, 0.35f, 1.3f); ball(0.022f); glPopMatrix();
    col3(p.hair);
    glPushMatrix(); glTranslatef(-0.02f, 0.045f, 0); glScalef(1.f, 0.98f, 1.f); glutSolidSphere(0.108f, 10, 8); glPopMatrix();
    if (female) { glPushMatrix(); glTranslatef(-0.065f, -0.10f, 0); glScalef(0.055f, child ? 0.11f : 0.16f, 0.095f); ball(1.f); glPopMatrix(); }
    if (p.acc == 2 && !female) {
        col3(p.extra);
        glPushMatrix(); glTranslatef(-0.01f, 0.07f, 0); glScalef(1.f, 0.55f, 1.f); glutSolidSphere(0.113f, 10, 8); glPopMatrix();
        glPushMatrix(); glTranslatef(0.105f, 0.06f, 0); glScalef(0.07f, 0.012f, 0.10f); glutSolidCube(1.0); glPopMatrix();
    }
    glPopMatrix();

    // accessories
    if (p.acc == 1) { col3(p.extra); glPushMatrix(); glTranslatef(-0.13f, 1.22f, 0); glScalef(0.12f, 0.30f, 0.22f); glutSolidCube(1.0); glPopMatrix(); }
    if (p.acc == 3) { col3(p.extra); glPushMatrix(); glTranslatef(0.02f, 0.92f, -0.25f); glScalef(0.08f, 0.18f, 0.20f); glutSolidCube(1.0); glPopMatrix(); }

    // camera / phone held up in front of the face + flash
    if (pa > 0.5f && p.cam) {
        if (p.cam == 2) {
            glColor3f(0.08f, 0.08f, 0.09f);
            glPushMatrix(); glTranslatef(0.34f, 1.60f, 0); glScalef(0.08f, 0.08f, 0.15f); glutSolidCube(1.0); glPopMatrix();
            glPushMatrix(); glTranslatef(0.38f, 1.60f, 0); glRotatef(90, 0, 1, 0); gluCylinder(quad, 0.03f, 0.035f, 0.09f, 8, 1); glPopMatrix();
        } else {
            glColor3f(0.05f, 0.05f, 0.07f);
            glPushMatrix(); glTranslatef(0.33f, 1.60f, 0); glScalef(0.012f, 0.14f, 0.07f); glutSolidCube(1.0); glPopMatrix();
        }
        float ft = fmodf(t + p.lookPh * 3.1f, p.flashPer);
        if (ft < 0.12f) {
            float a = 1.f - ft / 0.12f;
            glDisable(GL_LIGHTING); glEnable(GL_BLEND); glBlendFunc(GL_SRC_ALPHA, GL_ONE); glDepthMask(GL_FALSE);
            glColor4f(1.f, 1.f, 0.95f, a);
            glPushMatrix(); glTranslatef(0.43f, 1.60f, 0); glutSolidSphere(0.07f, 8, 6); glPopMatrix();
            glColor4f(1.f, 1.f, 0.9f, 0.18f * a);
            glPushMatrix(); glTranslatef(0.43f, 1.60f, 0); glutSolidSphere(0.40f, 10, 8); glPopMatrix();
            glDepthMask(GL_TRUE); glDisable(GL_BLEND); glEnable(GL_LIGHTING);
        }
    }
    glPopMatrix();
}

static void setAmbient(float r, float g, float b) { float a[4] = {r, g, b, 1}; glLightModelfv(GL_LIGHT_MODEL_AMBIENT, a); }
static void restoreAmbient() { float s = day; setAmbient(lerpf(0.03f, 0.22f, s), lerpf(0.06f, 0.38f, s), lerpf(0.12f, 0.50f, s)); }

static void drawPeople() {
    setSpec(0.05f, 8.f);
    for (size_t i = 0; i < people.size(); i++) {
        const Person& p = people[i];
        float dx = p.x - cam.x, dz = p.z - cam.z;
        if (dx * dx + dz * dz > 75.f * 75.f) continue;
        if (fabsf(p.z) > TANK_Z) setAmbient(0.62f, 0.62f, 0.60f);       // hall lighting
        else setAmbient(lerpf(0.34f, 0.22f, day), lerpf(0.30f, 0.38f, day), lerpf(0.24f, 0.50f, day));
        drawPerson(p);
    }
    restoreAmbient();
}

// ============================================================ BACKGROUND SOUND
// Priority:  1) settings.wav / settings.mp3   2) ambience.wav   3) synthesised underwater loop (no files needed).
// The file is looked for in the working folder, next to the program, and one folder above it
// (handy when running from a Visual Studio / Code::Blocks build folder).
// Windows : MCI (mp3, repeat) / PlaySound (wav).   macOS / Linux : external player in a child process.
static std::vector<unsigned char> wavData;
#ifndef _WIN32
static pid_t soundPid = 0;
#endif

static void buildUnderwaterWav() {
    const int SR = 22050, SEC = 18, N = SR * SEC, F = SR * 2;
    std::vector<float> b(N + F, 0.f);
    unsigned seed = 987654321u;
    auto rnd = [&]() -> float { seed = seed * 1664525u + 1013904223u; return ((seed >> 8) & 0xFFFF) / 32768.f - 1.f; };
    float l1 = 0, l2 = 0, l3 = 0, l4 = 0;
    for (int i = 0; i < N + F; i++) {
        float t = (float)i / SR, n = rnd();
        l1 += (n - l1) * 0.015f; l2 += (l1 - l2) * 0.015f;            // deep water rumble
        l3 += (n - l3) * 0.10f;  l4 += (n - l4) * 0.012f;
        float swirl = (l3 - l4) * (0.5f + 0.5f * sinf(2 * PI_F * t / 6.f + 1.f));   // slow swirling currents
        float drone = 0.10f * sinf(2 * PI_F * 55.f * t) + 0.06f * sinf(2 * PI_F * 82.5f * t) * (0.6f + 0.4f * sinf(2 * PI_F * t / 9.f))
                    + 0.03f * sinf(2 * PI_F * 110.f * t + 1.f);
        b[i] = 9.f * l2 + 0.8f * swirl + drone;
    }
    auto whale = [&](float t0, float dur, float f0, float f1, float amp) {
        int i0 = (int)(t0 * SR), n = (int)(dur * SR); float ph = 0;
        for (int k = 0; k < n && i0 + k < N + F; k++) {
            float u = (float)k / n, f = f0 + (f1 - f0) * u + 25.f * sinf(2 * PI_F * 3.f * u);
            ph += 2 * PI_F * f / SR;
            float env = sinf(PI_F * u); env *= env;
            b[i0 + k] += amp * env * (sinf(ph) + 0.4f * sinf(2 * ph) + 0.2f * sinf(3 * ph));
        }
    };
    whale(3.5f, 3.2f, 160, 300, 0.09f); whale(11.0f, 4.0f, 260, 140, 0.08f); whale(14.5f, 3.0f, 200, 320, 0.05f);
    for (int c = 0; c < 14; c++) {                                    // clusters of rising bubble bloops
        float tc = (rnd() * 0.5f + 0.5f) * (SEC - 0.6f);
        int nb = 3 + (int)((rnd() * 0.5f + 0.5f) * 4.f);
        for (int q = 0; q < nb; q++) {
            float t0 = tc + q * (0.05f + (rnd() * 0.5f + 0.5f) * 0.07f);
            float f0 = 350.f + (rnd() * 0.5f + 0.5f) * 900.f, amp = 0.03f + (rnd() * 0.5f + 0.5f) * 0.06f, ph = 0;
            int i0 = (int)(t0 * SR), n = (int)(SR * 0.09f);
            for (int k = 0; k < n && i0 + k < N + F; k++) {
                float u = (float)k / SR; ph += 2 * PI_F * f0 * (1.f + 9.f * u) / SR;
                b[i0 + k] += amp * expf(-u * 45.f) * sinf(ph);
            }
        }
    }
    std::vector<float> o(N);
    for (int i = 0; i < N; i++) {                                     // seamless loop: blend the overlap into the start
        if (i < F) { float w = (float)i / F; o[i] = b[i] * w + b[N + i] * (1.f - w); } else o[i] = b[i];
    }
    float pk = 0.001f;
    for (int i = 0; i < N; i++) pk = fmaxf(pk, fabsf(o[i]));
    wavData.clear();
    auto w32 = [&](unsigned v) { for (int i = 0; i < 4; i++) wavData.push_back((unsigned char)((v >> (8 * i)) & 255)); };
    auto w16 = [&](unsigned v) { for (int i = 0; i < 2; i++) wavData.push_back((unsigned char)((v >> (8 * i)) & 255)); };
    const char* riff = "RIFF"; const char* wave = "WAVEfmt "; const char* dat = "data";
    for (int i = 0; i < 4; i++) wavData.push_back((unsigned char)riff[i]);
    w32(36 + N * 2);
    for (int i = 0; i < 8; i++) wavData.push_back((unsigned char)wave[i]);
    w32(16); w16(1); w16(1); w32(SR); w32(SR * 2); w16(2); w16(16);
    for (int i = 0; i < 4; i++) wavData.push_back((unsigned char)dat[i]);
    w32(N * 2);
    for (int i = 0; i < N; i++) { int v = (int)(o[i] / pk * 0.7f * 32767.f); w16((unsigned)(v & 0xFFFF)); }
}

#ifdef _WIN32
static bool mciOpen = false;
#endif

static bool fileExists(const char* path) {
    FILE* t = fopen(path, "rb");
    if (!t) return false;
    fclose(t);
    return true;
}

// look for a user-supplied file: working folder, program folder, then the folder above the program
static bool findUserFile(const char* name, char* out, size_t n) {
    if (fileExists(name)) {
        snprintf(out, n, "%s", name);
#ifdef _WIN32
        char full[MAX_PATH]; if (GetFullPathNameA(name, MAX_PATH, full, NULL)) snprintf(out, n, "%s", full);
#else
        char cwd[900];
        if (name[0] != '/' && getcwd(cwd, sizeof(cwd))) snprintf(out, n, "%s/%s", cwd, name);   // absolute path for the player
#endif
        return true;
    }
#ifdef _WIN32
    char exe[MAX_PATH]; DWORD len = GetModuleFileNameA(NULL, exe, MAX_PATH);
    if (len > 0 && len < MAX_PATH) {
        char* sl = strrchr(exe, '\\');
        if (sl) {
            *(sl + 1) = 0;
            snprintf(out, n, "%s%s", exe, name);
            if (fileExists(out)) return true;
            snprintf(out, n, "%s..\\%s", exe, name);
            if (fileExists(out)) return true;
        }
    }
#endif
    return false;
}

static void stopSound() {
#ifdef _WIN32
    if (mciOpen) { mciSendStringA("stop bg", NULL, 0, NULL); mciSendStringA("close bg", NULL, 0, NULL); mciOpen = false; }
    PlaySoundA(NULL, NULL, 0);
#else
    if (soundPid > 0) { kill(-soundPid, SIGTERM); kill(soundPid, SIGTERM); waitpid(soundPid, NULL, WNOHANG); soundPid = 0; }
#endif
}

static void startSound() {
    char path[1024] = "";
    bool found = false, isMp3 = false;
    if (findUserFile("settings.wav", path, sizeof(path))) found = true;
    else if (findUserFile("settings.mp3", path, sizeof(path))) { found = true; isMp3 = true; }
    else if (findUserFile("ambience.wav", path, sizeof(path))) found = true;

    if (found) fprintf(stderr, "[sound] using %s\n", path);
    else {
        fprintf(stderr, "[sound] no settings.wav / settings.mp3 found - using the generated underwater loop\n");
        if (wavData.empty()) buildUnderwaterWav();
    }
#ifdef _WIN32
    if (found && isMp3) {
        char shortp[MAX_PATH * 2];
        const char* use = path;
        if (GetShortPathNameA(path, shortp, sizeof(shortp)) > 0) use = shortp;
        char cmd[2300];
        mciSendStringA("close bg", NULL, 0, NULL);
        snprintf(cmd, sizeof(cmd), "open \"%s\" type mpegvideo alias bg", use);
        MCIERROR err = mciSendStringA(cmd, NULL, 0, NULL);
        if (err != 0) {
            snprintf(cmd, sizeof(cmd), "open \"%s\" alias bg", use);
            err = mciSendStringA(cmd, NULL, 0, NULL);
        }
        if (err == 0) {
            mciSendStringA("setaudio bg volume to 700", NULL, 0, NULL);
            if (mciSendStringA("play bg repeat", NULL, 0, NULL) == 0) { mciOpen = true; return; }
            mciSendStringA("close bg", NULL, 0, NULL);
        }
        char msg[256]; msg[0] = 0; mciGetErrorStringA(err, msg, sizeof(msg));
        fprintf(stderr, "[sound] could not play the mp3 (%s) - using the generated loop\n", msg);
        found = false;
        if (wavData.empty()) buildUnderwaterWav();
    }
    if (found && !isMp3) {                       // your WAV file, looped
        if (PlaySoundA(path, NULL, SND_FILENAME | SND_ASYNC | SND_LOOP | SND_NODEFAULT)) return;
        fprintf(stderr, "[sound] PlaySound could not play the wav (must be PCM) - using the generated loop\n");
        if (wavData.empty()) buildUnderwaterWav();
    }
    PlaySoundA((LPCSTR)wavData.data(), NULL, SND_MEMORY | SND_ASYNC | SND_LOOP | SND_NODEFAULT);
#else
    if (soundPid > 0) return;
    const char* use = "/tmp/sea_aquarium_ambience.wav";
    if (found) use = path;
    else {
        FILE* f = fopen(use, "wb");
        if (!f) return;
        fwrite(wavData.data(), 1, wavData.size(), f); fclose(f);
    }
    char cmd[3000];
  #ifdef __APPLE__
    snprintf(cmd, sizeof(cmd), "afplay '%s' >/dev/null 2>&1", use);
  #else
    snprintf(cmd, sizeof(cmd), "mpg123 -q '%s' >/dev/null 2>&1 || ffplay -nodisp -autoexit -loglevel quiet '%s' >/dev/null 2>&1 || paplay '%s' >/dev/null 2>&1 || aplay -q '%s' >/dev/null 2>&1 || play -q '%s' >/dev/null 2>&1", use, use, use, use, use);
  #endif
    pid_t pid = fork();
    if (pid == 0) {
        setpgid(0, 0);
        int fails = 0;
        for (;;) { int r = system(cmd); if (r != 0) { if (++fails > 3) _exit(0); sleep(2); } else fails = 0; }
    } else if (pid > 0) { setpgid(pid, pid); soundPid = pid; }
#endif
}
// ================================================================ MAIN LOOP
static void display() {
    float fc[4]; fogColorNow(fc);
    glClearColor(fc[0], fc[1], fc[2], 1.f);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

    glMatrixMode(GL_PROJECTION); glLoadIdentity();
    gluPerspective(62.0, (double)winW / (double)winH, 0.1, 260.0);
    glMatrixMode(GL_MODELVIEW); glLoadIdentity();
    float cp = cosf(camPitch), sp = sinf(camPitch);
    gluLookAt(cam.x, cam.y, cam.z,
              cam.x + sinf(camYaw) * cp, cam.y + sp, cam.z - cosf(camYaw) * cp, 0, 1, 0);

    setupLights(); setupFog();
    drawWalls();
    drawLobby(1);
    drawLobby(-1);
    drawSeaFloor();
    setSpec(0.08f, 12.f);
    glCallList(staticList);
    glCallList(tunnelList);
    drawTunnelLights();
    drawKelp();
    drawFans();
    drawAnemones();
    drawCrabs();
    setSpec(0.35f, 30.f);
    for (size_t i = 0; i < fish.size(); i++) drawFish(fish[i]);
    for (int k = 0; k < NSHARK; k++) {
        static const float scl[NSHARK] = {1.25f, 0.8f, 1.1f};
        drawShark(sharkPoseK(k, simT), scl[k], k, k * 1.7f);
    }
    {
        static const float rs[NRAY] = {1.f, 0.75f, 1.3f};
        for (int k = 0; k < NRAY; k++) drawRay(rayPoseK(k, simT), k * 2.f, rs[k]);
        static const float ts[NTURTLE] = {1.f, 0.8f, 1.2f, 0.7f};
        for (int k = 0; k < NTURTLE; k++) drawTurtle(turtlePoseK(k, simT), ts[k], k * 1.3f);
    }
    for (int k = 0; k < NOCTO; k++) drawOctopus(k);

    {   // sea snakes
        static const float cream[3] = {0.88f, 0.92f, 0.95f}, black[3] = {0.06f, 0.07f, 0.09f};
        static const float yel[3] = {0.95f, 0.80f, 0.15f}, olive[3] = {0.14f, 0.16f, 0.08f};
        drawSeaSnake(snakePoseK(0, simT), false, 1.0f, 0.f, cream, black);
        drawSeaSnake(snakePoseK(1, simT), true, 1.0f, 1.7f, cream, olive);
        drawSeaSnake(snakePoseK(2, simT), false, 0.9f, 3.1f, yel, black);
    }
    drawSeahorses();
    for (int k = 0; k < NDIVER; k++) drawDiver(k);
    for (int k = 0; k < NMERMAID; k++) drawMermaid(k);
    drawPeople();

    drawCaustics();
    drawSurface();
    drawRays();
    drawJellies();
    drawBubbles();
    for (int k = 0; k < NMERMAID; k++) drawGlitter(k);
    drawGlass();
    drawHUD();
    glutSwapBuffers();
}

static void update(float dt) {
    simT += dt;
    if (autoCycle) { cycPhase += dt * 0.06f; dayTarget = clampf(0.5f + 0.75f * sinf(cycPhase), 0.f, 1.f); }
    float diff = dayTarget - dayMix, step = dt * (autoCycle ? 2.0f : 0.35f);
    if (fabsf(diff) <= step) dayMix = dayTarget; else dayMix += diff > 0 ? step : -step;
    day = smooth01(dayMix);

    updateFish(dt);
    updatePeople(dt);
    for (size_t i = 0; i < bubbles.size(); i++) {
        Bubble& b = bubbles[i];
        b.p.y += b.spd * dt; b.p.x += sinf(simT * 3.f + b.ph) * 0.3f * dt;
        if (b.p.y > WATER_H) respawnBubble(b, false);
    }
    for (size_t i = 0; i < snow.size(); i++) {
        V3& s = snow[i];
        s.y -= dt * 0.35f; s.x += sinf(simT * 0.5f + s.z) * 0.2f * dt;
        if (s.y < floorH(s.x, s.z)) s.y = WATER_H;
    }

    // every scuba diver exhales a burst of bubbles every ~1.5 s
    dbTimer -= dt;
    if (dbTimer < 0.f) {
        dbTimer = 1.5f;
        for (int d = 0; d < NDIVER; d++) {
            Pose ds = diverPoseK(d, simT);
            V3 rp = poseXform(ds, 1.05f, -0.12f, 0.f, 1.5f);
            for (int i = 0; i < 5; i++) {
                DBub b;
                b.p = rp + V3(frand(-0.1f, 0.1f), frand(0.f, 0.4f), frand(-0.1f, 0.1f));
                b.r = frand(0.06f, 0.16f); b.spd = 1.6f + b.r * 8.f; b.ph = frand(0, 6.28f);
                dbubs.push_back(b);
            }
        }
    }
    for (size_t i = 0; i < dbubs.size();) {
        DBub& b = dbubs[i];
        b.p.y += b.spd * dt; b.p.x += sinf(simT * 4.f + b.ph) * 0.25f * dt; b.r += 0.02f * dt;
        if (b.p.y > WATER_H) { dbubs[i] = dbubs.back(); dbubs.pop_back(); } else i++;
    }

    // camera
    if (spKeys[GLUT_KEY_LEFT])  camYaw -= 1.6f * dt;
    if (spKeys[GLUT_KEY_RIGHT]) camYaw += 1.6f * dt;
    if (spKeys[GLUT_KEY_UP])    camPitch += 1.2f * dt;
    if (spKeys[GLUT_KEY_DOWN])  camPitch -= 1.2f * dt;
    camPitch = clampf(camPitch, -1.4f, 1.4f);
    float v = (fastMove ? 24.f : 9.f) * dt;
    V3 fwd(sinf(camYaw) * cosf(camPitch), sinf(camPitch), -cosf(camYaw) * cosf(camPitch));
    V3 right(cosf(camYaw), 0, sinf(camYaw));
    if (keys['w']) cam += fwd * v;
    if (keys['s']) cam -= fwd * v;
    if (keys['d']) cam += right * v;
    if (keys['a']) cam -= right * v;
    if (keys['e']) cam.y += v;
    if (keys['q']) cam.y -= v;

    // movement limits: free flight in the tank, entrance / exit halls reachable only through the tunnel mouth
    const float limZ = TANK_Z - 1.f, hallZ = TANK_Z + LOBBY_L - 0.8f;
    float archTop = TUNNEL_Y + sqrtf(fmaxf(0.f, TUNNEL_R * TUNNEL_R - cam.x * cam.x));
    bool mouth = fabsf(cam.x) < TUNNEL_R - 1.f && cam.y < archTop - 1.f;
    if (fabsf(cam.z) > TANK_Z + 0.5f) inLobbyZone = true;
    else if (fabsf(cam.z) < TANK_Z - 0.5f) inLobbyZone = false;
    if (inLobbyZone) {
        cam.z = clampf(cam.z, -hallZ, hallZ);
        if (fabsf(cam.z) < TANK_Z + 0.5f) {                       // inside the portal
            cam.x = clampf(cam.x, -(TUNNEL_R - 1.2f), TUNNEL_R - 1.2f);
            float at = TUNNEL_Y + sqrtf(fmaxf(0.f, TUNNEL_R * TUNNEL_R - cam.x * cam.x));
            cam.y = clampf(cam.y, TUNNEL_Y + 0.6f, at - 1.0f);
        } else {
            cam.x = clampf(cam.x, -(LOBBY_W - 1.f), LOBBY_W - 1.f);
            cam.y = clampf(cam.y, TUNNEL_Y + 0.8f, LOBBY_H - 0.8f);
        }
    } else {
        cam.x = clampf(cam.x, -TANK_X + 1.f, TANK_X - 1.f);
        cam.y = clampf(cam.y, 0.4f, WATER_H - 0.6f);
        if (fabsf(cam.z) > limZ) {
            if (mouth) cam.z = clampf(cam.z, -hallZ, hallZ);
            else       cam.z = clampf(cam.z, -limZ, limZ);
        }
    }
    float lm = smoothstepf(TANK_Z + 0.5f, TANK_Z + 3.5f, fabsf(cam.z));
    lobbyMix += (lm - lobbyMix) * clampf(dt * 6.f, 0.f, 1.f);

    fpsAcc += dt; frames++;
    if (fpsAcc >= 0.5f) { fps = frames / fpsAcc; frames = 0; fpsAcc = 0; }
}

static void idle() {
    int now = glutGet(GLUT_ELAPSED_TIME);
    float dt = (now - lastMs) / 1000.f; lastMs = now;
    if (dt > 0.05f) dt = 0.05f;
    update(dt);
    glutPostRedisplay();
}

static void reshape(int w, int h) { winW = w; winH = h > 0 ? h : 1; glViewport(0, 0, winW, winH); }

static void keyDown(unsigned char k, int, int) {
    fastMove = (glutGetModifiers() & GLUT_ACTIVE_SHIFT) != 0;
    if (k >= 'A' && k <= 'Z') k = (unsigned char)(k - 'A' + 'a');
    keys[k] = true;
    if (k == 27) exit(0);
    if (k == 'n') { autoCycle = false; dayTarget = dayTarget > 0.5f ? 0.f : 1.f; }
    if (k == 'c') { autoCycle = !autoCycle; if (autoCycle) cycPhase = (dayTarget > 0.5f) ? 1.57f : -1.57f; }
    if (k == 'h') showHud = !showHud;
    if (k == 'm') { soundOn = !soundOn; if (soundOn) startSound(); else stopSound(); }
    if (k == 't') { cam = V3(0, EYE_H, TANK_Z + LOBBY_L - 3.f); camYaw = 0; camPitch = 0; inLobbyZone = true; }
}
static void keyUp(unsigned char k, int, int) {
    fastMove = (glutGetModifiers() & GLUT_ACTIVE_SHIFT) != 0;
    if (k >= 'A' && k <= 'Z') k = (unsigned char)(k - 'A' + 'a');
    keys[k] = false;
}
static void specialDown(int k, int, int) { if (k < 256) spKeys[k] = true; }
static void specialUp(int k, int, int)   { if (k < 256) spKeys[k] = false; }
static void mouseBtn(int b, int s, int x, int y) {
    if (b == GLUT_LEFT_BUTTON) { dragging = (s == GLUT_DOWN); lastMX = x; lastMY = y; }
}
static void mouseMove(int x, int y) {
    if (!dragging) return;
    camYaw += (x - lastMX) * 0.005f;
    camPitch = clampf(camPitch - (y - lastMY) * 0.005f, -1.4f, 1.4f);
    lastMX = x; lastMY = y;
}

static void initGL() {
    glEnable(GL_DEPTH_TEST);
    glEnable(GL_LIGHTING); glEnable(GL_LIGHT0); glEnable(GL_LIGHT1); glEnable(GL_LIGHT2);
    glLightModeli(GL_LIGHT_MODEL_TWO_SIDE, GL_TRUE);
    glEnable(GL_COLOR_MATERIAL);
    glColorMaterial(GL_FRONT_AND_BACK, GL_AMBIENT_AND_DIFFUSE);
    glEnable(GL_NORMALIZE);
    glShadeModel(GL_SMOOTH);
    glHint(GL_FOG_HINT, GL_NICEST);
    glHint(GL_PERSPECTIVE_CORRECTION_HINT, GL_NICEST);
    glPolygonMode(GL_FRONT_AND_BACK, GL_FILL);
    quad = gluNewQuadric();
    gluQuadricNormals(quad, GLU_SMOOTH);
    makeSandTexture();
    makeCausticTexture();
    buildFloor(); buildStatic(); buildTunnel(); buildJellyBell(); buildFans();
    srand(2024);
    initKelp(); initReef(); initHorses(); initFish(); initParticles(); initPeople();
}

int main(int argc, char** argv) {
    startSound();                 // settings.mp3 if present, otherwise the generated loop
    atexit(stopSound);
    glutInit(&argc, argv);
    glutInitDisplayMode(GLUT_DOUBLE | GLUT_RGB | GLUT_DEPTH | GLUT_MULTISAMPLE);
    glutInitWindowSize(winW, winH);
    glutCreateWindow("Sea Aquarium - OpenGL / FreeGLUT");
    initGL();
    glutDisplayFunc(display);
    glutReshapeFunc(reshape);
    glutIdleFunc(idle);
    glutKeyboardFunc(keyDown);
    glutKeyboardUpFunc(keyUp);
    glutSpecialFunc(specialDown);
    glutSpecialUpFunc(specialUp);
    glutMouseFunc(mouseBtn);
    glutMotionFunc(mouseMove);
    glutIgnoreKeyRepeat(1);
    lastMs = glutGet(GLUT_ELAPSED_TIME);
    glutMainLoop();
    return 0;
}
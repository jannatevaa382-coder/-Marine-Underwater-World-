// ============================================================================
// MARINE WONDERLAND - FULL 3D UNDERWATER WORLD
// Converted from the supplied 2D BGI/graphics.h project to OpenGL.
// Preserves the original scene objects, animation ideas, day/night mode,
// pause/reset controls, bubbles, schools of fish, shark chase, and environment.
// Build (MinGW): g++ main.cpp -o Underwater3D.exe -std=c++17 -lglew32 -lglfw3 -lopengl32 -lgdi32
// Run: .\Underwater3D.exe
// Controls: ESC = Exit | P = Pause | R = Reset | N = Day/Night
// ============================================================================

#include <GL/glew.h>
#include <GLFW/glfw3.h>

#include <cmath>
#include <cstdlib>
#include <ctime>
#include <iostream>
#include <algorithm>
#include <string>
#include <vector>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

// ----------------------------------------------------------------------------
// Window and world configuration
// ----------------------------------------------------------------------------

const int WINDOW_WIDTH = 1200;
const int WINDOW_HEIGHT = 680;
const float PI = 3.14159265358979323846f;
const float WORLD_LEFT = -12.0f;
const float WORLD_RIGHT = 12.0f;
const float WORLD_BOTTOM = -6.8f;
const float WORLD_TOP = 6.8f;

// The original 2D drawing used 1200 x 680 pixels. These helpers map those
// coordinates into the 3D world so the layout remains recognizable.
float pixelX(float x)
{
    return -12.0f + (x / 1200.0f) * 24.0f;
}

float pixelY(float y)
{
    return 6.8f - (y / 680.0f) * 13.6f;
}

float scalePixel(float value)
{
    return value / 50.0f;
}

float radians(float degrees)
{
    return degrees * PI / 180.0f;
}

float clampValue(float value, float low, float high)
{
    return std::max(low, std::min(value, high));
}

struct Vec3
{
    float x;
    float y;
    float z;

    Vec3() : x(0), y(0), z(0) {}
    Vec3(float px, float py, float pz) : x(px), y(py), z(pz) {}
};

Vec3 add3(const Vec3& a, const Vec3& b)
{
    return Vec3(a.x + b.x, a.y + b.y, a.z + b.z);
}

Vec3 subtract3(const Vec3& a, const Vec3& b)
{
    return Vec3(a.x - b.x, a.y - b.y, a.z - b.z);
}

Vec3 multiply3(const Vec3& a, float amount)
{
    return Vec3(a.x * amount, a.y * amount, a.z * amount);
}

float dot3(const Vec3& a, const Vec3& b)
{
    return a.x * b.x + a.y * b.y + a.z * b.z;
}

Vec3 cross3(const Vec3& a, const Vec3& b)
{
    return Vec3(
        a.y * b.z - a.z * b.y,
        a.z * b.x - a.x * b.z,
        a.x * b.y - a.y * b.x
    );
}

float length3(const Vec3& value)
{
    return std::sqrt(dot3(value, value));
}

Vec3 normalize3(const Vec3& value)
{
    float len = length3(value);
    if (len < 0.0001f) return Vec3(0, 1, 0);
    return multiply3(value, 1.0f / len);
}

// ----------------------------------------------------------------------------
// Color palette (RGB values are normalized by setColor).
// ----------------------------------------------------------------------------

struct Color
{
    float r;
    float g;
    float b;

    Color() : r(1), g(1), b(1) {}
    Color(float red, float green, float blue)
        : r(red), g(green), b(blue) {}
};

const Color DEEP_BLUE(0.00f, 0.08f, 0.28f);
const Color MID_BLUE(0.00f, 0.34f, 0.58f);
const Color AQUA(0.28f, 0.86f, 0.90f);
const Color SAND(0.90f, 0.72f, 0.46f);
const Color GREEN(0.14f, 0.69f, 0.29f);
const Color DARK_GREEN(0.05f, 0.40f, 0.20f);
const Color PINK(0.92f, 0.20f, 0.53f);
const Color PURPLE(0.55f, 0.23f, 0.78f);
const Color ORANGE(1.00f, 0.48f, 0.06f);
const Color GOLD(1.00f, 0.78f, 0.12f);
const Color WHITE(1.00f, 1.00f, 1.00f);
const Color BLACK(0.015f, 0.02f, 0.035f);
const Color CORAL_RED(0.90f, 0.25f, 0.20f);
const Color TURQUOISE(0.10f, 0.75f, 0.75f);

// ----------------------------------------------------------------------------
// OpenGL material and transformation helpers.
// ----------------------------------------------------------------------------

void setColor(const Color& color, float alpha = 1.0f)
{
    glColor4f(color.r, color.g, color.b, alpha);
    GLfloat diffuse[] = { color.r, color.g, color.b, alpha };
    GLfloat ambient[] = {
        color.r * 0.32f,
        color.g * 0.32f,
        color.b * 0.32f,
        alpha
    };
    GLfloat specular[] = { 0.30f, 0.30f, 0.30f, alpha };
    glMaterialfv(GL_FRONT_AND_BACK, GL_DIFFUSE, diffuse);
    glMaterialfv(GL_FRONT_AND_BACK, GL_AMBIENT, ambient);
    glMaterialfv(GL_FRONT_AND_BACK, GL_SPECULAR, specular);
    glMaterialf(GL_FRONT_AND_BACK, GL_SHININESS, 28.0f);
}

void setEmission(const Color& color, float amount)
{
    GLfloat emission[] = {
        color.r * amount,
        color.g * amount,
        color.b * amount,
        1.0f
    };
    glMaterialfv(GL_FRONT_AND_BACK, GL_EMISSION, emission);
}

void clearEmission()
{
    GLfloat emission[] = { 0, 0, 0, 1 };
    glMaterialfv(GL_FRONT_AND_BACK, GL_EMISSION, emission);
}

void drawLine3D(const Vec3& a, const Vec3& b, const Color& color,
                float width = 1.5f)
{
    glDisable(GL_LIGHTING);
    glLineWidth(width);
    glColor3f(color.r, color.g, color.b);
    glBegin(GL_LINES);
    glVertex3f(a.x, a.y, a.z);
    glVertex3f(b.x, b.y, b.z);
    glEnd();
    glLineWidth(1.0f);
    glEnable(GL_LIGHTING);
}

// ----------------------------------------------------------------------------
// Primitive 1: UV sphere. Used for fish bodies, eyes, bubbles, planets,
// coral bulbs, shells, rocks, and many other rounded 3D objects.
// ----------------------------------------------------------------------------

void drawSphere(float radius, int slices = 18, int stacks = 12)
{
    for (int stack = 0; stack < stacks; ++stack)
    {
        float lat0 = -PI / 2.0f + PI * stack / stacks;
        float lat1 = -PI / 2.0f + PI * (stack + 1) / stacks;

        glBegin(GL_QUAD_STRIP);

        for (int slice = 0; slice <= slices; ++slice)
        {
            float longitude = 2.0f * PI * slice / slices;
            float c = std::cos(longitude);
            float s = std::sin(longitude);

            float x0 = std::cos(lat0) * c;
            float y0 = std::sin(lat0);
            float z0 = std::cos(lat0) * s;

            float x1 = std::cos(lat1) * c;
            float y1 = std::sin(lat1);
            float z1 = std::cos(lat1) * s;

            glNormal3f(x0, y0, z0);
            glVertex3f(radius * x0, radius * y0, radius * z0);

            glNormal3f(x1, y1, z1);
            glVertex3f(radius * x1, radius * y1, radius * z1);
        }

        glEnd();
    }
}

void drawEllipsoid(float sx, float sy, float sz,
                   const Color& color, int slices = 20, int stacks = 14)
{
    glPushMatrix();
    glScalef(sx, sy, sz);
    setColor(color);
    drawSphere(1.0f, slices, stacks);
    glPopMatrix();
}

void drawSphereAt(const Vec3& position, float radius, const Color& color)
{
    glPushMatrix();
    glTranslatef(position.x, position.y, position.z);
    setColor(color);
    drawSphere(radius);
    glPopMatrix();
}

// ----------------------------------------------------------------------------
// Primitive 2: cylinder with optional end caps.
// ----------------------------------------------------------------------------

void drawCylinder(float radius, float height, const Color& color,
                  int slices = 16, bool caps = true)
{
    setColor(color);

    glBegin(GL_QUAD_STRIP);
    for (int i = 0; i <= slices; ++i)
    {
        float angle = 2.0f * PI * i / slices;
        float x = std::cos(angle);
        float z = std::sin(angle);

        glNormal3f(x, 0, z);
        glVertex3f(radius * x, 0, radius * z);
        glVertex3f(radius * x, height, radius * z);
    }
    glEnd();

    if (caps)
    {
        glBegin(GL_TRIANGLE_FAN);
        glNormal3f(0, -1, 0);
        glVertex3f(0, 0, 0);
        for (int i = 0; i <= slices; ++i)
        {
            float a = 2.0f * PI * i / slices;
            glVertex3f(radius * std::cos(a), 0,
                       radius * std::sin(a));
        }
        glEnd();

        glBegin(GL_TRIANGLE_FAN);
        glNormal3f(0, 1, 0);
        glVertex3f(0, height, 0);
        for (int i = 0; i <= slices; ++i)
        {
            float a = -2.0f * PI * i / slices;
            glVertex3f(radius * std::cos(a), height,
                       radius * std::sin(a));
        }
        glEnd();
    }
}

// ----------------------------------------------------------------------------
// Primitive 3: cone.
// ----------------------------------------------------------------------------

void drawCone(float baseRadius, float height, const Color& color,
              int slices = 16)
{
    setColor(color);
    glBegin(GL_TRIANGLE_FAN);
    glNormal3f(0, -1, 0);
    glVertex3f(0, 0, 0);
    for (int i = 0; i <= slices; ++i)
    {
        float a = 2.0f * PI * i / slices;
        glVertex3f(baseRadius * std::cos(a), 0,
                   baseRadius * std::sin(a));
    }
    glEnd();

    glBegin(GL_TRIANGLE_FAN);
    glVertex3f(0, height, 0);
    for (int i = 0; i <= slices; ++i)
    {
        float a = 2.0f * PI * i / slices;
        float nx = std::cos(a);
        float nz = std::sin(a);
        glNormal3f(nx, baseRadius / height, nz);
        glVertex3f(baseRadius * std::cos(a), 0,
                   baseRadius * std::sin(a));
    }
    glEnd();
}

// ----------------------------------------------------------------------------
// Primitive 4: cuboid. The 2D rectangle/chest/ship parts become 3D boxes.
// ----------------------------------------------------------------------------

void drawBox(float sx, float sy, float sz, const Color& color)
{
    float x = sx / 2.0f;
    float y = sy / 2.0f;
    float z = sz / 2.0f;

    setColor(color);

    glBegin(GL_QUADS);

    // Front
    glNormal3f(0, 0, 1);
    glVertex3f(-x, -y, z);
    glVertex3f(x, -y, z);
    glVertex3f(x, y, z);
    glVertex3f(-x, y, z);

    // Back
    glNormal3f(0, 0, -1);
    glVertex3f(x, -y, -z);
    glVertex3f(-x, -y, -z);
    glVertex3f(-x, y, -z);
    glVertex3f(x, y, -z);

    // Left
    glNormal3f(-1, 0, 0);
    glVertex3f(-x, -y, -z);
    glVertex3f(-x, -y, z);
    glVertex3f(-x, y, z);
    glVertex3f(-x, y, -z);

    // Right
    glNormal3f(1, 0, 0);
    glVertex3f(x, -y, z);
    glVertex3f(x, -y, -z);
    glVertex3f(x, y, -z);
    glVertex3f(x, y, z);

    // Top
    glNormal3f(0, 1, 0);
    glVertex3f(-x, y, z);
    glVertex3f(x, y, z);
    glVertex3f(x, y, -z);
    glVertex3f(-x, y, -z);

    // Bottom
    glNormal3f(0, -1, 0);
    glVertex3f(-x, -y, -z);
    glVertex3f(x, -y, -z);
    glVertex3f(x, -y, z);
    glVertex3f(-x, -y, z);

    glEnd();
}

// ----------------------------------------------------------------------------
// Primitive 5: triangular prism. Fins and tails use real 3D thickness.
// ----------------------------------------------------------------------------

void drawTriangularPrism(float width, float height, float depth,
                         const Color& color)
{
    float w = width / 2.0f;
    float d = depth / 2.0f;

    setColor(color);
    glBegin(GL_TRIANGLES);

    // Front triangle
    glNormal3f(0, 0, 1);
    glVertex3f(-w, 0, d);
    glVertex3f(w, 0, d);
    glVertex3f(0, height, d);

    // Back triangle
    glNormal3f(0, 0, -1);
    glVertex3f(w, 0, -d);
    glVertex3f(-w, 0, -d);
    glVertex3f(0, height, -d);

    glEnd();

    glBegin(GL_QUADS);
    glVertex3f(-w, 0, d);
    glVertex3f(-w, 0, -d);
    glVertex3f(0, height, -d);
    glVertex3f(0, height, d);

    glVertex3f(w, 0, -d);
    glVertex3f(w, 0, d);
    glVertex3f(0, height, d);
    glVertex3f(0, height, -d);

    glVertex3f(-w, 0, d);
    glVertex3f(w, 0, d);
    glVertex3f(w, 0, -d);
    glVertex3f(-w, 0, -d);
    glEnd();
}

// ----------------------------------------------------------------------------
// 3D DDA line algorithm. This is the 3D equivalent of the original 2D DDA.
// ----------------------------------------------------------------------------

void ddaLine3D(const Vec3& start, const Vec3& finish,
               const Color& color, float thickness = 1.5f)
{
    float dx = finish.x - start.x;
    float dy = finish.y - start.y;
    float dz = finish.z - start.z;

    int steps = static_cast<int>(
        std::max(std::fabs(dx),
        std::max(std::fabs(dy), std::fabs(dz))) * 20.0f
    );

    if (steps < 1) steps = 1;

    glDisable(GL_LIGHTING);
    glColor3f(color.r, color.g, color.b);
    glPointSize(thickness);
    glBegin(GL_POINTS);

    for (int i = 0; i <= steps; ++i)
    {
        float t = static_cast<float>(i) / steps;
        glVertex3f(
            start.x + dx * t,
            start.y + dy * t,
            start.z + dz * t
        );
    }

    glEnd();
    glPointSize(1.0f);
    glEnable(GL_LIGHTING);
}

// ----------------------------------------------------------------------------
// 3D Bresenham line algorithm using integer voxel coordinates.
// ----------------------------------------------------------------------------

void bresenhamLine3D(int x1, int y1, int z1,
                     int x2, int y2, int z2,
                     const Color& color)
{
    int dx = std::abs(x2 - x1);
    int dy = std::abs(y2 - y1);
    int dz = std::abs(z2 - z1);

    int xs = (x2 > x1) ? 1 : -1;
    int ys = (y2 > y1) ? 1 : -1;
    int zs = (z2 > z1) ? 1 : -1;

    glDisable(GL_LIGHTING);
    glColor3f(color.r, color.g, color.b);
    glPointSize(2.0f);
    glBegin(GL_POINTS);

    if (dx >= dy && dx >= dz)
    {
        int p1 = 2 * dy - dx;
        int p2 = 2 * dz - dx;

        while (x1 != x2)
        {
            glVertex3f(x1 * 0.025f, y1 * 0.025f, z1 * 0.025f);
            x1 += xs;

            if (p1 >= 0) { y1 += ys; p1 -= 2 * dx; }
            if (p2 >= 0) { z1 += zs; p2 -= 2 * dx; }

            p1 += 2 * dy;
            p2 += 2 * dz;
        }
    }
    else if (dy >= dx && dy >= dz)
    {
        int p1 = 2 * dx - dy;
        int p2 = 2 * dz - dy;

        while (y1 != y2)
        {
            glVertex3f(x1 * 0.025f, y1 * 0.025f, z1 * 0.025f);
            y1 += ys;

            if (p1 >= 0) { x1 += xs; p1 -= 2 * dy; }
            if (p2 >= 0) { z1 += zs; p2 -= 2 * dy; }

            p1 += 2 * dx;
            p2 += 2 * dz;
        }
    }
    else
    {
        int p1 = 2 * dy - dz;
        int p2 = 2 * dx - dz;

        while (z1 != z2)
        {
            glVertex3f(x1 * 0.025f, y1 * 0.025f, z1 * 0.025f);
            z1 += zs;

            if (p1 >= 0) { y1 += ys; p1 -= 2 * dz; }
            if (p2 >= 0) { x1 += xs; p2 -= 2 * dz; }

            p1 += 2 * dy;
            p2 += 2 * dx;
        }
    }

    glVertex3f(x2 * 0.025f, y2 * 0.025f, z2 * 0.025f);
    glEnd();
    glPointSize(1.0f);
    glEnable(GL_LIGHTING);
}

// ----------------------------------------------------------------------------
// 3D midpoint sphere algorithm: plots symmetric points on a sphere.
// ----------------------------------------------------------------------------

void midpointSpherePoints(float radius, const Color& color)
{
    glDisable(GL_LIGHTING);
    glColor3f(color.r, color.g, color.b);
    glPointSize(2.0f);
    glBegin(GL_POINTS);

    int r = static_cast<int>(radius * 20.0f);
    int x = 0;
    int y = r;
    int z = 0;
    int decision = 1 - r;

    while (x <= y)
    {
        for (int signX = -1; signX <= 1; signX += 2)
        {
            for (int signY = -1; signY <= 1; signY += 2)
            {
                for (int signZ = -1; signZ <= 1; signZ += 2)
                {
                    glVertex3f(signX * x * 0.05f,
                               signY * y * 0.05f,
                               signZ * z * 0.05f);
                    glVertex3f(signX * x * 0.05f,
                               signY * z * 0.05f,
                               signZ * y * 0.05f);
                    glVertex3f(signX * y * 0.05f,
                               signY * x * 0.05f,
                               signZ * z * 0.05f);
                }
            }
        }

        ++x;
        if (decision < 0)
            decision += 2 * x + 1;
        else
        {
            --y;
            decision += 2 * (x - y) + 1;
        }
    }

    glEnd();
    glPointSize(1.0f);
    glEnable(GL_LIGHTING);
}

// ----------------------------------------------------------------------------
// 3D transformation helpers: translation, scaling and rotation are applied
// with OpenGL's homogeneous transformation matrix stack.
// ----------------------------------------------------------------------------

void beginObject(const Vec3& position, float scale,
                 float rotateY = 0.0f, float rotateZ = 0.0f)
{
    glPushMatrix();
    glTranslatef(position.x, position.y, position.z);
    glRotatef(rotateY, 0, 1, 0);
    glRotatef(rotateZ, 0, 0, 1);
    glScalef(scale, scale, scale);
}

void endObject()
{
    glPopMatrix();
}

// ----------------------------------------------------------------------------
// Background: day/night water gradient, sun/moon, rays, water surface.
// ----------------------------------------------------------------------------

void drawBackground(int frame, bool nightMode)
{
    glDisable(GL_LIGHTING);
    glDisable(GL_DEPTH_TEST);

    // Layered blue planes approximate the original vertical water gradient.
    for (int i = 0; i < 16; ++i)
    {
        float t = static_cast<float>(i) / 15.0f;
        Color c;

        if (!nightMode)
            c = Color(0.015f, 0.42f - 0.22f * t, 0.72f - 0.25f * t);
        else
            c = Color(0.005f, 0.12f - 0.055f * t, 0.29f - 0.13f * t);

        setColor(c);
        float y0 = 6.8f - i * 0.85f;
        float y1 = y0 - 0.9f;

        glBegin(GL_QUADS);
        glVertex3f(-12, y0, -12);
        glVertex3f(12, y0, -12);
        glVertex3f(12, y1, -12);
        glVertex3f(-12, y1, -12);
        glEnd();
    }

    // Sunlight beams or moonbeams.
    for (int i = 0; i < 8; ++i)
    {
        float x = -10.5f + i * 3.0f
                  + 0.25f * std::sin(frame * 0.015f + i);

        Color ray = nightMode
            ? Color(0.12f, 0.27f, 0.48f)
            : Color(0.25f, 0.65f, 0.78f);

        glColor4f(ray.r, ray.g, ray.b, nightMode ? 0.16f : 0.22f);

        glBegin(GL_TRIANGLES);
        glVertex3f(x, 6.7f, -8.5f);
        glVertex3f(x + 0.45f, 6.7f, -8.5f);
        glVertex3f(x + 2.3f, -3.4f, -8.5f);
        glEnd();
    }

    // Sun by day, moon by night.
    glPushMatrix();
    glTranslatef(9.2f, 5.1f, -5.0f);

    if (!nightMode)
    {
        setColor(GOLD);
        drawSphere(0.58f, 24, 18);

        setColor(Color(1.0f, 0.88f, 0.38f));
        for (int a = 0; a < 360; a += 30)
        {
            float angle = radians(static_cast<float>(a));
            Vec3 p1(0.72f * std::cos(angle),
                    0.72f * std::sin(angle), 0);
            Vec3 p2(0.95f * std::cos(angle),
                    0.95f * std::sin(angle), 0);
            drawLine3D(p1, p2, GOLD, 2.0f);
        }
    }
    else
    {
        setColor(Color(0.86f, 0.91f, 1.0f));
        drawSphere(0.52f, 24, 18);

        glPushMatrix();
        glTranslatef(0.22f, 0.12f, 0.05f);
        setColor(Color(0.015f, 0.12f, 0.29f));
        drawSphere(0.48f, 24, 18);
        glPopMatrix();
    }

    glPopMatrix();

    // Tiny night particles.
    if (nightMode)
    {
        for (int i = 0; i < 75; ++i)
        {
            float x = -11.5f + (i * 173 % 230) / 10.0f;
            float y = 4.8f - (i * 97 % 95) / 20.0f;
            float z = -2.5f - (i % 5) * 0.12f;
            float pulse = (frame / 8 + i) % 3 == 0 ? 0.08f : 0.035f;

            glPushMatrix();
            glTranslatef(x, y, z);
            setEmission(Color(0.30f, 0.85f, 1.0f), 0.7f);
            setColor(Color(0.30f, 0.85f, 1.0f));
            drawSphere(pulse, 8, 6);
            clearEmission();
            glPopMatrix();
        }
    }

    // Surface ripples.
    Color ripple = nightMode ? Color(0.12f, 0.35f, 0.52f) : AQUA;
    for (int i = 0; i < 35; ++i)
    {
        float x = -12.0f + i * 0.7f;
        float wave = 0.06f * std::sin((i * 0.7f + frame * 0.025f));
        drawLine3D(Vec3(x, 6.25f + wave, -3.5f),
                   Vec3(x + 0.7f, 6.25f + wave, -3.5f),
                   ripple, 1.4f);
    }

    glEnable(GL_DEPTH_TEST);
    glEnable(GL_LIGHTING);
}

// ----------------------------------------------------------------------------
// Night glow effects on the seabed.
// ----------------------------------------------------------------------------

void drawNightGlow(int frame)
{
    for (int i = 0; i < 18; ++i)
    {
        float x = -8.5f + (i * 59 % 170) / 10.0f;
        float y = -5.3f + (i * 17 % 55) / 100.0f;
        Color glow = (i % 2 == 0)
            ? Color(0.30f, 0.92f, 0.80f)
            : Color(0.72f, 0.38f, 0.95f);

        float size = ((frame / 6 + i) % 3 == 0) ? 0.13f : 0.055f;

        glPushMatrix();
        glTranslatef(x, y, -1.2f);
        setEmission(glow, 0.8f);
        setColor(glow);
        drawSphere(size, 10, 8);
        clearEmission();
        glPopMatrix();
    }
}

// ----------------------------------------------------------------------------
// Bubbles: 3D glass-like transparent spheres.
// ----------------------------------------------------------------------------

struct Bubble
{
    float x;
    float y;
    float z;
    float radius;
    float speed;
    float drift;
};

void resetBubble(Bubble& bubble)
{
    bubble.x = -11.5f + (std::rand() % 230) / 10.0f;
    bubble.y = -5.2f + (std::rand() % 190) / 100.0f;
    bubble.z = -2.0f - (std::rand() % 60) / 20.0f;
    bubble.radius = 0.045f + (std::rand() % 7) / 100.0f;
    bubble.speed = 0.018f + (std::rand() % 5) / 1000.0f;
    bubble.drift = ((std::rand() % 3) - 1) * 0.003f;
}

void updateBubble(Bubble& bubble, int frame)
{
    bubble.y += bubble.speed;
    bubble.x += bubble.drift;

    if ((frame + static_cast<int>(bubble.x * 100)) % 45 == 0)
        bubble.drift = ((std::rand() % 3) - 1) * 0.003f;

    if (bubble.y > 6.0f)
        resetBubble(bubble);

    if (bubble.x < -11.8f) bubble.x = 11.8f;
    if (bubble.x > 11.8f) bubble.x = -11.8f;
}

void drawBubble(const Bubble& bubble)
{
    glPushMatrix();
    glTranslatef(bubble.x, bubble.y, bubble.z);

    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    setColor(Color(0.62f, 0.92f, 1.0f), 0.25f);
    drawSphere(bubble.radius, 14, 10);

    // A small bright highlight makes the bubble look glassy.
    glPushMatrix();
    glTranslatef(-bubble.radius * 0.28f,
                 bubble.radius * 0.30f,
                 bubble.radius * 0.82f);
    setEmission(WHITE, 0.6f);
    setColor(WHITE);
    drawSphere(bubble.radius * 0.12f, 8, 6);
    clearEmission();
    glPopMatrix();

    glDisable(GL_BLEND);
    glPopMatrix();
}

// ----------------------------------------------------------------------------
// Fish: body, tail, dorsal/ventral fins, side fin, eyes and mouth.
// Local forward direction is +X. A negative scale mirrors the fish.
// ----------------------------------------------------------------------------

void drawFish(float x, float y, float size, const Color& bodyColor,
              int direction, int frame, float z = -1.0f)
{
    float tailMove = 0.16f * std::sin(frame * 0.35f);
    float d = (direction >= 0) ? 1.0f : -1.0f;
    float s = size; // size is already supplied in 3D world units.

    glPushMatrix();
    glTranslatef(x, y, z);
    glScalef(d * s, s, s);

    // Tail fin pivots from the rear of the fish.
    glPushMatrix();
    glTranslatef(-1.45f, 0, 0);
    glRotatef(tailMove * 65.0f, 0, 1, 0);
    glTranslatef(-0.28f, 0, 0);
    drawTriangularPrism(0.95f, 0.95f, 0.12f, ORANGE);
    glPopMatrix();

    // Main body.
    drawEllipsoid(1.75f, 0.88f, 0.55f, bodyColor);

    // Dorsal and lower fins.
    glPushMatrix();
    glTranslatef(-0.10f, 0.58f, 0);
    drawTriangularPrism(0.90f, 0.62f, 0.10f, GOLD);
    glPopMatrix();

    glPushMatrix();
    glTranslatef(0.0f, -0.60f, 0);
    glRotatef(180, 0, 0, 1);
    drawTriangularPrism(0.65f, 0.42f, 0.10f, GOLD);
    glPopMatrix();

    // Side fin.
    glPushMatrix();
    glTranslatef(-0.20f, -0.10f, 0.48f);
    glRotatef(-18.0f + tailMove * 20.0f, 0, 0, 1);
    drawTriangularPrism(0.55f, 0.42f, 0.08f,
                        Color(1.0f, 0.68f, 0.18f));
    glPopMatrix();

    // Decorative stripes.
    for (int i = -1; i <= 1; ++i)
    {
        glPushMatrix();
        glTranslatef(i * 0.42f, 0, 0.52f);
        drawBox(0.10f, 1.10f, 0.035f, WHITE);
        glPopMatrix();
    }

    // Eye and pupil.
    glPushMatrix();
    glTranslatef(1.12f, 0.22f, 0.49f);
    drawSphere(0.19f, 12, 8);
    glTranslatef(0.04f, 0, 0.13f);
    drawSphere(0.09f, 10, 8);
    glPopMatrix();

    // Mouth.
    drawLine3D(Vec3(1.60f, -0.12f, 0.28f),
               Vec3(1.83f, -0.12f, 0.28f), BLACK, 2.0f);

    glPopMatrix();
}

// ----------------------------------------------------------------------------
// Clownfish: orange body, three white bands and black outlines.
// ----------------------------------------------------------------------------

void drawClownFish(float x, float y, int direction, int frame)
{
    float d = direction >= 0 ? 1.0f : -1.0f;
    float tailMove = 0.15f * std::sin(frame * 0.4f);

    glPushMatrix();
    glTranslatef(x, y, -0.2f);
    glScalef(d * 0.95f, 0.95f, 0.95f);

    glPushMatrix();
    glTranslatef(-1.45f, tailMove, 0);
    glRotatef(tailMove * 60.0f, 0, 1, 0);
    drawTriangularPrism(0.90f, 0.90f, 0.14f, ORANGE);
    glPopMatrix();

    drawEllipsoid(1.65f, 0.85f, 0.58f, ORANGE);

    // Broad white stripes wrapped over the visible side.
    for (int i = 0; i < 3; ++i)
    {
        float sx = -0.72f + i * 0.66f;
        glPushMatrix();
        glTranslatef(sx, 0, 0.51f);
        drawBox(0.20f, 1.52f, 0.07f, WHITE);
        glPopMatrix();
    }

    glPushMatrix();
    glTranslatef(-0.2f, 0.56f, 0);
    drawTriangularPrism(0.8f, 0.52f, 0.08f, GOLD);
    glPopMatrix();

    glPushMatrix();
    glTranslatef(1.12f, 0.18f, 0.51f);
    drawSphere(0.17f, 12, 8);
    glTranslatef(0.05f, 0, 0.12f);
    drawSphere(0.075f, 10, 8);
    glPopMatrix();

    glPopMatrix();
}

// ----------------------------------------------------------------------------
// Turtle: green head, four flippers, patterned domed shell.
// ----------------------------------------------------------------------------

void drawTurtle(float x, float y, int frame)
{
    float flap = 0.16f * std::sin(frame * 0.22f);

    glPushMatrix();
    glTranslatef(x, y, -1.0f);

    // Rear flippers.
    glPushMatrix();
    glTranslatef(-0.78f, -0.30f, 0);
    glRotatef(-20.0f + flap * 35.0f, 0, 0, 1);
    drawEllipsoid(0.55f, 0.18f, 0.24f, GREEN);
    glPopMatrix();

    glPushMatrix();
    glTranslatef(0.78f, -0.30f, 0);
    glRotatef(20.0f - flap * 35.0f, 0, 0, 1);
    drawEllipsoid(0.55f, 0.18f, 0.24f, GREEN);
    glPopMatrix();

    // Front flippers move as the turtle swims.
    glPushMatrix();
    glTranslatef(-0.95f, 0.28f + flap, 0.10f);
    glRotatef(-25.0f + flap * 55.0f, 0, 0, 1);
    drawEllipsoid(0.60f, 0.20f, 0.26f, Color(0.18f, 0.72f, 0.34f));
    glPopMatrix();

    glPushMatrix();
    glTranslatef(0.95f, 0.28f - flap, 0.10f);
    glRotatef(25.0f - flap * 55.0f, 0, 0, 1);
    drawEllipsoid(0.60f, 0.20f, 0.26f, Color(0.18f, 0.72f, 0.34f));
    glPopMatrix();

    // Shell base and raised dome.
    glPushMatrix();
    glTranslatef(0, 0.08f, 0);
    drawEllipsoid(0.88f, 0.55f, 0.68f, DARK_GREEN);
    glTranslatef(0, 0.16f, 0);
    drawEllipsoid(0.76f, 0.47f, 0.60f,
                  Color(0.35f, 0.50f, 0.18f));
    glPopMatrix();

    // Shell plates.
    for (int i = -1; i <= 1; ++i)
    {
        glPushMatrix();
        glTranslatef(i * 0.38f, 0.42f, 0.43f);
        drawEllipsoid(0.22f, 0.18f, 0.06f,
                      Color(0.70f, 0.59f, 0.25f));
        glPopMatrix();
    }

    // Neck and head.
    glPushMatrix();
    glTranslatef(1.08f, 0.10f, 0.05f);
    drawEllipsoid(0.48f, 0.38f, 0.36f,
                  Color(0.34f, 0.75f, 0.34f));
    glTranslatef(0.20f, 0.12f, 0.29f);
    drawSphere(0.12f, 12, 8);
    glTranslatef(0.05f, 0, 0.09f);
    drawSphere(0.055f, 10, 8);
    glPopMatrix();

    glPopMatrix();
}

// ----------------------------------------------------------------------------
// Jellyfish: translucent bell, inner glow and waving tentacles.
// ----------------------------------------------------------------------------

void drawJellyfish(float x, float y, int frame, const Color& color,
                   float z = -1.8f)
{
    float pulse = 0.10f * std::sin(frame * 0.18f);

    glPushMatrix();
    glTranslatef(x, y, z);

    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

    glPushMatrix();
    glTranslatef(0, 0.10f, 0);
    setEmission(color, 0.22f);
    drawEllipsoid(0.66f + pulse, 0.45f - pulse * 0.3f,
                  0.48f, color, 24, 16);
    clearEmission();
    glPopMatrix();

    glDisable(GL_BLEND);

    // Five soft tentacles, swaying in opposite directions.
    for (int i = -2; i <= 2; ++i)
    {
        float sx = i * 0.22f;
        float sway = 0.18f * std::sin(frame * 0.12f + i);

        drawLine3D(Vec3(sx, -0.22f, 0.12f),
                   Vec3(sx + sway, -0.68f, 0.10f),
                   color, 2.0f);
        drawLine3D(Vec3(sx + sway, -0.68f, 0.10f),
                   Vec3(sx - sway, -1.12f, 0.10f),
                   color, 2.0f);
    }

    // Eyes.
    glPushMatrix();
    glTranslatef(-0.24f, 0.16f, 0.43f);
    drawSphere(0.09f, 10, 8);
    glTranslatef(0.48f, 0, 0);
    drawSphere(0.09f, 10, 8);
    glPopMatrix();

    glPopMatrix();
}

// ----------------------------------------------------------------------------
// Octopus: rounded head, eight animated arms and suckers.
// ----------------------------------------------------------------------------

void drawOctopus(float x, float y, int frame, float z = -2.1f)
{
    glPushMatrix();
    glTranslatef(x, y, z);

    for (int i = 0; i < 8; ++i)
    {
        float angle = radians(i * 45.0f);
        float sx = 0.32f * std::cos(angle);
        float sy = -0.18f - 0.12f * std::sin(angle);
        float sway = 0.18f * std::sin(frame * 0.15f + i);

        Vec3 p1(sx, sy, 0);
        Vec3 p2(sx + sway, -0.65f, 0.05f * std::sin(angle));
        Vec3 p3(sx - sway, -1.18f, 0.10f * std::cos(angle));

        drawLine3D(p1, p2, Color(0.76f, 0.20f, 0.62f), 4.0f);
        drawLine3D(p2, p3, Color(0.76f, 0.20f, 0.62f), 3.0f);

        for (int sucker = 0; sucker < 3; ++sucker)
        {
            float t = (sucker + 1) / 4.0f;
            Vec3 point(
                p1.x * (1 - t) + p3.x * t,
                p1.y * (1 - t) + p3.y * t,
                p1.z * (1 - t) + p3.z * t + 0.07f
            );
            drawSphereAt(point, 0.055f,
                         Color(1.0f, 0.55f, 0.82f));
        }
    }

    glPushMatrix();
    glTranslatef(0, 0.15f, 0.08f);
    drawEllipsoid(0.72f, 0.62f, 0.55f,
                  Color(0.82f, 0.25f, 0.67f));

    glTranslatef(-0.25f, 0.02f, 0.49f);
    drawSphere(0.16f, 12, 8);
    glTranslatef(0.50f, 0, 0);
    drawSphere(0.16f, 12, 8);
    glPopMatrix();

    glPopMatrix();
}

// ----------------------------------------------------------------------------
// Shark: streamlined body, dorsal fin, pectoral fins, gills, teeth and tail.
// ----------------------------------------------------------------------------

void drawShark(float x, float y, int direction, int frame)
{
    float d = direction >= 0 ? 1.0f : -1.0f;
    float tailMove = 0.20f * std::sin(frame * 0.35f);

    glPushMatrix();
    glTranslatef(x, y, -0.6f);
    glScalef(d, 1, 1);

    // Tail fin.
    glPushMatrix();
    glTranslatef(-1.35f, 0, 0);
    glRotatef(tailMove * 60.0f, 0, 1, 0);
    drawTriangularPrism(0.90f, 1.20f, 0.18f,
                        Color(0.35f, 0.48f, 0.60f));
    glPopMatrix();

    // Body and pale belly.
    drawEllipsoid(1.42f, 0.55f, 0.52f,
                  Color(0.43f, 0.56f, 0.66f));
    glPushMatrix();
    glTranslatef(0.08f, -0.25f, 0.04f);
    drawEllipsoid(1.12f, 0.22f, 0.48f, WHITE);
    glPopMatrix();

    // Pointed snout.
    glPushMatrix();
    glTranslatef(1.18f, 0.0f, 0);
    drawCone(0.34f, 0.70f, Color(0.43f, 0.56f, 0.66f), 16);
    glPopMatrix();

    // Dorsal fin.
    glPushMatrix();
    glTranslatef(-0.12f, 0.40f, 0);
    drawTriangularPrism(0.78f, 0.86f, 0.12f,
                        Color(0.36f, 0.47f, 0.58f));
    glPopMatrix();

    // Pectoral fins.
    glPushMatrix();
    glTranslatef(0.05f, -0.18f, 0.42f);
    glRotatef(-20, 0, 0, 1);
    drawTriangularPrism(0.85f, 0.68f, 0.12f,
                        Color(0.35f, 0.48f, 0.60f));
    glPopMatrix();

    glPushMatrix();
    glTranslatef(0.05f, -0.18f, -0.42f);
    glRotatef(-20, 0, 0, 1);
    drawTriangularPrism(0.85f, 0.68f, 0.12f,
                        Color(0.35f, 0.48f, 0.60f));
    glPopMatrix();

    // Eye.
    glPushMatrix();
    glTranslatef(0.90f, 0.18f, 0.48f);
    drawSphere(0.13f, 12, 8);
    glTranslatef(0.02f, 0, 0.10f);
    drawSphere(0.065f, 10, 8);
    glPopMatrix();

    // Gill slits.
    for (int i = 0; i < 4; ++i)
    {
        float gx = 0.25f - i * 0.16f;
        drawLine3D(Vec3(gx, -0.05f, 0.50f),
                   Vec3(gx, -0.36f, 0.50f),
                   Color(0.18f, 0.29f, 0.38f), 2.0f);
    }

    // Mouth and small triangular teeth.
    drawLine3D(Vec3(1.24f, -0.18f, 0.30f),
               Vec3(1.62f, -0.18f, 0.12f), BLACK, 2.0f);

    for (int i = 0; i < 5; ++i)
    {
        glPushMatrix();
        glTranslatef(1.30f + i * 0.055f, -0.20f, 0.25f);
        glRotatef(180, 0, 0, 1);
        drawCone(0.035f, 0.09f, WHITE, 6);
        glPopMatrix();
    }

    glPopMatrix();
}

// ----------------------------------------------------------------------------
// Seahorse: curved body, head, snout, crown and curled tail.
// ----------------------------------------------------------------------------

void drawSeahorse(float x, float y, int frame, float z = -1.5f)
{
    float finMove = 0.08f * std::sin(frame * 0.30f);

    glPushMatrix();
    glTranslatef(x, y, z);

    // Curved body segments.
    drawEllipsoid(0.28f, 0.62f, 0.25f, Color(1.0f, 0.57f, 0.10f));
    glPushMatrix();
    glTranslatef(0.05f, 0.48f, 0);
    drawSphere(0.30f, 16, 12);
    glPopMatrix();

    // Head, snout and eye.
    glPushMatrix();
    glTranslatef(0.10f, 0.88f, 0);
    drawSphere(0.30f, 16, 12);
    glPushMatrix();
    glTranslatef(0.27f, -0.05f, 0.02f);
    drawEllipsoid(0.28f, 0.12f, 0.12f,
                  Color(1.0f, 0.63f, 0.13f));
    glPopMatrix();

    glPushMatrix();
    glTranslatef(0.16f, 0.10f, 0.25f);
    drawSphere(0.07f, 10, 8);
    glTranslatef(0.02f, 0, 0.06f);
    drawSphere(0.035f, 8, 6);
    glPopMatrix();
    glPopMatrix();

    // Crown spikes.
    for (int i = 0; i < 4; ++i)
    {
        glPushMatrix();
        glTranslatef(-0.18f + i * 0.12f, 1.10f, 0);
        drawCone(0.08f, 0.25f, GOLD, 8);
        glPopMatrix();
    }

    // Curled tail.
    for (int i = 0; i < 5; ++i)
    {
        float a = radians(200.0f + i * 35.0f);
        Vec3 p(
            -0.04f + 0.28f * std::cos(a),
            -0.52f + 0.30f * std::sin(a),
            0
        );
        drawSphereAt(p, 0.10f,
                     Color(1.0f, 0.48f, 0.08f));
    }

    // Small side fin.
    glPushMatrix();
    glTranslatef(-0.25f, 0.12f + finMove, 0.05f);
    glRotatef(-20 + finMove * 100, 0, 0, 1);
    drawTriangularPrism(0.35f, 0.28f, 0.06f, ORANGE);
    glPopMatrix();

    // Body rings.
    for (int i = 0; i < 4; ++i)
    {
        float yy = -0.35f + i * 0.22f;
        drawLine3D(Vec3(-0.20f, yy, 0.23f),
                   Vec3(0.20f, yy, 0.23f),
                   GOLD, 1.5f);
    }

    glPopMatrix();
}

// ----------------------------------------------------------------------------
// Stingray: flattened diamond body, animated pectoral wings and long tail.
// ----------------------------------------------------------------------------

void drawStingray(float x, float y, int frame)
{
    float wing = 0.14f * std::sin(frame * 0.15f);

    glPushMatrix();
    glTranslatef(x, y, -2.0f);

    // Flattened central disc.
    drawEllipsoid(1.00f, 0.20f, 0.78f,
                  Color(0.40f, 0.38f, 0.68f));

    // Broad wing lobes.
    glPushMatrix();
    glTranslatef(-0.80f, 0, 0);
    glRotatef(-12.0f + wing * 60.0f, 0, 0, 1);
    drawEllipsoid(0.70f, 0.10f, 0.45f,
                  Color(0.42f, 0.40f, 0.72f));
    glPopMatrix();

    glPushMatrix();
    glTranslatef(0.80f, 0, 0);
    glRotatef(12.0f - wing * 60.0f, 0, 0, 1);
    drawEllipsoid(0.70f, 0.10f, 0.45f,
                  Color(0.42f, 0.40f, 0.72f));
    glPopMatrix();

    // Eyes.
    glPushMatrix();
    glTranslatef(-0.22f, 0.18f, 0.48f);
    drawSphere(0.08f, 10, 8);
    glTranslatef(0.44f, 0, 0);
    drawSphere(0.08f, 10, 8);
    glPopMatrix();

    // Tail.
    drawLine3D(Vec3(0, -0.05f, -0.1f),
               Vec3(0.22f, -0.95f, -0.1f),
               Color(0.40f, 0.38f, 0.68f), 2.0f);

    glPopMatrix();
}

// ----------------------------------------------------------------------------
// Coral branch: cylindrical stems with rounded tips.
// ----------------------------------------------------------------------------

void drawCoral(float x, float y, const Color& color, float z = -1.0f)
{
    glPushMatrix();
    glTranslatef(x, y, z);

    auto branch = [&](float px, float py, float angle, float length)
    {
        glPushMatrix();
        glTranslatef(px, py, 0);
        glRotatef(angle, 0, 0, 1);
        drawCylinder(0.075f, length, color, 10);
        glTranslatef(0, length, 0);
        drawSphere(0.09f, 10, 8);
        glPopMatrix();
    };

    branch(0, 0, 0, 1.45f);
    branch(-0.05f, 0.45f, -42, 0.85f);
    branch(-0.40f, 0.90f, -5, 0.75f);
    branch(0.05f, 0.75f, 42, 0.95f);
    branch(0.65f, 1.15f, 8, 0.65f);
    branch(-0.10f, 1.10f, -25, 0.70f);

    glPopMatrix();
}

// ----------------------------------------------------------------------------
// Brain coral: bumpy rounded mound with grooves.
// ----------------------------------------------------------------------------

void drawBrainCoral(float x, float y, float z = -1.0f)
{
    glPushMatrix();
    glTranslatef(x, y, z);

    drawEllipsoid(0.95f, 0.52f, 0.62f,
                  Color(0.90f, 0.36f, 0.56f));

    for (int i = -3; i <= 3; ++i)
    {
        float px = i * 0.22f;
        drawLine3D(Vec3(px, 0.18f, 0.55f),
                   Vec3(px + 0.08f, -0.15f, 0.55f),
                   Color(0.55f, 0.16f, 0.36f), 1.4f);
    }

    glPopMatrix();
}

// ----------------------------------------------------------------------------
// Sea fan: a 3D fan of branching thin coral rods.
// ----------------------------------------------------------------------------

void drawSeaFan(float x, float y, const Color& color,
                float z = -1.1f)
{
    glPushMatrix();
    glTranslatef(x, y, z);

    drawCylinder(0.055f, 1.75f, color, 8);

    for (int i = 0; i <= 14; ++i)
    {
        float angle = radians(15.0f + i * 10.0f);
        Vec3 tip(
            1.20f * std::cos(angle),
            1.70f + 0.45f * std::sin(angle),
            0.08f * std::sin(angle * 2)
        );
        drawLine3D(Vec3(0, 1.65f, 0), tip, color, 1.7f);
    }

    glPopMatrix();
}

// ----------------------------------------------------------------------------
// Seaweed: multiple flexible green stems with leaf-shaped ellipsoids.
// ----------------------------------------------------------------------------

void drawSeaweed(float x, float y, const Color& color,
                 int frame, float z = -0.8f)
{
    glPushMatrix();
    glTranslatef(x, y, z);

    for (int i = 0; i < 5; ++i)
    {
        float sway = 0.16f * std::sin(frame * 0.07f + i * 0.7f);
        float baseX = i * 0.13f;
        float tipX = baseX + sway;

        drawLine3D(Vec3(baseX, 0, 0),
                   Vec3(tipX, 2.15f, 0),
                   color, 3.0f);

        for (int leaf = 0; leaf < 3; ++leaf)
        {
            float yy = 0.55f + leaf * 0.55f;
            glPushMatrix();
            glTranslatef(tipX - 0.18f, yy, 0);
            glRotatef(-28, 0, 0, 1);
            drawEllipsoid(0.28f, 0.09f, 0.10f, color);
            glPopMatrix();

            glPushMatrix();
            glTranslatef(tipX + 0.18f, yy + 0.20f, 0);
            glRotatef(28, 0, 0, 1);
            drawEllipsoid(0.28f, 0.09f, 0.10f, color);
            glPopMatrix();
        }
    }

    glPopMatrix();
}

// ----------------------------------------------------------------------------
// Sea anemone: circular base and waving tentacles.
// ----------------------------------------------------------------------------

void drawAnemone(float x, float y, const Color& color, int frame,
                 float z = -1.0f)
{
    glPushMatrix();
    glTranslatef(x, y, z);

    drawSphereAt(Vec3(0, 0, 0), 0.28f, PURPLE);

    for (int i = 0; i < 14; ++i)
    {
        float a = 2.0f * PI * i / 14.0f;
        float sway = 0.10f * std::sin(frame * 0.10f + i);
        Vec3 start(0.18f * std::cos(a), 0.12f, 0.18f * std::sin(a));
        Vec3 finish(
            0.50f * std::cos(a) + sway,
            0.75f + 0.10f * std::sin(a),
            0.50f * std::sin(a)
        );
        drawLine3D(start, finish, color, 2.5f);
        drawSphereAt(finish, 0.07f, color);
    }

    glPopMatrix();
}

// ----------------------------------------------------------------------------
// Starfish: five thick arms arranged radially.
// ----------------------------------------------------------------------------

void drawStarfish(float x, float y, const Color& color,
                  float z = -0.7f)
{
    glPushMatrix();
    glTranslatef(x, y, z);

    drawSphereAt(Vec3(0, 0, 0), 0.22f, color);

    for (int i = 0; i < 5; ++i)
    {
        float a = radians(i * 72.0f - 90.0f);
        Vec3 tip(0.65f * std::cos(a), 0.65f * std::sin(a), 0.02f);
        drawLine3D(Vec3(0, 0, 0), tip, color, 7.0f);
        drawSphereAt(tip, 0.11f, color);
    }

    for (int i = 0; i < 8; ++i)
    {
        float a = radians(i * 45.0f);
        drawSphereAt(Vec3(0.25f * std::cos(a),
                          0.25f * std::sin(a), 0.13f),
                     0.035f, GOLD);
    }

    glPopMatrix();
}

// ----------------------------------------------------------------------------
// Shell: ridged 3D seashell.
// ----------------------------------------------------------------------------

void drawShell(float x, float y, const Color& color,
               float z = -0.7f)
{
    glPushMatrix();
    glTranslatef(x, y, z);

    drawEllipsoid(0.46f, 0.25f, 0.28f, color);

    for (int i = -3; i <= 3; ++i)
    {
        float px = i * 0.09f;
        drawLine3D(Vec3(0, 0, 0.25f),
                   Vec3(px, 0.22f, 0.25f),
                   WHITE, 1.2f);
    }

    glPopMatrix();
}

// ----------------------------------------------------------------------------
// Treasure chest: wooden 3D box, rounded lid, gold bands, lock and coins.
// ----------------------------------------------------------------------------

void drawTreasure(float x, float y, int frame, float z = -0.8f)
{
    glPushMatrix();
    glTranslatef(x, y, z);

    drawBox(1.80f, 0.85f, 0.95f,
            Color(0.45f, 0.18f, 0.07f));

    glPushMatrix();
    glTranslatef(0, 0.47f, 0);
    drawEllipsoid(0.90f, 0.34f, 0.48f,
                  Color(0.62f, 0.30f, 0.10f));
    glPopMatrix();

    // Gold strips.
    glPushMatrix();
    glTranslatef(-0.55f, 0, 0.49f);
    drawBox(0.10f, 1.0f, 0.05f, GOLD);
    glPopMatrix();

    glPushMatrix();
    glTranslatef(0.55f, 0, 0.49f);
    drawBox(0.10f, 1.0f, 0.05f, GOLD);
    glPopMatrix();

    // Lock.
    glPushMatrix();
    glTranslatef(0, 0.12f, 0.54f);
    drawBox(0.28f, 0.32f, 0.08f, GOLD);
    glTranslatef(0, 0, 0.06f);
    drawSphere(0.08f, 12, 8);
    glPopMatrix();

    // Gold coins on the lid.
    for (int i = 0; i < 3; ++i)
    {
        glPushMatrix();
        glTranslatef(-0.55f + i * 0.55f,
                     0.75f + 0.04f * std::sin(frame * 0.1f + i),
                     0.05f);
        drawCylinder(0.18f, 0.07f, GOLD, 16);
        glPopMatrix();
    }

    if ((frame / 12) % 2 == 0)
    {
        setEmission(WHITE, 0.7f);
        drawSphereAt(Vec3(0.0f, 1.15f, 0.2f), 0.08f, WHITE);
        clearEmission();
    }

    glPopMatrix();
}

// ----------------------------------------------------------------------------
// Rocks: irregular overlapping ellipsoids.
// ----------------------------------------------------------------------------

void drawRocks(float x, float y, const Color& color,
               float z = -0.9f)
{
    glPushMatrix();
    glTranslatef(x, y, z);

    drawEllipsoid(0.75f, 0.40f, 0.55f, color);
    glPushMatrix();
    glTranslatef(0.40f, 0.10f, 0.05f);
    drawEllipsoid(0.50f, 0.34f, 0.42f, color);
    glPopMatrix();

    glPushMatrix();
    glTranslatef(-0.42f, 0.05f, 0.10f);
    drawEllipsoid(0.44f, 0.30f, 0.42f,
                  Color(color.r * 0.85f,
                        color.g * 0.85f,
                        color.b * 0.85f));
    glPopMatrix();

    glPopMatrix();
}

// ----------------------------------------------------------------------------
// Dolphin: streamlined blue body, beak, dorsal fin, flippers and tail flukes.
// ----------------------------------------------------------------------------

void drawDolphin(float x, float y, int direction, int frame)
{
    float d = direction >= 0 ? 1.0f : -1.0f;
    float bob = 0.10f * std::sin(frame * 0.09f);

    glPushMatrix();
    glTranslatef(x, y + bob, -2.0f);
    glScalef(d, 1, 1);

    // Tail flukes.
    glPushMatrix();
    glTranslatef(-1.15f, 0, 0);
    drawTriangularPrism(0.65f, 0.48f, 0.14f,
                        Color(0.34f, 0.63f, 0.76f));
    glPopMatrix();

    // Body and pale belly.
    drawEllipsoid(1.10f, 0.43f, 0.42f,
                  Color(0.34f, 0.63f, 0.76f));

    glPushMatrix();
    glTranslatef(0.15f, -0.22f, 0.03f);
    drawEllipsoid(0.72f, 0.17f, 0.36f,
                  Color(0.78f, 0.88f, 0.85f));
    glPopMatrix();

    // Long rounded beak.
    glPushMatrix();
    glTranslatef(1.12f, -0.02f, 0);
    drawEllipsoid(0.62f, 0.16f, 0.20f,
                  Color(0.34f, 0.63f, 0.76f));
    glPopMatrix();

    // Dorsal fin.
    glPushMatrix();
    glTranslatef(-0.15f, 0.34f, 0);
    drawTriangularPrism(0.48f, 0.55f, 0.10f,
                        Color(0.25f, 0.50f, 0.66f));
    glPopMatrix();

    // Pectoral fins.
    glPushMatrix();
    glTranslatef(0.10f, -0.18f, 0.34f);
    glRotatef(-25, 0, 0, 1);
    drawTriangularPrism(0.60f, 0.42f, 0.08f,
                        Color(0.28f, 0.53f, 0.68f));
    glPopMatrix();

    // Eye and smile.
    glPushMatrix();
    glTranslatef(0.92f, 0.12f, 0.36f);
    drawSphere(0.075f, 10, 8);
    glTranslatef(0.02f, 0, 0.07f);
    drawSphere(0.035f, 8, 6);
    glPopMatrix();

    drawLine3D(Vec3(1.30f, -0.15f, 0.22f),
               Vec3(1.55f, -0.12f, 0.18f),
               BLACK, 1.4f);

    glPopMatrix();
}

// ----------------------------------------------------------------------------
// Crab: domed red shell, eight legs, claws and eye stalks.
// ----------------------------------------------------------------------------

void drawCrab(float x, float y, int frame, float z = -0.6f)
{
    float step = 0.07f * std::sin(frame * 0.16f);

    glPushMatrix();
    glTranslatef(x, y, z);

    drawEllipsoid(0.52f, 0.34f, 0.38f,
                  Color(0.86f, 0.25f, 0.18f));

    // Walking legs.
    for (int i = -1; i <= 1; ++i)
    {
        float yy = -0.15f + i * 0.12f;
        drawLine3D(Vec3(-0.35f, yy, 0.12f),
                   Vec3(-0.70f, yy - 0.25f + step * i, 0.12f),
                   Color(0.70f, 0.16f, 0.12f), 2.5f);
        drawLine3D(Vec3(0.35f, yy, 0.12f),
                   Vec3(0.70f, yy - 0.25f - step * i, 0.12f),
                   Color(0.70f, 0.16f, 0.12f), 2.5f);
    }

    // Claws.
    drawLine3D(Vec3(-0.38f, 0.10f, 0.10f),
               Vec3(-0.75f, 0.45f, 0.10f), CORAL_RED, 3.0f);
    drawLine3D(Vec3(0.38f, 0.10f, 0.10f),
               Vec3(0.75f, 0.45f, 0.10f), CORAL_RED, 3.0f);
    drawSphereAt(Vec3(-0.78f, 0.48f, 0.10f), 0.17f,
                 Color(0.95f, 0.35f, 0.22f));
    drawSphereAt(Vec3(0.78f, 0.48f, 0.10f), 0.17f,
                 Color(0.95f, 0.35f, 0.22f));

    // Eye stalks.
    drawLine3D(Vec3(-0.18f, 0.22f, 0.18f),
               Vec3(-0.22f, 0.50f, 0.18f), WHITE, 2.0f);
    drawLine3D(Vec3(0.18f, 0.22f, 0.18f),
               Vec3(0.22f, 0.50f, 0.18f), WHITE, 2.0f);
    drawSphereAt(Vec3(-0.22f, 0.52f, 0.18f), 0.09f, WHITE);
    drawSphereAt(Vec3(0.22f, 0.52f, 0.18f), 0.09f, WHITE);
    drawSphereAt(Vec3(-0.22f, 0.54f, 0.25f), 0.04f, BLACK);
    drawSphereAt(Vec3(0.22f, 0.54f, 0.25f), 0.04f, BLACK);

    glPopMatrix();
}

// ----------------------------------------------------------------------------
// Sea snail: green foot, eye stalks and colorful spiral shell.
// ----------------------------------------------------------------------------

void drawSeaSnail(float x, float y, int frame, float z = -0.6f)
{
    float bob = 0.025f * std::sin(frame * 0.08f);

    glPushMatrix();
    glTranslatef(x, y + bob, z);

    drawEllipsoid(0.68f, 0.18f, 0.28f,
                  Color(0.30f, 0.72f, 0.46f));

    glPushMatrix();
    glTranslatef(0.42f, 0.20f, 0);
    drawSphere(0.23f, 14, 10);
    glPopMatrix();

    // Eye stalks.
    drawLine3D(Vec3(0.38f, 0.34f, 0.12f),
               Vec3(0.32f, 0.66f, 0.12f), GREEN, 2.0f);
    drawLine3D(Vec3(0.60f, 0.34f, 0.12f),
               Vec3(0.67f, 0.66f, 0.12f), GREEN, 2.0f);
    drawSphereAt(Vec3(0.32f, 0.68f, 0.12f), 0.075f, WHITE);
    drawSphereAt(Vec3(0.67f, 0.68f, 0.12f), 0.075f, WHITE);
    drawSphereAt(Vec3(0.34f, 0.68f, 0.18f), 0.035f, BLACK);
    drawSphereAt(Vec3(0.69f, 0.68f, 0.18f), 0.035f, BLACK);

    // Shell, made from concentric raised spheres.
    glPushMatrix();
    glTranslatef(-0.20f, 0.28f, 0.05f);
    drawSphere(0.48f, 16, 12);
    glTranslatef(0.02f, 0.03f, 0.18f);
    drawSphere(0.34f, 14, 10);
    glTranslatef(0.03f, 0.02f, 0.17f);
    drawSphere(0.20f, 12, 10);
    glTranslatef(0.02f, 0.02f, 0.10f);
    drawSphere(0.09f, 10, 8);
    glPopMatrix();

    glPopMatrix();
}

// ----------------------------------------------------------------------------
// Sponge: clustered tube-like 3D forms with dark openings.
// ----------------------------------------------------------------------------

void drawSponge(float x, float y, float scale, const Color& color,
                float z = -0.9f)
{
    glPushMatrix();
    glTranslatef(x, y, z);
    glScalef(scale, scale, scale);

    const float offsets[3] = { -0.42f, 0.0f, 0.42f };
    const float heights[3] = { 0.75f, 1.05f, 0.65f };

    for (int i = 0; i < 3; ++i)
    {
        glPushMatrix();
        glTranslatef(offsets[i], heights[i] * 0.48f, 0);
        drawCylinder(0.22f, heights[i], color, 14, true);

        glTranslatef(0, heights[i], 0);
        drawEllipsoid(0.22f, 0.10f, 0.22f,
                      Color(0.30f, 0.18f, 0.30f));
        glPopMatrix();
    }

    // Small surface pores.
    for (int i = 0; i < 8; ++i)
    {
        float px = -0.40f + (i % 4) * 0.25f;
        float py = 0.25f + (i / 4) * 0.25f;
        drawSphereAt(Vec3(px, py, 0.21f), 0.035f,
                     Color(1.0f, 0.72f, 0.58f));
    }

    glPopMatrix();
}

// ----------------------------------------------------------------------------
// Butterfly fish: yellow body, blue tail and dark bands.
// ----------------------------------------------------------------------------

void drawButterflyFish(float x, float y, int direction, int frame)
{
    float d = direction >= 0 ? 1.0f : -1.0f;
    float bob = 0.05f * std::sin(frame * 0.12f);

    glPushMatrix();
    glTranslatef(x, y + bob, -1.4f);
    glScalef(d, 1, 1);

    glPushMatrix();
    glTranslatef(-0.72f, 0, 0);
    drawTriangularPrism(0.55f, 0.48f, 0.12f,
                        Color(0.12f, 0.48f, 0.78f));
    glPopMatrix();

    drawEllipsoid(0.70f, 0.48f, 0.35f,
                  Color(1.0f, 0.78f, 0.16f));

    // Blue-edged top and bottom fins.
    glPushMatrix();
    glTranslatef(-0.10f, 0.36f, 0);
    drawTriangularPrism(0.65f, 0.34f, 0.08f,
                        Color(0.20f, 0.50f, 0.82f));
    glPopMatrix();

    glPushMatrix();
    glTranslatef(-0.05f, -0.38f, 0);
    glRotatef(180, 0, 0, 1);
    drawTriangularPrism(0.55f, 0.30f, 0.08f,
                        Color(0.20f, 0.50f, 0.82f));
    glPopMatrix();

    // Dark vertical bands.
    for (int i = 0; i < 2; ++i)
    {
        glPushMatrix();
        glTranslatef(-0.20f + i * 0.35f, 0, 0.32f);
        drawBox(0.08f, 0.80f, 0.035f,
                Color(0.10f, 0.22f, 0.38f));
        glPopMatrix();
    }

    glPushMatrix();
    glTranslatef(0.52f, 0.10f, 0.31f);
    drawSphere(0.08f, 10, 8);
    glTranslatef(0.02f, 0, 0.06f);
    drawSphere(0.04f, 8, 6);
    glPopMatrix();

    glPopMatrix();
}

// ----------------------------------------------------------------------------
// Submarine: yellow-orange hull, tail propeller, tower, antenna, portholes,
// and crew silhouettes visible behind the glass.
// ----------------------------------------------------------------------------

void drawSubmarine(float x, float y, int frame)
{
    float bob = 0.08f * std::sin(frame * 0.06f);
    float propeller = (frame / 3) % 2 ? 28.0f : -28.0f;

    glPushMatrix();
    glTranslatef(x, y + bob, -2.5f);

    // Rear stabilizer fins.
    glPushMatrix();
    glTranslatef(-1.55f, 0, 0);
    drawTriangularPrism(0.65f, 0.55f, 0.18f,
                        Color(0.70f, 0.34f, 0.10f));
    glPopMatrix();

    // Hull.
    drawEllipsoid(1.65f, 0.70f, 0.68f,
                  Color(0.92f, 0.60f, 0.12f));

    // Dark lower hull strip.
    glPushMatrix();
    glTranslatef(0, -0.36f, 0.02f);
    drawEllipsoid(1.30f, 0.24f, 0.58f,
                  Color(0.72f, 0.38f, 0.10f));
    glPopMatrix();

    // Tower.
    glPushMatrix();
    glTranslatef(0.0f, 0.62f, 0);
    drawBox(0.72f, 0.48f, 0.45f,
            Color(0.82f, 0.48f, 0.10f));
    glTranslatef(0.08f, 0.42f, 0);
    drawCylinder(0.035f, 0.45f, GOLD, 8);
    glTranslatef(0.20f, 0.43f, 0);
    drawLine3D(Vec3(-0.20f, 0, 0), Vec3(0.20f, 0, 0), GOLD, 2.0f);
    glPopMatrix();

    // Four portholes.
    for (int i = 0; i < 4; ++i)
    {
        glPushMatrix();
        glTranslatef(-0.95f + i * 0.62f, 0.06f, 0.62f);
        setColor(Color(0.10f, 0.62f, 0.82f));
        drawCylinder(0.19f, 0.07f, Color(0.45f, 0.78f, 0.90f), 20);
        glTranslatef(0, 0, 0.06f);
        drawSphere(0.14f, 14, 10);
        glPopMatrix();
    }

    // Crew silhouettes behind two middle portholes.
    glPushMatrix();
    glTranslatef(-0.32f, 0.04f, 0.78f);
    drawSphere(0.09f, 10, 8);
    glTranslatef(0, -0.14f, 0);
    drawEllipsoid(0.10f, 0.13f, 0.08f,
                  Color(0.12f, 0.24f, 0.55f));
    glPopMatrix();

    glPushMatrix();
    glTranslatef(0.32f, 0.04f, 0.78f);
    drawSphere(0.09f, 10, 8);
    glTranslatef(0, -0.14f, 0);
    drawEllipsoid(0.10f, 0.13f, 0.08f,
                  Color(0.12f, 0.55f, 0.30f));
    glPopMatrix();

    // Propeller hub and two rotating blades.
    glPushMatrix();
    glTranslatef(-1.90f, 0, 0);
    glRotatef(propeller, 1, 0, 0);
    drawCylinder(0.10f, 0.12f, GOLD, 12);
    glPushMatrix();
    glTranslatef(0, 0.38f, 0);
    drawBox(0.12f, 0.72f, 0.07f, GOLD);
    glPopMatrix();
    glPushMatrix();
    glRotatef(90, 0, 0, 1);
    glTranslatef(0, 0.38f, 0);
    drawBox(0.12f, 0.72f, 0.07f, GOLD);
    glPopMatrix();
    glPopMatrix();

    glPopMatrix();
}

// ----------------------------------------------------------------------------
// Scuba diver: oxygen tank, suit, head, mask, arms, legs, flippers and bubbles.
// ----------------------------------------------------------------------------

void drawScubaDiver(float x, float y, int frame,
                    const Color& suitColor, float z = -1.7f)
{
    float armMove = 0.12f * std::sin(frame * 0.16f);
    float legMove = 0.10f * std::sin(frame * 0.16f + 1.2f);

    glPushMatrix();
    glTranslatef(x, y, z);

    // Oxygen cylinder on the back.
    glPushMatrix();
    glTranslatef(-0.34f, -0.10f, -0.10f);
    drawCylinder(0.16f, 0.95f,
                 Color(0.78f, 0.82f, 0.90f), 14);
    glPopMatrix();

    // Body and head.
    glPushMatrix();
    glTranslatef(0, -0.12f, 0);
    drawEllipsoid(0.28f, 0.52f, 0.25f, suitColor);
    glTranslatef(0.05f, 0.70f, 0);
    drawSphere(0.27f, 16, 12);
    glPopMatrix();

    // Mask and breathing tube.
    glPushMatrix();
    glTranslatef(0.23f, 0.60f, 0.23f);
    drawEllipsoid(0.18f, 0.13f, 0.08f,
                  Color(0.08f, 0.20f, 0.32f));
    glTranslatef(0.02f, 0, 0.08f);
    drawEllipsoid(0.12f, 0.08f, 0.04f,
                  Color(0.25f, 0.78f, 0.90f));
    glPopMatrix();

    drawLine3D(Vec3(0.32f, 0.45f, 0.18f),
               Vec3(0.50f, 0.20f, 0.18f),
               WHITE, 2.0f);

    // Arms swing while swimming.
    drawLine3D(Vec3(-0.18f, 0.18f, 0.10f),
               Vec3(-0.58f, 0.05f + armMove, 0.10f),
               Color(0.90f, 0.68f, 0.52f), 4.0f);
    drawLine3D(Vec3(0.18f, 0.18f, 0.10f),
               Vec3(0.58f, 0.42f - armMove, 0.10f),
               Color(0.90f, 0.68f, 0.52f), 4.0f);

    // Legs and flippers.
    drawLine3D(Vec3(-0.10f, -0.55f, 0),
               Vec3(-0.25f, -0.95f + legMove, 0),
               suitColor, 4.0f);
    drawLine3D(Vec3(0.10f, -0.55f, 0),
               Vec3(0.25f, -0.95f - legMove, 0),
               suitColor, 4.0f);

    glPushMatrix();
    glTranslatef(-0.34f, -1.02f + legMove, 0);
    drawTriangularPrism(0.42f, 0.20f, 0.12f,
                        Color(0.08f, 0.15f, 0.28f));
    glPopMatrix();

    glPushMatrix();
    glTranslatef(0.34f, -1.02f - legMove, 0);
    drawTriangularPrism(0.42f, 0.20f, 0.12f,
                        Color(0.08f, 0.15f, 0.28f));
    glPopMatrix();

    // Regulator bubbles.
    glPushMatrix();
    glTranslatef(0.55f + (frame % 5) * 0.01f,
                 0.95f + (frame % 9) * 0.01f, 0.20f);
    setColor(AQUA, 0.55f);
    drawSphere(0.06f, 10, 8);
    glPopMatrix();

    glPushMatrix();
    glTranslatef(0.72f + (frame % 7) * 0.01f,
                 1.12f + (frame % 11) * 0.01f, 0.18f);
    setColor(AQUA, 0.45f);
    drawSphere(0.04f, 10, 8);
    glPopMatrix();

    glPopMatrix();
}

// ----------------------------------------------------------------------------
// Shipwreck: broken hull, planks, mast, torn sail and sea growth.
// ----------------------------------------------------------------------------

void drawShipwreck(float x, float y, int frame, float z = -2.4f)
{
    glPushMatrix();
    glTranslatef(x, y, z);

    // Main wooden hull.
    glPushMatrix();
    glTranslatef(0, -0.18f, 0);
    drawEllipsoid(2.0f, 0.48f, 0.72f,
                  Color(0.38f, 0.20f, 0.10f));
    glPopMatrix();

    // Deck planks.
    for (int i = -4; i <= 4; ++i)
    {
        float px = i * 0.38f;
        drawLine3D(Vec3(px, 0.05f, 0.68f),
                   Vec3(px + 0.12f, -0.30f, 0.68f),
                   Color(0.18f, 0.10f, 0.05f), 1.4f);
    }

    // Broken tilted mast.
    drawLine3D(Vec3(-0.20f, 0.12f, 0),
               Vec3(-0.85f, 2.10f, 0),
               Color(0.30f, 0.16f, 0.07f), 5.0f);
    drawLine3D(Vec3(-0.85f, 2.10f, 0),
               Vec3(-1.10f, 2.60f, 0),
               Color(0.30f, 0.16f, 0.07f), 4.0f);

    // Torn sail.
    glPushMatrix();
    glTranslatef(-0.28f, 1.25f, 0);
    glRotatef(-12, 0, 0, 1);
    drawTriangularPrism(1.20f, 1.0f, 0.035f,
                        Color(0.68f, 0.66f, 0.55f));
    glPopMatrix();

    // Broken spar.
    drawLine3D(Vec3(0.45f, 0.0f, 0),
               Vec3(1.50f, 0.85f, 0),
               Color(0.30f, 0.16f, 0.07f), 4.0f);

    // Sea growth at both ends of the wreck.
    drawSeaweed(-1.55f, -0.35f, GREEN, frame, 0);
    drawSeaweed(1.55f, -0.35f,
                Color(0.18f, 0.58f, 0.36f), frame, 0);

    if ((frame / 15) % 2 == 0)
    {
        drawSphereAt(Vec3(0.75f, 0.15f, 0.78f), 0.10f, GOLD);
        drawSphereAt(Vec3(0.98f, 0.18f, 0.78f), 0.07f, GOLD);
    }

    glPopMatrix();
}

// ----------------------------------------------------------------------------
// Full reef environment. All objects from the supplied 2D environment are
// retained: seaweed, sponges, branching coral, brain coral, fans, rocks,
// anemones, shells, starfish, snails, crabs and treasure.
// ----------------------------------------------------------------------------

void drawEnvironment(int frame)
{
    // Seaweed groups along the floor.
    drawSeaweed(-11.2f, -5.65f, GREEN, frame);
    drawSeaweed(-9.8f, -5.65f, Color(0.28f, 0.78f, 0.30f), frame);
    drawSeaweed(9.2f, -5.65f, GREEN, frame);
    drawSeaweed(10.8f, -5.65f, Color(0.24f, 0.72f, 0.28f), frame);
    drawSeaweed(-7.8f, -5.65f, Color(0.14f, 0.57f, 0.36f), frame);
    drawSeaweed(6.0f, -5.65f, Color(0.22f, 0.68f, 0.40f), frame);
    drawSeaweed(-6.0f, -5.65f, Color(0.12f, 0.49f, 0.35f), frame);
    drawSeaweed(2.2f, -5.65f, Color(0.18f, 0.63f, 0.34f), frame);
    drawSeaweed(7.8f, -5.65f, Color(0.10f, 0.53f, 0.39f), frame);

    // Tube sponges.
    drawSponge(-10.0f, -5.65f, 0.85f, Color(0.90f, 0.48f, 0.18f));
    drawSponge(10.2f, -5.65f, 0.90f, Color(0.74f, 0.30f, 0.60f));
    drawSponge(0.0f, -5.65f, 0.85f, Color(0.92f, 0.68f, 0.20f));

    // Branching coral.
    drawCoral(-8.0f, -5.55f, PINK);
    drawCoral(-6.2f, -5.55f, PURPLE);
    drawCoral(5.8f, -5.55f, PINK);
    drawCoral(9.0f, -5.55f, ORANGE);

    // Brain coral mounds.
    drawBrainCoral(-4.8f, -5.55f);
    drawBrainCoral(2.4f, -5.55f);
    drawBrainCoral(7.4f, -5.55f);

    // Sea fans.
    drawSeaFan(-3.4f, -5.55f, PURPLE);
    drawSeaFan(3.6f, -5.55f, AQUA);

    // Rocks.
    drawRocks(-6.0f, -5.75f, Color(0.28f, 0.38f, 0.56f));
    drawRocks(0.5f, -5.75f, Color(0.32f, 0.50f, 0.50f));
    drawRocks(8.0f, -5.75f, Color(0.42f, 0.34f, 0.56f));

    // Anemones.
    drawAnemone(-2.8f, -5.45f, PINK, frame);
    drawAnemone(1.2f, -5.45f, ORANGE, frame);
    drawAnemone(4.6f, -5.45f, PURPLE, frame);

    // Shells.
    drawShell(-4.2f, -5.85f, PINK);
    drawShell(-1.2f, -5.85f, GOLD);
    drawShell(3.0f, -5.85f, AQUA);
    drawShell(6.8f, -5.85f, PINK);

    // Starfish.
    drawStarfish(-0.2f, -5.75f, ORANGE);
    drawStarfish(5.0f, -5.85f, PINK);
    drawStarfish(9.8f, -5.75f, GOLD);
    drawStarfish(-7.0f, -5.85f, Color(0.95f, 0.36f, 0.28f));
    drawStarfish(2.0f, -5.80f, Color(0.45f, 0.40f, 0.86f));

    // Snails and crabs.
    drawSeaSnail(8.8f, -5.80f, frame);
    drawSeaSnail(-5.0f, -5.80f, frame + 20);
    drawCrab(-3.0f, -5.75f, frame);
    drawCrab(3.2f, -5.80f, frame);

    // Treasure chest and shipwreck.
    drawTreasure(-8.8f, -5.60f, frame);
    drawShipwreck(0.0f, -5.15f, frame);
}

// ----------------------------------------------------------------------------
// 3D collision detection between two spherical bounds.
// ----------------------------------------------------------------------------

bool collisionDetected(float x1, float y1, float z1, float r1,
                       float x2, float y2, float z2, float r2)
{
    float dx = x1 - x2;
    float dy = y1 - y2;
    float dz = z1 - z2;
    float rr = r1 + r2;
    return dx * dx + dy * dy + dz * dz <= rr * rr;
}

// ----------------------------------------------------------------------------
// Camera, projection, lighting and scene setup.
// ----------------------------------------------------------------------------

void setCamera()
{
    glMatrixMode(GL_PROJECTION);
    glLoadIdentity();

    float aspect = static_cast<float>(WINDOW_WIDTH) /
                   static_cast<float>(WINDOW_HEIGHT);

    // Perspective projection gives the scene real depth.
    float nearPlane = 0.1f;
    float farPlane = 100.0f;
    float fov = radians(48.0f);
    float top = nearPlane * std::tan(fov / 2.0f);
    float right = top * aspect;

    glFrustum(-right, right, -top, top, nearPlane, farPlane);

    glMatrixMode(GL_MODELVIEW);
    glLoadIdentity();

    // Camera looks toward the reef from the front.
    glTranslatef(0.0f, 0.0f, -23.0f);
}

void setupLighting(bool nightMode)
{
    glEnable(GL_LIGHTING);
    glEnable(GL_LIGHT0);
    glEnable(GL_COLOR_MATERIAL);
    glColorMaterial(GL_FRONT_AND_BACK, GL_AMBIENT_AND_DIFFUSE);

    GLfloat position[] = { -5.0f, 8.0f, 8.0f, 1.0f };
    GLfloat ambientDay[] = { 0.34f, 0.38f, 0.44f, 1.0f };
    GLfloat diffuseDay[] = { 0.90f, 0.90f, 0.86f, 1.0f };
    GLfloat ambientNight[] = { 0.12f, 0.16f, 0.27f, 1.0f };
    GLfloat diffuseNight[] = { 0.35f, 0.42f, 0.62f, 1.0f };

    glLightfv(GL_LIGHT0, GL_POSITION, position);

    if (nightMode)
    {
        glLightfv(GL_LIGHT0, GL_AMBIENT, ambientNight);
        glLightfv(GL_LIGHT0, GL_DIFFUSE, diffuseNight);
    }
    else
    {
        glLightfv(GL_LIGHT0, GL_AMBIENT, ambientDay);
        glLightfv(GL_LIGHT0, GL_DIFFUSE, diffuseDay);
    }

    glEnable(GL_NORMALIZE);
    glShadeModel(GL_SMOOTH);
}

void drawSeabed(bool nightMode)
{
    glPushMatrix();
    glTranslatef(0, -6.45f, -1.5f);
    setColor(nightMode ? Color(0.30f, 0.27f, 0.22f) : SAND);
    drawBox(24.0f, 0.75f, 8.0f,
            nightMode ? Color(0.30f, 0.27f, 0.22f) : SAND);
    glPopMatrix();

    // Sand grains.
    for (int i = 0; i < 180; ++i)
    {
        float x = -11.8f + (i * 137 % 236) / 10.0f;
        float y = -6.05f + (i * 29 % 14) / 100.0f;
        Color grain = nightMode
            ? Color(0.45f, 0.40f, 0.33f)
            : ((i % 2) ? Color(0.76f, 0.58f, 0.34f)
                       : Color(0.96f, 0.82f, 0.58f));
        drawSphereAt(Vec3(x, y, -0.2f), 0.025f, grain);
    }
}

// ----------------------------------------------------------------------------
// Title and status information are displayed in the window title bar.
// This avoids external font libraries and keeps the project dependency list
// limited to GLFW, GLEW and OpenGL.
// ----------------------------------------------------------------------------

void updateWindowTitle(GLFWwindow* window, bool nightMode, bool paused)
{
    std::string title = "MARINE WONDERLAND 3D | ";
    title += nightMode ? "NIGHT MODE" : "DAY MODE";
    title += paused ? " | PAUSED" : " | RUNNING";
    title += " | ESC Exit | P Pause | R Reset | N Day/Night";
    glfwSetWindowTitle(window, title.c_str());
}

// ----------------------------------------------------------------------------
// Full scene renderer.
// ----------------------------------------------------------------------------

void renderScene(int frame, bool nightMode, bool paused,
                 float fish1, float fish2, float fish3,
                 float turtleX, float sharkX, float preyX,
                 bool preyVisible, int eatingTimer,
                 float diverX, float octopusX, float jellyY,
                 float rayX, float dolphinX, float submarineX,
                 Bubble bubbles[30])
{
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

    setCamera();
    setupLighting(nightMode);

    drawBackground(frame, nightMode);
    drawSeabed(nightMode);
    drawEnvironment(frame);

    if (nightMode)
        drawNightGlow(frame);

    // Large fish swim at different heights.
    float fishY1 = 4.0f + 0.24f * std::sin(frame * 0.065f);
    float fishY3 = -0.05f + 0.20f * std::sin(frame * 0.05f);

    drawFish(fish1, fishY1, 1.0f,
             Color(0.12f, 0.72f, 0.88f), 1, frame, -1.0f);

    drawClownFish(fish2, 2.6f, -1, frame);

    drawFish(fish3, fishY3, 0.72f, GOLD, 1, frame, -1.0f);

    // Turtle.
    float turtleY = -0.10f + 0.16f * std::sin(frame * 0.06f);
    drawTurtle(turtleX, turtleY, frame);

    // Jellyfish with independent vertical bobbing.
    float jellyBob = 0.36f * std::sin(frame * 0.045f);
    drawJellyfish(-0.8f, jellyY + jellyBob, frame, PURPLE);
    drawJellyfish(5.8f, jellyY + 1.0f - jellyBob, frame, PINK);

    // Octopuses.
    drawOctopus(octopusX, -0.9f + 0.10f * std::sin(frame * 0.04f), frame);
    drawOctopus(-5.8f + 0.24f * std::sin(frame * 0.035f),
                -1.4f + 0.08f * std::sin(frame * 0.05f), frame);

    // Small prey fish ahead of the shark.
    if (preyVisible)
    {
        drawFish(preyX, 0.80f + 0.06f * std::sin(frame * 0.2f),
                 0.48f, GOLD, 1, frame, -0.5f);
    }

    // Shark chase animation.
    drawShark(sharkX, 0.80f, 1, frame);

    if (!preyVisible && eatingTimer > 0)
    {
        // A small 3D speech marker appears during the gulp animation.
        glPushMatrix();
        glTranslatef(sharkX + 1.4f, 1.55f, 0.0f);
        setEmission(WHITE, 0.5f);
        setColor(WHITE);
        drawSphere(0.10f, 10, 8);
        clearEmission();
        glPopMatrix();
    }

    // Dolphin crosses the upper water.
    drawDolphin(dolphinX,
                3.0f + 0.20f * std::sin(frame * 0.07f),
                1, frame);

    // Research submarine cruises through the middle distance.
    drawSubmarine(submarineX, -1.15f, frame);

    // Two scuba divers swim above the reef.
    float diverY = 2.8f + 0.14f * std::sin(frame * 0.08f);
    drawScubaDiver(diverX, diverY, frame,
                   Color(0.88f, 0.18f, 0.12f));
    drawScubaDiver(diverX + 1.45f, diverY - 0.22f,
                   frame + 8, Color(0.16f, 0.30f, 0.82f));

    // Stingray.
    drawStingray(rayX,
                 1.35f + 0.24f * std::sin(frame * 0.055f), frame);

    // Seahorses.
    drawSeahorse(8.7f,
                 -1.0f + 0.10f * std::sin(frame * 0.08f), frame);
    drawSeahorse(-8.3f,
                 -1.35f + 0.12f * std::sin(frame * 0.07f),
                 frame + 25);

    // 3D bounding-sphere collision check between fish and turtle.
    bool fishTurtleTouching = collisionDetected(
        fish1, fishY1, -1.0f, 0.75f,
        turtleX, turtleY, -1.0f, 0.95f
    );
    (void)fishTurtleTouching;

    // First school of small orange fish.
    for (int i = 0; i < 7; ++i)
    {
        float sx = -5.0f + i * 0.52f
                   + std::fmod(frame * 0.025f, 3.0f);
        float sy = 0.55f + (i % 3) * 0.40f
                   + 0.08f * std::sin(frame * 0.08f + i);

        if (sx > 11.0f) sx -= 3.0f;

        int direction = (i % 2 == 0) ? 1 : -1;
        drawFish(sx, sy, 0.32f, ORANGE, direction,
                 frame, -0.3f - i * 0.02f);
    }

    // Second school of butterfly fish.
    for (int i = 0; i < 5; ++i)
    {
        float sx = 3.0f + i * 0.55f
                   - std::fmod(frame * 0.025f, 3.8f);
        float sy = 2.0f + (i % 2) * 0.48f
                   + 0.10f * std::sin(frame * 0.09f + i);
        if (sx < -11.0f) sx += 3.8f;

        drawButterflyFish(sx, sy, -1, frame + i * 4);
    }

    // Rising bubbles in front of the scenery.
    for (int i = 0; i < 30; ++i)
    {
        drawBubble(bubbles[i]);
    }

    // Pause indicator is represented by a floating golden marker.
    if (paused)
    {
        glPushMatrix();
        glTranslatef(0, 0, 1.0f);
        setEmission(GOLD, 0.6f);
        setColor(GOLD);
        drawSphere(0.18f, 14, 10);
        clearEmission();
        glPopMatrix();
    }
}

// ----------------------------------------------------------------------------
// Reset all moving-object positions and bubble positions.
// ----------------------------------------------------------------------------

void resetScene(int& frame,
                float& fish1, float& fish2, float& fish3,
                float& turtleX, float& sharkX, float& preyX,
                bool& preyVisible, int& eatingTimer,
                float& diverX, float& octopusX, float& jellyY,
                float& rayX, float& dolphinX, float& submarineX,
                Bubble bubbles[30])
{
    frame = 0;

    fish1 = -10.0f;
    fish2 = 10.0f;
    fish3 = -4.0f;

    turtleX = -8.0f;
    sharkX = -10.0f;
    preyX = -4.2f;

    preyVisible = true;
    eatingTimer = 0;

    diverX = 2.0f;
    octopusX = 3.0f;
    jellyY = 2.0f;
    rayX = -2.0f;
    dolphinX = -13.0f;
    submarineX = 13.0f;

    for (int i = 0; i < 30; ++i)
        resetBubble(bubbles[i]);
}

// ----------------------------------------------------------------------------
// Update animation positions. Pausing stops all movement.
// ----------------------------------------------------------------------------

void updateScene(int& frame,
                 float& fish1, float& fish2, float& fish3,
                 float& turtleX, float& sharkX, float& preyX,
                 bool& preyVisible, int& eatingTimer,
                 float& diverX, float& octopusX, float& jellyY,
                 float& rayX, float& dolphinX, float& submarineX,
                 Bubble bubbles[30])
{
    fish1 += 0.032f;
    if (fish1 > 13.5f) fish1 = -13.5f;

    fish2 -= 0.028f;
    if (fish2 < -13.5f) fish2 = 13.5f;

    fish3 += 0.024f;
    if (fish3 > 13.5f) fish3 = -13.5f;

    turtleX += 0.020f;
    if (turtleX > 13.5f) turtleX = -13.5f;

    // Shark follows the prey, catches it, pauses for a gulp, then restarts.
    if (preyVisible)
    {
        sharkX += 0.030f;
        preyX += 0.019f;

        if (sharkX + 1.65f >= preyX)
        {
            preyVisible = false;
            eatingTimer = 25;
        }
    }
    else if (eatingTimer > 0)
    {
        --eatingTimer;
    }
    else
    {
        sharkX = -10.0f;
        preyX = -4.2f;
        preyVisible = true;
    }

    diverX -= 0.020f;
    if (diverX < -14.0f) diverX = 14.0f;

    octopusX += (frame % 120 < 60) ? 0.010f : -0.010f;

    jellyY += (frame % 50 < 25) ? -0.025f : 0.025f;
    if (jellyY < 1.0f) jellyY = 3.2f;
    if (jellyY > 3.3f) jellyY = 1.1f;

    rayX += 0.020f;
    if (rayX > 13.5f) rayX = -13.5f;

    dolphinX += 0.028f;
    if (dolphinX > 14.0f) dolphinX = -14.0f;

    submarineX -= 0.020f;
    if (submarineX < -14.5f) submarineX = 14.5f;

    for (int i = 0; i < 30; ++i)
        updateBubble(bubbles[i], frame + i);

    ++frame;
}

// ----------------------------------------------------------------------------
// GLFW keyboard callback.
// ----------------------------------------------------------------------------

struct AppState
{
    bool paused;
    bool nightMode;
    bool resetRequested;
};

void keyCallback(GLFWwindow* window, int key, int scancode,
                 int action, int mods)
{
    (void)scancode;
    (void)mods;

    if (action != GLFW_PRESS)
        return;

    AppState* state = static_cast<AppState*>(
        glfwGetWindowUserPointer(window)
    );

    if (key == GLFW_KEY_ESCAPE)
        glfwSetWindowShouldClose(window, GLFW_TRUE);

    if (state == nullptr)
        return;

    if (key == GLFW_KEY_P)
        state->paused = !state->paused;

    if (key == GLFW_KEY_N)
        state->nightMode = !state->nightMode;

    if (key == GLFW_KEY_R)
        state->resetRequested = true;
}

// ----------------------------------------------------------------------------
// OpenGL initialization.
// ----------------------------------------------------------------------------

bool initializeOpenGL(GLFWwindow*& window)
{
    if (!glfwInit())
    {
        std::cerr << "ERROR: GLFW initialization failed.\n";
        return false;
    }

    // Compatibility context is required because this teaching project uses
    // immediate-mode OpenGL primitives (glBegin/glEnd and matrix stack).
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 2);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 1);
    glfwWindowHint(GLFW_RESIZABLE, GLFW_FALSE);
    glfwWindowHint(GLFW_DEPTH_BITS, 24);

    window = glfwCreateWindow(
        WINDOW_WIDTH,
        WINDOW_HEIGHT,
        "Marine Wonderland - Full 3D Underwater World",
        nullptr,
        nullptr
    );

    if (!window)
    {
        std::cerr << "ERROR: GLFW window creation failed.\n";
        glfwTerminate();
        return false;
    }

    glfwMakeContextCurrent(window);
    glfwSwapInterval(1);

    glewExperimental = GL_TRUE;
    GLenum glewStatus = glewInit();

    if (glewStatus != GLEW_OK)
    {
        std::cerr << "ERROR: GLEW initialization failed: "
                  << glewGetErrorString(glewStatus) << "\n";
        glfwDestroyWindow(window);
        glfwTerminate();
        return false;
    }

    // GLEW may leave an invalid enum error on some compatibility drivers.
    glGetError();

    glViewport(0, 0, WINDOW_WIDTH, WINDOW_HEIGHT);
    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LEQUAL);
    glEnable(GL_CULL_FACE);
    glCullFace(GL_BACK);
    glFrontFace(GL_CCW);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

    glClearColor(0.0f, 0.12f, 0.30f, 1.0f);

    return true;
}

// ----------------------------------------------------------------------------
// Main function.
// ----------------------------------------------------------------------------

int main()
{
    std::srand(static_cast<unsigned int>(std::time(nullptr)));

    GLFWwindow* window = nullptr;

    if (!initializeOpenGL(window))
        return -1;

    AppState app;
    app.paused = false;
    app.nightMode = false;
    app.resetRequested = false;

    glfwSetWindowUserPointer(window, &app);
    glfwSetKeyCallback(window, keyCallback);

    // Original project state, converted to 3D world coordinates.
    int frame = 0;

    float fish1 = -10.0f;
    float fish2 = 10.0f;
    float fish3 = -4.0f;

    float turtleX = -8.0f;
    float sharkX = -10.0f;
    float preyX = -4.2f;

    bool preyVisible = true;
    int eatingTimer = 0;

    float diverX = 2.0f;
    float octopusX = 3.0f;
    float jellyY = 2.0f;
    float rayX = -2.0f;
    float dolphinX = -13.0f;
    float submarineX = 13.0f;

    Bubble bubbles[30];

    for (int i = 0; i < 30; ++i)
        resetBubble(bubbles[i]);

    updateWindowTitle(window, app.nightMode, app.paused);

    // Main animation loop.
    while (!glfwWindowShouldClose(window))
    {
        glfwPollEvents();

        if (app.resetRequested)
        {
            resetScene(
                frame,
                fish1, fish2, fish3,
                turtleX, sharkX, preyX,
                preyVisible, eatingTimer,
                diverX, octopusX, jellyY,
                rayX, dolphinX, submarineX,
                bubbles
            );

            app.resetRequested = false;
        }

        updateWindowTitle(window, app.nightMode, app.paused);

        renderScene(
            frame,
            app.nightMode,
            app.paused,
            fish1, fish2, fish3,
            turtleX, sharkX, preyX,
            preyVisible, eatingTimer,
            diverX, octopusX, jellyY,
            rayX, dolphinX, submarineX,
            bubbles
        );

        glfwSwapBuffers(window);

        if (!app.paused)
        {
            updateScene(
                frame,
                fish1, fish2, fish3,
                turtleX, sharkX, preyX,
                preyVisible, eatingTimer,
                diverX, octopusX, jellyY,
                rayX, dolphinX, submarineX,
                bubbles
            );
        }
    }

    glfwDestroyWindow(window);
    glfwTerminate();

    return 0;
}

// ============================================================================
// END OF MARINE WONDERLAND 3D PROJECT
// ============================================================================

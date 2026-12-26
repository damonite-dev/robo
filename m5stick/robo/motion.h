// what's happening to him: picked up, upside down, put on his face, shaken, dropped.
// eats what the motion chip says (in g, about every 40ms). no hardware in here, so it can be tested on a computer
#pragma once
#include <math.h>
#include <stdint.h>

enum { MV_NONE, MV_SHAKE, MV_LIFT, MV_OVER, MV_BACK, MV_DOWN, MV_UP, MV_FALL };
struct Motion {
    int usual = 0;                          // which way up he normally is, +1 or -1 on x. 0 = not sure yet. he learns it, so it can't be wrong for a flipped screen
    bool over = false, down = false;        // upside down, on his face
    float sx = 0, sy = 0, sz = 0;           // smoothed: which way is up
    bool going = false; uint32_t shakeFrom = 0, last = 0, stillFrom = 0, liftAt = 0, moveFrom = 0, sideFrom = 0, downFrom = 0, fallFrom = 0, hitAt = 0, fellAt = 0; int side = 0, hits = 0;

    int step(float x, float y, float z, uint32_t t) {
        if (!going) { going = true; sx = x; sy = y; sz = z; stillFrom = last = t; fallFrom = moveFrom = sideFrom = downFrom = 0; fellAt = liftAt = t - 60000; }
        float dt = (float)(t - last); last = t;
        float size = sqrtf(x * x + y * y + z * z), off = sqrtf((x - sx) * (x - sx) + (y - sy) * (y - sy) + (z - sz) * (z - sz));
        float k = 1 - expf(-dt / 300); sx += (x - sx) * k; sy += (y - sy) * k; sz += (z - sz) * k;
        if (size > 2.2f) {                  // shaken
            if (t - hitAt > 700) { shakeFrom = t; hits = 0; }
            hitAt = t;
            if (++hits >= 6 && t - shakeFrom > 1500) { hits = 0; shakeFrom = stillFrom = t; return MV_SHAKE; }   // a quick one only moves his eyes (Shove), dizzy takes a while
        }
        if (size < .35f) {                  // nothing pulls on him: he's in the air
            if (!fallFrom) fallFrom = t | 1;
            else if (t - fallFrom > 110 && t - fellAt > 3000) { fellAt = t; stillFrom = t; return MV_FALL; }
        } else fallFrom = 0;

        // on his face. the way back needs less, so he doesn't flicker
        if (!down) {
            if (sz < -.85f && off < .15f) { if (!downFrom) downFrom = t | 1; else if (t - downFrom > 1200) { down = true; over = false; stillFrom = t; return MV_DOWN; } } else downFrom = 0;
        } else if (sz > -.5f) { down = false; downFrom = 0; stillFrom = liftAt = t; return MV_UP; }

        // upside down
        int now = sx > .75f ? 1 : sx < -.75f ? -1 : 0;
        if (now != side) { side = now; sideFrom = t; }
        if (side && !down) {
            uint32_t held = t - sideFrom;
            if (!usual && held > 5000) usual = side;
            else if (usual && side == -usual && !over && held > 500) { over = true; stillFrom = t; return MV_OVER; }
            else if (over && side == -usual && held > 60000) { usual = side; over = false; }   // a whole minute? then that's just how he stands now
        }
        if (over && (side == usual || (fabsf(sx) < .4f && t - sideFrom > 400))) { over = false; stillFrom = liftAt = t; return MV_BACK; }

        // picked up: he sat still for a while, and now he's really moving. a bump on the table or a button press is over too fast
        if (off > .09f) { if (!moveFrom) moveFrom = t | 1; } else if (off < .05f) moveFrom = 0;
        if (moveFrom && (int32_t)(t - moveFrom) > 280) {
            bool rested = moveFrom - stillFrom > 6000 && t - liftAt > 12000;
            stillFrom = t;
            if (rested && !over && !down) { liftAt = t; return MV_LIFT; }
        }
        return MV_NONE;
    }
};

// which way he's being pushed, so his eyes can go there. adds up the pushes to get a speed.
// the gyro says how he's turning, so tilting him doesn't look like a push
struct Shove {
    float gx = 0, gy = 0, gz = 0, vx = 0, vy = 0, most = 0;   // which way is up, how fast he's going (right and up on his screen), the fastest lately
    float x = 0, y = 0; bool on = false; uint32_t last = 0, at = 0; bool going = false;

    // a = g, w = degrees a second, top = which end of x is the top of his screen (+1 or -1). true while his eyes should go to x, y (-1 to 1, y is up)
    bool step(const float a[3], const float w[3], int top, uint32_t t) {
        if (!going || t - last > 500) { going = true; gx = a[0]; gy = a[1]; gz = a[2]; vx = vy = most = 0; on = false; last = t; return false; }
        float dt = (t - last) / 1000.f; last = t;
        float r = dt * .0174533f, p = w[0] * r, q = w[1] * r, s = w[2] * r, X = gx, Y = gy, Z = gz;
        gx += Y * s - Z * q; gy += Z * p - X * s; gz += X * q - Y * p;
        float k = 1 - expf(-dt / .8f); gx += (a[0] - gx) * k; gy += (a[1] - gy) * k; gz += (a[2] - gz) * k;
        float fade = expf(-dt / .3f);
        vx = (vx - top * (a[1] - gy) * dt) * fade; vy = (vy + top * (a[0] - gx) * dt) * fade;
        float v = sqrtf(vx * vx + vy * vy);
        most *= expf(-dt / 1.5f); if (v > most) most = v;
        bool back = vx * x + vy * y < 0;
        if (v > (back ? .06f : .035f) && v > most * (back ? .7f : .5f)) { float n = fminf(1, .4f + v * 5) / v; x = vx * n; y = vy * n; on = true; at = t; }   // stopping pushes him back a little, that doesn't count
        else if (on && t - at > 450) on = false;
        return on;
    }
};

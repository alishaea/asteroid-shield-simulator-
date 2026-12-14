// physics.h  -  shared by the serial, OpenMP and CUDA versions.
// Simple model: the asteroid moves under the Sun's gravity (2D, in the
// plane of Earth's orbit). Earth moves on a circular orbit. A clone
// "hits" if it comes within IMPACT_R of Earth.
#pragma once
#include <cmath>

#ifdef __CUDACC__
  #define HD __host__ __device__
#else
  #define HD
#endif

// Units: AU, days
#define GM_SUN    2.959122082855911e-4   // AU^3 / day^2
#define EARTH_W   (2.0 * 3.14159265358979 / 365.25)  // rad / day
#define IMPACT_R  0.001                   // "danger zone" radius, AU (~150,000 km)
#define DT        0.05                    // time step, days
#define T_END     400.0                   // simulate 400 days
#define MS_TO_AUD (86400.0 / 1.495978707e11)  // 1 m/s in AU/day

struct State { double x, y, vx, vy; };

HD inline void earth_pos(double t, double& ex, double& ey) {
    ex = cos(EARTH_W * t);
    ey = sin(EARTH_W * t);
}

HD inline void accel(double x, double y, double& ax, double& ay) {
    double r2 = x * x + y * y;
    double r3 = r2 * sqrt(r2);
    ax = -GM_SUN * x / r3;
    ay = -GM_SUN * y / r3;
}

// One Runge-Kutta 4 step
HD inline void rk4_step(State& s, double dt) {
    double ax1, ay1, ax2, ay2, ax3, ay3, ax4, ay4;
    accel(s.x, s.y, ax1, ay1);
    accel(s.x + 0.5*dt*s.vx, s.y + 0.5*dt*s.vy, ax2, ay2);
    double vx2 = s.vx + 0.5*dt*ax1, vy2 = s.vy + 0.5*dt*ay1;
    accel(s.x + 0.5*dt*vx2, s.y + 0.5*dt*vy2, ax3, ay3);
    double vx3 = s.vx + 0.5*dt*ax2, vy3 = s.vy + 0.5*dt*ay2;
    accel(s.x + dt*vx3, s.y + dt*vy3, ax4, ay4);
    double vx4 = s.vx + dt*ax3, vy4 = s.vy + dt*ay3;

    s.x  += dt/6.0 * (s.vx + 2*vx2 + 2*vx3 + vx4);
    s.y  += dt/6.0 * (s.vy + 2*vy2 + 2*vy3 + vy4);
    s.vx += dt/6.0 * (ax1 + 2*ax2 + 2*ax3 + ax4);
    s.vy += dt/6.0 * (ay1 + 2*ay2 + 2*ay3 + ay4);
}

// Simulate one clone with one deflection strategy.
// dv_ms = push in m/s along the direction of motion, applied at time t_push.
// Returns 1 if it hits Earth, 0 otherwise. min_dist = closest approach (AU).
HD inline int simulate(State s, double dv_ms, double t_push, double& min_dist) {
    min_dist = 1e9;
    bool pushed = (dv_ms == 0.0);
    int steps = (int)(T_END / DT);
    for (int i = 0; i < steps; i++) {
        double t = i * DT;
        if (!pushed && t >= t_push) {          // apply the deflection once
            double v = sqrt(s.vx*s.vx + s.vy*s.vy);
            double dv = dv_ms * MS_TO_AUD;
            s.vx += dv * s.vx / v;
            s.vy += dv * s.vy / v;
            pushed = true;
        }
        rk4_step(s, DT);
        double ex, ey;
        earth_pos(t + DT, ex, ey);
        double dx = s.x - ex, dy = s.y - ey;
        double d = sqrt(dx*dx + dy*dy);
        if (d < min_dist) min_dist = d;
        if (d < IMPACT_R) return 1;            // impact: stop early
    }
    return 0;
}

// ---------- Scenario (host only) ----------
#define T_HIT 365.25   // the nominal asteroid hits Earth after 1 year

// Builds the "best guess" starting state by running time backwards from an
// impact: at T_HIT the asteroid is exactly at Earth, moving ~10 km/s relative.
inline State nominal_state() {
    double ex, ey;
    earth_pos(T_HIT, ex, ey);
    double evx = -EARTH_W * ey, evy = EARTH_W * ex;     // Earth's velocity
    State s = { ex, ey, evx - 0.0040, evy - 0.0045 };   // relative velocity ~ 10 km/s
    int steps = (int)(T_HIT / DT + 0.5);
    for (int i = 0; i < steps; i++) rk4_step(s, -DT);    // run backwards
    return s;
}

// Uncertainty in the starting state (1-sigma)
#define SIGMA_POS 2.0e-5   // AU  (~3,000 km)
#define SIGMA_VEL 1.0e-7   // AU/day (~0.17 m/s)

// Deflection strategies: index 0 = no deflection
#define N_STRAT 10
static const double STRAT_DV[N_STRAT]   = {0, 5, 10, 20,  5, 10, 20,  5, 10, 20};   // m/s
static const double STRAT_LEAD[N_STRAT] = {0, 60, 60, 60, 180, 180, 180, 300, 300, 300}; // days before T_HIT

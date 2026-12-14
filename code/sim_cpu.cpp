// sim_cpu.cpp - serial and OpenMP versions.
// Build: g++ -O3 -fopenmp sim_cpu.cpp -o sim_cpu
// Run:   ./sim_cpu <N> <threads>     (threads = 1 means serial)
#include <cstdio>
#include <cstdlib>
#include <vector>
#include <random>
#include <omp.h>
#include "physics.h"

int main(int argc, char** argv) {
    int N = argc > 1 ? atoi(argv[1]) : 10000;
    int threads = argc > 2 ? atoi(argv[2]) : 1;
    omp_set_num_threads(threads);

    // 1. Create N clones around the nominal state (same seed = same clones every run)
    State nom = nominal_state();
    std::vector<State> clones(N);
    std::mt19937_64 rng(42);
    std::normal_distribution<double> g(0.0, 1.0);
    for (int i = 0; i < N; i++) {
        clones[i].x  = nom.x  + SIGMA_POS * g(rng);
        clones[i].y  = nom.y  + SIGMA_POS * g(rng);
        clones[i].vx = nom.vx + SIGMA_VEL * g(rng);
        clones[i].vy = nom.vy + SIGMA_VEL * g(rng);
    }

    std::vector<int> hit((size_t)N * N_STRAT);
    std::vector<double> mind((size_t)N * N_STRAT);

    // 2. Simulate every clone for every strategy (this loop is the parallel part)
    double t0 = omp_get_wtime();
    #pragma omp parallel for schedule(dynamic, 64)
    for (long k = 0; k < (long)N * N_STRAT; k++) {
        int s = k / N, i = k % N;
        double t_push = T_HIT - STRAT_LEAD[s];
        hit[k] = simulate(clones[i], STRAT_DV[s], t_push, mind[k]);
    }
    double secs = omp_get_wtime() - t0;

    // 3. Impact probability per strategy
    FILE* f = fopen("summary_cpu.csv", "w");
    fprintf(f, "strategy,dv_ms,lead_days,hits,N,impact_prob\n");
    for (int s = 0; s < N_STRAT; s++) {
        long h = 0;
        for (int i = 0; i < N; i++) h += hit[(size_t)s * N + i];
        fprintf(f, "%d,%.1f,%.0f,%ld,%d,%.4f\n", s, STRAT_DV[s], STRAT_LEAD[s], h, N, (double)h / N);
        printf("strategy %d  dv=%.1f m/s  lead=%3.0f d  impact prob = %.4f\n",
               s, STRAT_DV[s], STRAT_LEAD[s], (double)h / N);
    }
    fclose(f);

    // 4. Save results of each clone (for checking CPU vs GPU and for the AI part)
    f = fopen("clones_cpu.csv", "w");
    fprintf(f, "clone,strategy,dv_ms,lead_days,dx0,dy0,dvx0,dvy0,hit,min_dist\n");
    for (int s = 0; s < N_STRAT; s++)
        for (int i = 0; i < N && i < 20000; i++) {
            size_t k = (size_t)s * N + i;
            fprintf(f, "%d,%d,%.1f,%.0f,%.6e,%.6e,%.6e,%.6e,%d,%.6e\n", i, s, STRAT_DV[s], STRAT_LEAD[s],
                    clones[i].x - nom.x, clones[i].y - nom.y, clones[i].vx - nom.vx, clones[i].vy - nom.vy,
                    hit[k], mind[k]);
        }
    fclose(f);

    // 5. Save 200 example trajectories (no deflection, and strategy 6) for the plots
    f = fopen("traj.csv", "w");
    fprintf(f, "clone,strategy,t,x,y,hit\n");
    int show[2] = {0, 6};
    for (int a = 0; a < 2; a++) {
        int s = show[a];
        for (int i = 0; i < N && i < 200; i++) {
            State c = clones[i];
            bool pushed = (STRAT_DV[s] == 0.0);
            int h = hit[(size_t)s * N + i];
            for (int step = 0; step < (int)(T_END / DT); step++) {
                double t = step * DT;
                if (!pushed && t >= T_HIT - STRAT_LEAD[s]) {
                    double v = sqrt(c.vx*c.vx + c.vy*c.vy), dv = STRAT_DV[s] * MS_TO_AUD;
                    c.vx += dv * c.vx / v; c.vy += dv * c.vy / v; pushed = true;
                }
                if (step % 40 == 0) fprintf(f, "%d,%d,%.1f,%.6f,%.6f,%d\n", i, s, t, c.x, c.y, h);
                rk4_step(c, DT);
                double ex, ey; earth_pos(t + DT, ex, ey);
                if (h && hypot(c.x - ex, c.y - ey) < IMPACT_R) break;
            }
        }
    }
    fclose(f);

    // 6. Timing line (append to times.csv)
    const char* mode = threads == 1 ? "serial" : "openmp";
    printf("%s N=%d threads=%d time=%.3f s\n", mode, N, threads, secs);
    f = fopen("times.csv", "a");
    fprintf(f, "%s,%d,%d,%.4f\n", mode, N, threads, secs);
    fclose(f);
    return 0;
}

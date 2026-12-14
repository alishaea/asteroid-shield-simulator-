// sim_gpu.cu - CUDA version. One GPU thread = one (clone, strategy) pair.
// Build: nvcc -O3 -arch=native sim_gpu.cu -o sim_gpu
//        (on Colab/Kaggle T4 use: nvcc -O3 -arch=sm_75 sim_gpu.cu -o sim_gpu)
// Run:   ./sim_gpu <N> <block_size>
#include <cstdio>
#include <cstdlib>
#include <vector>
#include <random>
#include <cuda_runtime.h>
#include "physics.h"

__constant__ double d_dv[N_STRAT];     // strategy table copied into GPU constant memory
__constant__ double d_lead[N_STRAT];

__global__ void simulate_kernel(const State* clones, int N, int* hit, double* mind) {
    long k = (long)blockIdx.x * blockDim.x + threadIdx.x;
    if (k >= (long)N * N_STRAT) return;
    int s = k / N, i = k % N;
    double md;
    hit[k] = simulate(clones[i], d_dv[s], T_HIT - d_lead[s], md);
    mind[k] = md;
}

#define CHECK(x) do { cudaError_t e = (x); if (e != cudaSuccess) { \
    printf("CUDA error: %s (line %d)\n", cudaGetErrorString(e), __LINE__); return 1; } } while (0)

int main(int argc, char** argv) {
    int N = argc > 1 ? atoi(argv[1]) : 10000;
    int block = argc > 2 ? atoi(argv[2]) : 256;

    // 1. Same clones as the CPU version (same seed, same order)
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
    size_t total = (size_t)N * N_STRAT;

    // 2. Copy data to the GPU
    State* d_clones; int* d_hit; double* d_mind;
    CHECK(cudaMalloc(&d_clones, N * sizeof(State)));
    CHECK(cudaMalloc(&d_hit, total * sizeof(int)));
    CHECK(cudaMalloc(&d_mind, total * sizeof(double)));
    CHECK(cudaMemcpy(d_clones, clones.data(), N * sizeof(State), cudaMemcpyHostToDevice));
    CHECK(cudaMemcpyToSymbol(d_dv, STRAT_DV, sizeof(STRAT_DV)));
    CHECK(cudaMemcpyToSymbol(d_lead, STRAT_LEAD, sizeof(STRAT_LEAD)));

    // 3. Launch and time the kernel
    int grid = (int)((total + block - 1) / block);
    cudaEvent_t a, b; cudaEventCreate(&a); cudaEventCreate(&b);
    cudaEventRecord(a);
    simulate_kernel<<<grid, block>>>(d_clones, N, d_hit, d_mind);
    cudaEventRecord(b);
    CHECK(cudaEventSynchronize(b));
    CHECK(cudaGetLastError());
    float ms; cudaEventElapsedTime(&ms, a, b);
    double secs = ms / 1000.0;

    // 4. Copy results back
    std::vector<int> hit(total);
    std::vector<double> mind(total);
    CHECK(cudaMemcpy(hit.data(), d_hit, total * sizeof(int), cudaMemcpyDeviceToHost));
    CHECK(cudaMemcpy(mind.data(), d_mind, total * sizeof(double), cudaMemcpyDeviceToHost));

    // 5. Impact probability per strategy
    FILE* f = fopen("summary_gpu.csv", "w");
    fprintf(f, "strategy,dv_ms,lead_days,hits,N,impact_prob\n");
    for (int s = 0; s < N_STRAT; s++) {
        long h = 0;
        for (int i = 0; i < N; i++) h += hit[(size_t)s * N + i];
        fprintf(f, "%d,%.1f,%.0f,%ld,%d,%.4f\n", s, STRAT_DV[s], STRAT_LEAD[s], h, N, (double)h / N);
        printf("strategy %d  dv=%.1f m/s  lead=%3.0f d  impact prob = %.4f\n",
               s, STRAT_DV[s], STRAT_LEAD[s], (double)h / N);
    }
    fclose(f);

    cudaDeviceProp p; cudaGetDeviceProperties(&p, 0);
    printf("gpu (%s) N=%d block=%d time=%.3f s\n", p.name, N, block, secs);
    f = fopen("times.csv", "a");
    fprintf(f, "cuda,%d,%d,%.4f\n", N, block, secs);
    fclose(f);

    cudaFree(d_clones); cudaFree(d_hit); cudaFree(d_mind);
    return 0;
}

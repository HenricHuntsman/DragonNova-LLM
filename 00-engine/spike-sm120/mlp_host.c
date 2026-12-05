// mlp_host.c — verify rope and swiglu on SM120 vs CPU.
#include <cuda.h>
#include <stdio.h>
#include <stdlib.h>
#include <math.h>

#define HALF 64
#define N 1024
#define CK(x) do { CUresult _r = (x); if (_r != CUDA_SUCCESS) { \
    const char *_s = 0; cuGetErrorString(_r, &_s); \
    fprintf(stderr, "CUDA error %d at %s: %s\n", (int)_r, #x, _s ? _s : "?"); \
    return 1; } } while (0)

int main(int argc, char **argv) {
    if (argc < 2) { fprintf(stderr, "usage: %s <mlp.cubin>\n", argv[0]); return 2; }
    srand(11);
    float *X = malloc(2 * HALF * sizeof(float)), *Xref = malloc(2 * HALF * sizeof(float));
    float *C = malloc(HALF * sizeof(float)), *S = malloc(HALF * sizeof(float));
    for (int i = 0; i < 2 * HALF; i++) { X[i] = (rand() % 2000 - 1000) / 100.0f; Xref[i] = X[i]; }
    for (int i = 0; i < HALF; i++) { C[i] = cosf(i * 0.1f); S[i] = sinf(i * 0.1f); }
    // CPU rope
    for (int i = 0; i < HALF; i++) {
        float a = Xref[i], b = Xref[i + HALF];
        Xref[i] = a * C[i] - b * S[i];
        Xref[i + HALF] = a * S[i] + b * C[i];
    }

    float *G = malloc(N * sizeof(float)), *U = malloc(N * sizeof(float));
    float *Yref = malloc(N * sizeof(float)), *Y = malloc(N * sizeof(float));
    for (int i = 0; i < N; i++) { G[i] = (rand() % 2000 - 1000) / 100.0f; U[i] = (rand() % 2000 - 1000) / 100.0f; }
    for (int i = 0; i < N; i++) { float sig = 0.5f + 0.5f * tanhf(0.5f * G[i]); Yref[i] = G[i] * sig * U[i]; }

    CK(cuInit(0));
    CUdevice dev; CK(cuDeviceGet(&dev, 0));
    char name[256] = {0}; CK(cuDeviceGetName(name, sizeof(name), dev));
    int maj = 0, min = 0;
    CK(cuDeviceGetAttribute(&maj, CU_DEVICE_ATTRIBUTE_COMPUTE_CAPABILITY_MAJOR, dev));
    CK(cuDeviceGetAttribute(&min, CU_DEVICE_ATTRIBUTE_COMPUTE_CAPABILITY_MINOR, dev));
    printf("GPU     : %s (SM%d%d)\n", name, maj, min);
    CUcontext ctx; CK(cuCtxCreate(&ctx, 0, 0, dev));
    CUmodule mod; CK(cuModuleLoad(&mod, argv[1]));

    // ---- rope ----
    CUfunction rp; CK(cuModuleGetFunction(&rp, mod, "rope"));
    CUdeviceptr dX = 0, dC = 0, dS = 0;
    CK(cuMemAlloc(&dX, 2 * HALF * sizeof(float)));
    CK(cuMemAlloc(&dC, HALF * sizeof(float)));
    CK(cuMemAlloc(&dS, HALF * sizeof(float)));
    CK(cuMemcpyHtoD(dX, X, 2 * HALF * sizeof(float)));
    CK(cuMemcpyHtoD(dC, C, HALF * sizeof(float)));
    CK(cuMemcpyHtoD(dS, S, HALF * sizeof(float)));
    unsigned hf = HALF; void *p1[] = { &dX, &dC, &dS, &hf };
    CK(cuLaunchKernel(rp, 1, 1, 1, HALF, 1, 1, 0, 0, p1, 0));
    CK(cuCtxSynchronize());
    CK(cuMemcpyDtoH(X, dX, 2 * HALF * sizeof(float)));
    double mr = 0.0; for (int i = 0; i < 2 * HALF; i++) { double d = fabs((double)X[i] - Xref[i]) / (fabs((double)Xref[i]) + 1e-6); if (d > mr) mr = d; }
    printf("rope    : max_rel_err=%.3e -> %s\n", mr, mr < 1e-4 ? "PASS" : "FAIL");

    // ---- swiglu ----
    CUfunction sg; CK(cuModuleGetFunction(&sg, mod, "swiglu"));
    CUdeviceptr dG = 0, dU = 0, dY = 0;
    CK(cuMemAlloc(&dG, N * sizeof(float)));
    CK(cuMemAlloc(&dU, N * sizeof(float)));
    CK(cuMemAlloc(&dY, N * sizeof(float)));
    CK(cuMemcpyHtoD(dG, G, N * sizeof(float)));
    CK(cuMemcpyHtoD(dU, U, N * sizeof(float)));
    unsigned nn = N; void *p2[] = { &dG, &dU, &dY, &nn };
    CK(cuLaunchKernel(sg, (N+255)/256, 1, 1, 256, 1, 1, 0, 0, p2, 0));
    CK(cuCtxSynchronize());
    CK(cuMemcpyDtoH(Y, dY, N * sizeof(float)));
    double ms=0.0; int wi=0; for(int i=0;i<N;i++){double d=fabs((double)Y[i]-Yref[i])/(fabs((double)Yref[i])+1e-6); if(d>ms){ms=d;wi=i;}} printf("worst i=%d Y=%g ref=%g G=%g U=%g\n",wi,Y[wi],Yref[wi],G[wi],U[wi]);
    printf("Y[0..3]=%.3f %.3f %.3f %.3f ref=%.3f %.3f %.3f %.3f\n",Y[0],Y[1],Y[2],Y[3],Yref[0],Yref[1],Yref[2],Yref[3]);
    printf("swiglu  : max_rel_err=%.3e -> %s\n", ms, ms < 1e-3 ? "PASS" : "FAIL");

    return (mr < 1e-4 && ms < 1e-3) ? 0 : 1;
}
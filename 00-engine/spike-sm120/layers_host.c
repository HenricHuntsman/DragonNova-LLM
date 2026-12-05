// layers_host.c — verify rmsnorm and argmax on SM120 vs CPU.
#include <cuda.h>
#include <stdio.h>
#include <stdlib.h>
#include <math.h>

#define N 1024
#define CK(x) do { CUresult _r = (x); if (_r != CUDA_SUCCESS) { \
    const char *_s = 0; cuGetErrorString(_r, &_s); \
    fprintf(stderr, "CUDA error %d at %s: %s\n", (int)_r, #x, _s ? _s : "?"); \
    return 1; } } while (0)

int main(int argc, char **argv) {
    if (argc < 2) { fprintf(stderr, "usage: %s <layers.cubin>\n", argv[0]); return 2; }
    float *X = malloc(N * sizeof(float)), *W = malloc(N * sizeof(float));
    float *Yref = malloc(N * sizeof(float)), *Y = malloc(N * sizeof(float));
    srand(5);
    for (int i = 0; i < N; i++) { X[i] = (rand() % 2000 - 1000) / 100.0f; W[i] = 0.5f + (rand() % 1000) / 1000.0f; }
    float eps = 1e-5f;

    // CPU rmsnorm
    double sum = 0.0; for (int i = 0; i < N; i++) sum += (double)X[i] * X[i];
    float mean = (float)(sum / N) + eps;
    float rstd = 1.0f / sqrtf(mean);
    for (int i = 0; i < N; i++) Yref[i] = X[i] * rstd * W[i];
    // CPU argmax
    int bi = 0; for (int i = 1; i < N; i++) if (X[i] > X[bi]) bi = i;

    CK(cuInit(0));
    CUdevice dev; CK(cuDeviceGet(&dev, 0));
    char name[256] = {0}; CK(cuDeviceGetName(name, sizeof(name), dev));
    int maj = 0, min = 0;
    CK(cuDeviceGetAttribute(&maj, CU_DEVICE_ATTRIBUTE_COMPUTE_CAPABILITY_MAJOR, dev));
    CK(cuDeviceGetAttribute(&min, CU_DEVICE_ATTRIBUTE_COMPUTE_CAPABILITY_MINOR, dev));
    printf("GPU     : %s (SM%d%d)\n", name, maj, min);

    CUcontext ctx; CK(cuCtxCreate(&ctx, 0, 0, dev));
    CUmodule mod; CK(cuModuleLoad(&mod, argv[1]));

    // ---- rmsnorm ----
    CUfunction rn; CK(cuModuleGetFunction(&rn, mod, "rmsnorm"));
    CUdeviceptr dX = 0, dW = 0, dY = 0;
    CK(cuMemAlloc(&dX, N * sizeof(float)));
    CK(cuMemAlloc(&dW, N * sizeof(float)));
    CK(cuMemAlloc(&dY, N * sizeof(float)));
    CK(cuMemcpyHtoD(dX, X, N * sizeof(float)));
    CK(cuMemcpyHtoD(dW, W, N * sizeof(float)));
    unsigned nn = N; float e = eps;
    void *p1[] = { &dX, &dW, &dY, &nn, &e };
    CK(cuLaunchKernel(rn, 1, 1, 1, 1, 1, 1, 0, 0, p1, 0));
    CK(cuCtxSynchronize());
    CK(cuMemcpyDtoH(Y, dY, N * sizeof(float)));
    double maxrel = 0.0; for (int i = 0; i < N; i++) { double d = fabs((double)Y[i] - Yref[i]) / (fabs((double)Yref[i]) + 1e-6); if (d > maxrel) maxrel = d; }
    printf("rmsnorm : max_rel_err=%.3e -> %s\n", maxrel, maxrel < 1e-4 ? "PASS" : "FAIL");

    // ---- argmax ----
    CUfunction am; CK(cuModuleGetFunction(&am, mod, "argmax"));
    CUdeviceptr dXo = 0, dYo = 0; unsigned outidx = 999;
    CK(cuMemAlloc(&dXo, N * sizeof(float)));
    CK(cuMemAlloc(&dYo, sizeof(unsigned)));
    CK(cuMemcpyHtoD(dXo, X, N * sizeof(float)));
    void *p2[] = { &dXo, &dYo, &nn };
    CK(cuLaunchKernel(am, 1, 1, 1, 1, 1, 1, 0, 0, p2, 0));
    CK(cuCtxSynchronize());
    CK(cuMemcpyDtoH(&outidx, dYo, sizeof(unsigned)));
    printf("argmax  : gpu=%u cpu=%d -> %s\n", outidx, bi, outidx == (unsigned)bi ? "PASS" : "FAIL");

    int ok = (maxrel < 1e-4) && (outidx == (unsigned)bi);
    return ok ? 0 : 1;
}
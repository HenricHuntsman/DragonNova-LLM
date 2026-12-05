// q8block_host.c — verify block-scale Q8_0 matmul on SM120 vs CPU reference.
#include <cuda.h>
#include <stdio.h>
#include <stdlib.h>
#include <math.h>

#define M 64
#define K 256
#define NB (K / 32)
#define CK(x) do { CUresult _r = (x); if (_r != CUDA_SUCCESS) { \
    const char *_s = 0; cuGetErrorString(_r, &_s); \
    fprintf(stderr, "CUDA error %d at %s: %s\n", (int)_r, #x, _s ? _s : "?"); \
    return 1; } } while (0)

int main(int argc, char **argv) {
    if (argc < 2) { fprintf(stderr, "usage: %s <q8block.cubin>\n", argv[0]); return 2; }

    signed char *W = malloc((size_t)M * K), *X = malloc(K);
    float *sW = malloc((size_t)M * NB * sizeof(float)), *sX = malloc(NB * sizeof(float));
    float *Cref = malloc(M * sizeof(float)), *C = malloc(M * sizeof(float));
    srand(99);
    for (int i = 0; i < M * K; i++) W[i] = (signed char)(rand() % 255 - 127);
    for (int i = 0; i < K; i++)     X[i] = (signed char)(rand() % 255 - 127);
    for (int i = 0; i < M * NB; i++) sW[i] = 0.001f + (rand() % 1000) / 1000000.0f;
    for (int i = 0; i < NB; i++)     sX[i] = 0.001f + (rand() % 1000) / 1000000.0f;

    for (int m = 0; m < M; m++) {
        float acc = 0.0f;
        for (int b = 0; b < NB; b++) {
            int dot = 0;
            for (int j = 0; j < 32; j++) dot += (int)W[(size_t)m * K + b * 32 + j] * (int)X[b * 32 + j];
            acc += (float)dot * sW[m * NB + b] * sX[b];
        }
        Cref[m] = acc;
    }

    CK(cuInit(0));
    CUdevice dev; CK(cuDeviceGet(&dev, 0));
    char name[256] = {0}; CK(cuDeviceGetName(name, sizeof(name), dev));
    int maj = 0, min = 0;
    CK(cuDeviceGetAttribute(&maj, CU_DEVICE_ATTRIBUTE_COMPUTE_CAPABILITY_MAJOR, dev));
    CK(cuDeviceGetAttribute(&min, CU_DEVICE_ATTRIBUTE_COMPUTE_CAPABILITY_MINOR, dev));
    printf("GPU     : %s (SM%d%d)\n", name, maj, min);
    printf("problem : M=%d K=%d  Q8_0 block-scale matmul (nb=%d)\n", M, K, NB);

    CUcontext ctx; CK(cuCtxCreate(&ctx, 0, 0, dev));
    CUmodule mod; CK(cuModuleLoad(&mod, argv[1]));
    CUfunction f;  CK(cuModuleGetFunction(&f, mod, "q8block"));

    CUdeviceptr dW = 0, dsW = 0, dX = 0, dsX = 0, dC = 0;
    CK(cuMemAlloc(&dW, (size_t)M * K));
    CK(cuMemAlloc(&dsW, (size_t)M * NB * sizeof(float)));
    CK(cuMemAlloc(&dX, K));
    CK(cuMemAlloc(&dsX, NB * sizeof(float)));
    CK(cuMemAlloc(&dC, M * sizeof(float)));
    CK(cuMemcpyHtoD(dW, W, (size_t)M * K));
    CK(cuMemcpyHtoD(dsW, sW, (size_t)M * NB * sizeof(float)));
    CK(cuMemcpyHtoD(dX, X, K));
    CK(cuMemcpyHtoD(dsX, sX, NB * sizeof(float)));

    unsigned mm = M, kk = K;
    void *params[] = { &dW, &dsW, &dX, &dsX, &dC, &mm, &kk };
    CK(cuLaunchKernel(f, 1, 1, 1, 256, 1, 1, 0, 0, params, 0));
    CK(cuCtxSynchronize());
    CK(cuMemcpyDtoH(C, dC, M * sizeof(float)));

    double max_rel = 0.0; int ok = 1;
    for (int i = 0; i < M; i++) {
        double denom = fabs((double)Cref[i]) + 1e-4;
        double rel = fabs((double)C[i] - (double)Cref[i]) / denom;
        if (rel > max_rel) max_rel = rel;
        if (rel > 1e-2) ok = 0;
    }
    printf("C[0..3] : %.4f %.4f %.4f %.4f\n", C[0], C[1], C[2], C[3]);
    printf("ref[0..3]: %.4f %.4f %.4f %.4f\n", Cref[0], Cref[1], Cref[2], Cref[3]);
    printf("check   : max_rel_err=%.3e -> %s (M=%d)\n", max_rel, ok ? "PASS" : "FAIL", M);
    return ok ? 0 : 1;
}
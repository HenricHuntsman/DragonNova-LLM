// matmul_q8_host.c — launch the SM120 Q8_0 matmul and verify vs a CPU reference.
#include <cuda.h>
#include <stdio.h>
#include <stdlib.h>
#include <math.h>

#define M 64
#define K 256
#define CK(x) do { CUresult _r = (x); if (_r != CUDA_SUCCESS) { \
    const char *_s = 0; cuGetErrorString(_r, &_s); \
    fprintf(stderr, "CUDA error %d at %s: %s\n", (int)_r, #x, _s ? _s : "?"); \
    return 1; } } while (0)

int main(int argc, char **argv) {
    if (argc < 2) { fprintf(stderr, "usage: %s <matmul_q8.cubin>\n", argv[0]); return 2; }

    signed char *W = malloc((size_t)M * K), *X = malloc(K);
    float *S = malloc(M * sizeof(float)), *Cref = malloc(M * sizeof(float)), *C = malloc(M * sizeof(float));
    srand(1234);
    for (int i = 0; i < M * K; i++) W[i] = (signed char)(rand() % 255 - 127);
    for (int i = 0; i < K; i++)     X[i] = (signed char)(rand() % 255 - 127);
    for (int m = 0; m < M; m++)     S[m] = 0.001f + (rand() % 1000) / 100000.0f;

    for (int m = 0; m < M; m++) {
        int acc = 0;
        for (int k = 0; k < K; k++) acc += (int)W[(size_t)m * K + k] * (int)X[k];
        Cref[m] = (float)acc * S[m];
    }

    CK(cuInit(0));
    CUdevice dev; CK(cuDeviceGet(&dev, 0));
    char name[256] = {0}; CK(cuDeviceGetName(name, sizeof(name), dev));
    int maj = 0, min = 0;
    CK(cuDeviceGetAttribute(&maj, CU_DEVICE_ATTRIBUTE_COMPUTE_CAPABILITY_MAJOR, dev));
    CK(cuDeviceGetAttribute(&min, CU_DEVICE_ATTRIBUTE_COMPUTE_CAPABILITY_MINOR, dev));
    printf("GPU     : %s (SM%d%d)\n", name, maj, min);
    printf("problem : M=%d K=%d  Q8_0 int8 matmul\n", M, K);

    CUcontext ctx; CK(cuCtxCreate(&ctx, 0, 0, dev));
    CUmodule mod; CK(cuModuleLoad(&mod, argv[1]));
    CUfunction f;  CK(cuModuleGetFunction(&f, mod, "q8mat"));

    CUdeviceptr dW = 0, dX = 0, dS = 0, dC = 0;
    CK(cuMemAlloc(&dW, (size_t)M * K));
    CK(cuMemAlloc(&dX, K));
    CK(cuMemAlloc(&dS, M * sizeof(float)));
    CK(cuMemAlloc(&dC, M * sizeof(float)));
    CK(cuMemcpyHtoD(dW, W, (size_t)M * K));
    CK(cuMemcpyHtoD(dX, X, K));
    CK(cuMemcpyHtoD(dS, S, M * sizeof(float)));

    unsigned mm = M, kk = K;
    void *params[] = { &dW, &dX, &dS, &dC, &mm, &kk };
    CK(cuLaunchKernel(f, 1, 1, 1, 256, 1, 1, 0, 0, params, 0));
    CK(cuCtxSynchronize());
    CK(cuMemcpyDtoH(C, dC, M * sizeof(float)));

    printf("C[0..7] : ");
    for (int i = 0; i < 8; i++) printf("%.2f ", C[i]);
    printf("\nref[0..7]: ");
    for (int i = 0; i < 8; i++) printf("%.2f ", Cref[i]);
    printf("\n");

    double max_rel = 0.0; int ok = 1, zeros = 0;
    for (int i = 0; i < M; i++) {
        if (C[i] == 0.0f) zeros++;
        double denom = fabs((double)Cref[i]) + 1e-6;
        double rel = fabs((double)C[i] - (double)Cref[i]) / denom;
        if (rel > max_rel) max_rel = rel;
        if (rel > 1e-3) ok = 0;
    }
    printf("check   : max_rel_err=%.3e zeros=%d/%d -> %s\n", max_rel, zeros, M, ok ? "PASS" : "FAIL");
    return ok ? 0 : 1;
}
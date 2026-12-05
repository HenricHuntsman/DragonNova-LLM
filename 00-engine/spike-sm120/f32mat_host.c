// f32mat_host.c — verify general f32 matmul on SM120 vs CPU.
#include <cuda.h>
#include <stdio.h>
#include <stdlib.h>
#include <math.h>

#define M 17
#define N 13
#define K 11

#define CK(x) do { CUresult _r = (x); if (_r != CUDA_SUCCESS) { \
    const char *_s = 0; cuGetErrorString(_r, &_s); \
    fprintf(stderr, "CUDA error %d at %s: %s\n", (int)_r, #x, _s ? _s : "?"); \
    return 1; } } while (0)

int main(int argc, char **argv) {
    if (argc < 2) { fprintf(stderr, "usage: %s <f32mat.cubin>\n", argv[0]); return 2; }
    srand(5);
    int AN = M * K, BN = K * N, CN = M * N;
    float *A = malloc(AN * sizeof(float)), *B = malloc(BN * sizeof(float));
    float *C = malloc(CN * sizeof(float)), *R = malloc(CN * sizeof(float));
    for (int i = 0; i < AN; i++) A[i] = (rand() % 2000 - 1000) / 100.0f;
    for (int i = 0; i < BN; i++) B[i] = (rand() % 2000 - 1000) / 100.0f;
    for (int m = 0; m < M; m++)
        for (int n = 0; n < N; n++) {
            float acc = 0.0f;
            for (int k = 0; k < K; k++) acc += A[m * K + k] * B[k * N + n];
            R[m * N + n] = acc;
        }

    CK(cuInit(0));
    CUdevice dev; CK(cuDeviceGet(&dev, 0));
    char name[256] = {0}; CK(cuDeviceGetName(name, sizeof(name), dev));
    int maj = 0, min = 0;
    CK(cuDeviceGetAttribute(&maj, CU_DEVICE_ATTRIBUTE_COMPUTE_CAPABILITY_MAJOR, dev));
    CK(cuDeviceGetAttribute(&min, CU_DEVICE_ATTRIBUTE_COMPUTE_CAPABILITY_MINOR, dev));
    printf("GPU     : %s (SM%d%d)  M=%d N=%d K=%d\n", name, maj, min, M, N, K);
    CUcontext ctx; CK(cuCtxCreate(&ctx, 0, 0, dev));
    CUmodule mod; CK(cuModuleLoad(&mod, argv[1]));
    CUfunction f; CK(cuModuleGetFunction(&f, mod, "f32mat"));

    CUdeviceptr dA = 0, dB = 0, dC = 0;
    CK(cuMemAlloc(&dA, AN * sizeof(float)));
    CK(cuMemAlloc(&dB, BN * sizeof(float)));
    CK(cuMemAlloc(&dC, CN * sizeof(float)));
    CK(cuMemcpyHtoD(dA, A, AN * sizeof(float)));
    CK(cuMemcpyHtoD(dB, B, BN * sizeof(float)));

    unsigned uM = M, uN = N, uK = K;
    void *p[] = { &dA, &dB, &dC, &uM, &uN, &uK };
    int threads = 256, blocks = (M * N + threads - 1) / threads;
    CK(cuLaunchKernel(f, blocks, 1, 1, threads, 1, 1, 0, 0, p, 0));
    CK(cuCtxSynchronize());
    CK(cuMemcpyDtoH(C, dC, CN * sizeof(float)));

    double mr = 0.0; int wi = 0;
    for (int i = 0; i < CN; i++) {
        double d = fabs((double)C[i] - R[i]) / (fabs((double)R[i]) + 1e-6);
        if (d > mr) { mr = d; wi = i; }
    }
    printf("worst i=%d gpu=%.6f ref=%.6f\n", wi, C[wi], R[wi]);
    printf("f32mat  : max_rel_err=%.3e -> %s\n", mr, mr < 1e-4 ? "PASS" : "FAIL");
    return mr < 1e-4 ? 0 : 1;
}
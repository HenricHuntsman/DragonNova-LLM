// gqa_host.c — verify grouped-query attention on SM120 vs CPU.
#include <cuda.h>
#include <stdio.h>
#include <stdlib.h>
#include <math.h>

#define H 4      // query heads
#define KV 2     // kv heads
#define D 8      // head dim
#define S 16     // seq len
#define GROUP (H / KV)

#define CK(x) do { CUresult _r = (x); if (_r != CUDA_SUCCESS) { \
    const char *_s = 0; cuGetErrorString(_r, &_s); \
    fprintf(stderr, "CUDA error %d at %s: %s\n", (int)_r, #x, _s ? _s : "?"); \
    return 1; } } while (0)

int main(int argc, char **argv) {
    if (argc < 2) { fprintf(stderr, "usage: %s <gqa.cubin>\n", argv[0]); return 2; }
    srand(7);
    int QN = H * D, KVN = S * KV * D;
    float *Q = malloc(QN * sizeof(float));
    float *K = malloc(KVN * sizeof(float));
    float *V = malloc(KVN * sizeof(float));
    float *Out = malloc(QN * sizeof(float));
    float *Ref = malloc(QN * sizeof(float));
    for (int i = 0; i < QN; i++)  Q[i] = (rand() % 2000 - 1000) / 100.0f;
    for (int i = 0; i < KVN; i++) K[i] = (rand() % 2000 - 1000) / 100.0f;
    for (int i = 0; i < KVN; i++) V[i] = (rand() % 2000 - 1000) / 100.0f;
    float scale = 1.0f / sqrtf((float)D);

    // CPU reference
    for (int h = 0; h < H; h++) {
        int kvh = h / GROUP;
        float sc[S];
        for (int j = 0; j < S; j++) {
            float dot = 0.0f;
            for (int d = 0; d < D; d++)
                dot += Q[h * D + d] * K[(j * KV + kvh) * D + d];
            sc[j] = dot * scale;
        }
        float mx = sc[0];
        for (int j = 1; j < S; j++) if (sc[j] > mx) mx = sc[j];
        float sum = 0.0f;
        for (int j = 0; j < S; j++) { sc[j] = expf(sc[j] - mx); sum += sc[j]; }
        for (int d = 0; d < D; d++) {
            float acc = 0.0f;
            for (int j = 0; j < S; j++)
                acc += (sc[j] / sum) * V[(j * KV + kvh) * D + d];
            Ref[h * D + d] = acc;
        }
    }

    CK(cuInit(0));
    CUdevice dev; CK(cuDeviceGet(&dev, 0));
    char name[256] = {0}; CK(cuDeviceGetName(name, sizeof(name), dev));
    int maj = 0, min = 0;
    CK(cuDeviceGetAttribute(&maj, CU_DEVICE_ATTRIBUTE_COMPUTE_CAPABILITY_MAJOR, dev));
    CK(cuDeviceGetAttribute(&min, CU_DEVICE_ATTRIBUTE_COMPUTE_CAPABILITY_MINOR, dev));
    printf("GPU     : %s (SM%d%d)  H=%d KV=%d D=%d S=%d\n", name, maj, min, H, KV, D, S);
    CUcontext ctx; CK(cuCtxCreate(&ctx, 0, 0, dev));
    CUmodule mod; CK(cuModuleLoad(&mod, argv[1]));
    CUfunction f; CK(cuModuleGetFunction(&f, mod, "gqa"));

    CUdeviceptr dQ = 0, dK = 0, dV = 0, dO = 0, dT = 0;
    CK(cuMemAlloc(&dQ, QN * sizeof(float)));
    CK(cuMemAlloc(&dK, KVN * sizeof(float)));
    CK(cuMemAlloc(&dV, KVN * sizeof(float)));
    CK(cuMemAlloc(&dO, QN * sizeof(float)));
    CK(cuMemAlloc(&dT, H * S * sizeof(float)));
    CK(cuMemcpyHtoD(dQ, Q, QN * sizeof(float)));
    CK(cuMemcpyHtoD(dK, K, KVN * sizeof(float)));
    CK(cuMemcpyHtoD(dV, V, KVN * sizeof(float)));

    unsigned uH = H, uKV = KV, uD = D, uS = S;
    void *p[] = { &dQ, &dK, &dV, &dO, &dT, &uH, &uKV, &uD, &uS, &scale };
    CK(cuLaunchKernel(f, 1, 1, 1, H, 1, 1, 0, 0, p, 0));
    CK(cuCtxSynchronize());
    CK(cuMemcpyDtoH(Out, dO, QN * sizeof(float)));

    double mr = 0.0; int wi = 0;
    for (int i = 0; i < QN; i++) {
        double d = fabs((double)Out[i] - Ref[i]) / (fabs((double)Ref[i]) + 1e-6);
        if (d > mr) { mr = d; wi = i; }
    }
    printf("worst i=%d gpu=%.6f ref=%.6f\n", wi, Out[wi], Ref[wi]);
    printf("gqa     : max_rel_err=%.3e -> %s\n", mr, mr < 1e-4 ? "PASS" : "FAIL");
    return mr < 1e-4 ? 0 : 1;
}
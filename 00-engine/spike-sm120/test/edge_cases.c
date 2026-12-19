// Numerical checks for smoke, q8mat and softmax.
#include "launch_limits.h"
#include <cuda.h>
#include <stdio.h>
#include <stdlib.h>
#include <math.h>
#include <string.h>

#define CK(x) do { CUresult _r = (x); if (_r != CUDA_SUCCESS) { \
    const char *_s = 0; cuGetErrorString(_r, &_s); \
    fprintf(stderr, "CUDA error %d at %s: %s\n", (int)_r, #x, _s ? _s : "?"); \
    return 0; } } while (0)

typedef struct {
    const char *name;
    int passed;
    int total;
} TestResult;

typedef struct {
    CUcontext ctx;
    CUmodule mod;
    int maj, min;
    char name[256];
    size_t vram;
} GPUEnv;

static GPUEnv env = {0};

int init_gpu() {
    CK(cuInit(0));
    CUdevice dev;
    CK(cuDeviceGet(&dev, 0));
    CK(cuDeviceGetName(env.name, sizeof(env.name), dev));
    CK(cuDeviceGetAttribute(&env.maj, CU_DEVICE_ATTRIBUTE_COMPUTE_CAPABILITY_MAJOR, dev));
    CK(cuDeviceGetAttribute(&env.min, CU_DEVICE_ATTRIBUTE_COMPUTE_CAPABILITY_MINOR, dev));
    CK(cuDeviceTotalMem(&env.vram, dev));
    if (env.maj != 12 || env.min != 0) {
        fprintf(stderr, "Expected an SM120 device\n");
        return 0;
    }
    CK(cuDevicePrimaryCtxRetain(&env.ctx, dev));
    CK(cuCtxSetCurrent(env.ctx));
    printf("GPU: %s (SM%d%d) VRAM=%zu MiB\n", env.name, env.maj, env.min, env.vram >> 20);
    return 1;
}

// All device buffers here are base pointers returned by cuMemAlloc.
static TestBuffer allocation(CUdeviceptr ptr) {
    CUdeviceptr base = 0;
    size_t bytes = 0;
    if (!ptr || cuMemGetAddressRange(&base, &bytes, ptr) != CUDA_SUCCESS || base != ptr)
        return (TestBuffer){0, 0};
    return (TestBuffer){ptr, bytes};
}

int test_smoke_one_thread(void) {
    CUmodule mod;
    CUfunction f;
    CUdeviceptr d;
    unsigned base = 1000, result = 0;
    CK(cuModuleLoad(&mod, "smoke.cubin"));
    CK(cuModuleGetFunction(&f, mod, "smoke"));
    CK(cuMemAlloc(&d, sizeof(result)));
    void *params[] = { &d, &base };
    CK(cuLaunchKernel(f, 1, 1, 1, 1, 1, 1, 0, 0, params, 0));
    CK(cuCtxSynchronize());
    CK(cuMemcpyDtoH(&result, d, sizeof(result)));
    CK(cuMemFree(d));
    CK(cuModuleUnload(mod));
    return result == base;
}

int test_matmul_m1_k1() {
    printf("\n--- Matmul Q8_0: M=1, K=1 (minimal) ---\n");
    CUmodule mod;
    CK(cuModuleLoad(&mod, "matmul_q8.cubin"));
    CUfunction f;
    CK(cuModuleGetFunction(&f, mod, "q8mat"));

    signed char W[1] = {10};
    signed char X[1] = {5};
    float S[1] = {0.1f};
    float C[1] = {0};
    float Cref[1] = {10 * 5 * 0.1f};

    CUdeviceptr dW, dX, dS, dC;
    CK(cuMemAlloc(&dW, 1));
    CK(cuMemAlloc(&dX, 1));
    CK(cuMemAlloc(&dS, sizeof(float)));
    CK(cuMemAlloc(&dC, sizeof(float)));
    CK(cuMemcpyHtoD(dW, W, 1));
    CK(cuMemcpyHtoD(dX, X, 1));
    CK(cuMemcpyHtoD(dS, S, sizeof(float)));

    unsigned mm = 1, kk = 1;
    if (!q8_valid(mm, kk, allocation(dW), allocation(dX), allocation(dS), allocation(dC))) {
        fprintf(stderr, "Invalid q8mat buffers or dimensions\n");
        return 0;
    }
    void *params[] = { &dW, &dX, &dS, &dC, &mm, &kk };
    CK(cuLaunchKernel(f, 1, 1, 1, 256, 1, 1, 0, 0, params, 0));
    CK(cuCtxSynchronize());
    CK(cuMemcpyDtoH(C, dC, sizeof(float)));

    int ok = (fabsf(C[0] - Cref[0]) < 1e-5f);
    printf("  M=1 K=1: C[0]=%.2f (ref=%.2f) -> %s\n", C[0], Cref[0], ok ? "PASS" : "FAIL");

    CK(cuMemFree(dW));
    CK(cuMemFree(dX));
    CK(cuMemFree(dS));
    CK(cuMemFree(dC));
    CK(cuModuleUnload(mod));
    return ok;
}

int test_softmax_one_element() {
    printf("\n--- Softmax: N=1 (single element) ---\n");
    CUmodule mod;
    CK(cuModuleLoad(&mod, "attn.cubin"));
    CUfunction f;
    CK(cuModuleGetFunction(&f, mod, "softmax"));

    float X[1] = {3.5f};
    float Y[1] = {0};
    float Yref[1] = {1.0f}; // softmax of single element is always 1.0

    CUdeviceptr dx, dy;
    CK(cuMemAlloc(&dx, sizeof(float)));
    CK(cuMemAlloc(&dy, sizeof(float)));
    CK(cuMemcpyHtoD(dx, X, sizeof(float)));

    unsigned nn = 1;
    if (!softmax_valid(nn, allocation(dx), allocation(dy))) {
        fprintf(stderr, "Invalid softmax buffers or dimensions\n");
        return 0;
    }
    void *p[] = { &dx, &dy, &nn };
    CK(cuLaunchKernel(f, 1, 1, 1, 1, 1, 1, 0, 0, p, 0));
    CK(cuCtxSynchronize());
    CK(cuMemcpyDtoH(Y, dy, sizeof(float)));

    int ok = (fabsf(Y[0] - Yref[0]) < 1e-5f);
    printf("  N=1 softmax: Y[0]=%.6f (ref=%.6f) -> %s\n", Y[0], Yref[0], ok ? "PASS" : "FAIL");

    CK(cuMemFree(dx));
    CK(cuMemFree(dy));
    CK(cuModuleUnload(mod));
    return ok;
}

// ============ EDGE CASE 2: Boundary batch sizes ============
int test_matmul_power_of_two_sizes() {
    printf("\n--- Matmul Q8_0: power-of-two M (1, 2, 32, 64, 128) ---\n");
    CUmodule mod;
    CK(cuModuleLoad(&mod, "matmul_q8.cubin"));
    CUfunction f;
    CK(cuModuleGetFunction(&f, mod, "q8mat"));

    int sizes[] = {1, 2, 32, 64, 128};
    int K = 256;
    int passed = 0;

    for (int idx = 0; idx < 5; idx++) {
        int M = sizes[idx];

        signed char *W = malloc((size_t)M * K);
        signed char *X = malloc(K);
        float *S = malloc(M * sizeof(float));
        float *Cref = malloc(M * sizeof(float));
        float *C = malloc(M * sizeof(float));

        srand(1234 + idx);
        for (int i = 0; i < M * K; i++) W[i] = (signed char)(rand() % 255 - 127);
        for (int i = 0; i < K; i++) X[i] = (signed char)(rand() % 255 - 127);
        for (int m = 0; m < M; m++) S[m] = 0.001f + (rand() % 1000) / 100000.0f;

        for (int m = 0; m < M; m++) {
            int acc = 0;
            for (int k = 0; k < K; k++) acc += (int)W[(size_t)m * K + k] * (int)X[k];
            Cref[m] = (float)acc * S[m];
        }

        CUdeviceptr dW, dX, dS, dC;
        CK(cuMemAlloc(&dW, (size_t)M * K));
        CK(cuMemAlloc(&dX, K));
        CK(cuMemAlloc(&dS, M * sizeof(float)));
        CK(cuMemAlloc(&dC, M * sizeof(float)));
        CK(cuMemcpyHtoD(dW, W, (size_t)M * K));
        CK(cuMemcpyHtoD(dX, X, K));
        CK(cuMemcpyHtoD(dS, S, M * sizeof(float)));

        unsigned mm = M, kk = K;
        if (!q8_valid(mm, kk, allocation(dW), allocation(dX), allocation(dS), allocation(dC))) {
            fprintf(stderr, "Invalid q8mat buffers or dimensions\n");
            return 0;
        }
        void *params[] = { &dW, &dX, &dS, &dC, &mm, &kk };
        CK(cuLaunchKernel(f, 1, 1, 1, 256, 1, 1, 0, 0, params, 0));
        CK(cuCtxSynchronize());
        CK(cuMemcpyDtoH(C, dC, M * sizeof(float)));

        double max_rel = 0.0;
        int ok = 1;
        for (int i = 0; i < M; i++) {
            double denom = fabs((double)Cref[i]) + 1e-6;
            double rel = fabs((double)C[i] - (double)Cref[i]) / denom;
            if (rel > max_rel) max_rel = rel;
            if (!isfinite(rel) || rel > 1e-3) ok = 0;
        }

        printf("  M=%3d: max_rel=%.3e -> %s\n", M, max_rel, ok ? "PASS" : "FAIL");
        if (ok) passed++;

        free(W); free(X); free(S); free(Cref); free(C);
        CK(cuMemFree(dW));
        CK(cuMemFree(dX));
        CK(cuMemFree(dS));
        CK(cuMemFree(dC));
    }

    CK(cuModuleUnload(mod));
    printf("  Result: %d/5 passed\n", passed);
    return passed == 5;
}

// ============ EDGE CASE 3: Large sequence lengths ============
int test_softmax_large_n() {
    printf("\n--- Softmax: large N (2048, 4096, 8192) ---\n");
    CUmodule mod;
    CK(cuModuleLoad(&mod, "attn.cubin"));
    CUfunction f;
    CK(cuModuleGetFunction(&f, mod, "softmax"));

    int sizes[] = {2048, 4096, 8192};
    int passed = 0;

    for (int idx = 0; idx < 3; idx++) {
        int N = sizes[idx];
        
        float *X = malloc(N * sizeof(float));
        float *Yref = malloc(N * sizeof(float));
        float *Y = malloc(N * sizeof(float));

        srand(42 + idx);
        for (int i = 0; i < N; i++) X[i] = (rand() % 4000 - 2000) / 100.0f;

        float mx = X[0];
        for (int i = 1; i < N; i++) if (X[i] > mx) mx = X[i];
        float sum = 0;
        for (int i = 0; i < N; i++) {
            Yref[i] = expf(X[i] - mx);
            sum += Yref[i];
        }
        for (int i = 0; i < N; i++) Yref[i] /= sum;

        CUdeviceptr dx, dy;
        CK(cuMemAlloc(&dx, N * sizeof(float)));
        CK(cuMemAlloc(&dy, N * sizeof(float)));
        CK(cuMemcpyHtoD(dx, X, N * sizeof(float)));

        unsigned nn = N;
        if (!softmax_valid(nn, allocation(dx), allocation(dy))) {
            fprintf(stderr, "Invalid softmax buffers or dimensions\n");
            return 0;
        }
        void *p[] = { &dx, &dy, &nn };
        CK(cuLaunchKernel(f, 1, 1, 1, 1, 1, 1, 0, 0, p, 0));
        CK(cuCtxSynchronize());
        CK(cuMemcpyDtoH(Y, dy, N * sizeof(float)));

        double max_rel = 0.0;
        int ok = 1;
        for (int i = 0; i < N; i++) {
            double denom = fabs((double)Yref[i]) + 1e-9;
            double rel = fabs((double)Y[i] - (double)Yref[i]) / denom;
            if (rel > max_rel) max_rel = rel;
            if (!isfinite(rel) || rel > 1e-4) ok = 0;
        }

        printf("  N=%5d: max_rel=%.3e -> %s\n", N, max_rel, ok ? "PASS" : "FAIL");
        if (ok) passed++;

        free(X); free(Yref); free(Y);
        CK(cuMemFree(dx));
        CK(cuMemFree(dy));
    }

    CK(cuModuleUnload(mod));
    printf("  Result: %d/3 passed\n", passed);
    return passed == 3;
}

// ============ EDGE CASE 4: Mixed signs ============
int test_matmul_mixed_signs() {
    printf("\n--- Matmul Q8_0: mixed sign values (all positive, all negative, mixed) ---\n");
    CUmodule mod;
    CK(cuModuleLoad(&mod, "matmul_q8.cubin"));
    CUfunction f;
    CK(cuModuleGetFunction(&f, mod, "q8mat"));

    int M = 64, K = 256;
    int passed = 0;

    // Test 1: All positive
    {
        signed char *W = malloc((size_t)M * K);
        signed char *X = malloc(K);
        float *S = malloc(M * sizeof(float));
        float *C = malloc(M * sizeof(float));
        float *Cref = malloc(M * sizeof(float));

        for (int i = 0; i < M * K; i++) W[i] = (signed char)(1 + rand() % 127);
        for (int i = 0; i < K; i++) X[i] = (signed char)(1 + rand() % 127);
        for (int m = 0; m < M; m++) S[m] = 0.001f + (rand() % 1000) / 100000.0f;

        for (int m = 0; m < M; m++) {
            int acc = 0;
            for (int k = 0; k < K; k++) acc += (int)W[(size_t)m * K + k] * (int)X[k];
            Cref[m] = (float)acc * S[m];
        }

        CUdeviceptr dW, dX, dS, dC;
        CK(cuMemAlloc(&dW, (size_t)M * K));
        CK(cuMemAlloc(&dX, K));
        CK(cuMemAlloc(&dS, M * sizeof(float)));
        CK(cuMemAlloc(&dC, M * sizeof(float)));
        CK(cuMemcpyHtoD(dW, W, (size_t)M * K));
        CK(cuMemcpyHtoD(dX, X, K));
        CK(cuMemcpyHtoD(dS, S, M * sizeof(float)));

        unsigned mm = M, kk = K;
        if (!q8_valid(mm, kk, allocation(dW), allocation(dX), allocation(dS), allocation(dC))) {
            fprintf(stderr, "Invalid q8mat buffers or dimensions\n");
            return 0;
        }
        void *params[] = { &dW, &dX, &dS, &dC, &mm, &kk };
        CK(cuLaunchKernel(f, 1, 1, 1, 256, 1, 1, 0, 0, params, 0));
        CK(cuCtxSynchronize());
        CK(cuMemcpyDtoH(C, dC, M * sizeof(float)));

        double max_rel = 0.0;
        int ok = 1;
        for (int i = 0; i < M; i++) {
            double denom = fabs((double)Cref[i]) + 1e-6;
            double rel = fabs((double)C[i] - (double)Cref[i]) / denom;
            if (rel > max_rel) max_rel = rel;
            if (!isfinite(rel) || rel > 1e-3) ok = 0;
        }
        printf("  All positive: max_rel=%.3e -> %s\n", max_rel, ok ? "PASS" : "FAIL");
        if (ok) passed++;

        free(W); free(X); free(S); free(C); free(Cref);
        CK(cuMemFree(dW));
        CK(cuMemFree(dX));
        CK(cuMemFree(dS));
        CK(cuMemFree(dC));
    }

    // Test 2: All negative
    {
        signed char *W = malloc((size_t)M * K);
        signed char *X = malloc(K);
        float *S = malloc(M * sizeof(float));
        float *C = malloc(M * sizeof(float));
        float *Cref = malloc(M * sizeof(float));

        for (int i = 0; i < M * K; i++) W[i] = (signed char)(-128 + rand() % 127);
        for (int i = 0; i < K; i++) X[i] = (signed char)(-128 + rand() % 127);
        for (int m = 0; m < M; m++) S[m] = 0.001f + (rand() % 1000) / 100000.0f;

        for (int m = 0; m < M; m++) {
            int acc = 0;
            for (int k = 0; k < K; k++) acc += (int)W[(size_t)m * K + k] * (int)X[k];
            Cref[m] = (float)acc * S[m];
        }

        CUdeviceptr dW, dX, dS, dC;
        CK(cuMemAlloc(&dW, (size_t)M * K));
        CK(cuMemAlloc(&dX, K));
        CK(cuMemAlloc(&dS, M * sizeof(float)));
        CK(cuMemAlloc(&dC, M * sizeof(float)));
        CK(cuMemcpyHtoD(dW, W, (size_t)M * K));
        CK(cuMemcpyHtoD(dX, X, K));
        CK(cuMemcpyHtoD(dS, S, M * sizeof(float)));

        unsigned mm = M, kk = K;
        if (!q8_valid(mm, kk, allocation(dW), allocation(dX), allocation(dS), allocation(dC))) {
            fprintf(stderr, "Invalid q8mat buffers or dimensions\n");
            return 0;
        }
        void *params[] = { &dW, &dX, &dS, &dC, &mm, &kk };
        CK(cuLaunchKernel(f, 1, 1, 1, 256, 1, 1, 0, 0, params, 0));
        CK(cuCtxSynchronize());
        CK(cuMemcpyDtoH(C, dC, M * sizeof(float)));

        double max_rel = 0.0;
        int ok = 1;
        for (int i = 0; i < M; i++) {
            double denom = fabs((double)Cref[i]) + 1e-6;
            double rel = fabs((double)C[i] - (double)Cref[i]) / denom;
            if (rel > max_rel) max_rel = rel;
            if (!isfinite(rel) || rel > 1e-3) ok = 0;
        }
        printf("  All negative: max_rel=%.3e -> %s\n", max_rel, ok ? "PASS" : "FAIL");
        if (ok) passed++;

        free(W); free(X); free(S); free(C); free(Cref);
        CK(cuMemFree(dW));
        CK(cuMemFree(dX));
        CK(cuMemFree(dS));
        CK(cuMemFree(dC));
    }

    // Test 3: Mixed signs
    {
        signed char *W = malloc((size_t)M * K);
        signed char *X = malloc(K);
        float *S = malloc(M * sizeof(float));
        float *C = malloc(M * sizeof(float));
        float *Cref = malloc(M * sizeof(float));

        for (int i = 0; i < M * K; i++) W[i] = (signed char)(rand() % 255 - 127);
        for (int i = 0; i < K; i++) X[i] = (signed char)(rand() % 255 - 127);
        for (int m = 0; m < M; m++) S[m] = 0.001f + (rand() % 1000) / 100000.0f;

        for (int m = 0; m < M; m++) {
            int acc = 0;
            for (int k = 0; k < K; k++) acc += (int)W[(size_t)m * K + k] * (int)X[k];
            Cref[m] = (float)acc * S[m];
        }

        CUdeviceptr dW, dX, dS, dC;
        CK(cuMemAlloc(&dW, (size_t)M * K));
        CK(cuMemAlloc(&dX, K));
        CK(cuMemAlloc(&dS, M * sizeof(float)));
        CK(cuMemAlloc(&dC, M * sizeof(float)));
        CK(cuMemcpyHtoD(dW, W, (size_t)M * K));
        CK(cuMemcpyHtoD(dX, X, K));
        CK(cuMemcpyHtoD(dS, S, M * sizeof(float)));

        unsigned mm = M, kk = K;
        if (!q8_valid(mm, kk, allocation(dW), allocation(dX), allocation(dS), allocation(dC))) {
            fprintf(stderr, "Invalid q8mat buffers or dimensions\n");
            return 0;
        }
        void *params[] = { &dW, &dX, &dS, &dC, &mm, &kk };
        CK(cuLaunchKernel(f, 1, 1, 1, 256, 1, 1, 0, 0, params, 0));
        CK(cuCtxSynchronize());
        CK(cuMemcpyDtoH(C, dC, M * sizeof(float)));

        double max_rel = 0.0;
        int ok = 1;
        for (int i = 0; i < M; i++) {
            double denom = fabs((double)Cref[i]) + 1e-6;
            double rel = fabs((double)C[i] - (double)Cref[i]) / denom;
            if (rel > max_rel) max_rel = rel;
            if (!isfinite(rel) || rel > 1e-3) ok = 0;
        }
        printf("  Mixed signs: max_rel=%.3e -> %s\n", max_rel, ok ? "PASS" : "FAIL");
        if (ok) passed++;

        free(W); free(X); free(S); free(C); free(Cref);
        CK(cuMemFree(dW));
        CK(cuMemFree(dX));
        CK(cuMemFree(dS));
        CK(cuMemFree(dC));
    }

    CK(cuModuleUnload(mod));
    printf("  Result: %d/3 passed\n", passed);
    return passed == 3;
}

// ============ Extreme values ============
int test_softmax_extreme_values() {
    printf("\n--- Softmax: extreme input values ---\n");
    CUmodule mod;
    CK(cuModuleLoad(&mod, "attn.cubin"));
    CUfunction f;
    CK(cuModuleGetFunction(&f, mod, "softmax"));

    int N = 128;
    float *X = malloc(N * sizeof(float));
    float *Yref = malloc(N * sizeof(float));
    float *Y = malloc(N * sizeof(float));

    // Test with very large values (should not overflow)
    for (int i = 0; i < N; i++) X[i] = 100.0f + (i % 10);

    float mx = X[0];
    for (int i = 1; i < N; i++) if (X[i] > mx) mx = X[i];
    float sum = 0;
    for (int i = 0; i < N; i++) {
        Yref[i] = expf(X[i] - mx);
        sum += Yref[i];
    }
    for (int i = 0; i < N; i++) Yref[i] /= sum;

    CUdeviceptr dx, dy;
    CK(cuMemAlloc(&dx, N * sizeof(float)));
    CK(cuMemAlloc(&dy, N * sizeof(float)));
    CK(cuMemcpyHtoD(dx, X, N * sizeof(float)));

    unsigned nn = N;
    if (!softmax_valid(nn, allocation(dx), allocation(dy))) {
        fprintf(stderr, "Invalid softmax buffers or dimensions\n");
        return 0;
    }
    void *p[] = { &dx, &dy, &nn };
    CK(cuLaunchKernel(f, 1, 1, 1, 1, 1, 1, 0, 0, p, 0));
    CK(cuCtxSynchronize());
    CK(cuMemcpyDtoH(Y, dy, N * sizeof(float)));

    double max_rel = 0.0;
    int ok = 1;
    for (int i = 0; i < N; i++) {
        double denom = fabs((double)Yref[i]) + 1e-9;
        double rel = fabs((double)Y[i] - (double)Yref[i]) / denom;
        if (rel > max_rel) max_rel = rel;
        if (!isfinite(rel) || rel > 1e-4) ok = 0;
    }

    printf("  Very large values: max_rel=%.3e -> %s\n", max_rel, ok ? "PASS" : "FAIL");

    free(X); free(Yref); free(Y);
    CK(cuMemFree(dx));
    CK(cuMemFree(dy));
    CK(cuModuleUnload(mod));
    return ok;
}

int main(void) {
    printf("=== SM120 GPU Edge Case Test Suite ===\n\n");

    if (!init_gpu()) return 1;

    int total_passed = 0;
    int total_tests = 0;

    // Run all edge case tests
    printf("\n========== EDGE CASE TESTS ==========\n");

    printf("\n[1] SMOKE Kernel");
    total_tests++;
    total_passed += test_smoke_one_thread();

    printf("\n[2] Matmul Q8_0: Minimal");
    total_tests++;
    total_passed += test_matmul_m1_k1();

    printf("\n[3] Softmax: Edge cases");
    total_tests++;
    total_passed += test_softmax_one_element();

    printf("\n[4] Matmul Q8_0: Power-of-two sizes");
    total_tests++;
    total_passed += test_matmul_power_of_two_sizes();

    printf("\n[5] Softmax: Large N");
    total_tests++;
    total_passed += test_softmax_large_n();

    printf("\n[6] Matmul Q8_0: Mixed signs");
    total_tests++;
    total_passed += test_matmul_mixed_signs();

    printf("\n[7] Softmax: Extreme values");
    total_tests++;
    total_passed += test_softmax_extreme_values();

    printf("\n\n========== EDGE CASE SUMMARY ==========\n");
    printf("Total Tests:  %d\n", total_tests);
    printf("Passed:       %d\n", total_passed);
    printf("Failed:       %d\n", total_tests - total_passed);
    printf("Pass Rate:    %.1f%%\n", 100.0 * total_passed / total_tests);

    if (total_passed == total_tests) {
        printf("\n✓ ALL EDGE CASE TESTS PASSED\n");
        return 0;
    } else {
        printf("\n✗ SOME EDGE CASE TESTS FAILED\n");
        return 1;
    }
}

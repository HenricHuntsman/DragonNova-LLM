// smoke_host.c — launch the SM120 smoke kernel via the stock NVIDIA driver API.
// No CUDA runtime, no libc beyond stdio. Links against libcuda.so.1.
#include <cuda.h>
#include <stdio.h>
#include <stdlib.h>

#define N 256
#define CK(x) do { CUresult _r = (x); if (_r != CUDA_SUCCESS) { \
    const char *_s = 0; cuGetErrorString(_r, &_s); \
    fprintf(stderr, "CUDA error %d at %s: %s\n", (int)_r, #x, _s ? _s : "?"); \
    return 1; } } while (0)

int main(int argc, char **argv) {
    if (argc < 2) { fprintf(stderr, "usage: %s <smoke.cubin>\n", argv[0]); return 2; }

    CK(cuInit(0));
    CUdevice dev; CK(cuDeviceGet(&dev, 0));
    char name[256] = {0}; CK(cuDeviceGetName(name, sizeof(name), dev));
    int major = 0, minor = 0;
    CK(cuDeviceGetAttribute(&major, CU_DEVICE_ATTRIBUTE_COMPUTE_CAPABILITY_MAJOR, dev));
    CK(cuDeviceGetAttribute(&minor, CU_DEVICE_ATTRIBUTE_COMPUTE_CAPABILITY_MINOR, dev));
    size_t vram = 0; CK(cuDeviceTotalMem(&vram, dev));
    printf("GPU      : %s\n", name);
    printf("Compute  : %d.%d (SM%d%d)\n", major, minor, major, minor);
    printf("VRAM     : %zu MiB\n", vram >> 20);

    CUcontext ctx; CK(cuCtxCreate(&ctx, 0, 0, dev));

    CUmodule mod; CK(cuModuleLoad(&mod, argv[1]));
    CUfunction f;  CK(cuModuleGetFunction(&f, mod, "smoke"));

    CUdeviceptr d = 0;
    CK(cuMemAlloc(&d, N * sizeof(unsigned)));

    unsigned base = 1000;
    void *params[] = { &d, &base };

    // 1 block of 256 threads covers all N elements.
    CK(cuLaunchKernel(f, 1, 1, 1, N, 1, 1, 0, 0, params, 0));
    CK(cuCtxSynchronize());

    unsigned out[N];
    CK(cuMemcpyDtoH(out, d, N * sizeof(unsigned)));

    int ok = 1;
    for (int i = 0; i < N; i++) {
        unsigned want = (unsigned)i * 3u + base;
        if (out[i] != want) {
            if (ok) fprintf(stderr, "first mismatch at %d: got %u want %u\n", i, out[i], want);
            ok = 0;
        }
    }
    printf("check    : out[tid] == tid*3 + %u  -> %s (%d/%d)\n",
           base, ok ? "PASS" : "FAIL", ok ? N : 0, N);
    printf("sample   : out[0]=%u out[1]=%u out[255]=%u\n", out[0], out[1], out[255]);
    return ok ? 0 : 1;
}
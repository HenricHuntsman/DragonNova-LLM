// layer_host.c — COMPLETE single Qwen3-style transformer layer on SM120 (f32),
// differential vs a CPU reference. Exercises every primitive:
//   rmsnorm -> f32mat(QKV) -> rope -> gqa -> f32mat(O) -> vadd
//           -> rmsnorm -> f32mat(gate/up) -> swiglu -> f32mat(down) -> vadd
#include <cuda.h>
#include <stdio.h>
#include <stdlib.h>
#include <math.h>
#include <string.h>

#define HID 16
#define QH  4
#define KVH 2
#define HD  4
#define QDIM (QH * HD)     // 16
#define KVDIM (KVH * HD)   // 8
#define FF  32
#define S   8              // cached seq length
#define HALF (HD / 2)      // 2

#define CK(x) do { CUresult _r = (x); if (_r != CUDA_SUCCESS) { \
    const char *_s = 0; cuGetErrorString(_r, &_s); \
    fprintf(stderr, "CUDA error %d at %s: %s\n", (int)_r, #x, _s ? _s : "?"); \
    return 1; } } while (0)

static float frand(void) { return (rand() % 2000 - 1000) / 100.0f; }

// ---- CPU helpers ----
static void cpu_rmsnorm(const float *x, const float *w, float *y, int n, float eps) {
    double s = 0; for (int i = 0; i < n; i++) s += (double)x[i] * x[i];
    float r = 1.0f / sqrtf((float)(s / n) + eps);
    for (int i = 0; i < n; i++) y[i] = x[i] * r * w[i];
}
static void cpu_matvec(const float *x, const float *W, float *y, int K, int N) {
    for (int n = 0; n < N; n++) { double a = 0; for (int k = 0; k < K; k++) a += (double)x[k] * W[k * N + n]; y[n] = (float)a; }
}
static void cpu_rope(float *x, const float *c, const float *s, int half) {
    for (int i = 0; i < half; i++) { float a = x[i], b = x[i + half]; x[i] = a * c[i] - b * s[i]; x[i + half] = a * s[i] + b * c[i]; }
}
static void cpu_gqa(const float *Q, const float *K, const float *V, float *Out, int H, int KV, int D, int Slen, float scale) {
    int group = H / KV;
    for (int h = 0; h < H; h++) {
        int kvh = h / group; float sc[S];
        for (int j = 0; j < Slen; j++) { float dot = 0; for (int d = 0; d < D; d++) dot += Q[h * D + d] * K[(j * KV + kvh) * D + d]; sc[j] = dot * scale; }
        float mx = sc[0]; for (int j = 1; j < Slen; j++) if (sc[j] > mx) mx = sc[j];
        float sum = 0; for (int j = 0; j < Slen; j++) { sc[j] = expf(sc[j] - mx); sum += sc[j]; }
        for (int d = 0; d < D; d++) { float acc = 0; for (int j = 0; j < Slen; j++) acc += (sc[j] / sum) * V[(j * KV + kvh) * D + d]; Out[h * D + d] = acc; }
    }
}
static void cpu_swiglu(const float *g, const float *u, float *y, int n) {
    for (int i = 0; i < n; i++) { float sig = 0.5f + 0.5f * tanhf(0.5f * g[i]); y[i] = g[i] * sig * u[i]; }
}

int main(int argc, char **argv) {
    if (argc < 2) { fprintf(stderr, "usage: %s <layer.cubin> [more.cubin...]\n", argv[0]); return 2; }
    srand(21);

    // ---- host weights & state ----
    float *x0 = malloc(HID * 4);
    float *Wq = malloc(HID * QDIM * 4), *Wk = malloc(HID * KVDIM * 4), *Wv = malloc(HID * KVDIM * 4);
    float *Wo = malloc(QDIM * HID * 4);
    float *Wgate = malloc(HID * FF * 4), *Wup = malloc(HID * FF * 4), *Wdown = malloc(FF * HID * 4);
    float *Wa = malloc(HID * 4), *Wm = malloc(HID * 4);
    float *Kc = malloc(S * KVDIM * 4), *Vc = malloc(S * KVDIM * 4);
    float *cosv = malloc(HALF * 4), *sinv = malloc(HALF * 4);
    for (int i = 0; i < HID; i++) x0[i] = frand();
    for (int i = 0; i < HID * QDIM; i++) Wq[i] = frand();
    for (int i = 0; i < HID * KVDIM; i++) { Wk[i] = frand(); Wv[i] = frand(); }
    for (int i = 0; i < QDIM * HID; i++) Wo[i] = frand();
    for (int i = 0; i < HID * FF; i++) { Wgate[i] = frand(); Wup[i] = frand(); }
    for (int i = 0; i < FF * HID; i++) Wdown[i] = frand();
    for (int i = 0; i < HID; i++) { Wa[i] = frand(); Wm[i] = frand(); }
    for (int i = 0; i < S * KVDIM; i++) { Kc[i] = frand(); Vc[i] = frand(); }
    for (int i = 0; i < HALF; i++) { cosv[i] = cosf(i * 0.3f); sinv[i] = sinf(i * 0.3f); }
    float eps = 1e-5f, scale = 1.0f / sqrtf((float)HD);

    // ---- CPU reference ----
    float *h = malloc(HID * 4), *q = malloc(QDIM * 4), *kn = malloc(KVDIM * 4), *vn = malloc(KVDIM * 4);
    float *attn = malloc(QDIM * 4), *o = malloc(HID * 4), *xr = malloc(HID * 4);
    float *h2 = malloc(HID * 4), *gate = malloc(FF * 4), *up = malloc(FF * 4), *act = malloc(FF * 4), *down = malloc(HID * 4);
    memcpy(xr, x0, HID * 4);
    cpu_rmsnorm(xr, Wa, h, HID, eps);
    cpu_matvec(h, Wq, q, HID, QDIM);
    cpu_matvec(h, Wk, kn, HID, KVDIM);
    cpu_matvec(h, Wv, vn, HID, KVDIM);
    for (int hh = 0; hh < QH; hh++) cpu_rope(q + hh * HD, cosv, sinv, HALF);
    for (int hh = 0; hh < KVH; hh++) cpu_rope(kn + hh * HD, cosv, sinv, HALF);
    cpu_gqa(q, Kc, Vc, attn, QH, KVH, HD, S, scale);
    cpu_matvec(attn, Wo, o, QDIM, HID);
    for (int i = 0; i < HID; i++) xr[i] += o[i];
    cpu_rmsnorm(xr, Wm, h2, HID, eps);
    cpu_matvec(h2, Wgate, gate, HID, FF);
    cpu_matvec(h2, Wup, up, HID, FF);
    cpu_swiglu(gate, up, act, FF);
    cpu_matvec(act, Wdown, down, FF, HID);
    for (int i = 0; i < HID; i++) xr[i] += down[i];

    // ---- GPU ----
    CK(cuInit(0));
    CUdevice dev; CK(cuDeviceGet(&dev, 0));
    char nm[256] = {0}; CK(cuDeviceGetName(nm, sizeof(nm), dev));
    int mj = 0, mn = 0;
    CK(cuDeviceGetAttribute(&mj, CU_DEVICE_ATTRIBUTE_COMPUTE_CAPABILITY_MAJOR, dev));
    CK(cuDeviceGetAttribute(&mn, CU_DEVICE_ATTRIBUTE_COMPUTE_CAPABILITY_MINOR, dev));
    printf("GPU     : %s (SM%d%d)  HID=%d QH=%d KVH=%d HD=%d FF=%d S=%d\n", nm, mj, mn, HID, QH, KVH, HD, FF, S);
    CUcontext ctx; CK(cuCtxCreate(&ctx, 0, 0, dev));

    CUmodule ml = 0, mf = 0, mm = 0, mg = 0, mv = 0;
    CK(cuModuleLoad(&ml, argv[1]));                 // layers (rmsnorm)
    CK(cuModuleLoad(&mf, argv[2]));                 // f32mat
    CK(cuModuleLoad(&mm, argv[3]));                 // mlp (rope, swiglu)
    CK(cuModuleLoad(&mg, argv[4]));                 // gqa
    CK(cuModuleLoad(&mv, argv[5]));                 // vadd
    CUfunction frms, fmat, frope, fswig, fgqa, fvadd;
    CK(cuModuleGetFunction(&frms, ml, "rmsnorm"));
    CK(cuModuleGetFunction(&fmat, mf, "f32mat"));
    CK(cuModuleGetFunction(&frope, mm, "rope"));
    CK(cuModuleGetFunction(&fswig, mm, "swiglu"));
    CK(cuModuleGetFunction(&fgqa, mg, "gqa"));
    CK(cuModuleGetFunction(&fvadd, mv, "vadd"));

    // device buffers
    CUdeviceptr dx, dWq, dWk, dWv, dWo, dWg, dWu, dWd, dWa, dWm, dKc, dVc, dC, dS;
    CUdeviceptr dh, dq, dkn, dvn, dattn, do_, dgate, dup, dact, ddown, dtmp;
    #define ALLOC(dst, bytes) CK(cuMemAlloc(&(dst), (bytes)))
    ALLOC(dx, HID*4); ALLOC(dWq, HID*QDIM*4); ALLOC(dWk, HID*KVDIM*4); ALLOC(dWv, HID*KVDIM*4);
    ALLOC(dWo, QDIM*HID*4); ALLOC(dWg, HID*FF*4); ALLOC(dWu, HID*FF*4); ALLOC(dWd, FF*HID*4);
    ALLOC(dWa, HID*4); ALLOC(dWm, HID*4); ALLOC(dKc, S*KVDIM*4); ALLOC(dVc, S*KVDIM*4);
    ALLOC(dC, HALF*4); ALLOC(dS, HALF*4);
    ALLOC(dh, HID*4); ALLOC(dq, QDIM*4); ALLOC(dkn, KVDIM*4); ALLOC(dvn, KVDIM*4);
    ALLOC(dattn, QDIM*4); ALLOC(do_, HID*4); ALLOC(dgate, FF*4); ALLOC(dup, FF*4);
    ALLOC(dact, FF*4); ALLOC(ddown, HID*4); ALLOC(dtmp, QH*S*4);
    #undef ALLOC
    #define H2D(dst, src, bytes) CK(cuMemcpyHtoD((dst), (src), (bytes)))
    H2D(dx, x0, HID*4); H2D(dWq, Wq, HID*QDIM*4); H2D(dWk, Wk, HID*KVDIM*4); H2D(dWv, Wv, HID*KVDIM*4);
    H2D(dWo, Wo, QDIM*HID*4); H2D(dWg, Wgate, HID*FF*4); H2D(dWu, Wup, HID*FF*4); H2D(dWd, Wdown, FF*HID*4);
    H2D(dWa, Wa, HID*4); H2D(dWm, Wm, HID*4); H2D(dKc, Kc, S*KVDIM*4); H2D(dVc, Vc, S*KVDIM*4);
    H2D(dC, cosv, HALF*4); H2D(dS, sinv, HALF*4);
    #undef H2D

    unsigned u;
    // 1. h = rmsnorm(x, Wa)
    u = HID; { void *p[] = { &dx, &dWa, &dh, &u, &eps }; CK(cuLaunchKernel(frms,1,1,1,HID,1,1,0,0,p,0)); }
    // 2. q = h@Wq ; 3. kn = h@Wk ; 4. vn = h@Wv   (M=1)
    u = HID; { unsigned n = QDIM; void *p[] = { &dh,&dWq,&dq,&u,&n,&u }; CK(cuLaunchKernel(fmat,1,1,1,256,1,1,0,0,p,0)); }
    { unsigned n = KVDIM; void *p[] = { &dh,&dWk,&dkn,&u,&n,&u }; CK(cuLaunchKernel(fmat,1,1,1,256,1,1,0,0,p,0)); }
    { unsigned n = KVDIM; void *p[] = { &dh,&dWv,&dvn,&u,&n,&u }; CK(cuLaunchKernel(fmat,1,1,1,256,1,1,0,0,p,0)); }
    // 5. rope per head
    u = HALF; for (int hh = 0; hh < QH; hh++) { CUdeviceptr s = dq + hh*HD*4; void *p[] = { &s,&dC,&dS,&u }; CK(cuLaunchKernel(frope,1,1,1,HALF,1,1,0,0,p,0)); }
    for (int hh = 0; hh < KVH; hh++) { CUdeviceptr s = dkn + hh*HD*4; void *p[] = { &s,&dC,&dS,&u }; CK(cuLaunchKernel(frope,1,1,1,HALF,1,1,0,0,p,0)); }
    // 6. attn = gqa(q, Kc, Vc)
    { unsigned H=QH,KV=KVH,D=HD,Sl=S; void *p[] = { &dq,&dKc,&dVc,&dattn,&dtmp,&H,&KV,&D,&Sl,&scale }; CK(cuLaunchKernel(fgqa,1,1,1,QH,1,1,0,0,p,0)); }
    // 7. o = attn@Wo
    { unsigned kk=QDIM,n=HID; void *p[] = { &dattn,&dWo,&do_,&kk,&n,&kk }; CK(cuLaunchKernel(fmat,1,1,1,256,1,1,0,0,p,0)); }
    // 8. x = x + o
    u = HID; { void *p[] = { &dx,&do_,&dx,&u }; CK(cuLaunchKernel(fvadd,(HID+255)/256,1,1,256,1,1,0,0,p,0)); }
    // 9. h2 = rmsnorm(x, Wm)
    u = HID; { void *p[] = { &dx,&dWm,&dh,&u,&eps }; CK(cuLaunchKernel(frms,1,1,1,HID,1,1,0,0,p,0)); }
    // 10. gate = h2@Wgate ; 11. up = h2@Wup
    { unsigned n = FF; void *p[] = { &dh,&dWg,&dgate,&u,&n,&u }; CK(cuLaunchKernel(fmat,1,1,1,256,1,1,0,0,p,0)); }
    { unsigned n = FF; void *p[] = { &dh,&dWu,&dup,&u,&n,&u }; CK(cuLaunchKernel(fmat,1,1,1,256,1,1,0,0,p,0)); }
    // 12. act = swiglu(gate, up)
    u = FF; { void *p[] = { &dgate,&dup,&dact,&u }; CK(cuLaunchKernel(fswig,(FF+255)/256,1,1,256,1,1,0,0,p,0)); }
    // 13. down = act@Wdown
    { unsigned kk=FF,n=HID; void *p[] = { &dact,&dWd,&ddown,&kk,&n,&kk }; CK(cuLaunchKernel(fmat,1,1,1,256,1,1,0,0,p,0)); }
    // 14. x = x + down
    u = HID; { void *p[] = { &dx,&ddown,&dx,&u }; CK(cuLaunchKernel(fvadd,(HID+255)/256,1,1,256,1,1,0,0,p,0)); }
    CK(cuCtxSynchronize());

    float *xg = malloc(HID * 4);
    CK(cuMemcpyDtoH(xg, dx, HID * 4));

    double mr = 0; int wi = 0;
    for (int i = 0; i < HID; i++) { double d = fabs((double)xg[i] - xr[i]) / (fabs((double)xr[i]) + 1e-6); if (d > mr) { mr = d; wi = i; } }
    printf("worst i=%d gpu=%.6f ref=%.6f\n", wi, xg[wi], xr[wi]);
    printf("LAYER   : max_rel_err=%.3e -> %s\n", mr, mr < 1e-3 ? "PASS" : "FAIL");
    return mr < 1e-3 ? 0 : 1;
}
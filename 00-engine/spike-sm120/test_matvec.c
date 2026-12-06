// test_matvec.c — verify matvec (row-major) vs f32mat (col-major) + timing.
#include <cuda.h>
#include <stdio.h>
#include <stdlib.h>
#include <math.h>
#define CK(x) do{ CUresult _r=(x); if(_r!=CUDA_SUCCESS){const char*s=0;cuGetErrorString(_r,&s);fprintf(stderr,"err %s: %s\n",#x,s?s:"?");return 1;} }while(0)
int main(int argc,char**argv){
    int N=argc>1?atoi(argv[1]):2048, K=argc>2?atoi(argv[2]):1024;
    float *A=malloc(K*4),*B=malloc((size_t)N*K*4),*Bt=malloc((size_t)N*K*4),*ref=malloc(N*4);
    srand(1234); for(int k=0;k<K;k++)A[k]=(rand()%2000-1000)/1000.0f;
    for(int i=0;i<N*K;i++)B[i]=(rand()%2000-1000)/1000.0f;
    for(int n=0;n<N;n++){ double a=0; for(int k=0;k<K;k++)a+=(double)A[k]*B[(size_t)n*K+k]; ref[n]=(float)a; }
    // transpose B -> Bt[K,N]
    for(int n=0;n<N;n++)for(int k=0;k<K;k++)Bt[(size_t)k*N+n]=B[(size_t)n*K+k];
    CK(cuInit(0)); CUdevice d; CK(cuDeviceGet(&d,0)); CUcontext ctx; CK(cuCtxCreate(&ctx,0,0,d));
    CUmodule m1,m2; CK(cuModuleLoad(&m1,"matvec.cubin")); CK(cuModuleLoad(&m2,"f32mat.cubin"));
    CUfunction mv,fm; CK(cuModuleGetFunction(&mv,m1,"matvec")); CK(cuModuleGetFunction(&fm,m2,"f32mat"));
    CUdeviceptr dA,dB,dBt,dC; CK(cuMemAlloc(&dA,K*4));CK(cuMemAlloc(&dB,(size_t)N*K*4));CK(cuMemAlloc(&dBt,(size_t)N*K*4));CK(cuMemAlloc(&dC,N*4));
    CK(cuMemcpyHtoD(dA,A,K*4));CK(cuMemcpyHtoD(dB,B,(size_t)N*K*4));CK(cuMemcpyHtoD(dBt,Bt,(size_t)N*K*4));
    float *out=malloc(N*4); unsigned uN=N,uK=K;
    // matvec
    { void*p[]={&dA,&dB,&dC,&uN,&uK}; CK(cuLaunchKernel(mv,(N+255)/256,1,1,256,1,1,0,0,p,0)); }
    CK(cuMemcpyDtoH(out,dC,N*4)); double e1=0; for(int n=0;n<N;n++){ double e=fabs(out[n]-ref[n]); if(e>e1)e1=e; }
    // f32mat (M=1)
    { unsigned M=1; void*p[]={&dA,&dBt,&dC,&M,&uN,&uK}; CK(cuLaunchKernel(fm,(N+255)/256,1,1,256,1,1,0,0,p,0)); }
    CK(cuMemcpyDtoH(out,dC,N*4)); double e2=0; for(int n=0;n<N;n++){ double e=fabs(out[n]-ref[n]); if(e>e2)e2=e; }
    printf("N=%d K=%d  matvec max_err=%.3e   f32mat max_err=%.3e\n",N,K,e1,e2);
    // timing (100 iters each)
    CUevent s,t; cuEventCreate(&s,0); cuEventCreate(&t,0); float ms;
    cuEventRecord(s,0); for(int i=0;i<100;i++){ void*p[]={&dA,&dB,&dC,&uN,&uK}; CK(cuLaunchKernel(mv,(N+255)/256,1,1,256,1,1,0,0,p,0)); } cuEventRecord(t,0); cuEventSynchronize(t); cuEventElapsedTime(&ms,s,t); float t1=ms/100;
    cuEventRecord(s,0); for(int i=0;i<100;i++){ unsigned M=1; void*p[]={&dA,&dBt,&dC,&M,&uN,&uK}; CK(cuLaunchKernel(fm,(N+255)/256,1,1,256,1,1,0,0,p,0)); } cuEventRecord(t,0); cuEventSynchronize(t); cuEventElapsedTime(&ms,s,t); float t2=ms/100;
    printf("matvec %.3f ms   f32mat %.3f ms   speedup %.2fx\n",t1,t2,t2/t1);
    return 0;
}
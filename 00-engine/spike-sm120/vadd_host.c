// vadd_host.c — verify elementwise add on SM120 vs CPU.
#include <cuda.h>
#include <stdio.h>
#include <stdlib.h>
#include <math.h>
#define N 1000
#define CK(x) do { CUresult _r=(x); if(_r!=CUDA_SUCCESS){const char*s=0;cuGetErrorString(_r,&s);fprintf(stderr,"err %d %s: %s\n",(int)_r,#x,s?s:"?");return 1;} }while(0)
int main(int c,char**v){
 if(c<2){fprintf(stderr,"usage: %s vadd.cubin\n",v[0]);return 2;}
 float*A=malloc(N*4),*B=malloc(N*4),*R=malloc(N*4),*O=malloc(N*4); srand(9);
 for(int i=0;i<N;i++){A[i]=(rand()%2000-1000)/100.0f;B[i]=(rand()%2000-1000)/100.0f;R[i]=A[i]+B[i];}
 CK(cuInit(0));CUdevice d;CK(cuDeviceGet(&d,0));char nm[256]={0};CK(cuDeviceGetName(nm,256,d));
 int mj=0,mn=0;CK(cuDeviceGetAttribute(&mj,CU_DEVICE_ATTRIBUTE_COMPUTE_CAPABILITY_MAJOR,d));CK(cuDeviceGetAttribute(&mn,CU_DEVICE_ATTRIBUTE_COMPUTE_CAPABILITY_MINOR,d));
 printf("GPU     : %s (SM%d%d) N=%d\n",nm,mj,mn,N);
 CUcontext ctx;CK(cuCtxCreate(&ctx,0,0,d));CUmodule m;CK(cuModuleLoad(&m,v[1]));CUfunction f;CK(cuModuleGetFunction(&f,m,"vadd"));
 CUdeviceptr da,db,doo;CK(cuMemAlloc(&da,N*4));CK(cuMemAlloc(&db,N*4));CK(cuMemAlloc(&doo,N*4));
 CK(cuMemcpyHtoD(da,A,N*4));CK(cuMemcpyHtoD(db,B,N*4));
 unsigned nn=N;void*p[]={&da,&db,&doo,&nn};CK(cuLaunchKernel(f,(N+255)/256,1,1,256,1,1,0,0,p,0));CK(cuCtxSynchronize());
 CK(cuMemcpyDtoH(O,doo,N*4));
 double mr=0;for(int i=0;i<N;i++){double dd=fabs((double)O[i]-R[i])/(fabs((double)R[i])+1e-6);if(dd>mr)mr=dd;}
 printf("vadd    : max_rel_err=%.3e -> %s\n",mr,mr<1e-4?"PASS":"FAIL");
 return mr<1e-4?0:1;
}
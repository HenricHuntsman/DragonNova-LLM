// attn_host.c — verify softmax on SM120 vs CPU.
#include <cuda.h>
#include <stdio.h>
#include <stdlib.h>
#include <math.h>
#define N 2048
#define CK(x) do { CUresult _r=(x); if(_r!=CUDA_SUCCESS){const char*s=0;cuGetErrorString(_r,&s);fprintf(stderr,"err %d %s: %s\n",(int)_r,#x,s?s:"?");return 1;} }while(0)
int main(int c,char**v){
 if(c<2){fprintf(stderr,"usage: %s attn.cubin\n",v[0]);return 2;}
 float*X=malloc(N*4),*Yref=malloc(N*4),*Y=malloc(N*4); srand(3);
 for(int i=0;i<N;i++)X[i]=(rand()%4000-2000)/100.0f;
 float mx=X[0]; for(int i=1;i<N;i++)if(X[i]>mx)mx=X[i];
 float sum=0; for(int i=0;i<N;i++){Yref[i]=expf(X[i]-mx);sum+=Yref[i];}
 for(int i=0;i<N;i++)Yref[i]/=sum;
 CK(cuInit(0));CUdevice d;CK(cuDeviceGet(&d,0));char nm[256]={0};CK(cuDeviceGetName(nm,256,d));
 int mj=0,mn=0;CK(cuDeviceGetAttribute(&mj,CU_DEVICE_ATTRIBUTE_COMPUTE_CAPABILITY_MAJOR,d));CK(cuDeviceGetAttribute(&mn,CU_DEVICE_ATTRIBUTE_COMPUTE_CAPABILITY_MINOR,d));
 printf("GPU     : %s (SM%d%d)\n",nm,mj,mn);
 CUcontext ctx;CK(cuCtxCreate(&ctx,0,0,d));CUmodule m;CK(cuModuleLoad(&m,v[1]));CUfunction f;CK(cuModuleGetFunction(&f,m,"softmax"));
 CUdeviceptr dx,dy;CK(cuMemAlloc(&dx,N*4));CK(cuMemAlloc(&dy,N*4));CK(cuMemcpyHtoD(dx,X,N*4));
 unsigned nn=N;void*p[]={&dx,&dy,&nn};CK(cuLaunchKernel(f,1,1,1,1,1,1,0,0,p,0));CK(cuCtxSynchronize());
 CK(cuMemcpyDtoH(Y,dy,N*4));
 double mr=0;int wi=0;for(int i=0;i<N;i++){double dd=fabs((double)Y[i]-Yref[i])/(fabs((double)Yref[i])+1e-9);if(dd>mr){mr=dd;wi=i;}}
 printf("sum(Y)=%.6f  worst i=%d Y=%.6f ref=%.6f\n",({double s=0;for(int i=0;i<N;i++)s+=Y[i];s;}),wi,Y[wi],Yref[wi]);
 printf("softmax : max_rel_err=%.3e -> %s\n",mr,mr<1e-4?"PASS":"FAIL");
 return mr<1e-4?0:1;
}
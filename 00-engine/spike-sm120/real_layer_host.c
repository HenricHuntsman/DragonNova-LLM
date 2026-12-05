// real_layer_host.c — load REAL Qwen3-0.6B .asmbin (v2 Q8_0), dequantize layer 0
// to f32, run a full real-dimension transformer layer on SM120, verify vs CPU.
// Dims from header: dim=1024, n_heads=16, n_kv=8, head_dim=128, hidden=3072.
#include <cuda.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <math.h>

#define CK(x) do { CUresult _r=(x); if(_r!=CUDA_SUCCESS){const char*s=0;cuGetErrorString(_r,&s);fprintf(stderr,"err %d %s: %s\n",(int)_r,#x,s?s:"?");return 1;} }while(0)

static float h2f(uint16_t h){
    uint32_t sign=(h>>15)&1, exp=(h>>10)&0x1f, mant=h&0x3ff, f;
    if(exp==0){ if(mant==0) f=sign<<31; else { int e=-1; uint32_t m=mant; do{e++;m<<=1;}while(!(m&0x400)); m&=0x3ff; f=(sign<<31)|((127-15-e)<<23)|(m<<13);} }
    else if(exp==0x1f) f=(sign<<31)|(0xff<<23)|(mant<<13);
    else f=(sign<<31)|((exp-15+127)<<23)|(mant<<13);
    float r; memcpy(&r,&f,4); return r;
}

static int DIM, HID, NL, NH, NKV, HD, QDIM, KVDIM, VOCAB, MAXSEQ;
static uint64_t OFF_LAYERS, LSTRIDE, OFF_EMB, OFF_FN;
static float EPS, THETA;

static void rd_f32(FILE*f,uint64_t off,float*buf,int n){ fseeko(f,off,SEEK_SET); fread(buf,4,n,f); }

// dequantize a Q8_0 matrix [M rows, K cols] at file offset off -> f32 [M*K]
static float* tr(float*w,int M,int K){ float*t=malloc((size_t)M*K*4); for(int i=0;i<M;i++)for(int j=0;j<K;j++)t[(size_t)j*M+i]=w[(size_t)i*K+j]; return t; }
static float* deq_q8(FILE*f,uint64_t off,int M,int K){
    int nb=K/32, stride=K+nb*2;
    float*out=malloc((size_t)M*K*4);
    int8_t*q=malloc(K); uint16_t*sc=malloc(nb*2);
    for(int r=0;r<M;r++){
        fseeko(f,off+(uint64_t)r*stride,SEEK_SET);
        fread(q,1,K,f); fread(sc,2,nb,f);
        float*srow=out+(size_t)r*K;
        for(int b=0;b<nb;b++){ float s=h2f(sc[b]); for(int j=0;j<32;j++) srow[b*32+j]=q[b*32+j]*s; }
    }
    free(q);free(sc);return out;
}

// ---- CPU layer reference (real dims) ----
static void c_rms(float*x,float*w,float*y,int n){ double s=0;for(int i=0;i<n;i++)s+=(double)x[i]*x[i]; float r=1.0f/sqrtf((float)(s/n)+EPS); for(int i=0;i<n;i++)y[i]=x[i]*r*w[i]; }
static void c_mv(float*x,float*W,float*y,int K,int N){ for(int n=0;n<N;n++){double a=0;for(int k=0;k<K;k++)a+=(double)x[k]*W[(size_t)k*N+n];y[n]=(float)a;} }
static void c_rope(float*x,float*c,float*s,int half){ for(int i=0;i<half;i++){float a=x[i],b=x[i+half];x[i]=a*c[i]-b*s[i];x[i+half]=a*s[i]+b*c[i];} }
static void c_gqa(float*Q,float*K,float*V,float*Out,int H,int KV,int D,int S,float sc){ int g=H/KV; float*scb=malloc(S*4);
    for(int h=0;h<H;h++){ int kvh=h/g; for(int j=0;j<S;j++){float d=0;for(int t=0;t<D;t++)d+=Q[h*D+t]*K[((size_t)j*KV+kvh)*D+t];scb[j]=d*sc;}
        float mx=scb[0];for(int j=1;j<S;j++)if(scb[j]>mx)mx=scb[j]; float sum=0;for(int j=0;j<S;j++){scb[j]=expf(scb[j]-mx);sum+=scb[j];}
        for(int t=0;t<D;t++){float a=0;for(int j=0;j<S;j++)a+=(scb[j]/sum)*V[((size_t)j*KV+kvh)*D+t];Out[h*D+t]=a;} }
    free(scb); }
static void c_sw(float*g,float*u,float*y,int n){ for(int i=0;i<n;i++){float sg=0.5f+0.5f*tanhf(0.5f*g[i]);y[i]=g[i]*sg*u[i];} }

int main(int argc,char**argv){
    if(argc<7){fprintf(stderr,"usage: %s model.asmbin layers.cubin f32mat.cubin mlp.cubin gqa.cubin vadd.cubin\n",argv[0]);return 2;}
    FILE*f=fopen(argv[1],"rb"); if(!f){perror("model");return 2;}
    unsigned char hdr[128]; fread(hdr,1,128,f);
    uint32_t ver,dim,hid,nl,nh,nkv,hd,vocab,mseq,flags; float eps,theta;
    uint64_t off_tok,off_emb,off_layers,lstride,off_fn,fsz,off_lm; uint32_t q4;
    memcpy(&ver,hdr+4,4);memcpy(&dim,hdr+8,4);memcpy(&hid,hdr+12,4);memcpy(&nl,hdr+16,4);
    memcpy(&nh,hdr+20,4);memcpy(&nkv,hdr+24,4);memcpy(&hd,hdr+28,4);memcpy(&vocab,hdr+32,4);
    memcpy(&mseq,hdr+36,4);memcpy(&eps,hdr+40,4);memcpy(&theta,hdr+44,4);memcpy(&flags,hdr+60,4);
    memcpy(&off_emb,hdr+72,8);memcpy(&off_layers,hdr+80,8);memcpy(&lstride,hdr+88,8);memcpy(&off_fn,hdr+96,8);
    DIM=dim;HID=hid;NL=nl;NH=nh;NKV=nkv;HD=hd;QDIM=nh*hd;KVDIM=nkv*hd;VOCAB=vocab;MAXSEQ=mseq;EPS=eps;THETA=theta;
    OFF_LAYERS=off_layers;LSTRIDE=lstride;OFF_EMB=off_emb;OFF_FN=off_fn;
    printf("model   : v%u dim=%d hid=%d layers=%d heads=%d kv=%d hd=%d qdim=%d kvdim=%d vocab=%d theta=%g\n",ver,DIM,HID,NL,NH,NKV,HD,QDIM,KVDIM,VOCAB,THETA);

    int S=8; uint64_t L=OFF_LAYERS; // layer 0
    // offsets within layer
    uint64_t o_in=L, o_qn=L+DIM*4, o_kn=o_qn+HD*4, o_pn=o_kn+HD*4;
    uint64_t o_q=o_pn+DIM*4;
    uint64_t o_k=o_q+(uint64_t)QDIM*(DIM+DIM/16);
    uint64_t o_v=o_k+(uint64_t)KVDIM*(DIM+DIM/16);
    uint64_t o_o=o_v+(uint64_t)KVDIM*(DIM+DIM/16);
    uint64_t o_g=o_o+(uint64_t)DIM*(QDIM+QDIM/16);
    uint64_t o_u=o_g+(uint64_t)HID*(DIM+DIM/16);
    uint64_t o_d=o_u+(uint64_t)HID*(DIM+DIM/16);

    float *Win=malloc(DIM*4),*Wqn=malloc(HD*4),*Wkn=malloc(HD*4),*Wpn=malloc(DIM*4);
    rd_f32(f,o_in,Win,DIM);rd_f32(f,o_qn,Wqn,HD);rd_f32(f,o_kn,Wkn,HD);rd_f32(f,o_pn,Wpn,DIM);
    float *Wq=tr(deq_q8(f,o_q,QDIM,DIM),QDIM,DIM), *Wk=tr(deq_q8(f,o_k,KVDIM,DIM),KVDIM,DIM), *Wv=tr(deq_q8(f,o_v,KVDIM,DIM),KVDIM,DIM);
    float *Wo=tr(deq_q8(f,o_o,DIM,QDIM),DIM,QDIM);
    float *Wg=tr(deq_q8(f,o_g,HID,DIM),HID,DIM), *Wu=tr(deq_q8(f,o_u,HID,DIM),HID,DIM), *Wd=tr(deq_q8(f,o_d,DIM,HID),DIM,HID);
    // input = embedding row 0 (real)
    float *x0=malloc(DIM*4); { float*emb=deq_q8(f,OFF_EMB,1,DIM); memcpy(x0,emb,DIM*4); free(emb); }
    fclose(f);

    // rope tables (theta, pos=S)
    int half=HD/2; float *cs=malloc(half*4),*sn=malloc(half*4);
    for(int i=0;i<half;i++){ float inv=1.0f/powf(THETA,2.0f*i/HD); float a=S*inv; cs[i]=cosf(a); sn[i]=sinf(a); }
    float scale=1.0f/sqrtf((float)HD);
    // K/V cache (random, as if previous tokens)
    srand(1); float *Kc=malloc((size_t)S*KVDIM*4),*Vc=malloc((size_t)S*KVDIM*4);
    for(size_t i=0;i<(size_t)S*KVDIM;i++){Kc[i]=(rand()%2000-1000)/100.0f;Vc[i]=(rand()%2000-1000)/100.0f;}

    // ---- CPU reference ----
    float *h=malloc(DIM*4),*q=malloc(QDIM*4),*kn=malloc(KVDIM*4),*vn=malloc(KVDIM*4);
    float *attn=malloc(QDIM*4),*o=malloc(DIM*4),*xr=malloc(DIM*4);
    float *h2=malloc(DIM*4),*g=malloc(HID*4),*u=malloc(HID*4),*act=malloc(HID*4),*dn=malloc(DIM*4);
    memcpy(xr,x0,DIM*4);
    c_rms(xr,Win,h,DIM);
    c_mv(h,Wq,q,DIM,QDIM); c_mv(h,Wk,kn,DIM,KVDIM); c_mv(h,Wv,vn,DIM,KVDIM);
    for(int hh=0;hh<NH;hh++) c_rms(q+hh*HD,Wqn,q+hh*HD,HD);   // qk-norm per head
    for(int hh=0;hh<NKV;hh++) c_rms(kn+hh*HD,Wkn,kn+hh*HD,HD);
    for(int hh=0;hh<NH;hh++) c_rope(q+hh*HD,cs,sn,half);
    for(int hh=0;hh<NKV;hh++) c_rope(kn+hh*HD,cs,sn,half);
    c_gqa(q,Kc,Vc,attn,NH,NKV,HD,S,scale);
    c_mv(attn,Wo,o,QDIM,DIM);
    for(int i=0;i<DIM;i++) xr[i]+=o[i];
    c_rms(xr,Wpn,h2,DIM);
    c_mv(h2,Wg,g,DIM,HID); c_mv(h2,Wu,u,DIM,HID);
    c_sw(g,u,act,HID);
    c_mv(act,Wd,dn,HID,DIM);
    for(int i=0;i<DIM;i++) xr[i]+=dn[i];

    // ---- GPU ----
    CK(cuInit(0)); CUdevice dev; CK(cuDeviceGet(&dev,0));
    char nm[256]={0}; CK(cuDeviceGetName(nm,256,dev));
    int mj=0,mn=0; CK(cuDeviceGetAttribute(&mj,CU_DEVICE_ATTRIBUTE_COMPUTE_CAPABILITY_MAJOR,dev)); CK(cuDeviceGetAttribute(&mn,CU_DEVICE_ATTRIBUTE_COMPUTE_CAPABILITY_MINOR,dev));
    printf("GPU     : %s (SM%d%d)\n",nm,mj,mn);
    CUcontext ctx; CK(cuCtxCreate(&ctx,0,0,dev));
    CUmodule ml,mf,mm,mg,mv; CK(cuModuleLoad(&ml,argv[2]));CK(cuModuleLoad(&mf,argv[3]));CK(cuModuleLoad(&mm,argv[4]));CK(cuModuleLoad(&mg,argv[5]));CK(cuModuleLoad(&mv,argv[6]));
    CUfunction frms,fmat,frope,fsw,fgqa,fadd;
    CK(cuModuleGetFunction(&frms,ml,"rmsnorm"));CK(cuModuleGetFunction(&fmat,mf,"f32mat"));CK(cuModuleGetFunction(&frope,mm,"rope"));CK(cuModuleGetFunction(&fsw,mm,"swiglu"));CK(cuModuleGetFunction(&fgqa,mg,"gqa"));CK(cuModuleGetFunction(&fadd,mv,"vadd"));
#define ALLOC(d,b) CK(cuMemAlloc(&(d),(b)))
#define H2D(d,s,b) CK(cuMemcpyHtoD((d),(s),(b)))
    CUdeviceptr dx,dWq,dWk,dWv,dWo,dWg,dWu,dWd,dWa,dWp,dWqn,dWkn,dKc,dVc,dC,dS,dh,dq,dkn,dvn,dattn,doo,dg,du,dact,ddn,dtmp;
    ALLOC(dx,DIM*4);ALLOC(dWq,QDIM*DIM*4);ALLOC(dWk,KVDIM*DIM*4);ALLOC(dWv,KVDIM*DIM*4);ALLOC(dWo,DIM*QDIM*4);
    ALLOC(dWg,HID*DIM*4);ALLOC(dWu,HID*DIM*4);ALLOC(dWd,DIM*HID*4);ALLOC(dWa,DIM*4);ALLOC(dWp,DIM*4);
    ALLOC(dWqn,HD*4);ALLOC(dWkn,HD*4);
    ALLOC(dKc,S*KVDIM*4);ALLOC(dVc,S*KVDIM*4);ALLOC(dC,half*4);ALLOC(dS,half*4);
    ALLOC(dh,DIM*4);ALLOC(dq,QDIM*4);ALLOC(dkn,KVDIM*4);ALLOC(dvn,KVDIM*4);ALLOC(dattn,QDIM*4);ALLOC(doo,DIM*4);
    ALLOC(dg,HID*4);ALLOC(du,HID*4);ALLOC(dact,HID*4);ALLOC(ddn,DIM*4);ALLOC(dtmp,NH*S*4);
    H2D(dx,x0,DIM*4);H2D(dWq,Wq,QDIM*DIM*4);H2D(dWk,Wk,KVDIM*DIM*4);H2D(dWv,Wv,KVDIM*DIM*4);H2D(dWo,Wo,DIM*QDIM*4);
    H2D(dWg,Wg,HID*DIM*4);H2D(dWu,Wu,HID*DIM*4);H2D(dWd,Wd,DIM*HID*4);H2D(dWa,Win,DIM*4);H2D(dWp,Wpn,DIM*4);
    H2D(dWqn,Wqn,HD*4);H2D(dWkn,Wkn,HD*4);
    H2D(dKc,Kc,S*KVDIM*4);H2D(dVc,Vc,S*KVDIM*4);H2D(dC,cs,half*4);H2D(dS,sn,half*4);
#undef ALLOC
#undef H2D
    unsigned uu;
    uu=DIM; { void*p[]={ &dx,&dWa,&dh,&uu,&EPS}; CK(cuLaunchKernel(frms,1,1,1,1,1,1,0,0,p,0)); }
    { unsigned K=DIM,N=QDIM; void*p[]={&dh,&dWq,&dq,&K,&N,&K}; CK(cuLaunchKernel(fmat,(QDIM+255)/256,1,1,256,1,1,0,0,p,0)); }
    { unsigned K=DIM,N=KVDIM; void*p[]={&dh,&dWk,&dkn,&K,&N,&K}; CK(cuLaunchKernel(fmat,(KVDIM+255)/256,1,1,256,1,1,0,0,p,0)); }
    { unsigned K=DIM,N=KVDIM; void*p[]={&dh,&dWv,&dvn,&K,&N,&K}; CK(cuLaunchKernel(fmat,(KVDIM+255)/256,1,1,256,1,1,0,0,p,0)); }
    // qk-norm per head
    { unsigned N=HD; float e=EPS; for(int hh=0;hh<NH;hh++){ CUdeviceptr s=dq+(size_t)hh*HD*4; void*p[]={&s,&dWqn,&s,&N,&e}; CK(cuLaunchKernel(frms,1,1,1,1,1,1,0,0,p,0)); } }
    { unsigned N=HD; float e=EPS; for(int hh=0;hh<NKV;hh++){ CUdeviceptr s=dkn+(size_t)hh*HD*4; void*p[]={&s,&dWkn,&s,&N,&e}; CK(cuLaunchKernel(frms,1,1,1,1,1,1,0,0,p,0)); } }
    uu=half; for(int hh=0;hh<NH;hh++){ CUdeviceptr s=dq+(size_t)hh*HD*4; void*p[]={&s,&dC,&dS,&uu}; CK(cuLaunchKernel(frope,1,1,1,half,1,1,0,0,p,0)); }
    for(int hh=0;hh<NKV;hh++){ CUdeviceptr s=dkn+(size_t)hh*HD*4; void*p[]={&s,&dC,&dS,&uu}; CK(cuLaunchKernel(frope,1,1,1,half,1,1,0,0,p,0)); }
    { unsigned H=NH,KV=NKV,D=HD,Sl=S; void*p[]={&dq,&dKc,&dVc,&dattn,&dtmp,&H,&KV,&D,&Sl,&scale}; CK(cuLaunchKernel(fgqa,1,1,1,NH,1,1,0,0,p,0)); }
    { unsigned K=QDIM,N=DIM; void*p[]={&dattn,&dWo,&doo,&K,&N,&K}; CK(cuLaunchKernel(fmat,(DIM+255)/256,1,1,256,1,1,0,0,p,0)); }
    uu=DIM; { void*p[]={&dx,&doo,&dx,&uu}; CK(cuLaunchKernel(fadd,(DIM+255)/256,1,1,256,1,1,0,0,p,0)); }
    uu=DIM; { void*p[]={&dx,&dWp,&dh,&uu,&EPS}; CK(cuLaunchKernel(frms,1,1,1,1,1,1,0,0,p,0)); }
    { unsigned K=DIM,N=HID; void*p[]={&dh,&dWg,&dg,&K,&N,&K}; CK(cuLaunchKernel(fmat,(HID+255)/256,1,1,256,1,1,0,0,p,0)); }
    { unsigned K=DIM,N=HID; void*p[]={&dh,&dWu,&du,&K,&N,&K}; CK(cuLaunchKernel(fmat,(HID+255)/256,1,1,256,1,1,0,0,p,0)); }
    uu=HID; { void*p[]={&dg,&du,&dact,&uu}; CK(cuLaunchKernel(fsw,(HID+255)/256,1,1,256,1,1,0,0,p,0)); }
    { unsigned K=HID,N=DIM; void*p[]={&dact,&dWd,&ddn,&K,&N,&K}; CK(cuLaunchKernel(fmat,(DIM+255)/256,1,1,256,1,1,0,0,p,0)); }
    uu=DIM; { void*p[]={&dx,&ddn,&dx,&uu}; CK(cuLaunchKernel(fadd,(DIM+255)/256,1,1,256,1,1,0,0,p,0)); }
    CK(cuCtxSynchronize());
    float *xg=malloc(DIM*4); CK(cuMemcpyDtoH(xg,dx,DIM*4));
    double mr=0,ma=0;int wi=0; for(int i=0;i<DIM;i++){double ae=fabs((double)xg[i]-xr[i]);double d=ae/(fabs((double)xr[i])+1e-6);if(ae>ma)ma=ae;if(d>mr){mr=d;wi=i;}}
    printf("worst i=%d gpu=%.6f ref=%.6f  max_abs=%.3e\n",wi,xg[wi],xr[wi],ma);
    int pass = (ma < 1e-4) || (mr < 1e-2);  // abs for near-zero; rel otherwise (float vs double accum)
    printf("REAL LAYER 0: max_rel_err=%.3e max_abs=%.3e -> %s\n",mr,ma,pass?"PASS":"FAIL");
    return pass?0:1;
}
// cpu_full_ref.c — CPU reference of the FULL 28-layer forward (same math as the
// GPU path), dumps final hidden to /tmp/kilo/cpu_hf_c.f32 for comparison.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <math.h>
static float h2f(uint16_t h){ uint32_t s=(h>>15)&1,e=(h>>10)&0x1f,m=h&0x3ff,f; if(e==0){if(m==0)f=s<<31;else{int x=-1;uint32_t t=m;do{x++;t<<=1;}while(!(t&0x400));t&=0x3ff;f=(s<<31)|((127-15-x)<<23)|(t<<13);}}else if(e==0x1f)f=(s<<31)|(0xff<<23)|(m<<13);else f=(s<<31)|((e-15+127)<<23)|(m<<13); float r;memcpy(&r,&f,4);return r;}
static int DIM,HID,NL,NH,NKV,HD,QDIM,KVDIM,VOCAB; static uint64_t OFF_LAYERS,LSTRIDE,OFF_EMB,OFF_FN; static float EPS,THETA;
static void rf(FILE*f,uint64_t o,float*b,int n){fseeko(f,o,SEEK_SET);if(fread(b,4,n,f)!=(size_t)n){fprintf(stderr,"rf\n");exit(2);}}
static float*tr(float*w,int M,int K){float*t=malloc((size_t)M*K*4);for(int i=0;i<M;i++)for(int j=0;j<K;j++)t[(size_t)j*M+i]=w[(size_t)i*K+j];return t;}
static float*deq(FILE*f,uint64_t o,int M,int K){int nb=K/32,st=K+nb*2;float*out=malloc((size_t)M*K*4);int8_t*q=malloc(K);uint16_t*sc=malloc(nb*2);for(int r=0;r<M;r++){fseeko(f,o+(uint64_t)r*st,SEEK_SET);if(fread(q,1,K,f)!=K||fread(sc,2,nb,f)!=nb)exit(2);float*s=out+(size_t)r*K;for(int b=0;b<nb;b++){float v=h2f(sc[b]);for(int j=0;j<32;j++)s[b*32+j]=q[b*32+j]*v;}}free(q);free(sc);return out;}
static void rms(float*x,float*w,float*y,int n){double s=0;for(int i=0;i<n;i++)s+=(double)x[i]*x[i];float r=1.0f/sqrtf((float)(s/n)+EPS);for(int i=0;i<n;i++)y[i]=x[i]*r*w[i];}
static void mv(float*x,float*W,float*y,int K,int N){for(int n=0;n<N;n++){double a=0;for(int k=0;k<K;k++)a+=(double)x[k]*W[(size_t)k*N+n];y[n]=(float)a;}}
static void sw(float*g,float*u,float*y,int n){for(int i=0;i<n;i++){float s=0.5f+0.5f*tanhf(0.5f*g[i]);y[i]=g[i]*s*u[i];}}
int main(int ac,char**av){
    int token=(ac>2)?atoi(av[2]):0;
    FILE*f=fopen(av[1],"rb");unsigned char hdr[128];if(fread(hdr,1,128,f)!=128)return 2;
    uint32_t dim,hid,nl,nh,nkv,hd,vocab;float eps,theta;uint64_t oe,ol,ls,ofn;
    memcpy(&dim,hdr+8,4);memcpy(&hid,hdr+12,4);memcpy(&nl,hdr+16,4);memcpy(&nh,hdr+20,4);memcpy(&nkv,hdr+24,4);memcpy(&hd,hdr+28,4);memcpy(&vocab,hdr+32,4);
    memcpy(&eps,hdr+40,4);memcpy(&theta,hdr+44,4);memcpy(&oe,hdr+72,8);memcpy(&ol,hdr+80,8);memcpy(&ls,hdr+88,8);memcpy(&ofn,hdr+96,8);
    DIM=dim;HID=hid;NL=nl;NH=nh;NKV=nkv;HD=hd;QDIM=nh*hd;KVDIM=nkv*hd;VOCAB=vocab;EPS=eps;THETA=theta;OFF_LAYERS=ol;LSTRIDE=ls;OFF_EMB=oe;OFF_FN=ofn;
    int half=HD/2; float cs[256],sn[256]; for(int i=0;i<half;i++){cs[i]=1.0f;sn[i]=0.0f;}
    float*x=malloc(DIM*4);{float*e=deq(f,OFF_EMB+(uint64_t)token*(DIM+DIM/16),1,DIM);memcpy(x,e,DIM*4);free(e);}
    float*h=malloc(DIM*4),*q=malloc(QDIM*4),*kn=malloc(KVDIM*4),*vn=malloc(KVDIM*4),*attn=malloc(QDIM*4),*o=malloc(DIM*4);
    float*h2=malloc(DIM*4),*g=malloc(HID*4),*u=malloc(HID*4),*act=malloc(HID*4),*dn=malloc(DIM*4);
    for(int l=0;l<NL;l++){
        uint64_t L=OFF_LAYERS+(uint64_t)l*LSTRIDE;
        uint64_t o_in=L,o_qn=L+DIM*4,o_kn=o_qn+HD*4,o_pn=o_kn+HD*4,o_q=o_pn+DIM*4;
        uint64_t o_k=o_q+(uint64_t)QDIM*(DIM+DIM/16),o_v=o_k+(uint64_t)KVDIM*(DIM+DIM/16),o_o=o_v+(uint64_t)KVDIM*(DIM+DIM/16);
        uint64_t o_g=o_o+(uint64_t)DIM*(QDIM+QDIM/16),o_u=o_g+(uint64_t)HID*(DIM+DIM/16),o_d=o_u+(uint64_t)HID*(DIM+DIM/16);
        float*Win=malloc(DIM*4);float*Wqn=malloc(HD*4);float*Wkn=malloc(HD*4);float*Wpn=malloc(DIM*4);
        rf(f,o_in,Win,DIM);rf(f,o_qn,Wqn,HD);rf(f,o_kn,Wkn,HD);rf(f,o_pn,Wpn,DIM);
        float*Wq=tr(deq(f,o_q,QDIM,DIM),QDIM,DIM);float*Wk=tr(deq(f,o_k,KVDIM,DIM),KVDIM,DIM);float*Wv=tr(deq(f,o_v,KVDIM,DIM),KVDIM,DIM);float*Wo=tr(deq(f,o_o,DIM,QDIM),DIM,QDIM);
        float*Wg=tr(deq(f,o_g,HID,DIM),HID,DIM);float*Wu=tr(deq(f,o_u,HID,DIM),HID,DIM);float*Wd=tr(deq(f,o_d,DIM,HID),DIM,HID);
        rms(x,Win,h,DIM); mv(h,Wq,q,DIM,QDIM); mv(h,Wk,kn,DIM,KVDIM); mv(h,Wv,vn,DIM,KVDIM);
        for(int hh=0;hh<NH;hh++) rms(q+hh*HD,Wqn,q+hh*HD,HD);
        for(int hh=0;hh<NKV;hh++) rms(kn+hh*HD,Wkn,kn+hh*HD,HD);
        // rope pos0 identity; gqa S=1 -> attn = vn (repeat kv head across group)
        int group=NH/NKV; for(int hh=0;hh<NH;hh++){int kvh=hh/group; memcpy(attn+hh*HD, vn+kvh*HD, HD*4);}
        mv(attn,Wo,o,QDIM,DIM); for(int i=0;i<DIM;i++) x[i]+=o[i];
        rms(x,Wpn,h2,DIM); mv(h2,Wg,g,DIM,HID); mv(h2,Wu,u,DIM,HID); sw(g,u,act,HID); mv(act,Wd,dn,HID,DIM); for(int i=0;i<DIM;i++) x[i]+=dn[i];
        free(Win);free(Wqn);free(Wkn);free(Wpn);free(Wq);free(Wk);free(Wv);free(Wo);free(Wg);free(Wu);free(Wd);
        if(l==0||l==NL-1){float mx=0;for(int i=0;i<DIM;i++)if(fabsf(x[i])>mx)mx=fabsf(x[i]);printf("cpu layer %d |x|max=%g\n",l,mx);}
    }
    float*Wfn=malloc(DIM*4);rf(f,OFF_FN,Wfn,DIM); float*hf=malloc(DIM*4); rms(x,Wfn,hf,DIM);
    FILE*g2=fopen("/tmp/kilo/cpu_hf_c.f32","wb");fwrite(hf,4,DIM,g2);fclose(g2);
    printf("wrote cpu_hf_c.f32\n"); return 0;
}
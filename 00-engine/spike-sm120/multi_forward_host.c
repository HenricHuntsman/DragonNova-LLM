// multi_forward_host.c — MULTI-TOKEN Qwen3-0.6B forward on SM120.
// Reuses the verified M=1 kernels (rmsnorm, f32mat, rope, swiglu, gqa, vadd)
// in a host loop over token positions with a PERSISTENT per-layer KV cache and
// per-position RoPE. Causal attention falls out of gqa(S=pos+1) over cache[0..pos].
// Prints the predicted next-token id after each position; the last must match
// the CPU engine (asm-llm --tokens ... -n 1).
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
static int DIM,HID,NL,NH,NKV,HD,QDIM,KVDIM,VOCAB;
static uint64_t OFF_LAYERS,LSTRIDE,OFF_EMB,OFF_FN;
static float EPS,THETA;
static void rd_f32(FILE*f,uint64_t off,float*b,int n){ fseeko(f,off,SEEK_SET); if(fread(b,4,n,f)!=(size_t)n){fprintf(stderr,"read fail\n");exit(2);} }
static float* tr(float*w,int M,int K){ float*t=malloc((size_t)M*K*4); for(int i=0;i<M;i++)for(int j=0;j<K;j++)t[(size_t)j*M+i]=w[(size_t)i*K+j]; return t; }
static float* deq_q8(FILE*f,uint64_t off,int M,int K){
    int nb=K/32, stride=K+nb*2; float*out=malloc((size_t)M*K*4);
    int8_t*q=malloc(K); uint16_t*sc=malloc(nb*2);
    for(int r=0;r<M;r++){ fseeko(f,off+(uint64_t)r*stride,SEEK_SET); if(fread(q,1,K,f)!=K||fread(sc,2,nb,f)!=nb){fprintf(stderr,"dq fail\n");exit(2);} float*s=out+(size_t)r*K; for(int b=0;b<nb;b++){float scf=h2f(sc[b]);for(int j=0;j<32;j++)s[b*32+j]=q[b*32+j]*scf;} }
    free(q);free(sc);return out;
}

int main(int argc,char**argv){
    if(argc<8){fprintf(stderr,"usage: %s model layers f32mat mlp gqa vadd tok1 [tok2 ...]\n",argv[0]);return 2;}
    int S=argc-7; int *tok=malloc(S*sizeof(int));
    for(int i=0;i<S;i++) tok[i]=atoi(argv[7+i]);
    FILE*f=fopen(argv[1],"rb"); if(!f){perror("model");return 2;}
    unsigned char hdr[128]; if(fread(hdr,1,128,f)!=128)return 2;
    uint32_t ver,dim,hid,nl,nh,nkv,hd,vocab,mseq,flags; float eps,theta;
    uint64_t off_emb,off_layers,lstride,off_fn; uint32_t q4;
    memcpy(&ver,hdr+4,4);memcpy(&dim,hdr+8,4);memcpy(&hid,hdr+12,4);memcpy(&nl,hdr+16,4);
    memcpy(&nh,hdr+20,4);memcpy(&nkv,hdr+24,4);memcpy(&hd,hdr+28,4);memcpy(&vocab,hdr+32,4);
    memcpy(&mseq,hdr+36,4);memcpy(&eps,hdr+40,4);memcpy(&theta,hdr+44,4);
    memcpy(&off_emb,hdr+72,8);memcpy(&off_layers,hdr+80,8);memcpy(&lstride,hdr+88,8);memcpy(&off_fn,hdr+96,8);
    DIM=dim;HID=hid;NL=nl;NH=nh;NKV=nkv;HD=hd;QDIM=nh*hd;KVDIM=nkv*hd;VOCAB=vocab;EPS=eps;THETA=theta;
    OFF_LAYERS=off_layers;LSTRIDE=lstride;OFF_EMB=off_emb;OFF_FN=off_fn;
    printf("model   : v%u dim=%d layers=%d heads=%d kv=%d hd=%d vocab=%d S=%d\n",ver,DIM,NL,NH,NKV,HD,VOCAB,S);
    printf("tokens  :"); for(int i=0;i<S;i++) printf(" %d",tok[i]); printf("\n");

    int half=HD/2; float scale=1.0f/sqrtf((float)HD);
    int maxseq=S; // prefill length == number of tokens

    CK(cuInit(0)); CUdevice dev; CK(cuDeviceGet(&dev,0));
    char nm[256]={0}; CK(cuDeviceGetName(nm,256,dev));
    int mj=0,mn=0; CK(cuDeviceGetAttribute(&mj,CU_DEVICE_ATTRIBUTE_COMPUTE_CAPABILITY_MAJOR,dev)); CK(cuDeviceGetAttribute(&mn,CU_DEVICE_ATTRIBUTE_COMPUTE_CAPABILITY_MINOR,dev));
    printf("GPU     : %s (SM%d%d)\n",nm,mj,mn);
    CUcontext ctx; CK(cuCtxCreate(&ctx,0,0,dev));
    CUmodule ml,mf,mm,mg,mv; CK(cuModuleLoad(&ml,argv[2]));CK(cuModuleLoad(&mf,argv[3]));CK(cuModuleLoad(&mm,argv[4]));CK(cuModuleLoad(&mg,argv[5]));CK(cuModuleLoad(&mv,argv[6]));
    CUfunction frms,fmat,frope,fsw,fgqa,fadd;
    CK(cuModuleGetFunction(&frms,ml,"rmsnorm"));CK(cuModuleGetFunction(&fmat,mf,"f32mat"));CK(cuModuleGetFunction(&frope,mm,"rope"));CK(cuModuleGetFunction(&fsw,mm,"swiglu"));CK(cuModuleGetFunction(&fgqa,mg,"gqa"));CK(cuModuleGetFunction(&fadd,mv,"vadd"));

    // per-position RoPE tables (device): dC_all[p*half], dS_all[p*half]
    CUdeviceptr dC_all,dS_all; CK(cuMemAlloc(&dC_all,(size_t)S*half*4)); CK(cuMemAlloc(&dS_all,(size_t)S*half*4));
    { float*cs=malloc(half*4),*sn=malloc(half*4);
      for(int p=0;p<S;p++){ for(int i=0;i<half;i++){ float inv=1.0f/powf(THETA,2.0f*i/HD); cs[i]=cosf((float)p*inv); sn[i]=sinf((float)p*inv);} 
        CK(cuMemcpyHtoD(dC_all+(size_t)p*half*4,cs,half*4)); CK(cuMemcpyHtoD(dS_all+(size_t)p*half*4,sn,half*4)); }
      free(cs);free(sn); }

    // hidden states for all positions: dh_all[p*DIM]
    CUdeviceptr dh_all; CK(cuMemAlloc(&dh_all,(size_t)S*DIM*4));
    { float*emb1=malloc((size_t)S*DIM*4);
      for(int p=0;p<S;p++){ float*tmp=deq_q8(f,OFF_EMB+(uint64_t)tok[p]*(DIM+DIM/16),1,DIM); memcpy(emb1+(size_t)p*DIM,tmp,DIM*4); free(tmp);} 
      CK(cuMemcpyHtoD(dh_all,emb1,(size_t)S*DIM*4)); free(emb1); }

    // persistent per-layer KV cache: dKc_all[l*maxseq*KVDIM + p*KVDIM]
    size_t kv_layer=(size_t)maxseq*KVDIM;
    CUdeviceptr dKc_all,dVc_all; CK(cuMemAlloc(&dKc_all,(size_t)NL*kv_layer*4)); CK(cuMemAlloc(&dVc_all,(size_t)NL*kv_layer*4));

    unsigned uu;
    for(int l=0;l<NL;l++){
        uint64_t L=OFF_LAYERS+(uint64_t)l*LSTRIDE;
        uint64_t o_in=L,o_qn=L+DIM*4,o_kn=o_qn+HD*4,o_pn=o_kn+HD*4,o_q=o_pn+DIM*4;
        uint64_t o_k=o_q+(uint64_t)QDIM*(DIM+DIM/16),o_v=o_k+(uint64_t)KVDIM*(DIM+DIM/16);
        uint64_t o_o=o_v+(uint64_t)KVDIM*(DIM+DIM/16),o_g=o_o+(uint64_t)DIM*(QDIM+QDIM/16);
        uint64_t o_u=o_g+(uint64_t)HID*(DIM+DIM/16),o_d=o_u+(uint64_t)HID*(DIM+DIM/16);
        float *Win=malloc(DIM*4),*Wqn=malloc(HD*4),*Wkn=malloc(HD*4),*Wpn=malloc(DIM*4);
        rd_f32(f,o_in,Win,DIM);rd_f32(f,o_qn,Wqn,HD);rd_f32(f,o_kn,Wkn,HD);rd_f32(f,o_pn,Wpn,DIM);
        float *Wq=tr(deq_q8(f,o_q,QDIM,DIM),QDIM,DIM),*Wk=tr(deq_q8(f,o_k,KVDIM,DIM),KVDIM,DIM),*Wv=tr(deq_q8(f,o_v,KVDIM,DIM),KVDIM,DIM),*Wo=tr(deq_q8(f,o_o,DIM,QDIM),DIM,QDIM);
        float *Wg=tr(deq_q8(f,o_g,HID,DIM),HID,DIM),*Wu=tr(deq_q8(f,o_u,HID,DIM),HID,DIM),*Wd=tr(deq_q8(f,o_d,DIM,HID),DIM,HID);
        CUdeviceptr dWq,dWk,dWv,dWo,dWg,dWu,dWd,dWa,dWp,dWqn,dWkn,dq,dkn,dvn,dattn,doo,dg,du,dact,ddn,dtmp,dh;
#define AL(d,b) CK(cuMemAlloc(&(d),(b)))
#define CP(d,s,b) CK(cuMemcpyHtoD((d),(s),(b)))
        AL(dWq,QDIM*DIM*4);AL(dWk,KVDIM*DIM*4);AL(dWv,KVDIM*DIM*4);AL(dWo,DIM*QDIM*4);AL(dWg,HID*DIM*4);AL(dWu,HID*DIM*4);AL(dWd,DIM*HID*4);
        AL(dWa,DIM*4);AL(dWp,DIM*4);AL(dWqn,HD*4);AL(dWkn,HD*4);
        AL(dh,DIM*4);AL(dq,QDIM*4);AL(dkn,KVDIM*4);AL(dvn,KVDIM*4);AL(dattn,QDIM*4);AL(doo,DIM*4);AL(dg,HID*4);AL(du,HID*4);AL(dact,HID*4);AL(ddn,DIM*4);AL(dtmp,NH*S*4);
        CP(dWq,Wq,QDIM*DIM*4);CP(dWk,Wk,KVDIM*DIM*4);CP(dWv,Wv,KVDIM*DIM*4);CP(dWo,Wo,DIM*QDIM*4);CP(dWg,Wg,HID*DIM*4);CP(dWu,Wu,HID*DIM*4);CP(dWd,Wd,DIM*HID*4);
        CP(dWa,Win,DIM*4);CP(dWp,Wpn,DIM*4);CP(dWqn,Wqn,HD*4);CP(dWkn,Wkn,HD*4);
#undef AL
#undef CP
        CUdeviceptr dKc=dKc_all+(size_t)l*kv_layer*4, dVc=dVc_all+(size_t)l*kv_layer*4;

        for(int p=0;p<S;p++){
            CUdeviceptr dx=dh_all+(size_t)p*DIM*4;
            CUdeviceptr dC=dC_all+(size_t)p*half*4, dS=dS_all+(size_t)p*half*4;
            uu=DIM; { void*pp[]={&dx,&dWa,&dh,&uu,&EPS}; CK(cuLaunchKernel(frms,1,1,1,1,1,1,0,0,pp,0)); }
            { unsigned K=DIM,N=QDIM; void*pp[]={&dh,&dWq,&dq,&K,&N,&K}; CK(cuLaunchKernel(fmat,(QDIM+255)/256,1,1,256,1,1,0,0,pp,0)); }
            { unsigned K=DIM,N=KVDIM; void*pp[]={&dh,&dWk,&dkn,&K,&N,&K}; CK(cuLaunchKernel(fmat,(KVDIM+255)/256,1,1,256,1,1,0,0,pp,0)); }
            { unsigned K=DIM,N=KVDIM; void*pp[]={&dh,&dWv,&dvn,&K,&N,&K}; CK(cuLaunchKernel(fmat,(KVDIM+255)/256,1,1,256,1,1,0,0,pp,0)); }
            { unsigned N=HD; float e=EPS; for(int hh=0;hh<NH;hh++){ CUdeviceptr s=dq+(size_t)hh*HD*4; void*pp[]={&s,&dWqn,&s,&N,&e}; CK(cuLaunchKernel(frms,1,1,1,1,1,1,0,0,pp,0)); } }
            { unsigned N=HD; float e=EPS; for(int hh=0;hh<NKV;hh++){ CUdeviceptr s=dkn+(size_t)hh*HD*4; void*pp[]={&s,&dWkn,&s,&N,&e}; CK(cuLaunchKernel(frms,1,1,1,1,1,1,0,0,pp,0)); } }
            uu=half; for(int hh=0;hh<NH;hh++){ CUdeviceptr s=dq+(size_t)hh*HD*4; void*pp[]={&s,&dC,&dS,&uu}; CK(cuLaunchKernel(frope,1,1,1,half,1,1,0,0,pp,0)); }
            for(int hh=0;hh<NKV;hh++){ CUdeviceptr s=dkn+(size_t)hh*HD*4; void*pp[]={&s,&dC,&dS,&uu}; CK(cuLaunchKernel(frope,1,1,1,half,1,1,0,0,pp,0)); }
            // store k,v at cache slot p
            CK(cuMemcpy(dKc+(size_t)p*KVDIM*4,dkn,KVDIM*4)); CK(cuMemcpy(dVc+(size_t)p*KVDIM*4,dvn,KVDIM*4));
            // causal attention: query at pos p over keys 0..p  => S=p+1
            { unsigned H=NH,KV=NKV,D=HD,Sl=p+1; void*pp[]={&dq,&dKc,&dVc,&dattn,&dtmp,&H,&KV,&D,&Sl,&scale}; CK(cuLaunchKernel(fgqa,1,1,1,NH,1,1,0,0,pp,0)); }
            { unsigned K=QDIM,N=DIM; void*pp[]={&dattn,&dWo,&doo,&K,&N,&K}; CK(cuLaunchKernel(fmat,(DIM+255)/256,1,1,256,1,1,0,0,pp,0)); }
            uu=DIM; { void*pp[]={&dx,&doo,&dx,&uu}; CK(cuLaunchKernel(fadd,(DIM+255)/256,1,1,256,1,1,0,0,pp,0)); }
            uu=DIM; { void*pp[]={&dx,&dWp,&dh,&uu,&EPS}; CK(cuLaunchKernel(frms,1,1,1,1,1,1,0,0,pp,0)); }
            { unsigned K=DIM,N=HID; void*pp[]={&dh,&dWg,&dg,&K,&N,&K}; CK(cuLaunchKernel(fmat,(HID+255)/256,1,1,256,1,1,0,0,pp,0)); }
            { unsigned K=DIM,N=HID; void*pp[]={&dh,&dWu,&du,&K,&N,&K}; CK(cuLaunchKernel(fmat,(HID+255)/256,1,1,256,1,1,0,0,pp,0)); }
            uu=HID; { void*pp[]={&dg,&du,&dact,&uu}; CK(cuLaunchKernel(fsw,(HID+255)/256,1,1,256,1,1,0,0,pp,0)); }
            { unsigned K=HID,N=DIM; void*pp[]={&dact,&dWd,&ddn,&K,&N,&K}; CK(cuLaunchKernel(fmat,(DIM+255)/256,1,1,256,1,1,0,0,pp,0)); }
            uu=DIM; { void*pp[]={&dx,&ddn,&dx,&uu}; CK(cuLaunchKernel(fadd,(DIM+255)/256,1,1,256,1,1,0,0,pp,0)); }
        }
        CK(cuCtxSynchronize());
        if(l==0||l==NL-1) printf("  layer %2d done\n",l);
        free(Win);free(Wqn);free(Wkn);free(Wpn);free(Wq);free(Wk);free(Wv);free(Wo);free(Wg);free(Wu);free(Wd);
#define FR(d) CK(cuMemFree(d))
        FR(dWq);FR(dWk);FR(dWv);FR(dWo);FR(dWg);FR(dWu);FR(dWd);FR(dWa);FR(dWp);FR(dWqn);FR(dWkn);FR(dh);FR(dq);FR(dkn);FR(dvn);FR(dattn);FR(doo);FR(dg);FR(du);FR(dact);FR(ddn);FR(dtmp);
#undef FR
    }
    // final norm + LM head + argmax after EACH position (generation feel)
    float *Wfn=malloc(DIM*4); rd_f32(f,OFF_FN,Wfn,DIM);
    CUdeviceptr dWfn,dh; CK(cuMemAlloc(&dWfn,DIM*4));CK(cuMemAlloc(&dh,DIM*4));CK(cuMemcpyHtoD(dWfn,Wfn,DIM*4));
    // load tied embedding once (host) for argmax
    float *emb=malloc((size_t)VOCAB*DIM*4);
    { int nb=DIM/32,stride=DIM+nb*2; int8_t*q=malloc(DIM);uint16_t*sc=malloc(nb*2);
      for(int v=0;v<VOCAB;v++){ fseeko(f,OFF_EMB+(uint64_t)v*stride,SEEK_SET); if(fread(q,1,DIM,f)!=DIM||fread(sc,2,nb,f)!=nb){fprintf(stderr,"emb fail\n");exit(2);} float*s=emb+(size_t)v*DIM; for(int b=0;b<nb;b++){float scf=h2f(sc[b]);for(int j=0;j<32;j++)s[b*32+j]=q[b*32+j]*scf;} }
      free(q);free(sc); }
    fclose(f);
    int lastbest=0;
    for(int p=0;p<S;p++){
        CUdeviceptr dx=dh_all+(size_t)p*DIM*4;
        uu=DIM; { void*pp[]={&dx,&dWfn,&dh,&uu,&EPS}; CK(cuLaunchKernel(frms,1,1,1,1,1,1,0,0,pp,0)); }
        CK(cuCtxSynchronize());
        float *hf=malloc(DIM*4); CK(cuMemcpyDtoH(hf,dh,DIM*4));
        int best=0; double bv=-1e30;
        for(int v=0;v<VOCAB;v++){ float*s=emb+(size_t)v*DIM; double a=0; for(int k=0;k<DIM;k++) a+=(double)hf[k]*s[k]; if(a>bv){bv=a;best=v;} }
        printf("pos %d (tok %d) -> PREDICTED %d (logit %.4f)\n",p,tok[p],best,bv);
        free(hf); lastbest=best;
    }
    printf("FINAL PREDICTED TOKEN: %d\n",lastbest);
    return 0;
}
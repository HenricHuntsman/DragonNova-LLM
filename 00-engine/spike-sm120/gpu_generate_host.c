// gpu_generate_host.c — AUTOREGRESSIVE greedy text generation on SM120.
// All 28 layers' weights stay RESIDENT on the GPU; for each new position we run
// every layer (KV cache slot = pos, per-pos RoPE, causal gqa S=pos+1), take the
// argmax over the tied-embedding LM head, and feed that token back as the next
// input. Prints the generated token ids; they match `asm-llm` greedy for the same
// prompt (use the engine to detokenize for display).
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
    if(argc<9){fprintf(stderr,"usage: %s model layers f32mat mlp gqa vadd GEN tok1 [tok2 ...]\n",argv[0]);return 2;}
    int GEN=atoi(argv[7]);
    float TEMP=atof(getenv("TEMP")?getenv("TEMP"):"0");   // 0 = greedy
    float TOPK=(float)atof(getenv("TOPK")?getenv("TOPK"):"0"); // 0 = off
    unsigned long long rng=0x9e3779b97f4a7c15ULL;
    int S=argc-8; int *prompt=malloc(S*sizeof(int));
    for(int i=0;i<S;i++) prompt[i]=atoi(argv[8+i]);
    int maxseq=S+GEN;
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
    printf("model   : v%u dim=%d layers=%d heads=%d kv=%d hd=%d vocab=%d\n",ver,DIM,NL,NH,NKV,HD,VOCAB);
    printf("prompt  :"); for(int i=0;i<S;i++) printf(" %d",prompt[i]); printf("  (gen %d tokens)\n",GEN);

    int half=HD/2; float scale=1.0f/sqrtf((float)HD);
    CK(cuInit(0)); CUdevice dev; CK(cuDeviceGet(&dev,0));
    char nm[256]={0}; CK(cuDeviceGetName(nm,256,dev));
    int mj=0,mn=0; CK(cuDeviceGetAttribute(&mj,CU_DEVICE_ATTRIBUTE_COMPUTE_CAPABILITY_MAJOR,dev)); CK(cuDeviceGetAttribute(&mn,CU_DEVICE_ATTRIBUTE_COMPUTE_CAPABILITY_MINOR,dev));
    printf("GPU     : %s (SM%d%d)\n",nm,mj,mn);
    CUcontext ctx; CK(cuCtxCreate(&ctx,0,0,dev));
    CUmodule ml,mf,mm,mg,mv; CK(cuModuleLoad(&ml,argv[2]));CK(cuModuleLoad(&mf,argv[3]));CK(cuModuleLoad(&mm,argv[4]));CK(cuModuleLoad(&mg,argv[5]));CK(cuModuleLoad(&mv,argv[6]));
    CUfunction frms,fmat,frope,fsw,fgqa,fadd;
    CK(cuModuleGetFunction(&frms,ml,"rmsnorm"));CK(cuModuleGetFunction(&fmat,mf,"f32mat"));CK(cuModuleGetFunction(&frope,mm,"rope"));CK(cuModuleGetFunction(&fsw,mm,"swiglu"));CK(cuModuleGetFunction(&fgqa,mg,"gqa"));CK(cuModuleGetFunction(&fadd,mv,"vadd"));

    // ---- resident weights for all layers ----
    CUdeviceptr *rWq=malloc(NL*sizeof(CUdeviceptr)),*rWk=malloc(NL*sizeof(CUdeviceptr)),*rWv=malloc(NL*sizeof(CUdeviceptr)),*rWo=malloc(NL*sizeof(CUdeviceptr));
    CUdeviceptr *rWg=malloc(NL*sizeof(CUdeviceptr)),*rWu=malloc(NL*sizeof(CUdeviceptr)),*rWd=malloc(NL*sizeof(CUdeviceptr));
    CUdeviceptr *rWin=malloc(NL*sizeof(CUdeviceptr)),*rWpn=malloc(NL*sizeof(CUdeviceptr)),*rWqn=malloc(NL*sizeof(CUdeviceptr)),*rWkn=malloc(NL*sizeof(CUdeviceptr));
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
#define UP(d,s,b) CK(cuMemAlloc(&(d),(b)));CK(cuMemcpyHtoD((d),(s),(b)))
        UP(rWq[l],Wq,QDIM*DIM*4);UP(rWk[l],Wk,KVDIM*DIM*4);UP(rWv[l],Wv,KVDIM*DIM*4);UP(rWo[l],Wo,DIM*QDIM*4);
        UP(rWg[l],Wg,HID*DIM*4);UP(rWu[l],Wu,HID*DIM*4);UP(rWd[l],Wd,DIM*HID*4);
        UP(rWin[l],Win,DIM*4);UP(rWpn[l],Wpn,DIM*4);UP(rWqn[l],Wqn,HD*4);UP(rWkn[l],Wkn,HD*4);
#undef UP
        free(Win);free(Wqn);free(Wkn);free(Wpn);free(Wq);free(Wk);free(Wv);free(Wo);free(Wg);free(Wu);free(Wd);
        if(l==0||l==NL-1) printf("  resident weights: layer %d/%d\n",l,NL-1);
    }
    // tied embedding (host) for LM head + argmax
    float *emb=malloc((size_t)VOCAB*DIM*4);
    { int nb=DIM/32,stride=DIM+nb*2; int8_t*q=malloc(DIM);uint16_t*sc=malloc(nb*2);
      for(int v=0;v<VOCAB;v++){ fseeko(f,OFF_EMB+(uint64_t)v*stride,SEEK_SET); if(fread(q,1,DIM,f)!=DIM||fread(sc,2,nb,f)!=nb){fprintf(stderr,"emb fail\n");exit(2);} float*s=emb+(size_t)v*DIM; for(int b=0;b<nb;b++){float scf=h2f(sc[b]);for(int j=0;j<32;j++)s[b*32+j]=q[b*32+j]*scf;} }
      free(q);free(sc); }
    float *Wfn=malloc(DIM*4); rd_f32(f,OFF_FN,Wfn,DIM); fclose(f);

    // GPU LM head: transpose emb [VOCAB,DIM] -> embT [DIM,VOCAB], upload once.
    // Then per token: logits = embT @ hf (f32mat, M=1,N=VOCAB,K=DIM); argmax on host
    // over just VOCAB floats (no 155M-mult CPU cost).
    float *embT=malloc((size_t)VOCAB*DIM*4);
    for(int v=0;v<VOCAB;v++)for(int k=0;k<DIM;k++) embT[(size_t)k*VOCAB+v]=emb[(size_t)v*DIM+k];
    CUdeviceptr dEmbT,dlogits; CK(cuMemAlloc(&dEmbT,(size_t)VOCAB*DIM*4)); CK(cuMemcpyHtoD(dEmbT,embT,(size_t)VOCAB*DIM*4)); free(embT);
    CK(cuMemAlloc(&dlogits,VOCAB*4)); float *logits=malloc(VOCAB*4);
    float *probs=malloc(VOCAB*4); // sampling scratch (TEMP>0)
    free(emb); // LM head now runs on GPU via dEmbT; host copy no longer needed

    // per-position rope tables
    CUdeviceptr dC_all,dS_all; CK(cuMemAlloc(&dC_all,(size_t)maxseq*half*4)); CK(cuMemAlloc(&dS_all,(size_t)maxseq*half*4));
    { float*cs=malloc(half*4),*sn=malloc(half*4);
      for(int p=0;p<maxseq;p++){ for(int i=0;i<half;i++){ float inv=1.0f/powf(THETA,2.0f*i/HD); cs[i]=cosf((float)p*inv); sn[i]=sinf((float)p*inv);} 
        CK(cuMemcpyHtoD(dC_all+(size_t)p*half*4,cs,half*4)); CK(cuMemcpyHtoD(dS_all+(size_t)p*half*4,sn,half*4)); }
      free(cs);free(sn); }

    size_t kv_layer=(size_t)maxseq*KVDIM;
    CUdeviceptr dKc_all,dVc_all; CK(cuMemAlloc(&dKc_all,(size_t)NL*kv_layer*4)); CK(cuMemAlloc(&dVc_all,(size_t)NL*kv_layer*4));
    CUdeviceptr dh_all; CK(cuMemAlloc(&dh_all,(size_t)maxseq*DIM*4));
    CUdeviceptr dWfn,dh,dq,dkn,dvn,dattn,doo,dg,du,dact,ddn,dtmp;
    CK(cuMemAlloc(&dWfn,DIM*4));CK(cuMemcpyHtoD(dWfn,Wfn,DIM*4));
    CK(cuMemAlloc(&dh,DIM*4));CK(cuMemAlloc(&dq,QDIM*4));CK(cuMemAlloc(&dkn,KVDIM*4));CK(cuMemAlloc(&dvn,KVDIM*4));
    CK(cuMemAlloc(&dattn,QDIM*4));CK(cuMemAlloc(&doo,DIM*4));CK(cuMemAlloc(&dg,HID*4));CK(cuMemAlloc(&du,HID*4));CK(cuMemAlloc(&dact,HID*4));CK(cuMemAlloc(&ddn,DIM*4));CK(cuMemAlloc(&dtmp,(size_t)NH*maxseq*4));

    unsigned uu; int lastpred=0; int *gen=malloc(GEN*sizeof(int));
    // reopen model for embedding reads during generation
    FILE*fe=fopen(argv[1],"rb");
    for(int pos=0;pos<maxseq;pos++){
        int tok_in = (pos<S)? prompt[pos] : lastpred;
        float *emb1=deq_q8(fe,OFF_EMB+(uint64_t)tok_in*(DIM+DIM/16),1,DIM);
        CUdeviceptr dx=dh_all+(size_t)pos*DIM*4; CK(cuMemcpyHtoD(dx,emb1,DIM*4)); free(emb1);
        CUdeviceptr dC=dC_all+(size_t)pos*half*4, dS=dS_all+(size_t)pos*half*4;
        for(int l=0;l<NL;l++){
            CUdeviceptr dKc=dKc_all+(size_t)l*kv_layer*4, dVc=dVc_all+(size_t)l*kv_layer*4;
            uu=DIM; { void*pp[]={&dx,&rWin[l],&dh,&uu,&EPS}; CK(cuLaunchKernel(frms,1,1,1,1,1,1,0,0,pp,0)); }
            { unsigned K=DIM,N=QDIM; void*pp[]={&dh,&rWq[l],&dq,&K,&N,&K}; CK(cuLaunchKernel(fmat,(QDIM+255)/256,1,1,256,1,1,0,0,pp,0)); }
            { unsigned K=DIM,N=KVDIM; void*pp[]={&dh,&rWk[l],&dkn,&K,&N,&K}; CK(cuLaunchKernel(fmat,(KVDIM+255)/256,1,1,256,1,1,0,0,pp,0)); }
            { unsigned K=DIM,N=KVDIM; void*pp[]={&dh,&rWv[l],&dvn,&K,&N,&K}; CK(cuLaunchKernel(fmat,(KVDIM+255)/256,1,1,256,1,1,0,0,pp,0)); }
            { unsigned N=HD; float e=EPS; for(int hh=0;hh<NH;hh++){ CUdeviceptr s=dq+(size_t)hh*HD*4; void*pp[]={&s,&rWqn[l],&s,&N,&e}; CK(cuLaunchKernel(frms,1,1,1,1,1,1,0,0,pp,0)); } }
            { unsigned N=HD; float e=EPS; for(int hh=0;hh<NKV;hh++){ CUdeviceptr s=dkn+(size_t)hh*HD*4; void*pp[]={&s,&rWkn[l],&s,&N,&e}; CK(cuLaunchKernel(frms,1,1,1,1,1,1,0,0,pp,0)); } }
            uu=half; for(int hh=0;hh<NH;hh++){ CUdeviceptr s=dq+(size_t)hh*HD*4; void*pp[]={&s,&dC,&dS,&uu}; CK(cuLaunchKernel(frope,1,1,1,half,1,1,0,0,pp,0)); }
            for(int hh=0;hh<NKV;hh++){ CUdeviceptr s=dkn+(size_t)hh*HD*4; void*pp[]={&s,&dC,&dS,&uu}; CK(cuLaunchKernel(frope,1,1,1,half,1,1,0,0,pp,0)); }
            CK(cuMemcpy(dKc+(size_t)pos*KVDIM*4,dkn,KVDIM*4)); CK(cuMemcpy(dVc+(size_t)pos*KVDIM*4,dvn,KVDIM*4));
            { unsigned H=NH,KV=NKV,D=HD,Sl=pos+1; void*pp[]={&dq,&dKc,&dVc,&dattn,&dtmp,&H,&KV,&D,&Sl,&scale}; CK(cuLaunchKernel(fgqa,1,1,1,NH,1,1,0,0,pp,0)); }
            { unsigned K=QDIM,N=DIM; void*pp[]={&dattn,&rWo[l],&doo,&K,&N,&K}; CK(cuLaunchKernel(fmat,(DIM+255)/256,1,1,256,1,1,0,0,pp,0)); }
            uu=DIM; { void*pp[]={&dx,&doo,&dx,&uu}; CK(cuLaunchKernel(fadd,(DIM+255)/256,1,1,256,1,1,0,0,pp,0)); }
            uu=DIM; { void*pp[]={&dx,&rWpn[l],&dh,&uu,&EPS}; CK(cuLaunchKernel(frms,1,1,1,1,1,1,0,0,pp,0)); }
            { unsigned K=DIM,N=HID; void*pp[]={&dh,&rWg[l],&dg,&K,&N,&K}; CK(cuLaunchKernel(fmat,(HID+255)/256,1,1,256,1,1,0,0,pp,0)); }
            { unsigned K=DIM,N=HID; void*pp[]={&dh,&rWu[l],&du,&K,&N,&K}; CK(cuLaunchKernel(fmat,(HID+255)/256,1,1,256,1,1,0,0,pp,0)); }
            uu=HID; { void*pp[]={&dg,&du,&dact,&uu}; CK(cuLaunchKernel(fsw,(HID+255)/256,1,1,256,1,1,0,0,pp,0)); }
            { unsigned K=HID,N=DIM; void*pp[]={&dact,&rWd[l],&ddn,&K,&N,&K}; CK(cuLaunchKernel(fmat,(DIM+255)/256,1,1,256,1,1,0,0,pp,0)); }
            uu=DIM; { void*pp[]={&dx,&ddn,&dx,&uu}; CK(cuLaunchKernel(fadd,(DIM+255)/256,1,1,256,1,1,0,0,pp,0)); }
        }
        CK(cuCtxSynchronize());
        // final norm + LM head + argmax
        uu=DIM; { void*pp[]={&dx,&dWfn,&dh,&uu,&EPS}; CK(cuLaunchKernel(frms,1,1,1,1,1,1,0,0,pp,0)); }
        CK(cuCtxSynchronize());
        float *hf=malloc(DIM*4); CK(cuMemcpyDtoH(hf,dh,DIM*4));
        // GPU LM head (tied embedding, transposed) + host argmax over VOCAB floats.
        // M=1 => total=VOCAB so the (VOCAB rounded up to 256) extra threads exit early
        // (VOCAB is not a multiple of 256; M>1 would make them write out of bounds).
        { unsigned M=1,K=DIM,N=VOCAB; void*pp[]={&dh,&dEmbT,&dlogits,&M,&N,&K}; CK(cuLaunchKernel(fmat,(VOCAB+255)/256,1,1,256,1,1,0,0,pp,0)); }
        CK(cuMemcpyDtoH(logits,dlogits,VOCAB*4));
        int best=0; float bv=-1e30f;
        if(TEMP>0.0f){
            // temperature softmax + optional top-k, then multinomial sample
            float mx=-1e30f; for(int v=0;v<VOCAB;v++) if(logits[v]>mx) mx=logits[v];
            float sum=0; for(int v=0;v<VOCAB;v++){ probs[v]=expf((logits[v]-mx)/TEMP); sum+=probs[v]; }
            if(TOPK>0){
                // TOPK-th largest prob threshold via selection (logits as scratch), O(TOPK*VOCAB)
                memcpy(logits,probs,VOCAB*4); float thr=-1e30f;
                for(int t=0;t<(int)TOPK;t++){ float mx=-1e30f; int mi=-1;
                    for(int v=0;v<VOCAB;v++) if(logits[v]>mx){mx=logits[v];mi=v;}
                    thr=mx; if(mi>=0) logits[mi]=-1e30f; }
                sum=0; for(int v=0;v<VOCAB;v++){ if(probs[v]<thr) probs[v]=0; else sum+=probs[v]; }
            }
            rng^=rng<<13; rng^=rng>>7; rng^=rng<<17;
            float r=(float)((rng>>11)*(1.0/9007199254740992.0))*sum, acc=0; best=VOCAB-1;
            for(int v=0;v<VOCAB;v++){ acc+=probs[v]; if(acc>=r){ best=v; break; } }
        } else {
            for(int v=0;v<VOCAB;v++){ if(logits[v]>bv){bv=logits[v];best=v;} }
        }
        if(TEMP>0.0f) bv=logits[best];
        free(hf);
        if(pos>=S){ gen[pos-S]=best; printf("  gen[%d] = %d (logit %.3f)\n",pos-S,best,bv); }
        else printf("  prefill pos %d (tok %d) -> next %d\n",pos,tok_in,best);
        lastpred=best;
    }
    fclose(fe);
    printf("GENERATED IDS:"); for(int g=0;g<GEN;g++) printf(" %d",gen[g]); printf("\n");
    return 0;
}
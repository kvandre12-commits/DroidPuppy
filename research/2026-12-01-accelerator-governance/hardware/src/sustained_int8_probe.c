// Sustained int8 NEON GEMM under thermal load: loops the 1024^3 dotprod matmul
// for DURATION seconds, reporting per-window GOPS alongside CPU cluster temps,
// to watch DVFS throttle the quantized-inference path over time.
// Same per-matmul join as the cold benchmark, so GOPS are comparable.
#include <arm_neon.h>
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define N 1024
#define MAXZ 90
static int8_t *A, *Bt;
static int32_t *C;
static int perf_z[MAXZ], perf_n, eff_z[MAXZ], eff_n;

static inline int8_t fa(int i, int k){return (int8_t)(((i*131+k*17)%7)-3);}
static inline int8_t fb(int j, int k){return (int8_t)(((j*91+k*13)%5)-2);}
typedef struct { int r0, r1; } Range;

__attribute__((target("dotprod")))
static void *worker(void *arg){
    Range *r=(Range*)arg;
    for(int i=r->r0;i<r->r1;++i){
        const int8_t *ai=A+(size_t)i*N;
        for(int j=0;j<N;++j){
            const int8_t *bj=Bt+(size_t)j*N;
            int32x4_t acc=vdupq_n_s32(0);
            for(int k=0;k<N;k+=16)
                acc=vdotq_s32(acc,vld1q_s8(ai+k),vld1q_s8(bj+k));
            C[(size_t)i*N+j]=vaddvq_s32(acc);
        }
    }
    return NULL;
}
static double now(void){struct timespec t;clock_gettime(CLOCK_MONOTONIC,&t);return t.tv_sec+t.tv_nsec*1e-9;}
static void run(int th){
    pthread_t h[64];Range rg[64];int per=(N+th-1)/th,r0=0;
    for(int t=0;t<th;++t){rg[t].r0=r0;rg[t].r1=r0+per<N?r0+per:N;r0=rg[t].r1;pthread_create(&h[t],NULL,worker,&rg[t]);}
    for(int t=0;t<th;++t)pthread_join(h[t],NULL);
}
static int read_milli(int zone){
    char p[64];snprintf(p,sizeof p,"/sys/class/thermal/thermal_zone%d/temp",zone);
    FILE *f=fopen(p,"r");if(!f)return -1;int v;if(fscanf(f,"%d",&v)!=1)v=-1;fclose(f);return v;
}
static void classify(void){
    for(int z=0;z<MAXZ;++z){
        char p[64];snprintf(p,sizeof p,"/sys/class/thermal/thermal_zone%d/type",z);
        FILE *f=fopen(p,"r");if(!f)continue;char ty[64]={0};
        if(fgets(ty,sizeof ty,f)){
            if(!strncmp(ty,"cpu-0",5))perf_z[perf_n++]=z;
            else if(!strncmp(ty,"cpu-1",5))eff_z[eff_n++]=z;
        }
        fclose(f);
    }
}
static double cmax(const int *zs,int n){
    int mx=-1;for(int i=0;i<n;++i){int v=read_milli(zs[i]);if(v>mx)mx=v;}return mx/1000.0;
}

int main(int argc,char**argv){
    int threads=argc>1?atoi(argv[1]):8;
    int duration=argc>2?atoi(argv[2]):300;
    int window=argc>3?atoi(argv[3]):10;
    A=malloc((size_t)N*N);Bt=malloc((size_t)N*N);C=malloc((size_t)N*N*sizeof(int32_t));
    for(int i=0;i<N;++i)for(int k=0;k<N;++k)A[(size_t)i*N+k]=fa(i,k);
    for(int j=0;j<N;++j)for(int k=0;k<N;++k)Bt[(size_t)j*N+k]=fb(j,k);
    classify();

    double gop_per=2.0*(double)N*N*N/1e9;
    double start=now(),win_start=start;long win_mm=0;double peak=0,trough=1e9;double first_gops=0;
    fprintf(stderr,"start cpu0=%.1fC cpu1=%.1fC perf_zones=%d\n",cmax(perf_z,perf_n),cmax(eff_z,eff_n),perf_n);
    for(;;){
        run(threads);win_mm++;
        double t=now();
        if(t-win_start>=window){
            double g=gop_per*win_mm/(t-win_start);
            double c0=cmax(perf_z,perf_n),c1=cmax(eff_z,eff_n);
            if(first_gops==0)first_gops=g;
            if(g>peak)peak=g;if(g<trough)trough=g;
            printf("{\"t\":%.1f,\"win_gops\":%.2f,\"cpu0_max_c\":%.1f,\"cpu1_max_c\":%.1f,\"matmuls\":%ld}\n",
                   t-start,g,c0,c1,win_mm);
            fflush(stdout);
            win_start=t;win_mm=0;
        }
        if(t-start>=duration)break;
    }
    double last=0; // recompute last as trough-ish summary
    fprintf(stderr,"SUMMARY first_window=%.1f peak=%.1f trough=%.1f retention=%.0f%%\n",
            first_gops,peak,trough,100.0*trough/peak);
    (void)last;
    return 0;
}

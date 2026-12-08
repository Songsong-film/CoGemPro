#include <stdlib.h>
#include <string.h>
static int unloads = 0, releases = 0, launches = 0;
int mock_unloads(void){return unloads;} int mock_releases(void){return releases;} int mock_launches(void){return launches;}
static int ctxobj; static void* cur = 0;
int cuInit(unsigned f){(void)f;return 0;}
int cuDeviceGetCount(int*c){*c=1;return 0;}
int cuDeviceGet(int*d,int i){*d=i;return 0;}
int cuDeviceGetName(char*n,int l,int d){(void)d;strncpy(n,"Fake RTX 5080",l);return 0;}
int cuDeviceGetAttribute(int*v,int a,int d){(void)d;*v= a==75?12:0;return 0;}
int cuDeviceTotalMem_v2(size_t*m,int d){(void)d;*m=16ull<<30;return 0;}
int cuDevicePrimaryCtxRetain(void**c,int d){(void)d;*c=&ctxobj;return 0;}
int cuDevicePrimaryCtxRelease_v2(int d){(void)d;releases++;return 0;}
int cuCtxSetCurrent(void*c){cur=c;return 0;}
int cuCtxGetCurrent(void**c){*c=getenv("MOCK_HOSTCTX")?&ctxobj:cur;return 0;}
int cuCtxGetDevice(int*d){*d=0;return 0;}
int cuModuleLoadData(void**m,const void*p){if(!strncmp((const char*)p,"bad",3))return 218;*m=malloc(1);return 0;}
int cuModuleUnload(void*m){free(m);unloads++;return 0;}
int cuModuleGetFunction(void**f,void*m,const char*n){(void)m;(void)n;*f=(void*)1;return 0;}
int cuMemAlloc_v2(unsigned long long*p,size_t n){*p=(unsigned long long)(size_t)malloc(n);return *p?0:2;}
int cuMemFree_v2(unsigned long long p){free((void*)(size_t)p);return 0;}
int cuMemcpyHtoD_v2(unsigned long long d,const void*s,size_t n){memcpy((void*)(size_t)d,s,n);return 0;}
int cuMemcpyHtoDAsync_v2(unsigned long long d,const void*s,size_t n,void*st){(void)st;memcpy((void*)(size_t)d,s,n);return 0;}
int cuMemcpyDtoH_v2(void*d,unsigned long long s,size_t n){memcpy(d,(void*)(size_t)s,n);return 0;}
int cuLaunchKernel(void*f,unsigned a,unsigned b,unsigned c,unsigned d,unsigned e,unsigned g,unsigned sh,void*st,void**p,void**x){(void)f;(void)a;(void)b;(void)c;(void)d;(void)e;(void)g;(void)sh;(void)st;(void)p;(void)x;launches++;return 1;}
int cuStreamSynchronize(void*s){(void)s;return 0;}
int cuCtxSynchronize(void){return 0;}

#include <stdlib.h>
#include <string.h>
#include <stdio.h>
static char tried[256]; const char* mock_tried(void){return tried;}
int nvrtcCreateProgram(void**p,const char*s,const char*n,int h,const char*const*a,const char*const*b){(void)s;(void)n;(void)h;(void)a;(void)b;*p=malloc(1);return 0;}
int nvrtcCompileProgram(void*p,int n,const char*const*o){(void)p;int arch=0;for(int i=0;i<n;i++)if(!strncmp(o[i],"--gpu-architecture=compute_",27))arch=atoi(o[i]+27);
  char b[16];snprintf(b,16,"%d ",arch);strcat(tried,b);return arch>90?7:0;}
int nvrtcGetPTXSize(void*p,size_t*s){(void)p;*s=4;return 0;}
int nvrtcGetPTX(void*p,char*s){(void)p;strcpy(s,"ptx");return 0;}
int nvrtcGetProgramLogSize(void*p,size_t*s){(void)p;*s=1;return 0;}
int nvrtcGetProgramLog(void*p,char*s){(void)p;s[0]=0;return 0;}
int nvrtcDestroyProgram(void**p){free(*p);*p=0;return 0;}
static const int archs[]={52,60,70,75,80,86,89,90};
int nvrtcGetNumSupportedArchs(int*n){if(getenv("MOCK_NOLIST"))return 1;*n=8;return 0;}
int nvrtcGetSupportedArchs(int*a){memcpy(a,archs,sizeof archs);return 0;}

#include "../../src/FilmEngine.h"
#include "../../src/ParamTable.h"
#include "../../src/ParamRead.h"
#include <cstdio>
#include <cstdlib>
#include <map>
#include <string>
using namespace film;
// Renders one picture through the CPU engine with a Look, for the figures of the user guide (see figures.py).
//   render_look W H in.f32 out.f32 look [name=value ...]   RGBA float, UI parameter names and values, look = index in the Look menu;
//   time= and seed= choose the frame and the grain of the instance (default 10 and 1234)
int main(int c,char**a){int W=atoi(a[1]),H=atoi(a[2]);std::vector<float>s((size_t)W*H*4),d(s.size());
 FILE*f=fopen(a[3],"rb");if(fread(s.data(),4,s.size(),f)!=s.size())return 2;fclose(f);
 std::map<std::string,double>v;for(size_t i=0;i<kNumDefs;++i)v[kDefs[i].name]=kDefs[i].def;
 v["time"]=10;v["seed"]=1234;int look=atoi(a[5]); if(look>0)for(const LookSet*l=kLooks[look];l->name;++l)v[lookParamName(l->name)]=lookParamValue(l->name,l->v);
 for(int i=6;i<c;++i){std::string t=a[i];size_t e=t.find('=');std::string n=t.substr(0,e);if(!v.count(n)){fprintf(stderr,"no %s\n",n.c_str());return 3;}v[n]=atof(t.c_str()+e+1);}
 Params P=paramsFrom([&](const char*n){return v.at(n);},[&](const char*n){return v.at(n)!=0;},[&](const char*n){return(int)v.at(n);},v["time"],(uint32_t)v["seed"]);
 renderFrame(P,s.data(),d.data(),W,H);f=fopen(a[4],"wb");fwrite(d.data(),4,d.size(),f);fclose(f);}

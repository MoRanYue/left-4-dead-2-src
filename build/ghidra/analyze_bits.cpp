#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static unsigned char *g_pData=NULL; static long g_nBits=0; static long g_pos=0;
static int Bit(long i){ long byte=i>>3; if(byte<0) return 0; return (g_pData[byte]>>(i&7))&1; }
static unsigned long ReadBits(long n){ unsigned long v=0; for(int i=0;i<(int)n;i++){ v |= ((unsigned long)Bit(g_pos+i))<<i; } g_pos+=n; return v; }
static int ReadPropIndex(int newScheme){
  int ret=0; int b=ReadBits(1);
  if(newScheme && b==1){ ret=ReadBits(3); }
  else {
    ret=ReadBits(7);
    if(ret==32){ ret=(ret&~32)|(ReadBits(2)<<5); }
    else if(ret==64){ ret=(ret&~96)|(ReadBits(4)<<5); }
    else if(ret==96){ ret=(ret&~96)|(ReadBits(7)<<5); }
  }
  return ret;
}
int main(int argc,char**argv){
  const char* path = argc>1?argv[1]:"bterror_0.bin"; int mode = argc>2?atoi(argv[2]):0;
  FILE*f=fopen(path,"rb"); if(!f){printf("open fail %s\n",path);return 1;}
  int startBit=0,totalBits=0; fread(&startBit,4,1,f); fread(&totalBits,4,1,f);
  g_nBits=(totalBits+7)/8; g_pData=(unsigned char*)malloc(g_nBits); fread(g_pData,1,g_nBits,f); fclose(f);
  printf("file=%s startBit=%d totalBits=%d mode=%d\n",path,startBit,totalBits,mode);
  g_pos=startBit;
  int newScheme = (mode==1)?1:ReadBits(1);
  printf("newScheme=%d\n",newScheme);
  int last=-1; int n=0; int printed=0; int props[4000];
  while(g_pos < totalBits-16){
    int b=ReadBits(1); int prop;
    if(b==1){ prop=last+1; }
    else {
      int v=ReadPropIndex(newScheme);
      if(v==4095){ printf("END after %d props (pos=%ld)\n",n,g_pos); break; }
      if(mode==3) prop=v;
      else if(mode==4) prop=v+last;
      else if(mode==5) prop=v+last+1;
      else prop=1+v+last;
    }
    if(prop<0||prop>10000){ printf("OOB prop=%d at n=%d pos=%ld\n",prop,n,g_pos); break; }
    if(prop<=last && mode<3){ /* allow but note */ }
    props[n++]=prop; last=prop;
    if(n<2000){ printf("  [%d] prop=%d pos=%ld\n",n-1,prop,g_pos); printed++; }
    if(n>3900) break;
  }
  printf("decoded=%d last=%d pos=%ld/%d\n",n,last,g_pos,totalBits);
  return 0;
}

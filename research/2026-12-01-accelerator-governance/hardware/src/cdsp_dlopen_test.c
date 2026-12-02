#include <dlfcn.h>
#include <stdio.h>
int main(void){
  const char* libs[] = {
    "/vendor/lib64/libcdsprpc.so",
    "/vendor/lib64/snap/libQnnHtp.so",
    "/vendor/lib64/hw/audio/libQnnSystem.so",
    "libcdsprpc.so",
    0
  };
  for(int i=0;libs[i];++i){
    void* h=dlopen(libs[i], RTLD_NOW|RTLD_LOCAL);
    if(h){ void* s=dlsym(h,"remote_handle64_open");
      printf("OK    %-42s remote_handle64_open=%p\n",libs[i],s); dlclose(h); }
    else printf("BLOCK %-42s %s\n",libs[i],dlerror());
  }
  return 0;
}

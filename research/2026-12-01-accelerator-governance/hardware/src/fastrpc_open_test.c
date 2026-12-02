#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <errno.h>
#include <sys/stat.h>
#include <unistd.h>
int main(void){
  const char* nodes[] = {
    "/dev/fastrpc-cdsp","/dev/fastrpc-cdsp-secure",
    "/dev/fastrpc-adsp-secure","/dev/glink_pkt_data_cdsp",
    "/dev/remoteproc-cdsp-md", 0};
  for(int i=0;nodes[i];++i){
    struct stat st; int sr=stat(nodes[i],&st);
    int fd=open(nodes[i],O_RDWR);
    printf("%-28s stat=%d(%s) open_fd=%d errno=%d(%s)\n",
      nodes[i], sr, sr<0?strerror(errno):"ok",
      fd, fd<0?errno:0, fd<0?strerror(errno):"OPENED");
    if(fd>=0) close(fd);
  }
  return 0;
}

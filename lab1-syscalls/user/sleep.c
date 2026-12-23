#include "kernel/types.h"
#include "user/user.h"
#include "kernel/stat.h"

int
main(int argc, char *argv[])
{
    if(argc <= 1){
    fprintf(2, "sleep: ticks not specified\n");
    exit(1);
    }
    int ticks = atoi(argv[1]);
    if (ticks < 0) {
    fprintf(2, "sleep: ticks must be non-negative\n");
    exit(1);
    }
  sleep(ticks);
  exit(0);
}

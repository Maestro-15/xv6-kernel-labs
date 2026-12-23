#include "kernel/types.h"
#include "kernel/stat.h"
#include "user/user.h"
#include "kernel/param.h"

int
main(int argc, char *argv[])
{
  if (argc < 2) {
    fprintf(2, "Error: Too few arguments. Use as - xargs [args]\n");
    exit(1);
  }

  char buf[512];
  char *args[MAXARG];
  int i;

  for (i = 1; i < argc; i++) {
    args[i - 1] = argv[i];
  }

  int n = 0;
  char temp;

  while (read(0, &temp, 1) == 1) {
    if (temp == '\n') {
      buf[n] = '\0';
      args[argc - 1] = buf;
      args[argc] = 0;

      if (fork() == 0) {
        exec(args[0], args);
        fprintf(2, "Error: exec failed in xargs.\n");
        exit(1);
      }
      wait(0);
      n = 0;
    } else {
      buf[n++] = temp;
    }
  }

  exit(0);
}

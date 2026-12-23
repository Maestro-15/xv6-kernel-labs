#include "kernel/types.h"
#include "kernel/stat.h"
#include "user/user.h"

int
main(int argc, char *argv[])
{
    char s_byte ='r';
    int p1[2];
    int p2[2];
    if (pipe(p1) < 0 || pipe(p2) < 0) {
        fprintf(2, "pingpong: pipe failed\n");
        exit(1);
    }
    int pid = fork();
    if (pid < 0) {
        fprintf(2, "pingpong: fork failed\n");
        exit(1);
    }
    if(pid == 0){
        //child reads from p1, and write to p2
        close(p1[1]);
        close(p2[0]);
        //replace default reading place to pipe 1
        close(0);
        dup(p1[0]);
        close(p1[0]);

        char received;
        if (read(0, &received, sizeof(s_byte)) != 1) {
            fprintf(2, "child read error\n");
            exit(1);
        }
        printf("%d: received ping\n", getpid());
        if (write(p2[1], &received, sizeof(s_byte)) != 1) {
            fprintf(2, "child write error\n");
            exit(1);
        }
        close(p2[1]);

        exit(0);
    }
    else{
        //parent reads from p2, and write to p1
        close(p1[0]);
        close(p2[1]);

        if (write(p1[1], &s_byte, sizeof(s_byte)) != 1) {
            fprintf(2, "parent write error\n");
            exit(1);
        }
        close(p1[1]);

        //replace default reading place to pipe 2
        close(0);
        dup(p2[0]);
        close(p2[0]);

        wait((int *) 0);
        char received;
         if (read(0, &received, sizeof(s_byte)) != 1) {
            fprintf(2, "parent read error\n");
            exit(1);
        }
        printf("%d: received pong\n", getpid());

        close(0);
        exit(0);
    }
}

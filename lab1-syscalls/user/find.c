#include "kernel/types.h"
#include "kernel/stat.h"
#include "user/user.h"
#include "kernel/fs.h"
#include "kernel/fcntl.h"

static char*
basename(char *path){
    char *temp = path + strlen(path);
    while (temp >= path && *temp != '/')
        temp--;
     return temp + 1;
}
static void
find(char *path, char *name){
    int fd;
    struct stat st;

    if((fd = open(path, O_RDONLY)) < 0){
        printf("Unable to open the given file");
        return;
    }
    if(fstat(fd, &st)< 0){
        printf("Unable to extract metadata");
        return;
    }
    if (st.type == T_FILE || st.type == T_DEVICE) {
    if (strcmp(basename(path), name) == 0)
      printf("%s\n", path);
    close(fd);
    return;
    }

    if (st.type == T_DIR) {
    char buf[512], *p;
    struct dirent de;

        if (strlen(path) + 1 + DIRSIZ + 1 > sizeof buf) {
        fprintf(2, "find: path too long\n");
        close(fd);
        return;
        }

        strcpy(buf, path);
        p = buf + strlen(buf);
        *p++ = '/';

        while(read(fd, &de, sizeof(de)) == sizeof(de)){
            if (de.inum == 0)
            continue;
            if (strcmp(de.name, ".") == 0 || strcmp(de.name, "..") == 0)
            continue;

            memmove(p, de.name, DIRSIZ);
            p[DIRSIZ] = 0;

            if (strcmp(p, name) == 0)
                printf("%s\n", buf);

            if (stat(buf, &st) == 0 && st.type == T_DIR) {
                find(buf, name);
            }
        }
        close(fd);
    }
}


int
main(int argc, char *argv[])
{
    if(argc != 3){
        printf("not enough arguments");
        exit(1);
    }
    find(argv[1], argv[2]);
    exit(0);
}

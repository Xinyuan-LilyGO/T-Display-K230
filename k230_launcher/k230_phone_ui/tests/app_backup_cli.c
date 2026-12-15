#include "app_backup.h"
#include <string.h>
int main(int argc,char **argv)
{
    if(argc!=4)return 2;
    if(!strcmp(argv[1],"export"))return app_backup_export(argv[2],argv[3])?1:0;
    if(!strcmp(argv[1],"import"))return app_backup_import(argv[2],argv[3])?1:0;
    return 2;
}

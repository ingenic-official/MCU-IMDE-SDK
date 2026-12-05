#include "dfs_shell.h"

#include <fcntl.h>
#include <stddef.h>
#include <string.h>

#include "dfs.h"
#include "dfs_fs.h"
#include "dfs_posix.h"
#include "im_shell.h"
#ifdef CONFIG_DFS_MSC_ADAPTER
#include <im_dfs_msc.h>
#endif

static void dfs_shell_usage(const char *usage)
{
    im_shell_printf("usage: %s\r\n", usage);
}

static int dfs_shell_ls_handler(int argc, char *argv[], void *user_ctx)
{
    (void)user_ctx;

    if (argc > 2) {
        dfs_shell_usage("ls [path]");
        return 0;
    }

    ls((argc == 2) ? argv[1] : NULL);
    return 0;
}

static int dfs_shell_cd_handler(int argc, char *argv[], void *user_ctx)
{
    int ret;

    (void)user_ctx;

    if (argc != 2) {
        dfs_shell_usage("cd <path>");
        return 0;
    }

    ret = chdir(argv[1]);
    if (ret < 0) {
        im_shell_printf("cd: %s failed error=%d\r\n", argv[1], im_dfs_get_errno());
    }

    return ret;
}

static int dfs_shell_pwd_handler(int argc, char *argv[], void *user_ctx)
{
    char path[DFS_PATH_MAX];

    (void)argv;
    (void)user_ctx;

    if (argc != 1) {
        dfs_shell_usage("pwd");
        return 0;
    }

    if (getcwd(path, sizeof(path)) == NULL) {
        im_shell_printf("pwd: failed error=%d\r\n", im_dfs_get_errno());
        return -1;
    }

    im_shell_printf("%s\r\n", path);
    return 0;
}

static int dfs_shell_mkdir_handler(int argc, char *argv[], void *user_ctx)
{
    int ret;

    (void)user_ctx;

    if (argc != 2) {
        dfs_shell_usage("mkdir <path>");
        return 0;
    }

    ret = mkdir(argv[1], 0666);
    if (ret < 0) {
        im_shell_printf("mkdir: %s failed error=%d\r\n", argv[1],
                        im_dfs_get_errno());
    }

    return ret;
}

static int dfs_shell_rmdir_handler(int argc, char *argv[], void *user_ctx)
{
    int ret;

    (void)user_ctx;

    if (argc != 2) {
        dfs_shell_usage("rmdir <path>");
        return 0;
    }

    ret = rmdir(argv[1]);
    if (ret < 0) {
        im_shell_printf("rmdir: %s failed error=%d\r\n", argv[1],
                        im_dfs_get_errno());
    }

    return ret;
}

static int dfs_shell_rm_handler(int argc, char *argv[], void *user_ctx)
{
    (void)user_ctx;

    if (argc != 2) {
        dfs_shell_usage("rm <path>");
        return 0;
    }

    rm(argv[1]);
    return 0;
}

static int dfs_shell_cat_handler(int argc, char *argv[], void *user_ctx)
{
    (void)user_ctx;

    if (argc != 2) {
        dfs_shell_usage("cat <file>");
        return 0;
    }

    cat(argv[1]);
    return 0;
}

static int dfs_shell_cp_handler(int argc, char *argv[], void *user_ctx)
{
    (void)user_ctx;

    if (argc != 3) {
        dfs_shell_usage("cp <src> <dst>");
        return 0;
    }

    copy(argv[1], argv[2]);
    return 0;
}

static int dfs_shell_mv_handler(int argc, char *argv[], void *user_ctx)
{
    int ret;

    (void)user_ctx;

    if (argc != 3) {
        dfs_shell_usage("mv <old> <new>");
        return 0;
    }

    ret = rename(argv[1], argv[2]);
    if (ret < 0) {
        im_shell_printf("mv: %s to %s failed error=%d\r\n", argv[1], argv[2],
                        im_dfs_get_errno());
    }

    return ret;
}

static int dfs_shell_write_handler(int argc, char *argv[], void *user_ctx)
{
    int fd;
    int index;
    int ret;

    (void)user_ctx;

    if (argc < 3) {
        dfs_shell_usage("write <file> <text...>");
        return 0;
    }

    fd = open(argv[1], O_WRONLY | O_CREAT | O_TRUNC, 0666);
    if (fd < 0) {
        im_shell_printf("write: open %s failed error=%d\r\n", argv[1],
                        im_dfs_get_errno());
        return fd;
    }

    for (index = 2; index < argc; index++) {
        const char *text = argv[index];
        size_t length = strlen(text);

        if (index > 2) {
            ret = write(fd, " ", 1U);
            if (ret != 1) {
                goto out_close;
            }
        }

        ret = write(fd, text, length);
        if (ret != (int)length) {
            goto out_close;
        }
    }

    ret = 0;

out_close:
    if (close(fd) < 0) {
        ret = -1;
    }
    if (ret < 0) {
        im_shell_printf("write: %s failed error=%d\r\n", argv[1],
                        im_dfs_get_errno());
    }

    return ret;
}

static int dfs_shell_mkfs_handler(int argc, char *argv[], void *user_ctx)
{
    int ret;

    (void)user_ctx;

    if (argc != 3) {
        dfs_shell_usage("mkfs <fs> <device>");
        return 0;
    }

    ret = dfs_mkfs(argv[1], argv[2]);
    if (ret < 0) {
        im_shell_printf("mkfs: %s on %s failed error=%d\r\n", argv[1],
                        argv[2], im_dfs_get_errno());
    }

    return ret;
}

static int dfs_shell_umount_handler(int argc, char *argv[], void *user_ctx)
{
    int ret;

    (void)user_ctx;

    if (argc != 2) {
        dfs_shell_usage("umount <path>");
        return 0;
    }

    if (strncmp(argv[1], "/mscblk", 7U) == 0) {
#ifdef CONFIG_DFS_MSC_ADAPTER
        error_code_t status = im_dfs_msc_unmount(argv[1]);

        ret = status == IM_OK ? 0 : -(int)status;
#else
        ret = -IM_ERR_UNSUPPORTED;
#endif
    } else {
        ret = dfs_unmount(argv[1]);
    }
    if (ret < 0) {
        im_shell_printf("umount: %s failed error=%d\r\n", argv[1],
                        (strncmp(argv[1], "/mscblk", 7U) == 0) ?
                        -ret : im_dfs_get_errno());
    }

    return ret;
}

static int dfs_shell_df_handler(int argc, char *argv[], void *user_ctx)
{
    (void)user_ctx;

    if (argc > 2) {
        dfs_shell_usage("df [path]");
        return 0;
    }

    return df((argc == 2) ? argv[1] : ".");
}

#define DFS_SHELL_COMMAND(_name, _usage, _help, _handler) \
    {                                                     \
        .name = (_name),                                  \
        .usage = (_usage),                                \
        .help = (_help),                                  \
        .handler = (_handler),                            \
        .user_ctx = NULL,                                 \
    }

static const im_shell_command_t s_dfs_shell_commands[] = {
    DFS_SHELL_COMMAND("ls", "ls [path]", "list files", dfs_shell_ls_handler),
    DFS_SHELL_COMMAND("cd", "cd <path>", "change directory", dfs_shell_cd_handler),
    DFS_SHELL_COMMAND("pwd", "pwd", "print working directory", dfs_shell_pwd_handler),
    DFS_SHELL_COMMAND("mkdir", "mkdir <path>", "create directory", dfs_shell_mkdir_handler),
    DFS_SHELL_COMMAND("rmdir", "rmdir <path>", "remove directory", dfs_shell_rmdir_handler),
    DFS_SHELL_COMMAND("rm", "rm <path>", "remove file or empty directory", dfs_shell_rm_handler),
    DFS_SHELL_COMMAND("cat", "cat <file>", "print file", dfs_shell_cat_handler),
    DFS_SHELL_COMMAND("cp", "cp <src> <dst>", "copy file or directory", dfs_shell_cp_handler),
    DFS_SHELL_COMMAND("mv", "mv <old> <new>", "rename file or directory", dfs_shell_mv_handler),
    DFS_SHELL_COMMAND("write", "write <file> <text...>", "write text to file", dfs_shell_write_handler),
    DFS_SHELL_COMMAND("mkfs", "mkfs <fs> <device>", "format device", dfs_shell_mkfs_handler),
    DFS_SHELL_COMMAND("umount", "umount <path>", "unmount filesystem", dfs_shell_umount_handler),
    DFS_SHELL_COMMAND("df", "df [path]", "show filesystem usage", dfs_shell_df_handler),
};

error_code_t dfs_shell_cmd_register(void)
{
    size_t index;

    for (index = 0U; index < IM_ARRAY_SIZE(s_dfs_shell_commands); index++) {
        error_code_t ret;

        ret = im_shell_register_command(&s_dfs_shell_commands[index]);
        if (ret != IM_OK) {
            return ret;
        }
    }

    return IM_OK;
}

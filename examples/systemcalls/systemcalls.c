#include "systemcalls.h"
#include <stdlib.h>
#include <unistd.h>
#include <fcntl.h>
#include <sys/types.h>
#include <sys/wait.h>

bool do_system(const char *cmd)
{
    int status = system(cmd);

    // true only if system() worked, the command ended normally, and it returned 0
    return status != -1 && WIFEXITED(status) && WEXITSTATUS(status) == 0;
}

bool do_exec(int count, ...)
{
    va_list args;
    va_start(args, count);
    char * command[count+1];
    int i;
    for(i=0; i<count; i++)
    {
        command[i] = va_arg(args, char *);
    }
    command[count] = NULL;      // execv needs NULL to mark the end of the list
    va_end(args);

    fflush(stdout);             // avoid printing buffered text twice

    pid_t pid = fork();
    if (pid == -1)
    {
        perror("fork");
        return false;
    }

    if (pid == 0)
    {
        // CHILD: become the new program
        execv(command[0], command);

        // only reached if execv failed
        perror("execv");
        _exit(EXIT_FAILURE);
    }

    // PARENT: wait for the child and check its result
    int status;
    if (waitpid(pid, &status, 0) == -1)
    {
        perror("waitpid");
        return false;
    }

    return WIFEXITED(status) && WEXITSTATUS(status) == 0;
}

bool do_exec_redirect(const char *outputfile, int count, ...)
{
    va_list args;
    va_start(args, count);
    char * command[count+1];
    int i;
    for(i=0; i<count; i++)
    {
        command[i] = va_arg(args, char *);
    }
    command[count] = NULL;
    va_end(args);

    fflush(stdout);

    pid_t pid = fork();
    if (pid == -1)
    {
        perror("fork");
        return false;
    }

    if (pid == 0)
    {
        // CHILD: open the output file
        int fd = open(outputfile, O_WRONLY | O_CREAT | O_TRUNC, 0644);
        if (fd == -1)
        {
            perror("open");
            _exit(EXIT_FAILURE);
        }

        // make standard output (1) point to the file
        if (dup2(fd, STDOUT_FILENO) == -1)
        {
            perror("dup2");
            _exit(EXIT_FAILURE);
        }
        close(fd);

        execv(command[0], command);
        perror("execv");
        _exit(EXIT_FAILURE);
    }

    // PARENT
    int status;
    if (waitpid(pid, &status, 0) == -1)
    {
        perror("waitpid");
        return false;
    }

    return WIFEXITED(status) && WEXITSTATUS(status) == 0;
}

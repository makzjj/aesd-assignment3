#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <syslog.h>
#include <unistd.h>

int main(int argc, char *argv[])
{
    openlog("writer", 0, LOG_USER);

    // 1. Check the user gave a filename and some text
    if (argc != 3) {
        syslog(LOG_ERR, "Expected 2 arguments: <file> <string>");
        printf("Usage: writer <file> <string>\n");
        return 1;
    }

    char *file = argv[1];
    char *text = argv[2];
    ssize_t length = strlen(text);

    syslog(LOG_DEBUG, "Writing %s to %s", text, file);

    // 2. Open the file (create it, or empty it if it exists)
    int fd = open(file, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (fd == -1) {
        syslog(LOG_ERR, "Could not open %s: %m", file);
        printf("Error: could not open %s\n", file);
        return 1;
    }

    // 3. Write the text
    if (write(fd, text, length) != length) {
        syslog(LOG_ERR, "Could not write to %s", file);
        printf("Error: could not write to %s\n", file);
        close(fd);
        return 1;
    }

    // 4. Close the file
    if (close(fd) == -1) {
        syslog(LOG_ERR, "Could not close %s: %m", file);
        printf("Error: could not close %s\n", file);
        return 1;
    }

    return 0;
}

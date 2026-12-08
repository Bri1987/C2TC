#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <unistd.h>

int main(void) {
    int ends[2];
    if (pipe(ends) != 0 || fcntl(ends[0], F_SETFL, O_NONBLOCK) < 0) return 1;
    FILE *stream = fdopen(ends[0], "r");
    if (stream == NULL) return 2;

    char buffer[16] = "keep";
    errno = 0;
    int empty = fgets(buffer, sizeof buffer, stream) == NULL;
    int error = errno;
    printf("empty: %d %d %d\n", empty, ferror(stream) != 0, error == EAGAIN);

    if (write(ends[1], "x\n", 2) != 2) return 3;
    errno = EDOM;
    int one = fgets(buffer, 1, stream) == buffer;
    error = errno;
    printf("size one: %d %d %d\n", one, buffer[0] == '\0', error == EDOM);

    errno = ERANGE;
    int line = fgets(buffer, sizeof buffer, stream) == buffer;
    error = errno;
    printf("line: %d %d %d %d\n", line, ferror(stream) != 0,
           buffer[0] == 'x' && buffer[1] == '\n' && buffer[2] == '\0', error == ERANGE);
    if (fclose(stream) != 0 || close(ends[1]) != 0) return 4;
    return 0;
}

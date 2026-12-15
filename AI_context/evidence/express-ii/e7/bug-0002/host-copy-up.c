#define _POSIX_C_SOURCE 200809L
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdio.h>
#include <string.h>
#include <sys/time.h>
#include <unistd.h>

static volatile sig_atomic_t ticks;

static void count_tick(int signal_number)
{
    (void)signal_number;
    ++ticks;
}

int main(int argc, char **argv)
{
    if (argc != 3)
        return 2;
    struct sigaction action = {.sa_handler = count_tick};
    if (!strcmp(argv[1], "restart"))
        action.sa_flags = SA_RESTART;
    if (sigemptyset(&action.sa_mask) != 0 || sigaction(SIGALRM, &action, NULL) != 0)
        return 2;
    const struct itimerval timer = {{0, 5000}, {0, 5000}};
    if (strcmp(argv[1], "none") && setitimer(ITIMER_REAL, &timer, NULL) != 0)
        return 2;
    puts("before Linux open(O_RDWR)");
    fflush(stdout);
    const int fd = open(argv[2], O_RDWR);
    const int open_error = errno;
    if (fd < 0) {
        if (open_error == EINTR) {
            printf("open interrupted after %d ticks\n", (int)ticks);
            return 3;
        }
        fprintf(stderr, "open: %s\n", strerror(open_error));
        return 2;
    }
    char data[64];
    printf("open succeeded after %d ticks, read=%zd\n", (int)ticks, read(fd, data, sizeof(data)));
    return close(fd) != 0;
}

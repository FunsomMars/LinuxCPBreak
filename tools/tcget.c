#include <stdio.h>
#include <fcntl.h>
#include <unistd.h>
#include <termios.h>
int main(int argc, char **argv) {
    const char *dev = argc > 1 ? argv[1] : "/dev/ttyHS0";
    int fd = open(dev, O_RDONLY | O_NONBLOCK | O_NOCTTY);
    struct termios t;
    if (fd < 0) { perror("open"); return 1; }
    if (tcgetattr(fd, &t) < 0) { perror("tcgetattr"); return 1; }
    printf("dev=%s\n", dev);
    printf("  ispeed=%u ospeed=%u\n", (unsigned)cfgetispeed(&t), (unsigned)cfgetospeed(&t));
    printf("  cflag=0x%x (CS8=%d PARENB=%d CSTOPB=%d CRTSCTS=%d CLOCAL=%d)\n",
           (unsigned)t.c_cflag,
           (t.c_cflag & CSIZE) == CS8,
           !!(t.c_cflag & PARENB), !!(t.c_cflag & CSTOPB),
           !!(t.c_cflag & CRTSCTS), !!(t.c_cflag & CLOCAL));
    printf("  iflag=0x%x oflag=0x%x lflag=0x%x\n",
           (unsigned)t.c_iflag, (unsigned)t.c_oflag, (unsigned)t.c_lflag);
    close(fd);
    return 0;
}

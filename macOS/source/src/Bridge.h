#include <stdint.h>
int find_board(char *out, int cap);
int open_board(const char *path);
int read_uart(int fd, void *buf, int n, int timeout);
int send_uart(int fd, const char *line);
uint32_t checksum(const char *s);
int local_listener(int port);
int local_client(int server);
int session_lock(const char *path);
void set_keys(int on);

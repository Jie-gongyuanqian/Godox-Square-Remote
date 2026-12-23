extern void onKey(int);
#include "Bridge.h"
#include <Carbon/Carbon.h>
#include <CoreFoundation/CoreFoundation.h>
#include <IOKit/IOKitLib.h>
#include <IOKit/serial/IOSerialKeys.h>
#include <arpa/inet.h>
#include <errno.h>
#include <poll.h>
#include <string.h>
#include <sys/file.h>
#include <sys/ioctl.h>
#include <sys/socket.h>
#include <termios.h>
#include <unistd.h>
#include <zlib.h>

static int number(io_registry_entry_t e, CFStringRef key) {
  CFTypeRef prop = IORegistryEntrySearchCFProperty(
      e, kIOServicePlane, key, kCFAllocatorDefault,
      kIORegistryIterateRecursively | kIORegistryIterateParents);
  int n = -1;
  if (prop) {
    if (CFGetTypeID(prop) == CFNumberGetTypeID())
      CFNumberGetValue(prop, kCFNumberIntType, &n);
    CFRelease(prop);
  }
  return n;
}
// Multiple identical bridges should never be picked arbitrarily.
int find_board(char *out, int cap) {
  io_iterator_t ports;
  if (IOServiceGetMatchingServices(kIOMainPortDefault,
                                   IOServiceMatching(kIOSerialBSDServiceValue),
                                   &ports))
    return 0;
  io_object_t s;
  int count = 0;
  while ((s = IOIteratorNext(ports))) {
    CFStringRef p = IORegistryEntryCreateCFProperty(
        s, CFSTR(kIOCalloutDeviceKey), kCFAllocatorDefault, 0);
    if (p) {
      if (CFStringHasPrefix(p, CFSTR("/dev/cu.usbmodem")) &&
          number(s, CFSTR("idVendor")) == 0x303a &&
          number(s, CFSTR("idProduct")) == 0x1001 &&
          CFStringGetCString(p, out, cap, kCFStringEncodingUTF8))
        count++;
      CFRelease(p);
    }
    IOObjectRelease(s);
  }
  IOObjectRelease(ports);
  return count;
}
int session_lock(const char *path) {
  int fd = open(path, O_CREAT | O_RDWR | O_CLOEXEC | O_NOFOLLOW, 0600);
  if (fd >= 0 && flock(fd, LOCK_EX | LOCK_NB)) {
    close(fd);
    return -1;
  }
  return fd;
}
int open_board(const char *path) {
  int fd = open(path, O_RDWR | O_NOCTTY | O_NONBLOCK | O_CLOEXEC);
  if (fd < 0)
    return -1;
  struct termios t;
  if (flock(fd, LOCK_EX | LOCK_NB) || ioctl(fd, TIOCEXCL) || tcgetattr(fd, &t))
    goto fail;
  cfmakeraw(&t);
  cfsetspeed(&t, B115200);
  t.c_cflag &= ~(HUPCL | CRTSCTS | CSTOPB);
  t.c_cflag |= CLOCAL | CREAD;
  t.c_cc[VMIN] = 0;
  t.c_cc[VTIME] = 0;
  if (tcsetattr(fd, TCSANOW, &t))
    goto fail;
  int bits = TIOCM_RTS | TIOCM_DTR;
  ioctl(fd, TIOCMBIC, &bits);
  return fd;
fail:
  close(fd);
  return -1;
}
int read_uart(int fd, void *buf, int n, int timeout) {
  struct pollfd p = {fd, POLLIN, 0};
  int r = poll(&p, 1, timeout);
  if (!r || (r < 0 && errno == EINTR))
    return 0;
  if (r < 0 || (p.revents & (POLLHUP | POLLERR | POLLNVAL)))
    return -1;
  r = (int)read(fd, buf, n);
  if (r < 0 && errno == EAGAIN)
    return 0;
  return r > 0 ? r : -1;
}
int send_uart(int fd, const char *line) {
  size_t n = strlen(line);
  while (n) {
    struct pollfd p = {fd, POLLOUT, 0};
    if (poll(&p, 1, 300) != 1)
      return -1;
    ssize_t r = write(fd, line, n);
    if (r <= 0)
      return -1;
    line += r;
    n -= r;
  }
  return 0;
}
uint32_t checksum(const char *s) {
  return (uint32_t)crc32(0, (const Bytef *)s, (unsigned)strlen(s));
}
int local_listener(int port) {
  int s = socket(AF_INET, SOCK_STREAM, 0);
  if (s < 0)
    return -1;
  struct sockaddr_in a = {.sin_len = sizeof(a),
                          .sin_family = AF_INET,
                          .sin_port = htons(port),
                          .sin_addr.s_addr = htonl(INADDR_LOOPBACK)};
  int yes = 1;
  setsockopt(s, SOL_SOCKET, SO_REUSEADDR, &yes, sizeof yes);
  if (bind(s, (void *)&a, sizeof(a)) || listen(s, 8)) {
    close(s);
    return -1;
  }
  return s;
}
int local_client(int server) {
  int s = accept(server, NULL, NULL);
  if (s < 0)
    return -1;
  int yes = 1;
  struct timeval t = {2, 0};
  setsockopt(s, SOL_SOCKET, SO_NOSIGPIPE, &yes, sizeof yes);
  setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, &t, sizeof t);
  setsockopt(s, SOL_SOCKET, SO_SNDTIMEO, &t, sizeof t);
  return s;
}
static EventHotKeyRef keys[5];
static OSStatus hot(EventHandlerCallRef h, EventRef e, void *ctx) {
  EventHotKeyID id;
  if (!GetEventParameter(e, kEventParamDirectObject, typeEventHotKeyID, 0,
                         sizeof(id), 0, &id) &&
      id.signature == 'Sq24')
    onKey((int)id.id);
  return noErr;
}
void set_keys(int on) {
  static EventHandlerRef installed;
  if (!installed) {
    EventTypeSpec spec = {kEventClassKeyboard, kEventHotKeyPressed};
    InstallApplicationEventHandler(hot, 1, &spec, NULL, &installed);
  }
  int codes[] = {126, 125, 123, 124, 49};
  for (int i = 0; i < 5; i++) {
    if (keys[i]) {
      UnregisterEventHotKey(keys[i]);
      keys[i] = NULL;
    }
    if (on && RegisterEventHotKey(codes[i], controlKey | optionKey,
                                  (EventHotKeyID){'Sq24', i},
                                  GetApplicationEventTarget(), 0, &keys[i])) {
      set_keys(0);
      onKey(-1);
      return;
    }
  }
}

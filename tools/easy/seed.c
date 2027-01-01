// Serialize only the two requested address overrides with the official USB schema.
#include "control.h"
int main(void) {
    Profile cfg = factory;
    cfg.ch = 1;
    cfg.id = 0;
    if (sizeof cfg != 50 || !valid_profile(&cfg) || !cfg.usb ||
        memcmp(((unsigned char *)&cfg)+2, ((const unsigned char *)&factory)+2, 48))
        return 1;
    printf("key,type,encoding,value\npad24,namespace,,\ncfg,data,hex2bin,");
    for (size_t i=0; i<sizeof cfg; ++i) printf("%02x", ((unsigned char *)&cfg)[i]);
    puts("");
    return 0;
}

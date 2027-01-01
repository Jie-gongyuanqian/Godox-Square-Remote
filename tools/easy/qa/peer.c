// Test-only host adapter. Runs the repository's fake radio, never opens a port.
#include "../../../macOS/source/tests/virtual.c"
int boot_profile(const unsigned char *bytes) {
    memset(&st,0,sizeof st);
    memcpy(&st.cfg,bytes,sizeof(Profile));
    remote_cmd=true;
    return valid_profile(&st.cfg) && st.cfg.usb && st.cfg.ch==1 && st.cfg.id==0 &&
           !memcmp(bytes+2,(const unsigned char *)&factory+2,48);
}
int triggered(void){return test_count;}

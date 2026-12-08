#include "loader_shell.h"
#include "loader_platform.h"

static char line[64];
static unsigned length, overflow, last_cr, escape;

static void put(char c) { loader_uart_putc(c, 100000u, 0); }
static void text(const char *s) { while (*s) put(*s++); }
void loader_shell_prompt(void) { text("loader> "); }
void loader_shell_start(void) {
    length=overflow=last_cr=escape=0;
    text("\r\nRK3588 SRAM Loader; type help\r\n");
    loader_shell_prompt();
}
static int same(const char *a,const char *b) {
    while(*a && *a==*b){++a;++b;}
    return *a==*b;
}
static enum loader_shell_action parse(void) {
    if(overflow)return LS_UNKNOWN;
    unsigned first=0;
    while(first<length && line[first]==' ')++first;
    while(length>first && line[length-1]==' ')--length;
    line[length]=0;
    const char *s=line+first;
    if(!*s)return LS_NONE;
    if(same(s,"help")||same(s,"?"))return LS_HELP;
    if(same(s,"info"))return LS_INFO;
    if(same(s,"emmc"))return LS_EMMC;
    if(same(s,"boot")||same(s,"run-emmc"))return LS_BOOT;
    if(same(s,"cancel"))return LS_CANCEL;
    if(same(s,"version"))return LS_VERSION;
    if(same(s,"log info"))return LS_LOG_INFO;
    if(same(s,"log debug"))return LS_LOG_DEBUG;
    if(same(s,"log status"))return LS_LOG_STATUS;
    return LS_UNKNOWN;
}
enum loader_shell_action loader_shell_poll(void) {
    uint32_t lsr=loader_mmio_read32(LOADER_UART_BASE+0x14u);
    if(!(lsr&1u))return LS_NONE;
    unsigned char c=(unsigned char)loader_mmio_read32(LOADER_UART_BASE);
    if(lsr&0x1eu){overflow=1;return LS_NONE;}
    if(c==3 || c==12){
        length=overflow=last_cr=escape=0;
        text(c==12?"\033[2J\033[H":"^C\r\n");
        loader_shell_prompt();
        return LS_NONE;
    }
    if(c=='\n' && last_cr){last_cr=0;return LS_NONE;}
    last_cr=c=='\r';
    if(c=='\r'||c=='\n'){
        text("\r\n");
        enum loader_shell_action action=parse();
        length=overflow=escape=0;
        if(action==LS_NONE)loader_shell_prompt();
        return action;
    }
    /* Ignore terminal CSI/SS3 arrow-key sequences, rather than insert their bytes. */
    if(c==27){escape=1;return LS_NONE;}
    if(escape==1){escape=(c=='['||c=='O')?2u:0u;return LS_NONE;}
    if(escape==2){if(c>=0x40 && c<=0x7e)escape=0;return LS_NONE;}
    if(c==8||c==127){
        if(length){--length;text("\b \b");}
        return LS_NONE;
    }
    if(c>=32 && c<=126){
        if(length<sizeof line-1u && !overflow){line[length++]=(char)c;put((char)c);}
        else overflow=1;
    }
    return LS_NONE;
}

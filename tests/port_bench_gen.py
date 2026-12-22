import sys,re
src,dst=sys.argv[1],sys.argv[2]
s=open(src).read()
s=s.replace('(uint8_t)U_THR(UART0)','host_rbr()').replace('(void)U_THR(UART0)','(void)host_rbr()')
s=re.sub(r'U_THR\(UART0\) = ([^;]+);', r'host_tx(\1);', s)
s=s.replace('U_LSR(UART0)','host_lsr()').replace('U_USR(UART0)','host_usr()').replace('U_IIR(UART0)','host_iir()')
s=re.sub(r'U_FCR\(UART0\) = ', 'host_dummy = ', s); s=re.sub(r'U_IER\(UART0\) = ', 'host_dummy = ', s)
s=re.sub(r'REG\(WDT \+ 0x[0-9A-Fa-f]+\) = ', 'host_dummy = ', s)
assert 'U_THR' not in s and 'U_LSR' not in s, [l for l in s.split('\n') if 'U_THR' in l or 'U_LSR' in l]
pre='''#include <stdint.h>
uint8_t host_rbr(void); void host_tx(uint8_t c); uint32_t host_lsr(void); uint32_t host_usr(void); uint32_t host_iir(void);
extern uint32_t host_dummy;
'''
open(dst,'w').write(pre+s)

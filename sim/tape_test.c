// NEXTOric: fw/tape.c on the PC, with the real FatFs on a disk in memory.
// Build it in a copy of fw/ whose ffconf.h has FF_USE_MKFS 1,
// FF_MULTI_PARTITION 0 and FF_VOLUMES 1 (gcc is in Vivado's tps\mingw):
//   gcc -O1 -w -I. -Ifatfs tape_test.c tape.c fatfs/ff.c fatfs/ffunicode.c -o tape_test
// tape_test <file> also makes .taps of the bytes the simulated ROM saved (tb.sv's .sav).
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include "tape.h"
#include "fatfs/diskio.h"
#define SECT 24000
static unsigned char *disk; static uint8_t ring[0x40000]; static int full;
uint8_t scratch[2560];
DSTATUS disk_initialize(BYTE d){return 0;} DSTATUS disk_status(BYTE d){return 0;}
DRESULT disk_read(BYTE d,BYTE*b,LBA_t s,UINT n){memcpy(b,disk+s*512,n*512);return RES_OK;}
DRESULT disk_write(BYTE d,const BYTE*b,LBA_t s,UINT n){memcpy(disk+s*512,b,n*512);return RES_OK;}
DRESULT disk_ioctl(BYTE d,BYTE c,void*p){ if(c==GET_SECTOR_COUNT)*(LBA_t*)p=SECT; if(c==GET_BLOCK_SIZE)*(DWORD*)p=1; return RES_OK;}
uint16_t sram_at(uint32_t a){ a=(a-0x80000)*2; return ring[a]|ring[a+1]<<8; }
void snprintf_(char*d,size_t n,const char*f,...){va_list a;va_start(a,f);vsnprintf(d,n,f,a);va_end(a);}
void strlcpy_(char*d,const char*s,size_t n){snprintf(d,n,"%s",s);}
static uint32_t cnt; static int bad;
static void put(int b){ ring[cnt]=b; cnt=(cnt+1)&0x3FFFF; }
static uint8_t want[70000]; static int wn;
static void w(int b){ put(b); want[wn++]=b; }
static void prog(const char*nm,int size,int type,int have){
	int st=0x501,e=st+size-1; for(int i=0;i<259;i++)put(0x16);
	wn=0; for(int i=0;i<8;i++)want[wn++]=0x16; w(0x24);
	w(0);w(0);w(type);w(0);w(e>>8);w(e&255);w(st>>8);w(st&255);w(0); do w(*nm); while(*nm++);
	for(int i=0;i<have;i++) w((i*7+3)&255);
}
static void ck(const char*what,int ok){ printf("%s %s\n",ok?"ok    ":"FAILED",what); bad+=!ok; }
static int same(const char*p,int from){ FIL f;UINT n; static uint8_t b[200000]; if(f_open(&f,p,FA_READ))return 0; int z=f_size(&f); f_read(&f,b,z,&n); f_close(&f); return z==from+wn&&!memcmp(b+from,want,wn); }
static int size_(const char*p){FILINFO i; return f_stat(p,&i)?-1:(int)i.fsize;}
int main(int argc,char**argv){
	static FATFS fs; static BYTE wk[4096]; char p[288]; FIL f; UINT n; int r;
	disk=calloc(SECT,512); MKFS_PARM m={FM_ANY,0,0,0,0}; if((r=f_mkfs("",&m,wk,sizeof wk))||f_mount(&fs,"",1)){printf("mkfs %d\n",r);return 1;} f_mkdir("/oric");
	#define SAVE(t) tape_save(cnt,t,p,sizeof p)
	prog("HELLO",100,0,100); r=SAVE(""); ck("no tape: HELLO.tap",r==TS_NEW&&!strcmp(p,"/oric/HELLO.tap")&&same(p,0)&&!tape_waiting(cnt));
	prog("HELLO",50,0,50); r=SAVE(""); ck("again: HELLO_2.tap, the first kept",r==TS_NEW&&!strcmp(p,"/oric/HELLO_2.tap")&&same(p,0)&&size_("/oric/HELLO.tap")==9+9+6+100);
	prog("",30,0,30); r=SAVE(""); ck("no name",r==TS_NEW&&!strcmp(p,"/oric/noname.tap")&&same(p,0));
	prog(" A/B:*? .TAP",30,0,30); r=SAVE(""); ck("a name files can't have",r==TS_NEW&&!strcmp(p,"/oric/A_B___ .tap")&&same(p,0)); puts(p);
	tape_create(&f,p,sizeof p,"/oric","blank"); f_close(&f); ck("a blank tape",!strcmp(p,"/oric/blank.tap")&&size_(p)==0);
	prog("ONE",20000,0,20000); r=SAVE("/oric/blank.tap"); ck("onto the blank tape",r==TS_ADDED&&!strcmp(p,"/oric/blank.tap")&&same(p,0)); int z=size_(p);
	prog("TWO",50000,0,50000); r=SAVE("/oric/blank.tap"); ck("a second after it",r==TS_ADDED&&same(p,z)); z=size_(p);
	prog("THREE",50000,0,50000); r=SAVE("/oric/blank.tap"); z=size_(p); prog("FOUR",50000,0,50000); r=SAVE("/oric/blank.tap");
	ck("no room (160 KB): a new file",r==TS_NEW&&!strcmp(p,"/oric/FOUR.tap")&&same(p,0)&&size_("/oric/blank.tap")==z);
	prog("CUT",500,0,300); r=SAVE("/oric/blank.tap"); ck("cut short: nothing written",r==TS_CUT&&size_("/oric/blank.tap")==z&&!tape_waiting(cnt));
	for(int i=0;i<100;i++)put(0x16); r=SAVE(""); ck("cut in the leader",r==TS_CUT&&!tape_waiting(cnt));
	prog("P1",40,0,40); prog("P2",60,0,60); r=SAVE(""); int a=!strcmp(p,"/oric/P1.tap")&&size_(p)==61&&tape_waiting(cnt); r=SAVE(""); ck("two at once: two files",a&&!strcmp(p,"/oric/P2.tap")&&same(p,0)&&!tape_waiting(cnt));
	prog("ARR",5,0x40,333); r=SAVE(""); ck("STORE",r==TS_NEW&&same(p,0));
	for(int i=0;i<8;i++){ prog("LOOP",50000,0,50000); r=SAVE(""); if(r!=TS_NEW||!same(p,0)) {ck("round the SRAM",0);} } ck("round the SRAM",1);
	r=0; for(int i=0;i<900&&r!=TS_FAIL;i++){ prog("FULL",50000,0,50000); r=SAVE("/oric/P1.tap"); if(r==TS_ADDED&&size_("/oric/P1.tap")>100000) f_unlink("/oric/P1.tap"); } ck("card full: said so",r==TS_FAIL); puts(p);
	ck("  and no half file",size_(p)==-1);
	if(argc>1){ // what the simulated ROM really sent
		f_unlink("/oric/FOUR.tap"); f_unlink("/oric/blank.tap"); FILE*h=fopen(argv[1],"r"); unsigned v; while(fscanf(h,"%x",&v)==1)put(v); fclose(h);
		while(tape_waiting(cnt)){ r=SAVE(""); printf("rom: how %d, %s, %d bytes\n",r,p,size_(p)); if(r!=TS_NEW)break; } }
	printf("%d failed\n",bad); return bad; }
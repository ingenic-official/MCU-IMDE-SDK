/* Build-host C helper: complete scan metadata/data after the SDK has
 * prepended CONFIG_SPL_BIN_FILE. Never modifies the selected SPL or ELF. */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <limits.h>
#ifdef _WIN32
#include <windows.h>
#endif
#define SLOT 32768U
#define DATASET 0x100000U
#define PATTERN 0x200000U
#define PATTERN_BYTES 0x20000U
#define MAX_RTOS (256U * 1024U)
typedef struct { unsigned char *p; size_t n; } blob;
static void need(int ok, const char *why)
{ if (!ok) { fprintf(stderr,"scan image: %s\n",why); exit(1); } }
static uint32_t u32(const unsigned char *p)
{ return (uint32_t)p[0] | (uint32_t)p[1]<<8 | (uint32_t)p[2]<<16 | (uint32_t)p[3]<<24; }
static uint32_t u16(const unsigned char *p)
{ return (uint32_t)p[0] | (uint32_t)p[1]<<8; }
static void put32(unsigned char *p, uint32_t v)
{ unsigned i; for(i=0;i<4;i++) p[i]=(unsigned char)(v>>(8*i)); }
static blob load(const char *path)
{
    blob b; long n; FILE *f=fopen(path,"rb");
    if (!f) { fprintf(stderr,"scan image: cannot open %s\n",path); exit(1); }
    need(fseek(f,0,SEEK_END)==0,"seek failed"); n=ftell(f);
    need(n>0 && (unsigned long)n<=16U*1024U*1024U,"invalid input size");
    b.n=(size_t)n; b.p=malloc(b.n); need(b.p!=NULL,"out of memory");
    need(fseek(f,0,SEEK_SET)==0 && fread(b.p,1,b.n,f)==b.n,"read failed");
    need(fclose(f)==0,"close failed"); return b;
}
static uint32_t crc32(const unsigned char *p,size_t n)
{
    uint32_t c=0xffffffffU; unsigned bit;
    while(n--) { c^=*p++; for(bit=0;bit<8;bit++) c=(c>>1)^((c&1)?0xedb88320U:0); }
    return ~c;
}
static unsigned crc7(const unsigned char *p,size_t n)
{
    unsigned c=0,bit;
    while(n--) { c^=*p++; for(bit=0;bit<8;bit++) { c<<=1; if(c&0x100U)c^=0x112U; } }
    return (c>>1)&127U;
}
static int filled(const unsigned char *p,size_t n,unsigned char v)
{ while(n--) if(*p++!=v)return 0; return 1; }
static void rtos_ok(blob b)
{
    const unsigned char *h; uint32_t start,end,entry,hs,he;
    need(b.n>=0x134 && b.n<=MAX_RTOS && b.n%4==0,"RTOS must be aligned and <=256KiB");
    h=b.p+0x114; entry=u32(h+8);end=u32(h+12);hs=u32(h+16);he=u32(h+20);start=u32(h+28);
    need(u32(h)==0x534f5452U && u32(h+4)==1 && start==0x80000000U &&
         entry>=start && entry<end && entry%2==0 && end>=start &&
         (uint64_t)end-start==b.n && hs>=end && he>hs && he<=0x81000000U,
         "invalid RTOS v1 header/extent");
}
static uint32_t slot_ok(blob b,int nand)
{
    static const unsigned char magic[8]={6,5,4,3,2,0x55,0xaa,0x55};uint32_t n;
    need(b.n==SLOT && memcmp(b.p,magic,8)==0,"expected 32KiB SPL slot");
    n=u32(b.p+16);
    need(n>2048 && n<=SLOT && n%64==0 && filled(b.p+n,SLOT-n,255),"invalid SPL length/padding");
    need(filled(b.p+20,4,0),"signed/encrypted SPL is unsupported");
    if(nand) {
        need(b.p[8]==0 && b.p[10]==2 && b.p[11]==2,"not a 2KiB-page NAND SPL");
        need(crc7(b.p+2048,n-2048)==b.p[9],"SPL CRC7 mismatch");
        if(!filled(b.p+64,1984,0))
            need(memcmp(b.p+64,"INGE",4)==0 && u32(b.p+72)==792000000U,"unsupported SPL ENV");
    } else {
        need(b.p[8]==0xaa && filled(b.p+9,3,0),"not a non-XIP NOR SPL");
        need(filled(b.p+64,252,0),"NOR scan requires the unchanged ENV-free SPL");
    }
    return n;
}
static void range(blob b,uint32_t offset,uint64_t bytes)
{ need(offset<=b.n && bytes<=b.n-offset,"ELF range is outside input"); }
static uint32_t symbol_offset(blob elf,const char *name,size_t bytes)
{
    uint32_t shoff,shsize,shnum,i,j,found=0,result=0;
    need(elf.n>=52 && memcmp(elf.p,"\177ELF",4)==0 && elf.p[4]==1 && elf.p[5]==1 &&
         u16(elf.p+18)==243,"expected little-endian ELF32 RISC-V");
    shoff=u32(elf.p+32);shsize=u16(elf.p+46);shnum=u16(elf.p+48);
    need(shsize>=40 && shnum>0,"missing ELF section table");range(elf,shoff,(uint64_t)shsize*shnum);
    for(i=0;i<shnum;i++) {
        const unsigned char *s=elf.p+shoff+i*shsize,*st;
        uint32_t off,size,entry,link,stroff,strsize;
        if(u32(s+4)!=2)continue;
        off=u32(s+16);size=u32(s+20);link=u32(s+24);entry=u32(s+36);
        need(entry>=16 && size%entry==0 && link<shnum,"invalid ELF symbols");range(elf,off,size);
        st=elf.p+shoff+link*shsize;stroff=u32(st+16);strsize=u32(st+20);range(elf,stroff,strsize);
        for(j=0;j<size;j+=entry) {
            const unsigned char *sym=elf.p+off+j;uint32_t n=u32(sym),v;
            if(n>=strsize || u16(sym+14)==0)continue;
            need(memchr(elf.p+stroff+n,0,strsize-n)!=NULL,"unterminated ELF name");
            if(strcmp((const char *)elf.p+stroff+n,name)!=0)continue;
            v=u32(sym+4);need(v>=0x80000134U,"metadata precedes RTOS body");result=v-0x80000000U;
            need(result<=bytes && result%4==0,"metadata outside RTOS");found++;
        }
    }
    need(found==1,"expected exactly one scan metadata ELF symbol");return result;
}
static void patch(blob raw,blob elf,const char *symbol,const uint32_t *before,const uint32_t *after,size_t words)
{
    size_t i;uint32_t off=symbol_offset(elf,symbol,raw.n);
    need((uint64_t)off+words*4<=raw.n,"metadata exceeds RTOS");
    for(i=0;i<words;i++)need(u32(raw.p+off+4*i)==before[i],"unexpected scan metadata ABI");
    for(i=0;i<words;i++)put32(raw.p+off+4*i,after[i]);
}
static void save_atomic(const char *path,const unsigned char *p,size_t n)
{
    char *tmp=malloc(strlen(path)+6);FILE *f;
    need(tmp!=NULL,"out of memory");sprintf(tmp,"%s.tmp",path);f=fopen(tmp,"wb");need(f!=NULL,"cannot create temporary output");
    need(fwrite(p,1,n,f)==n,"output write failed");need(fclose(f)==0,"output close failed");
#ifdef _WIN32
    need(MoveFileExA(tmp,path,MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH)!=0,"publish output failed");
#else
    need(rename(tmp,path)==0,"publish output failed");
#endif
    free(tmp);
}
static char *beside(const char *path,const char *name)
{
    const char *slash=strrchr(path,'/'),*back=strrchr(path,'\\');size_t prefix;char *result;
    if(back && (!slash || back>slash))slash=back;
    prefix=slash ? (size_t)(slash-path)+1:0;result=malloc(prefix+strlen(name)+1);need(result!=NULL,"out of memory");
    memcpy(result,path,prefix);strcpy(result+prefix,name);return result;
}
int main(int argc,char **argv)
{
    int nand;blob slot,raw,elf,ref,packed;uint32_t length,id,profile,reference_crc;unsigned char *image;size_t total;
    char *end;const char *scanner_name,*manifest_name;char manifest[1024];int manifest_bytes;
    need(argc==9,"usage: scan_prepare nor|nand SPL RTOS ELF PACKED REFERENCE|- JEDEC PSRAM_PROFILE");
    need(strcmp(argv[1],"nor")==0 || strcmp(argv[1],"nand")==0,"invalid medium");nand=strcmp(argv[1],"nand")==0;
    slot=load(argv[2]);raw=load(argv[3]);elf=load(argv[4]);packed=load(argv[5]);
    ref=strcmp(argv[6],"-")==0 ? load(argv[3]):load(argv[6]);
    { unsigned long v=strtoul(argv[7],&end,0);need(*end==0 && v<=0xffffffU,"invalid JEDEC ID");id=(uint32_t)v; }
    need(strcmp(argv[8],"efuse")==0 || strcmp(argv[8],"no-efuse")==0,"invalid PSRAM profile");profile=strcmp(argv[8],"no-efuse")==0;
    length=slot_ok(slot,nand);rtos_ok(raw);rtos_ok(ref);reference_crc=crc32(ref.p,ref.n);
    need(packed.n==SLOT+raw.n && memcmp(packed.p,slot.p,SLOT)==0 &&
         memcmp(packed.p+SLOT,raw.p,raw.n)==0,"SDK packed output must be selected SPL + raw RTOS");
    total=nand ? DATASET+ref.n:PATTERN+PATTERN_BYTES;
    need(SLOT+raw.n<DATASET && DATASET+ref.n<=PATTERN,"scan data overlap");
    image=malloc(total);need(image!=NULL,"out of memory");memset(image,255,total);
    memcpy(image,slot.p,SLOT);memcpy(image+DATASET,ref.p,ref.n);
    if(nand) {
        uint32_t divider=5,smp=10,ce=0,i,matches=0;
        const uint32_t rom_before[]={0x52534d50U,2,0,10,8,0,0,0,0xae0};
        uint32_t rom_after[]={0x52534d50U,2,0,5,10,0,0,0,0};
        const uint32_t spl_before[]={0x53534d50U,1,0,6,8,0,DATASET,0,0,0,0,0};
        uint32_t spl_after[]={0x53534d50U,1,0,6,8,1,DATASET,0,0,0,0,0};
        if(memcmp(slot.p+64,"INGE",4)==0) {
            for(i=0;i<11;i++)if(u32(slot.p+96+20*i)==0x10000058U) {
                uint32_t v=u32(slot.p+104+20*i);
                need((v&0xffffff00U)==0x20000100U || (v&0xffffff00U)==0x60000100U,"unsupported SFC ENV clock");
                divider=(v&255U)+1;matches++;
            }
            need(matches<=1,"duplicate SFC ENV descriptor");
            if(matches) { uint32_t v=u32(slot.p+80);smp=(v>>16)&31;ce=v&0x1fe0U; }
        }
        need(divider>=3 && divider<=256,"invalid ENV divider");
        rom_after[3]=divider;rom_after[4]=smp;rom_after[5]=crc32(slot.p+2048,length-2048);rom_after[6]=length;rom_after[7]=profile;rom_after[8]=ce;
        spl_after[7]=(uint32_t)ref.n;spl_after[8]=reference_crc;spl_after[9]=profile;
        patch(raw,elf,"g_nand_rom_scan_meta",rom_before,rom_after,9);patch(raw,elf,"g_spl_scan_meta",spl_before,spl_after,12);
        scanner_name="nand-boot-scan-rtos.bin";manifest_name="nand-boot-scan-manifest.json";
    } else {
        unsigned page,word;uint32_t pattern_crc;
        uint32_t before[]={0x4e52534dU,1,0,0,0,0,0,0,PATTERN,PATTERN_BYTES,0,0,DATASET,0,0,0};
        uint32_t after[]={0x4e52534dU,1,0,0,0,0,0,0,PATTERN,PATTERN_BYTES,0,0,DATASET,0,0,0};
        static const uint32_t constants[]={0,0x5a5a5a5aU,0x55555555U,0xa5a5a5a5U,0xaaaaaaaaU,0xffffffffU};
        for(page=0;page<64;page++) {
            uint32_t seed=0x7f4a7c15U^(page*0x9e3779b9U);
            for(word=0;word<512;word++) { seed=seed*1664525U+1013904223U;put32(image+PATTERN+page*2048+word*4,word<12 ? constants[(page+word)%6]:seed); }
        }
        pattern_crc=crc32(image+PATTERN,PATTERN_BYTES);need(pattern_crc==0x976ade33U,"pattern contract mismatch");
        before[7]=id;after[5]=crc32(slot.p,length);after[6]=length;after[7]=id;after[10]=pattern_crc;after[13]=(uint32_t)ref.n;after[14]=reference_crc;
        patch(raw,elf,"g_nor_rom_meta",before,after,16);
        scanner_name="nor-boot-scan-rtos.bin";manifest_name="nor-boot-scan-manifest.json";
    }
    memcpy(image+SLOT,raw.p,raw.n);
    manifest_bytes=snprintf(manifest,sizeof(manifest),"{\n  \"media\": \"%s\",\n  \"build_frontend\": \"imde\",\n  \"scan_preparation\": \"C\",\n  \"spl_slot_bytes\": %u,\n  \"spl_declared_bytes\": %u,\n  \"scanner_bytes\": %lu,\n  \"reference_bytes\": %lu,\n  \"reference_crc32\": \"%08x\",\n  \"dataset_offset\": %u,\n  \"firmware_bytes\": %lu,\n  \"firmware_crc32\": \"%08x\"\n}\n",argv[1],SLOT,length,(unsigned long)raw.n,(unsigned long)ref.n,reference_crc,DATASET,(unsigned long)total,crc32(image,total));
    need(manifest_bytes>0 && (size_t)manifest_bytes<sizeof(manifest),"manifest overflow");
    { char *p=beside(argv[5],scanner_name);save_atomic(p,raw.p,raw.n);free(p);p=beside(argv[5],manifest_name);save_atomic(p,(unsigned char *)manifest,(size_t)manifest_bytes);free(p); }
    if(nand) { char *p=beside(argv[5],"nand-boot-scan-spl-slot.bin");save_atomic(p,slot.p,slot.n);free(p); }
    save_atomic(argv[5],image,total);
    printf("%s scan: C metadata/data prepared; SDK SPL prefix unchanged; total=%lu bytes\n",argv[1],(unsigned long)total);
    free(slot.p);free(raw.p);free(elf.p);free(ref.p);free(packed.p);free(image);return 0;
}

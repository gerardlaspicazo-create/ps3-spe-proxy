#include <stdint.h>
#include <stddef.h>

extern int module_start(size_t args, void *argp);
extern int module_stop(size_t args, void *argp);

/* Descriptores OPD (Official Procedure Descriptor) requeridos por PowerPC64 LV2 */
typedef struct {
    uint32_t func_addr;
    uint32_t toc_addr;
} opd32_t;

/* Tabla de exportación de funciones del sistema (NIDs oficiales de module_start y module_stop) */
static const uint32_t export_nids[2] __attribute__((section(".rodata.sceFNID"), used)) = {
    0xBC9A0086, /* NID oficial de module_start */
    0xAB779874  /* NID oficial de module_stop */
};

static const void * const export_funcs[2] __attribute__((section(".rodata.sceFStub"), used)) = {
    (const void *)module_start,
    (const void *)module_stop
};

typedef struct {
    uint8_t  structsize;
    uint8_t  auxattribute;
    uint16_t version;
    uint16_t attribute;
    uint16_t nfunc;
    uint16_t nvar;
    uint16_t ntlsvar;
    uint8_t  hashinfo;
    uint8_t  hashinfotls;
    uint8_t  reserved;
    uint8_t  nidaltsets;
    uint32_t libname;
    uint32_t nidtable;
    uint32_t addtable;
} __attribute__((packed)) scelibent_t;

__attribute__((section(".lib.ent"), used))
static const scelibent_t sys_lib_ent = {
    28, 0, 1, 0x8000,
    2, 0, 0,
    0, 0, 0, 0,
    0, /* libname = NULL (librería del sistema) */
    0, /* rellenado por sprxlinker */
    0
};

typedef struct {
    uint16_t attributes;
    uint8_t  version[2];
    char     name[27];
    uint8_t  terminal;
    uint32_t gp_value;
    uint32_t ent_top;
    uint32_t ent_end;
    uint32_t stub_top;
    uint32_t stub_end;
} __attribute__((packed)) scemoduleinfo_t;

__attribute__((section(".rodata.sceModuleInfo"), used))
const scemoduleinfo_t _module_info = {
    0x0000,
    { 1, 0 },
    "SPE_PROXY",
    0,
    0,
    0, 0,
    0, 0
};

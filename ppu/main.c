#include <ppu-lv2.h>
#include <sys/file.h>
#include <sys/spu.h>
#include <sys/thread.h>
#include <sys/memory.h>
#include <sys/systime.h>
#include <net/net.h>
#include <net/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <string.h>
#include <stdio.h>
#include <unistd.h>

#define PROXY_PORT 8080
#define TOTAL_POOL_SIZE (512 * 1024)

extern u8 _binary_spu_spu_main_elf_start[];

typedef struct {
    uint64_t ea_in;
    uint64_t ea_out;
    uint32_t len_in;
    uint32_t len_out;
    uint32_t command;
    uint32_t status;
    uint8_t  pad[96];
} __attribute__((aligned(128))) spu_control_block_t;

static sys_ppu_thread_t proxy_tid = 0;
static sys_mem_addr_t mem_addr = 0;
static volatile int running = 0;

static spu_control_block_t *spu_ctrl = NULL;
static uint8_t *buf_in  = NULL;
static uint8_t *buf_out = NULL;
static uint8_t *http_scratch = NULL;

static u32 spu_group = 0;
static u32 spu_thread = 0;
static sysSpuImage spu_img;

static void write_log(const char *msg) {
    s32 fd;
    u64 written;
    if (sysLv2FsOpen("/dev_hdd0/tmp/spe_proxy.log", SYS_O_WRONLY | SYS_O_CREAT | SYS_O_APPEND, &fd, 0666, NULL, 0) == 0) {
        sysLv2FsWrite(fd, msg, strlen(msg), &written);
        sysLv2FsClose(fd);
    }
}

static inline s32 read_spu_mbox(u32 thread, u32 *val) {
    lv2syscall2(187, thread, (u64)(uintptr_t)val);
    return_to_user_prog(s32);
}

static int init_spu_engine(void) {
    sysSpuInitialize(6, 1);

    if (sysSpuImageImport(&spu_img, _binary_spu_spu_main_elf_start, SPU_IMAGE_DIRECT) != 0) {
        write_log("Error: sysSpuImageImport\n");
        return -1;
    }

    sysSpuThreadGroupAttribute grp_attr;
    sysSpuThreadGroupAttributeInitialize(grp_attr);
    sysSpuThreadGroupAttributeName(grp_attr, "spe_tls_grp");

    if (sysSpuThreadGroupCreate(&spu_group, 1, 100, &grp_attr) != 0) {
        write_log("Error: sysSpuThreadGroupCreate\n");
        return -2;
    }

    sysSpuThreadAttribute thr_attr;
    sysSpuThreadAttributeInitialize(thr_attr);
    sysSpuThreadAttributeName(thr_attr, "spe_tls_thr");

    sysSpuThreadArgument thr_args;
    thr_args.arg0 = (u64)(uintptr_t)spu_ctrl;
    thr_args.arg1 = 0;
    thr_args.arg2 = 0;
    thr_args.arg3 = 0;

    if (sysSpuThreadInitialize(&spu_thread, spu_group, 0, &spu_img, &thr_attr, &thr_args) != 0) {
        write_log("Error: sysSpuThreadInitialize\n");
        return -3;
    }

    int ret = sysSpuThreadGroupStart(spu_group);
    if (ret != 0) {
        write_log("Error: sysSpuThreadGroupStart\n");
    }
    return ret;
}

static void proxy_server_thread(void *arg) {
    (void)arg;
    int server_fd, client_fd;
    struct sockaddr_in server_addr, client_addr;
    socklen_t addr_len = sizeof(client_addr);

    write_log("Hilo proxy iniciado, esperando red VSH...\n");
    sleep(6);

    netInitialize();

    if (init_spu_engine() != 0) {
        sysThreadExit(0);
    }
    write_log("SPE arrancado correctamente\n");

    server_fd = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (server_fd < 0) {
        write_log("Error: socket()\n");
        sysThreadExit(0);
    }

    int opt = 1;
    setsockopt(server_fd, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt));

    memset(&server_addr, 0, sizeof(server_addr));
    server_addr.sin_family = AF_INET;
    server_addr.sin_addr.s_addr = htonl(INADDR_ANY);
    server_addr.sin_port = htons(PROXY_PORT);

    if (bind(server_fd, (struct sockaddr *)&server_addr, sizeof(server_addr)) < 0) {
        write_log("Error: bind(8080)\n");
        close(server_fd);
        sysThreadExit(0);
    }

    listen(server_fd, 4);
    write_log("Escuchando en 127.0.0.1:8080!\n");

    while (running) {
        client_fd = accept(server_fd, (struct sockaddr *)&client_addr, &addr_len);
        if (client_fd < 0) {
            usleep(10000);
            continue;
        }

        int n = recv(client_fd, buf_in, 32768 - 1, 0);
        if (n > 0) {
            buf_in[n] = '\0';

            spu_ctrl->ea_in   = (uint64_t)(uintptr_t)buf_in;
            spu_ctrl->ea_out  = (uint64_t)(uintptr_t)buf_out;
            spu_ctrl->len_in  = (uint32_t)n;
            spu_ctrl->command = 1;
            spu_ctrl->status  = 1;

            sysSpuThreadWriteMb(spu_thread, 1);

            u32 mbox_out = 0;
            read_spu_mbox(spu_thread, &mbox_out);

            const char *resp =
                "HTTP/1.1 200 OK\r\n"
                "Content-Type: text/html; charset=utf-8\r\n"
                "Connection: close\r\n\r\n"
                "<html><body><h1>SPE Proxy Activo (512 KB RAM)</h1>"
                "<p>Peticion procesada por el SPE del Cell.</p></body></html>";
            send(client_fd, resp, strlen(resp), 0);
        }
        close(client_fd);
    }

    close(server_fd);
    sysThreadExit(0);
}

int module_start(size_t args, void *argp) {
    (void)args;
    (void)argp;

    write_log("--- Iniciando SPE_PROXY ---\n");

    if (sysMemoryAllocate(TOTAL_POOL_SIZE, SYS_MEMORY_PAGE_SIZE_64K, &mem_addr) != 0) {
        write_log("Error: sysMemoryAllocate 512KB\n");
        return 1;
    }

    uint8_t *base = (uint8_t *)(uintptr_t)mem_addr;
    memset(base, 0, TOTAL_POOL_SIZE);

    spu_ctrl     = (spu_control_block_t *)(base + 0);
    buf_in       = (uint8_t *)(base + 1024);
    buf_out      = (uint8_t *)(base + 1024 + 32768);
    http_scratch = (uint8_t *)(base + 1024 + 65536);
    (void)http_scratch;

    running = 1;
    sysThreadCreate(&proxy_tid, proxy_server_thread, NULL, 1000, 0x4000, THREAD_JOINABLE, "spe_proxy_main");

    return 0;
}

int module_stop(size_t args, void *argp) {
    (void)args;
    (void)argp;
    running = 0;

    if (spu_thread) {
        sysSpuThreadWriteMb(spu_thread, 0xFFFFFFFF);
        u32 cause = 0, status = 0;
        sysSpuThreadGroupTerminate(spu_group, 0);
        sysSpuThreadGroupJoin(spu_group, &cause, &status);
        sysSpuThreadGroupDestroy(spu_group);
        sysSpuImageClose(&spu_img);
    }

    if (proxy_tid != 0) {
        u64 exit_code;
        sysThreadJoin(proxy_tid, &exit_code);
    }

    if (mem_addr != 0) {
        sysMemoryFree(mem_addr);
        mem_addr = 0;
    }

    return 0;
}

int start(size_t args, void *argp) __attribute__((alias("module_start")));
int stop(size_t args, void *argp) __attribute__((alias("module_stop")));

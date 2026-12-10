#include <sdk_version.h>
#include <cellstatus.h>
#include <cell/cell_fs.h>
#include <sys/prx.h>
#include <sys/ppu_thread.h>
#include <sys/spu_initialize.h>
#include <sys/spu_thread.h>
#include <sys/spu_image.h>
#include <sys/memory.h>
#include <sys/timer.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <string.h>
#include <stdio.h>

SYS_MODULE_INFO(SPE_PROXY, 0, 1, 0);
SYS_MODULE_START(spe_proxy_start);
SYS_MODULE_STOP(spe_proxy_stop);

#define PROXY_PORT 8080
#define TOTAL_POOL_SIZE (512 * 1024)

extern char _binary_spu_spu_main_elf_start[];

typedef struct {
    uint64_t ea_in;
    uint64_t ea_out;
    uint32_t len_in;
    uint32_t len_out;
    uint32_t command;
    uint32_t status;
    uint8_t  pad[96];
} __attribute__((aligned(128))) spu_control_block_t;

static sys_ppu_thread_t proxy_tid = SYS_PPU_THREAD_ID_INVALID;
static sys_memory_container_t mem_addr = 0;
static volatile int running = 0;

static spu_control_block_t *spu_ctrl = NULL;
static uint8_t *buf_in  = NULL;
static uint8_t *buf_out = NULL;
static uint8_t *http_scratch = NULL;

static sys_spu_thread_group_t spu_group;
static sys_spu_thread_t spu_thread;
static sys_spu_image_t spu_img;

static int init_spu_engine(void) {
    sys_spu_initialize(6, 1);

    if (sys_spu_image_import(&spu_img, _binary_spu_spu_main_elf_start, SYS_SPU_IMAGE_DIRECT) != CELL_OK) {
        return -1;
    }

    sys_spu_thread_group_attribute_t grp_attr;
    sys_spu_thread_group_attribute_initialize(grp_attr);
    sys_spu_thread_group_attribute_name(grp_attr, "spe_tls_grp");

    if (sys_spu_thread_group_create(&spu_group, 1, 100, &grp_attr) != CELL_OK) {
        return -2;
    }

    sys_spu_thread_attribute_t thr_attr;
    sys_spu_thread_attribute_initialize(thr_attr);
    sys_spu_thread_attribute_name(thr_attr, "spe_tls_thr");

    sys_spu_thread_argument_t thr_args;
    thr_args.arg1 = (uint64_t)(uintptr_t)spu_ctrl;
    thr_args.arg2 = 0;
    thr_args.arg3 = 0;
    thr_args.arg4 = 0;

    if (sys_spu_thread_initialize(&spu_thread, spu_group, 0, &spu_img, &thr_attr, &thr_args) != CELL_OK) {
        return -3;
    }

    return sys_spu_thread_group_start(spu_group);
}

static void proxy_server_thread(uint64_t arg) {
    (void)arg;
    int server_fd, client_fd;
    struct sockaddr_in server_addr, client_addr;
    socklen_t addr_len = sizeof(client_addr);

    sys_timer_sleep(4);

    if (init_spu_engine() != CELL_OK) {
        sys_ppu_thread_exit(0);
    }

    server_fd = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (server_fd < 0) {
        sys_ppu_thread_exit(0);
    }

    int opt = 1;
    setsockopt(server_fd, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt));

    memset(&server_addr, 0, sizeof(server_addr));
    server_addr.sin_family = AF_INET;
    server_addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    server_addr.sin_port = htons(PROXY_PORT);

    if (bind(server_fd, (struct sockaddr *)&server_addr, sizeof(server_addr)) < 0) {
        socketclose(server_fd);
        sys_ppu_thread_exit(0);
    }

    listen(server_fd, 4);

    while (running) {
        client_fd = accept(server_fd, (struct sockaddr *)&client_addr, &addr_len);
        if (client_fd < 0) {
            sys_timer_usleep(10000);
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

            sys_spu_thread_write_spu_mb(spu_thread, 1);

            uint32_t mbox_out = 0;
            sys_spu_thread_read_spu_mb(spu_thread, &mbox_out);

            const char *resp =
                "HTTP/1.1 200 OK\r\n"
                "Content-Type: text/html; charset=utf-8\r\n"
                "Connection: close\r\n\r\n"
                "<html><body><h1>SPE Proxy Activo (512 KB RAM)</h1>"
                "<p>Peticion procesada por el SPE del Cell.</p></body></html>";
            send(client_fd, resp, strlen(resp), 0);
        }
        socketclose(client_fd);
    }

    socketclose(server_fd);
    sys_ppu_thread_exit(0);
}

int spe_proxy_start(size_t args, void *argp) {
    (void)args;
    (void)argp;

    if (sys_memory_allocate(TOTAL_POOL_SIZE, SYS_MEMORY_PAGE_SIZE_64K, &mem_addr) != CELL_OK) {
        return SYS_PRX_STOP_OK;
    }

    uint8_t *base = (uint8_t *)(uintptr_t)mem_addr;
    memset(base, 0, TOTAL_POOL_SIZE);

    spu_ctrl     = (spu_control_block_t *)(base + 0);
    buf_in       = (uint8_t *)(base + 1024);
    buf_out      = (uint8_t *)(base + 1024 + 32768);
    http_scratch = (uint8_t *)(base + 1024 + 65536);
    (void)http_scratch;

    running = 1;
    sys_ppu_thread_create(&proxy_tid, proxy_server_thread, 0, 1000, 0x4000, SYS_PPU_THREAD_CREATE_JOINABLE, "spe_proxy_main");

    return SYS_PRX_RESIDENT;
}

int spe_proxy_stop(size_t args, void *argp) {
    (void)args;
    (void)argp;
    running = 0;

    if (spu_thread) {
        sys_spu_thread_write_spu_mb(spu_thread, 0xFFFFFFFF);
        int status;
        sys_spu_thread_group_terminate(spu_group, 0);
        sys_spu_thread_group_join(spu_group, &status, &status);
        sys_spu_thread_group_destroy(spu_group);
        sys_spu_image_close(&spu_img);
    }

    if (proxy_tid != SYS_PPU_THREAD_ID_INVALID) {
        uint64_t exit_code;
        sys_ppu_thread_join(proxy_tid, &exit_code);
    }

    if (mem_addr != 0) {
        sys_memory_free(mem_addr);
        mem_addr = 0;
    }

    return SYS_PRX_STOP_OK;
}

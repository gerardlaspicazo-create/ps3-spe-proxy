#include <spu_intrinsics.h>
#include <spu_mfcio.h>
#include <stdint.h>

typedef struct {
    uint64_t ea_in;
    uint64_t ea_out;
    uint32_t len_in;
    uint32_t len_out;
    uint32_t command;
    uint32_t status;
    uint8_t  pad[96];
} __attribute__((aligned(128))) spu_control_block_t;

static spu_control_block_t ctrl __attribute__((aligned(128)));
static uint8_t local_in[32768]  __attribute__((aligned(128)));
static uint8_t local_out[32768] __attribute__((aligned(128)));

int main(uint64_t spe_id, uint64_t argp, uint64_t envp) {
    (void)spe_id;
    (void)envp;
    uint32_t tag = 1;

    while (1) {
        uint32_t msg = spu_read_in_mbox();
        if (msg == 0xFFFFFFFF) break;

        mfc_get(&ctrl, argp, sizeof(spu_control_block_t), tag, 0, 0);
        mfc_write_tag_mask(1 << tag);
        mfc_read_tag_status_all();

        if (ctrl.command == 0xFF) break;

        if (ctrl.len_in > 0 && ctrl.len_in <= sizeof(local_in)) {
            mfc_get(local_in, ctrl.ea_in, (ctrl.len_in + 15) & ~15, tag, 0, 0);
            mfc_read_tag_status_all();

            for (uint32_t i = 0; i < ctrl.len_in; i++) {
                local_out[i] = local_in[i];
            }
            ctrl.len_out = ctrl.len_in;
            ctrl.status = 2;

            mfc_put(local_out, ctrl.ea_out, (ctrl.len_out + 15) & ~15, tag, 0, 0);
            mfc_read_tag_status_all();
        } else {
            ctrl.status = 0xEE;
        }

        mfc_put(&ctrl, argp, sizeof(spu_control_block_t), tag, 0, 0);
        mfc_read_tag_status_all();
        spu_write_out_mbox(ctrl.status);
    }

    return 0;
}

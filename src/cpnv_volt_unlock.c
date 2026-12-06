// SPDX-License-Identifier: GPL-2.0
/*
 * cpnv_volt_unlock: relax the per-freqpoint voltage range on
 * Xiaomi 15S Pro (dijun, GKI 6.18.21).
 *
 * Disassembly of cpnv_update_profile_offset (0x1268) shows the real check:
 *
 *   14c8: ldr  w8, [x23]              ; raw offset
 *   14cc: add  w21, w8, w22           ; value = offset + base
 *   14d0: bl   get_freq_minmax_volt   ; <- range comes from here
 *   14dc: cmp  w21, w2                ; vs min
 *   14e0: b.lo reject
 *   14e4: cmp  w21, w3                ; vs max
 *   14e8: b.hi reject
 *
 * cpnv_get_min_volt_offset is only used by the getVoltageRange ioctl
 * (UI range display), NOT by the update path.  Hooking it changes what the
 * UI shows but not what gets accepted.
 *
 * get_freq_minmax_volt(profile, freq, int *min, int *max) writes the allowed
 * window through two out-pointers, so we save x2 at entry and clamp the value
 * it wrote on return.
 *
 * NOTE: no module_param() here on purpose -- param_ops_int's CRC differs
 * between this device and the local Module.symvers.
 */
#include <linux/module.h>
#include <linux/kprobes.h>
#include <linux/kernel.h>
#include <asm/ptrace.h>

#define RELAX_MIN	30

static unsigned long hit_count;

struct gfm_saved {
	unsigned long minp;
};

static int gfm_entry(struct kretprobe_instance *ri, struct pt_regs *regs)
{
	struct gfm_saved *s = (struct gfm_saved *)ri->data;

	s->minp = regs->regs[2];
	return 0;
}

static int gfm_ret(struct kretprobe_instance *ri, struct pt_regs *regs)
{
	struct gfm_saved *s = (struct gfm_saved *)ri->data;

	if (s->minp) {
		/*
		 * The check is: cmp actual, min ; b.lo reject  (unsigned).
		 * min is an absolute voltage in mV, NOT an offset, so writing a
		 * negative value (e.g. -30) makes it 0xffffffe2 unsigned and every
		 * real voltage compares below it -> always rejected.
		 * Relax it relative to what the driver computed instead.
		 */
		*(int *)s->minp -= RELAX_MIN;
		hit_count++;
	}
	return 0;
}

static struct kretprobe gfm_krp = {
	.kp.symbol_name = "get_freq_minmax_volt",
	.entry_handler = gfm_entry,
	.handler = gfm_ret,
	.data_size = sizeof(struct gfm_saved),
	.maxactive = 64,
};

static int __init volt_unlock_init(void)
{
	int ret = register_kretprobe(&gfm_krp);

	if (ret) {
		pr_err("cpnv_volt_unlock: register_kretprobe failed: %d\n", ret);
		return ret;
	}
	pr_info("cpnv_volt_unlock: hooked get_freq_minmax_volt, relax min by %d\n",
		RELAX_MIN);
	return 0;
}

static void __exit volt_unlock_exit(void)
{
	unregister_kretprobe(&gfm_krp);
	pr_info("cpnv_volt_unlock: unloaded (hits=%lu)\n", hit_count);
}

module_init(volt_unlock_init);
module_exit(volt_unlock_exit);
MODULE_LICENSE("GPL");
MODULE_DESCRIPTION("get_freq_minmax_volt min override for dijun undervolt");

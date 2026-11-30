#include <linux/module.h>
#include <linux/kprobes.h>
#include <linux/ptrace.h>
#include <linux/kernel.h>

static struct kprobe kp;

static int pre_handler(struct kprobe *p, struct pt_regs *regs)
{
    regs->regs[9] = 0;
    return 0;
}

static int __init uid_patch_init(void)
{
    kp.symbol_name = "p_2a1c96eaa6784ec5";
    kp.offset      = 0x14;
    kp.pre_handler = pre_handler;

    if (register_kprobe(&kp) < 0) {
        pr_err("uid_patch: register_kprobe failed\n");
        return -ENOENT;
    }
    pr_info("uid_patch: hooked at 0x%lx\n", (unsigned long)kp.addr);
    return 0;
}

static void __exit uid_patch_exit(void)
{
    unregister_kprobe(&kp);
}

module_init(uid_patch_init);
module_exit(uid_patch_exit);
MODULE_LICENSE("GPL");

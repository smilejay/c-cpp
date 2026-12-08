#include <linux/module.h>      // 必须包含，支持模块操作的宏
#include <linux/kernel.h>      // 必须包含，支持内核操作的宏
#include <linux/init.h>        // 必须包含，支持模块初始化和清理的宏
#include <linux/delay.h>

MODULE_LICENSE("GPL");         // 模块许可证
MODULE_AUTHOR("Your Name");    // 模块作者
MODULE_DESCRIPTION("A simple example Linux module"); // 模块描述
MODULE_VERSION("0.01");        // 模块版本

static void disable_softirq(unsigned long latency)
{
    // 禁用软中断
    local_bh_disable();
    // 延迟一段时间 xx毫秒ms
    mdelay(latency);
    // 启用软中断
    local_bh_enable();
}

static int __init simple_init(void) {
    printk(KERN_INFO "Simple module loaded\n");
    printk(KERN_INFO "My module: Softirqs disabled. Sleeping for xx seconds.\n");
    disable_softirq(1000);
    return 0; // 返回0表示模块加载成功
}

static void __exit simple_exit(void) {
    printk(KERN_INFO "Simple module unloaded\n");
}

module_init(simple_init); // 指定模块初始化函数
module_exit(simple_exit); // 指定模块卸载函数

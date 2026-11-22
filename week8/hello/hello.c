// SPDX-License-Identifier: GPL-2.0
/*
 * hello.c - smallest possible kernel module (week 8 test).
 * Proves that the cross-compiler, the kernel build tree and module
 * loading all work before we write the real custom_periph driver.
 */
#include <linux/init.h>
#include <linux/module.h>
#include <linux/printk.h>

/* Runs once when the module is loaded (insmod). */
static int __init hello_init(void)
{
	pr_info("hello: module loaded on Nexys 4 DDR\n");
	return 0;	/* 0 = success; anything else makes insmod fail */
}

/* Runs once when the module is removed (rmmod). */
static void __exit hello_exit(void)
{
	pr_info("hello: module unloaded\n");
}

module_init(hello_init);
module_exit(hello_exit);

MODULE_LICENSE("GPL");
MODULE_AUTHOR("Kaan Cetin");
MODULE_DESCRIPTION("Week 8 hello-world module for Linux-on-LiteX");

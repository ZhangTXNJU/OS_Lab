#ifndef __CTE_H__
#define __CTE_H__

#include <stdint.h>

// TODO: WEEK2: adjust the struct to the correct order

typedef struct Context {
    // 软件压栈（后压入栈，结构体中先声明）
    uint32_t ds;                 // 最后压入的段寄存器
    uint32_t ebp, edi, esi, edx, ecx, ebx, eax;  // 通用寄存器（按软件压栈顺序）
    uint32_t irq;                // 中断号（软件手动添加）
    uint32_t errcode;            // 错误码（硬件压栈或软件补全）
    // 硬件压栈（先压入栈，结构体中后声明）
    uint32_t eip, cs, eflags;    // 硬件自动压栈的内容
    uint32_t esp, ss;
} Context;


// TODO: WEEK2: add esp and ss
// typedef struct Context {
//   uint32_t eax, ebx, ecx, edx, esi,
//            edi, ebp, eip, cs, ds,
//            eflags, irq, errcode;
// } Context;//这部分内容顺序是混乱的，在week2中调整了这部分的顺序

void init_cte();
void irq_iret(Context *ctx) __attribute__((noreturn));

void do_syscall(Context *ctx);
void exception_debug_handler(Context *ctx);

#endif

//kernel/src/loader.c
#include "klib.h"
#include "vme.h"
#include "cte.h"
#include "loader.h"
#include "disk.h"
#include "fs.h"
#include <elf.h>

// uint32_t load_elf(PD *pgdir, const char *name) {
//   Elf32_Ehdr elf;
//   Elf32_Phdr ph;
//   inode_t *inode = iopen(name, TYPE_NONE);
//   if (!inode) return -1;
//   iread(inode, 0, &elf, sizeof(elf));
//   if (*(uint32_t*)(&elf) != 0x464c457f) { // check ELF magic number
//     iclose(inode);
//     return -1;
//   }
//
//   // WEEK3-virtual-memory: Restore cr3 for convenient loading
//
//   for (int i = 0; i < elf.e_phnum; ++i) {
//     iread(inode, elf.e_phoff + i * sizeof(ph), &ph, sizeof(ph));
//     if (ph.p_type == PT_LOAD) {
//       // WEEK1: Load segment to physical memory
//       // TODO();
//       iread(inode, ph.p_offset, (void*)ph.p_paddr, ph.p_filesz);
//       // 填充剩余内存（若memsz > filesz）
//       if (ph.p_memsz > ph.p_filesz) {
//         memset((void*)(ph.p_paddr + ph.p_filesz), 0, ph.p_memsz - ph.p_filesz);
//       }
//
//       // WEEK3-virtual-memory: Load segment to virtual memory
//       // TODO();
//     }
//   }
//
//   // TODO: WEEK3-virtual-memory alloc stack memory in pgdir
//   // WEEK3-virtual-memory: reset cr3
//
//   iclose(inode);
//   return elf.e_entry;
// }



// uint32_t load_elf(PD *pgdir, const char *name) {
//   printf("start load_elf\n");
//   Elf32_Ehdr elf;
//   Elf32_Phdr ph;
//   inode_t *inode = iopen(name, TYPE_NONE);
//   if (!inode) return -1;
//   iread(inode, 0, &elf, sizeof(elf));
//   if (*(uint32_t*)(&elf) != 0x464c457f) { // check ELF magic number
//     iclose(inode);
//     return -1;
//   }
//
//   // WEEK3-virtual-memory: Restore cr3 for convenient loading
//   PD *old = vm_curr();     // 保存当前页目录
//   set_cr3(pgdir);          // 切换到目标 pgdir，方便加载 ELF 到虚拟内存
//
//   printf("load_elf mid , ready to load program segments\n");
//   for (int i = 0; i < elf.e_phnum; ++i) {
//     iread(inode, elf.e_phoff + i * sizeof(ph), &ph, sizeof(ph));
//     if (ph.p_type == PT_LOAD) {
//       // WEEK1: Load segment to physical memory
//       // TODO();
//       printf("load_elf part1\n");
//       iread(inode, ph.p_offset, (void*)ph.p_paddr, ph.p_filesz);
//       // 填充剩余内存（若memsz > filesz）
//       printf("load_elf part1.5\n");
//       if (ph.p_memsz > ph.p_filesz) {
//         memset((void*)(ph.p_paddr + ph.p_filesz), 0, ph.p_memsz - ph.p_filesz);
//       }
//
//       // WEEK3-virtual-memory: Load segment to virtual memory
//       // TODO();
//       printf("load_elf part2\n");
//       vm_map(pgdir, ph.p_vaddr, ph.p_memsz, PTE_P | PTE_W | PTE_U);
//       iread(inode, ph.p_offset, (void*)ph.p_vaddr, ph.p_filesz);
//       if (ph.p_memsz > ph.p_filesz) {
//         memset((void*)(ph.p_vaddr + ph.p_filesz), 0, ph.p_memsz - ph.p_filesz);
//       }
//     }
//   }
//
//   // TODO: WEEK3-virtual-memory alloc stack memory in pgdir
//   vm_map(pgdir, USR_MEM - PGSIZE, PGSIZE, PTE_P | PTE_W | PTE_U);
//
//   // WEEK3-virtual-memory: reset cr3
//   set_cr3(old);
//
//   iclose(inode);
//   printf("end load_elf\n");
//   return elf.e_entry;
// }

uint32_t load_elf(PD *pgdir, const char *name) {

  Elf32_Ehdr elf;
  Elf32_Phdr ph;
  inode_t *inode = iopen(name, TYPE_NONE);
  if (!inode) return -1;

  // 读取并验证ELF文件头
  iread(inode, 0, &elf, sizeof(elf));
  if (*(uint32_t*)(&elf) != 0x464c457f) { // 检查ELF魔数
    iclose(inode);
    return -1;
  }

  // 切换到用户页目录，以便直接访问用户虚拟地址
  PD *old = vm_curr();     // 保存当前页目录（内核页目录）
  set_cr3(pgdir);          // 切换到用户页目录

  // printf("load_elf mid, ready to load program segments\n");
  for (int i = 0; i < elf.e_phnum; ++i) {
    // 读取程序头表项
    iread(inode, elf.e_phoff + i * sizeof(ph), &ph, sizeof(ph));

    if (ph.p_type == PT_LOAD) {  // 处理可加载段
      // printf("load_elf processing segment %d: vaddr=0x%x, memsz=0x%x\n",
      //        i, ph.p_vaddr, ph.p_memsz);

      // 关键修复1：先建立虚拟地址映射，再访问地址
      vm_map(pgdir, ph.p_vaddr, ph.p_memsz, PTE_P | PTE_W | PTE_U);

      // 关键修复2：仅使用虚拟地址访问，删除物理地址相关代码
      // 读取段内容到虚拟地址
      iread(inode, ph.p_offset, (void*)ph.p_vaddr, ph.p_filesz);

      // 填充段末尾的额外空间（如果memsz大于filesz）
      if (ph.p_memsz > ph.p_filesz) {
        memset((void*)(ph.p_vaddr + ph.p_filesz),
               0,
               ph.p_memsz - ph.p_filesz);
      }
    }
  }

  // 映射用户栈空间（虚拟地址：USR_MEM - PGSIZE 到 USR_MEM）
  vm_map(pgdir, USR_MEM - PGSIZE, PGSIZE, PTE_P | PTE_W | PTE_U);

  // 恢复内核页目录
  set_cr3(old);

  iclose(inode);
  return elf.e_entry;
}


#define MAX_ARGS_NUM 31

// uint32_t load_arg(PD *pgdir, char *const argv[]) {
//   // WEEK2: Load argv to user stack directly in physical address
//   //char *stack_top = (char *)(KER_MEM - 2 * PGSIZE); // (char*)vm_walk(pgdir, USR_MEM - PGSIZE, 7) + PGSIZE;
//   char *stack_top = (char*)vm_walk(pgdir, USR_MEM - PGSIZE, 7) + PGSIZE; // change to me in WEEK3-virtual-memory
//
//   size_t argv_va[MAX_ARGS_NUM + 1];
//   int argc;
//   for (argc = 0; argv && argv[argc]; ++argc) {
//     assert(argc < MAX_ARGS_NUM);
//     // WEEK2-interrupt: push the string of argv[argc] to stack, record its va to argv_va[argc]
//     // WEEK3-virtual-memory: start virtual memory mechanism
//     size_t len = strlen(argv[argc]);
//     stack_top -= (len + 1);  // 预留字符串空间（包含终止符）
//     strcpy(stack_top, argv[argc]);  // 复制字符串到栈上
//     argv_va[argc] = (uint32_t)stack_top;  // 记录字符串地址
//   }
//   argv_va[argc] = 0; // set last argv NULL
//   stack_top -= ADDR2OFF(stack_top) % 4; // align to 4 bytes
//   for (int i = argc; i >= 0; --i) {
//     // push the address of argv_va[argc] to stack to make argv array
//     stack_top -= sizeof(size_t);
//     *(size_t*)stack_top = argv_va[i];
//   }
//
//   // WEEK2-interrupt: push the address of the argv array as argument for _start
//   uint32_t argv_array_addr = (uint32_t)stack_top;  // 当前stack_top指向argv数组起始地址
//   stack_top -= sizeof(size_t);
//   *(size_t*)stack_top = argv_array_addr;
//
//   // WEEK3-virtual-memory: start virtual memory mechanism
//
//   // push argc as argument for _start
//   stack_top -= sizeof(size_t);
//   *(size_t*)stack_top = argc;
//   stack_top -= sizeof(size_t); // a hole for return value (useless but necessary)
//
//   return (uint32_t)stack_top;
//   // return USR_MEM - PGSIZE + ADDR2OFF(stack_top); // change to me in WEEK3-virtual-memory
// }

uint32_t load_arg(PD *pgdir, char *const argv[]) {
  // stack_top: 用户栈对应的物理地址（页表walk之后得到）
  //printf("start load_arg\n");
  char *stack_top = (char*)vm_walk(pgdir, USR_MEM - PGSIZE, 7) + PGSIZE;

  size_t argv_va[MAX_ARGS_NUM + 1];
  int argc;
  for (argc = 0; argv && argv[argc]; ++argc) {
    assert(argc < MAX_ARGS_NUM);

    size_t len = strlen(argv[argc]);
    stack_top -= (len + 1);        // 给字符串留空间
    strcpy(stack_top, argv[argc]); // 把参数字符串拷贝到栈
    // 这里必须保存虚拟地址，而不是物理地址
    argv_va[argc] = USR_MEM - PGSIZE + ADDR2OFF(stack_top);
  }
  argv_va[argc] = 0; // argv[argc] = NULL

  // 栈4字节对齐
  stack_top -= ADDR2OFF(stack_top) % 4;

  // 把 argv[] 数组本身压入栈中（元素是各字符串的虚拟地址）
  for (int i = argc; i >= 0; --i) {
    stack_top -= sizeof(size_t);
    *(size_t*)stack_top = argv_va[i];
  }

  // 记录 argv 数组的首地址（虚拟地址）
  uint32_t argv_array_addr = USR_MEM - PGSIZE + ADDR2OFF(stack_top);
  stack_top -= sizeof(size_t);
  *(size_t*)stack_top = argv_array_addr;

  // 压入 argc
  stack_top -= sizeof(size_t);
  *(size_t*)stack_top = argc;

  // 留一个空洞（作返回值占位）
  stack_top -= sizeof(size_t);

  // 返回虚拟地址
  //printf("end load_arg\n");
  return USR_MEM - PGSIZE + ADDR2OFF(stack_top);
}



// int load_user(PD *pgdir, Context *ctx, const char *name, char *const argv[]) {
//   size_t eip = load_elf(pgdir, name);
//   if (eip == -1) return -1;
//   ctx->cs = USEL(SEG_UCODE);
//   ctx->ds = USEL(SEG_UDATA);
//   ctx->eip = eip;
//   // TODO: WEEK2 init ctx->ss and esp
//   // TODO: WEEK2 load arguments
//   ctx->eflags = 0x002; // TODO: WEEK2-interrupt change me to 0x202
//   return 0;
// }


int load_user(PD *pgdir, Context *ctx, const char *name, char *const argv[]) {
  //printf("start load_user\n");
  size_t eip = load_elf(pgdir, name);  // 保持原有变量名和类型
  if (eip == -1) return -1;
  ctx->cs = USEL(SEG_UCODE);
  ctx->ds = USEL(SEG_UDATA);
  ctx->eip = eip;

  // TODO: WEEK2 init ctx->ss and esp
  ctx->ss = USEL(SEG_UDATA);  // 用户栈段（与数据段共用）
  // TODO: WEEK2 load arguments
  ctx->esp = load_arg(pgdir, argv);  // 通过load_arg获取栈顶指针

  ctx->eflags = 0x202;  // 按TODO提示修改为0x202（启用IF标志）

  // 初始化通用寄存器（可选，确保中断上下文干净）
  ctx->eax = ctx->ebx = ctx->ecx = ctx->edx = 0;
  ctx->esi = ctx->edi = ctx->ebp = 0;
  ctx->irq = 0; // 模拟 int 0x80 返回进入用户态
  ctx->errcode = 0;

  //printf("end load_user and ctx->irq = %d\n",ctx->irq);
  return 0;
}

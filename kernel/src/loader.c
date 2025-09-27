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

uint32_t load_elf(PD *pgdir, const char *name) {
  Elf32_Ehdr elf;
  Elf32_Phdr ph;
  inode_t *inode = iopen(name, TYPE_NONE);
  if (!inode) return -1;
  iread(inode, 0, &elf, sizeof(elf));
  if (*(uint32_t*)(&elf) != 0x464c457f) { // 检查ELF魔数
    iclose(inode);
    return -1;
  }

  // 保存当前页目录并切换到用户页目录
  PD *curr_pgdir = vm_curr();
  set_cr3(pgdir);

  for (int i = 0; i < elf.e_phnum; ++i) {
    iread(inode, elf.e_phoff + i * sizeof(ph), &ph, sizeof(ph));
    if (ph.p_type == PT_LOAD) {
      // 设置内存权限（只读:5 可写:7）
      int prot = (ph.p_flags & PF_W) ? (PTE_P | PTE_W | PTE_U) : (PTE_P | PTE_U);

      // 映射虚拟内存
      vm_map(pgdir, ph.p_vaddr, ph.p_memsz, prot);

      // 加载段内容
      iread(inode, ph.p_offset, (void*)ph.p_vaddr, ph.p_filesz);

      // 填充剩余内存
      if (ph.p_memsz > ph.p_filesz) {
        memset((void*)(ph.p_vaddr + ph.p_filesz), 0, ph.p_memsz - ph.p_filesz);
      }
    }
  }

  // 映射用户栈 [USR_MEM-PGSIZE, USR_MEM)
  vm_map(pgdir, USR_MEM - PGSIZE, PGSIZE, PTE_P | PTE_W | PTE_U);

  // 恢复原页目录
  set_cr3(curr_pgdir);

  iclose(inode);
  return elf.e_entry;
}


#define MAX_ARGS_NUM 31

// uint32_t load_arg(PD *pgdir, char *const argv[]) {
//   // WEEK2: Load argv to user stack directly in physical address
//   char *stack_top = (char *)(KER_MEM - 2 * PGSIZE); // (char*)vm_walk(pgdir, USR_MEM - PGSIZE, 7) + PGSIZE;
//   // char *stack_top = (char*)vm_walk(pgdir, USR_MEM - PGSIZE, 7) + PGSIZE; // change to me in WEEK3-virtual-memory
//
//   size_t argv_va[MAX_ARGS_NUM + 1];
//   int argc;
//   for (argc = 0; argv && argv[argc]; ++argc) {
//     assert(argc < MAX_ARGS_NUM);
//     // WEEK2-interrupt: push the string of argv[argc] to stack, record its va to argv_va[argc]
//     // WEEK3-virtual-memory: start virtual memory mechanism
//     TODO();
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
//   TODO();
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
  // 获取用户栈物理地址
  char *stack_top = (char*)vm_walk(pgdir, USR_MEM - PGSIZE, 7) + PGSIZE;

  size_t argv_va[MAX_ARGS_NUM + 1];
  int argc;
  for (argc = 0; argv && argv[argc]; ++argc) {
    assert(argc < MAX_ARGS_NUM);
    // 计算字符串长度并对齐
    size_t len = strlen(argv[argc]) + 1;
    stack_top -= len;
    stack_top -= (uint32_t)stack_top % 4; // 4字节对齐

    // 复制字符串到栈
    strcpy(stack_top, argv[argc]);

    // 记录虚拟地址
    argv_va[argc] = USR_MEM - PGSIZE + ((uint32_t)stack_top % PGSIZE);
  }
  argv_va[argc] = 0;

  // 压入argv数组
  stack_top -= ADDR2OFF(stack_top) % 4;
  for (int i = argc; i >= 0; --i) {
    stack_top -= sizeof(size_t);
    *(size_t*)stack_top = argv_va[i];
  }

  // 压入argv指针
  uint32_t argv_ptr = USR_MEM - PGSIZE + ((uint32_t)stack_top % PGSIZE);
  stack_top -= sizeof(size_t);
  *(size_t*)stack_top = argv_ptr;

  // 压入argc和返回地址占位
  stack_top -= sizeof(size_t);
  *(size_t*)stack_top = argc;
  stack_top -= sizeof(size_t);

  // 返回栈顶虚拟地址
  return USR_MEM - PGSIZE + ((uint32_t)stack_top % PGSIZE);
}


int load_user(PD *pgdir, Context *ctx, const char *name, char *const argv[]) {
  size_t eip = load_elf(pgdir, name);
  if (eip == -1) return -1;
  ctx->cs = USEL(SEG_UCODE);
  ctx->ds = USEL(SEG_UDATA);
  ctx->eip = eip;
  // TODO: WEEK2 init ctx->ss and esp
  // TODO: WEEK2 load arguments
  ctx->eflags = 0x002; // TODO: WEEK2-interrupt change me to 0x202
  return 0;
}

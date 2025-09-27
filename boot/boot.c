#include "boot.h"
#include <assert.h>

// DO NOT DEFINE ANY NON-LOCAL VARIBLE!

// void load_kernel() {
//   // comment us in WEEK-1-os-start.
//   char hello[] = {'\n', 'h', 'e', 'l', 'l', 'o', '\n', 0};
//   //putstr(hello);
//   //while (1) ;
//   // remove both lines above before write codes below
//   Elf32_Ehdr *elf = (void *)0x8000;
//   copy_from_disk(elf, 255 * SECTSIZE, SECTSIZE);
//   Elf32_Phdr *ph, *eph;
//   ph = (void*)((uint32_t)elf + elf->e_phoff);
//   eph = ph + elf->e_phnum;
//   for (; ph < eph; ph++) {
//     if (ph->p_type == PT_LOAD) {
//       // TODO: Week 1, Load kernel and jump
//       //TODO();
//     }
//   }
//   uint32_t entry = 0; // change me in WEEK1-os-start
//   ((void(*)())entry)();
// }


void load_kernel() {
  // 移除初始测试代码
  // char hello[] = {'\n', 'h', 'e', 'l', 'l', 'o', '\n', 0};
  // putstr(hello);
  // while (1) ;

  Elf32_Ehdr *elf = (void *)0x8000;
  // 读取ELF文件（255个扇区）到内存0x8000处
  copy_from_disk(elf, 255 * SECTSIZE, SECTSIZE);

  // 验证ELF魔术数
  if (*(uint32_t*)elf->e_ident != 0x464c457f) {
    putstr("Invalid ELF file!\n");
    while (1);
  }

  Elf32_Phdr *ph, *eph;
  // 定位程序头表起始位置
  ph = (void*)((uint32_t)elf + elf->e_phoff);
  // 计算程序头表结束位置
  eph = ph + elf->e_phnum;

  // 遍历所有程序头表项
  for (; ph < eph; ph++) {
    if (ph->p_type == PT_LOAD) {
      // 源地址：ELF文件中该段的起始位置（内存中为elf + p_offset）
      void *src = (void*)((uint32_t)elf + ph->p_offset);
      // 目标地址：内存中要加载的位置（p_paddr）
      void *dst = (void*)ph->p_paddr;
      // 复制文件中的段数据到内存
      memcpy(dst, src, ph->p_filesz);
      // 填充剩余内存空间（p_memsz可能大于p_filesz）
      if (ph->p_memsz > ph->p_filesz) {
        memset(dst + ph->p_filesz, 0, ph->p_memsz - ph->p_filesz);
      }
    }
  }

  // 获取内核入口地址并跳转执行
  uint32_t entry = elf->e_entry;
  ((void(*)())entry)();
}

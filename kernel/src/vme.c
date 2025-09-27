#include "klib.h"
#include "vme.h"
#include "proc.h"

static TSS32 tss;

// 定义空闲页链表结构（侵入式链表）
typedef union free_page {
  union free_page *next;  // 指向下一个空闲页
  char buf[PGSIZE];       // 表示一页内存
} page_t;
static page_t *free_page_list = NULL;  // 空闲页链表头

void init_gdt() {
  static SegDesc gdt[NR_SEG];
  gdt[SEG_KCODE] = SEG32(STA_X | STA_R,   0,     0xffffffff, DPL_KERN);
  gdt[SEG_KDATA] = SEG32(STA_W,           0,     0xffffffff, DPL_KERN);
  gdt[SEG_UCODE] = SEG32(STA_X | STA_R,   0,     0xffffffff, DPL_USER);
  gdt[SEG_UDATA] = SEG32(STA_W,           0,     0xffffffff, DPL_USER);
  gdt[SEG_TSS]   = SEG16(STS_T32A,     &tss,  sizeof(tss)-1, DPL_KERN);
  set_gdt(gdt, sizeof(gdt[0]) * NR_SEG);
  set_tr(KSEL(SEG_TSS));
}

void set_tss(uint32_t ss0, uint32_t esp0) {
  tss.ss0 = ss0;
  tss.esp0 = esp0;
}

static PT kpt[PHY_MEM / PT_SIZE] __attribute__((used));

// WEEK3-virtual-memory

// void init_page() {
//   extern char end;
//   panic_on((size_t)(&end) >= KER_MEM - PGSIZE, "Kernel too big (MLE)");
//   static_assert(sizeof(PTE) == 4, "PTE must be 4 bytes");
//   static_assert(sizeof(PDE) == 4, "PDE must be 4 bytes");
//   static_assert(sizeof(PT) == PGSIZE, "PT must be one page");
//   static_assert(sizeof(PD) == PGSIZE, "PD must be one page");
//
//
//   // WEEK3-virtual-memory: init kpd and kpt, identity mapping of [0 (or 4096), PHY_MEM)
//   TODO();
//
//   // WEEK3-virtual-memory: init free memory at [KER_MEM, PHY_MEM), a heap for kernel
//   TODO();
// }


void init_page() {
  extern char end;
  panic_on((size_t)(&end) >= KER_MEM - PGSIZE, "Kernel too big (MLE)");
  static_assert(sizeof(PTE) == 4, "PTE must be 4 bytes");
  static_assert(sizeof(PDE) == 4, "PDE must be 4 bytes");
  static_assert(sizeof(PT) == PGSIZE, "PT must be one page");
  static_assert(sizeof(PD) == PGSIZE, "PD must be one page");

  // 定义内核页目录（PD）
  static PD kpd PG_ALIGN;

  // WEEK3-virtual-memory: init kpd and kpt, identity mapping of [0 (or 4096), PHY_MEM)
  // 1. 初始化页目录项（PDE），建立与页表的映射
  for (int i = 0; i < PHY_MEM / PT_SIZE; i++) {
    // 每个PDE指向一个页表kpt[i]，权限设为内核可读写（PTE_P | PTE_W）
    kpd.pde[i].val = MAKE_PDE(&kpt[i], PTE_P | PTE_W);
  }

  // 2. 初始化页表项（PTE），建立虚拟地址到物理地址的恒等映射
  for (int i = 0; i < PHY_MEM / PT_SIZE; i++) {
    for (int j = 0; j < NR_PTE; j++) {
      // 计算虚拟页对应的物理地址（恒等映射：虚拟地址=物理地址）
      uint32_t pa = (i << DIR_SHIFT) | (j << TBL_SHIFT);
      // 每个PTE指向物理页，权限设为内核可读写
      kpt[i].pte[j].val = MAKE_PTE(pa, PTE_P | PTE_W);
    }
  }

  // 3. 取消第0页（[0, 4096)）的映射，用于检测空指针访问
  kpt[0].pte[0].val = 0;

  // 4. 开启分页机制
  set_cr3(&kpd);                  // 设置CR3寄存器指向内核页目录
  set_cr0(get_cr0() | CR0_PG);    // 设置CR0的PG位，开启分页

  // WEEK3-virtual-memory: init free memory at [KER_MEM, PHY_MEM), a heap for kernel
  // 后续实现内核堆管理
  // TODO();
  // 初始化内核堆空闲页链表
  char *kernel_heap_start = (char*)KER_MEM;
  char *kernel_heap_end = (char*)PHY_MEM;

  // 按页大小拆分内核堆为空闲页
  for (char *p = kernel_heap_start; p + PGSIZE <= kernel_heap_end; p += PGSIZE) {
    page_t *page = (page_t*)p;
    page->next = free_page_list;
    free_page_list = page;
  }

}


void *kalloc() {
  // WEEK3-virtual-memory: alloc a page from kernel heap, abort when heap empty
  //TODO();
  // 如果没有空闲页，直接断言失败
  assert(free_page_list != NULL && "Out of memory");

  // 从链表头部取一页
  page_t *page = free_page_list;
  free_page_list = page->next;

  // 清零页面内容，避免使用未初始化数据
  for (int i = 0; i < PGSIZE; i++) {
    page->buf[i] = 0;
  }

  return page;
}

void kfree(void *ptr) {
  // 确保释放的指针按页对齐
  assert(((uint32_t)ptr & PGMASK) == 0 && "Pointer not page-aligned");
  // 确保释放的内存位于内核堆区
  assert((uint32_t)ptr >= KER_MEM && (uint32_t)ptr < PHY_MEM && "Invalid memory to free");

  page_t *page = (page_t *)ptr;

  // 将页面插入空闲链表头部
  page->next = free_page_list;
  free_page_list = page;

  // 可选：标记页表项为未使用（增强安全性）
  PD *pgdir = vm_curr();
  int pd_idx = ADDR2DIR(ptr);
  int pt_idx = ADDR2TBL(ptr);

  if (pgdir->pde[pd_idx].present) {
    PT *pt = PDE2PT(pgdir->pde[pd_idx]);
    pt->pte[pt_idx].present = 0;
    set_cr3(pgdir);  // 刷新TLB
  }
}


void vm_teardown(PD *pgdir) {
  // WEEK3-virtual-memory: free all pages mapping above PHY_MEM in pgdir, then free itself
  // you can just do nothing :)
  if (pgdir == NULL) return;

  // 遍历所有PDE，释放用户页表和物理页
  for (int i = 0; i < NR_PDE; i++) {
    PDE *pde = &pgdir->pde[i];
    if (!pde->present) continue;

    // 跳过前32个内核页表（kpt）
    if (i < PHY_MEM / PT_SIZE) continue;

    // 释放页表中的所有物理页
    PT *pt = PDE2PT(*pde);
    for (int j = 0; j < NR_PTE; j++) {
      PTE *pte = &pt->pte[j];
      if (pte->present) {
        kfree(PTE2PG(*pte)); // 释放物理页
        pte->val = 0;
      }
    }
    kfree(pt); // 释放用户页表
    pde->val = 0;
  }

  kfree(pgdir); // 释放页目录
}

PD *vm_alloc() {
  // WEEK3-virtual-memory: alloc a new pgdir, map memory under PHY_MEM identityly
  // 分配一页作为用户页目录
  PD *pgdir = (PD*)kalloc();
  if (pgdir == NULL) {
    panic("vm_alloc: failed to allocate pgdir");
  }

  // 初始化页目录，前32个PDE复用内核页表kpt（映射[0, PHY_MEM)）
  for (int i = 0; i < PHY_MEM / PT_SIZE; i++) {
    pgdir->pde[i].val = MAKE_PDE(&kpt[i], PTE_P | PTE_W); // 内核权限（1）
  }

  // 其余PDE清零（未映射）
  for (int i = PHY_MEM / PT_SIZE; i < NR_PDE; i++) {
    pgdir->pde[i].val = 0;
  }

  return pgdir;
}


PD *vm_curr() {
  return (PD*)PAGE_DOWN(get_cr3());
}

void vm_switch(PD *pgdir) {
  set_cr3(pgdir);
}//自己加的辅助函数


// PTE *vm_walkpte(PD *pgdir, size_t va, int prot) {
//   // WEEK3-virtual-memory: return the pointer of PTE which match va
//   // if not exist (PDE of va is empty) and prot&1, alloc PT and fill the PDE
//   // if not exist (PDE of va is empty) and !(prot&1), return NULL
//   // remember to let pde's prot |= prot, but not pte
//   assert((prot & ~7) == 0);
//   TODO();
// }

PTE *vm_walkpte(PD *pgdir, size_t va, int prot) {
  // WEEK3-virtual-memory: return the pointer of PTE which match va
  // if not exist (PDE of va is empty) and prot&1, alloc PT and fill the PDE
  // if not exist (PDE of va is empty) and !(prot&1), return NULL
  // remember to let pde's prot |= prot, but not pte
  int pd_idx = ADDR2DIR(va);
  int pt_idx = ADDR2TBL(va);

  PDE *pde = &pgdir->pde[pd_idx];
  if (!pde->present) {
    if (prot == 0) {
      return NULL; // 无映射且prot为0，返回NULL
    } else {
      // 分配新页表并初始化
      PT *pt = (PT*)kalloc();
      if (pt == NULL) {
        panic("vm_walkpte: failed to allocate page table");
      }
      // 设置PDE（包含prot权限）
      pde->val = MAKE_PDE(pt, prot | PTE_P);
    }
  } else if (prot != 0) {
    // 已存在PDE，合并权限
    pde->val |= prot;
  }

  // 返回对应的PTE指针
  PT *pt = PDE2PT(*pde);
  return &pt->pte[pt_idx];
}

// void *vm_walk(PD *pgdir, size_t va, int prot) {
//   // WEEK3-virtual-memory: translate va to pa
//   // if prot&1 and prot voilation ((pte->val & prot & 7) != prot), call vm_pgfault
//   // if va is not mapped and !(prot&1), return NULL
//   TODO();
// }
void *vm_walk(PD *pgdir, size_t va, int prot) {
  PTE *pte = vm_walkpte(pgdir, va, prot & ~1); // 不自动分配页表
  if (pte == NULL || !pte->present) {
    return NULL;
  }

  // 权限检查（如果需要）
  if ((prot & 1) && ((pte->val & 7) & prot) != prot) {
    vm_pgfault(va, 0); // 权限错误，触发页故障
  }

  return (void*)((pte->page_frame << PGBITS) | ADDR2OFF(va));
}

// void vm_map(PD *pgdir, size_t va, size_t len, int prot) {
//   // WEEK3-virtual-memory: map [PAGE_DOWN(va), PAGE_UP(va+len)) at pgdir, with prot
//   // if have already mapped pages, just let pte->prot |= prot
//   assert(prot & PTE_P);
//   assert((prot & ~7) == 0);
//   size_t start = PAGE_DOWN(va);
//   size_t end = PAGE_UP(va + len);
//   assert(end >= start);
//
//   TODO();
// }

void vm_map(PD *pgdir, size_t va, size_t len, int prot) {
  assert(prot & PTE_P);
  size_t start = PAGE_DOWN(va);
  size_t end = PAGE_UP(va + len);

  for (size_t addr = start; addr < end; addr += PGSIZE) {
    PTE *pte = vm_walkpte(pgdir, addr, prot);
    if (pte == NULL) {
      panic("vm_map: failed to get PTE");
    }

    if (!pte->present) {
      // 分配物理页并映射
      void *pa = kalloc();
      if (pa == NULL) {
        panic("vm_map: out of memory");
      }
      pte->val = MAKE_PTE(pa, prot);
    } else {
      // 已映射，合并权限
      pte->val |= prot;
    }
  }
}

// void vm_unmap(PD *pgdir, size_t va, size_t len) {
//   // WEEK3-virtual-memory: unmap and free [va, va+len) at pgdir
//   // you can just do nothing :)
//   //assert(ADDR2OFF(va) == 0);
//   //assert(ADDR2OFF(len) == 0);
//   //TODO();
// }


void vm_unmap(PD *pgdir, size_t va, size_t len) {
  assert((va & PGMASK) == 0 && "va not page-aligned");
  assert((len & PGMASK) == 0 && "len not page-aligned");

  size_t start = va;
  size_t end = va + len;

  for (size_t addr = start; addr < end; addr += PGSIZE) {
    int pd_idx = ADDR2DIR(addr);
    int pt_idx = ADDR2TBL(addr);
    PDE *pde = &pgdir->pde[pd_idx];

    if (!pde->present) continue;

    PT *pt = PDE2PT(*pde);
    PTE *pte = &pt->pte[pt_idx];
    if (pte->present) {
      kfree(PTE2PG(*pte)); // 释放物理页
      pte->val = 0;
    }

    // 检查页表是否为空，为空则释放页表
    bool empty = true;
    for (int i = 0; i < NR_PTE; i++) {
      if (pt->pte[i].present) {
        empty = false;
        break;
      }
    }
    if (empty && pd_idx >= PHY_MEM / PT_SIZE) {
      kfree(pt); // 释放用户页表
      pde->val = 0;
    }
  }

  // 如果是当前页目录，刷新TLB
  if (pgdir == vm_curr()) {
    set_cr3(pgdir);
  }
}

void vm_copycurr(PD *pgdir) {
  // WEEK4-process-api: copy memory mapped in curr pd to pgdir
  TODO();
}

void vm_pgfault(size_t va, int errcode) {
  printf("pagefault @ 0x%p, errcode = %d\n", va, errcode);
  panic("pgfault");
}

// For WEEK12-network
void *mmio_map_region(uint32_t pa, uint32_t size){ 
  // WEEK12-network
  // Reserve size bytes in the DEVSPACE region. 
  // Return the base of the reserved region.  size does *not*
  // have to be multiple of PGSIZE. 
  return (void*)pa;
}

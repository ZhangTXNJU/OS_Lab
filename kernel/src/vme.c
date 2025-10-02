//kernel/src/vme.c

#include "klib.h"
#include "vme.h"
#include "proc.h"

static TSS32 tss;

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


// ========= 数据结构定义（空闲页单链表） =========
typedef union free_page {
  union free_page *next;
  char buf[PGSIZE];
} page_t;

static page_t *free_page_list = NULL;

//==========//week3-9.28

// WEEK3-virtual-memory


void init_page() {
  //printf("start init_page\n");
  extern char end;
  panic_on((size_t)(&end) >= KER_MEM - PGSIZE, "Kernel too big (MLE)");
  static_assert(sizeof(PTE) == 4, "PTE must be 4 bytes");
  static_assert(sizeof(PDE) == 4, "PDE must be 4 bytes");
  static_assert(sizeof(PT) == PGSIZE, "PT must be one page");
  static_assert(sizeof(PD) == PGSIZE, "PD must be one page");

  // WEEK3-virtual-memory: init kpd and kpt, identity mapping of [0 (or 4096), PHY_MEM)
  // 1. 构建页目录 kpd 和页表 kpt，做恒等映射 [0, PHY_MEM)
  static PD kpd __attribute__((aligned(PGSIZE)));
  for (int i = 0; i < NR_PDE; i++) {
    kpd.pde[i].val = 0;
  }
  for (int i = 0; i < PHY_MEM / PT_SIZE; i++) {
    for (int j = 0; j < NR_PTE; j++) {
      kpt[i].pte[j].val = (i * PT_SIZE + j * PGSIZE) | PTE_P | PTE_W;
    }
    kpd.pde[i].val = (uintptr_t)&kpt[i] | PTE_P | PTE_W;
  }
  // 防止空指针访问：取消 VA=0 的映射
  kpt[0].pte[0].val = 0;

  set_cr3(&kpd);
  set_cr0(get_cr0() | CR0_PG);

  // WEEK3-virtual-memory: init free memory at [KER_MEM, PHY_MEM), a heap for kernel
  // 2. 初始化内核堆区 [KER_MEM, PHY_MEM)
  uintptr_t start = PAGE_UP((uintptr_t)&end);
  uintptr_t end_heap = PHY_MEM;

  // 构建空闲页单链表
  free_page_list = NULL;
  for (uintptr_t p = start; p + PGSIZE <= end_heap; p += PGSIZE) {
    page_t *page = (page_t *)p;
    page->next = free_page_list;
    free_page_list = page;
  }

  // printf("Kernel heap: [%p, %p), total pages = %d\n",
  //        start, end_heap, (end_heap - start) / PGSIZE);
}


// void *kalloc() {
//   // WEEK3-virtual-memory: alloc a page from kernel heap, abort when heap empty
//   TODO();
// }

void *kalloc() {

  //printf("kalloc start\n");
  if (free_page_list == NULL) {
    panic("kalloc: out of memory!");
  }
  page_t *page = free_page_list;
  free_page_list = page->next;

  // 清零以避免脏数据影响
  memset(page, 0, PGSIZE);
  return (void *)page;
}//week3-9.28

void kfree(void *ptr) {

  //printf("kfree start\n");
  if (ptr == NULL) return;
  page_t *page = (page_t *)ptr;

  // 填充垃圾值 0xCC，方便调试检测 use-after-free
  memset(page, 0xCC, PGSIZE);

  // 插回链表头
  page->next = free_page_list;
  free_page_list = page;
}//week3-9.28

// void kfree(void *ptr) {
//   // WEEK3-virtual-memory: free a page to kernel heap
//   // you can just do nothing :)
//   // TODO();
// }

// PD *vm_alloc() {
//   // WEEK3-virtual-memory: alloc a new pgdir, map memory under PHY_MEM identityly
//   TODO();
// }

PD *vm_alloc() {

  //printf("vm_alloc start\n");
  // WEEK3-virtual-memory: alloc a new pgdir, map memory under PHY_MEM identityly
  // Allocate one page for new page directory and copy kernel identity mappings for low region.
  PD *pgdir = (PD*)kalloc();
  if (!pgdir) return NULL;
  // clear new page directory
  memset(pgdir, 0, PGSIZE);

  // copy kernel identity mappings for [0, PHY_MEM)
  // each kpt[i] maps PT_SIZE bytes starting at i * PT_SIZE
  int n = PHY_MEM / PT_SIZE;
  for (int i = 0; i < n; ++i) {
    // Point this PDE to the existing kernel page table kpt[i] so every pgdir shares kernel mapping
    // Use same permissions as kernel: present + writable
    pgdir->pde[i].val = (uintptr_t)&kpt[i] | PTE_P | PTE_W;
  }

  // rest PDEs are already zeroed (no mappings for user space)
  //printf("vm_alloc end\n");
  return pgdir;
}//week3-9.28

void vm_teardown(PD *pgdir) {
  // WEEK3-virtual-memory: free all pages mapping above PHY_MEM in pgdir, then free itself
  // you can just do nothing :)
  //TODO();
}

PD *vm_curr() {
  return (PD*)PAGE_DOWN(get_cr3());
}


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
  //printf("vm_walkpte start\n");
  assert((prot & ~7) == 0);

  size_t dir_idx = ADDR2DIR(va);
  size_t tbl_idx = ADDR2TBL(va);

  PDE *pde = &pgdir->pde[dir_idx];

  // if PDE not present
  if (!(pde->val & PTE_P)) {
    if (!(prot & PTE_P)) {
      // prot==0 path: don't create page table, return NULL to indicate unmapped
      return NULL;
    }
    // need to allocate a new page table
    void *pt_page = kalloc();
    if (!pt_page) panic("vm_walkpte: kalloc for PT failed");
    // clear new page table
    memset(pt_page, 0, PGSIZE);
    // set PDE to point to this new page table, set prot (present + flags)
    // MAKE_PDE macro ensures PAGE_DOWN(addr) | prot | PTE_P
    pde->val = MAKE_PDE(pt_page, prot);
  } else {
    // PDE present: optionally update PDE's permission bits to include prot (except present)
    // If prot is non-zero, ensure PDE has at least these permission bits
    if (prot) {
      pde->val |= (prot & ~PTE_P);
    }
  }

  // now PDE points to a PT; get the PT and return pointer to desired PTE
  PT *pt = PDE2PT(*pde); // macro: ((pde).page_frame << PGBITS)
  //printf("vm_alloc end\n");
  return &pt->pte[tbl_idx];
}


// void *vm_walk(PD *pgdir, size_t va, int prot) {
//   // WEEK3-virtual-memory: translate va to pa
//   // if prot&1 and prot voilation ((pte->val & prot & 7) != prot), call vm_pgfault
//   // if va is not mapped and !(prot&1), return NULL
//   TODO();
// }

void *vm_walk(PD *pgdir, size_t va, int prot) {
  // WEEK3-virtual-memory: translate va to pa
  // if prot&1 and prot voilation ((pte->val & prot & 7) != prot), call vm_pgfault
  // if va is not mapped and !(prot&1), return NULL
  //printf("vm_walk start\n");
  assert((prot & ~7) == 0);

  // 找到对应的 PTE（不创建新的页表，所以传 prot=0 给 vm_walkpte）
  PTE *pte = vm_walkpte(pgdir, va, 0);

  // 如果没有对应的 PTE 或者 PTE 标记为未 present（页不存在）
  if (pte == NULL || !(pte->val & PTE_P)) {
    // 如果调用者希望在缺页时触发 pagefault（通过在 prot 中包含 PTE_P），则模拟触发
    if (prot & PTE_P) {
      int err = 0;
      if (prot & PTE_W) err |= 2; // bit1 = 1 -> 写访问
      if (prot & PTE_U) err |= 4; // bit2 = 1 -> 用户态
      // bit0 保持为 0：表示“no page found”
      vm_pgfault(va, err);
      // vm_pgfault 不返回（通常会 panic），但这里为形式完整返回 NULL
    }
    return NULL;
  }

  // 检查权限：pte->val 的低 3 位 PTE_P/W/U 是否覆盖了调用者要求的权限
  int want = prot & 7;        // 只关心低 3 位
  int have = pte->val & 7;
  if ((have & want) != want) {
    // 权限不满足
    if (prot & PTE_P) {
      int err = 1; // bit0 = 1 表示 protection fault
      if (prot & PTE_W) err |= 2;
      if (prot & PTE_U) err |= 4;
      vm_pgfault(va, err);
    }
    return NULL;
  }

  // 全部检查通过：计算并返回物理地址（页基址 + 页内偏移）
  uintptr_t pa_base = PAGE_DOWN((uintptr_t)pte->val); // 取 PTE 中的物理页框基址
  return (void*)(pa_base + ADDR2OFF(va));
}


void vm_map(PD *pgdir, size_t va, size_t len, int prot) {
  //printf("vm_map start\n");
  // WEEK3-virtual-memory: map [PAGE_DOWN(va), PAGE_UP(va+len)) at pgdir, with prot
  // if have already mapped pages, just let pte->prot |= prot
  assert(prot & PTE_P);
  assert((prot & ~7) == 0);
  size_t start = PAGE_DOWN(va);
  size_t end = PAGE_UP(va + len);
  assert(end >= start);

  //下面是week3实现的
  for (size_t a = start; a < end; a += PGSIZE) {
    // Ensure PT exists (vm_walkpte will create PT if prot has PTE_P)
    PTE *pte = vm_walkpte(pgdir, a, prot);
    if (!pte) continue; // shouldn't happen because prot&PTE_P asserted, but safe

    if (pte->val & PTE_P) {
      // already mapped: OR permission bits (ignore if you want simpler behavior)
      pte->val |= (prot & ~PTE_P);
      continue;
    }

    // allocate a physical page and map it
    void *page = kalloc();
    if (!page) panic("vm_map: out of pages in kalloc");
    // create PTE pointing to this physical page with requested prot
    pte->val = MAKE_PTE(page, prot);
  }

  // If we modified the current page directory, flush TLB by reloading CR3.
  if (pgdir == vm_curr()) {
    set_cr3(vm_curr());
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
  // Align to page boundaries
  size_t start = PAGE_DOWN(va);
  size_t end   = PAGE_UP(va + len);
  if (end <= start) return;

  for (size_t a = start; a < end; a += PGSIZE) {
    // 查找对应的 PTE（不创建新的页表）
    PTE *pte = vm_walkpte(pgdir, a, 0);
    if (!pte) continue;

    if (pte->val & PTE_P) {
      // 取出物理页基址并释放
      uintptr_t pa = PAGE_DOWN((uintptr_t)pte->val);
      kfree((void *)pa);
      // 清空 PTE
      pte->val = 0;
    }
  }

  // 如果正在使用的是这个页目录，则刷新 TLB（通过重新加载 CR3）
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
